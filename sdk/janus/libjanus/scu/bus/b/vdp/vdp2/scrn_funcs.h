/*
 * Copyright (c) Israel Jacquez
 * See LICENSE for details.
 *
 * Israel Jacquez <mrkotfw@gmail.com>
 */

#ifndef _JANUS_VDP2_SCRN_FUNCS_H_
#define _JANUS_VDP2_SCRN_FUNCS_H_

/// @file
/// @brief Scroll screen types, line scroll, vertical cell scroll, colour offset, colour calculation,
/// mosaic, priority, reduction, and sprite flag functions for the VDP2.

#include <assert.h>
#include <stdbool.h>
#include <stdint.h>

#include <gamemath/fix16/fix16_vec2.h>

#include <vdp2/scrn_shared.h>

#include <vdp2/vram.h>

__BEGIN_DECLS

/// @brief Line scroll type: horizontal, vertical, or horizontal scaling per line units.
typedef enum vdp2_scrn_ls_type {
    /// Scrolls horizontally per line units.
    VDP2_SCRN_LS_TYPE_HORZ      = 0x01,
    /// Scrolls vertically per line units.
    VDP2_SCRN_LS_TYPE_VERT      = 0x02,
    /// Scales horizontally per line units.
    VDP2_SCRN_LS_TYPE_ZOOM_HORZ = 0x04
} vdp2_scrn_ls_type_t;

/// @brief Colour offset selection: A or B.
typedef enum vdp2_scrn_coff {
    /// @brief Colour offset A, used by fade and screen colour offset functions.
    VDP2_SCRN_COFF_A = 0,
    /// @brief Colour offset B, used by fade and screen colour offset functions.
    VDP2_SCRN_COFF_B = 1
} vdp2_scrn_coff_t;

/// The colour calculation mode, CCCTL's CCMD (bit 8) and CCRTMD (bit 9), ST-058-R2 pp. 240-241 (#69). The
/// value is the two bits as they sit in CCCTL.
typedef enum vdp2_scrn_cc_mode {
    /// The top image and the second blended by the ratio of the top image's screen (CCMD 0, CCRTMD 0).
    VDP2_SCRN_CC_RATIO_TOP    = 0x0000,
    /// Blended by the ratio of the second image's screen: a scroll screen's, the sprite's, the line
    /// colour screen's or the back screen's (CCMD 0, CCRTMD 1).
    VDP2_SCRN_CC_RATIO_SECOND = 0x0200,
    /// The two added as they are, each channel saturating at FFH; every ratio register is ignored (CCMD 1).
    VDP2_SCRN_CC_ADD          = 0x0100
} vdp2_scrn_cc_mode_t;

/// @brief Scroll screen reduction factor: none, half, or quarter.
typedef enum vdp2_scrn_reduction {
    /// No reduction
    VDP2_SCRN_REDUCTION_NONE    = 0,
    /// 1/2 reduction
    VDP2_SCRN_REDUCTION_HALF    = 1,
    /// 1/4 reduction
    VDP2_SCRN_REDUCTION_QUARTER = 2
} vdp2_scrn_reduction_t;

/// @brief A scroll screen's special priority mode (SFPRMD, ST-058-R2): by screen (0), by tile (1) or by dot (2).
typedef enum vdp2_scrn_sf_mode {
    /// @brief The screen's priority number as it is.
    VDP2_SCRN_SF_MODE_0 = 0,
    /// @brief The priority number's bit 0 from each tile's special priority bit.
    VDP2_SCRN_SF_MODE_1 = 1,
    /// @brief The same, for the tile's dots whose color code is in the special function code.
    VDP2_SCRN_SF_MODE_2 = 2,
} __packed vdp2_scrn_sf_mode_t;

