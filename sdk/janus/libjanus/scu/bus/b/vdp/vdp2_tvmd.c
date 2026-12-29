/*
 * Copyright (c) Israel Jacquez
 * See LICENSE for details.
 *
 * Israel Jacquez <mrkotfw@gmail.com>
 */

#include <bios.h>
#include <cpu.h>
#include <vdp2/tvmd.h>

#include <assert.h>

#include <cpu-internal.h>

#include "vdp-internal.h"

volatile uint16_t __vdp2_tvstat_latched = 0;
volatile uint16_t __vdp2_exten = 0;

// TVMD's VRESO (bits 5-4): 00 224 lines, 01 240, 10 256 (PAL), 11 not allowed (ST-058-R2, TVMD, p.17).
#define VDP2_TVMD_VRESO_SHIFT       4
#define VDP2_TVMD_VRESO_MASK        0x0003
#define VDP2_TVMD_VRESO_224_LINES   224
#define VDP2_TVMD_VRESO_LINES_STEP  16

// A field's lines, the V blank's included, and a line's time in tenths of us (ST-058-R2, TVMD's screen modes).
#define VDP2_TVMD_NTSC_FIELD_LINES  263
#define VDP2_TVMD_NTSC_LINE_US10    635
#define VDP2_TVMD_PAL_FIELD_LINES   313
#define VDP2_TVMD_PAL_LINE_US10     640

// TVMD's LSMD (bits 7-6, vdp2/tvmd.h's VDP2_TVMD_LSMD_SHIFT and _MASK) by vdp2_tvmd_interlace_t: 00 non-interlace,
// 10 single-density interlace, 11 double-density interlace (ST-058-R2, TVMD, p.17).
static const uint8_t _lsmd_codes[] = { 0x0, 0x2, 0x3 };

// TVMD's HRESO (bits 2-0, p.17), vdp2_tvmd_horz_t's values: bit 2 the exclusive monitor modes, 480 lines whatever
// VRESO says, which take non-interlace only; bits 1-0 the width.
#define VDP2_TVMD_HRESO_MASK        0x0007
#define VDP2_TVMD_HRESO_EXCLUSIVE   0x0004
#define VDP2_TVMD_HRESO_WIDTH_MASK  0x0003
#define VDP2_TVMD_EXCLUSIVE_LINES   480
static const uint16_t _widths[] = { 320, 352, 640, 704 };

// HRESO's bit 0: 352 or 704 dots, the 352 mode's clock (SMPC User's Manual ST-169-R1, 1.1 and Table 1.1, p.3).
#define VDP2_TVMD_HRESO_352_FAMILY  0x0001

/* The one code for TVMD's LSMD, VRESO and HRESO and the display's size, vdp2_tvmd_display_res_set's and
 * first_state_set's FIRST_STATE_TV_MODE (#676). Only the shadow is written; the other bits of TVMD (DISP,
 * BDCLMD, bit 3) stay as they are. */
void
__vdp2_tvmd_mode_set(vdp2_tvmd_interlace_t interlace, vdp2_tvmd_horz_t horizontal, vdp2_tvmd_vert_t vertical)
{
    const uint32_t hreso = (uint32_t)horizontal;
    const uint32_t vreso = (uint32_t)vertical;

    assert((uint32_t)interlace < (sizeof(_lsmd_codes) / sizeof(_lsmd_codes[0])));
    assert(hreso <= VDP2_TVMD_HRESO_MASK);
    assert(vreso <= (uint32_t)VDP2_TVMD_VERT_256);
    // Exclusive monitor mode, set via horizontal resolution (HRESO2 to HRESO0), requires noninterlaced mode (00B)
    // to be selected (ST-058-R2, TVMD LSMD, p. 17; #128).
    assert(((hreso & VDP2_TVMD_HRESO_EXCLUSIVE) == 0) || (interlace == VDP2_TVMD_INTERLACE_NONE));

    uint16_t * const tvmd = &_state_vdp2()->shadow_regs.tvmd;

    *tvmd = (uint16_t)((*tvmd & ~((VDP2_TVMD_LSMD_MASK << VDP2_TVMD_LSMD_SHIFT) |
        (VDP2_TVMD_VRESO_MASK << VDP2_TVMD_VRESO_SHIFT) | VDP2_TVMD_HRESO_MASK)) |
        ((uint16_t)_lsmd_codes[interlace] << VDP2_TVMD_LSMD_SHIFT) | (vreso << VDP2_TVMD_VRESO_SHIFT) | hreso);

    uint16_t height;
    height = (uint16_t)(VDP2_TVMD_VRESO_224_LINES + (vreso * VDP2_TVMD_VRESO_LINES_STEP));

    if (interlace == VDP2_TVMD_INTERLACE_DOUBLE) {
        height *= 2;
    }

    if ((hreso & VDP2_TVMD_HRESO_EXCLUSIVE) != 0) {
        height = VDP2_TVMD_EXCLUSIVE_LINES;
    }

    _state_vdp2()->tv.resolution.x = _widths[hreso & VDP2_TVMD_HRESO_WIDTH_MASK];
    _state_vdp2()->tv.resolution.y = height;
}

