/**
 *    Name:         main.c
 *    Description:  INTBACK sent through smpc_smc_intback_call with port 2 in 0-byte mode (#791): the
 *                  byte's bit 7, P2MD1, reaches the SMPC and port 2's data is left out of the result
 *                  (ST-169-R1 p. 37, figure 3.11 p. 63).
 *    Version:      0.1.1
 *    Created:      15-12-2026
 *    Modified:     16-12-2026 (0.1.1: frames counted from power on with the console drive's boot, #832),
 *                  15-12-2026
 *    Author:       Sebastian Toyos
 *
 *    Why: before #791 the call masked IREG1 with 7FH, so P2MD 11 went out as 01 (255-byte mode) and port 2's
 *    bytes came back; a disc built with SMPC_INTBACK_P2MD_CONTROL sends as the call did before #791 and must
 *    show them in the 0-byte shot too.
 *
 *    A shot, as smpc_intback_raw's: every interrupt of the CPU masked, the SMPC's unmasked in the SCU (IMS), so
 *    its requests are seen in IST and no handler runs. At TVSTAT's VBLANK going from 0 to 1 (ST-058-R2, TVSTAT,
 *    p. 21) INTBACK goes out through smpc_smc_intback_call: IREG0 01H (the status), IREG1 the variant's, IREG2 F0H
 *    (ST-169-R1 p. 38). The status comes as an SMPC interrupt; then a continue (IREG0 bit 7 reversed at each one,
 *    p. 50) asks for the next batch, for as long as the SR says more remain (NPE, bit 5, p. 49), up to BATCHES_MAX;
 *    then a break (IREG0 bit 6) and SF waited back to 0.
 *
 *    The answer, read from the SCI by smpc_intback_p2md.py: the two ports each hold a 6P multitap of six pads, so
 *    the result is port 1's 19 bytes and port 2's 19 (figure 3.10, p. 62: the port's status byte, 16H for the 6P
 *    multitap, table 3.21; then each tap's peripheral ID and data, and a digital pad's are 02H and 2 bytes, table
 *    3.10, p. 76), 38 bytes against a batch's 32 OREGs. With port 2 in 15-byte mode, the 6P multitap's (table 3.9,
 *    p. 73) the first batch is full (NPE) and a second brings the rest; with port 2 in 0-byte mode its data is left
 *    out (figure 3.11, p. 63) and port 1's 19 bytes are the whole result.
 */

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

#include <janus.h>

#define VERSION			"smpc_intback_p2md 0.1.0 (#791)"

// ---------- The SMPC (ST-169-R1) ----------
#define IREG0_STATUS		0x01
// IREG1: P2MD P2MD P1MD P1MD PEN 0 OPE 0 (p. 37, figure 3.8 p. 59). 0AH: P2MD 00 (15-byte), P1MD 00 (15-byte), the
// mode the manual gives the 6P multitap (table 3.9, p. 73), PEN, OPE (not optimized, as Janus's own INTBACK). CAH: P2MD
// 11 (0-byte), the rest the same.
#define IREG1_P2_15		0x0A
#define IREG1_P2_0BYTE		0xCA
#define IREG2_INTBACK		0xF0
// IREG0 after the status: bit 7 reversed is a continue (INTBACK wrote it at 0), bit 6 a break (p. 50).
#define IREG0_CONTINUE		0x80
#define IREG0_BREAK		0x40
// SF's bit 0: 1 while a command runs (2.2, p. 13).
#define SF_BUSY			0x01
// SR's interrupt mask at its highest, I3-I0 at 15 (SH7604 hardware manual, 2.1.2, p. 16).
#define MASK_ALL		15
// SR's bit 5, NPE: peripheral data remain, a continue gives them (p. 49).
#define SR_NPE			0x20
// The mask the call applied to IREG1 before #791, so P2MD 11 went out as 01.
#define IREG1_MASK_BEFORE_791	0x7F
// What smpc_intback_p2md.py reads: the SCI's lines start with this.
#define PREFIX			"p2md: "

