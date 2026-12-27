/**
 *    Name:         ope0.c
 *    Description:  When an optimized INTBACK is answered (#826). libsgl sends one (the pads alone, IREG0 00H, IREG1
 *                  08H) at V-BLANK-IN; ST-169-R1 p. 56 issues an optimized one from 300 us after V-BLANK-IN, before
 *                  V-BLANK-OUT, so of probe.h's three points only +600 us is inside that window: V-BLANK-IN is the
 *                  question, +600 us the reference. The control is -300 us: the console's #426 run
 *                  (tests/intback_display) answered an optimized INTBACK about 1 ms before the next V-BLANK-IN, and
 *                  one sent later than that point (line 222, 218 to 220 us before V-BLANK-IN) 453 us after the
 *                  command, past V-BLANK-IN, p. 50's time over. So the answers at -300 us must be counted LATE: if they are
 *                  not, the late column proves nothing.
 *                  The console's run (16-12-2026) gave no answer there at all, so its late column never counted: what
 *                  it did give and what was decided are in docs/decisions.md (#826). The text below the table is the
 *                  prediction, as the disc that ran it showed it.
 *    Version:      0.1.1
 *    Created:      16-12-2026
 *    Modified:     27-12-2026 (0.1.1: line 222 is 218 to 220 us before V-BLANK-IN, not 127,
 *                  cheviman/saturn-chevoz#287), 16-12-2026
 *    Author:       Sebastian Toyos
 *
 *    A shot. Every interrupt of the CPU masked for the whole run, the SMPC's unmasked in the SCU (IMS), so its
 *    requests are seen in IST and no handler runs: the V-BLANK-IN edge is TVSTAT's VBLANK going from 0 to 1
 *    (ST-058-R2, TVSTAT, p. 21), timed on the FRT. At the case's point: SF to 1, IREG0 00H, IREG1 08H (PEN 1,
 *    OPE 0, both ports 15-byte), IREG2 F0H, COMREG INTBACK (p. 38). The answer is an SMPC interrupt: OREG0-3 are
 *    port 1's status, ID and two bytes (figure 3.14, p. 67) and SR says what remains (p. 43). Its time is taken
 *    from the V-BLANK-IN that follows the issue, negative before it; at it or past it is LATE. Then a break
 *    (IREG0 bit 6, p. 50) and SF waited back to 0. Each case counts the shots, the ones with port 1's pad, the
 *    late ones, the ones with no answer, the ones that found SF busy and the ones that left it at 1.
 *
 *    Two runs. Rotating: the three points in main.c's order, so a drift falls on all three alike. Steady: each
 *    point ROUNDS shots in a row, one a field as libsgl sends it (every other field at -300 us, whose answer comes
 *    after the next V-BLANK-IN): p. 56's optimization measures a collection to place the next ones, so what a shot
 *    gets depends on the ones before it. A standard pad goes in port 1.
 */

#include "probe.h"

#define VERSION			"smpc_intback_when_ope0 0.1.0 (#826)"

// libsgl's INTBACK (_sgl_intback): no status, the acquisition time optimized, both ports 15-byte.
#define IREG0_NO_STATUS		0x00
#define IREG1_SGL			0x08

// ---------- The runs ----------
#define RUNS			2
#define RUN_ROTATING		0
#define RUN_STEADY		1

typedef struct {
	uint32_t shots;
	uint32_t answers;
	uint32_t pad;
	uint32_t late;
	uint32_t none;
	uint32_t busy_before;
	uint32_t stuck;
	int32_t us_min;
	int32_t us_max;
	uint8_t pad_oreg[PAD_KEPT];
	uint8_t sr;
} tally_t;

static tally_t _tally[RUNS][CASES];

static void
_shot(uint32_t run, case_t c)
{
	tally_t * const t = &_tally[run][c];

	t->shots++;

	if ((MEMORY_READ(8, SMPC(SF)) & SF_BUSY) != 0) {
		t->busy_before++;
		(void)_sf_wait(END_WAIT_FIELDS * _field_ticks);
	}

	const uint32_t edge = _vblank_in_edge();
	const uint32_t deadline = edge + _field_ticks;

	_point_wait(c, edge);

	_smpc_request_clear();

	MEMORY_WRITE(8, SMPC(SF), SF_BUSY);
	MEMORY_WRITE(8, IREG(0), IREG0_NO_STATUS);
	MEMORY_WRITE(8, IREG(1), IREG1_SGL);
	MEMORY_WRITE(8, IREG(2), IREG2_INTBACK);
	MEMORY_WRITE(8, SMPC(COMREG), SMPC_SMC_INTBACK);

	if (_request_wait(PAD_WAIT_FIELDS * _field_ticks)) {
		const uint32_t answer = _now();
		const int32_t from = (int32_t)(answer - deadline);

		for (uint32_t i = 0; i < PAD_KEPT; i++) {
			t->pad_oreg[i] = MEMORY_READ(8, OREG(i));
		}
		t->sr = MEMORY_READ(8, SMPC(SR));

		const int32_t us = from * (int32_t)US_PER_MS / (int32_t)_ticks_1ms;

		t->answers++;
		if (t->answers == 1) {
			t->us_min = us;
			t->us_max = us;
		}
		if (us < t->us_min) {
			t->us_min = us;
		}
		if (us > t->us_max) {
			t->us_max = us;
		}
		if (from >= 0) {
			t->late++;
		}
		if ((t->pad_oreg[0] == PORT_DIRECT_VALUE) && (t->pad_oreg[1] != ID_NONE)) {
			t->pad++;
		}
		_smpc_request_clear();
	} else {
		t->none++;
	}

	MEMORY_WRITE(8, IREG(0), IREG0_BREAK);

	if (!_sf_wait(END_WAIT_FIELDS * _field_ticks)) {
		t->stuck++;
	}

	_smpc_request_clear();
}

