/*
 * Copyright (c) Israel Jacquez
 * See LICENSE for details.
 *
 * Israel Jacquez <mrkotfw@gmail.com>
 */

#ifndef _JANUS_VDP2_TVMD_H_
#define _JANUS_VDP2_TVMD_H_

/// @file
/// @brief VDP2 TV mode and TVSTAT registers: display timing, interlace, resolution and blanking.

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

/// @brief Which field of an interlaced display the counters are scanning.
typedef enum vdp2_tvmd_tv_field {
    /// @brief The even field.
    VDP2_TVMD_TV_FIELD_SCAN_EVEN = 0,
    /// @brief The odd field.
    VDP2_TVMD_TV_FIELD_SCAN_ODD  = 1
} vdp2_tvmd_tv_field_t;

/// @brief The TV standard the console is set to, from TVSTAT's PAL bit.
typedef enum vdp2_tvmd_tv_standard {
    /// @brief NTSC standard.
    VDP2_TVMD_TV_STANDARD_NTSC = 0,
    /// @brief PAL standard.
    VDP2_TVMD_TV_STANDARD_PAL  = 1
} vdp2_tvmd_tv_standard_t;

/// @brief Interlace mode of the display, set through TVMD's LSMD bits.
typedef enum vdp2_tvmd_interlace {
    /// @brief No interlace.
    VDP2_TVMD_INTERLACE_NONE   = 0,
    /// @brief Single interlace.
    VDP2_TVMD_INTERLACE_SINGLE = 1,
    /// @brief Double interlace.
    VDP2_TVMD_INTERLACE_DOUBLE = 2
} vdp2_tvmd_interlace_t;

/// @brief Vertical resolution of the display.
typedef enum vdp2_tvmd_vert {
    /// @brief 224 lines.
    VDP2_TVMD_VERT_224 = 0,
    /// @brief 240 lines.
    VDP2_TVMD_VERT_240 = 1,
    /// @brief 256 lines.
    VDP2_TVMD_VERT_256 = 2
} vdp2_tvmd_vert_t;

/// @brief Horizontal resolution of the display.
typedef enum vdp2_tvmd_horz {
    /// @brief 320 pixels wide.
    VDP2_TVMD_HORZ_NORMAL_A  = 0, /* 320x */
    /// @brief 352 pixels wide.
    VDP2_TVMD_HORZ_NORMAL_B  = 1, /* 352x */
    /// @brief 640 pixels wide.
    VDP2_TVMD_HORZ_HIRESO_A  = 2, /* 640x */
    /// @brief 704 pixels wide.
    VDP2_TVMD_HORZ_HIRESO_B  = 3, /* 704x */
    /// @brief 320x480.
    VDP2_TVMD_HORZ_NORMAL_AE = 4, /* 320x480 */
    /// @brief 352x480.
    VDP2_TVMD_HORZ_NORMAL_BE = 5, /* 352x480 */
    /// @brief 640x480.
    VDP2_TVMD_HORZ_HIRESO_AE = 6, /* 640x480 */
    /// @brief 704x480.
    VDP2_TVMD_HORZ_HIRESO_BE = 7  /* 704x480 */
} vdp2_tvmd_horz_t;

