/*
 * Copyright (c) Israel Jacquez
 * See LICENSE for details.
 *
 * Israel Jacquez <mrkotfw@gmail.com>
 */

#ifndef _JANUS_VDP2_TVMD_H_
#define _JANUS_VDP2_TVMD_H_

#include <stdbool.h>
#include <stdint.h>

#include <scu/map.h>

#include <vdp2/map.h>

__BEGIN_DECLS

/*          +-----------------+
 * VBLANK=1 | Top blanking    |
 *          +-----------------+
 * VBLANK=1 | Top border      | <--- scanline #262 (top border)
 *          +-----------------+ <--- scanline #0   (active display,
 * VBLANK=0 | Active display  |                     start of V-BLANK-OUT (scan))
 *          +-----------------+ <--- scanline #223
 * VBLANK=1 | Bottom border   | <--- scanline #224 (bottom border,
 *          +-----------------+                     start of V-BLANK-IN (retrace))
 * VBLANK=1 | Bottom blanking |
 *          +-----------------+
 * VBLANK=1 | Vertical sync   |
 *          +-----------------+ */

// The diagram's last line, #262, makes an NTSC field 263 lines long, as the console measured (#197, US Model 2,
// 26-11-2026: 263 lines of 1708 cycles in 320 mode and of 1820 in 352); htmlsaturn's 262 (bus.js:689) was wrong.
//? PAL's 313 lines are not measured on a console, so no API gives the line count yet.

typedef enum vdp2_tvmd_tv_field {
    VDP2_TVMD_TV_FIELD_SCAN_EVEN = 0,
    VDP2_TVMD_TV_FIELD_SCAN_ODD  = 1
} vdp2_tvmd_tv_field_t;

typedef enum vdp2_tvmd_tv_standard {
    VDP2_TVMD_TV_STANDARD_NTSC = 0,
    VDP2_TVMD_TV_STANDARD_PAL  = 1
} vdp2_tvmd_tv_standard_t;

typedef enum vdp2_tvmd_interlace {
    VDP2_TVMD_INTERLACE_NONE   = 0,
    VDP2_TVMD_INTERLACE_SINGLE = 1,
    VDP2_TVMD_INTERLACE_DOUBLE = 2
} vdp2_tvmd_interlace_t;

typedef enum vdp2_tvmd_vert {
    VDP2_TVMD_VERT_224 = 0,
    VDP2_TVMD_VERT_240 = 1,
    VDP2_TVMD_VERT_256 = 2
} vdp2_tvmd_vert_t;

typedef enum vdp2_tvmd_horz {
    VDP2_TVMD_HORZ_NORMAL_A  = 0, /* 320x */
    VDP2_TVMD_HORZ_NORMAL_B  = 1, /* 352x */
    VDP2_TVMD_HORZ_HIRESO_A  = 2, /* 640x */
    VDP2_TVMD_HORZ_HIRESO_B  = 3, /* 704x */
    VDP2_TVMD_HORZ_NORMAL_AE = 4, /* 320x480 */
    VDP2_TVMD_HORZ_NORMAL_BE = 5, /* 352x480 */
    VDP2_TVMD_HORZ_HIRESO_AE = 6, /* 640x480 */
    VDP2_TVMD_HORZ_HIRESO_BE = 7  /* 704x480 */
} vdp2_tvmd_horz_t;

// TVSTAT's EXLTFG (bit 9) and EXSYFG (bit 8) clear when TVSTAT is read (ST-058-R2, TVSTAT; Stunner bulletin,
// "Reading Coordinates": it is available only a single time within each V-blank). So Janus reads TVSTAT in one place,
// vdp2_tvmd_tvstat_get(), which keeps those two flags in __vdp2_tvstat_latched until whoever waits for them
// takes them: a V-blank wait or a PAL check in the middle of a frame no longer eats the Stunner's shot (#36).
//? A read interrupted between its load of TVSTAT and the OR, by a handler that reads TVSTAT too, hands the flag
//? to that handler one frame late; Janus's only such handler is the Stunner's, at VBLANK-IN.
#define VDP2_TVSTAT_EXLTFG 0x0200
#define VDP2_TVSTAT_EXSYFG 0x0100
// EXTEN's EXLTEN (bit 9): 1 latches the H/V counters on the external signal, 0 when EXTEN is read (ST-058-R2,
// EXTEN).
#define VDP2_EXTEN_EXLTEN  0x0200