/* The clock a horizontal resolution runs on, changed through the boot ROM's routine when it isn't the clock
 * already (#676: vdp2_tvmd_display_res_set's and first_state_set's FIRST_STATE_CLOCK). */
void
__vdp2_tvmd_clock_set(vdp2_tvmd_horz_t horizontal, bool slave_restart)
{
    const uint32_t clock = (((uint32_t)horizontal & VDP2_TVMD_HRESO_352_FAMILY) != 0) ?
      CPU_CLOCK_SPEED_28MHZ : CPU_CLOCK_SPEED_26MHZ;

    if (bios_clock_speed_get() == clock) {
        return;
    }

    const uint8_t sci = __cpu_sci_stdio_clock_before();

    bios_clock_speed_chg((uint8_t)clock);

    __cpu_sci_stdio_clock_after(sci);

    /* The routine stops the slave wherever it was: the locks it may have held are given back (#793) */
    __cpu_dual_slave_stopped();

    if (slave_restart) {
        /* The routine leaves the slave off (ST-169-R1, CKCHG352 p.30,
         * CKCHG320 p.31): cpu_dual starts it again as it was (#238) */
        __cpu_dual_restart();
    }
}

void
vdp2_tvmd_display_clear(void)
{
    _state_vdp2()->shadow_regs.tvmd &= 0x7EFF;
}

void
vdp2_tvmd_display_set(void)
{
    _state_vdp2()->shadow_regs.tvmd |= 0x8000;
}

void
vdp2_tvmd_display_res_get(uint16_t *width, uint16_t *height)
{
    assert(width != NULL);
    assert(height != NULL);

    *width = _state_vdp2()->tv.resolution.x;
    *height = _state_vdp2()->tv.resolution.y;
}

void
vdp2_tvmd_display_res_set(vdp2_tvmd_interlace_t interlace, vdp2_tvmd_horz_t horizontal,
  vdp2_tvmd_vert_t vertical)
{
    // 256 lines exist only on a PAL console: VRESO 10 is "256 (PAL only)" in htmlsaturn's VDP2
    // (vdp2.js:56-57). A game that wants the most lines asks the standard first (#37). This check is
    // vdp2_tvmd_display_res_set's own: first_state_set writes the mode the program describes (#676).
    //? What an NTSC console shows with VRESO 10 is not measured.
    assert((vertical != VDP2_TVMD_VERT_256) || (vdp2_tvmd_tv_standard_get() == VDP2_TVMD_TV_STANDARD_PAL));

    __vdp2_tvmd_mode_set(interlace, horizontal, vertical);
    __vdp2_tvmd_clock_set(horizontal, true);
}

// A shot the gun latched and nobody has taken, kept while this file latches the counters over it (#1199).
static struct {
    uint16_t hcnt;
    uint16_t vcnt;
    bool kept;
} _shot;

