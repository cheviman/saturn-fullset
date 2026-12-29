/*
 * Copyright (c) Israel Jacquez
 * See LICENSE for details.
 *
 * Israel Jacquez <mrkotfw@gmail.com>
 */

#include <assert.h>
#include <stdio.h>

#include "internal.h"

/* A character starts on a multiple of 20H bytes (VDP1 User's Manual
 * ST-013-R3, §6.5 CMDSRCA, page 103), and its width is a multiple of 8 dots
 * (§6.6, page 104) */
#define CHARACTER_BOUNDARY 0x20
#define CHARACTER_WIDTH_UNIT 8
/* CMDSRCA's unit */
#define CHARACTER_ADDRESS_UNIT 8

/* The bits of a dot under a colour bank of 256 (§6.4, page 99) */
#define COLOR_BANK_256_MASK 0xFF

#define BITS_PER_BYTE 8

/* The pieces' limit's assert's message (#375): "N columns of pieces asked,
 * TEXTURE_PIECES_COLUMNS_MAX is N", 58 characters and two counts of up to 10
 * digits (a uint32_t), and the terminator */
#define PIECES_COLUMNS_MESSAGE_SIZE 80

static uint32_t _dot_bits_get(vdp1_cmdt_cm_t color_mode);

void
__tlist_init(void)
{
    tlist_t * const tlist = __state.tlist;

    tlist->textures = NULL;
    tlist->texture_count = 0;
    tlist->pieces = NULL;
    tlist->pieces_count = 0;
}

const texture_t *
tlist_get(void)
{
    POSTED_CHECK();

    tlist_t * const tlist = __state.tlist;

    return tlist->textures;
}

void
tlist_set(const texture_t *textures, uint16_t count)
{
    POSTED_CHECK();

    tlist_t * const tlist = __state.tlist;

    tlist->textures = textures;
    tlist->texture_count = (textures != NULL) ? count : 0;

    /* The pieces were the last list's textures' */
    tlist_pieces_set(NULL, 0);
}

/* A lookup table and a character start on 20H bytes (ST-013-R3 §5.2, page 62, and §6.5, page 103), and satasset puts
 * each so from the first one, so the base must be too (#704) */
void
tlist_mesh_place(texture_t *textures, uint32_t textures_count,
    attribute_t *attributes, uint32_t attributes_count, vdp1_vram_t vram_base,
    uint16_t color_bank)
{
    POSTED_CHECK();

    assert((vram_base % CHARACTER_BOUNDARY) == 0);
    assert((color_bank & COLOR_BANK_256_MASK) == 0);

    const uint16_t vram_index = TEXTURE_VRAM_INDEX(vram_base);

    for (uint32_t i = 0; i < textures_count; i++) {
        textures[i].vram_index += vram_index;
    }

    for (uint32_t i = 0; i < attributes_count; i++) {
        attribute_t * const attribute = &attributes[i];

        if (attribute->control.command != COMMAND_TYPE_DISTORTED_SPRITE) {
            continue;
        }

        switch (attribute->draw_mode.color_mode) {
        case VDP1_CMDT_CM_CLUT_16:
            attribute->palette_data.raw += vram_index;
            break;
        case VDP1_CMDT_CM_CB_256:
            attribute->palette_data.raw += color_bank;
            break;
        default:
            break;
        }
    }
}

void
tlist_pieces_set(const texture_pieces_t *pieces, uint16_t count)
{
    POSTED_CHECK();

    tlist_t * const tlist = __state.tlist;

    tlist->pieces = pieces;
    tlist->pieces_count = (pieces != NULL) ? count : 0;
}

/* A character is its dots row by row with nothing between them, so some of
 * its whole rows are a character too, where they are, and some of its columns
 * are not: a command has no way to skip the rest of each row. That is why the
 * rows of pieces cost no VRAM, and more than one column a copy of the
 * character with its columns one after the other (#147) */
