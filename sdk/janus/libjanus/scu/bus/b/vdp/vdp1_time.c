/**
 *    Name:         vdp1_time.c
 *    Description:  How long the VDP1 took with its last list (#1178): vdp1.h's vdp1_sync_time_init and _get. The
 *                  count the performance meter shows is this one.
 *    Version:      0.1.0
 *    Created:      29-12-2026
 *    Modified:     29-12-2026
 *    Author:       Sebastian Toyos
 *
 *    Nothing here is linked by a program that doesn't ask: vdp_sync.c calls none of it. vdp1_sync_time_init puts its
 *    handlers over Janus's in the SCU's vectors (VBLANK-IN, VBLANK-OUT and the sprite draw end) and its own write of
 *    PTMR in the fixed and variable modes' table.
 */

#include <assert.h>
#include <stddef.h>

#include <cpu/dual.h>
#include <cpu/intc.h>
#include <cpu/map.h>
#include <cpu/perf.h>

#include <scu/ic.h>

#include <vdp.h>

#include "vdp-internal.h"
#include "vdp1_time_internal.h"

// TCR's CKS1-0 (SH7604 hardware manual 11.2.6, p. 302). 3 counts an external clock, which has no time.
#define TCR_CKS_MASK		0x03
#define TCR_CKS_EXTERNAL	0x03

// The master's mask at which no interrupt comes (SH7604 hardware manual 5.1, p. 79).
#define MASK_ALL		15

// A sprite draw end interrupt taken less than this after one of Janus's handlers returned was waiting for it. The
// return goes through the BIOS's exit of one interrupt and its entry to the other, some tens of instructions. These
// are 512 cycles, in ticks at phi/8: another divisor makes them fewer (#1055). A drawing that really ends in them is
// also marked at most, with its time right.
#define LATE_TICKS		64

static volatile struct {
	// A drawing started, and neither its end nor the change that cuts it has been seen.
	bool drawing;
	// The change of frame buffers started it (PTMR 10B), and the next one starts it again.
	bool automatic;
	// A handler found the list's commit still requested: from then on, without it, the list is gone.
	bool listed;
	uint8_t start_div;
	uint32_t start;
	// The last VBLANK-IN in which it wasn't over.
	uint32_t seen;
	// The last drawing that ended, and how many have.
	uint32_t ticks;
	uint32_t drawings;
	uint8_t clock_div;
	uint8_t mark;
} _draw;

static struct {
	bool started;
	// The handlers it calls: Janus's, and the program's for the draw end, or NULL.
	scu_ic_ihr_t vblank_in;
	scu_ic_ihr_t vblank_out;
	scu_ic_ihr_t sprite_end;
	// Janus's write of PTMR for a list, in the fixed and variable modes.
	void (*plot)(void);
} _hooks;

// When the last of Janus's handlers returned, and how many of this file's are running one.
static volatile uint32_t _handler_exit;
static volatile uint8_t _depth;

static inline uint8_t __always_inline
_clock_div_get(void)
{
	return ((volatile cpu_ioregs_t *)CPU_IOREG_BASE)->tcr & TCR_CKS_MASK;
}

static inline uint8_t __always_inline
_mask_all(void)
{
	const uint8_t sr_mask = cpu_intc_mask_get();

	cpu_intc_mask_set(MASK_ALL);

	return sr_mask;
}

// The drawing's end and its start, both at MASK_ALL.
static void
_drawing_end(uint32_t at, vdp1_sync_time_mark_t mark)
{
	const uint8_t clock_div = _clock_div_get();

	_draw.ticks = at - _draw.start;
	_draw.clock_div = clock_div;
	// Counted at two rates, it has no time.
	_draw.mark = ((clock_div == _draw.start_div) && (clock_div != TCR_CKS_EXTERNAL)) ? mark : VDP1_SYNC_TIME_UNKNOWN;
	_draw.drawings++;
	_draw.drawing = false;
}

static void
_drawing_start(uint32_t at, bool automatic)
{
	if (_draw.drawing) {
		_drawing_end(_draw.seen, VDP1_SYNC_TIME_AT_LEAST);
	}
	_draw.drawing = true;
	_draw.automatic = automatic;
	_draw.listed = false;
	_draw.start_div = _clock_div_get();
	_draw.start = at;
	_draw.seen = at;
}

// Janus forgets the list once its frame buffers have changed: a drawing of it with no end was cut. The automatic
// mode's drawings aren't a list's.
static void
_cut_look(void)
{
	const uint8_t sr_mask = _mask_all();

	if (_draw.drawing && !_draw.automatic) {
		if (__vdp1_sync_list_started()) {
			_draw.listed = true;
		} else if (_draw.listed) {
			_drawing_end(_draw.seen, VDP1_SYNC_TIME_AT_LEAST);
		}
	}

	cpu_intc_mask_set(sr_mask);
}

// The fixed and variable modes' write of PTMR, with the count right before it and no handler between the two.
static void
_plot(void)
{
	const uint8_t sr_mask = _mask_all();

	_drawing_start(cpu_perf_count_get(), false);
	_hooks.plot();

	cpu_intc_mask_set(sr_mask);
}