// Latches the V counter for this file's readers. With EXLTEN at 0 it is vdp2_tvmd_extern_latch() alone.
//
// With EXLTEN at 1 (a Stunner) that latch still takes, for EXLTEN is 0 while EXTEN is read, but it writes over the
// HCNT and VCNT of a shot not yet taken and clears its EXLTFG, and with the display off every look at the V blank is one
// (#1199). The shot is taken aside first, and vdp2_tvmd_external_latch_get() gives it. Interrupts are masked, so
// that the V-blank-in handler, which takes shots, finds it whole on one side or the other.
// IST was the other way to tell the blank with the display off: its bits go when the interrupt is taken, and Janus takes
// V-blank-in's and V-blank-out's, so a poll would miss them.
//? What only a console says: a shot that comes in the few cycles from TVSTAT's read to EXLTEN's return is lost, at 0
//? no signal latches. And whether it latches EXTEN's read with EXLTEN written 0 just before, as the emulator does.
static void
_vcount_latch(void)
{
    if ((__vdp2_exten & VDP2_EXTEN_EXLTEN) == 0) {
        vdp2_tvmd_extern_latch();

        return;
    }

    const uint8_t sr_mask = cpu_intc_mask_get();

    cpu_intc_mask_set(15);

    (void)vdp2_tvmd_tvstat_get();

    if ((__vdp2_tvstat_latched & VDP2_TVSTAT_EXLTFG) != 0) {
        __vdp2_tvstat_latched &= ~VDP2_TVSTAT_EXLTFG;

        _shot.hcnt = vdp2_tvmd_hcount_get();
        _shot.vcnt = vdp2_tvmd_vcount_get();
        _shot.kept = true;
    }

    vdp2_tvmd_extern_latch();

    cpu_intc_mask_set(sr_mask);
}

// Whether the beam is in the V blank. With the display on, TVSTAT's VBLANK says it. With DISP 0 that bit reads 1
// all the time (ST-058-R2, TVSTAT, p.21), so the V counter says it: latched by a read of EXTEN (p.19), it counts the
// display's lines from 0 (VCNT, p.24), and the lines from the display's count on (VRESO: 224, 240 or 256, TVMD,
// p.17) are the V blank's. Asked at every poll, so a display turned on or off by an interrupt during a wait is
// followed.
// The V counter runs on with DISP 0 as it does with 1, which the manual doesn't say: on a US Model 2 it reads 0 to
// 511 with DISP 0, and a wait of 6 fields takes 100,038 us with DISP 0 and with 1 (sdk/tests/tvstat_dispoff, rows V,
// C and D, 21-12-2026, #416).
//? The exclusive monitor modes (HRESO 1xx) ignore VRESO: a line past the threshold still comes once a field, so
//? the count of fields holds, but the wait may end at another line than the blank's first.
static bool
_vblank(void)
{
    if (vdp2_tvmd_display()) {
        return vdp2_tvmd_vblank_in();
    }

    return __vdp2_tvmd_vcount_blank();
}

// Whether the V counter is past the display's lines, display on or off: _vblank()'s count for DISP 0, which
// vdp_sync.c's VBLANK-OUT handlers also ask whether the field's line 0 has come yet (#437).
bool
__vdp2_tvmd_vcount_blank(void)
{
    volatile vdp2_ioregs_t * const vdp2_ioregs = (volatile vdp2_ioregs_t *)VDP2_IOREG_BASE;

    const uint16_t tvmd = vdp2_ioregs->tvmd;
    const uint32_t vreso = (tvmd >> VDP2_TVMD_VRESO_SHIFT) & VDP2_TVMD_VRESO_MASK;
    const uint32_t lines = VDP2_TVMD_VRESO_224_LINES + (vreso * VDP2_TVMD_VRESO_LINES_STEP);
    // In double-density interlace VCNT holds the line a bit up (vdp2_tvmd_vcount_wait).
    const uint32_t shift = (((tvmd >> VDP2_TVMD_LSMD_SHIFT) & VDP2_TVMD_LSMD_MASK) == VDP2_TVMD_LSMD_DOUBLE) ? 1 : 0;

    _vcount_latch();

    return ((uint32_t)(vdp2_tvmd_vcount_get() >> shift) >= lines);
}

// The V blank's time, VBLANK-IN to VBLANK-OUT, in us: the field's lines (263 of 63.5 us on NTSC, 313 of 64 us on PAL)
// less VRESO's display lines. 0 for the exclusive monitor modes (HRESO 1xx), whose fields are others.
uint32_t
__vdp2_tvmd_vblank_us(void)
{
    volatile vdp2_ioregs_t * const vdp2_ioregs = (volatile vdp2_ioregs_t *)VDP2_IOREG_BASE;

    const uint16_t tvmd = vdp2_ioregs->tvmd;

    if ((tvmd & VDP2_TVMD_HRESO_EXCLUSIVE) != 0) {
        return 0;
    }

    const uint32_t vreso = (tvmd >> VDP2_TVMD_VRESO_SHIFT) & VDP2_TVMD_VRESO_MASK;
    const uint32_t lines = VDP2_TVMD_VRESO_224_LINES + (vreso * VDP2_TVMD_VRESO_LINES_STEP);

    if (vdp2_tvmd_tv_standard_get() == VDP2_TVMD_TV_STANDARD_PAL) {
        return ((VDP2_TVMD_PAL_FIELD_LINES - lines) * VDP2_TVMD_PAL_LINE_US10) / 10;
    }

    return ((VDP2_TVMD_NTSC_FIELD_LINES - lines) * VDP2_TVMD_NTSC_LINE_US10) / 10;
}

