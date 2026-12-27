/**
 *    Name:         main.c
 *    Description:  The INTBACK's batches as the SMPC gives them (#752): on the console a pad on port 2 read as
 *                  nothing connected (F0H) with Janus's collection when a 3D pad was on port 1, and read right with
 *                  port 1 empty or with a standard pad on it. The disc sends INTBACK at V-BLANK-IN, as Janus does,
 *                  and shows every batch it gets back raw: the SR and the first OREGs of each peripheral batch.
 *                  Two port modes, one under the other: both ports 255-byte (Janus's IREG1) and both 15-byte.
 *                  On the screen for a console run through SAROO, refreshed every pass so a pad plugged in or a
 *                  mode switch flipped shows; on the SCI once for the native.
 *    Version:      0.2.0
 *    Created:      13-12-2026
 *    Modified:     26-12-2026 (0.2.0: the ports in 0-byte mode and the 32 OREGs, cheviman/saturn-chevoz#276)
 *    Author:       Sebastian Toyos
 *
 *    A shot, as smpc_intback_when's: every interrupt of the CPU masked, the SMPC's unmasked in the SCU (IMS), so
 *    its requests are seen in IST and no handler runs. At TVSTAT's VBLANK going from 0 to 1 (ST-058-R2, TVSTAT,
 *    p. 21): SF to 1, IREG0 01H (the status), IREG1 the variant's, IREG2 F0H, COMREG INTBACK (ST-169-R1 p. 38).
 *    The status comes as an SMPC interrupt; then a continue (IREG0 bit 7 reversed at each one, p. 50) asks for the
 *    next batch, for as long as the SR says more remain (NPE, bit 5, p. 49), up to BATCHES_MAX; then a break
 *    (IREG0 bit 6) and SF waited back to 0.
 *
 *    The answer read on the screen: where port 2's status byte is (in the batch after port 1's bytes, in a batch of
 *    its own, or not at all), with a 3D pad on port 1 and a pad on port 2. The control is a standard pad on port 1
 *    with the same pad on port 2, which Janus reads right on the console: both ports' bytes must show.
 */

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

#include <janus.h>

#define VERSION			"smpc_intback_raw 0.2.0 (#752)"

// ---------- The SMPC (ST-169-R1) ----------
#define IREG0_STATUS		0x01
// IREG1: P2MD P2MD P1MD P1MD PEN 0 OPE 0 (p. 38). 5AH: both ports 255-byte, PEN, OPE (not optimized), Janus's
// (smpc_peripheral.c). 0AH: both ports 15-byte, the rest the same.
#define IREG1_255		0x5A
#define IREG1_15		0x0A
#define IREG2_INTBACK		0xF0
// IREG0 after the status: bit 7 reversed is a continue (INTBACK wrote it at 0), bit 6 a break (p. 50).
#define IREG0_CONTINUE		0x80
#define IREG0_BREAK		0x40
// SF's bit 0: 1 while a command runs (2.2, p. 13).
#define SF_BUSY			0x01
// SR's bit 5, NPE: peripheral data remain, a continue gives them (p. 49).
#define SR_NPE			0x20

// ---------- The waits ----------
// The status comes about 300 us after the issue (p. 17; 261-301 us measured on the console, #744): 5 ms is plenty.
#define STATUS_WAIT_US		5000
#define US_PER_MS		1000
// A batch of pads comes from V-BLANK-OUT (p. 17), at most a field after the issue; two fields given.
#define BATCH_WAIT_FIELDS	2
// SF back to 0 after the break: two fields given.
#define END_WAIT_FIELDS		2

