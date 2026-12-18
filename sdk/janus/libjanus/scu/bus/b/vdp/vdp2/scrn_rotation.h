/*
 * Copyright (c) Israel Jacquez
 * See LICENSE for details.
 *
 * Israel Jacquez <mrkotfw@gmail.com>
 */

#ifndef _JANUS_VDP2_SCRN_ROTATION_H_
#define _JANUS_VDP2_SCRN_ROTATION_H_

/// @file
/// @brief VDP2 screen rotation: parameter tables, coefficient parameters, and functions to
/// configure rotation parameters and write coefficient tables to VRAM.

#include <sys/cdefs.h>

#include <assert.h>
#include <stdint.h>

#include <vdp2/scrn_shared.h>
#include <vdp2/scrn_bitmap.h>
#include <vdp2/scrn_cell.h>

#include <vdp2/fields.h>
#include <vdp2/vram.h>

__BEGIN_DECLS

/// @brief Rotation parameter mode: selects which of the two parameter sets (A or B)
/// the VDP2 reads, or enables swap and coefficient data read.
typedef enum vdp2_scrn_rp_mode {
    /// Rotation Parameter A.
    VDP2_SCRN_RP_MODE_0,
    /// Rotation Parameter B.
    VDP2_SCRN_RP_MODE_1,
    /// Swap coefficient data read.
    VDP2_SCRN_RP_MODE_2,
    /// Swap via rotation parameter window.
    VDP2_SCRN_RP_MODE_3
} __packed vdp2_scrn_rp_mode_t;

/// @brief Screen-over process type for a rotation parameter.
typedef enum vdp2_scrn_rsop_type {
    /// @brief Screen-over process type: repeat.
    VDP2_SCRN_RSOP_TYPE_REPEAT,
    /// @brief Screen-over process type: cell repeat.
    VDP2_SCRN_RSOP_TYPE_CELL_REPEAT,
    /// @brief Screen-over process type: display transparent.
    VDP2_SCRN_RSOP_TYPE_DISPLAY_TRANSPARENT,
    /// @brief Screen-over process type: transparent.
    VDP2_SCRN_RSOP_TYPE_TRANSPARENT
} __packed vdp2_scrn_rsop_type_t;

/// @brief How the coefficient table is used by the VDP2 for rotation.
typedef enum vdp2_scrn_coeff_usage {
    /// @brief Coefficient table provides both KX and KY (value 0x00).
    VDP2_SCRN_COEFF_USAGE_KX_KY         = 0x00,
    /// @brief Coefficient table provides KX only (value 0x04).
    VDP2_SCRN_COEFF_USAGE_KX            = 0x04,
    /// @brief Coefficient table provides KY only (value 0x08).
    VDP2_SCRN_COEFF_USAGE_KY            = 0x08,
    /// @brief Coefficient table used for XP conversion (value 0x0C).
    VDP2_SCRN_COEFF_USAGE_XP_CONVERSION = 0x0C
} __packed vdp2_scrn_coeff_usage_t;

/// @brief Word size of each entry in the coefficient table.
typedef enum vdp2_scrn_coeff_word_size {
    /// @brief 1-word (16-bit) coefficient entries (value 0x02).
    VDP2_SCRN_COEFF_WORD_SIZE_1 = 0x02,
    /// @brief 2-word (32-bit) coefficient entries (value 0x00).
    VDP2_SCRN_COEFF_WORD_SIZE_2 = 0x00
} __packed vdp2_scrn_coeff_word_size_t;

/// @brief Coefficient table parameters: usage, word size, read enables, and enable bit.
/// 4 bytes, aligned to 4.
typedef struct vdp2_scrn_coeff_params {
    /// @brief How the coefficient table is used (KX_KY, KX, KY, or XP conversion).
    vdp2_scrn_coeff_usage_t usage;
    /// @brief Word size of each coefficient table entry (1 or 2 words).
    vdp2_scrn_coeff_word_size_t word_size;

    unsigned int :3;
    /// @brief When set, XST is read from the coefficient table.
    unsigned int xst_read_enable:1;
    /// @brief When set, YST is read from the coefficient table.
    unsigned int yst_read_enable:1;
    /// @brief When set, KAST is read from the coefficient table.
    unsigned int kast_read_enable:1;
    /// Line color screen data is only available when @p
    /// vdp2_scrn_coeff_params_t::word size is 2.
    unsigned int lncl_enable:1;
    /// Eanble coefficient table.
    unsigned int enable:1;
} __packed __aligned(4) vdp2_scrn_coeff_params_t;