// TVSTAT's EXLTFG (bit 9) and EXSYFG (bit 8) clear when TVSTAT is read (ST-058-R2, TVSTAT; Stunner bulletin,
// "Reading Coordinates": it is available only a single time within each V-blank). So Janus reads TVSTAT in one place,
// vdp2_tvmd_tvstat_get(), which keeps those two flags in __vdp2_tvstat_latched until whoever waits for them
// takes them: a V-blank wait or a PAL check in the middle of a frame no longer eats the Stunner's shot (#36).
//? A read interrupted between its load of TVSTAT and the OR, by a handler that reads TVSTAT too, hands the flag
//? to that handler one frame late; Janus's only such handler is the Stunner's, at VBLANK-IN.
/// @brief TVSTAT bit 9: the H/V counters latched on an external signal; cleared when TVSTAT is read.
#define VDP2_TVSTAT_EXLTFG 0x0200
/// @brief TVSTAT bit 8: the H/V counters latched on an external sync signal; cleared when TVSTAT is
/// read.
#define VDP2_TVSTAT_EXSYFG 0x0100
// EXTEN's EXLTEN (bit 9): 1 latches the H/V counters on the external signal, 0 when EXTEN is read (ST-058-R2,
// EXTEN).
/// @brief EXTEN bit 9 (EXLTEN): at 1 the H/V counters latch on the external signal, at 0 on a read of
/// EXTEN.
#define VDP2_EXTEN_EXLTEN  0x0200
/// @brief EXTEN bit 1 (DASEL): the external screen's area, with EXBGEN at 1 (ST-058-R2, EXTEN, p. 19-20 and the bit
/// map of 15.3). vdp2_scrn_external_set() writes it.
#define VDP2_EXTEN_DASEL   0x0002
/// @brief EXTEN bit 0 (EXBGEN): at 1 the VDP2 takes the external screen in NBG1's place (ST-058-R2, EXTEN, p. 19-21).
/// vdp2_scrn_external_set() writes it.
#define VDP2_EXTEN_EXBGEN  0x0001

extern volatile uint16_t __vdp2_tvstat_latched;
// The EXTEN Janus keeps during the display: EXLTEN while a Stunner is read (vdp2_tvmd_external_latch_set()), and the
// external screen's bits (vdp2_scrn_external_set(), #1061).
extern volatile uint16_t __vdp2_exten;

/// @brief Reads TVSTAT and latches the EXLTFG and EXSYFG flags until a waiter takes them.
/// @chip VDP2 (TVSTAT at VDP2_IOREG_BASE)
/// @return The value read from TVSTAT.
///
/// ### Example
/// @code{.c}
/// uint16_t tvstat = vdp2_tvmd_tvstat_get();
/// @endcode
static inline uint16_t __always_inline
vdp2_tvmd_tvstat_get(void)
{
    volatile vdp2_ioregs_t * const vdp2_ioregs = (volatile vdp2_ioregs_t *)VDP2_IOREG_BASE;

    const uint16_t tvstat = vdp2_ioregs->tvstat;

    __vdp2_tvstat_latched |= tvstat & (VDP2_TVSTAT_EXLTFG | VDP2_TVSTAT_EXSYFG);

    return tvstat;
}

/// @brief Whether the display is in V-BLANK-IN (retrace).
/// @chip VDP2 (TVSTAT at VDP2_IOREG_BASE)
/// @return True when TVSTAT's VBLANK bit is set.
///
/// ### Example
/// @code{.c}
/// bool in = vdp2_tvmd_vblank_in();
/// @endcode
static inline bool __always_inline
vdp2_tvmd_vblank_in(void)
{
    return ((vdp2_tvmd_tvstat_get() & 0x0008) == 0x0008);
}

/// @brief Whether the display is in V-BLANK-OUT (active scan).
/// @chip VDP2 (TVSTAT at VDP2_IOREG_BASE)
/// @return True when TVSTAT's VBLANK bit is clear.
///
/// ### Example
/// @code{.c}
/// bool out = vdp2_tvmd_vblank_out();
/// @endcode
static inline bool __always_inline
vdp2_tvmd_vblank_out(void)
{
    return ((vdp2_tvmd_tvstat_get() & 0x0008) == 0x0000);
}

// With the display off (TVMD's DISP 0) TVSTAT's VBLANK reads 1 all the time (ST-058-R2, TVSTAT, p.21): this wait
// returns at once, and vdp2_tvmd_vblank_out_wait never returns. vdp2_tvmd_vblank_in_next_wait counts fields either way.
/// @brief Waits until V-BLANK-IN starts (TVSTAT's VBLANK goes to 1).
/// @chip VDP2 (TVSTAT)
/// @details With the display off (TVMD's DISP 0) VBLANK reads 1 constantly, so this returns at once.
///
/// ### Example
/// @code{.c}
/// vdp2_tvmd_vblank_in_wait();
/// @endcode
static inline void __always_inline
vdp2_tvmd_vblank_in_wait(void)
{
    /* Wait until we're in V-BLANK-IN */
    while (vdp2_tvmd_vblank_out());
    /* Start of V-BLANK-IN */
}

