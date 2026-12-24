/*
 * Copyright (c) Israel Jacquez
 * See LICENSE for details.
 *
 * Israel Jacquez <mrkotfw@gmail.com>
 */

#ifndef _JANUS_VDP1_CMDT_H_
#define _JANUS_VDP1_CMDT_H_

/// @file
/// @brief VDP1 command table entries: types, link types, zoom points, and inline accessors.

#include <sys/cdefs.h>

#include <assert.h>
#include <stdint.h>
#include <string.h>

#include <gamemath/color/rgb1555.h>
#include <gamemath/int16.h>

#include <scu.h>

#include <vdp1/map.h>

#include <vdp2/sprite.h>

__BEGIN_DECLS

/// @brief Command type field for a CMDT entry, stored in the low 4 bits of cmd_ctrl.
typedef enum vdp1_cmdt_command {
    /// @brief Normal (unscaled) sprite command, value 0.
    VDP1_CMDT_NORMAL_SPRITE     = 0,
    /// @brief Scaled sprite command, value 1.
    VDP1_CMDT_SCALED_SPRITE     = 1,
    /// @brief Distorted (perspective) sprite command, value 2.
    VDP1_CMDT_DISTORTED_SPRITE  = 2,
    /// @brief Filled polygon command, value 4.
    VDP1_CMDT_POLYGON           = 4,
    /// @brief Polyline (unfilled polygon outline) command, value 5.
    VDP1_CMDT_POLYLINE          = 5,
    /// @brief Line command, value 6.
    VDP1_CMDT_LINE              = 6,
    /// @brief User-defined clipping coordinates command, value 8.
    VDP1_CMDT_USER_CLIP_COORD   = 8,
    /// @brief System clipping coordinates command, value 9.
    VDP1_CMDT_SYSTEM_CLIP_COORD = 9,
    /// @brief Local coordinate specification command, value 10.
    VDP1_CMDT_LOCAL_COORD       = 10
} vdp1_cmdt_command_t;

/// @brief Link type field for a CMDT entry, stored in bits 12-14 of cmd_ctrl.
typedef enum vdp1_cmdt_link_type {
    /// @brief Jump next: process this table, then go on at the next one (CMDLINK ignored; ST-013-R3 8.3).
    VDP1_CMDT_LINK_TYPE_JUMP_NEXT   = 0,
    /// @brief Jump assign: process this table, then go on at the table CMDLINK names.
    VDP1_CMDT_LINK_TYPE_JUMP_ASSIGN = 1 << 12,
    /// @brief Jump call: process this table, then call the table CMDLINK names.
    VDP1_CMDT_LINK_TYPE_JUMP_CALL   = 2 << 12,
    /// @brief Jump return: process this table, then return to the table after the call.
    VDP1_CMDT_LINK_TYPE_JUMP_RETURN = 3 << 12,
    /// @brief Skip next: skip this table and go on at the next one (CMDLINK ignored).
    VDP1_CMDT_LINK_TYPE_SKIP_NEXT   = 4 << 12,
    /// @brief Skip assign: skip this table and go on at the table CMDLINK names.
    VDP1_CMDT_LINK_TYPE_SKIP_ASSIGN = 5 << 12,
    /// @brief Skip call: skip this table and call the table CMDLINK names.
    VDP1_CMDT_LINK_TYPE_SKIP_CALL   = 6 << 12,
    /// @brief Skip return: skip this table and return to the table after the call.
    VDP1_CMDT_LINK_TYPE_SKIP_RETURN = 7 << 12
} vdp1_cmdt_link_type_t;

/// @brief Zoom point for scaled sprites, stored in bits 8-11 of cmd_ctrl.
typedef enum vdp1_cmdt_zoom_point {
    /// @brief No zoom point (0x00).
    VDP1_CMDT_ZOOM_POINT_NONE         = 0x00,
    /// @brief Zoom point at upper-left corner (0x05).
    VDP1_CMDT_ZOOM_POINT_UPPER_LEFT   = 0x05,
    /// @brief Zoom point at upper-center (0x06).
    VDP1_CMDT_ZOOM_POINT_UPPER_CENTER = 0x06,
    /// @brief Zoom point at upper-right corner (0x07).
    VDP1_CMDT_ZOOM_POINT_UPPER_RIGHT  = 0x07,
    /// @brief Zoom point at center-left (0x09).
    VDP1_CMDT_ZOOM_POINT_CENTER_LEFT  = 0x09,
    /// @brief Zoom point at center (0x0A).
    VDP1_CMDT_ZOOM_POINT_CENTER       = 0x0A,
    /// @brief Zoom point at center-right (0x0B).
    VDP1_CMDT_ZOOM_POINT_CENTER_RIGHT = 0x0B,
    /// @brief Zoom point at lower-left corner (0x0D).
    VDP1_CMDT_ZOOM_POINT_LOWER_LEFT   = 0x0D,
    /// @brief Zoom point at lower-center (0x0E).
    VDP1_CMDT_ZOOM_POINT_LOWER_CENTER = 0x0E,
    /// @brief Zoom point at the lower-right corner (0x0F).
    VDP1_CMDT_ZOOM_POINT_LOWER_RIGHT  = 0x0F
} vdp1_cmdt_zoom_point_t;

/// @brief Color calculation mode for a CMDT draw mode (bits 2-0 of cmd_pmod).
typedef enum vdp1_cmdt_cc {
    /// @brief Replace: the source color replaces the destination (value 0).
    VDP1_CMDT_CC_REPLACE          = 0,
    /// @brief Shadow: color calculation with shadow effect (value 1).
    VDP1_CMDT_CC_SHADOW           = 1,
    /// @brief Half-luminance color calculation (value 2).
    VDP1_CMDT_CC_HALF_LUMINANCE   = 2,
    /// @brief Half-transparent color calculation (value 3).
    VDP1_CMDT_CC_HALF_TRANSPARENT = 3,
    /// @brief Gouraud shading color calculation (value 4).
    VDP1_CMDT_CC_GOURAUD          = 4,
    /* 5 is prohibited; 6 and 7 are Gouraud shading followed by half-luminance,
     * and Gouraud shading with half-transparency where the frame buffer's MSB
     * is 1 (VDP1 User's Manual ST-013-R3, §6.3 Color Calculation, pp. 93-95) */
    /// @brief Gouraud shading followed by half-luminance (value 6).
    VDP1_CMDT_CC_GOURAUD_HALF_LUMINANCE   = 6,
    /// @brief Gouraud shading with half-transparency where frame buffer MSB is 1 (value 7).
    VDP1_CMDT_CC_GOURAUD_HALF_TRANSPARENT = 7
} vdp1_cmdt_cc_t;