extern volatile uint16_t __vdp2_tvstat_latched;
// The EXTEN Janus keeps during the display: EXLTEN while a Stunner is read (vdp2_tvmd_external_latch_set()).
extern volatile uint16_t __vdp2_exten;

static inline uint16_t __always_inline
vdp2_tvmd_tvstat_get(void)
{
    volatile vdp2_ioregs_t * const vdp2_ioregs = (volatile vdp2_ioregs_t *)VDP2_IOREG_BASE;

    const uint16_t tvstat = vdp2_ioregs->tvstat;

    __vdp2_tvstat_latched |= tvstat & (VDP2_TVSTAT_EXLTFG | VDP2_TVSTAT_EXSYFG);

    return tvstat;
}

static inline bool __always_inline
vdp2_tvmd_vblank_in(void)
{
    return ((vdp2_tvmd_tvstat_get() & 0x0008) == 0x0008);
}

static inline bool __always_inline
vdp2_tvmd_vblank_out(void)
{
    return ((vdp2_tvmd_tvstat_get() & 0x0008) == 0x0000);
}

// With the display off (TVMD's DISP 0) TVSTAT's VBLANK reads 1 all the time (ST-058-R2, TVSTAT, p.21): this wait
// returns at once, and vdp2_tvmd_vblank_out_wait never returns. vdp2_tvmd_vblank_in_next_wait counts fields either way.
static inline void __always_inline
vdp2_tvmd_vblank_in_wait(void)
{
    /* Wait until we're in V-BLANK-IN */
    while (vdp2_tvmd_vblank_out());
    /* Start of V-BLANK-IN */
}

static inline void __always_inline
vdp2_tvmd_vblank_out_wait(void)
{
    /* Wait until we're in V-BLANK-OUT */
    for (; vdp2_tvmd_vblank_in(); );
    /* Start of V-BLANK-OUT */
}

static inline void __always_inline
vdp2_tvmd_extern_wait(void)
{
    volatile vdp2_ioregs_t * const vdp2_ioregs = (volatile vdp2_ioregs_t *)VDP2_IOREG_BASE;

    for (; ((vdp2_ioregs->exten & 0x0200) == 0x0200); );
}

// Latches the H/V counters by reading EXTEN, which latches them while EXLTEN is 0 (ST-058-R2, EXTEN). libyaul
// cleared EXLTEN for good; with a Stunner Janus needs it at 1 during the display (#36), so it goes to 0 for this
// read and back to __vdp2_exten after. The latch overwrites the counters, so a shot not yet taken is dropped, and
// with it the EXLTFG an emulator sets on this path (Yabause does, Mednafen and the manual's "latched through
// external signals" don't); libyaul polled TVSTAT until that flag read 0.
static inline void __always_inline
vdp2_tvmd_extern_latch(void)
{
    volatile vdp2_ioregs_t * const vdp2_ioregs = (volatile vdp2_ioregs_t *)VDP2_IOREG_BASE;

    vdp2_ioregs->exten = __vdp2_exten & ~VDP2_EXTEN_EXLTEN;

    (void)vdp2_ioregs->exten;

    vdp2_ioregs->exten = __vdp2_exten;

    (void)vdp2_tvmd_tvstat_get();

    __vdp2_tvstat_latched &= ~VDP2_TVSTAT_EXLTFG;
}

static inline uint16_t __always_inline
vdp2_tvmd_hcount_get(void)
{
    volatile vdp2_ioregs_t * const vdp2_ioregs = (volatile vdp2_ioregs_t *)VDP2_IOREG_BASE;

    return (vdp2_ioregs->hcnt & 0x03FF);
}

static inline uint16_t __always_inline
vdp2_tvmd_vcount_get(void)
{
    volatile vdp2_ioregs_t * const vdp2_ioregs = (volatile vdp2_ioregs_t *)VDP2_IOREG_BASE;

    return (vdp2_ioregs->vcnt & 0x03FF);
}

// TVMD's LSMD (bits 7-6) and its double-density interlace (11B), ST-058-R2 TVMD.
#define VDP2_TVMD_LSMD_SHIFT  6
#define VDP2_TVMD_LSMD_MASK   0x0003
#define VDP2_TVMD_LSMD_DOUBLE 0x0003