// ---------- What is kept ----------
// The batches after the status kept, at most; a fourth is counted but not kept.
#define BATCHES_MAX		3
// The OREGs of a peripheral batch shown: two rows of eight cover a 3D pad's 8 bytes and a pad's 4 after them.
#define OREGS_SHOWN		16
// Every OREG kept: past a shorter result, what they hold is one of cheviman/saturn-chevoz#276's questions.
#define OREGS_ALL		32
#define OREGS_ROW		8
#define VARIANTS		5
// The first two are 0.1.0's, page 1; page 2 has the ports in 0-byte mode.
#define VARIANTS_PAGE_1		2
#define PAGE_PASSES		64
#define MASK_ALL		15
// The passes before the SCI lines go out once, for the native: a second's worth.
#define SCI_PASS		30

// ---------- The screen ----------
#define STRINGIFY_(x)		#x
#define STRINGIFY(x)		STRINGIFY_(x)
#define AT(row, col)		"\x1b[" STRINGIFY(row) ";" STRINGIFY(col) "H"
#define CLEAR			"\x1b[2J"
#define LINE_SIZE		64

typedef struct {
	uint8_t ireg1;
	const char *name;
	bool status;		// the status's interrupt came
	uint8_t status_sr;
	uint32_t batches;	// peripheral batches that came, kept or not
	bool more;		// the last batch kept still had NPE set
	uint8_t sr[BATCHES_MAX];
	uint8_t oreg[BATCHES_MAX][OREGS_ALL];
	bool stuck;		// SF still 1 after the break
} variant_t;

