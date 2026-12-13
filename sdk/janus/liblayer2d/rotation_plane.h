/**
 *    Name:         rotation_plane.h
 *    Description:  Rotation planes (#124): RBG0 and RBG1 as a game has them, a tile set and a map for each rotation
 *                  parameter (or a picture, RBG0's bit map), placed by the layer in VDP2 VRAM and colour RAM, their
 *                  registers written, and turned and scaled: the layer takes the angles, the scale, the centre, the
 *                  view point and the shift and writes the rotation parameter table in the formats the VDP2 manual
 *                  gives; or a floor in perspective, a coefficient a line from a camera height and a horizon. What
 *                  a screen can't take stops with an assert naming it.
 *    Version:      0.2.0
 *    Created:      24-11-2026
 *    Modified:     12-12-2026 (#720: tables_at_end, the normal screens' plane sizes kept)
 *    Author:       Sebastian Toyos
 *
 *    The facts are from the VDP2 User's Manual (ST-058-R2), chapter 6 (pp. 143-170) and section 4.10 (pp. 114-116);
 *    each names its page, table or figure. RBG0 turned 30 degrees about the screen's centre:
 *
 *        static const rotation_plane_t plane = {
 *            .screen = ROTATION_SCREEN_RBG0, .colours = PLANE_BANKS_COLOURS_16, .tiles = tiles, .tile_count = 8,
 *            .image = { { .map = map, .map_width = 64, .map_height = 64, .over = ROTATION_OVER_REPEAT } },
 *            .palettes = pal, .palette_count = 1, .priority = 3, .mode = ROTATION_MODE_A
 *        };
 *        rotation_layer_t layer;
 *        rotation_layer_set(&layer, &plane, 1, &ROTATION_LAYER_CONFIG_DEFAULT);
 *        const rotation_view_t view = {
 *            .angle_z = DEG2ANGLE(30), .scale_x = FIX16(1), .scale_y = FIX16(1),
 *            .centre_x = 160, .centre_y = 112, .view_x = 160, .view_y = 112
 *        };
 *        rotation_view_set(&layer, ROTATION_PARAM_A, &view);
 *        vdp2_sync();
 *
 *    The rotation (6.1, pp. 144-147). The screen dot (H, V) of a line is the point S = (Xst + dXst V + dX H,
 *    Yst + dYst V + dY H, Zst); the layer writes Xst = Yst = Zst = 0, dXst = 0, dYst = 1, dX = 1, dY = 0, so S = (H,
 *    V, 0), the screen's dots. The plane point it shows is
 *        X = kx (A (Sx - Px) + B (Sy - Py) + C (Sz - Pz)) + A (Px - Cx) + B (Py - Cy) + C (Pz - Cz) + Cx + Mx
 *        Y = ky (D (Sx - Px) + E (Sy - Py) + F (Sz - Pz)) + D (Px - Cx) + E (Py - Cy) + F (Pz - Cz) + Cy + My
 *    (the manual's Xsp, dX, Xp written out), with rows A B C and D E F of R = Rz(angle_z) Ry(angle_y) Rx(angle_x),
 *        Rx(a) = [1 0 0; 0 cos a -sin a; 0 sin a cos a], Ry(b) = [cos b 0 sin b; 0 1 0; -sin b 0 cos b],
 *        Rz(c) = [cos c -sin c 0; sin c cos c 0; 0 0 1],
 *    each angle taken in gamemath's sine table's steps (fix16_trig.c: 1024 a turn, the angle_t's top 10 bits).
 *    So kx = ky = 1 with P = C turns the screen about C into the plane: the picture turns the other way. The scale
 *    is plane dots a screen dot about P (2 shows the plane at half its size), the shift (Mx, My) moves the plane
 *    point under C. The table's fields keep the bits Figure 6.2 gives (pp. 153-155): the matrix in steps of 2^-10,
 *    the scale in steps of 2^-16, the shift in 2^-10, the view point and the centre in whole dots.
 *
 *    The floor (rotation_floor_set): an eye at height h over the plane, looking along the plane at the heading
 *    yaw, the screen at focal dots from it with the horizon on line horizon and the eye's column on centre_x.
 *    The layer writes the view angle_x = -90 degrees, angle_z = yaw, P = C = (centre_x, horizon, -focal) and the
 *    shift that puts the plane point (x, y) under the eye, and a coefficient a line used as kx and ky (coefficient
 *    data mode 0, p. 168): k = h / (V - horizon) below the horizon, so line V shows
 *        X = x + k (cos yaw (H - centre_x) - sin yaw focal),  Y = y + k (sin yaw (H - centre_x) + cos yaw focal),
 *    the floor point at depth k focal; the lines on and above the horizon get the coefficient's MSB at 1: with
 *    rotation parameter mode 2 they show parameter B's image (the sky), otherwise they are transparent (Table
 *    6.4, p. 167).
 *
 *    Where the layer puts things, so a program (and sdk/tests/rotation/rotation_rules.py, which works it out apart)
 *    can tell:
 *    - Banks (RAMCTL RDBSxx, p. 149): RBG0's pattern names in config->rbg0_pn_bank, its characters or its bit map
 *      in config->rbg0_cg_bank (a bit map larger than a bank takes the banks after it). With RBG1 on, VRAM-B0 holds
 *      RBG1's characters and VRAM-B1 its pattern names (BGON R1ON, p. 49), and RBG0 must keep to VRAM-A.
 *    - In a bank, from its start: the pattern name pages of parameter A's map, then B's (each a page aligned on its
 *      size, Table 4.4, p. 64), or the tile set; a bit map alone from its first bank's start (its boundary is
 *      20000H, Table 4.11, p. 97).
 *    - The tables in config->table_bank, after the layer's data there: the parameter tables at the next multiple
 *      of 100H, A there and B 80H after it (Figure 6.4, p. 156); then a coefficient table for each parameter at
 *      the next multiples of 1000H, one 2-word coefficient a display line. With config->tables_at_end, the same
 *      three at the bank's end instead, under its reserved bytes: B's coefficient table ending at the last
 *      multiple of 1000H there, A's before it, the parameter tables 100H before A's (ROTATION_TABLES_END_BYTES
 *      from that multiple), so another layer can fill the bank from its start (#720).
 *    - A map is map_width x map_height tiles, each side one, two or four pages (PLANE_PAGE_CELLS 8x8 tiles or
 *      PLANE_PAGE_TILES_BIG 16x16 ones a page); a plane is one page (PLSZ RxPLSZ 0), so the display area is the 4
 *      x 4 planes A to P, 2048 x 2048 dots (Table 4.13, p. 114), and plane (i, j) shows map page (i mod the map's
 *      pages across, j mod its pages down): the map repeats over the area.
 *    - Colour RAM: from config->cram_first, RBG0's palettes then RBG1's, each from a PLANE_CRAM_BLOCK boundary, the
 *      screen's colour RAM address offset pointing there (CRAOFA/CRAOFB, p. 217); palette i at entry i * colours.
 *      An entry is two bytes in colour RAM modes 0 and 1, four in mode 2 (Figure 3.10, p. 44; #309).
 *    - Pattern names: one word in supplement mode 0 when the plane's maps and screen-over cells allow it
 *      (pattern_name.h), else two; both parameters' maps of a screen are named alike.
 */

