/**
 *    Name:         rotation_plane.h
 *    Description:  Rotation planes (#124): RBG0 and RBG1 as a game has them, a tile set and a map for each rotation
 *                  parameter (or a picture, RBG0's bit map), placed by the layer in VDP2 VRAM and colour RAM, their
 *                  registers written, and turned and scaled: the layer takes the angles, the scale, the centre, the
 *                  view point and the shift and writes the rotation parameter table in the formats the VDP2 manual
 *                  gives; a floor in perspective, a coefficient a line from a camera height and a horizon; or a
 *                  floor and a ceiling as a camera's matrix and position see them (#1108). What a screen can't take
 *                  stops with an assert naming it.
 *    Version:      0.4.0
 *    Created:      24-11-2026
 *    Modified:     29-12-2026 (0.4.0: tables_thrice, for registers that go with a list, #1189);
 *                  28-12-2026 (0.3.0: rotation_camera_set, planes of 2 and 4 pages, tables put for the next
 *                  vdp2_sync, #1108);
 *                  22-12-2026 (0.2.3: rotation_over_set, #857);
 *                  18-12-2026 (0.2.2: an example for every function, #44);
 *                  13-12-2026 (0.2.1: a doc comment for every public name, #44);
 *                  12-12-2026 (#720: tables_at_end, the normal screens' plane sizes kept)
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
 *    The camera (rotation_camera_set, #1108): the eye and its axes as libmic3d's camera has them, the screen's
 *    focal distance and centre, and a level plane, y = height. The rows of the matrix are the view axes
 *    (gamemath's fix16_mat43_lookat), and libmic3d projects with a point in front of the eye at a negative view z
 *    and view x growing to the left (render.c's perspective), so on the screen
 *        right = -row 0,  down = row 1,  forward = -row 2,
 *    and the dot (H, V) looks along (H - centre_x) right + (V - centre_y) down + focal forward. With no roll (right
 *    level, right.y = 0) that ray's fall is the same all along a line, d(V) = (V - centre_y) down.y + focal
 *    forward.y, and it meets the plane at t(V) = (height - eye.y) / d(V) of it: one coefficient a line, exact. The
 *    map's dot (u, v) at the world point (x, z) is u = (x - origin_x) dots, v = (z - origin_z) dots (each with its
 *    own flip), so
 *        X = t(V) dots (right.x (H - centre_x) + down.x (V - centre_y) + forward.x focal) + (eye.x - origin_x) dots
 *    and Y the same with the z components. The layer writes P = C = (centre_x, centre_y, -focal), the matrix's rows
 *    A B C = 4 (right.x, down.x, forward.x) and D E F = 4 (right.z, down.z, forward.z) in the table's steps of
 *    2^-10, rounded to the nearest (the 4 gives the elements two bits more of angle; a rotation's are within
 *    1, the field takes 8), and t(V) dots / 4 as the line's coefficient, used as kx and ky. A line whose ray never
 *    meets the plane, or meets it past the coefficient's 7 integer bits (512 map dots a screen dot here), gets the
 *    coefficient's MSB: with rotation parameter mode 2 it shows parameter B's image where A's has it, and B's own
 *    MSB leaves it transparent. So a floor in A and a ceiling in B make a room, whatever the pitch, and each parameter
 *    has its own surface.
 *
 *    A program that moves the camera each frame and draws with the VDP1 wants the tables of the same frame as the
 *    VDP1's picture: rotation_layer_config_t's tables_twice gives two sets, the writes go to the one the VDP2
 *    isn't reading, and rotation_tables_put puts its address in the register shadow (RPTA, p. 158) for the next
 *    vdp2_sync, which with vdp1_sync_change_set(VDP1_SYNC_CHANGE_COMMIT) is the V blank that shows the VDP1's frame.
 *    With draw_list.h's frames' region in the automatic interval (#1182) the registers go one V blank after the one
 *    vdp2_sync_wait() returns at, and the set before is read for that field: tables_thrice gives three sets (#1189).
 *
 *    Where the layer puts things, so a program (and sdk/tests/rotation/rotation_rules.py, which works it out apart)
 *    can tell:
 *    - Banks (RAMCTL RDBSxx, p. 149): RBG0's pattern names in config->rbg0_pn_bank, its characters or its bit map
 *      in config->rbg0_cg_bank (a bit map larger than a bank takes the banks after it). With RBG1 on, VRAM-B0 holds
 *      RBG1's characters and VRAM-B1 its pattern names (BGON R1ON, p. 49), and RBG0 must keep to VRAM-A.
 *    - In a bank, from its start: the pattern name pages of parameter A's map, then B's (each plane's pages one
 *      after another, the plane aligned on its size, Table 4.8, p. 83), or the tile set; a bit map alone from its
 *      first bank's start (its boundary is 20000H, Table 4.11, p. 97).
 *    - The tables in config->table_bank, after the layer's data there: the parameter tables at the next multiple
 *      of 100H, A there and B 80H after it (Figure 6.4, p. 156); then a coefficient table for each parameter at
 *      the next multiples of 1000H, one 2-word coefficient a display line. With config->tables_at_end, the same
 *      three at the bank's end instead, under its reserved bytes: B's coefficient table ending at the last
 *      multiple of 1000H there, A's before it, the parameter tables 100H before A's (ROTATION_TABLES_END_BYTES
 *      from that multiple), so another layer can fill the bank from its start (#720). With config->tables_twice the
 *      parameter tables are both sets' (the second's 100H after the first's), then the coefficient tables, the
 *      first set's A and B and the second's (ROTATION_TABLES_TWICE_END_BYTES at the bank's end). With
 *      config->tables_thrice, the same with three sets (ROTATION_TABLES_THRICE_END_BYTES).
 *    - A map is map_width x map_height tiles (PLANE_PAGE_CELLS 8x8 tiles or PLANE_PAGE_TILES_BIG 16x16 ones a
 *      page, a page 512 x 512 dots). A plane is 1, 2 (2 across) or 4 pages (2 x 2), the image's plane_pages (PLSZ
 *      RxPLSZ, p. 80; pages in Figure 4.13's order, p. 79). Each side of the map is one, two or four planes, or
 *      three where the plane's side is two pages. The display area is the 4 x 4 planes A to P (Table 4.13, p.
 *      114): 2048 dots a side with planes of one page, 4096 with two. Plane (i, j) shows map plane (i mod the
 *      map's planes across, j mod its planes down): the map repeats over the area (with three planes the area's
 *      fourth repeats the first, so the map isn't periodic past the area).
 *    - Colour RAM: from config->cram_first, RBG0's palettes then RBG1's, each from a PLANE_CRAM_BLOCK boundary, the
 *      screen's colour RAM address offset pointing there (CRAOFA/CRAOFB, p. 217); palette i at entry i * colours.
 *      An entry is two bytes in colour RAM modes 0 and 1, four in mode 2 (Figure 3.10, p. 44; #309).
 *    - Pattern names: one word in supplement mode 0 when the plane's maps and screen-over cells allow it
 *      (pattern_name.h), else two; both parameters' maps of a screen are named alike.
 */