/// @brief Waits until V-BLANK-OUT starts (TVSTAT's VBLANK goes to 0).
/// @chip VDP2 (TVSTAT)
/// @details With the display off (TVMD's DISP 0) VBLANK reads 1 constantly, so this never returns.
///
/// ### Example
/// @code{.c}
/// vdp2_tvmd_vblank_out_wait();
/// @endcode
static inline void __always_inline
vdp2_tvmd_vblank_out_wait(void)
{
    /* Wait until we're in V-BLANK-OUT */
    for (; vdp2_tvmd_vblank_in(); );
    /* Start of V-BLANK-OUT */
}

/// @brief Spins while EXTEN's bit 9 (EXLTEN) reads 1.
/// @chip VDP2 (EXTEN)
///
/// ### Example
/// @code{.c}
/// vdp2_tvmd_extern_wait();
/// @endcode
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
/// @brief Latches the H/V counters by reading EXTEN with EXLTEN temporarily cleared.
/// @chip VDP2 (EXTEN, TVSTAT)
/// @details Clears EXLTEN for the read, restores it after, then clears the latched EXLTFG flag.
///
/// ### Example
/// @code{.c}
/// vdp2_tvmd_extern_latch();
/// @endcode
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

/// @brief Returns the horizontal counter, masked to 10 bits.
/// @chip VDP2 (HCNT)
/// @return The horizontal counter value (0-1023).
///
/// ### Example
/// @code{.c}
/// uint16_t hc = vdp2_tvmd_hcount_get();
/// @endcode
static inline uint16_t __always_inline
vdp2_tvmd_hcount_get(void)
{
    volatile vdp2_ioregs_t * const vdp2_ioregs = (volatile vdp2_ioregs_t *)VDP2_IOREG_BASE;

    return (vdp2_ioregs->hcnt & 0x03FF);
}

/// @brief Returns the vertical counter, masked to 10 bits.
/// @chip VDP2 (VCNT)
/// @return The vertical counter value (0-1023).
///
/// ### Example
/// @code{.c}
/// uint16_t vc = vdp2_tvmd_vcount_get();
/// @endcode
static inline uint16_t __always_inline
vdp2_tvmd_vcount_get(void)
{
    volatile vdp2_ioregs_t * const vdp2_ioregs = (volatile vdp2_ioregs_t *)VDP2_IOREG_BASE;

    return (vdp2_ioregs->vcnt & 0x03FF);
}

// TVMD's LSMD (bits 7-6) and its double-density interlace (11B), ST-058-R2 TVMD.
/// @brief Bit position of the LSMD field in TVMD (bits 7-6).
#define VDP2_TVMD_LSMD_SHIFT  6
/// @brief Mask for the LSMD field in TVMD.
#define VDP2_TVMD_LSMD_MASK   0x0003
/// @brief LSMD value selecting double-density interlace.
#define VDP2_TVMD_LSMD_DOUBLE 0x0003

// Waits for the field's line scanline. In double-density interlace VCNT holds the line in VCT9-VCT1 and the
// field in VCT0 (0 odd, 1 even; the VCNT bit table, double-density row, which the 1996 correction leaves as it
// was): the line is the counter shifted down a bit, the field left out. Compared whole, a wait for line 0 in an
// even field never saw VCNT 0 and ran a whole field more, inside the VBLANK-OUT handler: the next VBLANK-OUT
// waited behind it and that field wrote no FBCR (#128).
//ok, 27-11-2026
/// @brief Waits until VCNT matches the given scanline, accounting for double-density interlace.
/// @chip VDP2 (VCNT, TVMD)
/// @details In double-density interlace the counter is shifted right by 1 to get the line number.
/// A line VCNT never holds is waited for for ever. In the V blank the console's counter jumps: with 224 lines on NTSC it
/// goes from 224 to about 232 and then from 489 to 511 (US Model 2, #604), so a wait for line 240 doesn't return. The
/// native emulator counts 224 to 262 there and returns (#989).
/// @param scanline The line number to wait for (masked to 0-1023).
///
/// ### Example
/// @code{.c}
/// vdp2_tvmd_vcount_wait(0);
/// @endcode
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

