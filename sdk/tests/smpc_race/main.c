/**
 *    Name:         main.c
 *    Description:  A program's SMPC commands against the INTBACK Janus sends at VBLANK-IN (#556): SNDOFF and SNDON
 *                  sent at a phase that sweeps across VBLANK-IN, one shot every two fields, while Janus reads the
 *                  pads every field. smpc_race.py reads the native's --events for two commands written to COMREG with
 *                  no SF read at 0 between them. SMPC_RACE_CONTROL sends them as smpc_smc_call did before #556.
 *                  With SMPC_RACE_SLAVE the slave sends them (#745), and its control sends them as smpc_smc_call did
 *                  after #556 and before #745: SF read at 0 and set with the slave's own interrupts masked only.
 *                  With SMPC_RACE_TAIL each shot's SNDOFF ends at VBLANK-IN instead of starting there (#757), and its
 *                  control sends the commands as smpc_smc_call did before #757: OREG31 read after the lock is given
 *                  back.
 *    Version:      0.5.0
 *    Created:      13-12-2026
 *    Modified:     13-12-2026
 *                  13-12-2026 (0.2.0: the slave's sweep, #745)
 *                  14-12-2026 (0.3.0: the tail's sweep, #757)
 *                  15-12-2026 (0.3.1: the tail's control takes SF through raw.h, smpc_smc_wait(true) is gone, #792)
 *                  15-12-2026 (0.3.2: the tail's control sends with smpc_smc_send, not raw.h's take, #806)
 *                  24-12-2026 (0.4.0: the counts on the screen after the sweep, for a console photo, #556)
 *                  30-12-2026 (0.5.0: the slave's tail sweep aims where the master's handler takes SF, and its
 *                  control is held before it reads OREG31, cheviman/saturn-chevoz#388)
 *    Author:       Sebastian Toyos
 *
 *    The race is a few instructions wide: before #556 Janus's wait read SF at 0, then wrote it to 1, and a VBLANK-IN
 *    taken between the two ran Janus's handler, which read SF at 0 too and sent INTBACK; the program's command then
 *    went to COMREG over it. So the shot's phase is swept finer than that: the field's length is measured once on the
 *    FRT (phi/8, 8 of the CPU's cycles a tick), each shot waits for its VBLANK-IN's expected tick plus an offset of
 *    -SHOT_MARGIN_TICKS to +SHOT_MARGIN_TICKS, then 0 to SHOT_SUBSTEPS - 1 turns of a short loop. Each shot's anchor
 *    is a VBLANK-IN seen with every interrupt masked, from TVSTAT's VBLANK bit (ST-058-R2, TVSTAT, p. 21), and the
 *    shot is at the VBLANK-IN after it, with interrupts as the program has them.
 *
 *    The program judges nothing but each command's answer: OREG31 holds the command's code when it ends (ST-169-R1,
 *    OREG31). It prints the shots, the field's length and the answers that weren't their command's.
 *
 *    The slave's sweep (#745): the same shots, timed on the slave's own FRT and TVSTAT, while the master waits and
 *    its VBLANK-IN handler sends INTBACK every field. Masking the slave's interrupts doesn't keep the master's handler
 *    out, so with SF alone both CPUs can read it at 0 and both write COMREG. The master prints the slave's results.
 *
 *    The tail's sweep (#757): the SMPC writes a command's code to OREG31 when it begins the command (ST-169-R1, the
 *    result parameters, p. 21). Between SF read at 0 and the caller's read of OREG31, Janus's VBLANK-IN handler can
 *    take SF and send INTBACK, on the caller's own CPU when the master calls or on the other when the slave does,
 *    and the caller reads INTBACK's code. The window is a few instructions at the command's end, so the shots are
 *    moved by the command's length: one SNDOFF is measured first, from before the call to its return, mid-field and
 *    as the shortest of TAIL_TRIES, and each shot starts that many ticks before its VBLANK-IN's expected tick, plus
 *    the same offsets and turns.
 *
 *    The slave's tail has the INTBACK of the other CPU, which its interrupts don't bring in: the master's handler
 *    takes SF some time after VBLANK-IN, past the sweep's margin, so the slave measures that time too, mid-field
 *    with no command of its own, and its shots end that much later. There is no handler of the slave's to come
 *    between its SF read at 0 and its read of OREG31, and the master's take and COMREG write are longer than those
 *    two reads, so the control is held HELD_TICKS between them, as a caller an interrupt takes there is.
 */

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

#include <janus.h>

#include "../console_probes/probe.h"

