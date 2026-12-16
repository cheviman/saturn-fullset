/**
 *    Name:         main.c
 *    Description:  When INTBACK may go out (#744): ST-169-R1 p. 17 prohibits any command for 300 us from V-BLANK-IN
 *                  and has INTBACK issued after them; p. 56, for a collection without time optimization (Janus's),
 *                  has it from 300 us before V-BLANK-IN. Janus sends it in its VBLANK-IN handler. The disc sends
 *                  INTBACK for the status and the pads at three points and counts what comes back: 300 us before
 *                  V-BLANK-IN, at V-BLANK-IN, and 600 us after it (the control: inside both pages' windows). Printed
 *                  on the screen for a console run through SAROO, and on the SCI for the native.
 *    Version:      0.1.0
 *    Created:      13-12-2026
 *    Modified:     16-12-2026
 *    Author:       Sebastian Toyos
 *
 *    A shot. Every interrupt of the CPU masked for the whole shot, the SMPC's unmasked in the SCU (IMS), so its
 *    requests are seen in IST and no handler runs: the V-BLANK-IN edge is TVSTAT's VBLANK going from 0 to 1
 *    (ST-058-R2, TVSTAT, p. 21), timed on the FRT. At the case's point: SF to 1, IREG0 01H (the status), IREG1 5AH
 *    (both ports in 255-byte mode, PEN 1, OPE 1: not optimized, as Janus asks), IREG2 F0H, COMREG INTBACK (p. 38). The status is an SMPC interrupt about 300 us after the issue (p. 17); its OREG1-7 are the RTC
 *    (p. 39). Then a continue (IREG0 bit 7 reversed, p. 50) asks for the pads, which come from V-BLANK-OUT (p. 17)
 *    as a second interrupt; then a break (IREG0 bit 6, p. 50) and SF waited back to 0. Each case counts the shots
 *    with a status, with an RTC whose digits are a date, with port 1's pad, and the ones that left SF at 1.
 *
 *    The cases go in a rotating order, each in every position as often (the order turned by one each round and
 *    reversed every three rounds), so a drift over the run falls on all three alike.
 *
 *    What the pages say the table should be: p. 17, the control all and the other two not (both are inside the
 *    300 us); p. 56, all three all. The control short of all means the probe proves nothing.
 */

#include "probe.h"

#define VERSION			"smpc_intback_when 0.1.0 (#744)"

// INTBACK's parameters as Janus sends them (smpc_peripheral.c): the status, then both ports' data, not optimized.
#define IREG0_STATUS		0x01
#define IREG1_JANUS		0x5A
// IREG0 after the status: bit 7 reversed is a continue (INTBACK wrote it at 0; p. 50).
#define IREG0_CONTINUE		0x80
// The RTC's fields' limits (p. 39): month 1 to C in OREG3's low nibble, day 01 to 31, hours 00 to 23, minutes and
// seconds 00 to 59, in BCD.
#define RTC_MONTH_MAX		0x0C
#define RTC_DAY_MAX		0x31
#define RTC_HOURS_MAX		0x23
#define RTC_MINUTES_MAX		0x59
#define BCD_DIGIT_MAX		9
#define BCD_BYTE_MAX		0x99

// ---------- The waits ----------
// The status comes about 300 us after the issue (p. 17): 5 ms is plenty.
#define STATUS_WAIT_US		5000

// The status's bytes shown: OREG0-7.
#define STATUS_KEPT		8
typedef struct {
	uint32_t shots;
	uint32_t status;
	uint32_t rtc;
	uint32_t pad;
	uint32_t busy_before;
	uint32_t stuck;
	uint32_t status_ticks_min;
	uint32_t status_ticks_max;
	uint8_t status_oreg[STATUS_KEPT];
	uint8_t pad_oreg[PAD_KEPT];
} tally_t;

static tally_t _tally[CASES];

static bool
_bcd_ok(uint8_t v, uint8_t max)
{
	return ((v >> 4) <= BCD_DIGIT_MAX) && ((v & 0x0F) <= BCD_DIGIT_MAX) && (v <= max);
}

// OREG1-7 as a date: BCD digits, a month, a day, hours, minutes, seconds in range.
static bool
_rtc_ok(const uint8_t *oreg)
{
	const uint8_t month = oreg[3] & 0x0F;

	return _bcd_ok(oreg[1], BCD_BYTE_MAX) && _bcd_ok(oreg[2], BCD_BYTE_MAX) && (month >= 1) && (month <= RTC_MONTH_MAX) &&
	    _bcd_ok(oreg[4], RTC_DAY_MAX) && (oreg[4] != 0) && _bcd_ok(oreg[5], RTC_HOURS_MAX) &&
	    _bcd_ok(oreg[6], RTC_MINUTES_MAX) && _bcd_ok(oreg[7], RTC_MINUTES_MAX);
}