static void
_table(void)
{
	char line[64];

	dbgio_printf(CLEAR AT(1, 1) VERSION "\n");
	dbgio_printf("field %lu ticks, 1 ms %lu\n\n", (unsigned long)_field_ticks, (unsigned long)_ticks_1ms);
	dbgio_printf("case   shot pad late none bsy stk\n");
	printf("intback_ope0: field %lu 1ms %lu\n", (unsigned long)_field_ticks, (unsigned long)_ticks_1ms);

	for (uint32_t run = 0; run < RUNS; run++) {
		const char * const name = (run == RUN_ROTATING) ? "rotating" : "steady";

		dbgio_printf("%s\n", name);
		printf("intback_ope0: %s\n", name);

		for (uint32_t c = 0; c < CASES; c++) {
			const tally_t * const t = &_tally[run][c];

			snprintf(line, sizeof(line), "%-6s %4lu %3lu %4lu %4lu %3lu %3lu", _case_names[c],
			    (unsigned long)t->shots, (unsigned long)t->pad, (unsigned long)t->late, (unsigned long)t->none,
			    (unsigned long)t->busy_before, (unsigned long)t->stuck);
			dbgio_printf("%s\n", line);
			printf("intback_ope0: %s\n", line);
		}
	}

	dbgio_printf("\nus from next VBI, last pad and SR\n");
	for (uint32_t run = 0; run < RUNS; run++) {
		const char tag = (run == RUN_ROTATING) ? 'r' : 's';

		for (uint32_t c = 0; c < CASES; c++) {
			const tally_t * const t = &_tally[run][c];
			const uint8_t * const p = t->pad_oreg;

			snprintf(line, sizeof(line), "%c %-6s %ld..%ld %02x%02x%02x%02x %02x", tag, _case_names[c],
			    (long)t->us_min, (long)t->us_max, p[0], p[1], p[2], p[3], t->sr);
			dbgio_printf("%s\n", line);
			printf("intback_ope0: %s\n", line);
		}
	}

	dbgio_printf("\np.56: +600 inside, others outside\n");
	dbgio_printf("control: -300us late 30\n");
	_screen_show();
}

int
main(void)
{
	dbgio_init();
	dbgio_dev_default_init(DBGIO_DEV_VDP2_ASYNC);
	dbgio_dev_font_load();
	dbgio_printf(CLEAR AT(1, 1) VERSION "\n\nrunning: about 10 s\n");
	_screen_show();

	_ticks_1ms = cpu_frt_count_1ms_get();

	const uint8_t level = cpu_intc_mask_get();

	// The SMPC's request let into IST, never to a handler: the CPU's mask stays at 15 while the probe runs.
	cpu_intc_mask_set(MASK_ALL);
	scu_ic_mask_chg(~SCU_IC_MASK_SYSTEM_MANAGER, SCU_IC_MASK_NONE);

	_span.last = cpu_frt_count_get();
	_span.ticks = 0;

	const uint32_t first = _vblank_in_edge();
	_field_ticks = _vblank_in_edge() - first;

	// The rotating run, the order turned by one each round and reversed every three rounds.
	for (uint32_t round = 0; round < ROUNDS; round++) {
		for (uint32_t i = 0; i < CASES; i++) {
			_shot(RUN_ROTATING, _case_at(round, i));
		}
	}

	// The steady run: each case ROUNDS times in a row, at the same point as libsgl sends its INTBACK every frame.
	for (uint32_t c = 0; c < CASES; c++) {
		for (uint32_t round = 0; round < ROUNDS; round++) {
			_shot(RUN_STEADY, (case_t)c);
		}
	}

	_smpc_request_clear();
	scu_ic_mask_chg(SCU_IC_MASK_ALL, SCU_IC_MASK_SYSTEM_MANAGER);
	cpu_intc_mask_set(level);

	_table();
	printf("intback_ope0: done\n");

	for (;;) {
		vdp2_sync();
		vdp2_sync_wait();
	}

	return 0;
}