/// @brief A scroll screen's special bits, as its format holds them: the supplementary bits of one-word pattern names
/// in cells (PNCN0 to PNCR), the bitmap's own as a bitmap (BMPNA, BMPNB). Two of a format can be joined with `|`.
typedef enum vdp2_scrn_sf_type {
    /// @brief Cells: neither bit.
    VDP2_SCRN_SF_TYPE_NONE            = 0,
    /// @brief Cells: the special color calculation bit (NxSCC).
    VDP2_SCRN_SF_TYPE_CELL_CC         = 0x10,
    /// @brief Cells: the special priority bit (NxSPR).
    VDP2_SCRN_SF_TYPE_CELL_PRIORITY   = 0x20,
    /// @brief A bitmap: neither bit.
    VDP2_SCRN_SF_TYPE_BITMAP_NONE     = 0x08,
    /// @brief A bitmap: the special color calculation bit (NxBMCC).
    VDP2_SCRN_SF_TYPE_BITMAP_CC       = 0x18,
    /// @brief A bitmap: the special priority bit (NxBMPR).
    VDP2_SCRN_SF_TYPE_BITMAP_PRIORITY = 0x28
} __packed vdp2_scrn_sf_type_t;

/// @brief A scroll screen's special colour calculation mode (SFCCMD, ST-058-R2 12.3, p. 245, and its register, p. 247):
/// which of its dots are blended, once vdp2_scrn_cc_set has turned the screen's calculation on. The values are the
/// register's (#1139).
typedef enum vdp2_scrn_sf_cc_mode {
    /// @brief By screen: every dot. The register's value after a reset.
    VDP2_SCRN_SF_CC_MODE_SCREEN    = 0,
    /// @brief By character: those whose special colour calculation bit is 1, the pattern name's or the bitmap's
    /// (vdp2_scrn_sf_type_t).
    VDP2_SCRN_SF_CC_MODE_CHARACTER = 1,
    /// @brief By dot: in those same characters, the dots whose colour code is in the screen's special function code
    /// (vdp2_scrn_sf_codes_set). Not for a screen in RGB.
    VDP2_SCRN_SF_CC_MODE_DOT       = 2,
    /// @brief By the colour: the dots whose colour RAM word has its most significant bit at 1, whatever their character.
    /// Every dot of a screen in RGB.
    VDP2_SCRN_SF_CC_MODE_COLOR_MSB = 3
} vdp2_scrn_sf_cc_mode_t;

/// @brief Sprite flag code: A or B.
typedef enum vdp2_scrn_sf_code {
    /// @brief Sprite flag code A.
    VDP2_SCRN_SF_CODE_A = 0,
    /// @brief Sprite flag code B.
    VDP2_SCRN_SF_CODE_B = 1
} __packed vdp2_scrn_sf_code_t;

/// @brief Sprite flag code range: bit per pair of flag codes (0x00-0x01 through 0x0E-0x0F).
typedef enum vdp2_scrn_sf_code_range {
    /// @brief Sprite flag code range for codes 0x00 and 0x01 (bit 0).
    VDP2_SCRN_SF_CODE_0x00_0x01 = (1 << 0),
    /// @brief Sprite flag code range for codes 0x02 and 0x03 (bit 1).
    VDP2_SCRN_SF_CODE_0x02_0x03 = (1 << 1),
    /// @brief Sprite flag code range for codes 0x04 and 0x05 (bit 2).
    VDP2_SCRN_SF_CODE_0x04_0x05 = (1 << 2),
    /// @brief Sprite flag code range for codes 0x06 and 0x07 (bit 3).
    VDP2_SCRN_SF_CODE_0x06_0x07 = (1 << 3),
    /// @brief Sprite flag code range for codes 0x08 and 0x09 (bit 4).
    VDP2_SCRN_SF_CODE_0x08_0x09 = (1 << 4),
    /// @brief Sprite flag code range for codes 0x0A and 0x0B (bit 5).
    VDP2_SCRN_SF_CODE_0x0A_0x0B = (1 << 5),
    /// @brief Sprite flag code range for codes 0x0C and 0x0D (bit 6).
    VDP2_SCRN_SF_CODE_0x0C_0x0D = (1 << 6),
    /// @brief Sprite flag code range for codes 0x0E and 0x0F (bit 7).
    VDP2_SCRN_SF_CODE_0x0E_0x0F = (1 << 7)
} __packed vdp2_scrn_sf_code_range_t;