static variant_t _variants[VARIANTS] = {
	{ .ireg1 = IREG1_255, .name = "255-byte (janus)" },
	{ .ireg1 = IREG1_15, .name = "15-byte" },
	// IREG1's P2MD (bits 7-6) and P1MD (bits 5-4) at 11B, 0-byte mode (ST-169-R1, INTBACK's IREG1).
	{ .ireg1 = IREG1_15 | 0xC0, .name = "p2 0-byte" },
	{ .ireg1 = IREG1_15 | 0x30, .name = "p1 0-byte" },
	{ .ireg1 = IREG1_15 | 0xF0, .name = "both 0-byte" }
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
	v->more = false;
	v->stuck = false;

	(void)_sf_wait(END_WAIT_FIELDS * _field_ticks);
	(void)_vblank_in_edge();

	_smpc_request_clear();

	MEMORY_WRITE(8, SMPC(SF), SF_BUSY);
	MEMORY_WRITE(8, IREG(0), IREG0_STATUS);
	MEMORY_WRITE(8, IREG(1), v->ireg1);
	MEMORY_WRITE(8, IREG(2), IREG2_INTBACK);
	MEMORY_WRITE(8, SMPC(COMREG), SMPC_SMC_INTBACK);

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
				for (uint32_t i = 0; i < OREGS_ALL; i++) {
					v->oreg[v->batches][i] = MEMORY_READ(8, OREG(i));
				}
			}
			v->batches++;

			if (v->batches > BATCHES_MAX) {
				v->more = (sr & SR_NPE) != 0;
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

// One row of a batch's OREGs, from `first`.
static void
_row(char *line, size_t size, const uint8_t *oreg, uint32_t first)
{
	const uint8_t *o = &oreg[first];

	snprintf(line, size, "  %02x %02x %02x %02x %02x %02x %02x %02x", o[0], o[1], o[2], o[3], o[4], o[5], o[6],
	    o[7]);
}

// Page 2: a variant in six rows, its first batch's 32 OREGs eight a row, with the SR's low nibble the port modes.
static void
_show_zero(bool sci)
{
	char line[LINE_SIZE];

	dbgio_printf(CLEAR AT(1, 1) VERSION "  2/2\n");
	dbgio_printf("0-byte ports: SR and OREG0-31\n");

	for (uint32_t k = VARIANTS_PAGE_1; k < VARIANTS; k++) {
		const variant_t * const v = &_variants[k];

		snprintf(line, sizeof(line), "%s %02x st %s %02x b %lu sr %02x%s", v->name, v->ireg1, v->status ? "ok" : "NO",
		    v->status_sr, (unsigned long)v->batches, (v->batches > 0) ? v->sr[0] : 0, v->stuck ? " STUCK" : "");
		dbgio_printf("\n%s\n", line);
		if (sci) {
			printf("intback_raw: %s\n", line);
		}
		for (uint32_t first = 0; (v->batches > 0) && (first < OREGS_ALL); first += OREGS_ROW) {
			_row(line, sizeof(line), v->oreg[0], first);
			dbgio_printf("%s\n", line);
			if (sci) {
				printf("intback_raw: %s\n", line);
			}
		}
	}

	dbgio_flush();
	vdp2_sync();
	vdp2_sync_wait();
}

static void
_show(bool sci)
{
	char line[LINE_SIZE];

	dbgio_printf(CLEAR AT(1, 1) VERSION "  1/2\n");
	dbgio_printf("p1 3D pad + p2 pad: where is p2?\n");

	for (uint32_t k = 0; k < VARIANTS_PAGE_1; k++) {
		const variant_t * const v = &_variants[k];
		const uint32_t kept = (v->batches < BATCHES_MAX) ? v->batches : BATCHES_MAX;

		snprintf(line, sizeof(line), "%s ireg1 %02x", v->name, v->ireg1);
		dbgio_printf("\n%s\n", line);
		if (sci) {
			printf("intback_raw: %s\n", line);
		}

		snprintf(line, sizeof(line), "st %s sr %02x batches %lu%s%s", v->status ? "ok" : "NO", v->status_sr,
		    (unsigned long)v->batches, v->more ? " more" : "", v->stuck ? " STUCK" : "");
		dbgio_printf("%s\n", line);
		if (sci) {
			printf("intback_raw: %s\n", line);
		}

		for (uint32_t b = 0; b < kept; b++) {
			snprintf(line, sizeof(line), " b%lu sr %02x", (unsigned long)(b + 1), v->sr[b]);
			dbgio_printf("%s\n", line);
			if (sci) {
				printf("intback_raw: %s\n", line);
			}
			for (uint32_t first = 0; first < OREGS_SHOWN; first += OREGS_ROW) {
				_row(line, sizeof(line), v->oreg[b], first);
				dbgio_printf("%s\n", line);
				if (sci) {
					printf("intback_raw: %s\n", line);
				}
			}
		}
	}

	dbgio_flush();
	vdp2_sync();
	vdp2_sync_wait();
}

int
main(void)
{
	dbgio_init();
	dbgio_dev_default_init(DBGIO_DEV_VDP2_ASYNC);
	dbgio_dev_font_load();
	dbgio_printf(CLEAR AT(1, 1) VERSION "\n");
	dbgio_flush();
	vdp2_sync();
	vdp2_sync_wait();

	printf("%s\n", VERSION);

	_ticks_1ms = cpu_frt_count_1ms_get();

	const uint8_t level = cpu_intc_mask_get();

	_span.last = cpu_frt_count_get();
	_span.ticks = 0;

	for (uint32_t pass = 0;; pass++) {
		// The SMPC's request let into IST, never to a handler: the CPU's mask at 15 while the shots run.
		cpu_intc_mask_set(MASK_ALL);
		scu_ic_mask_chg(~SCU_IC_MASK_SYSTEM_MANAGER, SCU_IC_MASK_NONE);

		if (pass == 0) {
			const uint32_t first = _vblank_in_edge();
			_field_ticks = _vblank_in_edge() - first;
		}

		for (uint32_t k = 0; k < VARIANTS; k++) {
			_shot(&_variants[k]);
		}

		_smpc_request_clear();
		scu_ic_mask_chg(SCU_IC_MASK_ALL, SCU_IC_MASK_SYSTEM_MANAGER);
		cpu_intc_mask_set(level);

		const bool sci = (pass == SCI_PASS);

		if (sci) {
			_show(true);
			_show_zero(true);
		} else if (((pass / PAGE_PASSES) & 1) == 0) {
			_show(false);
		} else {
			_show_zero(false);
		}
		if (sci) {
			printf("intback_raw: done\n");
		}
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
