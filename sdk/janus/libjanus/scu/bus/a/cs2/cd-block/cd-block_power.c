/**
 *    Name:         cd-block_power.c
 *    Description:  The CD block off and on (#902): the SMPC's CDOFF holds it, CDON lets it come up from its power-on
 *                  state, and cd_block_on() waits until the block answers, its drive settles and the disc is
 *                  authenticated again, so a program can read or play right after. A SAROO's switch to the console's own drive goes through them (saroo.c).
 *    Version:      0.1.4
 *    Created:      20-12-2026
 *    Modified:     24-12-2026 (0.1.4: cd_block_off() ends a read ahead, #1023); 21-12-2026
 *    Author:       Sebastian Toyos
 */

#include <stdbool.h>
#include <stdint.h>

#include <cd-block.h>

#include <smpc/smc.h>
#include <vdp2/tvmd.h>

#include "cd-block-internal.h"

/* What every register of a block CDOFF holds reads: FFFF, CR1-CR4 and HIRQ at once and a second later (the console's
 * own block, sdk/tests/cd_onoff 0.1.0, #280). A block that runs never reads it in HIRQ: bits 15-14 are no flag
 * (cd-block-internal.h's HIRQ bits end at MPST, bit 13). */
#define HELD_READ		0xFFFFU

/* The block's signature once it is up after CDON, "\0CDBLOCK" in CR1-CR4: on the console 24-25 fields after CDON
 * with HIRQ 0BE1 (#280's cd_onoff, #651's cd_auth). */
#define SIGNATURE_CR1		0x0043U
#define SIGNATURE_CR2		0x4442U
#define SIGNATURE_CR3		0x4C4FU
#define SIGNATURE_CR4		0x434BU

/* The bounds, in fields: guards against a block or a drive that never comes, not times of the hardware. The
 * signature came in 24-25 fields on the console (#280, #651): 300 is more than ten times that. The drive paused
 * 184-190 fields after CDON with an original disc (#651), and cd_auth's own bound, 900, held it. With a music CD the
 * whole of cd_block_on() after CDON, Auth Device included, took 236-660 fields on the console: the signature at field
 * 26, the drive's first PAUSE at 222-597 (saroo_cd 0.1.1 to 0.1.3, #903). A drive that never leaves BUSY is what
 * DRIVE_FIELDS_MAX cuts: saroo_cd 0.1.3 watched one 1800 fields past it, still BUSY (#909). */
#define SIGNATURE_FIELDS_MAX	300U
#define DRIVE_FIELDS_MAX	900U

/* CMOK, which cd_block_init() waits for with no bound: up with the signature after CDON (HIRQ 0BE1, #280), and on a
 * running block once its last command is answered. A SAROO's is down after the console's block had commands and comes
 * back with the Get Status saroo_cd_block_saroo() sends (saroo.c). The bound is the signature's: a guard against a
 * block that never answers, so cd_block_on() returns instead of hanging (the console run stopped there, #903). */
#define CMOK_FIELDS_MAX		300U

/* A block that came up from CDON has forgotten the disc's authentication: on the console's own block a read after
 * CDON got no data sector, twice, until Auth Device (E0H), and 16 after it (sdk/tests/cd_auth 0.1.1, #651); the
 * native gates the same way. The BIOS sent it at boot; cd_block_on() sends it again after a CDON. EFLS came 268-283
 * fields after it on the console with an original disc (#651): 900 is the bound, as the drive's. A SAROO's block
 * answers it at once and gates no sector on it (tpunix/SAROO, Firm_MCU/Saturn/saturn_cdc.c, auth_device()). With a
 * music CD EFLS never read down in the trace, once a field: it ended within a field. With a game disc it came 251-260
 * fields after it was sent (saroo_cd 0.1.2, #903). */
#define AUTH_FIELDS_MAX		900U

/* The drive's status in Get Status's CR1, its high byte's low nibble (cd-block/cmd.h's CD_STATUS_*). The block's
 * answer while the drive comes up: BUSY, SEEK or RETRY (cd_auth's wait, #651), or no answer yet. */
#define STATUS_CODE_MASK	0x0FU

/* A command's failure as cd_block_on() returns it, always negative: cd_block_cmd_execute() gives -1 for a block that
 * stayed busy and the status itself, positive, for a REJECT or a WAIT (0xFF, 0x80). */
static int
_negative(int ret)
{
	return (ret < 0) ? ret : -ret;
}