/*-
 * Limitations for NBG0/NBG1 reduction:
 * +--------+-----+-----------+------------+
 * | Screen | CCC | Reduction | No display |
 * +--------+-----+-----------+------------+
 * | NBG0   | 16  | 1/2       | None       |
 * |        |     +-----------+------------+
 * |        |     | 1/4       | NBG2       |
 * |        +-----+-----------+------------+
 * |        | 256 | 1/2       | NBG2       |
 * +--------+-----+-----------+------------+
 * | NBG1   | 16  | 1/2       | None       |
 * |        |     +-----------+------------+
 * |        |     | 1/4       | NBG3       |
 * |        +-----+-----------+------------+
 * |        | 256 | 1/2       | NBG3       |
 * +--------+-----+-----------+------------+
 *
 * The coord. increment should be a value smaller then 1 to zoom in and larger
 * than 1 to zoom out. No zoom means equal to 1.
 *
 * Range limitations:
 * +----------------+-------------------+-----+
 * | Range (X or Y) | Reduction results | CCC |
 * +----------------+-------------------+-----+
 * | [0,1)          | Reduc. in         | 16  |
 * |                |                   | 256 |
 * +----------------+-------------------+-----+
 * | 1              | No reduction      | 16  |
 * +----------------+-------------------+-----+
 * | (1,2]          | Reduc. out (1/2)  | 16  |
 * |                |                   | 256 |
 * +----------------+-------------------+-----+
 * | (1,7]          | Reduc. out (1/7)  | 16  |
 * +----------------+-------------------+-----+ */

/// @brief One step of reduction in fixed-point: 1/256.
#define VDP2_SCRN_REDUCTION_STEP FIX16(1.0f / 256.0f)
/// @brief Minimum reduction scale: equal to VDP2_SCRN_REDUCTION_STEP.
#define VDP2_SCRN_REDUCTION_MIN  VDP2_SCRN_REDUCTION_STEP
/// @brief Maximum reduction scale: 7 in fixed-point.
#define VDP2_SCRN_REDUCTION_MAX  FIX16(7.0f)

/// @brief Line scroll format: scroll screen, table base address, interval, and type.
typedef struct vdp2_scrn_ls_format {
    /// Scroll screen.
    vdp2_scrn_t scroll_screen;
    /// LIne scroll table base address.
    vdp2_vram_t table_base;
    /// @brief Line scroll interval.
    uint8_t interval;
    /// @brief Line scroll type: horizontal, vertical, or horizontal zoom.
    vdp2_scrn_ls_type_t type;
} vdp2_scrn_ls_format_t;

/// @brief Horizontal line scroll value.
typedef struct vdp2_scrn_ls_h {
    /// @brief Horizontal scroll amount in fixed-point.
    fix16_t horz;
} vdp2_scrn_ls_h_t;

static_assert(sizeof(vdp2_scrn_ls_h_t) == 4);

/// @brief Vertical line scroll value.
typedef struct vdp2_scrn_ls_v {
    /// @brief Vertical scroll amount in fixed-point.
    fix16_t vert;
} vdp2_scrn_ls_v_t;

static_assert(sizeof(vdp2_scrn_ls_v_t) == 4);

/// @brief Horizontal and vertical line scroll values.
typedef struct vdp2_scrn_ls_hv {
    /// @brief Horizontal scroll amount in fixed-point.
    fix16_t horz;
    /// @brief Vertical scroll amount in fixed-point.
    fix16_t vert;
} vdp2_scrn_ls_hv_t;

static_assert(sizeof(vdp2_scrn_ls_hv_t) == 8);

/// @brief Horizontal, vertical, and horizontal zoom line scroll values.
typedef struct vdp2_scrn_ls_hvz {
    /// @brief Horizontal scroll amount in fixed-point.
    fix16_t horz;
    /// @brief Vertical scroll amount in fixed-point.
    fix16_t vert;
    /// @brief Horizontal zoom increment in fixed-point.
    fix16_t horz_incr;
} vdp2_scrn_ls_hvz_t;

static_assert(sizeof(vdp2_scrn_ls_hvz_t) == 12);

