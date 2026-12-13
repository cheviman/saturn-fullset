/*
 * Copyright (c) Israel Jacquez
 * See LICENSE for details.
 *
 * Israel Jacquez <mrkotfw@gmail.com>
 */

#ifndef _JANUS_VDP2_SCRN_MACROS_H_
#define _JANUS_VDP2_SCRN_MACROS_H_

/// @file
/// @brief Macros for computing VDP2 screen page and plane sizes and for building PND configuration
/// words.

#include <stdbool.h>
#include <stdint.h>

#include <vdp2/vram.h>

__BEGIN_DECLS

/// @brief Returns the plane_size field from a format structure.
/// @param format Screen format structure.
#define VDP2_SCRN_PAGE_COUNT_CALCULATE(format)                                 \
    ((format)->plane_size)

/// @brief A page's width or height in characters: 64 for 1x1-cell characters, else 32.
/// @param format Screen format structure providing char_size.
#define VDP2_SCRN_PAGE_WIDTH_CALCULATE(format)                                 \
    (((format)->char_size == VDP2_SCRN_CHAR_SIZE_1X1) ? 64 : 32)

/// @brief A page's width or height in characters: 64 for 1x1-cell characters, else 32.
/// @param format Screen format structure providing char_size.
#define VDP2_SCRN_PAGE_HEIGHT_CALCULATE(format)                                \
    (((format)->char_size == VDP2_SCRN_CHAR_SIZE_1X1) ? 64 : 32)

/// @brief A page's characters: 64*64 (4096) for 1x1-cell characters, else 32*32 (1024).
/// @param format Screen format structure providing char_size.
#define VDP2_SCRN_PAGE_DIMENSION_CALCULATE(format)                             \
    (((format)->char_size == VDP2_SCRN_CHAR_SIZE_1X1)                          \
        ? (64 * 64)                                                            \
        : (32 * 32))

/// @brief Returns plane_size unchanged.
/// @param plane_size Plane size value.
#define VDP2_SCRN_PAGE_COUNT_M_CALCULATE(plane_size)                           \
    (plane_size)

/// @brief A page's width or height in characters: 64 for 1x1-cell characters, else 32.
/// @param char_size Cell size (VDP2_SCRN_CHAR_SIZE_1X1 or 2x2).
#define VDP2_SCRN_PAGE_WIDTH_M_CALCULATE(char_size)                            \
    (((char_size) == VDP2_SCRN_CHAR_SIZE_1X1) ? 64 : 32)

/// @brief A page's width or height in characters: 64 for 1x1-cell characters, else 32.
/// @param char_size Cell size (VDP2_SCRN_CHAR_SIZE_1X1 or 2x2).
#define VDP2_SCRN_PAGE_HEIGHT_M_CALCULATE(char_size)                           \
    (((char_size) == VDP2_SCRN_CHAR_SIZE_1X1) ? 64 : 32)

/// @brief A page's characters: 64*64 (4096) for 1x1-cell characters, else 32*32 (1024).
/// @param char_size Cell size (VDP2_SCRN_CHAR_SIZE_1X1 or 2x2).
#define VDP2_SCRN_PAGE_DIMENSION_M_CALCULATE(char_size)                        \
    (((char_size) == VDP2_SCRN_CHAR_SIZE_1X1) ? (64 * 64) : (32 * 32))

/*-
 * Possible values for VDP2_SCRN_PAGE_SIZE_CALCULATE() (in bytes):
 * +----------+-----------+---------------+
 * | PND size | Cell size | Size of page  |
 * +----------+-----------+---------------+
 * | 1-word   | 2x2       | 0x0800        |
 * | 2-word   | 2x2       | 0x1000        |
 * | 1-word   | 1x1       | 0x2000        |
 * | 2-word   | 1x1       | 0x4000        |
 * +----------+-----------+---------------+
 *
 * Page dimension is 64x64 if cell size is 1x1.
 * Page dimension is 32x32 if cell size is 2x2 */
/// @brief Page size in bytes: dimension times pnd_size times 2.
/// @param format Screen format structure providing char_size and pnd_size.
#define VDP2_SCRN_PAGE_SIZE_CALCULATE(format)                                  \
    (VDP2_SCRN_PAGE_DIMENSION_CALCULATE(format) * ((format)->pnd_size * 2))

/// @brief Page size in bytes: dimension times pnd_size times 2.
/// @param char_size Cell size (VDP2_SCRN_CHAR_SIZE_1X1 or 2x2).
/// @param pnd_size PND word size.
#define VDP2_SCRN_PAGE_SIZE_M_CALCULATE(char_size, pnd_size)                   \
    (VDP2_SCRN_PAGE_DIMENSION_M_CALCULATE(char_size) * ((pnd_size) * 2))