/**
 * @file
 * @brief Rotation planes (#124): RBG0 and RBG1 as a game has them, a tile set and a map for each rotation parameter (or
 * a picture, RBG0's bit map), placed by the layer in VDP2 VRAM and colour RAM, their registers written, and turned and
 * scaled: the layer takes the angles, the scale, the centre, the view point and the shift and writes the rotation
 * parameter table in the formats the VDP2 manual gives; or a floor in perspective, a coefficient a line from a camera
 * height and a horizon. What a screen can't take stops with an assert naming it.
 */

#ifndef _LAYER2D_ROTATION_PLANE_H_
#define _LAYER2D_ROTATION_PLANE_H_

#include <stdbool.h>
#include <stdint.h>

#include <sys/cdefs.h>

#include <gamemath/angle.h>
#include <gamemath/fix16.h>
#include <gamemath/fix16/fix16_mat33.h>
#include <gamemath/fix16/fix16_vec3.h>
#include <vdp2/scrn.h>
#include <vdp2/vram.h>

#include "plane_banks.h"
#include "scroll_plane.h"

__BEGIN_DECLS

/// RBG0 and RBG1.
#define ROTATION_SCREENS	2
/// Rotation parameters A and B.
#define ROTATION_PARAMS		2
/// One parameter table is 60H bytes (Figure 6.3, p. 156); B's starts 80H after A's (Figure 6.4, p. 156).
#define ROTATION_TABLE_BYTES	0x60
/** The byte offset from parameter A's table to parameter B's table in VRAM: 80H bytes, as Figure 6.4 (p. 156) shows. */
#define ROTATION_TABLE_B	0x80
/// The area the layer gives the two tables, and the alignment it starts on.
#define ROTATION_TABLES_BYTES	0x100
/// A coefficient table's room and alignment: 1024 2-word coefficients, so the 10 low bits of the integer part of
/// the address the VDP2 reads (6.4, p. 163) start at 0 at the table's first entry.
#define ROTATION_COEF_BYTES	0x1000
/// The room config->tables_at_end takes at a bank's end, in whole coefficient tables: the parameter tables'
/// ROTATION_TABLES_BYTES and the two coefficient tables (#720).
#define ROTATION_TABLES_END_BYTES	(3 * ROTATION_COEF_BYTES)
/// The same with config->tables_twice, two sets (#1108).
#define ROTATION_TABLES_TWICE_END_BYTES	(5 * ROTATION_COEF_BYTES)
/// The same with config->tables_thrice, three sets (#1189).
#define ROTATION_TABLES_THRICE_END_BYTES	(7 * ROTATION_COEF_BYTES)
/// The planes a rotation screen's display area has: A to P, 4 x 4 (map registers MPABRA to MPOPRB, p. 89).
#define ROTATION_PLANES_SIDE	4
/// A 2-word coefficient (Figure 6.7, p. 165): the MSB, the 7-bit line colour screen data in bits 30-24.
#define ROTATION_COEF_MSB	0x80000000UL
/**
 * The bit position of the 7-bit line colour screen data within a 2-word coefficient, at bits 30-24 (Figure 6.7, p.
 * 165).
 */