/// @brief Vertical cell scroll format: scroll screen and table base address.
typedef struct vdp2_scrn_vcs_format {
    /// Scroll screen.
    vdp2_scrn_t scroll_screen;
    /// Vertical cell scroll table base address.
    vdp2_vram_t table_base;
} vdp2_scrn_vcs_format_t;

/// @brief Colour offset RGB triplet for screen colour calculation.
typedef struct vdp2_scrn_coff_rgb {
    /// @brief Red channel value.
    int16_t r;
    /// @brief Green channel value.
    int16_t g;
    /// @brief Blue channel value.
    int16_t b;
} vdp2_scrn_coff_rgb_t;

/// @brief Sets which screens the line colour screen is inserted into: LNCLEN's bits 5-0, in the shadow.
/// @chip VDP2 (LNCLEN, bits 5-0)
/// @param scrn_mask The screens, VDP2_SCRN_* bits ORed; it replaces bits 5-0.
///
/// ### Example
/// @code{.c}
/// vdp2_scrn_lncl_set(VDP2_SCRN_RBG0);
/// @endcode
extern void vdp2_scrn_lncl_set(vdp2_scrn_t scrn_mask);
/// @brief Gives the line colour screen one colour for every line: writes cram_index to VRAM at once and
/// points
/// LCTA at it.
/// @chip VDP2 (a VRAM write; LCTAU and LCTAL in the shadow)
/// @param vram The VRAM address the colour's word goes to.
/// @param cram_index The colour's CRAM index.
///
/// ### Example
/// @code{.c}
/// vdp2_scrn_lncl_color_set(VDP2_VRAM_ADDR(3, 0x1FFFE), 0x001F);
/// @endcode
extern void vdp2_scrn_lncl_color_set(vdp2_vram_t vram,
  uint16_t cram_index);
/// @brief Gives the line colour screen a table of CRAM indices, one a line: points LCTA at vram with
/// its per-line
/// bit set, and vdp2_scrn_lncl_sync copies the table there.
/// @chip VDP2 (LCTAU and LCTAL in the shadow; the table goes by DMA at vdp2_scrn_lncl_sync)
/// @param vram The VRAM address of the table.
/// @param buffer The CRAM indices; it must stay valid until the copy.
/// @param count Number of entries; must be greater than zero.
///
/// ### Example
/// @code{.c}
/// static uint16_t table[224];
/// vdp2_scrn_lncl_buffer_set(VDP2_VRAM_ADDR(3, 0x1F000), table, 224);
/// @endcode
extern void vdp2_scrn_lncl_buffer_set(vdp2_vram_t vram,
  const uint16_t *buffer, uint32_t count);
/// @brief Enqueues a DMA transfer of the line colour table to VDP2 VRAM.
/// @chip VDP2, the queue's DMA of the table vdp2_scrn_lncl_buffer_set gave
/// @details Does nothing when the line colour table length is zero. A call the queue has no room for copies nothing
/// (vdp_dma_enqueue returns false); the table stays set, so the next call queues it again (#823). A program that
/// calls this once must call it again when the queue was full.
///
/// ### Example
/// @code{.c}
/// vdp2_scrn_lncl_sync();
/// @endcode
extern void vdp2_scrn_lncl_sync(void);

/// @brief Clears the colour offset enable and select registers to zero.
/// @chip VDP2, writes clofen and clofsl in shadow_regs to 0x0000
///
/// ### Example
/// @code{.c}
/// vdp2_scrn_coff_clear();
/// @endcode
extern void vdp2_scrn_coff_clear(void);
/// @brief Sets the RGB components of colour offset A or B.
/// @chip VDP2, writes coar/coag/coab or cobr/cobg/cobb in shadow_regs
/// @param select Which colour offset to set, VDP2_SCRN_COFF_A or VDP2_SCRN_COFF_B.
/// @param rgb Pointer to the RGB values; each component is masked to 9 bits.
///
/// ### Example
/// @code{.c}
/// vdp2_scrn_coff_rgb_t off = {128, 0, -128};
/// vdp2_scrn_coff_rgb_set(VDP2_SCRN_COFF_A, &off);
/// @endcode
extern void vdp2_scrn_coff_rgb_set(vdp2_scrn_coff_t select,
  const vdp2_scrn_coff_rgb_t *rgb);