static bool
_held(void)
{
	return (MEMORY_READ(16, CD_BLOCK(HIRQ)) == HELD_READ) && (MEMORY_READ(16, CD_BLOCK(CR1)) == HELD_READ) &&
	    (MEMORY_READ(16, CD_BLOCK(CR2)) == HELD_READ) && (MEMORY_READ(16, CD_BLOCK(CR3)) == HELD_READ) &&
	    (MEMORY_READ(16, CD_BLOCK(CR4)) == HELD_READ);
}

static bool
_signature(void)
{
	return (MEMORY_READ(16, CD_BLOCK(CR1)) == SIGNATURE_CR1) && (MEMORY_READ(16, CD_BLOCK(CR2)) == SIGNATURE_CR2) &&
	    (MEMORY_READ(16, CD_BLOCK(CR3)) == SIGNATURE_CR3) && (MEMORY_READ(16, CD_BLOCK(CR4)) == SIGNATURE_CR4);
}

static int
_signature_wait(void)
{
	for (uint32_t fields = 0; !_signature(); fields++) {
		if (fields >= SIGNATURE_FIELDS_MAX) {
			return CD_BLOCK_ERROR_TIMEOUT;
		}

		vdp2_tvmd_vblank_in_next_wait(1);
	}

	return 0;
}

static int
_cmok_wait(void)
{
	for (uint32_t fields = 0; (MEMORY_READ(16, CD_BLOCK(HIRQ)) & CMOK) == 0; fields++) {
		if (fields >= CMOK_FIELDS_MAX) {
			return CD_BLOCK_ERROR_TIMEOUT;
		}

		vdp2_tvmd_vblank_in_next_wait(1);
	}

	return 0;
}

static int
_drive_wait(void)
{
	for (uint32_t fields = 0;; fields++) {
		cd_block_status_t status;

		/* Get Status checks no status itself (cd-block_cmds.c): its own failure, a reject or no answer in time,
		 * is a block still coming up, as cd_auth waited it out. */
		if (cd_block_cmd_status_get(&status) == 0) {
			switch (status.cd_status & STATUS_CODE_MASK) {
			case CD_STATUS_BUSY:
			case CD_STATUS_SEEK:
			case CD_STATUS_RETRY:
				break;
			case CD_STATUS_NO_DISC:
			case CD_STATUS_OPEN:
			case CD_STATUS_ERROR:
			case CD_STATUS_FATAL:
				return -(int)(status.cd_status & STATUS_CODE_MASK);
			default:
				/* PAUSE and STANDBY, and PLAY or SCAN, which nothing asked for: the drive is no longer
				 * coming up. */
				return 0;
			}
		}

		if (fields >= DRIVE_FIELDS_MAX) {
			return CD_BLOCK_ERROR_TIMEOUT;
		}

		vdp2_tvmd_vblank_in_next_wait(1);
	}
}

static int
_auth(void)
{
	/* cd_block_cmd_disk_auth() clears EFLS before it sends E0H (its hirq_mask, cd-block_execute.c). */
	const int ret = cd_block_cmd_disk_auth();

	if (ret != 0) {
		return _negative(ret);
	}

	for (uint32_t fields = 0; (MEMORY_READ(16, CD_BLOCK(HIRQ)) & EFLS) == 0; fields++) {
		if (fields >= AUTH_FIELDS_MAX) {
			return CD_BLOCK_ERROR_TIMEOUT;
		}

		vdp2_tvmd_vblank_in_next_wait(1);
	}

	/* The drive may seek while it authenticates (cd_sector_data_cd_auth_move() waits for its pause after EFLS). */
	return _drive_wait();
}

void
cd_block_off(void)
{
	/* What was read ahead goes with the block (#1023). */
	__cd_block_ahead_end();
	(void)smpc_smc_call(SMPC_SMC_CDOFF);
}

int
cd_block_on(void)
{
	const bool held = _held();

	if (held) {
		(void)smpc_smc_call(SMPC_SMC_CDON);

		const int ret = _signature_wait();

		if (ret != 0) {
			return ret;
		}
	}

	int ret = _cmok_wait();

	if (ret != 0) {
		return ret;
	}

	if ((ret = cd_block_init()) != 0) {
		return _negative(ret);
	}

	if ((ret = _drive_wait()) != 0) {
		return ret;
	}

	/* A block that was up kept its disc's authentication: no CDON reset it. */
	return held ? _auth() : 0;
}