#ifndef _LAYER2D_ROTATION_PLANE_H_
#define _LAYER2D_ROTATION_PLANE_H_

#include <stdbool.h>
#include <stdint.h>

#include <sys/cdefs.h>

#include <gamemath/angle.h>
#include <gamemath/fix16.h>
#include <vdp2/scrn.h>
#include <vdp2/vram.h>

#include "plane_banks.h"
#include "scroll_plane.h"

__BEGIN_DECLS

// RBG0 and RBG1.
#define ROTATION_SCREENS	2
// Rotation parameters A and B.
#define ROTATION_PARAMS		2
// One parameter table is 60H bytes (Figure 6.3, p. 156); B's starts 80H after A's (Figure 6.4, p. 156).
#define ROTATION_TABLE_BYTES	0x60
#define ROTATION_TABLE_B	0x80
// The area the layer gives the two tables, and the alignment it starts on.
#define ROTATION_TABLES_BYTES	0x100
// A coefficient table's room and alignment: 1024 2-word coefficients, so the 10 low bits of the integer part of
// the address the VDP2 reads (6.4, p. 163) start at 0 at the table's first entry.
#define ROTATION_COEF_BYTES	0x1000
// The room config->tables_at_end takes at a bank's end, in whole coefficient tables: the parameter tables'
// ROTATION_TABLES_BYTES and the two coefficient tables (#720).
#define ROTATION_TABLES_END_BYTES	(3 * ROTATION_COEF_BYTES)
// The planes a rotation screen's display area has: A to P, 4 x 4 (map registers MPABRA to MPOPRB, p. 89).
#define ROTATION_PLANES_SIDE	4
// A 2-word coefficient (Figure 6.7, p. 165): the MSB, the 7-bit line colour screen data in bits 30-24.
#define ROTATION_COEF_MSB	0x80000000UL
#define ROTATION_COEF_LC_SHIFT	24
#define ROTATION_COEF_LC_MASK	0x7FU

