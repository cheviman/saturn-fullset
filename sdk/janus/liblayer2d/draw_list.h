/**
 *    Name:         draw_list.h
 *    Description:  What a frame draws through the VDP1 (#120): each sprite and shape the program adds becomes
 *                  one command table, the list is sorted by depth, opened with the preamble (system clip, user
 *                  clip, local coordinates) and closed with the end, and goes to VDP1 VRAM through Janus's
 *                  vdp1_sync_cmdt_put. What the hardware won't take stops the program with an assert that
 *                  names it.
 *    Version:      0.1.0
 *    Created:      21-11-2026
 *    Modified:     21-11-2026
 *    Author:       Sebastian Toyos
 *
 *    The facts are from the VDP1 User's Manual (ST-013-R3); each names its page and table. A frame:
 *
 *        draw_list_begin(NULL);
 *        draw_list_sprite_add(&ship, 10);
 *        draw_list_shape_add(&shadow, 20);
 *        draw_list_submit();
 *        vdp1_sync();
 *        vdp1_sync_wait();
 */

#ifndef _LAYER2D_DRAW_LIST_H_
#define _LAYER2D_DRAW_LIST_H_

#include <stdint.h>

#include <sys/cdefs.h>

#include <vdp1/cmdt.h>
#include <vdp1/env.h>

__BEGIN_DECLS

// The list opens with three tables, the system clip, the user clip and the local coordinates (the order
// Janus's vdp1_env_preamble_populate writes), and closes with the end: four tables that are not the
// program's.
#define DRAW_LIST_PREAMBLE_COUNT 3
#define DRAW_LIST_END_COUNT 1

// How a sprite is placed: the command it becomes and which of points[] it reads (VDP1 User's Manual,
// Table 6.6, p. 105).
typedef enum draw_list_form {
	// Normal sprite: points[0] is the upper-left corner, the character drawn at its own size.
	DRAW_LIST_FORM_NORMAL,
	// Scaled sprite from a zoom point: points[0] is where the zoom point goes, points[1] the width and
	// height drawn (CMDXB, CMDYB), zoom_point which point of the sprite it is (§6.1, Figure 6.1, p. 73).
	DRAW_LIST_FORM_SCALED_ZOOM,
	// Scaled sprite by two corners: points[0] is vertex A, points[1] the opposite corner C (§7.5, p. 120);
	// A right of C or below it draws the character inverted that way.
	DRAW_LIST_FORM_SCALED_CORNERS,
	// Distorted sprite: points[0..3] are vertices A, B, C and D (§7.6, p. 124).
	DRAW_LIST_FORM_DISTORTED,
	DRAW_LIST_FORM_COUNT
} draw_list_form_t;

// A sprite: a character placed in VDP1 VRAM (sprite_vram_alloc, #121), drawn in one form.
typedef struct draw_list_sprite {
	draw_list_form_t form;
	// DRAW_LIST_FORM_SCALED_ZOOM only; VDP1_CMDT_ZOOM_POINT_NONE is not a zoom point.
	vdp1_cmdt_zoom_point_t zoom_point;
	int16_vec2_t points[4];
	// The character: its VDP1 VRAM address and its size in dots.
	vdp1_vram_t char_base;
	uint16_t width;
	uint16_t height;
	vdp1_cmdt_char_flip_t flip;
	// Everything CMDPMOD holds: colour mode, colour calculation, transparent pixel, end codes, mesh, MSB
	// on, pre-clipping, user clipping. High-speed shrink is not offered until an emulator can judge it
	// (#133).
	vdp1_cmdt_draw_mode_t draw_mode;
	// The colour bank in colour modes 0, 2, 3 and 4, its low 4, 6, 7 or 8 bits 0, where the dot goes;
	// ignored in modes 1 and 5.
	uint16_t color_bank;
	// The lookup table's VDP1 VRAM address in colour mode 1 (sprite_vram_alloc, SPRITE_VRAM_LUT).
	vdp1_vram_t lut_base;
	// The Gouraud table's VDP1 VRAM address when the colour calculation is Gouraud (4, 6 or 7).
	vdp1_vram_t gouraud_base;
} draw_list_sprite_t;

// A shape: no character.
typedef enum draw_list_shape_kind {
	// points[0..3] are vertices A, B, C and D (§7.7, p. 126; §7.8, p. 128).
	DRAW_LIST_SHAPE_POLYGON,
	DRAW_LIST_SHAPE_POLYLINE,
	// points[0] and points[1] are the two ends (§7.9, p. 130).
	DRAW_LIST_SHAPE_LINE,
	DRAW_LIST_SHAPE_KIND_COUNT
} draw_list_shape_kind_t;

typedef struct draw_list_shape {
	draw_list_shape_kind_t kind;
	int16_vec2_t points[4];
	// CMDCOLR: an RGB1555 word (MSB set) or a colour bank code (MSB clear) (Table 6.3, p. 98).
	uint16_t color;
	// The colour mode is 0 for a shape (§6.3, Colour Mode, p. 89).
	vdp1_cmdt_draw_mode_t draw_mode;
	vdp1_vram_t gouraud_base;
} draw_list_shape_t;

// Cuts the list's tables in work RAM for the command table region vdp1_vram_partitions_set left (Janus
// calls it at start with vdp1/vram.h's defaults): table 0 and the region after it. Again after a new
// vdp1_vram_partitions_set; what was added before is dropped.
void draw_list_init(void);

// How many tables the list can hold, the preamble and the end among them.
uint16_t draw_list_capacity_get(void);

// Opens a frame's list: the preamble from coords, or with coords NULL from the display mode in force
// (vdp2_tvmd_display_res_get): system clip and user clip the whole display, local coordinates (0, 0).
// Waits for the previous list's transfer to VDP1 VRAM to end (vdp1_sync_put_wait) before writing over it.
void draw_list_begin(const vdp1_env_coords_t *coords);

// Adds one table. The VDP1 draws the list in order, each table over what the ones before it drew (§3.2,
// p. 29), so the list is sorted by depth: a larger depth is farther, drawn earlier and under a nearer one;
// equal depths keep the order they were added in.
void draw_list_sprite_add(const draw_list_sprite_t *sprite, uint16_t depth);
void draw_list_shape_add(const draw_list_shape_t *shape, uint16_t depth);

// Tables in the list now, the preamble included.
uint16_t draw_list_count_get(void);

// Sorts, closes the list with the end and puts it at table 0, where the VDP1 starts reading every frame
// (§5.4, p. 66), with vdp1_sync_cmdt_put and vdp1_sync_render. The program then calls vdp1_sync and
// vdp1_sync_wait as it always does.
void draw_list_submit(void);

__END_DECLS

#endif /* !_LAYER2D_DRAW_LIST_H_ */