/// @brief Enables the colour offset for a scroll screen and selects A or B.
/// @chip VDP2, writes clofen and clofsl in shadow_regs
/// @param scroll_screen The scroll screen to enable colour offset on.
/// @param select Which colour offset to select, VDP2_SCRN_COFF_A or VDP2_SCRN_COFF_B.
///
/// ### Example
/// @code{.c}
/// vdp2_scrn_coff_set(VDP2_SCRN_NBG0, VDP2_SCRN_COFF_A);
/// @endcode
extern void vdp2_scrn_coff_set(vdp2_scrn_t scroll_screen,
  vdp2_scrn_coff_t select);
/// @brief Disables the colour offset for a scroll screen.
/// @chip VDP2, clears the corresponding bit in clofen in shadow_regs
/// @param scroll_screen The scroll screen to disable colour offset on.
///
/// ### Example
/// @code{.c}
/// vdp2_scrn_coff_unset(VDP2_SCRN_NBG0);
/// @endcode
extern void vdp2_scrn_coff_unset(vdp2_scrn_t scroll_screen);

// Colour calculation (#69, vdp2_scrn_cc.c): the screen's enable bit in CCCTL (NBG0 to NBG3, RBG0, the
// sprite; the back screen has none), its ratio (0 to 31; the sprite's eight are vdp2_sprite_cc_ratio_set's),
// the mode, the extended calculation (normal resolution only), and the line colour screen's two.
/// @brief Turns a screen's colour calculation on by setting its bit in CCCTL.
/// @chip VDP2, sets the screen's enable bit in ccctl in shadow_regs
/// @param scroll_screen The scroll screen to enable colour calculation on.
///
/// ### Example
/// @code{.c}
/// vdp2_scrn_cc_set(VDP2_SCRN_SPRITE);
/// @endcode
extern void vdp2_scrn_cc_set(vdp2_scrn_t scroll_screen);
/// @brief Turns a screen's colour calculation off by clearing its bit in CCCTL.
/// @chip VDP2, clears the screen's enable bit in ccctl in shadow_regs
/// @param scroll_screen The scroll screen to disable colour calculation on.
///
/// ### Example
/// @code{.c}
/// vdp2_scrn_cc_unset(VDP2_SCRN_SPRITE);
/// @endcode
extern void vdp2_scrn_cc_unset(vdp2_scrn_t scroll_screen);
/// @brief Sets the colour calculation blend ratio for a scroll screen.
/// @chip VDP2, writes the ratio into ccrna, ccrnb, ccrr or ccrlb in shadow_regs
/// @param scroll_screen The scroll screen whose ratio to set.
/// @param ratio The blend ratio, 0 to 31; the sprite uses vdp2_sprite_cc_ratio_set.
///
/// ### Example
/// @code{.c}
/// vdp2_scrn_cc_ratio_set(VDP2_SCRN_NBG0, 16);
/// @endcode
extern void vdp2_scrn_cc_ratio_set(vdp2_scrn_t scroll_screen, uint8_t ratio);
/// @brief Sets the colour calculation mode in CCCTL.
/// @chip VDP2, writes CCMD and CCRTMD bits in ccctl in shadow_regs
/// @param mode The blend mode: VDP2_SCRN_CC_RATIO_TOP, VDP2_SCRN_CC_RATIO_SECOND, or VDP2_SCRN_CC_ADD.
///
/// ### Example
/// @code{.c}
/// vdp2_scrn_cc_mode_set(VDP2_SCRN_CC_RATIO_TOP);
/// @endcode
extern void vdp2_scrn_cc_mode_set(vdp2_scrn_cc_mode_t mode);
/// @brief Enables or disables the extended colour calculation (EXCCEN) in CCCTL.
/// @chip VDP2, sets or clears CCCTL_EXCCEN in ccctl in shadow_regs
/// @details Normal resolution only; asserts in hi-res mode.
/// @param enable True to enable, false to disable.
///
/// ### Example
/// @code{.c}
/// vdp2_scrn_cc_extended_set(true);
/// @endcode
extern void vdp2_scrn_cc_extended_set(bool enable);
/// @brief Enables or disables the line colour screen's colour calculation (LCCCEN).
/// @chip VDP2, sets or clears CCCTL_LCCCEN in ccctl in shadow_regs
/// @param enable True to enable, false to disable.
///
/// ### Example
/// @code{.c}
/// vdp2_scrn_lncl_cc_set(true);
/// @endcode
extern void vdp2_scrn_lncl_cc_set(bool enable);
/// @brief Sets the line colour screen's colour calculation ratio in CCRLB.
/// @chip VDP2, writes the ratio into CCRLB bits 4-0 in shadow_regs
/// @param ratio The blend ratio, 0 to 31.
///
/// ### Example
/// @code{.c}
/// vdp2_scrn_lncl_cc_ratio_set(16);
/// @endcode
extern void vdp2_scrn_lncl_cc_ratio_set(uint8_t ratio);