// The rotation screens. Janus's vdp2_scrn_t has no RBG1 (vdp2/scrn_shared.h), so the layer names them.
typedef enum rotation_screen {
	ROTATION_SCREEN_RBG0,
	ROTATION_SCREEN_RBG1
} rotation_screen_t;

typedef enum rotation_param {
	ROTATION_PARAM_A,
	ROTATION_PARAM_B
} rotation_param_t;

// The rotation parameter mode (RPMD, p. 162): which parameter makes RBG0's image.
typedef enum rotation_mode {
	// Parameter A.
	ROTATION_MODE_A = 0,
	// Parameter B.
	ROTATION_MODE_B = 1,
	// A, and B where A's coefficient has its MSB at 1 (Figure 6.5, p. 161).
	ROTATION_MODE_COEFFICIENT = 2,
	// A, and B where the rotation parameter window is (window.h, WINDOW_SCREEN_ROTATION).
	ROTATION_MODE_WINDOW = 3
} rotation_mode_t;

// The screen-over process, outside the display area (PLSZ RxOVR, p. 81; section 4.10, p. 115).
typedef enum rotation_over {
	// The display area repeats.
	ROTATION_OVER_REPEAT = 0,
	// The character pattern of over_cell repeats (cell format only).
	ROTATION_OVER_PATTERN = 1,
	// Transparent.
	ROTATION_OVER_CLEAR = 2,
	// The display area is 0 <= X < 512, 0 <= Y < 512, whatever the plane size; transparent outside.
	ROTATION_OVER_CLEAR_512 = 3
} rotation_over_t;

// What one rotation parameter shows.
typedef struct rotation_image {
	// map_width x map_height entries, row by row (scroll_plane.h's plane_cell_t); each side one, two or four
	// pages of tiles. NULL for a bit map.
	const plane_cell_t *map;
	uint16_t map_width;
	uint16_t map_height;
	rotation_over_t over;
	// ROTATION_OVER_PATTERN's tile and palette (its flags are the flips; the special bits can't be named in the
	// one-word over pattern name, p. 115).
	plane_cell_t over_cell;
} rotation_image_t;

