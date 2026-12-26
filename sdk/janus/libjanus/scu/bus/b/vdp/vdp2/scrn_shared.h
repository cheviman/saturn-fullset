/*
 * Copyright (c) Israel Jacquez
 * See LICENSE for details.
 *
 * Israel Jacquez <mrkotfw@gmail.com>
 */

#ifndef _JANUS_VDP2_SCRN_SHARED_H_
#define _JANUS_VDP2_SCRN_SHARED_H_

/// @file
/// @brief VDP2 screen layer identifiers, display masks, colour depths, and shared functions for
/// back screen, display on/off, priority, and scroll position.

#include <sys/cdefs.h>

#include <stdbool.h>
#include <stdint.h>

#include <gamemath/color.h>
#include <gamemath/fix16.h>

#include <vdp2/vram.h>

__BEGIN_DECLS

/// @brief Identifies a VDP2 screen layer by its bit position.
typedef enum vdp2_scrn {
    /// @brief No screen layer; value 0.
    VDP2_SCRN_NONE    = 0,
    /// Normal background.
    VDP2_SCRN_NBG0    = 1 << 0,
    /// Normal background.
    VDP2_SCRN_NBG1    = 1 << 1,
    /// Normal background.
    VDP2_SCRN_NBG2    = 1 << 2,
    /// Normal background.
    VDP2_SCRN_NBG3    = 1 << 3,
    /// Rotational background.
    VDP2_SCRN_RBG0    = 1 << 4,
    /// Sprite layer.
    VDP2_SCRN_SPRITE  = 1 << 5,
    /// Back screen.
    VDP2_SCRN_BACK    = 1 << 6,
    /// Rotational background Parameter A.
    VDP2_SCRN_RBG0_PA = 1 << 7,
    /// Rotational background Parameter B.
    VDP2_SCRN_RBG0_PB = 1 << 8
} vdp2_scrn_t;

/// @brief BGON values: DISPTP_* are a screen's display bit (bits 5-0); DISP_* add the bit 8 above it
/// (VDP2_SCRN_DISP_RBG1 is 0x0120).
typedef enum vdp2_scrn_disp {
    /// @brief No display bits set; value 0x0000.
    VDP2_SCRN_DISPTP_NONE = 0x0000,
    /// Normal background.
    VDP2_SCRN_DISPTP_NBG0 = 0x0001,
    /// Normal background.
    VDP2_SCRN_DISPTP_NBG1 = 0x0002,
    /// Normal background.
    VDP2_SCRN_DISPTP_NBG2 = 0x0004,
    /// Normal background.
    VDP2_SCRN_DISPTP_NBG3 = 0x0008,
    /// Rotational background.
    VDP2_SCRN_DISPTP_RBG0 = 0x0010,
    /// Rotational background.
    VDP2_SCRN_DISPTP_RBG1 = 0x0020,

    /// @brief All layers off; value 0.
    VDP2_SCRN_DISP_NONE   = 0,
    /// Normal background.
    VDP2_SCRN_DISP_NBG0   = 0x0101,
    /// Normal background.
    VDP2_SCRN_DISP_NBG1   = 0x0202,
    /// Normal background.
    VDP2_SCRN_DISP_NBG2   = 0x0404,
    /// Normal background.
    VDP2_SCRN_DISP_NBG3   = 0x0808,
    /// Rotational background.
    VDP2_SCRN_DISP_RBG0   = 0x1010,
    /// Rotational background.
    VDP2_SCRN_DISP_RBG1   = 0x0120
} vdp2_scrn_disp_t;