/// @brief Sets the line scroll table and type for NBG0 or NBG1.
/// @chip VDP2, writes scrctl, lsta0u/lsta0l or lsta1u/lsta1l in shadow_regs
/// @param ls_format Pointer to the format: scroll screen, table base, interval, and type.
///
/// ### Example
/// @code{.c}
/// vdp2_scrn_ls_format_t fmt;
/// fmt.scroll_screen = VDP2_SCRN_NBG0;
/// fmt.table_base = VDP2_VRAM_ADDR(2, 0);
/// fmt.interval = 1;
/// fmt.type = VDP2_SCRN_LS_TYPE_HORZ;
/// vdp2_scrn_ls_set(&fmt);
/// @endcode
extern void vdp2_scrn_ls_set(const vdp2_scrn_ls_format_t *ls_format);

/// @brief Sets the vertical cell scroll table and enables it for NBG0 or NBG1.
/// @chip VDP2, writes vcstau, vcstal, and scrctl in shadow_regs
/// @param vcs_format Pointer to the format: scroll screen and table base address.
///
/// ### Example
/// @code{.c}
/// vdp2_scrn_vcs_format_t vcs;
/// vcs.scroll_screen = VDP2_SCRN_NBG0;
/// vcs.table_base = VDP2_VRAM_ADDR(2, 0);
/// vdp2_scrn_vcs_set(&vcs);
/// @endcode
extern void vdp2_scrn_vcs_set(const vdp2_scrn_vcs_format_t *vcs_format);
/// @brief Disables the vertical cell scroll for NBG0 or NBG1.
/// @chip VDP2, clears the corresponding bit in scrctl in shadow_regs
/// @param scroll_screen The scroll screen to disable vertical cell scroll on.
///
/// ### Example
/// @code{.c}
/// vdp2_scrn_vcs_unset(VDP2_SCRN_NBG0);
/// @endcode
extern void vdp2_scrn_vcs_unset(vdp2_scrn_t scroll_screen);
/// @brief Disables vertical cell scroll for both NBG0 and NBG1.
/// @chip VDP2, clears bits 0 and 8 in scrctl in shadow_regs
///
/// ### Example
/// @code{.c}
/// vdp2_scrn_vcs_clear();
/// @endcode
extern void vdp2_scrn_vcs_clear(void);

/// @brief Sets which screens receive mosaic processing in MZCTL.
/// @chip VDP2, writes the screen mask into the lower 5 bits of mzctl in shadow_regs
/// @param scrn_mask Bitmask of screens to apply mosaic to.
///
/// ### Example
/// @code{.c}
/// vdp2_scrn_mosaic_set(VDP2_SCRN_NBG0);
/// @endcode
extern void vdp2_scrn_mosaic_set(vdp2_scrn_t scrn_mask);
/// @brief Sets the horizontal mosaic size, clamped to 1 through 16.
/// @chip VDP2, writes MZCTL bits 8-11 in shadow_regs as (horizontal - 1)
/// @param horizontal The horizontal mosaic size, 1 to 16.
///
/// ### Example
/// @code{.c}
/// vdp2_scrn_mosaic_horizontal_set(4);
/// @endcode
extern void vdp2_scrn_mosaic_horizontal_set(uint8_t horizontal);
/// @brief Sets the vertical mosaic size, clamped to 1 through 16.
/// @chip VDP2, writes MZCTL bits 12-15 in shadow_regs as (vertical - 1)
/// @param vertical The vertical mosaic size, 1 to 16.
///
/// ### Example
/// @code{.c}
/// vdp2_scrn_mosaic_vertical_set(4);
/// @endcode
extern void vdp2_scrn_mosaic_vertical_set(uint8_t vertical);