/// @brief Color mode for a CMDT draw mode (bits 5-3 of cmd_pmod).
typedef enum vdp1_cmdt_cm {
    /// @brief 16 colours, colour bank mode (value 0).
    VDP1_CMDT_CM_CB_16     = 0,
    /// @brief 16-color CLUT-based color (value 1).
    VDP1_CMDT_CM_CLUT_16   = 1,
    /// @brief 64 colours, colour bank mode (value 2).
    VDP1_CMDT_CM_CB_64     = 2,
    /// @brief 128 colours, colour bank mode (value 3).
    VDP1_CMDT_CM_CB_128    = 3,
    /// @brief 256 colours, colour bank mode (value 4).
    VDP1_CMDT_CM_CB_256    = 4,
    /// @brief 32768-color RGB555 direct color (value 5).
    VDP1_CMDT_CM_RGB_32768 = 5
} vdp1_cmdt_cm_t;

/// @brief Character flip bits for cmd_ctrl (bits 4 and 5).
typedef enum vdp1_cmdt_char_flip {
    /// @brief No flip applied (value 0).
    VDP1_CMDT_CHAR_FLIP_NONE = 0,
    /// @brief Flip horizontally (bit 4 set, 0x0010).
    VDP1_CMDT_CHAR_FLIP_H    = 1 << 4,
    /// @brief Flip vertically (bit 5 set, 0x0020).
    VDP1_CMDT_CHAR_FLIP_V    = 1 << 5,
    /// @brief Flip both horizontally and vertically (0x0030).
    VDP1_CMDT_CHAR_FLIP_HV   = VDP1_CMDT_CHAR_FLIP_H | VDP1_CMDT_CHAR_FLIP_V
} vdp1_cmdt_char_flip_t;

/// @brief A CMDT link word, stored shifted left by 2 in cmd_link.
typedef uint16_t vdp1_link_t;

/// @brief Color bank type 0, aliased to vdp2_sprite_type_0_t.
typedef vdp2_sprite_type_0_t vdp1_color_bank_type_0_t;
/// @brief Color bank type 1, aliased to vdp2_sprite_type_1_t.
typedef vdp2_sprite_type_1_t vdp1_color_bank_type_1_t;
/// @brief Color bank type 2, aliased to vdp2_sprite_type_2_t.
typedef vdp2_sprite_type_2_t vdp1_color_bank_type_2_t;
/// @brief Color bank type 3, aliased to vdp2_sprite_type_3_t.
typedef vdp2_sprite_type_3_t vdp1_color_bank_type_3_t;
/// @brief Color bank type 4, aliased to vdp2_sprite_type_4_t.
typedef vdp2_sprite_type_4_t vdp1_color_bank_type_4_t;
/// @brief Color bank type 5, aliased to vdp2_sprite_type_5_t.
typedef vdp2_sprite_type_5_t vdp1_color_bank_type_5_t;
/// @brief Color bank type 6, aliased to vdp2_sprite_type_6_t.
typedef vdp2_sprite_type_6_t vdp1_color_bank_type_6_t;
/// @brief Color bank type 7, aliased to vdp2_sprite_type_7_t.
typedef vdp2_sprite_type_7_t vdp1_color_bank_type_7_t;

/// @brief Alias for vdp2_sprite_type_8_t, used as color bank type 8.
typedef vdp2_sprite_type_8_t vdp1_color_bank_type_8_t;
/// @brief Alias for vdp2_sprite_type_9_t, used as color bank type 9.
typedef vdp2_sprite_type_9_t vdp1_color_bank_type_9_t;
/// @brief Alias for vdp2_sprite_type_a_t, used as color bank type A.
typedef vdp2_sprite_type_a_t vdp1_color_bank_type_a_t;
/// @brief Alias for vdp2_sprite_type_b_t, used as color bank type B.
typedef vdp2_sprite_type_b_t vdp1_color_bank_type_b_t;
/// @brief Alias for vdp2_sprite_type_c_t, used as color bank type C.
typedef vdp2_sprite_type_c_t vdp1_color_bank_type_c_t;
/// @brief Alias for vdp2_sprite_type_d_t, used as color bank type D.
typedef vdp2_sprite_type_d_t vdp1_color_bank_type_d_t;
/// @brief Alias for vdp2_sprite_type_e_t, used as color bank type E.
typedef vdp2_sprite_type_e_t vdp1_color_bank_type_e_t;
/// @brief Alias for vdp2_sprite_type_f_t, used as color bank type F.
typedef vdp2_sprite_type_f_t vdp1_color_bank_type_f_t;

/// @brief CMDT draw mode: color calculation, color mode, and drawing flags.
/// @details Overlaps cmd_pmod in vdp1_cmdt_t; use vdp1_cmdt_draw_mode_set to apply.
typedef union vdp1_cmdt_draw_mode {
    struct {
        /// @brief Bit 15: MSB enable.
        unsigned int msb_enable:1;           /* Bit 15 */
        unsigned int :2;
        /// @brief Bit 12: high-speed shrink (HSS) enable, for scaled and distorted sprites (ST-013-R3, p. 81).
        unsigned int hss_enable:1;           /* Bit 12 */
        /// @brief Bit 11: disables pre-clipping.
        unsigned int pre_clipping_disable:1; /* Bit 11 */
        /// @brief Bits 10-9: user clipping mode.
        unsigned int user_clipping_mode:2;   /* Bits 10-9 */
        /// @brief Bit 8: mesh enable.
        unsigned int mesh_enable:1;          /* Bit 8 */
        /// @brief Bit 7: disables the end code.
        unsigned int end_code_disable:1;     /* Bit 7 */
        /// @brief Bit 6: disables transparent pixel processing.
        unsigned int trans_pixel_disable:1;  /* Bit 6 */
        /// @brief Bits 5-3: color mode (vdp1_cmdt_cm_t).
        vdp1_cmdt_cm_t color_mode:3;         /* Bits 5-3 */
        /// @brief Bits 2-0: color calculation mode (vdp1_cmdt_cc_t).
        vdp1_cmdt_cc_t cc_mode:3;            /* Bits 2-0 */
    } __packed;

    /// @brief Raw 16-bit value of the draw mode word.
    uint16_t raw;
} __packed vdp1_cmdt_draw_mode_t;

static_assert(sizeof(vdp1_cmdt_draw_mode_t) == 2);