static_assert(sizeof(vdp2_scrn_coeff_params_t) == 4);

/// @brief A rotation parameter table as the VDP2 reads it from VRAM: start coordinates, their
/// increments, the matrix, view point, centre, shifts, scaling coefficients and the coefficient table's
/// addresses.
typedef struct vdp2_scrn_rp_table {
    /* Screen start coordinates */
    /// @brief Screen start X coordinate.
    uint32_t xst;
    /// @brief Screen start Y coordinate.
    uint32_t yst;
    /// @brief Screen start Z coordinate.
    uint32_t zst;

    /* Screen vertical coordinate increments (per each line) */
    /// @brief Screen X coordinate increment per line.
    uint32_t delta_xst;
    /// @brief Screen Y coordinate increment per line.
    uint32_t delta_yst;

    /* Screen horizontal coordinate increments (per each dot) */
    /// @brief Screen X coordinate increment per dot.
    uint32_t delta_x;
    /// @brief Screen Y coordinate increment per dot.
    uint32_t delta_y;

    /* Rotation matrix
     *
     * A B C
     * D E F
     * G H I
     */
    /// @brief Rotation matrix, accessible as raw[2][3], named struct, or flat array.
    union {
        /// @brief Raw matrix values as a 2-by-3 array of longwords.
        uint32_t raw[2][3]; /* XXX: Needs to be tested */

        /// @brief Rotation matrix elements named A through F.
        struct {
            /// @brief Matrix element A (row 0, column 0).
            uint32_t a;
            /// @brief Matrix element B (row 0, column 1).
            uint32_t b;
            /// @brief Matrix element C (row 0, column 2).
            uint32_t c;
            /// @brief Matrix element D (row 1, column 0).
            uint32_t d;
            /// @brief Matrix element E (row 1, column 1).
            uint32_t e;
            /// @brief Matrix element F (row 1, column 2).
            uint32_t f;
        } param __packed; ///< The rotation matrix as named elements a, b, c, d, e, f.

        /// @brief The rotation matrix as six sequential longwords, parameters A through F.
        uint32_t params[6]; /* Parameters A, B, C, D, E, F */
    } matrix; ///< The 2x3 rotation matrix, accessible as raw longwords or named elements.

    /* View point coordinates */
    /// @brief View point X coordinate.
    uint16_t px;
    /// @brief View point Y coordinate.
    uint16_t py;
    /// @brief View point Z coordinate.
    uint16_t pz;

    unsigned int :16;

    /* Center coordinates */
    /// @brief Center coordinate X.
    uint16_t cx;
    /// @brief Center coordinate Y.
    uint16_t cy;
    /// @brief Center coordinate Z.
    uint16_t cz;

    unsigned int :16;

    /* Amount of horizontal shifting */
    /// @brief The amount of shifting in X.
    uint32_t mx;
    /// @brief The amount of shifting in Y.
    uint32_t my;

    /* Scaling coefficients */
    /// @brief Expansion/reduction coefficient X.
    uint32_t kx; /* Expansion/reduction coefficient X */
    /// @brief Expansion/reduction coefficient Y.
    uint32_t ky; /* Expansion/reduction coefficient Y */

    /* Coefficient table address */
    /// @brief Coefficient table start address in VRAM.
    vdp2_vram_t kast;    /* Coefficient table start address */
    /// @brief Address increment of the coefficient table per line.
    uint32_t delta_kast; /* Addr. increment coeff. table (per line) */
    /// @brief Address increment of the coefficient table per dot.
    uint32_t delta_kax;  /* Addr. increment coeff. table (per dot) */
} __packed vdp2_scrn_rp_table_t;

/// @brief Rotation parameters: mode, screen-over process, coefficient settings, and table pointer.
typedef struct vdp2_scrn_rotation_params {
    /// Rotation parameter mode.
    vdp2_scrn_rp_mode_t rp_mode;

    /// Screen-over process type.
    vdp2_scrn_rsop_type_t rsop_type;

    // XXX: Needs the screen-over process pattern name?

    /// Coefficient table parameters.
    vdp2_scrn_coeff_params_t coeff_params;

    /// Pointer to rotation parameter.
    const vdp2_scrn_rp_table_t *rp_table;

    /// Rotation parameter table base address.
    vdp2_vram_t rp_table_base;
} __aligned(4) vdp2_scrn_rotation_params_t;

