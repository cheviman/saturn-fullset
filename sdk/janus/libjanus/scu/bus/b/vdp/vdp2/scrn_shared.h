/*
 * Copyright (c) Israel Jacquez
 * See LICENSE for details.
 *
 * Israel Jacquez <mrkotfw@gmail.com>
 */

#ifndef _JANUS_VDP2_SCRN_SHARED_H_
#define _JANUS_VDP2_SCRN_SHARED_H_

#include <sys/cdefs.h>

#include <stdint.h>

#include <gamemath/color.h>
#include <gamemath/fix16.h>

#include <vdp2/vram.h>

__BEGIN_DECLS

typedef enum vdp2_scrn {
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

typedef enum vdp2_scrn_disp {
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

typedef enum vdp2_scrn_ccc {
    VDP2_SCRN_CCC_PALETTE_16   = 0,
    VDP2_SCRN_CCC_PALETTE_256  = 1,
    VDP2_SCRN_CCC_PALETTE_2048 = 2,
    VDP2_SCRN_CCC_RGB_32768    = 3,
    VDP2_SCRN_CCC_RGB_16770000 = 4
} __packed vdp2_scrn_ccc_t;

extern void vdp2_scrn_back_color_set(vdp2_vram_t vram, rgb1555_t color);
extern void vdp2_scrn_back_buffer_set(vdp2_vram_t vram, const rgb1555_t *buffer, uint32_t count);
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
extern void vdp2_scrn_back_color_address_set(uint32_t address, rgb1555_t color);

extern vdp2_scrn_disp_t vdp2_scrn_display_get(void);
extern void vdp2_scrn_display_set(vdp2_scrn_disp_t disp_mask);

extern void vdp2_scrn_priority_set(vdp2_scrn_t scroll_screen, uint8_t priority);
extern uint8_t vdp2_scrn_priority_get(vdp2_scrn_t scroll_screen);

extern void vdp2_scrn_scroll_x_set(vdp2_scrn_t scroll_screen, fix16_t scroll);
extern void vdp2_scrn_scroll_x_update(vdp2_scrn_t scroll_screen, fix16_t delta);
extern void vdp2_scrn_scroll_y_set(vdp2_scrn_t scroll_screen, fix16_t scroll);
extern void vdp2_scrn_scroll_y_update(vdp2_scrn_t scroll_screen, fix16_t delta);

__END_DECLS

#endif /* !_JANUS_VDP2_SCRN_SHARED_H_ */