/*-
 * Possible vales for VDP2_SCRN_PLANE_SIZE_CALCULATE() (in bytes):
 * +------------+----------+-----------+---------------+
 * | Plane size | PND size | Cell size | Size of plane |
 * +------------+----------+-----------+---------------+
 * | 1x1        | 1-word   | 1x1       | 0x2000        |
 * |            | 1-word   | 2x2       | 0x0800        |
 * |            | 2-word   | 1x1       | 0x4000        |
 * |            | 2-word   | 2x2       | 0x1000        |
 * +------------+----------+-----------+---------------+
 * | 2x1        | 1-word   | 1x1       | 0x4000        |
 * |            | 1-word   | 2x2       | 0x1000        |
 * |            | 2-word   | 1x1       | 0x8000        |
 * |            | 2-word   | 2x2       | 0x2000        |
 * +------------+----------+-----------+---------------+
 * | 2x2        | 1-word   | 1x1       | 0x8000        |
 * |            | 1-word   | 2x2       | 0x2000        |
 * |            | 2-word   | 1x1       | 0x10000       |
 * |            | 2-word   | 2x2       | 0x4000        |
 * +------------+----------+-----------+---------------+
 */

/// @brief Plane size in bytes: plane_size times the page size.
/// @param format Screen format structure providing plane_size, char_size, and pnd_size.
#define VDP2_SCRN_PLANE_SIZE_CALCULATE(format)                                 \
    (((format)->plane_size) * VDP2_SCRN_PAGE_SIZE_CALCULATE(format))

/*-
 * Possible values (plane count) that can fit within a 4Mbit VRAM bank:
 *
 * +-------------+------------+----------+------------+------------+
 * | Planes/bank | Char. size | PND size | Plane dim. | Plane size |
 * +-------------+------------+----------+------------+------------+
 * | 16          | 1x1        | 1-word   | 1x1        | 0x002000   |
 * | 64          | 2x2        | 1-word   | 1x1        | 0x000800   |
 * |  8          | 1x1        | 2-word   | 1x1        | 0x004000   |
 * | 32          | 2x2        | 2-word   | 1x1        | 0x001000   |
 * +-------------+------------+----------+------------+------------+
 * |  8          | 1x1        | 1-word   | 2x1        | 0x004000   |
 * | 32          | 2x2        | 1-word   | 2x1        | 0x001000   |
 * |  4          | 1x1        | 2-word   | 2x1        | 0x008000   |
 * | 16          | 2x2        | 2-word   | 2x1        | 0x002000   |
 * +-------------+------------+----------+------------+------------+
 * |  4          | 1x1        | 1-word   | 2x2        | 0x008000   |
 * | 16          | 2x2        | 1-word   | 2x2        | 0x002000   |
 * |  2          | 1x1        | 2-word   | 2x2        | 0x010000   |
 * |  8          | 2x2        | 2-word   | 2x2        | 0x004000   |
 * +-------------+------------+----------+------------+------------+
 */

/// @brief Number of planes of the given format that fit in half of VRAM (256 KB).
/// @param format Screen format structure.
#define VDP2_SCRN_PLANES_2_CNT_CALCULATE(format)                               \
    (VDP2_VRAM_BSIZE_2 / VDP2_SCRN_PLANE_SIZE_CALCULATE((format)))

/// @brief Number of planes of the given format that fit in a quarter of VRAM (128 KB).
/// @param format Screen format structure.
#define VDP2_SCRN_PLANES_4_CNT_CALCULATE(format)                               \
    (VDP2_VRAM_BSIZE_4 / VDP2_SCRN_PLANE_SIZE_CALCULATE((format)))

/*-
 * Configuration table mapping. Depending on how the normal/rotational
 * background is set up, choose a config:
 * +-----+--------+------+-----------+------------+------------+-------------+
 * | CFG | PND    | Cell | Aux. mode | Page size  | Pal. banks | Color count |
 * +-----+--------+------+-----------+------------+------------+-------------+
 * | 0   | 1-word | 1x1  | 0         | 0x0400     | 128        | 16          |
 * | 1   | 1-word | 1x1  | 1         | 0x1000     | 128        | 16          |
 * | 2   | 1-word | 2x2  | 0         | 0x0400     | 128        | 16          |
 * | 3   | 1-word | 2x2  | 1         | 0x1000     | 128        | 16          |
 * | 4   | 1-word | 1x1  | 0         | 0x0200     | 8          | 16,256,2048 |
 * | 5   | 1-word | 1x1  | 1         | 0x0800     | 8          | 16,256,2048 |
 * | 6   | 1-word | 2x2  | 0         | 0x0200     | 8          | 16,256,2048 |
 * | 7   | 1-word | 2x2  | 1         | 0x0800     | 8          | 16,256,2048 |
 * | 8   | 2-word | X    | X         | 0x8000     | 8/128      | 16,256,2048 |
 * +-----+--------+------+-----------+------------+------------+-------------+
 */