static void
_vblank_in(void)
{
	if (_draw.drawing) {
		if (vdp1_transfer_status_get().cef) {
			// In one of Janus's handlers, the draw end interrupt could have been waiting for a while.
			_drawing_end(cpu_perf_count_get(), (_depth != 0) ? VDP1_SYNC_TIME_AT_MOST : VDP1_SYNC_TIME_EXACT);
		} else if (_depth == 0) {
			// VBLANK-OUT's handler, when this one comes inside it (#357), could be waiting after the change
			// that cut the drawing, which stopped then.
			_draw.seen = cpu_perf_count_get();
		}
	}
	_cut_look();

	_depth++;
	_hooks.vblank_in();
	_depth--;

	_handler_exit = cpu_perf_count_get();
}

static void
_vblank_out(void)
{
	// MODR's PTM1, PTMR's bit 1 (ST-013-R3 4.9): PTMR itself can't be read.
	if (vdp1_mode_status_get().ptm1) {
		const uint8_t sr_mask = _mask_all();

		_drawing_start(cpu_perf_count_get(), true);

		cpu_intc_mask_set(sr_mask);
	}
	_cut_look();

	_depth++;
	_hooks.vblank_out();
	_depth--;

	_cut_look();

	_handler_exit = cpu_perf_count_get();
}

static void
_sprite_end(void)
{
	const uint8_t sr_mask = _mask_all();
	const uint32_t now = cpu_perf_count_get();

	if (_draw.drawing) {
		const uint32_t late_ticks = LATE_TICKS >> (2 * _clock_div_get());
		const bool late = ((now - _handler_exit) < late_ticks) && ((int32_t)(_handler_exit - _draw.start) > 0);

		_drawing_end(now, late ? VDP1_SYNC_TIME_AT_MOST : VDP1_SYNC_TIME_EXACT);
	}

	cpu_intc_mask_set(sr_mask);

	if (_hooks.sprite_end != NULL) {
		_hooks.sprite_end();
	}
}

void
vdp1_sync_time_init(void)
{
	assert((cpu_dual_executor_get() == CPU_MASTER) && "vdp1_sync_time_init: the master's alone");

	if (_hooks.started) {
		return;
	}

	if (!cpu_perf_counting()) {
		cpu_perf_init();
	}

	const uint8_t sr_mask = _mask_all();

	// The BIOS gives a vector with no handler its own default one, which can't be called: clearing it shows which
	// it is, and so whether there was one.
	const scu_ic_ihr_t set = scu_ic_ihr_get(SCU_IC_INTERRUPT_SPRITE_END);

	scu_ic_ihr_clear(SCU_IC_INTERRUPT_SPRITE_END);
	_hooks.sprite_end = (set != scu_ic_ihr_get(SCU_IC_INTERRUPT_SPRITE_END)) ? set : NULL;

	_hooks.vblank_in = scu_ic_ihr_get(SCU_IC_INTERRUPT_VBLANK_IN);
	_hooks.vblank_out = scu_ic_ihr_get(SCU_IC_INTERRUPT_VBLANK_OUT);
	_hooks.plot = __vdp1_sync_plot_hook_set(_plot);
	_hooks.started = true;

	_handler_exit = cpu_perf_count_get();

	scu_ic_ihr_set(SCU_IC_INTERRUPT_SPRITE_END, _sprite_end);
	scu_ic_ihr_set(SCU_IC_INTERRUPT_VBLANK_IN, _vblank_in);
	scu_ic_ihr_set(SCU_IC_INTERRUPT_VBLANK_OUT, _vblank_out);
	scu_ic_mask_chg(SCU_IC_MASK_ALL & ~SCU_IC_MASK_SPRITE_END, SCU_IC_MASK_NONE);

	cpu_intc_mask_set(sr_mask);
}

void
vdp1_sync_time_get(vdp1_sync_time_t *time)
{
	assert(time != NULL);
	assert(_hooks.started && "vdp1_sync_time_get: vdp1_sync_time_init wasn't called");

	const uint8_t sr_mask = _mask_all();
	const scu_ic_ihr_t set = scu_ic_ihr_get(SCU_IC_INTERRUPT_SPRITE_END);

	time->ticks = _draw.ticks;
	time->drawings = _draw.drawings;
	time->clock_div = _draw.clock_div;
	// Janus's handler over this file's, for the change held for the commit, calls it (#1068): the program's own
	// doesn't, and the ends it takes aren't seen. Nor is there a time without the FRT's wraps counted.
	if (!cpu_perf_counting() || ((set != _sprite_end) && !__vdp1_sprite_end_calls(_sprite_end))) {
		time->mark = VDP1_SYNC_TIME_UNKNOWN;
	} else {
		time->mark = (_draw.drawings != 0) ? _draw.mark : VDP1_SYNC_TIME_NONE;
	}

	cpu_intc_mask_set(sr_mask);
}

bool
__vdp1_sync_time_drawing_at(uint32_t now, uint32_t *ticks)
{
	const uint8_t sr_mask = _mask_all();
	const bool drawing = _draw.drawing && ((int32_t)(now - _draw.start) > 0);

	if (drawing) {
		*ticks = now - _draw.start;
	}

	cpu_intc_mask_set(sr_mask);

	return drawing;
}

void
__vdp1_sync_time_handler_exit(uint32_t at)
{
	_handler_exit = at;
}

void
__vdp1_sync_time_count_moved(uint32_t moved)
{
	_draw.start += moved;
	_draw.seen += moved;
	_handler_exit += moved;
}