typedef struct rotation_plane {
	rotation_screen_t screen;
	plane_banks_colours_t colours;
	// A bit map (RBG0 only here): picture instead of tiles and maps.
	bool bitmap;

	// Cells: the tiles as the VDP2 reads them (scroll_plane.h's plane_t), at most a bank of bytes.
	const void *tiles;
	uint16_t tile_count;
	bool big;
	// RBG0: image[ROTATION_PARAM_A] in modes A, COEFFICIENT and WINDOW, image[ROTATION_PARAM_B] in modes B,
	// COEFFICIENT and WINDOW. RBG1 is always parameter B (p. 151): image[ROTATION_PARAM_B]. A bit map's images
	// carry only their screen-over.
	rotation_image_t image[ROTATION_PARAMS];

	// Bit map: the picture's dots row by row, put at the top left of a 512 x 256 or 512 x 512 bit map (R0BMSZ,
	// CHCTLB p. 61), the rest at 0. NULL: left at 0 for the program (rotation_vram_get).
	const void *picture;
	uint16_t picture_width;
	uint16_t picture_height;

	// As plane_t's: palette_count palettes of 16, 256 or 2048 colours (a bit map has one), none for RGB; RGB555 words
	// in colour RAM modes 0 and 1 (palettes), 32-bit colours in mode 2 (palettes32, Figure 3.9, p. 44; #309), where
	// 2048 colours are 1024 (Table 4.1's note, p. 53) and the layer refuses them. The other one is NULL.
	const uint16_t *palettes;
	const uint32_t *palettes32;
	uint8_t palette_count;

	// 1 (lowest) to 7 (PRIR, PRINA, p. 225).
	uint8_t priority;
	// The transparent code drawn as a colour (BGON R0TPON, N0TPON for RBG1, p. 49).
	bool opaque;
	// RBG0's rotation parameter mode; with RBG1 on, RBG0 is parameter A (ROTATION_MODE_A).
	rotation_mode_t mode;
} rotation_plane_t;

typedef struct rotation_layer_config {
	// The colour RAM entries the layer gives the palettes, as plane_layer_config_t's.
	uint16_t cram_first;
	uint16_t cram_count;
	// RBG0's banks (vdp2_vram_bank_t): its pattern names, and its characters or its bit map's first bank.
	uint8_t rbg0_pn_bank;
	uint8_t rbg0_cg_bank;
	// The bank of the parameter and coefficient tables.
	//? The manual names no bank for the parameter table, and says a coefficient table read a line needs none of
	//? RAMCTL's (p. 149: the coefficient table RAM need not be set when the dots don't need coefficient data);
	//? neither read is in the cycle pattern codes (Table 3.5, p. 40). Any bank is
	//? taken as good; the console can say.
	uint8_t table_bank;
	// The tables at table_bank's end, under its reserved bytes, rather than after the layer's data (#720): a bank
	// another layer (scroll_plane.h's) fills from its start keeps ROTATION_TABLES_END_BYTES more reserved for them.
	bool tables_at_end;
	// Bytes at the end of each bank the layer's data and tables don't take (dbgio's, the back screen table).
	uint32_t reserved[PLANE_BANKS_BANKS];
} rotation_layer_config_t;

// RBG0's pattern names in VRAM-A0, its characters in VRAM-A1, the tables in VRAM-B0; colour RAM from entry 0, all
// of mode 1; the top 16 KB of VRAM-B1 kept for dbgio and the back screen table (PLANE_LAYER_CONFIG_DEFAULT's).
extern const rotation_layer_config_t ROTATION_LAYER_CONFIG_DEFAULT;

// What the layer keeps of a rotation screen.
typedef struct rotation_state {
	const rotation_plane_t *plane;
	// VRAM addresses: each parameter's first pattern name page, the characters or the bit map.
	uint32_t pn_vram[ROTATION_PARAMS];
	uint32_t cg_vram;
	uint16_t cram_region;
	bool two_words;
	uint16_t tile_chars;
	uint16_t first_char;
} rotation_state_t;

typedef struct rotation_layer {
	rotation_state_t rbg[ROTATION_SCREENS];
	// The parameter tables (A's; B's is ROTATION_TABLE_B after) and each parameter's coefficient table.
	uint32_t table_vram;
	uint32_t coef_vram[ROTATION_PARAMS];
	uint16_t width;
	uint16_t height;
} rotation_layer_t;

// A turned and scaled view (the formula above).
typedef struct rotation_view {
	angle_t angle_x;
	angle_t angle_y;
	angle_t angle_z;
	// kx, ky: plane dots a screen dot, -128 < k < 128 (Figure 6.2, p. 154).
	fix16_t scale_x;
	fix16_t scale_y;
	// C and P, in screen dots: -8192 to 8191 (13 bits and the sign, Figure 6.2).
	int16_t centre_x;
	int16_t centre_y;
	int16_t centre_z;
	int16_t view_x;
	int16_t view_y;
	int16_t view_z;
	// Mx, My: -8192 < M < 8192 (Figure 6.2).
	fix16_t shift_x;
	fix16_t shift_y;
} rotation_view_t;