/// @brief Colour count capability for a screen layer (CHCN field values).
typedef enum vdp2_scrn_ccc {
    /// @brief 16 colours (4 bits per pixel).
    VDP2_SCRN_CCC_PALETTE_16   = 0,
    /// @brief 256 colours (8 bits per pixel).
    VDP2_SCRN_CCC_PALETTE_256  = 1,
    /// @brief 2048 colours (11 bits per pixel).
    VDP2_SCRN_CCC_PALETTE_2048 = 2,
    /// @brief 32,768 colours (15 bits per pixel).
    VDP2_SCRN_CCC_RGB_32768    = 3,
    /// @brief 16,777,216 colours (24 bits per pixel, RGB 8:8:8).
    VDP2_SCRN_CCC_RGB_16770000 = 4
} __packed vdp2_scrn_ccc_t;

/// @brief Fills a one-pixel back screen table at the given VRAM address with a single colour.
/// @chip VDP2, writes shadow back state for a later vdp2_scrn_back_sync
/// @param vram VRAM address where the single-colour entry is placed.
/// @param color The RGB1555 colour to fill.
///
/// ### Example
/// @code{.c}
/// vdp2_scrn_back_color_set(VDP2_VRAM_ADDR(3, 0x0001FFFE), RGB1555(0, 0, 0, 0));
/// @endcode
extern void vdp2_scrn_back_color_set(vdp2_vram_t vram, rgb1555_t color);
/// @brief Copies a buffer of RGB1555 pixels into the back screen table at the given VRAM address.
/// @chip VDP2, writes shadow back state for a later vdp2_scrn_back_sync
/// @param vram VRAM address where the buffer is placed.
/// @param buffer Pointer to the pixel data.
/// @param count Number of pixels to write.
///
/// ### Example
/// @code{.c}
/// extern rgb1555_t sky[224]; // the program's own, a colour for each line
/// vdp2_scrn_back_buffer_set(VDP2_VRAM_ADDR(3, 0x0001FC00), sky, 224);
/// @endcode
extern void vdp2_scrn_back_buffer_set(vdp2_vram_t vram, const rgb1555_t *buffer, uint32_t count);
/// @brief Enqueues a DMA transfer of the pending back screen buffer to VRAM.
/// @chip VDP2, issues a DMA via vdp_dma_enqueue using the stored back buffer and VRAM address
/// @details Does nothing if no back buffer has been set (length is zero). A call the queue has no room for copies
/// nothing (vdp_dma_enqueue returns false); the buffer stays set, so the next call queues it again (#823). A program
/// that calls this once must call it again when the queue was full.
///
/// ### Example
/// @code{.c}
/// vdp2_scrn_back_sync();
/// @endcode
extern void vdp2_scrn_back_sync(void);

/// @brief The back screen's single colour written at an address now, and BKTA pointing at it (#581).
///
/// @details BKTAU and BKTAL, as one longword, get the address in words, all 32 bits of the shift: the bits the
/// VDP2 doesn't read (BKTAU's 14 to 3) carry the address's high bits, so a CPU address 25E3FFFEH gives 12F1 and FFFF;
/// BKCLMD, bit 15, is 0, one colour (ST-058-R2 7.2, Back Screen Table Address
/// Register, p. 176). Unlike @ref vdp2_scrn_back_color_set, no bit is cleared and nothing is kept for a later sync.
///
/// @param address Where the colour goes, as the CPU writes it: a multiple of 2.
/// @param color The colour.
///
/// ### Example
/// @code{.c}
/// // one colour for the whole back screen, its table in bank 3's last word
/// vdp2_scrn_back_color_address_set(VDP2_VRAM_ADDR(3, VDP2_VRAM_BSIZE_4 - 2), RGB1555(1, 0, 0, 8));
/// @endcode
extern void vdp2_scrn_back_color_address_set(uint32_t address, rgb1555_t color);

/// @brief Returns the current BGON shadow register value.
/// @chip VDP2, reads shadow_regs.bgon
/// @return The current display mask.
///
/// ### Example
/// @code{.c}
/// vdp2_scrn_disp_t disp = vdp2_scrn_display_get();
/// @endcode
extern vdp2_scrn_disp_t vdp2_scrn_display_get(void);
/// @brief Sets the BGON shadow register to the given display mask.
/// @chip VDP2, writes shadow_regs.bgon
/// @param disp_mask The display mask to store.
///
/// ### Example
/// @code{.c}
/// vdp2_scrn_display_set(VDP2_SCRN_DISP_NONE);
/// @endcode
extern void vdp2_scrn_display_set(vdp2_scrn_disp_t disp_mask);