static void
_shot(case_t c)
{
	tally_t * const t = &_tally[c];

	t->shots++;

	if ((MEMORY_READ(8, SMPC(SF)) & SF_BUSY) != 0) {
		t->busy_before++;
		(void)_sf_wait(END_WAIT_FIELDS * _field_ticks);
	}

	const uint32_t edge = _vblank_in_edge();

	_point_wait(c, edge);

	_smpc_request_clear();

	MEMORY_WRITE(8, SMPC(SF), SF_BUSY);
	MEMORY_WRITE(8, IREG(0), IREG0_STATUS);
	MEMORY_WRITE(8, IREG(1), IREG1_JANUS);
	MEMORY_WRITE(8, IREG(2), IREG2_INTBACK);
	MEMORY_WRITE(8, SMPC(COMREG), SMPC_SMC_INTBACK);

	const uint32_t issue = _now();

	if (_request_wait(_us_ticks(STATUS_WAIT_US))) {
		const uint32_t took = _now() - issue;

		t->status++;
		if ((t->status == 1) || (took < t->status_ticks_min)) {
			t->status_ticks_min = took;
		}
		if (took > t->status_ticks_max) {
			t->status_ticks_max = took;
		}

		for (uint32_t i = 0; i < STATUS_KEPT; i++) {
			t->status_oreg[i] = MEMORY_READ(8, OREG(i));
		}
		if (_rtc_ok(t->status_oreg)) {
			t->rtc++;
		}

		_smpc_request_clear();
		MEMORY_WRITE(8, IREG(0), IREG0_CONTINUE);

		if (_request_wait(PAD_WAIT_FIELDS * _field_ticks)) {
			for (uint32_t i = 0; i < PAD_KEPT; i++) {
				t->pad_oreg[i] = MEMORY_READ(8, OREG(i));
			}
			if ((t->pad_oreg[0] == PORT_DIRECT_VALUE) && (t->pad_oreg[1] != ID_NONE)) {
				t->pad++;
			}
			_smpc_request_clear();
		}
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
	dbgio_printf("case   shot st  rtc pad bsy stk\n");
	printf("intback_when: field %lu 1ms %lu\n", (unsigned long)_field_ticks, (unsigned long)_ticks_1ms);

	for (uint32_t c = 0; c < CASES; c++) {
		const tally_t * const t = &_tally[c];

		snprintf(line, sizeof(line), "%-6s %4lu %3lu %3lu %3lu %3lu %3lu", _case_names[c], (unsigned long)t->shots,
		    (unsigned long)t->status, (unsigned long)t->rtc, (unsigned long)t->pad,
		    (unsigned long)t->busy_before, (unsigned long)t->stuck);
		dbgio_printf("%s\n", line);
		printf("intback_when: %s\n", line);
	}

	dbgio_printf("\nstatus ticks min-max, last oregs\n");
	for (uint32_t c = 0; c < CASES; c++) {
		const tally_t * const t = &_tally[c];
		const uint8_t * const s = t->status_oreg;
		const uint8_t * const p = t->pad_oreg;

		snprintf(line, sizeof(line), "%-6s %lu-%lu", _case_names[c], (unsigned long)t->status_ticks_min,
		    (unsigned long)t->status_ticks_max);
		dbgio_printf("%s\n", line);
		printf("intback_when: ticks %s\n", line);
		snprintf(line, sizeof(line), " st %02x %02x%02x-%02x-%02x %02x:%02x:%02x", s[0], s[1], s[2], s[3], s[4],
		    s[5], s[6], s[7]);
		dbgio_printf("%s\n", line);
		printf("intback_when: %s %s\n", _case_names[c], line);
		snprintf(line, sizeof(line), " pad %02x %02x %02x %02x", p[0], p[1], p[2], p[3]);
		dbgio_printf("%s\n", line);
		printf("intback_when: %s %s\n", _case_names[c], line);
	}

	dbgio_printf("\np.17: +600 all, others not\np.56: all three all\n");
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

	for (uint32_t round = 0; round < ROUNDS; round++) {
		for (uint32_t i = 0; i < CASES; i++) {
			_shot(_case_at(round, i));
		}
	}

	_smpc_request_clear();
	scu_ic_mask_chg(SCU_IC_MASK_ALL, SCU_IC_MASK_SYSTEM_MANAGER);
	cpu_intc_mask_set(level);

	_table();
	printf("intback_when: done\n");

	for (;;) {
		vdp2_sync();
		vdp2_sync_wait();
	}

	return 0;
}