/// @brief CMDT color bank: holds the color bank for sprite types 0-F.
/// @details Types 0-7 fill the 16 bits; types 8-F sit in bits 7-0, after 8 padding bits.
/// Use vdp1_cmdt_color_bank_set to write into cmd_colr.
typedef union vdp1_cmdt_color_bank {
    /// @brief Color bank for sprite type 0: the whole 16 bits.
    vdp1_color_bank_type_0_t type_0;
    /// @brief Color bank for sprite type 1: the whole 16 bits.
    vdp1_color_bank_type_1_t type_1;
    /// @brief Color bank for sprite type 2: the whole 16 bits.
    vdp1_color_bank_type_2_t type_2;
    /// @brief Color bank for sprite type 3: the whole 16 bits.
    vdp1_color_bank_type_3_t type_3;
    /// @brief Color bank for sprite type 4: the whole 16 bits.
    vdp1_color_bank_type_4_t type_4;
    /// @brief Color bank for sprite type 5: the whole 16 bits.
    vdp1_color_bank_type_5_t type_5;
    /// @brief Color bank for sprite type 6: the whole 16 bits.
    vdp1_color_bank_type_6_t type_6;
    /// @brief Color bank for sprite type 7: the whole 16 bits.
    vdp1_color_bank_type_7_t type_7;

    /* For sprite types 8-F, align so that it's a 16-bit value */
    struct {
        unsigned int :8;
        /// @brief Color bank for sprite type 8, in bits 7-0 after 8 padding bits.
        vdp1_color_bank_type_8_t type_8;
    };

    struct {
        unsigned int :8;
        /// @brief Color bank for sprite type 9, in bits 7-0 after 8 padding bits.
        vdp1_color_bank_type_9_t type_9;
    };

    struct {
        unsigned int :8;
        /// @brief Color bank for sprite type A, in bits 7-0 after 8 padding bits.
        vdp1_color_bank_type_a_t type_a;
    };

    struct {
        unsigned int :8;
        /// @brief Color bank for sprite type B, in bits 7-0 after 8 padding bits.
        vdp1_color_bank_type_b_t type_b;
    };

    struct {
        unsigned int :8;
        /// @brief Color bank for sprite type C, in bits 7-0 after 8 padding bits.
        vdp1_color_bank_type_c_t type_c;
    };

    struct {
        unsigned int :8;
        /// @brief Color bank for sprite type D, in bits 7-0 after 8 padding bits.
        vdp1_color_bank_type_d_t type_d;
    };

    struct {
        unsigned int :8;
        /// @brief Color bank for sprite type E, in bits 7-0 after 8 padding bits.
        vdp1_color_bank_type_e_t type_e;
    };

    struct {
        unsigned int :8;
        /// @brief Color bank for sprite type F, in bits 7-0 after 8 padding bits.
        vdp1_color_bank_type_f_t type_f;
    };

    /// @brief Raw 16-bit view of the entire color bank union.
    uint16_t raw;
} __packed vdp1_cmdt_color_bank_t;

static_assert(sizeof(vdp1_cmdt_color_bank_t) == 2);

/// @brief A single VDP1 command table entry, 32 bytes, aligned to 32 bytes.
typedef struct vdp1_cmdt {
    /// @brief Command control word: command type (bits 3-0), end flag (bit 15),
    /// link type (bits 14-12), zoom point (bits 11-8), and character flip (bits 5-4).
    uint16_t cmd_ctrl;
    /// @brief Link word for jump/skip targets; set via vdp1_cmdt_link_set (shifted left by 2).
    uint16_t cmd_link;

    union {
        /// @brief Raw 16-bit parameter word (overlaps cmd_draw_mode).
        uint16_t cmd_pmod;

        /// @brief Draw mode sub-fields: color calculation, color mode, and misc flags (overlaps cmd_pmod).
        vdp1_cmdt_draw_mode_t cmd_draw_mode;
    };

    /// @brief Color word: RGB1555 color, color bank reference, or CLUT base, depending on color mode.
    uint16_t cmd_colr;
    /// @brief Source address word: character data base address in VRAM (set via vdp1_cmdt_char_base_set).
    uint16_t cmd_srca;
    /// @brief Character size word: width / 8 in bits 13-8, height in bits 7-0 (set via
    /// vdp1_cmdt_char_size_set).
    uint16_t cmd_size;

    union {
        struct {
            /// @brief X coordinate of vertex A (int16).
            int16_t cmd_xa;
            /// @brief Y coordinate of vertex A (int16).
            int16_t cmd_ya;
            /// @brief X coordinate of vertex B (int16).
            int16_t cmd_xb;
            /// @brief Y coordinate of vertex B (int16).
            int16_t cmd_yb;
            /// @brief X coordinate of vertex C (int16).
            int16_t cmd_xc;
            /// @brief Y coordinate of vertex C (int16).
            int16_t cmd_yc;
            /// @brief X coordinate of vertex D (int16).
            int16_t cmd_xd;
            /// @brief Y coordinate of vertex D (int16).
            int16_t cmd_yd;
        } __packed;

        /// @brief Array of four 2D vertices (overlaps individual cmd_xa..cmd_yd fields).
        int16_vec2_t cmd_vertices[4];
    };

    /// @brief Gouraud shading data base address in VRAM (set via vdp1_cmdt_gouraud_base_set).
    uint16_t cmd_grda;

    /// @brief Reserved padding to fill the 32-byte command table entry.
    uint16_t reserved;
} __aligned(32) vdp1_cmdt_t;

static_assert(sizeof(vdp1_cmdt_t) == 32);

/// @brief A command table list pairing a pointer to an array of CMDTs with a count.
typedef struct vdp1_cmdt_list {
    /// @brief Pointer to the first entry in the command table array.
    vdp1_cmdt_t *cmdts;
    /// @brief Number of entries in the command table array.
    uint16_t count;
} __aligned(4) vdp1_cmdt_list_t;

static_assert(sizeof(vdp1_cmdt_list_t) == 8);

/// @brief An SCU DMA indirect table entry: its length and destination words, then its source, a command
/// table.
typedef struct vdp1_cmdt_orderlist {
    unsigned int :32;
    unsigned int :32;
    /// @brief Pointer to the CMDT entry associated with this orderlist slot.
    vdp1_cmdt_t *cmdt;
} __packed __aligned(4) vdp1_cmdt_orderlist_t;

static_assert(sizeof(vdp1_cmdt_orderlist_t) == 12);

/// @brief Reads the current command table pointer from VDP1.
/// @chip VDP1 (VDP1_IOREG_BASE, copr register)
/// @return The current CMDT index (copr value right-shifted by 2).
///
/// ### Example
/// @code{.c}
/// uint16_t idx = vdp1_cmdt_current_get();
/// @endcode
static inline uint16_t __always_inline
vdp1_cmdt_current_get(void)
{
    volatile vdp1_ioregs_t * const vdp1_ioregs = (volatile vdp1_ioregs_t *)VDP1_IOREG_BASE;

    return (vdp1_ioregs->copr >> 2);
}