/// @brief Extracts the character pattern number by shifting addr right by 5.
/// @param addr Address to extract the pattern number from.
#define VDP2_SCRN_PND_CP_NUM(addr)              (((uint32_t)(addr)) >> 5)
/// @brief Extracts the palette number for CRAM mode 0 from cram_addr (bits 5-11).
/// @param cram_addr CRAM address.
#define VDP2_SCRN_PND_MODE_0_PAL_NUM(cram_addr) ((((uint32_t)(cram_addr)) >> 5) & 0x007F)
/// @brief Extracts the palette number for CRAM mode 1 from cram_addr (bits 5-11).
/// @param cram_addr CRAM address.
#define VDP2_SCRN_PND_MODE_1_PAL_NUM(cram_addr) ((((uint32_t)(cram_addr)) >> 5) & 0x007F)
/// @brief Extracts the palette number for CRAM mode 2 from cram_addr (bits 6-12).
/// @param cram_addr CRAM address.
#define VDP2_SCRN_PND_MODE_2_PAL_NUM(cram_addr) ((((uint32_t)(cram_addr)) >> 6) & 0x007F)

/// @brief Dispatches to the mode-specific palette number macro for the given CRAM mode.
/// @param cram_mode CRAM mode (0, 1, or 2).
/// @param cram_addr CRAM address.
#define VDP2_SCRN_PND_PAL_NUM(cram_mode, cram_addr)                            \
    __CONCAT(VDP2_SCRN_PND_MODE_, __CONCAT(cram_mode, _PAL_NUM))(cram_addr)

/// @brief Builds a 1-word, 1x1-cell, aux-mode-0 PND configuration word.
/// @param cram_mode The CRAM mode, a literal 0, 1 or 2: it is pasted into a macro's name.
/// @param cpd_addr Cell pattern data address.
/// @param pal_addr Palette address.
/// @param vf Vertical flip flag.
/// @param hf Horizontal flip flag.
#define VDP2_SCRN_PND_CONFIG_0(cram_mode, cpd_addr, pal_addr, vf, hf)          \
    (((VDP2_SCRN_PND_PAL_NUM(cram_mode, pal_addr) & 0x000F) << 12) |           \
     (((vf) & 0x01) << 11) |                                                   \
     (((hf) & 0x01) << 10) |                                                   \
     (VDP2_SCRN_PND_CP_NUM(cpd_addr) & 0x03FF))

/// @brief Builds a 1-word, 1x1-cell, aux-mode-1 PND configuration word.
/// @param cram_mode The CRAM mode, a literal 0, 1 or 2: it is pasted into a macro's name.
/// @param cpd_addr Cell pattern data address.
/// @param pal_addr Palette address.
#define VDP2_SCRN_PND_CONFIG_1(cram_mode, cpd_addr, pal_addr)                  \
    (((VDP2_SCRN_PND_PAL_NUM(cram_mode, pal_addr) & 0x000F) << 12) |           \
     (VDP2_SCRN_PND_CP_NUM(cpd_addr) & 0x0FFF))

/// @brief Builds a 1-word, 2x2-cell, aux-mode-0 PND configuration word.
/// @param cram_mode The CRAM mode, a literal 0, 1 or 2: it is pasted into a macro's name.
/// @param cpd_addr Cell pattern data address.
/// @param pal_addr Palette address.
/// @param vf Vertical flip flag.
/// @param hf Horizontal flip flag.
#define VDP2_SCRN_PND_CONFIG_2(cram_mode, cpd_addr, pal_addr, vf, hf)          \
    (((VDP2_SCRN_PND_PAL_NUM(cram_mode, pal_addr) & 0x000F) << 12) |           \
     (((vf) & 0x01) << 11) |                                                   \
     (((hf) & 0x01) << 10) |                                                   \
     ((VDP2_SCRN_PND_CP_NUM(cpd_addr) >> 2) & 0x03FF))

/// @brief Builds a 1-word, 2x2-cell, aux-mode-1 PND configuration word.
/// @param cram_mode The CRAM mode, a literal 0, 1 or 2: it is pasted into a macro's name.
/// @param cpd_addr Cell pattern data address.
/// @param pal_addr Palette address.
#define VDP2_SCRN_PND_CONFIG_3(cram_mode, cpd_addr, pal_addr)                  \
    (((VDP2_SCRN_PND_PAL_NUM(cram_mode, pal_addr) & 0x000F) << 12) |           \
     ((VDP2_SCRN_PND_CP_NUM(cpd_addr) >> 2) & 0x0FFF))