/// @param cell_format Cell format providing colour, character size, plane size, and scroll screen.
/// @param rotation_map Rotation map: when single, both planes A and B get the same plane address;
/// otherwise each of the 16 planes gets its own address from base_addr.
///
/// ### Example
/// @code{.c}
/// vdp2_scrn_cell_format_t cf = {0};
/// vdp2_scrn_rotation_map_t rm = {0};
/// vdp2_scrn_rotation_cell_format_set(&cf, &rm);
/// @endcode
extern void vdp2_scrn_rotation_cell_format_set(const vdp2_scrn_cell_format_t *cell_format,
  const vdp2_scrn_rotation_map_t *rotation_map);

/// @param rotation_params Rotation parameters; rp_mode selects the mode, rsop_type is the screen-over
/// process.
///
/// ### Example
/// @code{.c}
/// vdp2_scrn_rotation_params_t rp = {0};
/// rp.rp_mode = VDP2_SCRN_RP_MODE_0;
/// rp.rsop_type = VDP2_SCRN_RSOP_TYPE_REPEAT;
/// vdp2_scrn_rotation_sop_set(&rp);
/// @endcode
extern void vdp2_scrn_rotation_sop_set(const vdp2_scrn_rotation_params_t *rotation_params);

/// @brief Sets the rotation parameter mode in RPMD, clearing bit 0 then writing the mode.
/// @chip VDP2 (RPMD)
/// @details Clears only RPMD's bit 0 before ORing the mode in: bit 1, once mode 2 or 3 set it, stays.
/// @param rotation_params Rotation parameters; rp_mode selects the mode.
///
/// ### Example
/// @code{.c}
/// vdp2_scrn_rotation_params_t rp = {0};
/// rp.rp_mode = VDP2_SCRN_RP_MODE_0;
/// vdp2_scrn_rotation_rp_mode_set(&rp);
/// @endcode
extern void vdp2_scrn_rotation_rp_mode_set(const vdp2_scrn_rotation_params_t *rotation_params);
/// @param rotation_params Rotation parameters; rp_table_base is written to RPTAU and RPTAL.
///
/// ### Example
/// @code{.c}
/// // The program provides the VRAM address where its rotation parameter tables live.
/// extern const vdp2_vram_t rp_table_vram;
///
/// vdp2_scrn_rotation_params_t rp = {0};
/// rp.rp_table_base = rp_table_vram;
/// vdp2_scrn_rotation_rp_table_set(&rp);
/// @endcode
extern void vdp2_scrn_rotation_rp_table_set(const vdp2_scrn_rotation_params_t *rotation_params);
/// @param rotation_params Rotation parameters; rp_mode selects the mode, coeff_params supplies read
/// enables.
///
/// ### Example
/// @code{.c}
/// vdp2_scrn_rotation_params_t rp = {0};
/// rp.rp_mode = VDP2_SCRN_RP_MODE_0;
/// rp.coeff_params.xst_read_enable = 1;
/// vdp2_scrn_rotation_rp_read_set(&rp);
/// @endcode
extern void vdp2_scrn_rotation_rp_read_set(const vdp2_scrn_rotation_params_t *rotation_params);

/// @brief Writes the coefficient table parameters to KTCTL for the active rotation mode.
/// @chip VDP2 (KTCTL)
/// @details KTCTL's bits are only ORed in: its AND with 0xFFFF clears none, so a bit an earlier call
/// set stays. Does nothing when rp_mode is 2 or 3.
/// @param rotation_params Rotation parameters; rp_mode and coeff_params are used.
///
/// ### Example
/// @code{.c}
/// vdp2_scrn_rotation_params_t rp = {0};
/// rp.rp_mode = VDP2_SCRN_RP_MODE_0;
/// rp.coeff_params.enable = 1;
/// vdp2_scrn_rotation_coeff_params_set(&rp);
/// @endcode
extern void vdp2_scrn_rotation_coeff_params_set(const vdp2_scrn_rotation_params_t *rotation_params);
/// @param rotation_params Rotation parameters; coeff_params.enable gates the work, rp_table.kast is
/// read.
///
/// ### Example
/// @code{.c}
/// extern const vdp2_vram_t coefficients; // where the program wrote the coefficient table
/// vdp2_scrn_rp_table_t table = { 0 };
/// table.kast = coefficients;
/// vdp2_scrn_rotation_params_t rp = { 0 };
/// rp.rp_mode = VDP2_SCRN_RP_MODE_0;
/// rp.coeff_params.enable = 1;
/// rp.rp_table = &table;
/// vdp2_scrn_rotation_coeff_table_set(&rp);
/// @endcode
extern void vdp2_scrn_rotation_coeff_table_set(const vdp2_scrn_rotation_params_t *rotation_params);