/// @brief Returns whether the console is PAL or NTSC from TVSTAT's bit 0.
/// @chip VDP2 (TVSTAT)
/// @return VDP2_TVMD_TV_STANDARD_PAL or VDP2_TVMD_TV_STANDARD_NTSC.
///
/// ### Example
/// @code{.c}
/// vdp2_tvmd_tv_standard_t std = vdp2_tvmd_tv_standard_get();
/// @endcode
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
/// @brief Returns the nominal field rate: 50 for PAL, 60 for NTSC.
/// @return 50 or 60 fields per second.
///
/// ### Example
/// @code{.c}
/// uint8_t rate = vdp2_tvmd_refresh_rate_get();
/// @endcode
static inline uint8_t __always_inline
vdp2_tvmd_refresh_rate_get(void)
{
    return (vdp2_tvmd_tv_standard_get() == VDP2_TVMD_TV_STANDARD_PAL) ? 50 : 60;
}

/// @brief Returns the current field scan (even or odd) from TVSTAT's bit 1.
/// @chip VDP2 (TVSTAT)
/// @return VDP2_TVMD_TV_FIELD_SCAN_EVEN or VDP2_TVMD_TV_FIELD_SCAN_ODD.
///
/// ### Example
/// @code{.c}
/// vdp2_tvmd_tv_field_t fs = vdp2_tvmd_field_scan_get();
/// @endcode
static inline vdp2_tvmd_tv_field_t __always_inline
vdp2_tvmd_field_scan_get(void)
{
    return (vdp2_tvmd_tv_field_t)((vdp2_tvmd_tvstat_get() >> 1) & 0x0001);
}

/// @brief Returns whether the VDP2 display is on (TVMD's DISP bit 15).
/// @chip VDP2 (TVMD)
/// @return true if DISP is set, false otherwise.
///
/// ### Example
/// @code{.c}
/// bool on = vdp2_tvmd_display();
/// @endcode
static inline bool __always_inline
vdp2_tvmd_display(void)
{
    volatile vdp2_ioregs_t * const vdp2_ioregs = (volatile vdp2_ioregs_t *)VDP2_IOREG_BASE;

    return ((vdp2_ioregs->tvmd & 0x8000) == 0x8000);
}

/// @brief Clears TVMD's DISP bit to turn the display off.
/// @chip VDP2 (TVMD)
///
/// ### Example
/// @code{.c}
/// vdp2_tvmd_display_clear();
/// @endcode
extern void vdp2_tvmd_display_clear(void);
/// @brief Sets TVMD's DISP bit to turn the display on.
/// @chip VDP2 (TVMD)
///
/// ### Example
/// @code{.c}
/// vdp2_tvmd_display_set();
/// @endcode
extern void vdp2_tvmd_display_set(void);
/// @brief Writes the current display resolution into the given pointers.
/// @param width Receives the horizontal resolution in pixels.
/// @param height Receives the vertical resolution in lines.
///
/// ### Example
/// @code{.c}
/// uint16_t w, h;
/// vdp2_tvmd_display_res_get(&w, &h);
/// @endcode
extern void vdp2_tvmd_display_res_get(uint16_t *width, uint16_t *height);
/// @brief Sets the display resolution, interlace mode, and CPU clock speed.
/// @chip VDP2 (TVMD)
/// @details May change the CPU clock and restart the slave CPU if the clock speed changes.
/// @param interlace Interlace mode (NONE, SINGLE, or DOUBLE).
/// @param horizontal Horizontal resolution and mode (NORMAL_A through HIRESO_BE).
/// @param vertical Vertical resolution (224, 240, or 256 lines).
///
/// ### Example
/// @code{.c}
/// vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A,
///   VDP2_TVMD_VERT_224);
/// @endcode
extern void vdp2_tvmd_display_res_set(vdp2_tvmd_interlace_t interlace, vdp2_tvmd_horz_t horizontal,
  vdp2_tvmd_vert_t vertical);