// The shot's offset from its VBLANK-IN's expected tick, either side: 48 ticks of 8 cycles, 0.28 to 0.30 us a tick
// (phi 26.8741/28.6364 MHz, ST-169-R1 p. 3, table 1.1), past what TVSTAT's poll and the FRT's wait move a shot by.
#define SHOT_MARGIN_TICKS	48
// The short loop's turns after the tick, so the shots fall between two ticks too.
#define SHOT_SUBSTEPS		4
#define SHOT_COUNT		(((2 * SHOT_MARGIN_TICKS) + 1) * SHOT_SUBSTEPS)

// TVSTAT is polled from this many ticks before an anchor's expected VBLANK-IN (about 0.3 ms): the anchor's poll
// stays short, and so does what --events writes of it.
#define ANCHOR_LEAD_TICKS	1024

// SR's interrupt mask at its highest, I3-I0 at 15 (SH7604 hardware manual, 2.1.2, p. 16).
#define MASK_ALL		15

// SF's bit 0: 1 while a command runs (ST-169-R1, section 2.2's flows).
#define SF_BUSY			0x01

// The tail's calibration: SNDOFFs measured, the shortest kept, so a command that met a collision with the SMPC's own
// tasks (ST-169-R1 gives each command's time as a range for that) doesn't move the sweep.
#define TAIL_TRIES		4

// The slave's tail control: how long it is held between SF's 0 and OREG31, in FRT ticks of 8 cycles. Past the
// master's way from reading SF to writing COMREG, about 120 cycles on the native, and short of the sweep's 96 ticks.
#define HELD_TICKS		64

#if defined(SMPC_RACE_SLAVE) && defined(SMPC_RACE_TAIL) && defined(SMPC_RACE_CONTROL)
#define TAIL_HELD
#endif

// The FRT's 16-bit count, followed past its wrap: read often enough, no gap of 65536 ticks is lost.
typedef struct {
	uint16_t last;
	uint32_t ticks;
} span_t;

static void
_span_start(span_t *span)
{
	span->last = cpu_frt_count_get();
	span->ticks = 0;
}

static uint32_t
_span_now(span_t *span)
{
	const uint16_t now = cpu_frt_count_get();

	span->ticks += (uint16_t)(now - span->last);
	span->last = now;

	return span->ticks;
}

// The next VBLANK-IN's tick: VBLANK read 0, then 1. The caller masks interrupts.
static uint32_t
_vblank_in_edge(span_t *span)
{
	while (vdp2_tvmd_vblank_in()) {
		_span_now(span);
	}
	while (!vdp2_tvmd_vblank_in()) {
		_span_now(span);
	}

	return _span_now(span);
}

#if defined(SMPC_RACE_CONTROL) && defined(SMPC_RACE_TAIL)
// The tail's control, on either CPU: smpc_smc_call as it was after #745 and before #757, SF taken under Janus's lock
// and the lock given back at once (smpc_smc_send), OREG31 read once SF reads 0 again with nothing held. Not raw.h's
// take: its own lock keeps no handler of the other CPU out, and this sweep's SNDON goes out right at VBLANK-IN.
#ifdef TAIL_HELD
// Off while the call's length is measured: the hold is after the command's end, not part of it.
static bool _held;
#endif /* TAIL_HELD */

static uint8_t
_call(uint8_t command)
{
	smpc_smc_send(command, NULL, 0);
	smpc_smc_wait();

#ifdef TAIL_HELD
	if (_held) {
		const uint16_t from = cpu_frt_count_get();

		while ((uint16_t)(cpu_frt_count_get() - from) < HELD_TICKS) {
		}
	}
#endif /* TAIL_HELD */

	return MEMORY_READ(8, OREG(31));
}
#elif defined(SMPC_RACE_CONTROL) && defined(SMPC_RACE_SLAVE)
// The slave's control: smpc_smc_call as it was after #556 and before #745, SF read at 0 and written to 1 with this
// CPU's interrupts masked, and nothing to keep the other CPU out.
static uint8_t
_call(uint8_t command)
{
	volatile uint8_t * const sf = (volatile uint8_t *)SMPC(SF);

	for (;;) {
		while ((*sf & SF_BUSY) != 0) {
		}

		const uint8_t level = cpu_intc_mask_get();

		cpu_intc_mask_set(MASK_ALL);

		const bool free = ((*sf & SF_BUSY) == 0);

		if (free) {
			*sf = SF_BUSY;
		}

		cpu_intc_mask_set(level);

		if (free) {
			break;
		}
	}
	MEMORY_WRITE(8, SMPC(COMREG), command);
	while ((*sf & SF_BUSY) != 0) {
	}

	return MEMORY_READ(8, OREG(31));
}
#elif defined(SMPC_RACE_CONTROL)
// The control: smpc_smc_call as it was before #556, SF read at 0 and written to 1 with interrupts as they are.
static uint8_t
_call(uint8_t command)
{
	volatile uint8_t * const sf = (volatile uint8_t *)SMPC(SF);

	while ((*sf & SF_BUSY) != 0) {
	}
	*sf = SF_BUSY;
	MEMORY_WRITE(8, SMPC(COMREG), command);
	while ((*sf & SF_BUSY) != 0) {
	}

	return MEMORY_READ(8, OREG(31));
}
#else
static uint8_t
_call(uint8_t command)
{
	return smpc_smc_call(command);
}
#endif /* SMPC_RACE_CONTROL */