#define ROTATION_COEF_LC_SHIFT	24
/** The mask for the 7-bit line colour screen data field in a 2-word coefficient (0x7F, at bits 30-24). */
#define ROTATION_COEF_LC_MASK	0x7FU

/// The rotation screens. Janus's vdp2_scrn_t has no RBG1 (vdp2/scrn_shared.h), so the layer names them.
typedef enum rotation_screen {
	/** The first rotation screen; its rotation parameter mode selects which of A and B makes its image. */
	ROTATION_SCREEN_RBG0,
	/** The second rotation screen; it always shows parameter B (p. 151). */
	ROTATION_SCREEN_RBG1
} rotation_screen_t;

/** Names one of the two rotation parameters whose table the VDP2 reads for a rotation screen. */
typedef enum rotation_param {
	/** Parameter A: the first rotation parameter, whose table starts at the layer's table VRAM address. */
	ROTATION_PARAM_A,
	/** Parameter B: the second rotation parameter, whose table starts ROTATION_TABLE_B bytes after A's. */
	ROTATION_PARAM_B
} rotation_param_t;

/// The rotation parameter mode (RPMD, p. 162): which parameter makes RBG0's image.
typedef enum rotation_mode {
	/// Parameter A.
	ROTATION_MODE_A = 0,
	/// Parameter B.
	ROTATION_MODE_B = 1,
	/// A, and B where A's coefficient has its MSB at 1 (Figure 6.5, p. 161).
	ROTATION_MODE_COEFFICIENT = 2,
	/// A, and B where the rotation parameter window is (window.h, WINDOW_SCREEN_ROTATION).
	ROTATION_MODE_WINDOW = 3
} rotation_mode_t;

/// The screen-over process, outside the display area (PLSZ RxOVR, p. 81; section 4.10, p. 115).
typedef enum rotation_over {
	/// The display area repeats.
	ROTATION_OVER_REPEAT = 0,
	/// The character pattern of over_cell repeats (cell format only).
	ROTATION_OVER_PATTERN = 1,
	/// Transparent.
	ROTATION_OVER_CLEAR = 2,
	/// The display area is 0 <= X < 512, 0 <= Y < 512, whatever the plane size; transparent outside (4.10, p. 115).
	//? The register's description (p. 81) says 0 <= X <= 512, and the native follows it: whether the console shows
	//? the dot at 512 isn't measured.
	ROTATION_OVER_CLEAR_512 = 3
} rotation_over_t;

/// What one rotation parameter shows.
typedef struct rotation_image {
	/// map_width x map_height entries, row by row (scroll_plane.h's plane_cell_t); each side one, two or four
	/// pages of tiles. NULL for a bit map.
	const plane_cell_t *map;
	/** The map's width in tiles; the map holds map_width columns of plane_cell_t entries. */
	uint16_t map_width;
	/** The map's height in tiles; the map holds map_height rows of plane_cell_t entries. */
	uint16_t map_height;
	/** The screen-over process applied outside the display area (PLSZ RxOVR, p. 81; section 4.10, p. 115). */
	rotation_over_t over;
	/// ROTATION_OVER_PATTERN's tile and palette (its flags are the flips; the special bits can't be named in the
	/// one-word over pattern name, p. 115).
	plane_cell_t over_cell;
	/// The pages a plane of this map has: 1 (0 is 1), 2 (2 across x 1 down) or 4 (2 x 2) (PLSZ RxPLSZ, p. 80,
	/// #1108). With more than 1, the map's sides are whole planes. A bit map takes no planes: leave 0. With rotation
	/// parameter mode 2 or 3, give both images the same.
	/// //? RBPLSZ is parameter B's own in the manual (p. 80), but the native emulator takes parameter A's for both in
	/// //? those modes (after Yabause): what the console does isn't measured.
	uint8_t plane_pages;
} rotation_image_t;

/**
 * Describes one rotation screen's content: its tiles or bit map, maps, palettes, priority and rotation parameter mode.
 */