/// @brief The external screen's area (EXTEN's DASEL): where the VDP2 shows the data that comes in.
typedef enum vdp2_scrn_external_area {
    /// @brief The display area the screen mode sets (vdp2_tvmd_display_res_set()).
    VDP2_SCRN_EXTERNAL_AREA_DISPLAY  = 0,
    /// @brief The standard display area: the one the screen mode sets and its border (ST-058-R2, Figure 2.2).
    //? Read from the manual's two lines for DASEL (15.3's bit map, EXTEN) and Figure 2.2; not measured.
    VDP2_SCRN_EXTERNAL_AREA_STANDARD = 1
} vdp2_scrn_external_area_t;

/* #1061. The external screen (EXBG): 24 bits of colour a dot that a card in the cartridge slot, or the Video CD card,
 * drives into the VDP2, which shows them in NBG1's place (ST-058-R2, 2.5, EXTEN, p. 19-21). NBG1's registers set it
 * (Table 2.2, p. 21), so the calls that take VDP2_SCRN_NBG1 do: priority, windows, colour calculation, colour offset,
 * shadow and the line colour screen. NBG1's special priority mode has to be 0 (11.2's note, p. 229), and with equal
 * priorities the external screen goes where NBG1 does (Table 11.1). NBG1's own cells or bit map aren't shown meanwhile.
 * N1CHCN at 10B or 11B takes NBG3 off the display for NBG1 (p. 61): dbgio's text is NBG3, and dbgio stops the program
 * when its text can't show. docs/research.md has the connector's lines. */
//? Not known, none of it measured on a console (#1061): whether it works at all; what the VDP2 shows with EXBGEN at 1
//? and nothing in the slot; EXON's polarity (the line that says the data is valid); whether EXBG0-7 is red, 8-15 green and
//? 16-23 blue; whether NBG3 goes off with the external screen's 24 bits as with NBG1's colours; whether NBG1's BGON
//? display bit is needed (Table 2.2 has its N1TPON and not N1ON: Janus's VDP2_SCRN_DISP_NBG1 sets both), and whether its
//? VRAM reads, which nothing should use, may be left out of the cycle patterns.
/// @brief Shows the external screen in NBG1's place, or gives the place back to NBG1.
/// @chip VDP2, writes shadow_regs.exten (EXBGEN, DASEL) and shadow_regs.chctla (N1CHCN, N1BMEN)
/// @details The registers are the next vdp2_sync()'s, except that a latch of the counters before it (the waits of
/// vdp2/tvmd.h) may write EXTEN sooner. Display and priority are NBG1's: vdp2_scrn_display_set() with
/// VDP2_SCRN_DISP_NBG1 and vdp2_scrn_priority_set(). With enable at false only EXBGEN and DASEL are cleared: NBG1's
/// format is set again with vdp2_scrn_cell_format_set() or vdp2_scrn_bitmap_format_set(). No emulator shows an external
/// screen.
/// @param enable true to take the external screen, false to leave it.
/// @param ccc The colours of the data: VDP2_SCRN_CCC_RGB_16770000, the 24 bits, which NBG1 doesn't have and the external
/// screen does (N1CHCN at 11B, ST-058-R2, 4.5, p. 61, its note), or a palette format; VDP2_SCRN_CCC_RGB_32768 isn't one of
/// them, its code being the 24 bits'. Not used with enable at false.
/// @param area Where it is shown. Not used with enable at false.
///
/// ### Example
/// @code{.c}
/// // The cartridge's picture over the other screens and behind the sprites
/// vdp2_scrn_external_set(true, VDP2_SCRN_CCC_RGB_16770000, VDP2_SCRN_EXTERNAL_AREA_DISPLAY);
/// vdp2_scrn_priority_set(VDP2_SCRN_NBG1, 5);
/// vdp2_sprite_priority_set(0, 6);
/// vdp2_scrn_display_set(VDP2_SCRN_DISP_NBG1);
/// vdp2_sync();
/// @endcode
extern void vdp2_scrn_external_set(bool enable, vdp2_scrn_ccc_t ccc, vdp2_scrn_external_area_t area);