// The sweep's results, written by the CPU that ran it, read by the master: cache-through, as both CPUs use them.
static volatile uint32_t _sweep_period __uncached;
static volatile uint32_t _sweep_wrong __uncached;
static volatile uint32_t _sweep_done __uncached;

#ifdef SMPC_RACE_TAIL
static volatile uint32_t _sweep_tail __uncached;
#ifdef SMPC_RACE_SLAVE
static volatile uint32_t _sweep_intback __uncached;
#endif /* SMPC_RACE_SLAVE */

// One SNDOFF's length in ticks, from before the call to its return: the shortest of TAIL_TRIES, sent half a field
// after the anchor's VBLANK-IN, where neither VBLANK-IN nor the INTBACK it starts is near.
static uint32_t
_tail_measure(span_t *span, uint32_t anchor, uint32_t period)
{
	while (_span_now(span) < (anchor + (period / 2))) {
	}

	uint32_t shortest = UINT32_MAX;

	for (uint32_t try = 0; try < TAIL_TRIES; try++) {
		const uint32_t start = _span_now(span);

		(void)_call(SMPC_SMC_SNDOFF);

		const uint32_t length = _span_now(span) - start;

		if (length < shortest) {
			shortest = length;
		}
	}

	return shortest;
}

#ifdef SMPC_RACE_SLAVE
// The ticks from VBLANK-IN to the master's handler taking SF, the shortest of TAIL_TRIES fields: SF is read from
// this CPU, which sends nothing meanwhile.
static uint32_t
_intback_measure(span_t *span, uint32_t period)
{
	const volatile uint8_t * const sf = (const volatile uint8_t *)SMPC(SF);

	uint32_t shortest = UINT32_MAX;

	for (uint32_t try = 0; try < TAIL_TRIES; try++) {
		const uint8_t level = cpu_intc_mask_get();

		cpu_intc_mask_set(MASK_ALL);
		const uint32_t edge = _vblank_in_edge(span);
		cpu_intc_mask_set(level);

		while (((*sf & SF_BUSY) == 0) && ((_span_now(span) - edge) < (period / 2))) {
		}

		const uint32_t after = _span_now(span) - edge;

		if (after < shortest) {
			shortest = after;
		}
	}

	return shortest;
}
#endif /* SMPC_RACE_SLAVE */
#endif /* SMPC_RACE_TAIL */