typedef struct rotation_plane {
	/** Which rotation screen this plane configures: RBG0 or RBG1. */
	rotation_screen_t screen;
	/** The colour RAM format: 16, 256 or 2048 colours, or RGB direct. */
	plane_banks_colours_t colours;
	/// A bit map (RBG0 only here): picture instead of tiles and maps.
	bool bitmap;

	/// Cells: the tiles as the VDP2 reads them (scroll_plane.h's plane_t), at most a bank of bytes.
	const void *tiles;
	/** The number of tile entries in the tiles array. */
	uint16_t tile_count;
	/** When true, each page holds PLANE_PAGE_TILES_BIG (16x16) tiles; when false, PLANE_PAGE_CELLS (8x8) tiles. */
	bool big;
	/// RBG0: image[ROTATION_PARAM_A] in modes A, COEFFICIENT and WINDOW, image[ROTATION_PARAM_B] in modes B,
	/// COEFFICIENT and WINDOW. RBG1 is always parameter B (p. 151): image[ROTATION_PARAM_B]. A bit map's images
	/// carry only their screen-over.
	rotation_image_t image[ROTATION_PARAMS];

	/// Bit map: the picture's dots row by row, put at the top left of a 512 x 256 or 512 x 512 bit map (R0BMSZ,
	/// CHCTLB p. 61), the rest at 0. NULL: left at 0 for the program (rotation_vram_get).
	const void *picture;
	/** The width in dots of the bit map picture placed at the top left of the 512-dot-wide bit map area. */
	uint16_t picture_width;
	/** The height in dots of the bit map picture placed at the top left of the bit map area. */
	uint16_t picture_height;

	/// As plane_t's: palette_count palettes of 16, 256 or 2048 colours (a bit map has one), none for RGB; RGB555
	/// words in colour RAM modes 0 and 1 (palettes), 32-bit colours in mode 2 (palettes32, Figure 3.9, p. 44;
	/// #309), where 2048 colours are 1024 (Table 4.1's note, p. 53) and the layer refuses them. The other one is
	/// NULL.
	const uint16_t *palettes;
	/**
	 * Pointer to 32-bit colour entries for colour RAM mode 2 (Figure 3.9, p. 44); NULL when the mode uses palettes
	 * instead.
	 */
	const uint32_t *palettes32;
	/** The number of palettes the layer writes into colour RAM; a bit map has one, RGB direct has none. */
	uint8_t palette_count;

	/// 1 (lowest) to 7 (PRIR, PRINA, p. 225).
	uint8_t priority;
	/// The transparent code drawn as a colour (BGON R0TPON, N0TPON for RBG1, p. 49).
	bool opaque;
	/// RBG0's rotation parameter mode; with RBG1 on, RBG0 is parameter A (ROTATION_MODE_A).
	rotation_mode_t mode;
} rotation_plane_t;

/**
 * Configures where the layer places its data in VRAM and colour RAM: bank assignments, table placement and reserved
 * bytes.
 */
typedef struct rotation_layer_config {
	/// The colour RAM entries the layer gives the palettes, as plane_layer_config_t's.
	uint16_t cram_first;
	/** The number of colour RAM entries the layer gives the palettes, starting at cram_first. */
	uint16_t cram_count;
	/// RBG0's banks (vdp2_vram_bank_t): its pattern names, and its characters or its bit map's first bank.
	uint8_t rbg0_pn_bank;
	/**
	 * The VRAM bank holding RBG0's character data or bit map; a bit map larger than one bank takes the banks after
	 * it.
	 */
	uint8_t rbg0_cg_bank;
	/// The bank of the parameter and coefficient tables.
	/// //? The manual names no bank for the parameter table, and says a coefficient table read a line needs none of
	/// //? RAMCTL's (p. 149: the coefficient table RAM need not be set when the dots don't need coefficient data);
	/// //? neither read is in the cycle pattern codes (Table 3.5, p. 40). Any bank is
	/// //? taken as good; the console can say.
	uint8_t table_bank;
	/// The tables at table_bank's end, under its reserved bytes, rather than after the layer's data (#720): a bank
	/// another layer (scroll_plane.h's) fills from its start keeps ROTATION_TABLES_END_BYTES more reserved for
	/// them.
	bool tables_at_end;
	/// Bytes at the end of each bank the layer's data and tables don't take (dbgio's, the back screen table).
	uint32_t reserved[PLANE_BANKS_BANKS];
	/// Two sets of parameter and coefficient tables (#1108): views, floors and cameras write the one the VDP2 isn't
	/// reading, and rotation_tables_put shows it with the next vdp2_sync. Without it they write the one set, at
	/// once, as before.
	bool tables_twice;
	/// Three sets instead (#1189), whatever tables_twice says: for a program whose registers go one V blank after the
	/// one vdp2_sync_wait() returns at (draw_list.h's frames' region in the automatic interval, #1182), where the set
	/// put before the last is read for that field.
	bool tables_thrice;
} rotation_layer_config_t;

