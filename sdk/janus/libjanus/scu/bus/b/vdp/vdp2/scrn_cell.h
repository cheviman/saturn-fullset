/*
 * Copyright (c) Israel Jacquez
 * See LICENSE for details.
 *
 * Israel Jacquez <mrkotfw@gmail.com>
 */

#ifndef _JANUS_VDP2_SCRN_CELL_H_
#define _JANUS_VDP2_SCRN_CELL_H_

/// @file
/// @brief Cell format, screen plane, and map types for VDP2 screen cell configuration.

#include <assert.h>
#include <stdint.h>

#include <vdp2/scrn_shared.h>
#include <vdp2/scrn_macros.h>

#include <vdp2/map.h>
#include <vdp2/vram.h>

__BEGIN_DECLS

/// @brief The character size: 1x1 or 2x2 cells a character.
typedef enum vdp2_scrn_char_size {
    /// @brief A character is one cell (1x1).
    VDP2_SCRN_CHAR_SIZE_1X1,
    /// @brief A character is 2x2 cells.
    VDP2_SCRN_CHAR_SIZE_2X2
} __packed vdp2_scrn_char_size_t;

/// @brief The plane size in pages: 1x1, 2x1 or 2x2.
typedef enum vdp2_scrn_plane_size {
    /// @brief Plane size 1x1 (value 1).
    VDP2_SCRN_PLANE_SIZE_1X1 = 1 * 1,
    /// @brief Plane size 2x1 (value 2).
    VDP2_SCRN_PLANE_SIZE_2X1 = 2 * 1,
    /// @brief Plane size 2x2 (value 4).
    VDP2_SCRN_PLANE_SIZE_2X2 = 2 * 2
} __packed vdp2_scrn_plane_size_t;

/// @brief VDP2 screen plane identifier, A through P.
typedef enum vdp2_scrn_plane {
    /// @brief Screen plane A.
    VDP2_SCRN_PLANE_A,
    /// @brief Screen plane B.
    VDP2_SCRN_PLANE_B,
    /// @brief Screen plane C.
    VDP2_SCRN_PLANE_C,
    /// @brief Screen plane D.
    VDP2_SCRN_PLANE_D,
    /// @brief Screen plane E.
    VDP2_SCRN_PLANE_E,
    /// @brief Screen plane F.
    VDP2_SCRN_PLANE_F,
    /// @brief Screen plane G.
    VDP2_SCRN_PLANE_G,
    /// @brief Screen plane H.
    VDP2_SCRN_PLANE_H,
    /// @brief Screen plane I.
    VDP2_SCRN_PLANE_I,
    /// @brief Screen plane J.
    VDP2_SCRN_PLANE_J,
    /// @brief Screen plane K.
    VDP2_SCRN_PLANE_K,
    /// @brief Screen plane L.
    VDP2_SCRN_PLANE_L,
    /// @brief Screen plane M.
    VDP2_SCRN_PLANE_M,
    /// @brief Screen plane N.
    VDP2_SCRN_PLANE_N,
    /// @brief Screen plane O.
    VDP2_SCRN_PLANE_O,
    /// @brief Screen plane P.
    VDP2_SCRN_PLANE_P
} vdp2_scrn_plane_t;

/// @brief Auxiliary mode for the screen cell, controlling the flip function.
typedef enum vdp2_scrn_aux_mode {
    /// Auxiliary mode #0 (flip function).
    VDP2_SCRN_AUX_MODE_0,
    /// Auxiliary mode #1 (no flip function).
    VDP2_SCRN_AUX_MODE_1
} vdp2_scrn_aux_mode_t;

/// @brief Screen cell format: scroll screen, CCC, char size, PND size, aux mode, plane size, and VRAM
/// bases.
typedef struct vdp2_scrn_cell_format {
    /// @brief Scroll screen (NBG) this cell format configures.
    vdp2_scrn_t scroll_screen;

    /// @brief Colour count (CCC) for the cell screen.
    vdp2_scrn_ccc_t ccc;
    /// @brief Character size: 1x1 or 2x2 cells per character.
    vdp2_scrn_char_size_t char_size;
    /// (1)-word or (2)-words.
    uint8_t pnd_size;
    /// @brief Auxiliary mode controlling the flip function.
    vdp2_scrn_aux_mode_t aux_mode;

    /// @brief Plane size in pages: 1x1, 2x1, or 2x2.
    vdp2_scrn_plane_size_t plane_size;

    /// @brief VRAM base address for the cell pattern data (CPD).
    vdp2_vram_t cpd_base;
    /// @brief CRAM base address for the cell palette.
    vdp2_cram_t palette_base;
} __packed __aligned(4) vdp2_scrn_cell_format_t;