/// @brief Reads the last command table pointer from VDP1.
/// @chip VDP1 (VDP1_IOREG_BASE, lopr register)
/// @return The last CMDT index (lopr value right-shifted by 2).
///
/// ### Example
/// @code{.c}
/// uint16_t idx = vdp1_cmdt_last_get();
/// @endcode
static inline uint16_t __always_inline
vdp1_cmdt_last_get(void)
{
    volatile vdp1_ioregs_t * const vdp1_ioregs = (volatile vdp1_ioregs_t *)VDP1_IOREG_BASE;

    return (vdp1_ioregs->lopr >> 2);
}

/// @brief Marks the entry it is given as the indirect table's last: sets the end bit in its source
/// word, bit 31 of its read address (Sega's list of SCU specification changes, item 25).
/// @param cmdt_orderlist The entry to mark.
///
/// ### Example
/// @code{.c}
/// vdp1_cmdt_orderlist_t *ol = vdp1_cmdt_orderlist_alloc(1);
/// vdp1_cmdt_orderlist_end(ol);
/// vdp1_cmdt_orderlist_free(ol);
/// @endcode
static inline void __always_inline
vdp1_cmdt_orderlist_end(vdp1_cmdt_orderlist_t *cmdt_orderlist)
{
    scu_dma_xfer_t * const dma_xfer = (scu_dma_xfer_t *)cmdt_orderlist;

    dma_xfer->src |= SCU_DMA_INDIRECT_TABLE_END;
}

/// @brief Allocates a CMDT list and its backing array of CMDT entries.
/// @param count Number of CMDT entries to allocate; must be greater than zero.
/// @return Pointer to the allocated list, or aborts on failure.
///
/// ### Example
/// @code{.c}
/// vdp1_cmdt_list_t *list = vdp1_cmdt_list_alloc(16);
/// vdp1_cmdt_list_free(list);
/// @endcode
extern vdp1_cmdt_list_t *vdp1_cmdt_list_alloc(uint16_t count);
/// @brief Frees the backing array and the list structure itself.
/// @param cmdt_list The list to free; must not be NULL.
///
/// ### Example
/// @code{.c}
/// vdp1_cmdt_list_t *list = vdp1_cmdt_list_alloc(4);
/// vdp1_cmdt_list_free(list);
/// @endcode
extern void vdp1_cmdt_list_free(vdp1_cmdt_list_t *cmdt_list);
/// @brief Initializes a CMDT list with a caller-provided CMDT array.
/// @param cmdt_list The list structure to initialize.
/// @param cmdts Pre-allocated array of CMDT entries to back the list.
///
/// ### Example
/// @code{.c}
/// vdp1_cmdt_t cmdts[4];
/// vdp1_cmdt_list_t list;
/// vdp1_cmdt_list_init(&list, cmdts);
/// @endcode
extern void vdp1_cmdt_list_init(vdp1_cmdt_list_t *cmdt_list, vdp1_cmdt_t *cmdts);

/// @brief Initializes an orderlist by zeroing each DMA transfer entry.
/// @param cmdt_orderlist The orderlist to initialize.
/// @param count Number of DMA transfer entries; must be greater than zero.
///
/// ### Example
/// @code{.c}
/// vdp1_cmdt_orderlist_t ol[4];
/// vdp1_cmdt_orderlist_init(ol, 4);
/// @endcode
extern void vdp1_cmdt_orderlist_init(vdp1_cmdt_orderlist_t *cmdt_orderlist,
  uint16_t count);
/// @brief Allocates an orderlist of count entries and initialises them.
/// @details The block holds count entries and starts on the boundary the SCU asks of an indirect table:
/// the power of two its size rounds up to, 32 bytes at the least (Sega's list of SCU specification
/// changes, item 25).
/// @param count Number of DMA transfer entries; must be greater than zero.
/// @return Pointer to the allocated orderlist, or aborts on failure.
///
/// ### Example
/// @code{.c}
/// vdp1_cmdt_orderlist_t *ol = vdp1_cmdt_orderlist_alloc(1);
/// vdp1_cmdt_orderlist_free(ol);
/// @endcode
extern vdp1_cmdt_orderlist_t *vdp1_cmdt_orderlist_alloc(uint16_t count);
/// @brief Frees an allocated orderlist.
/// @param cmdt_orderlist The orderlist to free; must not be NULL.
///
/// ### Example
/// @code{.c}
/// vdp1_cmdt_orderlist_t *ol = vdp1_cmdt_orderlist_alloc(1);
/// vdp1_cmdt_orderlist_free(ol);
/// @endcode
extern void vdp1_cmdt_orderlist_free(vdp1_cmdt_orderlist_t *cmdt_orderlist);
/// @brief Points each entry's destination at the next command table from cmdt_base on, and sets the end
/// bit in the last entry's source word, as vdp1_cmdt_orderlist_end does.
/// @details The SCU ends an indirect table at the entry whose read address has bit 31 set (Sega's list
/// of SCU specification changes, item 25). Set the entries' sources first: a source written after this
/// call clears the bit, and vdp1_cmdt_orderlist_end sets it again.
/// @param cmdt_orderlist The orderlist to patch.
/// @param cmdt_base Base address of the CMDT entries in VRAM.
/// @param count Number of entries to patch; must be greater than zero.
///
/// ### Example
/// @code{.c}
/// vdp1_cmdt_orderlist_t *ol = vdp1_cmdt_orderlist_alloc(1);
/// vdp1_cmdt_orderlist_vram_patch(ol, (const vdp1_cmdt_t *)VDP1_VRAM(0), 1);
/// vdp1_cmdt_orderlist_free(ol);
/// @endcode
extern void vdp1_cmdt_orderlist_vram_patch(vdp1_cmdt_orderlist_t *cmdt_orderlist,
  const vdp1_cmdt_t *cmdt_base, uint16_t count);

/// @brief Sets the draw mode bits in the CMDT parameter word (cmd_pmod).
/// @param cmdt The CMDT entry to modify.
/// @param draw_mode The draw mode value to write.
///
/// ### Example
/// @code{.c}
/// vdp1_cmdt_t cmdt = {0};
/// vdp1_cmdt_draw_mode_set(&cmdt, (vdp1_cmdt_draw_mode_t){.raw = 0x0004});
/// @endcode
static inline void __always_inline
vdp1_cmdt_draw_mode_set(vdp1_cmdt_t *cmdt,
  vdp1_cmdt_draw_mode_t draw_mode)
{
    /* Values 0x4, 0x5, 0x6 for comm indicate a non-textured command table,
     * and we want to set the bits 7 and 6 without branching */
    const uint16_t comm = (cmdt->cmd_ctrl & 0x0004);
    const uint16_t pmod_bits = (comm << 5) | (comm << 4);

    cmdt->cmd_pmod = pmod_bits | draw_mode.raw;
}