/// RBG0's pattern names in VRAM-A0, its characters in VRAM-A1, the tables in VRAM-B0; colour RAM from entry 0, all
/// of mode 1; the top 16 KB of VRAM-B1 kept for dbgio and the back screen table (PLANE_LAYER_CONFIG_DEFAULT's).
extern const rotation_layer_config_t ROTATION_LAYER_CONFIG_DEFAULT;

/// What the layer keeps of a rotation screen.
typedef struct rotation_state {
	/** Pointer to the rotation_plane_t the layer was configured with for this screen. */
	const rotation_plane_t *plane;
	/// VRAM addresses: each parameter's first pattern name page, the characters or the bit map.
	uint32_t pn_vram[ROTATION_PARAMS];
	/** The VDP2 VRAM address of the screen's character data or bit map's top-left dot. */
	uint32_t cg_vram;
	/** The colour RAM address offset (CRAOFA/CRAOFB, p. 217) pointing to this screen's palettes. */
	uint16_t cram_region;
	/**
	 * True when the screen's pattern names are two words wide; in supplement mode 0 they are one word where the
	 * plane's maps and screen-over cells allow it (pattern_name.h), and two otherwise.
	 */
	bool two_words;
	/**
	 * A count of characters the layer keeps for the screen, as a uint16_t; the header gives no more of what it
	 * counts.
	 */
	uint16_t tile_chars;
	/** A value the layer keeps of a rotation screen; the header shows no more of it. */
	uint16_t first_char;
} rotation_state_t;

/**
 * What the layer keeps of the rotation screens it has set: each screen's state, the VRAM addresses of the parameter and
 * coefficient tables, and the display area's size.
 */
typedef struct rotation_layer {
	/** The state of each rotation screen, RBG0 and RBG1. */
	rotation_state_t rbg[ROTATION_SCREENS];
	/// The parameter tables (A's; B's is ROTATION_TABLE_B after) and each parameter's coefficient table.
	uint32_t table_vram;
	/** The VRAM address of each parameter's coefficient table. */
	uint32_t coef_vram[ROTATION_PARAMS];
	/** The display area's width in dots. */
	uint16_t width;
	/** The display area's height in dots. */
	uint16_t height;
	/// The set of tables the writes go to, 0 to sets - 1; always 0 with one set (#1108).
	uint8_t back_set;
	/// True with more sets than one: config's tables_twice or tables_thrice (#1108, #1189).
	bool tables_twice;
	/// The sets of tables: 1, 2 or 3.
	uint8_t sets;
} rotation_layer_t;

/// A turned and scaled view (the formula above).
typedef struct rotation_view {
	/** Rotation about the X axis, in gamemath angle steps (1024 a full turn). */
	angle_t angle_x;
	/** Rotation about the Y axis, in gamemath angle steps. */
	angle_t angle_y;
	/** Rotation about the Z axis, in gamemath angle steps. */
	angle_t angle_z;
	/// kx, ky: plane dots a screen dot, -128 < k < 128 (Figure 6.2, p. 154).
	fix16_t scale_x;
	/** Plane dots per screen dot on Y, -128 < k < 128 (Figure 6.2, p. 154). */
	fix16_t scale_y;
	/// C and P, in screen dots: -8192 to 8191 (13 bits and the sign, Figure 6.2).
	int16_t centre_x;
	/** The centre point C's Y coordinate in screen dots, -8192 to 8191 (13 bits and the sign, Figure 6.2). */
	int16_t centre_y;
	/** The centre point C's Z coordinate, -8192 to 8191. */
	int16_t centre_z;
	/** The view point P's X coordinate in screen dots, -8192 to 8191. */
	int16_t view_x;
	/** The view point P's Y coordinate in screen dots, -8192 to 8191. */
	int16_t view_y;
	/** The view point P's Z coordinate in screen dots, -8192 to 8191. */
	int16_t view_z;
	/// Mx, My: -8192 < M < 8192 (Figure 6.2).
	fix16_t shift_x;
	/** The Y shift My, -8192 < M < 8192 (Figure 6.2). */
	fix16_t shift_y;
} rotation_view_t;

