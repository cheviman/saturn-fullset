/**
 *    Name:         main.c
 *    Description:  A program's SMPC commands against the INTBACK Janus sends at VBLANK-IN (#556): SNDOFF and SNDON
 *                  sent at a phase that sweeps across VBLANK-IN, one shot every two fields, while Janus reads the
 *                  pads every field. smpc_race.py reads the native's --events for two commands written to COMREG with
 *                  no SF read at 0 between them. SMPC_RACE_CONTROL sends them as smpc_smc_call did before #556.
 *                  With SMPC_RACE_SLAVE the slave sends them (#745), and its control sends them as smpc_smc_call did
 *                  after #556 and before #745: SF read at 0 and set with the slave's own interrupts masked only.
 *    Version:      0.2.0
 *    Created:      13-12-2026
 *    Modified:     13-12-2026
 *                  13-12-2026 (0.2.0: the slave's sweep, #745)
 *    Author:       Sebastian Toyos
 *
 *    The race is a few instructions wide: smpc_smc_wait(true) read SF at 0, then wrote it to 1, and a VBLANK-IN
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
 */

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

#include <janus.h>

// The shot's offset from its VBLANK-IN's expected tick, either side: 48 ticks of 8 cycles, 1.3 to 1.4 us a tick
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

#if defined(SMPC_RACE_CONTROL) && defined(SMPC_RACE_SLAVE)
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

	uint32_t wrong = 0;

	for (uint32_t shot = 0; shot < SHOT_COUNT; shot++) {
		const int32_t offset = (int32_t)(shot / SHOT_SUBSTEPS) - SHOT_MARGIN_TICKS;
		const uint32_t target = (uint32_t)((int32_t)(anchor + period) + offset);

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

	printf("smpc_race: shots %lu period %lu wrong %lu\n", (unsigned long)SHOT_COUNT, (unsigned long)_sweep_period,
	    (unsigned long)_sweep_wrong);
	printf("smpc_race: done\n");

	for (;;) {
	}

	return 0;
}