/// @brief Sets the display priority of a scroll screen.
/// @chip VDP2, writes prina, prinb, or prir in shadow_regs
/// @param scroll_screen The scroll screen whose priority to set.
/// @param priority The priority value, masked to 3 bits (0 to 7).
///
/// ### Example
/// @code{.c}
/// vdp2_scrn_priority_set(VDP2_SCRN_NBG0, 7);
/// @endcode
extern void vdp2_scrn_priority_set(vdp2_scrn_t scroll_screen, uint8_t priority);
/// @brief Reads the display priority of a scroll screen.
/// @chip VDP2, reads prina, prinb, or prir in shadow_regs
/// @param scroll_screen The scroll screen to query.
/// @return The 3-bit priority value, or 255 (-1 as uint8_t) for a screen it doesn't take.
///
/// ### Example
/// @code{.c}
/// uint8_t pri = vdp2_scrn_priority_get(VDP2_SCRN_NBG0);
/// @endcode
extern uint8_t vdp2_scrn_priority_get(vdp2_scrn_t scroll_screen);

/// @brief Sets the reduction mode for NBG0 or NBG1.
/// @chip VDP2, writes bits 0-1 of zmctl in shadow_regs for NBG0, bits 8-9 for NBG1
/// @param scroll_screen The scroll screen (NBG0 or NBG1 only).
/// @param reduction The reduction: NONE, HALF, or QUARTER.
///
/// ### Example
/// @code{.c}
/// vdp2_scrn_reduction_set(VDP2_SCRN_NBG0, VDP2_SCRN_REDUCTION_HALF);
/// @endcode
extern void vdp2_scrn_reduction_set(vdp2_scrn_t scroll_screen,
  vdp2_scrn_reduction_t reduction);
/// @brief Sets the horizontal zoom scale for NBG0 or NBG1.
/// @chip VDP2, writes zm0.x or zm1.x in shadow_regs
/// @param scroll_screen The scroll screen (NBG0 or NBG1 only).
/// @param scale The horizontal scale as a fix16 value.
///
/// ### Example
/// @code{.c}
/// vdp2_scrn_reduction_x_set(VDP2_SCRN_NBG0, FIX16(1.0));
/// @endcode
extern void vdp2_scrn_reduction_x_set(vdp2_scrn_t scroll_screen, fix16_t scale);
/// @brief Sets the vertical zoom scale for NBG0 or NBG1.
/// @chip VDP2, writes zm0.y or zm1.y in shadow_regs
/// @param scroll_screen The scroll screen (NBG0 or NBG1 only).
/// @param scale The vertical scale as a fix16 value.
///
/// ### Example
/// @code{.c}
/// vdp2_scrn_reduction_y_set(VDP2_SCRN_NBG0, FIX16(1.0));
/// @endcode
extern void vdp2_scrn_reduction_y_set(vdp2_scrn_t scroll_screen, fix16_t scale);
/// @brief Sets both zoom scales at once for NBG0 or NBG1.
/// @chip VDP2, writes zm0 or zm1 in shadow_regs
/// @param scroll_screen The scroll screen (NBG0 or NBG1 only).
/// @param scale Pointer to the fix16_vec2_t with x and y scale values.
///
/// ### Example
/// @code{.c}
/// fix16_vec2_t z = {FIX16(2.0), FIX16(2.0)};
/// vdp2_scrn_reduction_xy_set(VDP2_SCRN_NBG0, &z);
/// @endcode
extern void vdp2_scrn_reduction_xy_set(vdp2_scrn_t scroll_screen,
  const fix16_vec2_t *scale);