/// A floor in perspective (the formula above).
typedef struct rotation_floor {
	/** The heading of the eye along the plane, in gamemath angle steps. */
	angle_t yaw;
	/// The eye's height over the plane, in plane dots: 0 < height < 128, so a coefficient keeps to 7 integer bits
	/// (Figure 6.7, p. 165) on the first line below the horizon.
	fix16_t height;
	/// The horizon's display line, and the eye's distance from the screen and column, in screen dots.
	int16_t horizon;
	/** The eye's distance from the screen in screen dots, with the horizon on line horizon. */
	int16_t focal;
	/** The eye's column on the screen, in screen dots. */
	int16_t centre_x;
	/// The plane point under the eye.
	fix16_t x;
	/** The plane point's Y coordinate under the eye, in plane dots. */
	fix16_t y;
	/// NULL, or a 7-bit line colour screen data a display line (Figure 6.7), written into each line's coefficient;
	/// whether the VDP2 uses it is RxKLCE's (KTCTL, p. 168): line_colours_used.
	const uint8_t *line_colours;
	/** Whether the VDP2 uses the line colour screen data from the coefficient table (KTCTL RxKLCE, p. 168). */
	bool line_colours_used;
} rotation_floor_t;

/// The eye of rotation_camera_set (#1108, the formula above).
typedef struct rotation_camera {
	/// The view matrix's rotation, rows the view axes as libmic3d's camera has them: &camera_matrix_get()->rotation
	/// after camera_lookat. Its row 0 must be level (no roll): its y within 1/256, which is taken as 0.
	const fix16_mat33_t *rotation;
	/// The eye in the world, camera_t's position. The surface's distance from it, in map dots, must be within
	/// 32767 either way.
	fix16_vec3_t position;
	/// The screen's focal distance in dots: math3d_view_distance_calc(screen width, field of view), libmic3d's own
	/// for the same field (twice it where libmic3d halves dots), 1 to 8191.
	fix16_t focal;
	/// The screen dot the view's axis goes through: libmic3d's local origin, half the width and half the height.
	int16_t centre_x;
	/** The screen line the view's axis goes through. */
	int16_t centre_y;
} rotation_camera_t;

/// A level plane of the world with a map on it (#1108): the floor or the ceiling.
typedef struct rotation_surface {
	/// The plane's world y.
	fix16_t height;
	/// Map dots a world unit, over 0.
	fix16_t dots;
	/// The world point of the map's dot (0, 0).
	fix16_t origin_x;
	/** The world z of the map's dot (0, 0). */
	fix16_t origin_z;
	/// The map's u grows with -x instead of +x.
	bool flip_x;
	/** The map's v grows with -z instead of +z. */
	bool flip_z;
} rotation_surface_t;

/// Places the screens, writes their tiles, maps (pattern names), pictures and palettes into VRAM and colour RAM (the
/// CPU writes them now), and puts in Janus's VDP2 register shadow their formats, banks (RAMCTL's RDBS), maps, plane
/// sizes, screen-over processes and patterns, colour RAM offsets, priorities, the rotation parameter mode and table
/// address, and the display of RBG0 and RBG1 (with RBG1 on, NBG0 to NBG3 off; screens not among planes off). The
/// registers reach the VDP2 at the next vdp2_sync. Each parameter's table is left at zero until a view or a floor is
/// set. A plane a screen can't take stops with an assert naming it. While dbgio is started with its default
/// parameters, so do RBG1, with which NBG3 can't be displayed, and RBG0's data in VRAM-B1, where dbgio's reads are
/// (#345). The layer keeps pointers to the planes.
///
/// @param layer The layer to set; zeroed and filled with the planes, their banks, tables and registers.
/// @param planes The planes to place, one per screen; NULL when count is 0.
/// @param count How many planes, at most ROTATION_SCREENS (RBG0 and RBG1).
/// @param config The layer's configuration: banks, table placement, colour RAM region and reserved bytes.
///
/// ### Example
/// @code{.c}
/// extern const uint8_t tiles[]; // the program's tiles
/// extern const uint16_t palette[16];
/// static const plane_cell_t map[64 * 64]; // a side is one, two or four pages: 64, 128 or 256 tiles of 8x8 dots
/// static const rotation_plane_t planes[] = {
/// 	{ .screen = ROTATION_SCREEN_RBG0, .colours = PLANE_BANKS_COLOURS_16,
/// 	  .tiles = tiles, .tile_count = 8, .priority = 3, .mode = ROTATION_MODE_A,
/// 	  .palettes = palette, .palette_count = 1,
/// 	  .image = { { .map = map, .map_width = 64, .map_height = 64, .over = ROTATION_OVER_REPEAT } } }
/// };
/// rotation_layer_t layer;
/// rotation_layer_set(&layer, planes, 1, &ROTATION_LAYER_CONFIG_DEFAULT);
/// @endcode
extern void rotation_layer_set(rotation_layer_t *layer, const rotation_plane_t *planes, uint8_t count,
    const rotation_layer_config_t *config);

