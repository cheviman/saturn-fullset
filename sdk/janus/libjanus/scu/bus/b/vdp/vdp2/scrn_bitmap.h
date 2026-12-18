/*
 * Copyright (c) Israel Jacquez
 * See LICENSE for details.
 *
 * Israel Jacquez <mrkotfw@gmail.com>
 */

#ifndef _JANUS_VDP2_SCRN_BITMAP_H_
#define _JANUS_VDP2_SCRN_BITMAP_H_

/// @file
/// @brief Declares bitmap format configuration types and functions for VDP2 NBG0, NBG1, and RBG0
/// screens.

#include <assert.h>
#include <stdint.h>

#include <vdp2/scrn_macros.h>
#include <vdp2/scrn_shared.h>

#include <vdp2/map.h>
#include <vdp2/vram.h>

__BEGIN_DECLS

/// @brief Bitmap size for a VDP2 screen, encoding the pixel dimensions of the bitmap area.
typedef enum vdp2_scrn_bitmap_size {
    /// @brief Bitmap size 512x256 (value 0x0000).
    VDP2_SCRN_BITMAP_SIZE_512X256  = 0x0000,
    /// @brief Bitmap size 512x512 (value 0x0004).
    VDP2_SCRN_BITMAP_SIZE_512X512  = 0x0004,
    /// @brief Bitmap size 1024x256 (value 0x0008).
    VDP2_SCRN_BITMAP_SIZE_1024X256 = 0x0008,
    /// @brief Bitmap size 1024x512 (value 0x000C).
    VDP2_SCRN_BITMAP_SIZE_1024X512 = 0x000C
} __packed vdp2_scrn_bitmap_size_t;

/// @brief Bitmap format descriptor holding screen type, colour count, size, and base addresses.
/// @details Pass to vdp2_scrn_bitmap_format_set to configure a bitmap screen in one call.
typedef struct vdp2_scrn_bitmap_format {
    /// @brief Target screen: VDP2_SCRN_NBG0, VDP2_SCRN_NBG1, VDP2_SCRN_RBG0, or their PA/PB variants.
    vdp2_scrn_t scroll_screen;
    /// @brief Colour count: 16, 256, 2048 colours, or direct RGB.
    vdp2_scrn_ccc_t ccc;
    /// @brief Bitmap size; one of the VDP2_SCRN_BITMAP_SIZE_* values.
    vdp2_scrn_bitmap_size_t bitmap_size;
    /// @brief CRAM base address for the palette.
    vdp2_cram_t palette_base;
    /// @brief VRAM base address of the bitmap.
    vdp2_vram_t bitmap_base;
} __packed __aligned(4) vdp2_scrn_bitmap_format_t;

static_assert(sizeof(vdp2_scrn_bitmap_format_t) == 16);

/// @brief Sets colour count, base address, and size for a bitmap screen in one call.
/// @chip VDP2 (chctla, chctlb, bmpna, bmpnb, mpofn, mpofr shadow registers)
/// @param bitmap_format Pointer to the format descriptor.
///
/// ### Example
/// @code{.c}
/// vdp2_scrn_bitmap_format_t fmt = {
///     VDP2_SCRN_NBG0, VDP2_SCRN_CCC_PALETTE_256,
///     VDP2_SCRN_BITMAP_SIZE_512X256, VDP2_CRAM_ADDR(0), VDP2_VRAM_ADDR(0, 0)
/// };
/// vdp2_scrn_bitmap_format_set(&fmt);
/// @endcode
extern void vdp2_scrn_bitmap_format_set(const vdp2_scrn_bitmap_format_t *bitmap_format);
/// @brief Sets the colour count and palette number for a bitmap screen.
/// @chip VDP2 (chctla, chctlb, bmpna, bmpnb shadow registers)
/// @param bitmap_format Pointer to the format descriptor.
///
/// ### Example
/// @code{.c}
/// vdp2_scrn_bitmap_format_t fmt = {
///     VDP2_SCRN_NBG0, VDP2_SCRN_CCC_PALETTE_256,
///     VDP2_SCRN_BITMAP_SIZE_512X256, VDP2_CRAM_ADDR(0), VDP2_VRAM_ADDR(0, 0)
/// };
/// vdp2_scrn_bitmap_ccc_set(&fmt);
/// @endcode
extern void vdp2_scrn_bitmap_ccc_set(const vdp2_scrn_bitmap_format_t *bitmap_format);
/// @brief Sets the VRAM bank base address for a bitmap screen.
/// @chip VDP2 (mpofn, mpofr shadow registers)
/// @param bitmap_format Pointer to the format descriptor.
///
/// ### Example
/// @code{.c}
/// vdp2_scrn_bitmap_format_t fmt = {
///     VDP2_SCRN_NBG0, VDP2_SCRN_CCC_PALETTE_256,
///     VDP2_SCRN_BITMAP_SIZE_512X256, VDP2_CRAM_ADDR(0), VDP2_VRAM_ADDR(0, 0)
/// };
/// vdp2_scrn_bitmap_base_set(&fmt);
/// @endcode
extern void vdp2_scrn_bitmap_base_set(const vdp2_scrn_bitmap_format_t *bitmap_format);
/// @brief Sets the bitmap size for a bitmap screen.
/// @chip VDP2 (chctla, chctlb shadow registers)
/// @param bitmap_format Pointer to the format descriptor.
///
/// ### Example
/// @code{.c}
/// vdp2_scrn_bitmap_format_t fmt = {
///     VDP2_SCRN_NBG0, VDP2_SCRN_CCC_PALETTE_256,
///     VDP2_SCRN_BITMAP_SIZE_512X256, VDP2_CRAM_ADDR(0), VDP2_VRAM_ADDR(0, 0)
/// };
/// vdp2_scrn_bitmap_size_set(&fmt);
/// @endcode
extern void vdp2_scrn_bitmap_size_set(const vdp2_scrn_bitmap_format_t *bitmap_format);

__END_DECLS

#endif /* !_JANUS_VDP2_SCRN_BITMAP_H_ */