// The shots, on the CPU that calls it: its FRT, TVSTAT and its interrupts as they are.
static void
_sweep(void)
{
	const uint8_t level = cpu_intc_mask_get();
	span_t span;

	// The field's length, between two VBLANK-INs seen with every interrupt masked.
	cpu_intc_mask_set(MASK_ALL);
	_span_start(&span);
	const uint32_t first = _vblank_in_edge(&span);
	const uint32_t period = _vblank_in_edge(&span) - first;
	cpu_intc_mask_set(level);

	cpu_intc_mask_set(MASK_ALL);
	_span_start(&span);
	uint32_t anchor = _vblank_in_edge(&span);
	cpu_intc_mask_set(level);

#ifdef SMPC_RACE_TAIL
	// The shots start one SNDOFF's length early, so that its end, not its start, sweeps across VBLANK-IN.
	uint32_t tail = _tail_measure(&span, anchor, period);

	_sweep_tail = tail;
#ifdef SMPC_RACE_SLAVE
	const uint32_t intback = _intback_measure(&span, period);

	_sweep_intback = intback;
	// Ends at the handler's take of SF instead of at VBLANK-IN.
	tail -= intback;
	// The anchor is a field old again.
	cpu_intc_mask_set(MASK_ALL);
	anchor = _vblank_in_edge(&span);
	cpu_intc_mask_set(level);
#ifdef TAIL_HELD
	_held = true;
#endif /* TAIL_HELD */
#endif /* SMPC_RACE_SLAVE */
#else
	const uint32_t tail = 0;
#endif /* SMPC_RACE_TAIL */

	uint32_t wrong = 0;

	for (uint32_t shot = 0; shot < SHOT_COUNT; shot++) {
		const int32_t offset = (int32_t)(shot / SHOT_SUBSTEPS) - SHOT_MARGIN_TICKS;
		const uint32_t target = (uint32_t)((int32_t)((anchor + period) - tail) + offset);

		while (_span_now(&span) < target) {
		}
		for (uint32_t turn = shot % SHOT_SUBSTEPS; turn != 0; turn--) {
			__asm__ volatile ("");
		}

		if (_call(SMPC_SMC_SNDOFF) != SMPC_SMC_SNDOFF) {
			wrong++;
		}
		if (_call(SMPC_SMC_SNDON) != SMPC_SMC_SNDON) {
			wrong++;
		}

		while (_span_now(&span) < ((anchor + (2 * period)) - ANCHOR_LEAD_TICKS)) {
		}
		cpu_intc_mask_set(MASK_ALL);
		anchor = _vblank_in_edge(&span);
		cpu_intc_mask_set(level);
	}

	_sweep_period = period;
	_sweep_wrong = wrong;
	_sweep_done = 1;
}

// The disc's name, and what the page says its wrong answers must be. The control of #556 and the slave's (#745) show
// their dual issues in the native's --events alone, so the page asks nothing of them.
#ifdef SMPC_RACE_SLAVE
#define PAGE_CPU		"slave"
#else
#define PAGE_CPU		"master"
#endif /* SMPC_RACE_SLAVE */
#ifdef SMPC_RACE_TAIL
#define PAGE_SWEEP		"tail"
#else
#define PAGE_SWEEP		"start"
#endif /* SMPC_RACE_TAIL */
#ifndef SMPC_RACE_CONTROL
#define PAGE_KIND		""
#define PAGE_MUST		"must be 0"
#elif defined(SMPC_RACE_TAIL)
#define PAGE_KIND		" control"
#define PAGE_MUST		"must be more than 0"
#else
#define PAGE_KIND		" control"
#define PAGE_MUST		"any count"
#endif /* !SMPC_RACE_CONTROL */

// What a photo of the console reads (#556). It starts after the sweep and its lines on the SCI, so the text screen's
// work is in no shot.
static void
_page(void)
{
	probe_video_init();
	probe_begin("smpc_race 0.5.0 (#556)");
	probe_line("%s, %s%s", PAGE_CPU, PAGE_SWEEP, PAGE_KIND);
	probe_line("shots %lu, period %lu ticks", (unsigned long)SHOT_COUNT, (unsigned long)_sweep_period);
	probe_line("wrong %lu, %s", (unsigned long)_sweep_wrong, PAGE_MUST);
	probe_line("complete!");
	probe_show();
}

int
main(void)
{
	printf("smpc_race: start\n");

	// The pads read every field, as a game reads them: Janus's VBLANK-IN handler sends INTBACK from here on.
	smpc_peripheral_init();

	// The display on: with it off TVSTAT's VBLANK stays 1 (ST-058-R2, TVSTAT, p. 21) and no VBLANK-IN is seen.
	vdp2_tvmd_display_set();
	vdp2_sync();
	vdp2_sync_wait();

#ifdef SMPC_RACE_SLAVE
	printf("smpc_race: slave\n");

	cpu_dual_slave_set(_sweep);
	cpu_dual_slave_notify();

	// No limit: a sweep that never ends leaves the done line out, and smpc_race.py fails the disc.
	while (_sweep_done == 0) {
	}
#else
	_sweep();
#endif /* SMPC_RACE_SLAVE */

#ifdef SMPC_RACE_TAIL
	printf("smpc_race: tail %lu\n", (unsigned long)_sweep_tail);
#ifdef SMPC_RACE_SLAVE
	printf("smpc_race: intback %lu\n", (unsigned long)_sweep_intback);
#endif /* SMPC_RACE_SLAVE */
#endif /* SMPC_RACE_TAIL */
	printf("smpc_race: shots %lu period %lu wrong %lu\n", (unsigned long)SHOT_COUNT, (unsigned long)_sweep_period,
	    (unsigned long)_sweep_wrong);
	printf("smpc_race: done\n");
	_page();

	for (;;) {
	}

	return 0;
}