/// @brief Sets the zoom point in the CMDT control word.
/// @param cmdt The CMDT entry to modify.
/// @param zoom_point The zoom point value.
///
/// ### Example
/// @code{.c}
/// vdp1_cmdt_t cmdt = {0};
/// vdp1_cmdt_zoom_set(&cmdt, VDP1_CMDT_ZOOM_POINT_CENTER);
/// @endcode
static inline void __always_inline
vdp1_cmdt_zoom_set(vdp1_cmdt_t *cmdt, vdp1_cmdt_zoom_point_t zoom_point)
{
    cmdt->cmd_ctrl &= 0xF0F0;
    cmdt->cmd_ctrl |= (zoom_point << 8) | 0x0001;
}

/// @brief Sets the color field (cmd_colr) of the CMDT entry.
/// @param cmdt The CMDT entry to modify.
/// @param color The RGB1555 color to write.
///
/// ### Example
/// @code{.c}
/// vdp1_cmdt_t cmdt = {0};
/// rgb1555_t c = {0};
/// vdp1_cmdt_color_set(&cmdt, c);
/// @endcode
static inline void __always_inline
vdp1_cmdt_color_set(vdp1_cmdt_t *cmdt, rgb1555_t color)
{
    cmdt->cmd_colr = color.raw;
}

/// @brief Sets the color bank field (cmd_colr) of the CMDT entry.
/// @param cmdt The CMDT entry to modify.
/// @param color_bank The color bank value to write.
///
/// ### Example
/// @code{.c}
/// vdp1_cmdt_t cmdt = {0};
/// vdp1_cmdt_color_bank_set(&cmdt, (vdp1_cmdt_color_bank_t){.raw = 0});
/// @endcode
static inline void __always_inline
vdp1_cmdt_color_bank_set(vdp1_cmdt_t *cmdt,
  const vdp1_cmdt_color_bank_t color_bank)
{
    cmdt->cmd_colr = color_bank.raw;
}

/// @brief Sets color mode 0 (CB 16) by clearing the CM bits and writing the bank.
/// @param cmdt The CMDT entry to modify.
/// @param color_bank The color bank value to write.
///
/// ### Example
/// @code{.c}
/// vdp1_cmdt_t cmdt = {0};
/// vdp1_cmdt_color_mode0_set(&cmdt, (vdp1_cmdt_color_bank_t){.raw = 0});
/// @endcode
static inline void __always_inline
vdp1_cmdt_color_mode0_set(vdp1_cmdt_t *cmdt,
  const vdp1_cmdt_color_bank_t color_bank)
{
    cmdt->cmd_pmod &= 0xFFC7;
    cmdt->cmd_colr = color_bank.raw & 0xFFF0;
}

/// @brief Sets color mode 1 (CLUT 16) and the LUT base address.
/// @param cmdt The CMDT entry to modify.
/// @param base VRAM address of the color lookup table.
///
/// ### Example
/// @code{.c}
/// vdp1_cmdt_t cmdt = {0};
/// vdp1_cmdt_color_mode1_set(&cmdt, (vdp1_vram_t)VDP1_VRAM(0x1000));
/// @endcode
static inline void __always_inline
vdp1_cmdt_color_mode1_set(vdp1_cmdt_t *cmdt, vdp1_vram_t base)
{
    cmdt->cmd_pmod &= 0xFFC7;
    cmdt->cmd_pmod |= 0x0008;
    cmdt->cmd_colr = (uint16_t)((base >> 3) & 0xFFFF);
}

/// @brief Sets color mode 2 (CB 64) and the color bank value.
/// @param cmdt The CMDT entry to modify.
/// @param color_bank The color bank value to write.
///
/// ### Example
/// @code{.c}
/// vdp1_cmdt_t cmdt = {0};
/// vdp1_cmdt_color_mode2_set(&cmdt, (vdp1_cmdt_color_bank_t){.raw = 0});
/// @endcode
static inline void __always_inline
vdp1_cmdt_color_mode2_set(vdp1_cmdt_t *cmdt,
  vdp1_cmdt_color_bank_t color_bank)
{
    cmdt->cmd_pmod &= 0xFFC7;
    cmdt->cmd_pmod |= 0x0010;
    cmdt->cmd_colr = color_bank.raw & 0xFFF0;
}

/// @brief Sets color mode 3 (CB 128) and the color bank value.
/// @param cmdt The CMDT entry to modify.
/// @param color_bank The color bank value to write.
///
/// ### Example
/// @code{.c}
/// vdp1_cmdt_t cmdt = {0};
/// vdp1_cmdt_color_mode3_set(&cmdt, (vdp1_cmdt_color_bank_t){.raw = 0});
/// @endcode
static inline void __always_inline
vdp1_cmdt_color_mode3_set(vdp1_cmdt_t *cmdt,
  vdp1_cmdt_color_bank_t color_bank)
{
    cmdt->cmd_pmod &= 0xFFC7;
    cmdt->cmd_pmod |= 0x0018;
    cmdt->cmd_colr = color_bank.raw & 0xFF80;
}

/// @brief Sets color mode 4 (CB 256) and the color bank value.
/// @param cmdt The CMDT entry to modify.
/// @param color_bank The color bank value to write.
///
/// ### Example
/// @code{.c}
/// vdp1_cmdt_t cmdt = {0};
/// vdp1_cmdt_color_mode4_set(&cmdt, (vdp1_cmdt_color_bank_t){.raw = 0});
/// @endcode
static inline void __always_inline
vdp1_cmdt_color_mode4_set(vdp1_cmdt_t *cmdt,
  vdp1_cmdt_color_bank_t color_bank)
{
    cmdt->cmd_pmod &= 0xFFC7;
    cmdt->cmd_pmod |= 0x0020;
    cmdt->cmd_colr = color_bank.raw & 0xFF00;
}

/// @brief Sets the character base address in the CMDT source field (cmd_srca).
/// @param cmdt The CMDT entry to modify.
/// @param base VRAM address of the character data.
///
/// ### Example
/// @code{.c}
/// vdp1_cmdt_t cmdt = {0};
/// vdp1_cmdt_char_base_set(&cmdt, (vdp1_vram_t)VDP1_VRAM(0x1000));
/// @endcode
static inline void __always_inline
vdp1_cmdt_char_base_set(vdp1_cmdt_t *cmdt, vdp1_vram_t base)
{
    cmdt->cmd_srca = (base >> 3) & 0xFFFF;
}