static_assert(sizeof(vdp2_scrn_cell_format_t) == 20);

/// @brief Normal map base addresses for four screen planes.
typedef union vdp2_scrn_normal_map {
    /// @brief Array of four VRAM base addresses for planes A through D.
    vdp2_vram_t base_addr[4];

    struct {
        /// @brief VRAM base address for plane A.
        vdp2_vram_t plane_a;
        /// @brief VRAM base address for plane B of a normal (non-rotation) map.
        vdp2_vram_t plane_b;
        /// @brief VRAM base address for plane C of a normal (non-rotation) map.
        vdp2_vram_t plane_c;
        /// @brief VRAM base address for plane D of a normal (non-rotation) map.
        vdp2_vram_t plane_d;
    } __packed;
} __aligned(4) vdp2_scrn_normal_map_t;

/// @brief Holds up to 16 VRAM plane base addresses for a rotation screen, with a single flag.
typedef struct vdp2_scrn_rotation_map {
    union {
        /// @brief Array of 16 VRAM plane base addresses for the rotation map.
        vdp2_vram_t base_addr[16];

        struct {
            union {
                /// @brief VRAM base address for the first plane (same storage as plane_a).
                vdp2_vram_t plane;
                /// @brief VRAM base address for plane A of the rotation map.
                vdp2_vram_t plane_a;
            };

            /// @brief VRAM base address for plane B of the rotation map.
            vdp2_vram_t plane_b;
            /// @brief VRAM base address for plane C of the rotation map.
            vdp2_vram_t plane_c;
            /// @brief VRAM base address for plane D of the rotation map.
            vdp2_vram_t plane_d;
            /// @brief VRAM base address for plane E of the rotation map.
            vdp2_vram_t plane_e;
            /// @brief VRAM base address for plane F of the rotation map.
            vdp2_vram_t plane_f;
            /// @brief VRAM base address for plane G of the rotation map.
            vdp2_vram_t plane_g;
            /// @brief VRAM base address for plane H of the rotation map.
            vdp2_vram_t plane_h;
            /// @brief VRAM base address for plane I of the rotation map.
            vdp2_vram_t plane_i;
            /// @brief VRAM base address for plane J of the rotation map.
            vdp2_vram_t plane_j;
            /// @brief VRAM base address for plane K of the rotation map.
            vdp2_vram_t plane_k;
            /// @brief VRAM base address for plane L of the rotation map.
            vdp2_vram_t plane_l;
            /// @brief VRAM base address for plane M of the rotation map.
            vdp2_vram_t plane_m;
            /// @brief VRAM base address for plane N of the rotation map.
            vdp2_vram_t plane_n;
            /// @brief VRAM base address for plane O of the rotation map.
            vdp2_vram_t plane_o;
            /// @brief VRAM base address for plane P of the rotation map.
            vdp2_vram_t plane_p;
        } __packed;
    } __packed;

    /// @brief Whether the rotation map uses a single plane layout.
    bool single;
} __aligned(4) vdp2_scrn_rotation_map_t;

/// @brief Configures a cell screen by setting CCC, char size, plane size, maps and PND.
/// @chip VDP2 (CHCTLA, CHCTLB, BMPNA, BMPNB, PLSZ, MPOFN, MPOFR, MPABN0.., PNCN)
/// @details Calls ccc_set, char_size_set, plane_size_set, map_set for all four planes, and pnd_set in
/// order.
/// @param cell_format Screen format: scroll screen, CCC, char size, PND size, plane size, bases.
/// @param normal_map Base VRAM addresses for the four normal map planes (A to D).
///
/// ### Example
/// @code{.c}
/// vdp2_scrn_cell_format_t fmt = {0};
/// vdp2_scrn_normal_map_t map = {0};
/// vdp2_scrn_cell_format_set(&fmt, &map);
/// @endcode
extern void vdp2_scrn_cell_format_set(const vdp2_scrn_cell_format_t *cell_format,
  const vdp2_scrn_normal_map_t *normal_map);