// ---------- The waits ----------
// The status comes about 300 us after the issue (p. 17; 261-301 us measured on the console, #744): 5 ms is plenty.
#define STATUS_WAIT_US		5000
#define US_PER_MS		1000
// A batch of pads comes from V-BLANK-OUT (p. 17), at most a field after the issue; two fields given.
#define BATCH_WAIT_FIELDS	2
// SF back to 0 after the break: two fields given.
#define END_WAIT_FIELDS		2

// ---------- What is kept ----------
// The batches after the status kept, at most.
#define BATCHES_MAX		3
// The shots: port 2 in 15-byte mode, then in 0-byte mode.
#define VARIANTS		2
// The fields waited before the first shot, for the pads smpc_intback_p2md.py sets at frame 980 (the SDK's discs start
// near frame 855): 300 fields leave 100 frames over, and the run stops on the last line.
#define START_FIELDS		300
// The OREGs of a peripheral batch shown: all of OREG0-31.
#define OREGS_SHOWN		32

// ---------- The command ----------
// INTBACK through the library, or as it was before #791 when built with SMPC_INTBACK_P2MD_CONTROL.
static void
_intback_send(uint8_t ireg1)
{
#ifdef SMPC_INTBACK_P2MD_CONTROL
	const uint8_t iregs[] = { IREG0_STATUS, (uint8_t)(ireg1 & IREG1_MASK_BEFORE_791), IREG2_INTBACK };
	smpc_smc_send(SMPC_SMC_INTBACK, iregs, sizeof(iregs));
#else
	(void)smpc_smc_intback_call(IREG0_STATUS, ireg1);
#endif
}

typedef struct {
	uint8_t ireg1;
	const char *name;
	bool status;		// the status's interrupt came
	uint8_t status_sr;
	uint32_t batches;	// peripheral batches that came, kept or not
	uint8_t sr[BATCHES_MAX];
	uint8_t oreg[BATCHES_MAX][OREGS_SHOWN];
	bool stuck;		// SF still 1 after the break
} variant_t;

static variant_t _variants[VARIANTS] = {
	{ .ireg1 = IREG1_P2_15, .name = "p2 15-byte" },
	{ .ireg1 = IREG1_P2_0BYTE, .name = "p2 0-byte" }
};

// The FRT's 16-bit count, followed past its wrap.
typedef struct {
	uint16_t last;
	uint32_t ticks;
} span_t;

static span_t _span;
static uint32_t _field_ticks;
static uint32_t _ticks_1ms;

static uint32_t
_now(void)
{
	const uint16_t now = cpu_frt_count_get();

	_span.ticks += (uint16_t)(now - _span.last);
	_span.last = now;

	return _span.ticks;
}

// The next V-BLANK-IN's tick: VBLANK read 0, then 1.
static uint32_t
_vblank_in_edge(void)
{
	while (vdp2_tvmd_vblank_in()) {
		_now();
	}
	while (!vdp2_tvmd_vblank_in()) {
		_now();
	}

	return _now();
}

static void
_smpc_request_clear(void)
{
	scu_ic_status_chg(~SCU_IC_IST_SYSTEM_MANAGER, SCU_IC_IST_NONE);
}

// Waits for the SMPC's interrupt request, at most `ticks`: whether it came.
static bool
_request_wait(uint32_t ticks)
{
	const uint32_t start = _now();

	while ((scu_ic_status_get() & SCU_IC_IST_SYSTEM_MANAGER) == 0) {
		if ((_now() - start) >= ticks) {
			return false;
		}
	}

	return true;
}

static bool
_sf_wait(uint32_t ticks)
{
	const uint32_t start = _now();

	while ((MEMORY_READ(8, SMPC(SF)) & SF_BUSY) != 0) {
		if ((_now() - start) >= ticks) {
			return false;
		}
	}

	return true;
}