/// @brief Sets the character dimensions in the CMDT size field (cmd_size).
/// @param cmdt The CMDT entry to modify.
/// @param width Character width in dots, a multiple of 8 (bits 2-0 are dropped).
/// @param height Character height in dots.
///
/// ### Example
/// @code{.c}
/// vdp1_cmdt_t cmdt = {0};
/// vdp1_cmdt_char_size_set(&cmdt, 16, 16);
/// @endcode
static inline void __always_inline
vdp1_cmdt_char_size_set(vdp1_cmdt_t *cmdt, uint16_t width, uint16_t height)
{
    cmdt->cmd_size = (((width >> 3) << 8) | height) & 0x3FFF;
}

/// @brief Sets the horizontal and vertical flip flags in the CMDT control word.
/// @param cmdt The CMDT entry to modify.
/// @param flip The flip combination to apply.
///
/// ### Example
/// @code{.c}
/// vdp1_cmdt_t cmdt = {0};
/// vdp1_cmdt_char_flip_set(&cmdt, VDP1_CMDT_CHAR_FLIP_H);
/// @endcode
static inline void __always_inline
vdp1_cmdt_char_flip_set(vdp1_cmdt_t *cmdt, vdp1_cmdt_char_flip_t flip)
{
    cmdt->cmd_ctrl &= 0xFFCF;
    cmdt->cmd_ctrl |= flip;
}

/// @brief Sets vertex 0 of the CMDT as the zoom point position.
/// @param cmdt The CMDT entry to modify.
/// @param p The 2D position for the zoom point.
///
/// ### Example
/// @code{.c}
/// vdp1_cmdt_t cmdt = {0};
/// int16_vec2_t p = {10, 20};
/// vdp1_cmdt_vtx_zoom_point_set(&cmdt, p);
/// @endcode
static inline void __always_inline
vdp1_cmdt_vtx_zoom_point_set(vdp1_cmdt_t *cmdt, int16_vec2_t p)
{
    cmdt->cmd_vertices[0] = p;
}

/// @brief Sets vertex 1 of the CMDT as the zoom display position.
/// @param cmdt The CMDT entry to modify.
/// @param p The 2D position for the zoom display.
///
/// ### Example
/// @code{.c}
/// vdp1_cmdt_t cmdt = {0};
/// int16_vec2_t p = {30, 40};
/// vdp1_cmdt_vtx_zoom_display_set(&cmdt, p);
/// @endcode
static inline void __always_inline
vdp1_cmdt_vtx_zoom_display_set(vdp1_cmdt_t *cmdt, int16_vec2_t p)
{
    cmdt->cmd_vertices[1] = p;
}

/// @brief Sets vertices 0 and 2 for scaled sprite drawing.
/// @param cmdt The CMDT entry to modify.
/// @param ulp Upper-left corner position.
/// @param lrp Lower-right corner position.
///
/// ### Example
/// @code{.c}
/// vdp1_cmdt_t cmdt = {0};
/// int16_vec2_t ulp = {0, 0};
/// int16_vec2_t lrp = {100, 100};
/// vdp1_cmdt_vtx_scale_set(&cmdt, ulp, lrp);
/// @endcode
static inline void __always_inline
vdp1_cmdt_vtx_scale_set(vdp1_cmdt_t *cmdt, int16_vec2_t ulp, int16_vec2_t lrp)
{
    cmdt->cmd_vertices[0] = ulp;
    cmdt->cmd_vertices[2] = lrp;
}

/// @brief Sets vertex 0 of the CMDT as the local coordinate.
/// @param cmdt The CMDT entry to modify.
/// @param p The 2D local coordinate.
///
/// ### Example
/// @code{.c}
/// vdp1_cmdt_t cmdt = {0};
/// int16_vec2_t p = {0, 0};
/// vdp1_cmdt_vtx_local_coord_set(&cmdt, p);
/// @endcode
static inline void __always_inline
vdp1_cmdt_vtx_local_coord_set(vdp1_cmdt_t *cmdt, int16_vec2_t p)
{
    cmdt->cmd_vertices[0] = p;
}

/// @brief Sets vertex 2 of the CMDT as the system clip coordinate.
/// @param cmdt The CMDT entry to modify.
/// @param p The 2D system clip coordinate.
///
/// ### Example
/// @code{.c}
/// vdp1_cmdt_t cmdt = {0};
/// int16_vec2_t p = {0, 0};
/// vdp1_cmdt_vtx_system_clip_coord_set(&cmdt, p);
/// @endcode
static inline void __always_inline
vdp1_cmdt_vtx_system_clip_coord_set(vdp1_cmdt_t *cmdt, int16_vec2_t p)
{
    cmdt->cmd_vertices[2] = p;
}

/// @brief Sets vertices 0 and 2 as the user clip coordinate rectangle.
/// @param cmdt The CMDT entry to modify.
/// @param ulp Upper-left corner of the clip rectangle.
/// @param lrp Lower-right corner of the clip rectangle.
///
/// ### Example
/// @code{.c}
/// vdp1_cmdt_t cmdt = {0};
/// int16_vec2_t ulp = {10, 10};
/// int16_vec2_t lrp = {200, 200};
/// vdp1_cmdt_vtx_user_clip_coord_set(&cmdt, ulp, lrp);
/// @endcode
static inline void __always_inline
vdp1_cmdt_vtx_user_clip_coord_set(vdp1_cmdt_t *cmdt, int16_vec2_t ulp, int16_vec2_t lrp)
{
    cmdt->cmd_vertices[0] = ulp;
    cmdt->cmd_vertices[2] = lrp;
}

/// @brief Copies all four vertices into the CMDT entry.
/// @param cmdt The CMDT entry to modify.
/// @param vertices Array of four int16_vec2_t vertices.
///
/// ### Example
/// @code{.c}
/// vdp1_cmdt_t cmdt = {0};
/// int16_vec2_t pts[4] = {{0,0},{10,0},{10,10},{0,10}};
/// vdp1_cmdt_vtx_set(&cmdt, pts);
/// @endcode
static inline void __always_inline
vdp1_cmdt_vtx_set(vdp1_cmdt_t * __restrict cmdt, const int16_vec2_t * __restrict vertices)
{
    cmdt->cmd_vertices[0] = vertices[0];
    cmdt->cmd_vertices[1] = vertices[1];
    cmdt->cmd_vertices[2] = vertices[2];
    cmdt->cmd_vertices[3] = vertices[3];
}

/// @brief Sets the Gouraud shading table base address in cmd_grda.
/// @details Gouraud shading processing is valid when a color calculation mode is specified.
/// @param cmdt Pointer to the command table entry.
/// @param base VRAM address for the Gouraud table; stored as (base >> 3) & 0xFFFF.
///
/// ### Example
/// @code{.c}
/// vdp1_cmdt_t cmdt;
/// vdp1_cmdt_gouraud_base_set(&cmdt, VDP1_VRAM(0));
/// @endcode
static inline void __always_inline
vdp1_cmdt_gouraud_base_set(vdp1_cmdt_t *cmdt, vdp1_vram_t base)
{
    /* Gouraud shading processing is valid when a color calculation mode is
     * specified */
    cmdt->cmd_grda = (base >> 3) & 0xFFFF;
}