/// @brief Sets the priority of a scroll screen by writing the matching field in PRINA,
/// PRINB, or PRIR.
/// @chip VDP2, writes shadow_regs.prina, prinb, or prir
/// @param scroll_screen The screen whose priority to set (NBG0-NBG3 or RBG0).
/// @param priority Priority value 0-7; only the low 3 bits are used.
///
/// ### Example
/// @code{.c}
/// vdp2_scrn_priority_set(VDP2_SCRN_NBG3, 7);
/// @endcode
extern void vdp2_scrn_priority_set(vdp2_scrn_t scroll_screen, uint8_t priority);
/// @brief Returns the priority of a scroll screen from PRINA, PRINB, or PRIR.
/// @chip VDP2, reads shadow_regs.prina, prinb, or prir
/// @param scroll_screen The screen to query.
/// @return Priority 0-7, or 255 (-1 as uint8_t) for a screen it doesn't take.
///
/// ### Example
/// @code{.c}
/// uint8_t pri = vdp2_scrn_priority_get(VDP2_SCRN_NBG0);
/// @endcode
extern uint8_t vdp2_scrn_priority_get(vdp2_scrn_t scroll_screen);

/// @brief Sets the horizontal scroll position of a screen.
/// @chip VDP2, writes shadow_regs.sc0, sc1, scn2, or scn3 (x component)
/// @param scroll_screen The screen to scroll.
/// @param scroll New horizontal scroll value as fix16.
///
/// ### Example
/// @code{.c}
/// vdp2_scrn_scroll_x_set(VDP2_SCRN_NBG0, FIX16(0.5f));
/// @endcode
extern void vdp2_scrn_scroll_x_set(vdp2_scrn_t scroll_screen, fix16_t scroll);
/// @brief Adds a delta to the current horizontal scroll position of a screen.
/// @chip VDP2, updates shadow_regs.sc0, sc1, scn2, or scn3 (x component)
/// @param scroll_screen The screen to scroll.
/// @param delta Amount to add to the current horizontal scroll.
///
/// ### Example
/// @code{.c}
/// vdp2_scrn_scroll_x_update(VDP2_SCRN_NBG0, FIX16(1.0f));
/// @endcode
extern void vdp2_scrn_scroll_x_update(vdp2_scrn_t scroll_screen, fix16_t delta);
/// @brief Sets the vertical scroll position of a screen.
/// @chip VDP2, writes shadow_regs.sc0, sc1, scn2, or scn3 (y component)
/// @param scroll_screen The screen to scroll.
/// @param scroll New vertical scroll value as fix16.
///
/// ### Example
/// @code{.c}
/// vdp2_scrn_scroll_y_set(VDP2_SCRN_NBG0, FIX16(0.5f));
/// @endcode
extern void vdp2_scrn_scroll_y_set(vdp2_scrn_t scroll_screen, fix16_t scroll);
/// @brief Adds a delta to the current vertical scroll position of a screen.
/// @chip VDP2, updates shadow_regs.sc0, sc1, scn2, or scn3 (y component)
/// @param scroll_screen The screen to scroll.
/// @param delta Amount to add to the current vertical scroll.
///
/// ### Example
/// @code{.c}
/// vdp2_scrn_scroll_y_update(VDP2_SCRN_NBG0, FIX16(1.0f));
/// @endcode
extern void vdp2_scrn_scroll_y_update(vdp2_scrn_t scroll_screen, fix16_t delta);

__END_DECLS

#endif /* !_JANUS_VDP2_SCRN_SHARED_H_ */