/// Writes the parameter's table for a view (the CPU writes VRAM now) and turns its coefficient table off (KTCTL
/// RxKTE, p. 168).
///
/// @param layer The layer whose table to write.
/// @param param Which rotation parameter (A or B) to write the table for.
/// @param view The view's angles, scales, centre and shift to write into the table.
///
/// ### Example
/// @code{.c}
/// extern rotation_layer_t layer; // filled by rotation_layer_set
/// const rotation_view_t view = { .angle_z = DEG2ANGLE(30), .scale_x = FIX16(1.0), .scale_y = FIX16(1.0),
/// 	.centre_x = 160, .centre_y = 112, .view_x = 160, .view_y = 112 };
/// rotation_view_set(&layer, ROTATION_PARAM_A, &view);
/// @endcode
extern void rotation_view_set(rotation_layer_t *layer, rotation_param_t param, const rotation_view_t *view);

/// Writes the parameter's table and its coefficient table for a floor (the CPU writes VRAM now) and turns its
/// coefficient table on: one 2-word coefficient a display line, used as kx and ky (KTCTL, KTAOF, pp. 168-170).
/// A floor without line colours whose height and horizon are the ones of the parameter's last one writes only the
/// parameter's table: its coefficients are in VRAM since then, so a program doesn't write over them. After
/// rotation_layer_set every coefficient is written again.
///
/// @param layer The layer whose table and coefficient table to write.
/// @param param Which rotation parameter (A or B) to write for.
/// @param floor The floor's position, height, yaw, focal, horizon and optional line colours.
///
/// ### Example
/// @code{.c}
/// extern rotation_layer_t layer; // filled by rotation_layer_set
/// const rotation_floor_t floor = { .yaw = DEG2ANGLE(0), .height = FIX16(4.0), .horizon = 80, .focal = 200,
/// 	.centre_x = 160, .x = FIX16(0.0), .y = FIX16(0.0) };
/// rotation_floor_set(&layer, ROTATION_PARAM_A, &floor);
/// @endcode
extern void rotation_floor_set(rotation_layer_t *layer, rotation_param_t param, const rotation_floor_t *floor);

/// Writes the parameter's table and its coefficient table for a surface as a camera sees it (the formula above; the
/// CPU writes VRAM now) and turns its coefficient table on: one 2-word coefficient a display line, used as kx and ky
/// (KTCTL, KTAOF, pp. 168-170). Parameter A is the floor or whatever the program likes, B the other surface: a
/// floor and a ceiling in one RBG0 take both, with its mode ROTATION_MODE_COEFFICIENT. A call whose coefficients are
/// those already in the set (the same height over the surface, dots, pitch and focal) writes only the parameter
/// table. The registers it sets (KTCTL, KTAOF) go with the next commit.
///
/// The cost, a frame, on the native with 224 lines: a floor and a ceiling take 4,900 cycles (two parameter tables of
/// 24 words) while the camera only turns and moves level, and 56,500 (2 ms at 28.6 MHz) when it also moves up or
/// down or tilts, one division and one 32-bit write a display line each. Not measured on a console.
///
/// @param layer The layer whose tables to write.
/// @param param Which rotation parameter (A or B) to write for.
/// @param camera The eye.
/// @param surface The plane and its map.
///
/// ### Example
/// @code{.c}
/// #include <mic3d.h> // LIBRARIES mic3d
///
/// extern rotation_layer_t layer; // filled by rotation_layer_set
/// extern camera_t camera; // libmic3d's, after camera_lookat(&camera)
///
/// const rotation_camera_t eye = { .rotation = &camera_matrix_get()->rotation, .position = camera.position,
/// 	.focal = math3d_view_distance_calc(320, DEG2ANGLE(90.0)), .centre_x = 160, .centre_y = 112 };
/// const rotation_surface_t ground = { .height = FIX16(0.0), .dots = FIX16(16.0), .origin_x = FIX16(-96.0),
/// 	.origin_z = FIX16(-96.0) };
/// rotation_camera_set(&layer, ROTATION_PARAM_A, &eye, &ground);
/// @endcode
extern void rotation_camera_set(rotation_layer_t *layer, rotation_param_t param, const rotation_camera_t *camera,
    const rotation_surface_t *surface);

/// With config's tables_twice or tables_thrice (#1108, #1189): shows the set of tables written since the last put with the next vdp2_sync
/// (RPTA in the register shadow, p. 158) and takes the next one for the writes after. Call it once a frame, after
/// the frame's writes and before vdp2_sync, and write again only once that sync is committed (vdp2_sync_wait, or
/// vdp1_sync_wait with VDP1_SYNC_CHANGE_COMMIT): until then the set being read is the one now being written. Write
/// both parameters' tables of a frame before the put: a set keeps what was last written into it, as many frames ago as
/// there are sets. With the registers going with draw_list_show() (the file's top), use tables_thrice.
/// Before the first put the VDP2 reads the first set, all zero.
///
/// @param layer The layer to put the tables of; its config had tables_twice or tables_thrice.
///
/// ### Example
/// @code{.c}
/// extern rotation_layer_t layer;
/// // ... rotation_camera_set for A and B ...
/// rotation_tables_put(&layer);
/// vdp2_sync();
/// vdp2_sync_wait();
/// @endcode
extern void rotation_tables_put(rotation_layer_t *layer);