/// @brief Reads cmd_ctrl with bits 14-4 cleared: the command type in bits 3-0, and the end bit 15 if it
/// is set.
/// @param cmdt Pointer to the command table entry.
/// @return The command type as a vdp1_cmdt_command_t value.
///
/// ### Example
/// @code{.c}
/// vdp1_cmdt_t cmdt;
/// vdp1_cmdt_command_t cmd = vdp1_cmdt_command_get(&cmdt);
/// @endcode
static inline vdp1_cmdt_command_t __always_inline
vdp1_cmdt_command_get(const vdp1_cmdt_t *cmdt)
{
    return (vdp1_cmdt_command_t)(cmdt->cmd_ctrl & ~0x7FF0);
}

/// @brief Sets the command type in bits 3-0 of cmd_ctrl, keeping bits 14-4 and clearing the end bit 15.
/// @param cmdt Pointer to the command table entry.
/// @param command The command type to write.
///
/// ### Example
/// @code{.c}
/// vdp1_cmdt_t cmdt;
/// vdp1_cmdt_command_set(&cmdt, VDP1_CMDT_POLYGON);
/// @endcode
static inline void __always_inline
vdp1_cmdt_command_set(vdp1_cmdt_t *cmdt, vdp1_cmdt_command_t command)
{
    cmdt->cmd_ctrl &= 0x7FF0;
    cmdt->cmd_ctrl |= command;
}

/// @brief Sets the command type to VDP1_CMDT_NORMAL_SPRITE.
/// @param cmdt Pointer to the command table entry.
///
/// ### Example
/// @code{.c}
/// vdp1_cmdt_t cmdt;
/// vdp1_cmdt_normal_sprite_set(&cmdt);
/// @endcode
static inline void __always_inline
vdp1_cmdt_normal_sprite_set(vdp1_cmdt_t *cmdt)
{
    vdp1_cmdt_command_set(cmdt, VDP1_CMDT_NORMAL_SPRITE);
}

/// @brief Sets the command type to VDP1_CMDT_SCALED_SPRITE.
/// @param cmdt Pointer to the command table entry.
///
/// ### Example
/// @code{.c}
/// vdp1_cmdt_t cmdt;
/// vdp1_cmdt_scaled_sprite_set(&cmdt);
/// @endcode
static inline void __always_inline
vdp1_cmdt_scaled_sprite_set(vdp1_cmdt_t *cmdt)
{
    vdp1_cmdt_command_set(cmdt, VDP1_CMDT_SCALED_SPRITE);
}

/// @brief Sets the command type to VDP1_CMDT_DISTORTED_SPRITE.
/// @param cmdt Pointer to the command table entry.
///
/// ### Example
/// @code{.c}
/// vdp1_cmdt_t cmdt;
/// vdp1_cmdt_distorted_sprite_set(&cmdt);
/// @endcode
static inline void __always_inline
vdp1_cmdt_distorted_sprite_set(vdp1_cmdt_t *cmdt)
{
    vdp1_cmdt_command_set(cmdt, VDP1_CMDT_DISTORTED_SPRITE);
}

/// @brief Sets the command type to VDP1_CMDT_POLYGON.
/// @param cmdt Pointer to the command table entry.
///
/// ### Example
/// @code{.c}
/// vdp1_cmdt_t cmdt;
/// vdp1_cmdt_polygon_set(&cmdt);
/// @endcode
static inline void __always_inline
vdp1_cmdt_polygon_set(vdp1_cmdt_t *cmdt)
{
    vdp1_cmdt_command_set(cmdt, VDP1_CMDT_POLYGON);
}

/// @brief Sets the command type to VDP1_CMDT_POLYLINE.
/// @param cmdt Pointer to the command table entry.
///
/// ### Example
/// @code{.c}
/// vdp1_cmdt_t cmdt;
/// vdp1_cmdt_polyline_set(&cmdt);
/// @endcode
static inline void __always_inline
vdp1_cmdt_polyline_set(vdp1_cmdt_t *cmdt)
{
    vdp1_cmdt_command_set(cmdt, VDP1_CMDT_POLYLINE);
}

/// @brief Sets the command type to VDP1_CMDT_LINE.
/// @param cmdt Pointer to the command table entry.
///
/// ### Example
/// @code{.c}
/// vdp1_cmdt_t cmdt;
/// vdp1_cmdt_line_set(&cmdt);
/// @endcode
static inline void __always_inline
vdp1_cmdt_line_set(vdp1_cmdt_t *cmdt)
{
    vdp1_cmdt_command_set(cmdt, VDP1_CMDT_LINE);
}

/// @brief Sets the command type to VDP1_CMDT_USER_CLIP_COORD.
/// @param cmdt Pointer to the command table entry.
///
/// ### Example
/// @code{.c}
/// vdp1_cmdt_t cmdt;
/// vdp1_cmdt_user_clip_coord_set(&cmdt);
/// @endcode
static inline void __always_inline
vdp1_cmdt_user_clip_coord_set(vdp1_cmdt_t *cmdt)
{
    vdp1_cmdt_command_set(cmdt, VDP1_CMDT_USER_CLIP_COORD);
}

/// @brief Sets the command type to VDP1_CMDT_SYSTEM_CLIP_COORD.
/// @param cmdt Pointer to the command table entry.
///
/// ### Example
/// @code{.c}
/// vdp1_cmdt_t cmdt;
/// vdp1_cmdt_system_clip_coord_set(&cmdt);
/// @endcode
static inline void __always_inline
vdp1_cmdt_system_clip_coord_set(vdp1_cmdt_t *cmdt)
{
    vdp1_cmdt_command_set(cmdt, VDP1_CMDT_SYSTEM_CLIP_COORD);
}

/// @brief Sets the command type to VDP1_CMDT_LOCAL_COORD.
/// @param cmdt Pointer to the command table entry.
///
/// ### Example
/// @code{.c}
/// vdp1_cmdt_t cmdt;
/// vdp1_cmdt_local_coord_set(&cmdt);
/// @endcode
static inline void __always_inline
vdp1_cmdt_local_coord_set(vdp1_cmdt_t *cmdt)
{
    vdp1_cmdt_command_set(cmdt, VDP1_CMDT_LOCAL_COORD);
}

/// @brief Clears bit 15 (end code) in cmd_ctrl.
/// @param cmdt Pointer to the command table entry.
///
/// ### Example
/// @code{.c}
/// vdp1_cmdt_t cmdt;
/// vdp1_cmdt_end_clear(&cmdt);
/// @endcode
static inline void __always_inline
vdp1_cmdt_end_clear(vdp1_cmdt_t *cmdt)
{
    cmdt->cmd_ctrl &= ~0x8000;
}