/// @brief Sets a scroll screen's special function: its special priority mode, its special bits and the special
/// function code it takes.
/// @chip VDP2, writes sfsel, sfprmd, and pncn0-pncn3 or pncr (cells) or bmpna or bmpnb (a bitmap) in shadow_regs
/// @param scroll_screen NBG0 to NBG3 or RBG0; NBG2 and NBG3 only in cells. Another one stops with an assert.
/// @param sf_mode The special priority mode, a vdp2_scrn_sf_mode_t.
/// @param sf_type The special bits, in the screen's format; the ones of an earlier call are cleared.
/// @param sf_code The special function code the screen takes, A or B (`vdp2_scrn_sf_codes_set`).
///
/// ### Example
/// @code{.c}
/// vdp2_scrn_sf_set(VDP2_SCRN_NBG0, 0, VDP2_SCRN_SF_TYPE_NONE, VDP2_SCRN_SF_CODE_A);
/// @endcode
extern void vdp2_scrn_sf_set(vdp2_scrn_t scroll_screen, uint32_t sf_mode,
  vdp2_scrn_sf_type_t sf_type, vdp2_scrn_sf_code_t sf_code);
/// @brief Sets which dots of a scroll screen the colour calculation takes: all, some characters', some colour codes' or
/// those of the colours with their most significant bit at 1.
/// @chip VDP2, writes the screen's two bits of SFCCMD (1800EEH, ST-058-R2 p. 247) in shadow_regs
/// @details It limits the blend vdp2_scrn_cc_set turns on; alone it does nothing. It counts only where the screen is the
/// top image: the manual asks for VDP2_SCRN_SF_CC_MODE_SCREEN otherwise (p. 247). What the mode reads is set apart: the
/// characters' bit with vdp2_scrn_sf_set or in each two-word pattern name (bit 28), the codes with
/// vdp2_scrn_sf_codes_set, the colour's bit in colour RAM. The screen's format is set before this call, which checks the
/// mode against it.
/// @param scroll_screen NBG0 to NBG3 or RBG0. Another one, the sprites' among them, which have a condition of their own
///  (vdp2_sprite_cc_condition_set), stops with an assert and changes nothing.
/// @param mode The mode. What the manual forbids (p. 247) stops with an assert and changes nothing:
///  VDP2_SCRN_SF_CC_MODE_DOT on a screen in RGB, and that or VDP2_SCRN_SF_CC_MODE_CHARACTER on NBG1 while it shows the
///  external screen (EXTEN's EXBGEN).
///
/// ### Example
/// @code{.c}
/// // Opaque letters, and what is behind seen through a panel whose colours have their MSB at 1.
/// vdp2_scrn_cc_set(VDP2_SCRN_NBG0);
/// vdp2_scrn_cc_ratio_set(VDP2_SCRN_NBG0, 16);
/// vdp2_scrn_sf_cc_mode_set(VDP2_SCRN_NBG0, VDP2_SCRN_SF_CC_MODE_COLOR_MSB);
/// @endcode
extern void vdp2_scrn_sf_cc_mode_set(vdp2_scrn_t scroll_screen, vdp2_scrn_sf_cc_mode_t mode);
/// @brief Sets the code range for scroll format code A or B.
/// @chip VDP2, writes sfcode in shadow_regs
/// @param code Which code to set, VDP2_SCRN_SF_CODE_A or VDP2_SCRN_SF_CODE_B.
/// @param code_range The range of codes to map.
///
/// ### Example
/// @code{.c}
/// vdp2_scrn_sf_codes_set(VDP2_SCRN_SF_CODE_A, VDP2_SCRN_SF_CODE_0x00_0x01);
/// @endcode
extern void vdp2_scrn_sf_codes_set(vdp2_scrn_sf_code_t code,
  vdp2_scrn_sf_code_range_t code_range);

__END_DECLS

#endif /* !_JANUS_VDP2_SCRN_FUNCS_H_ */