/// @brief The screen-over pattern name of one rotation parameter, OVPNRA or OVPNRB, the whole word.
///
/// @details The VDP2 repeats it past the display area when the parameter's screen-over process (PLSZ's RxOVR) is 01,
/// in cell format only, as a 1-word pattern name supplemented by PNCR's lowest 10 bits (ST-058-R2, 4.10, p. 115-116).
///
/// @param scroll_screen @ref VDP2_SCRN_RBG0_PA for OVPNRA or @ref VDP2_SCRN_RBG0_PB for OVPNRB; any other asserts.
/// @param pnd The 1-word pattern name.
///
/// ### Example
/// @code{.c}
/// vdp2_scrn_rotation_over_pattern_set(VDP2_SCRN_RBG0_PA, 0x0001);
/// @endcode
extern void vdp2_scrn_rotation_over_pattern_set(vdp2_scrn_t scroll_screen, uint16_t pnd);

/// @brief A rotation parameter table as the VDP2 reads it from VRAM: 24 longwords, 60H bytes, each value as the VDP2
/// reads it, in @ref VDP2_FIELDS's order (VDP2_FIELDS_RPT_XST to VDP2_FIELDS_RPT_DKAX; ST-058-R2 6.3, Figures 6.2
/// and 6.3) (#581).
typedef uint32_t vdp2_scrn_rotation_table_t[VDP2_FIELDS_RPT_LONGS];

/// @brief The two rotation parameter tables, kept in the caller's memory, and where in VRAM they go.
///
/// @details Nothing is written now: @ref vdp2_scrn_rotation_tables_sync copies them. The memory is the caller's
/// until another call or NULL: the copy reads it each time.
///
/// @param vram Where table A goes; table B goes 80H after it. The VDP2 reads A where RPTA points with RPTA6 at 0 and
/// B with it at 1 (ST-058-R2 6.3, p. 158-159): with vram's bit 7 set, A isn't where the VDP2 reads it. The address
/// is written as given, and RPTA is the caller's (@ref vdp2_scrn_rotation_rp_table_set or @ref vdp2_regs_word_set).
/// @param tables Table A and then table B; NULL leaves none.
///
/// ### Example
/// @code{.c}
/// extern const vdp2_scrn_rotation_table_t tables[2]; // parameter A's and B's
/// extern const vdp2_vram_t place; // where they go in VRAM
/// vdp2_scrn_rotation_tables_set(place, tables);
/// @endcode
extern void vdp2_scrn_rotation_tables_set(vdp2_vram_t vram, const vdp2_scrn_rotation_table_t *tables);

/// @brief The tables @ref vdp2_scrn_rotation_tables_set keeps, written to VRAM now: 60H bytes of each, A's and then
/// B's, each longword as two word writes, the high one first; the 20H after each table isn't written. Nothing when
/// there are none. A caller whose tables change in the frame calls it at the V-blank-in.
///
/// ### Example
/// @code{.c}
/// // after vdp2_scrn_rotation_tables_set, in the V-blank
/// vdp2_scrn_rotation_tables_sync();
/// @endcode
extern void vdp2_scrn_rotation_tables_sync(void);

/// @brief Two-word coefficients written to VRAM now, longword k at vram + 4k, each as two word writes, the high one
/// first (the coefficient's bits: ST-058-R2 6.4, Figure 6.7). The values are the caller's.
///
/// @param vram The first coefficient's address: a multiple of 2.
/// @param coefficients The longwords.
/// @param count How many.
///
/// ### Example
/// @code{.c}
/// static const uint32_t coefficients[] = { FIX16(1.0), FIX16(0.5) };
/// vdp2_scrn_coeff_table_write(VDP2_VRAM_ADDR(3, 0), coefficients, 2);
/// @endcode
extern void vdp2_scrn_coeff_table_write(vdp2_vram_t vram, const uint32_t *coefficients, uint32_t count);

__END_DECLS

#endif /* !_JANUS_VDP2_SCRN_ROTATION_H_ */