// Waits for the field's line scanline. In double-density interlace VCNT holds the line in VCT9-VCT1 and the
// field in VCT0 (0 odd, 1 even; the VCNT bit table, double-density row, which the 1996 correction leaves as it
// was): the line is the counter shifted down a bit, the field left out. Compared whole, a wait for line 0 in an
// even field never saw VCNT 0 and ran a whole field more, inside the VBLANK-OUT handler: the next VBLANK-OUT
// waited behind it and that field wrote no FBCR (#128).
//ok, 27-11-2026
static inline void __always_inline
vdp2_tvmd_vcount_wait(uint16_t scanline)
{
    volatile vdp2_ioregs_t * const vdp2_ioregs = (volatile vdp2_ioregs_t *)VDP2_IOREG_BASE;

    /* There are 1024 maximum counter values */
    scanline &= 0x03FF;

    const uint16_t shift =
      (((vdp2_ioregs->tvmd >> VDP2_TVMD_LSMD_SHIFT) & VDP2_TVMD_LSMD_MASK) == VDP2_TVMD_LSMD_DOUBLE) ? 1 : 0;

    while (true) {
        vdp2_tvmd_extern_latch();

        if ((vdp2_tvmd_vcount_get() >> shift) == scanline) {
            break;
        }
    }
}

static inline vdp2_tvmd_tv_standard_t __always_inline
vdp2_tvmd_tv_standard_get(void)
{
    return (vdp2_tvmd_tv_standard_t)(vdp2_tvmd_tvstat_get() & 0x0001);
}

// Fields per second the console scans: 50 on a PAL console, 60 on an NTSC one, from the PAL bit of
// TVSTAT, so a game asks for its timing and never for its region (#37). Without interlace a field is a
// whole frame.
//? Nominal rates. The exact ones come from the console's crystals and are not measured here: htmlsaturn
//? runs NTSC at 60000/1001 fields per second and PAL at 50 (bus.js:645).
//ok, 18-11-2026
static inline uint8_t __always_inline
vdp2_tvmd_refresh_rate_get(void)
{
    return (vdp2_tvmd_tv_standard_get() == VDP2_TVMD_TV_STANDARD_PAL) ? 50 : 60;
}

static inline vdp2_tvmd_tv_field_t __always_inline
vdp2_tvmd_field_scan_get(void)
{
    return (vdp2_tvmd_tv_field_t)((vdp2_tvmd_tvstat_get() >> 1) & 0x0001);
}

static inline bool __always_inline
vdp2_tvmd_display(void)
{
    volatile vdp2_ioregs_t * const vdp2_ioregs = (volatile vdp2_ioregs_t *)VDP2_IOREG_BASE;

    return ((vdp2_ioregs->tvmd & 0x8000) == 0x8000);
}

extern void vdp2_tvmd_display_clear(void);
extern void vdp2_tvmd_display_set(void);
extern void vdp2_tvmd_display_res_get(uint16_t *width, uint16_t *height);
extern void vdp2_tvmd_display_res_set(vdp2_tvmd_interlace_t interlace, vdp2_tvmd_horz_t horizontal,
  vdp2_tvmd_vert_t vertical);
extern void vdp2_tvmd_border_set(bool enable);

// Waits for the start of the V blank count times, from outside it: count fields, with the display on or off (#416).
// On, by TVSTAT's VBLANK; off, when that bit reads 1 all the time, by the V counter, which it latches by reading
// EXTEN (a Stunner's shot not yet taken is dropped, as in vdp2_tvmd_vcount_wait).
//? The V counter running with the display off is not measured on a console (vdp2_tvmd.c).
extern void vdp2_tvmd_vblank_in_next_wait(uint32_t count);

// The Stunner's latch (#36, Stunner bulletin "Initialization" and "Reading Coordinates"): with enable, EXTEN's
// EXLTEN goes to 1 in the register and in vdp2_sync()'s copy, so the H/V counters latch on port bit 6 (SMPC EXLE)
// instead of on reads of EXTEN.
extern void vdp2_tvmd_external_latch_set(bool enable);

// Whether the counters latched on the external signal since the last call (TVSTAT's EXLTFG, kept by
// vdp2_tvmd_tvstat_get()); if so, HCNT and VCNT as latched, 10 bits each (ST-058-R2, HCNT and VCNT).
extern bool vdp2_tvmd_external_latch_get(uint16_t *hcnt, uint16_t *vcnt);

__END_DECLS

#endif /* !_JANUS_VDP2_TVMD_H_ */