/// Which of Xst, Yst and KAst each display line of the parameter reads again (RPRCTL, p. 157: RxXSTRE, RxYSTRE,
/// RxKASTRE); the layer leaves them off. With one on, a table changed between lines (rotation_start_set from an
/// interrupt) moves the lines below the change; the lines below a read add their increments from it.
/// //? The manual gives RPRCTL as a setting held until rewritten (cleared at power on or reset only, p. 157); Mednafen
/// //? clears it after each line's read. The layer writes it once and leaves it (docs/decisions.md, #131).
///
/// @param param Which rotation parameter (A or B) to set the re-read flags for.
/// @param xst Whether the parameter re-reads Xst each display line.
/// @param yst Whether the parameter re-reads Yst each display line.
/// @param kast Whether the parameter re-reads KAst each display line.
///
/// ### Example
/// @code{.c}
/// rotation_reread_set(ROTATION_PARAM_A, true, true, false);
/// @endcode
extern void rotation_reread_set(rotation_param_t param, bool xst, bool yst, bool kast);

/// Changes the parameter's screen-over process after rotation_layer_set, which set the image's (PLSZ RxOVR, p. 81;
/// section 4.10, p. 115). It goes into Janus's register shadow, with the program's next commit. Not
/// ROTATION_OVER_PATTERN: its pattern name is the load's (rotation_image_t's over_cell).
///
/// @param param Which rotation parameter (A or B) to change.
/// @param over ROTATION_OVER_REPEAT, ROTATION_OVER_CLEAR or ROTATION_OVER_CLEAR_512.
///
/// ### Example
/// @code{.c}
/// // A map of one 512 x 512 page, alone on the screen: transparent past its sides.
/// rotation_over_set(ROTATION_PARAM_A, ROTATION_OVER_CLEAR_512);
/// vdp2_sync();
/// @endcode
extern void rotation_over_set(rotation_param_t param, rotation_over_t over);

/// Writes the parameter's screen start (Xst, Yst: 0 for a view or a floor, rotation_plane.h's formula) into its
/// table now, the CPU's write: from an interrupt between lines, for the lines that read it again.
///
/// @param layer The layer whose table to write into.
/// @param param Which rotation parameter (A or B) to write the start into.
/// @param xst The screen start X coordinate to write, in plane dots.
/// @param yst The screen start Y coordinate to write, in plane dots.
///
/// ### Example
/// @code{.c}
/// extern rotation_layer_t layer; // filled by rotation_layer_set
/// // from an interrupt, for the lines that read the start again
/// rotation_start_set(&layer, ROTATION_PARAM_A, FIX16(0.0), FIX16(1.0));
/// @endcode
extern void rotation_start_set(const rotation_layer_t *layer, rotation_param_t param, fix16_t xst, fix16_t yst);

/// The VDP2 address of the screen's characters, or of its bit map's top-left dot (a row is 512 dots).
///
/// @param layer The layer to query.
/// @param screen Which screen (RBG0 or RBG1) to get the address of.
/// @return The VDP2 VRAM address of the screen's characters or bit map's top-left dot.
///
/// ### Example
/// @code{.c}
/// extern rotation_layer_t layer; // filled by rotation_layer_set
/// vdp2_vram_t cells = rotation_vram_get(&layer, ROTATION_SCREEN_RBG0);
/// @endcode
extern vdp2_vram_t rotation_vram_get(const rotation_layer_t *layer, rotation_screen_t screen);

/// #388: adds the VDP2 VRAM the layer's pieces take to vdp2/usage.h's ranges, with the layer as their owner, in
/// place of what it added before: each screen's characters or bit map, its pattern name tables and the rotation
/// parameter and coefficient tables. Called after rotation_layer_set. Its colour RAM is counted without it (the
/// palettes' claim). false when vdp2/usage.h kept no room for a piece.
///
/// @param layer The layer whose pieces to add to vdp2/usage.h's ranges.
/// @return true when all the layer's pieces fit in the ranges vdp2/usage.h kept.
///
/// ### Example
/// @code{.c}
/// extern rotation_layer_t layer; // filled by rotation_layer_set
/// if (!rotation_layer_usage_add(&layer)) {
/// 	// the layer's pieces don't fit in vdp2/usage.h's ranges
/// }
/// @endcode
extern bool rotation_layer_usage_add(const rotation_layer_t *layer);

__END_DECLS

#endif /* !_LAYER2D_ROTATION_PLANE_H_ */