uint32_t
tlist_pieces_make(texture_pieces_t *pieces, const texture_t *texture,
    vdp1_cmdt_cm_t color_mode, uint32_t columns, uint32_t rows,
    vdp1_vram_t vram_base)
{
    POSTED_CHECK();

    assert(pieces != NULL);
    assert(texture != NULL);
    assert(columns > 0);
    __tlist_pieces_columns_check(columns);
    assert((rows > 0) && (rows <= UINT8_MAX));

    const uint32_t width = SIZE_WIDTH_UNIT *
        ((texture->size >> SIZE_WIDTH_SHIFT) & SIZE_WIDTH_MASK);
    const uint32_t height = texture->size & SIZE_HEIGHT_MASK;

    const uint32_t piece_width = width / columns;
    const uint32_t piece_height = height / rows;

    /* Bytes of a row of a piece, and of a whole one */
    const uint32_t piece_pitch =
        (piece_width * _dot_bits_get(color_mode)) / BITS_PER_BYTE;
    const uint32_t piece_size = piece_pitch * piece_height;

    assert((piece_width > 0) && ((piece_width * columns) == width));
    assert((piece_width % CHARACTER_WIDTH_UNIT) == 0);
    assert((piece_height > 0) && ((piece_height * rows) == height));
    assert((piece_size % CHARACTER_BOUNDARY) == 0);

    pieces->vram_index = texture->vram_index;
    pieces->size = TEXTURE_SIZE(piece_width, piece_height);
    pieces->stride = piece_size / CHARACTER_ADDRESS_UNIT;
    pieces->columns = columns;
    pieces->rows = rows;

    if (columns == 1) {
        return 0;
    }

    assert((vram_base % CHARACTER_BOUNDARY) == 0);

    pieces->vram_index = TEXTURE_VRAM_INDEX(vram_base);

    /* VDP1 VRAM is read and written a word at a time (VDP1 User's Manual
     * ST-013-R3, §2.1 Address Map, page 19), and 8 dots are two words at
     * least */
    const uint32_t row_words = piece_pitch / sizeof(uint16_t);

    const volatile uint16_t * const src = (const volatile uint16_t *)
        VDP1_VRAM((uint32_t)texture->vram_index * CHARACTER_ADDRESS_UNIT);
    volatile uint16_t *dst = (volatile uint16_t *)vram_base;

    for (uint32_t column = 0; column < columns; column++) {
        for (uint32_t y = 0; y < height; y++) {
            const volatile uint16_t * const row =
                &src[((y * columns) + column) * row_words];

            for (uint32_t word = 0; word < row_words; word++) {
                *dst = row[word];
                dst++;
            }
        }
    }

    return (piece_size * columns * rows);
}

#ifdef DEBUG
/* libmic3d stops on an assert that names the limit and how many columns were
 * asked, as light_gst_set's pool's does (#144) */
void __noreturn
__tlist_pieces_columns_overrun(uint32_t columns __unused)
{
    char message[PIECES_COLUMNS_MESSAGE_SIZE];

    __janus_assert_words((void)snprintf(message, sizeof(message),
        "%lu columns of pieces asked, TEXTURE_PIECES_COLUMNS_MAX is %lu",
        (unsigned long)columns, (unsigned long)TEXTURE_PIECES_COLUMNS_MAX));

    /* What assert calls, picolibc's name for it (#48) */
    __janus_assert_fail(__function_name, message);
}
#endif /* DEBUG */

/* Bits of a dot of a character (VDP1 User's Manual ST-013-R3, §8.3, the color
 * mode bits, page 147) */
static uint32_t
_dot_bits_get(vdp1_cmdt_cm_t color_mode)
{
    switch (color_mode) {
    case VDP1_CMDT_CM_CB_16:
    case VDP1_CMDT_CM_CLUT_16:
        return 4;
    case VDP1_CMDT_CM_RGB_32768:
        return 16;
    default:
        return 8;
    }
}