// A whole field's time, a VBLANK-IN to the next, in us: 16,700 on NTSC (the console's 263 lines of 1708 cycles are
// 16,715, #197) and 20,032 on PAL. 0 for the exclusive monitor modes, as above.
uint32_t
__vdp2_tvmd_field_us(void)
{
    volatile vdp2_ioregs_t * const vdp2_ioregs = (volatile vdp2_ioregs_t *)VDP2_IOREG_BASE;

    if ((vdp2_ioregs->tvmd & VDP2_TVMD_HRESO_EXCLUSIVE) != 0) {
        return 0;
    }

    if (vdp2_tvmd_tv_standard_get() == VDP2_TVMD_TV_STANDARD_PAL) {
        return (VDP2_TVMD_PAL_FIELD_LINES * VDP2_TVMD_PAL_LINE_US10) / 10;
    }

    return (VDP2_TVMD_NTSC_FIELD_LINES * VDP2_TVMD_NTSC_LINE_US10) / 10;
}

void
vdp2_tvmd_vblank_in_next_wait(uint32_t count)
{
    for (uint32_t i = 0; i < count; i++) {
        while (_vblank()) {
        }

        while (!_vblank()) {
        }
    }
}

bool
vdp2_tvmd_vblank_get(void)
{
    return _vblank();
}

void
vdp2_tvmd_border_set(bool enable)
{
    /* If BDCLMD (0x0100 is set and DISP has never been set, the back screen
     * will not display properly */
    _state_vdp2()->shadow_regs.tvmd &= 0xFEFF;
    _state_vdp2()->shadow_regs.tvmd |= 0x8000;

    if (enable) {
        _state_vdp2()->shadow_regs.tvmd |= 0x0100;
    }
}

void
vdp2_tvmd_external_latch_set(bool enable)
{
    volatile vdp2_ioregs_t * const vdp2_ioregs = (volatile vdp2_ioregs_t *)VDP2_IOREG_BASE;

    /* The external screen's bits are its own call's (vdp2_scrn_external_set(), #1061) */
    __vdp2_exten = (__vdp2_exten & ~VDP2_EXTEN_EXLTEN) | (enable ? VDP2_EXTEN_EXLTEN : 0x0000);

    /* vdp2_sync()'s commit copies every register from the shadow, EXTEN included */
    _state_vdp2()->shadow_regs.exten = __vdp2_exten;

    vdp2_ioregs->exten = __vdp2_exten;

    /* With the gun gone, its shot isn't the next one's. Enabled again while enabled, as for a second gun, it stays */
    if (!enable) {
        _shot.kept = false;
    }
}

bool
vdp2_tvmd_external_latch_get(uint16_t *hcnt, uint16_t *vcnt)
{
    /* Masked: a handler that latches between the flag's look and the counters' read would give its own counters */
    const uint8_t sr_mask = cpu_intc_mask_get();

    cpu_intc_mask_set(15);

    (void)vdp2_tvmd_tvstat_get();

    bool latched = true;

    if ((__vdp2_tvstat_latched & VDP2_TVSTAT_EXLTFG) != 0) {
        /* The counters' own shot, newer than one kept aside */
        __vdp2_tvstat_latched &= ~VDP2_TVSTAT_EXLTFG;

        *hcnt = vdp2_tvmd_hcount_get();
        *vcnt = vdp2_tvmd_vcount_get();
    } else if (_shot.kept) {
        *hcnt = _shot.hcnt;
        *vcnt = _shot.vcnt;
    } else {
        latched = false;
    }

    _shot.kept = false;

    cpu_intc_mask_set(sr_mask);

    return latched;
}
