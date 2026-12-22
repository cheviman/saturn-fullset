/**
 *    Name:         draw_list-internal.h
 *    Description:  draw_list.c's calls for liblayer2d's text and for libgame2d, not installed (#929): a string's next
 *                  glyph and an upright box, tables that need few of an add's rules because their caller keeps the
 *                  others.
 *    Version:      0.1.0
 *    Created:      21-12-2026
 *    Modified:     21-12-2026
 *    Author:       Sebastian Toyos
 */

#ifndef _LAYER2D_DRAW_LIST_INTERNAL_H_
#define _LAYER2D_DRAW_LIST_INTERNAL_H_

#include <stdbool.h>
#include <stdint.h>

#include "draw_list.h"

// A vertex as the command table holds it, X in the high word.
#define DRAW_LIST_VERTEX(x, y)	(((uint32_t)(uint16_t)(x) << 16) | (uint16_t)(y))

// The words an added sprite's table shares with the next one's: CMDPMOD and CMDCOLR, and CMDSIZE. Kept by the caller
// and not read back from the table before: the SH-2's cache writes through and takes in no line on a write, so a table
// just written is read from work RAM.
typedef struct draw_list_again {
	uint32_t mode_color;
	uint32_t size;
} draw_list_again_t;

// The last table's, which draw_list_sprite_add just added (it returned true): a sprite of DRAW_LIST_FORM_NORMAL, not
// flipped, with no Gouraud table.
extern void __draw_list_again_get(draw_list_again_t *again);

// Adds that sprite again with another character and another corner (DRAW_LIST_VERTEX), at the same depth and with
// nothing opened since, so the other rules hold already. False, having added nothing and counted no refusal, when a
// rule the two new words or the list's room have to meet isn't met: draw_list_sprite_add of the whole sprite then
// stops or refuses, as for any other.
extern bool __draw_list_sprite_again(const draw_list_again_t *again, vdp1_vram_t char_base, uint32_t corner,
    uint16_t depth);

// Adds the polygon of the dots from upper_left to lower_right (DRAW_LIST_VERTEX), both included, which its caller keeps
// in -1024..1023, in one colour with a draw mode of 0. As draw_list_shape_add of that polygon in all else.
extern bool __draw_list_box_add(uint32_t upper_left, uint32_t lower_right, uint16_t color, uint16_t depth);

#endif /* !_LAYER2D_DRAW_LIST_INTERNAL_H_ */
