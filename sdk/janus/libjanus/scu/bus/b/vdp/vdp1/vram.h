/*
 * Copyright (c) Israel Jacquez
 * See LICENSE for details.
 *
 * Israel Jacquez <mrkotfw@gmail.com>
 */

#ifndef _JANUS_VDP1_VRAM_H_
#define _JANUS_VDP1_VRAM_H_

/// @file
/// @brief VDP1 VRAM layout: partition defaults, addressing macros, and data types for VRAM contents.

#include <stdint.h>
#include <stdbool.h>

#include <vdp1/cmdt.h>

__BEGIN_DECLS

/// @brief Default number of VDP1 command table entries: 2048.
#define VDP1_VRAM_DEFAULT_CMDT_COUNT    (2048)
/// @brief Default texture region size in bytes: 0x0006BFE0 (442 336 bytes).
#define VDP1_VRAM_DEFAULT_TEXTURE_SIZE  (0x0006BFE0)
/// @brief Default number of Gouraud tables: 1024.
#define VDP1_VRAM_DEFAULT_GOURAUD_COUNT (1024)
/// @brief Default number of CLUT entries: 256.
#define VDP1_VRAM_DEFAULT_CLUT_COUNT    (256)

/// @brief The frame buffer address 0x25C80000 + ((x & 1) << 18) + y.
/// @param x Its bit 0 adds 0x40000 (256 KB).
/// @param y The byte offset.
/// @details The macro has one ')' too many: it does not compile where it is used, and no program uses
/// it.
#define VDP1_FB_POINT(x, y)     VDP1_FB((((x) & 0x1) << 18) + (y)))
/// @brief The VRAM address of word y of command table x.
/// @param x The command table; each is 32 bytes.
/// @param y The 16-bit word within the table, 0 to 15.
#define VDP1_CMD_TABLE(x, y)    VDP1_VRAM(((x) << 5) + (((y) << 1) & 0x1F))

/// @brief Total VDP1 VRAM size in bytes: 0x00080000 (524 288 bytes).
#define VDP1_VRAM_SIZE  0x00080000UL /* In bytes */

/// @brief Number of VDP1 frame buffers: 2.
#define VDP1_FB_COUNT   2UL

/// @brief Size of one VDP1 frame buffer in bytes: 0x00040000 (262 144 bytes).
#define VDP1_FB_SIZE    0x00040000UL /* In bytes */

/// @brief A Gouraud shading table: four RGB1555 colors for polygon corner interpolation.
typedef struct vdp1_gouraud_table {
    /// @brief The four corner colors used for Gouraud shading interpolation.
    rgb1555_t colors[4];
} __aligned(8) vdp1_gouraud_table_t;

/// @brief A VDP1 color bank, viewable as one of sixteen color-type layouts.
typedef union vdp1_color_bank {
    /// @brief Color bank interpreted as color type 0.
    vdp1_color_bank_type_0_t type_0;
    /// @brief Color bank interpreted as color type 1.
    vdp1_color_bank_type_1_t type_1;
    /// @brief Color bank interpreted as color type 2.
    vdp1_color_bank_type_2_t type_2;
    /// @brief Color bank interpreted as color type 3.
    vdp1_color_bank_type_3_t type_3;
    /// @brief Color bank interpreted as color type 4.
    vdp1_color_bank_type_4_t type_4;
    /// @brief Color bank interpreted as color type 5.
    vdp1_color_bank_type_5_t type_5;
    /// @brief Color bank interpreted as color type 6.
    vdp1_color_bank_type_6_t type_6;
    /// @brief Color bank interpreted as color type 7.
    vdp1_color_bank_type_7_t type_7;
    /// @brief Color bank interpreted as color type 8.
    vdp1_color_bank_type_8_t type_8;
    /// @brief Color bank interpreted as color type 9.
    vdp1_color_bank_type_9_t type_9;
    /// @brief Color bank interpreted as color type A.
    vdp1_color_bank_type_a_t type_a;
    /// @brief Color bank interpreted as color type B.
    vdp1_color_bank_type_b_t type_b;
    /// @brief Color bank interpreted as color type C.
    vdp1_color_bank_type_c_t type_c;
    /// @brief Color bank interpreted as color type D.
    vdp1_color_bank_type_d_t type_d;
    /// @brief Color bank interpreted as color type E.
    vdp1_color_bank_type_e_t type_e;
    /// @brief Color bank interpreted as color type F.
    vdp1_color_bank_type_f_t type_f;
} vdp1_color_bank_t;

/// @brief A color lookup table: 16 color bank entries or 16 RGB1555 colors, 32-byte aligned.
typedef union vdp1_clut {
    /// @brief The CLUT as sixteen colour bank codes.
    vdp1_color_bank_t entries[16];
    /// @brief The CLUT as sixteen RGB 5:5:5 colors.
    rgb1555_t colors[16];
} __aligned(32) vdp1_clut_t;

/// @brief Holds the VDP1 VRAM layout: base pointer and size of each region.
/// Filled by vdp1_vram_partitions_set and read back with vdp1_vram_partitions_get.
typedef struct vdp1_vram_partitions {
    /// @brief Base pointer of the command table region.
    vdp1_cmdt_t *cmdt_base;
    /// @brief Size of the command table region in bytes.
    uint32_t cmdt_size;

    /// @brief Base pointer of the texture region.
    void *texture_base;
    /// @brief Size of the texture region in bytes.
    uint32_t texture_size;

    /// @brief Base pointer of the Gouraud table region.
    vdp1_gouraud_table_t *gouraud_base;
    /// @brief Size of the Gouraud table region in bytes.
    uint32_t gouraud_size;

    /// @brief Base pointer of the color lookup table region.
    vdp1_clut_t *clut_base;
    /// @brief Size of the color lookup table region in bytes.
    uint32_t clut_size;

    /// @brief Base pointer of the VRAM left over after all other regions.
    /// NULL when no space remains.
    vdp1_vram_t *remaining_base;
    /// @brief Size of the remaining VRAM in bytes.
    uint32_t remaining_size;
} vdp1_vram_partitions_t;

/// @brief Sets the VDP1 VRAM partition layout.
/// @details Only the layout is stored; nothing is written to VRAM. The regions follow one another from
/// the second
/// command table on (the first is kept for Janus): command tables, textures, Gouraud tables, CLUTs,
/// then what
/// remains. Asserts cmdt_count > 0 and that the regions fit.
/// @param cmdt_count Number of command tables.
/// @param texture_size Texture region size in bytes.
/// @param gouraud_count Number of Gouraud table entries.
/// @param clut_count Number of color lookup table entries.
/// @par Example
/// @code{.c}
/// vdp1_vram_partitions_set(2048, 0x0006BFE0, 1024, 256);
/// @endcode
extern void vdp1_vram_partitions_set(uint32_t cmdt_count, uint32_t texture_size,
  uint32_t gouraud_count, uint32_t clut_count);

/// @brief Copies the current VDP1 VRAM partition layout into a caller-supplied structure.
/// @param vram_partitions Pointer to the structure that receives the layout.
/// @par Example
/// @code{.c}
/// vdp1_vram_partitions_t partitions;
/// vdp1_vram_partitions_get(&partitions);
/// @endcode
extern void vdp1_vram_partitions_get(vdp1_vram_partitions_t *vram_partitions);

__END_DECLS

#endif /* !_JANUS_VDP1_VRAM_H_ */