/// @brief Sets the colour count (CCC) bits for a cell screen in CHCTLA or CHCTLB.
/// @chip VDP2 (CHCTLA, CHCTLB, BMPNA, BMPNB)
/// @details NBG2 and NBG3 assert that CCC is 16 or 256 colours only.
/// @param cell_format Screen format; reads scroll_screen and ccc fields.
///
/// ### Example
/// @code{.c}
/// vdp2_scrn_cell_format_t fmt = {0};
/// vdp2_scrn_cell_ccc_set(&fmt);
/// @endcode
extern void vdp2_scrn_cell_ccc_set(const vdp2_scrn_cell_format_t *cell_format);
/// @brief Sets the character size bits for a cell screen in CHCTLA or CHCTLB.
/// @chip VDP2 (CHCTLA, CHCTLB)
/// @param cell_format Screen format; reads scroll_screen and char_size fields.
///
/// ### Example
/// @code{.c}
/// vdp2_scrn_cell_format_t fmt = {0};
/// vdp2_scrn_char_size_set(&fmt);
/// @endcode
extern void vdp2_scrn_char_size_set(const vdp2_scrn_cell_format_t *cell_format);
/// @brief Sets the plane size bits for a cell screen in PLSZ.
/// @chip VDP2 (PLSZ)
/// @param cell_format Screen format; reads scroll_screen and plane_size fields.
///
/// ### Example
/// @code{.c}
/// vdp2_scrn_cell_format_t fmt = {0};
/// vdp2_scrn_plane_size_set(&fmt);
/// @endcode
extern void vdp2_scrn_plane_size_set(const vdp2_scrn_cell_format_t *cell_format);
/// @brief Sets the map base address for one plane of a cell screen.
/// @param cell_format Screen format; passed through to vdp2_scrn_map_plane_set.
/// @param plane Which plane (A to D) to set.
/// @param normal_map Map union; reads base_addr[plane] for the VRAM address.
///
/// ### Example
/// @code{.c}
/// vdp2_scrn_cell_format_t fmt = {0};
/// vdp2_scrn_normal_map_t map = {0};
/// vdp2_scrn_map_set(&fmt, VDP2_SCRN_PLANE_A, &map);
/// @endcode
extern void vdp2_scrn_map_set(const vdp2_scrn_cell_format_t *cell_format,
  vdp2_scrn_plane_t plane, const vdp2_scrn_normal_map_t *normal_map);
/// @brief Writes the map number and offset bits for one plane into VDP2 map registers.
/// @chip VDP2 (MPOFN, MPOFR, MPABN0..)
/// @details The map offset is one a screen: a plane other than A must lie in plane A's 64 pages, which
/// it asserts.
/// @param cell_format Screen format; reads scroll_screen, char_size, and pnd_size.
/// @param plane Which plane (A to D) to configure.
/// @param plane_base VRAM base address for this plane (VDP2 address space).
///
/// ### Example
/// @code{.c}
/// vdp2_scrn_cell_format_t fmt = {0};
/// vdp2_vram_t base = VDP2_VRAM_ADDR(0, 0);
/// vdp2_scrn_map_plane_set(&fmt, VDP2_SCRN_PLANE_A, base);
/// @endcode
extern void vdp2_scrn_map_plane_set(const vdp2_scrn_cell_format_t *cell_format,
  vdp2_scrn_plane_t plane, vdp2_vram_t plane_base);
/// @brief Sets the pattern name data (PND) register for a cell screen.
/// @chip VDP2 (PNCN0..)
/// @details Reads the current colour RAM mode to compute the palette number.
/// @param cell_format Screen format; reads scroll_screen, ccc, char_size, aux_mode, cpd_base,
/// palette_base.
///
/// ### Example
/// @code{.c}
/// vdp2_scrn_cell_format_t fmt = {0};
/// vdp2_scrn_pnd_set(&fmt);
/// @endcode
extern void vdp2_scrn_pnd_set(const vdp2_scrn_cell_format_t *cell_format);

__END_DECLS

#endif /* !_JANUS_VDP2_SCRN_CELL_H_ */