/// @brief Builds a 1-word, 1x1-cell, aux-mode-0, 3-bit palette PND configuration word.
/// @param cram_mode The CRAM mode, a literal 0, 1 or 2: it is pasted into a macro's name.
/// @param cpd_addr Cell pattern data address.
/// @param pal_addr Palette address (shifted right by 4 before extraction).
/// @param vf Vertical flip flag.
/// @param hf Horizontal flip flag.
#define VDP2_SCRN_PND_CONFIG_4(cram_mode, cpd_addr, pal_addr, vf, hf)          \
    ((((VDP2_SCRN_PND_PAL_NUM(cram_mode, pal_addr >> 4)) & 0x0007) << 12) |    \
     (((vf) & 0x01) << 11) |                                                   \
     (((hf) & 0x01) << 10) |                                                   \
     (VDP2_SCRN_PND_CP_NUM(cpd_addr) & 0x03FF))

/// @brief Builds a 1-word, 1x1-cell, aux-mode-1, 3-bit palette PND configuration word.
/// @param cram_mode The CRAM mode, a literal 0, 1 or 2: it is pasted into a macro's name.
/// @param cpd_addr Cell pattern data address.
/// @param pal_addr Palette address (shifted right by 4 before extraction).
#define VDP2_SCRN_PND_CONFIG_5(cram_mode, cpd_addr, pal_addr)                  \
    ((((VDP2_SCRN_PND_PAL_NUM(cram_mode, pal_addr >> 4)) & 0x0007) << 12) |    \
     (VDP2_SCRN_PND_CP_NUM(cpd_addr) & 0x0FFF))

/// @brief Builds a 1-word, 2x2-cell, aux-mode-0, 3-bit palette PND configuration word.
/// @param cram_mode The CRAM mode, a literal 0, 1 or 2: it is pasted into a macro's name.
/// @param cpd_addr Cell pattern data address.
/// @param pal_addr Palette address (shifted right by 4 before extraction).
/// @param vf Vertical flip flag.
/// @param hf Horizontal flip flag.
#define VDP2_SCRN_PND_CONFIG_6(cram_mode, cpd_addr, pal_addr, vf, hf)          \
    ((((VDP2_SCRN_PND_PAL_NUM(cram_mode, pal_addr >> 4)) & 0x0007) << 12) |    \
     (((vf) & 0x01) << 11) |                                                   \
     (((hf) & 0x01) << 10) |                                                   \
     ((VDP2_SCRN_PND_CP_NUM(cpd_addr) >> 2) & 0x03FF))

/// @brief Builds a 1-word, 2x2-cell, aux-mode-1, 3-bit palette PND configuration word.
/// @param cram_mode The CRAM mode, a literal 0, 1 or 2: it is pasted into a macro's name.
/// @param cpd_addr Cell pattern data address.
/// @param pal_addr Palette address (shifted right by 4 before extraction).
/// @param vf Vertical flip flag.
/// @param hf Horizontal flip flag.
#define VDP2_SCRN_PND_CONFIG_7(cram_mode, cpd_addr, pal_addr, vf, hf)          \
    ((((VDP2_SCRN_PND_PAL_NUM(cram_mode, pal_addr >> 4)) & 0x0007) << 12) |    \
     ((VDP2_SCRN_PND_CP_NUM(cpd_addr) >> 2) & 0x0FFF))

/// @brief Builds a 2-word PND configuration word.
/// @param cram_mode CRAM mode (0, 1, or 2).
/// @param cpd_addr Cell pattern data address.
/// @param pal_addr Palette address.
/// @param vf Vertical flip flag (bit 31).
/// @param hf Horizontal flip flag (bit 30).
/// @param pr Priority flag (bit 29).
/// @param cc Color count flag (bit 28).
#define VDP2_SCRN_PND_CONFIG_8(cram_mode, cpd_addr, pal_addr, vf, hf, pr, cc)  \
    ((((vf) & 0x01) << 31) |                                                   \
     (((hf) & 0x01) << 30) |                                                   \
     (((pr) & 0x01) << 29) |                                                   \
     (((cc) & 0x01) << 28) |                                                   \
     ((VDP2_SCRN_PND_PAL_NUM(cram_mode, pal_addr) & 0x007F) << 16) |           \
     (VDP2_SCRN_PND_CP_NUM(cpd_addr) & 0x7FFF))

__END_DECLS

#endif /* !_JANUS_VDP2_SCRN_MACROS_H_ */