static void
_shot(variant_t *v)
{
	v->status = false;
	v->status_sr = 0;
	v->batches = 0;
	v->stuck = false;

	(void)_sf_wait(END_WAIT_FIELDS * _field_ticks);
	(void)_vblank_in_edge();

	_smpc_request_clear();

	_intback_send(v->ireg1);

	const uint32_t status_ticks = ((STATUS_WAIT_US * _ticks_1ms) + (US_PER_MS - 1)) / US_PER_MS;

	if (_request_wait(status_ticks)) {
		v->status = true;
		v->status_sr = MEMORY_READ(8, SMPC(SR));

		uint8_t sr = v->status_sr;
		uint8_t toggle = IREG0_CONTINUE;

		// A continue for the first batch of pads whatever the status's SR says (smpc_intback_when got them so on
		// the console), then one for each batch the SR says remains (NPE, p. 49).
		for (bool first = true; first || ((sr & SR_NPE) != 0); first = false) {
			_smpc_request_clear();
			MEMORY_WRITE(8, IREG(0), toggle);
			toggle ^= IREG0_CONTINUE;

			if (!_request_wait(BATCH_WAIT_FIELDS * _field_ticks)) {
				break;
			}

			sr = MEMORY_READ(8, SMPC(SR));

			if (v->batches < BATCHES_MAX) {
				v->sr[v->batches] = sr;
				for (uint32_t i = 0; i < OREGS_SHOWN; i++) {
					v->oreg[v->batches][i] = MEMORY_READ(8, OREG(i));
				}
			}
			v->batches++;

			if (v->batches > BATCHES_MAX) {
				break;
			}
		}
	}

	_smpc_request_clear();
	MEMORY_WRITE(8, IREG(0), IREG0_BREAK);

	if (!_sf_wait(END_WAIT_FIELDS * _field_ticks)) {
		v->stuck = true;
	}

	_smpc_request_clear();
}

// The OREGs of one batch as 2 * OREGS_SHOWN lowercase hex characters.
static void
_oreg_hex(char *out, const uint8_t *oreg)
{
	for (uint32_t i = 0; i < OREGS_SHOWN; i++) {
		snprintf(&out[i * 2], 3, "%02x", oreg[i]);
	}
}

int
main(void)
{
	// The display on, or TVSTAT's VBLANK never reads 0: it is only valid with TVMD's DISP at 1 and with DISP at 0 it
	// always reads 1 (ST-058-R2, TVSTAT 180004H). Janus starts with DISP at 0 and sets it from its shadow registers at
	// vdp2_sync().
	vdp2_tvmd_display_set();
	vdp2_sync();
	vdp2_sync_wait();

	printf(PREFIX "%s\n", VERSION);

	_ticks_1ms = cpu_frt_count_1ms_get();

	const uint8_t level = cpu_intc_mask_get();

	_span.last = cpu_frt_count_get();
	_span.ticks = 0;

	// The SMPC's request let into IST, never to a handler: the CPU's mask at 15 while the shots run.
	cpu_intc_mask_set(MASK_ALL);
	scu_ic_mask_chg(~SCU_IC_MASK_SYSTEM_MANAGER, SCU_IC_MASK_NONE);

	for (uint32_t field = 0; field < START_FIELDS; field++) {
		(void)_vblank_in_edge();
	}

	const uint32_t first = _vblank_in_edge();

	_field_ticks = _vblank_in_edge() - first;

	for (uint32_t k = 0; k < VARIANTS; k++) {
		_shot(&_variants[k]);
	}

	_smpc_request_clear();
	scu_ic_mask_chg(SCU_IC_MASK_ALL, SCU_IC_MASK_SYSTEM_MANAGER);
	cpu_intc_mask_set(level);

	for (uint32_t k = 0; k < VARIANTS; k++) {
		const variant_t * const v = &_variants[k];

		printf(PREFIX "v%lu ireg1 %02x st %d sr %02x batches %lu stuck %d\n", (unsigned long)k, v->ireg1,
		    v->status ? 1 : 0, v->status_sr, (unsigned long)v->batches, v->stuck ? 1 : 0);

		const uint32_t kept = (v->batches < BATCHES_MAX) ? v->batches : BATCHES_MAX;

		for (uint32_t j = 0; j < kept; j++) {
			char hex[(2 * OREGS_SHOWN) + 1];

			_oreg_hex(hex, v->oreg[j]);
			printf(PREFIX "v%lu b%lu sr %02x oreg %s\n", (unsigned long)k, (unsigned long)(j + 1), v->sr[j], hex);
		}
	}

	printf(PREFIX "done\n");

	while (true) {
	}

	return 0;
}

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224);
	vdp2_scrn_back_color_set(VDP2_VRAM_ADDR(3, 0x01FFFE), RGB1555(1, 0, 0, 0));
	vdp2_tvmd_display_set();
}