/// @brief Enables or disables the back screen border (TVMD's BDCLMD bit).
/// @chip VDP2 (TVMD)
/// @param enable true to enable the border, false to disable it.
///
/// ### Example
/// @code{.c}
/// vdp2_tvmd_border_set(true);
/// @endcode
extern void vdp2_tvmd_border_set(bool enable);

// Waits for the start of the V blank count times, from outside it: count fields, with the display on or off (#416).
// On, by TVSTAT's VBLANK; off, when that bit reads 1 all the time, by the V counter, which it latches by reading
// EXTEN. With a Stunner's latch on (vdp2_tvmd_external_latch_set()) a shot not yet taken is kept for
// vdp2_tvmd_external_latch_get() (#1199); vdp2_tvmd_vcount_wait and vdp2_tvmd_extern_latch drop it.
// The V counter runs with the display off on a console as with it on (vdp2_tvmd.c, #416).
/// @brief Waits for the start of V-BLANK-IN a given number of times.
/// @details Counts fields whether the display is on or off; with the display off it uses the V counter.
/// @param count Number of V-BLANK-IN periods to wait for.
///
/// ### Example
/// @code{.c}
/// vdp2_tvmd_vblank_in_next_wait(1);
/// @endcode
extern void vdp2_tvmd_vblank_in_next_wait(uint32_t count);

// What vdp2_tvmd_vblank_in_next_wait counts fields by, asked once, for a loop that counts fields while it does other
// work: the CD block's reads bound their wait for a sector by them (#911, Sebastian Toyos, 21-12-2026). The same
// sources as that wait, so with the display off the V counter is latched, a Stunner's shot not yet taken kept aside.
/// @brief Whether the beam is in the V blank, with the display on or off.
/// @details On, TVSTAT's VBLANK; off, the V counter past the display's lines. A loop that sees it go from false to
/// true has seen a field start.
/// @return True while the beam is in the V blank.
///
/// ### Example
/// @code{.c}
/// bool was = vdp2_tvmd_vblank_get();
/// uint32_t fields = 0;
/// while (fields < 60) {
/// 	const bool is = vdp2_tvmd_vblank_get();
/// 	fields += (is && !was) ? 1 : 0;
/// 	was = is;
/// }
/// @endcode
extern bool vdp2_tvmd_vblank_get(void);

// The Stunner's latch (#36, Stunner bulletin "Initialization" and "Reading Coordinates"): with enable, EXTEN's
// EXLTEN goes to 1 in the register and in vdp2_sync()'s copy, so the H/V counters latch on port bit 6 (SMPC EXLE)
// instead of on reads of EXTEN.
/// @brief Sets or clears EXLTEN in EXTEN to control the external latch source.
/// @chip VDP2 (EXTEN)
/// @details Writes the register directly and updates the shadow copy used by vdp2_sync().
/// @param enable true to set EXLTEN (latch on external signal), false to clear it.
///
/// ### Example
/// @code{.c}
/// vdp2_tvmd_external_latch_set(true);
/// @endcode
extern void vdp2_tvmd_external_latch_set(bool enable);

// Whether the counters latched on the external signal since the last call (TVSTAT's EXLTFG, kept by
// vdp2_tvmd_tvstat_get()); if so, HCNT and VCNT as latched, 10 bits each (ST-058-R2, HCNT and VCNT).
/// @brief Returns whether the counters latched on the external signal, and reads them.
/// @chip VDP2 (TVSTAT, HCNT, VCNT)
/// @param hcnt Receives the latched horizontal counter if a latch occurred.
/// @param vcnt Receives the latched vertical counter if a latch occurred.
/// @return true if a new latch was available, false otherwise.
///
/// ### Example
/// @code{.c}
/// uint16_t hc, vc;
/// bool latched = vdp2_tvmd_external_latch_get(&hc, &vc);
/// @endcode
extern bool vdp2_tvmd_external_latch_get(uint16_t *hcnt, uint16_t *vcnt);

__END_DECLS

#endif /* !_JANUS_VDP2_TVMD_H_ */