/// @brief Sets bit 15 (end code) in cmd_ctrl.
/// @param cmdt Pointer to the command table entry.
///
/// ### Example
/// @code{.c}
/// vdp1_cmdt_t cmdt;
/// vdp1_cmdt_end_set(&cmdt);
/// @endcode
static inline void __always_inline
vdp1_cmdt_end_set(vdp1_cmdt_t *cmdt)
{
    cmdt->cmd_ctrl |= 0x8000;
}

/// @brief Sets the link type in bits 14-12 of cmd_ctrl, keeping bit 15 and bits 11-0.
/// @param cmdt Pointer to the command table entry.
/// @param link_type The link type to write (bits 14-12).
///
/// ### Example
/// @code{.c}
/// vdp1_cmdt_t cmdt;
/// vdp1_cmdt_link_type_set(&cmdt, VDP1_CMDT_LINK_TYPE_JUMP_CALL);
/// @endcode
static inline void __always_inline
vdp1_cmdt_link_type_set(vdp1_cmdt_t *cmdt, vdp1_cmdt_link_type_t link_type)
{
    cmdt->cmd_ctrl &= 0x8FFF;
    cmdt->cmd_ctrl |= link_type;
}

/// @brief Sets the link word in cmd_link, shifted left by 2.
/// @param cmdt Pointer to the command table entry.
/// @param link The link value; stored as (link << 2).
///
/// ### Example
/// @code{.c}
/// vdp1_cmdt_t cmdt;
/// vdp1_cmdt_link_set(&cmdt, 10);
/// @endcode
static inline void __always_inline
vdp1_cmdt_link_set(vdp1_cmdt_t *cmdt, vdp1_link_t link)
{
    cmdt->cmd_link = link << 2;
}

/// @brief Sets the link type to JUMP_NEXT by clearing bits 14-12 in cmd_ctrl.
/// @param cmdt Pointer to the command table entry.
///
/// ### Example
/// @code{.c}
/// vdp1_cmdt_t cmdt;
/// vdp1_cmdt_jump_next(&cmdt);
/// @endcode
static inline void __always_inline
vdp1_cmdt_jump_next(vdp1_cmdt_t *cmdt)
{
    cmdt->cmd_ctrl &= 0x8FFF;
}

/// @brief Sets the link type to JUMP_ASSIGN and writes the link value.
/// @param cmdt Pointer to the command table entry.
/// @param link The link target.
///
/// ### Example
/// @code{.c}
/// vdp1_cmdt_t cmdt;
/// vdp1_cmdt_jump_assign(&cmdt, 5);
/// @endcode
static inline void __always_inline
vdp1_cmdt_jump_assign(vdp1_cmdt_t *cmdt, vdp1_link_t link)
{
    vdp1_cmdt_link_type_set(cmdt, VDP1_CMDT_LINK_TYPE_JUMP_ASSIGN);
    vdp1_cmdt_link_set(cmdt, link);
}

/// @brief Sets the link type to JUMP_CALL and writes the link value.
/// @param cmdt Pointer to the command table entry.
/// @param link The link target.
///
/// ### Example
/// @code{.c}
/// vdp1_cmdt_t cmdt;
/// vdp1_cmdt_jump_call(&cmdt, 10);
/// @endcode
static inline void __always_inline
vdp1_cmdt_jump_call(vdp1_cmdt_t *cmdt, vdp1_link_t link)
{
    vdp1_cmdt_link_type_set(cmdt, VDP1_CMDT_LINK_TYPE_JUMP_CALL);
    vdp1_cmdt_link_set(cmdt, link);
}

/// @brief Sets the link type to JUMP_RETURN.
/// @param cmdt Pointer to the command table entry.
///
/// ### Example
/// @code{.c}
/// vdp1_cmdt_t cmdt;
/// vdp1_cmdt_jump_return(&cmdt);
/// @endcode
static inline void __always_inline
vdp1_cmdt_jump_return(vdp1_cmdt_t *cmdt)
{
    vdp1_cmdt_link_type_set(cmdt, VDP1_CMDT_LINK_TYPE_JUMP_RETURN);
}

/// @brief Sets the link type to SKIP_NEXT.
/// @param cmdt Pointer to the command table entry.
///
/// ### Example
/// @code{.c}
/// vdp1_cmdt_t cmdt;
/// vdp1_cmdt_jump_skip_next(&cmdt);
/// @endcode
static inline void __always_inline
vdp1_cmdt_jump_skip_next(vdp1_cmdt_t *cmdt)
{
    vdp1_cmdt_link_type_set(cmdt, VDP1_CMDT_LINK_TYPE_SKIP_NEXT);
}

/// @brief Sets the link type to SKIP_ASSIGN and writes the link value.
/// @param cmdt Pointer to the command table entry.
/// @param link The link target.
///
/// ### Example
/// @code{.c}
/// vdp1_cmdt_t cmdt;
/// vdp1_cmdt_jump_skip_assign(&cmdt, 3);
/// @endcode
static inline void __always_inline
vdp1_cmdt_jump_skip_assign(vdp1_cmdt_t *cmdt, vdp1_link_t link)
{

    vdp1_cmdt_link_type_set(cmdt, VDP1_CMDT_LINK_TYPE_SKIP_ASSIGN);
    vdp1_cmdt_link_set(cmdt, link);
}

/// @brief Sets the link type to SKIP_CALL and writes the link value.
/// @param cmdt Pointer to the command table entry.
/// @param link The link target.
///
/// ### Example
/// @code{.c}
/// vdp1_cmdt_t cmdt;
/// vdp1_cmdt_jump_skip_call(&cmdt, 8);
/// @endcode
static inline void __always_inline
vdp1_cmdt_jump_skip_call(vdp1_cmdt_t *cmdt, vdp1_link_t link)
{
    vdp1_cmdt_link_type_set(cmdt, VDP1_CMDT_LINK_TYPE_SKIP_CALL);
    vdp1_cmdt_link_set(cmdt, link);
}

/// @brief Sets the link type to SKIP_RETURN.
/// @param cmdt Pointer to the command table entry.
///
/// ### Example
/// @code{.c}
/// vdp1_cmdt_t cmdt;
/// vdp1_cmdt_jump_skip_return(&cmdt);
/// @endcode
static inline void __always_inline
vdp1_cmdt_jump_skip_return(vdp1_cmdt_t *cmdt)
{
    vdp1_cmdt_link_type_set(cmdt, VDP1_CMDT_LINK_TYPE_SKIP_RETURN);
}

__END_DECLS

#endif /* !_JANUS_VDP1_CMDT_H_ */