// A floor in perspective (the formula above).
typedef struct rotation_floor {
	angle_t yaw;
	// The eye's height over the plane, in plane dots: 0 < height < 128, so a coefficient keeps to 7 integer bits
	// (Figure 6.7, p. 165) on the first line below the horizon.
	fix16_t height;
	// The horizon's display line, and the eye's distance from the screen and column, in screen dots.
	int16_t horizon;
	int16_t focal;
	int16_t centre_x;
	// The plane point under the eye.
	fix16_t x;
	fix16_t y;
	// NULL, or a 7-bit line colour screen data a display line (Figure 6.7), written into each line's coefficient;
	// whether the VDP2 uses it is RxKLCE's (KTCTL, p. 168): line_colours_used.
	const uint8_t *line_colours;
	bool line_colours_used;
} rotation_floor_t;

// Places the screens, writes their tiles, maps (pattern names), pictures and palettes into VRAM and colour RAM (the
// CPU writes them now), and puts in Janus's VDP2 register shadow their formats, banks (RAMCTL's RDBS), maps, plane
// sizes, screen-over processes and patterns, colour RAM offsets, priorities, the rotation parameter mode and table
// address, and the display of RBG0 and RBG1 (with RBG1 on, NBG0 to NBG3 off; screens not among planes off). The
// registers reach the VDP2 at the next vdp2_sync. Each parameter's table is left at zero until a view or a floor is
// set. A plane a screen can't take stops with an assert naming it. While dbgio is started with its default
// parameters, so do RBG1, with which NBG3 can't be displayed, and RBG0's data in VRAM-B1, where dbgio's reads are
// (#345). The layer keeps pointers to the planes.
extern void rotation_layer_set(rotation_layer_t *layer, const rotation_plane_t *planes, uint8_t count,
    const rotation_layer_config_t *config);

// Writes the parameter's table for a view (the CPU writes VRAM now) and turns its coefficient table off (KTCTL
// RxKTE, p. 168).
extern void rotation_view_set(rotation_layer_t *layer, rotation_param_t param, const rotation_view_t *view);

// Writes the parameter's table and its coefficient table for a floor (the CPU writes VRAM now) and turns its
// coefficient table on: one 2-word coefficient a display line, used as kx and ky (KTCTL, KTAOF, pp. 168-170).
extern void rotation_floor_set(rotation_layer_t *layer, rotation_param_t param, const rotation_floor_t *floor);

// Which of Xst, Yst and KAst each display line of the parameter reads again (RPRCTL, p. 157: RxXSTRE, RxYSTRE,
// RxKASTRE); the layer leaves them off. With one on, a table changed between lines (rotation_start_set from an
// interrupt) moves the lines below the change; the lines below a read add their increments from it.
//? The manual gives RPRCTL as a setting held until rewritten (cleared at power on or reset only, p. 157); Mednafen
//? clears it after each line's read. The layer writes it once and leaves it (docs/decisions.md, #131).
extern void rotation_reread_set(rotation_param_t param, bool xst, bool yst, bool kast);

// Writes the parameter's screen start (Xst, Yst: 0 for a view or a floor, rotation_plane.h's formula) into its
// table now, the CPU's write: from an interrupt between lines, for the lines that read it again.
extern void rotation_start_set(const rotation_layer_t *layer, rotation_param_t param, fix16_t xst, fix16_t yst);

// The VDP2 address of the screen's characters, or of its bit map's top-left dot (a row is 512 dots).
extern vdp2_vram_t rotation_vram_get(const rotation_layer_t *layer, rotation_screen_t screen);

// #388: adds the VDP2 VRAM the layer's pieces take to vdp2/usage.h's ranges, with the layer as their owner, in
// place of what it added before: each screen's characters or bit map, its pattern name tables and the rotation
// parameter and coefficient tables. Called after rotation_layer_set. Its colour RAM is counted without it (the
// palettes' claim). false when vdp2/usage.h kept no room for a piece.
extern bool rotation_layer_usage_add(const rotation_layer_t *layer);

__END_DECLS

#endif /* !_LAYER2D_ROTATION_PLANE_H_ */
