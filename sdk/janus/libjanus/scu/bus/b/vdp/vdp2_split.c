/**
 *    Name:         vdp2_split.c
 *    Description:  A screen split at a line (vdp2/split.h, #1097). A split is the list of the register words that its
 *                  calls changed in the shadow. The frame's go with the registers' commit, an interrupt of the SCU's
 *                  timer 0 writes each at its line, and each V-blank-in writes back the values of the lines above, or
 *                  takes the next frame's list.
 *    Version:      0.2.0
 *    Created:      27-12-2026
 *    Modified:     29-12-2026 (a frame's list set apart while its commit waits for the VDP1's list, #1147)
 *    Author:       Sebastian Toyos
 */

#include <assert.h>
#include <stdbool.h>
#include <string.h>

#include <cpu/dual.h>
#include <cpu/intc.h>

#include <scu/timer.h>

#include <vdp2/map.h>
#include <vdp2/split.h>
#include <vdp2/tvmd.h>

#include "vdp-internal.h"

/* Timer 0 rises at the H-blank-in where its count, cleared at V-blank-out and one more at each H-blank-in, equals T0C
 * (SCU User's Manual, T0C): with the count of line n it rises in the blank at the end of line n - 1. A field has 263
 * lines, 313 in PAL, so 3FFH never comes. */
//? On the console the line isn't measured: the native's is (sdk/tests/split.py).
#define T0C_NEVER 0x03FF

/* SR's interrupt mask that keeps every handler out: V-blank-in is level 15 */
#define MASK_ALL 15

#define REGS_WORDS (sizeof(vdp2_ioregs_t) / sizeof(uint16_t))

typedef struct split_write {
    volatile uint16_t *reg;
    uint16_t below;
    /* The value of the lines above every split, from the shadow that was committed with the list */
    uint16_t above;
} split_write_t;

typedef struct split_frame {
    uint8_t count;
    /* The writes of split k end where ends[k] says, and start where the one before ends */
    uint8_t ends[VDP2_SPLITS_MAX];
    uint16_t lines[VDP2_SPLITS_MAX];
    split_write_t writes[VDP2_SPLIT_REGS_MAX];
} split_frame_t;

/* The frame being made, the one on the screen, the one libgame2d keeps a frame (__vdp2_split_hold), and the one whose
 * commit waits (__vdp2_split_pend) */
static split_frame_t _frames[4];
static split_frame_t *_made = &_frames[0];
static split_frame_t *_shown = &_frames[1];
static split_frame_t *_held = &_frames[2];
static split_frame_t *_pending = &_frames[3];

/* The next split of the field, for the timer's interrupt */
static uint8_t _next;
static bool _started;
/* The registers were committed since the last V-blank-in: _made goes on with them */
static bool _committed;
/* Between vdp2_split_begin and vdp2_split_end */
static bool _open;
/* _pending has a frame's list, and the commit that sends it has gone */
static bool _pending_valid;
static bool _released;

/* The shadow as vdp2_split_begin found it, and as the split's calls found it, with the splits before */
static vdp2_ioregs_t _above;
static vdp2_ioregs_t _before;

static inline uint32_t __always_inline
_first_write(const split_frame_t *frame, uint32_t split)
{
    return (split == 0) ? 0 : frame->ends[split - 1];
}

/* A register's word in the shadow */
static inline uint16_t * __always_inline
_shadow_word(volatile uint16_t *reg)
{
    return __vdp2_regs_word((uintptr_t)reg - VDP2(0x0000));
}

static inline void __always_inline
_next_write(void)
{
    const split_frame_t * const shown = _shown;
    const uint32_t split = _next;
    const split_write_t *write = &shown->writes[_first_write(shown, split)];
    const split_write_t * const end = &shown->writes[shown->ends[split]];

    for (; write < end; write++) {
        *write->reg = write->below;
    }

    _next = (uint8_t)(split + 1);
}

/* The field's start: the splits at line 0, which no H-blank comes before, and the timer at the next one's line */
static void
_field_start(void)
{
    _next = 0;
    while ((_next < _shown->count) && (_shown->lines[_next] == 0)) {
        _next_write();
    }

    scu_timer_t0_value_set((_next < _shown->count) ? _shown->lines[_next] : T0C_NEVER);
}

static void
_above_write(void)
{
    const split_write_t * const end = &_shown->writes[_first_write(_shown, _shown->count)];

    for (const split_write_t *write = _shown->writes; write < end; write++) {
        *write->reg = write->above;
    }
}

static void
_line_handler(void)
{
    /* V-blank-in's interrupt would change the list under this one, and what is left of the writes would come after it */
    const uint32_t sr_mask = cpu_intc_mask_get();

    cpu_intc_mask_set(MASK_ALL);

    if (_next >= _shown->count) {
        cpu_intc_mask_set(sr_mask);
        return;
    }

    /* The registers first: the horizontal blank is all the time there is */
    _next_write();

    scu_timer_t0_value_set((_next < _shown->count) ? _shown->lines[_next] : T0C_NEVER);

    /* Interrupts held from the split's line to the V blank leave this one waiting behind V-blank-in's, which had put the
     * values of the lines above back */
    if (vdp2_tvmd_vblank_in()) {
        _above_write();
        _field_start();
    }

    cpu_intc_mask_set(sr_mask);
}

/* The frame's lines as the timer counts them in the display it is shown in */
static void
_shown_prepare(void)
{
    const vdp2_ioregs_t * const shadow = &_state_vdp2()->shadow_regs;
    const bool dual = ((shadow->tvmd >> VDP2_TVMD_LSMD_SHIFT) & VDP2_TVMD_LSMD_MASK) == VDP2_TVMD_LSMD_DOUBLE;
    uint16_t width;
    uint16_t height;

    vdp2_tvmd_display_res_get(&width, &height);

    for (uint32_t split = 0; split < _shown->count; split++) {
        const uint16_t line = _shown->lines[split];

        /* The count goes on in the V blank, so a line past the picture would come there */
        if (line >= height) {
            _shown->count = (uint8_t)split;
            break;
        }

        _shown->lines[split] = dual ? (line >> 1) : line;
    }
}

/* The values of the lines above, from the shadow that goes with the list */
static void
_above_take(split_frame_t *frame)
{
    const uint32_t count = _first_write(frame, frame->count);

    assert(!_open && "vdp2_split_begin: vdp2_split_end is missing before the frame's vdp2_sync");

    for (uint32_t i = 0; i < count; i++) {
        frame->writes[i].above = *_shadow_word(frame->writes[i].reg);
    }
}

/* __vdp2_commit's: the values to put back are the ones this commit writes, before a callback of the V blank gives the
 * shadow others. The list is taken at the V-blank-in's end, so two commits in a blank are one */
void
__vdp2_split_commit(void)
{
    _above_take(_made);

    _committed = true;
}

/* #1147. vdp2_sync()'s, with interrupts masked. A second call for the frame whose commit still waits, with no splits of
 * its own, leaves the ones it had */
void
__vdp2_split_pend(void)
{
    if (!_pending_valid || (_made->count != 0)) {
        split_frame_t * const pending = _pending;

        _pending = _made;
        _made = pending;
        _made->count = 0;
        _pending_valid = true;
    }

    _above_take(_pending);
}

void
__vdp2_split_release(void)
{
    _released = _pending_valid;
}

/* The V-blank-in handler's, once the registers are committed */
void
__vdp2_split_vblank_in(void)
{
    if (_released) {
        split_frame_t * const before = _shown;

        _released = false;
        _pending_valid = false;
        _shown = _pending;
        _pending = before;

        if (_shown->count != 0) {
            _shown_prepare();
        }
    } else if (_committed) {
        split_frame_t * const before = _shown;

        _committed = false;
        _shown = _made;
        _made = before;
        _made->count = 0;

        if (_shown->count != 0) {
            _shown_prepare();
        }
    } else {
        _above_write();
    }

    if (_started) {
        _field_start();
    }
}

/* libgame2d's FRAME_SYNC_FIELD, which commits the registers of the frame before: that one's list goes with them, and
 * this one's waits. With fresh the registers committed are this frame's, and so is the list, which the next commit shows
 * again. */
void
__vdp2_split_hold(bool fresh)
{
    if (fresh) {
        *_held = *_made;
    } else {
        split_frame_t * const made = _made;

        _made = _held;
        _held = made;
    }
}

static void
_start(void)
{
    /* The timer's mask is changed here once, and not at each field: in a handler the BIOS puts the mask back at its end */
    scu_timer_t0_value_set(T0C_NEVER);
    scu_timer_t0_set(_line_handler);
    scu_timer_enable();
    _started = true;
}

void
vdp2_split_begin(uint16_t line)
{
    vdp2_ioregs_t * const shadow = &_state_vdp2()->shadow_regs;
    const uint32_t split = _made->count;

    assert(cpu_dual_executor_get() == CPU_MASTER);
    assert(!_open && "vdp2_split_begin: the split before has no vdp2_split_end");
    assert((split < VDP2_SPLITS_MAX) && "vdp2_split_begin: more than VDP2_SPLITS_MAX splits in a frame");
    assert(((split == 0) || (line > _made->lines[split - 1])) && "vdp2_split_begin: the splits go from the top down");

    if (!_started) {
        _start();
    }

    _made->lines[split] = line;

    memcpy(&_above, shadow, sizeof(_above));

    const uint32_t count = _first_write(_made, split);

    for (uint32_t i = 0; i < count; i++) {
        const split_write_t * const write = &_made->writes[i];

        *_shadow_word(write->reg) = write->below;
    }

    memcpy(&_before, shadow, sizeof(_before));
    _open = true;
}

void
vdp2_split_end(void)
{
    vdp2_ioregs_t * const shadow = &_state_vdp2()->shadow_regs;
    const uint32_t split = _made->count;
    uint32_t count = _first_write(_made, split);

    assert(_open && "vdp2_split_end: no vdp2_split_begin before it");

    for (uint32_t word = 0; word < REGS_WORDS; word++) {
        if (shadow->buffer[word] == _before.buffer[word]) {
            continue;
        }

        assert((count < VDP2_SPLIT_REGS_MAX) && "vdp2_split_end: the frame's splits change more than VDP2_SPLIT_REGS_MAX");

        _made->writes[count].reg = (volatile uint16_t *)VDP2(word * sizeof(uint16_t));
        _made->writes[count].below = shadow->buffer[word];
        count++;
    }

    memcpy(shadow, &_above, sizeof(_above));

    _made->ends[split] = (uint8_t)count;
    _made->count = (uint8_t)(split + 1);
    _open = false;
}
