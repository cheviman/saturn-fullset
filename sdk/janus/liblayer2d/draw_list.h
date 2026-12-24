/**
 *    Name:         draw_list.h
 *    Description:  What a frame draws through the VDP1 (#120): each sprite and shape the program adds becomes
 *                  one command table, the list is sorted by depth, opened with the preamble (system clip, user
 *                  clip, local coordinates) and closed with the end, and goes to VDP1 VRAM through Janus's
 *                  vdp1_sync_cmdt_put. What the hardware won't take stops the program with an assert that
 *                  names it, or, in the mode the program chooses, a full list or a vertex out of range is
 *                  refused (#572). A frame can hold more than one window (#572): each its own user clip and
 *                  local coordinates, each sorted alone, each with a far limit by depth. A program that gives
 *                  the list its memory, the words sent and the head tables uses draw_list_work.h (#579).
 *    Version:      0.2.4
 *    Created:      21-11-2026
 *    Modified:     24-12-2026 (0.2.4: high-speed shrink, #706);
 *                  18-12-2026 (0.2.3: examples under ### Example, which clangd's hover shows as a title, #867; an
 *                  example for every function, #44);
 *                  13-12-2026 (0.2.2: a doc comment for every public name, #44);
 *                  08-12-2026 (0.2.0: windows and the refusing mode, #572; 0.2.1: draw_list_work, #579)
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
 *
 *    A frame with two windows, a radar in the corner over the playfield:
 *
 *        draw_list_begin(NULL);
 *        draw_list_window_open(&playfield);
 *        draw_list_sprite_add(&ship, 10);
 *        draw_list_window_open(&radar);
 *        draw_list_shape_add(&blip, 1);
 *        draw_list_submit();
 *
 *    The windows are drawn in the order they were opened, each over the ones before it, whatever their depths:
 *    the VDP1 draws its list in order (§3.2, p. 29) and the list is sorted only inside each window.
 */

/**
 * @file
 * @brief What a frame draws through the VDP1 (#120): each sprite and shape the program adds becomes one command table,
 * the list is sorted by depth, opened with the preamble (system clip, user clip, local coordinates) and closed with the
 * end, and goes to VDP1 VRAM through Janus's vdp1_sync_cmdt_put. What the hardware won't take stops the program with an
 * assert that names it, or, in the mode the program chooses, a full list or a vertex out of range is refused (#572). A
 * frame can hold more than one window (#572): each its own user clip and local coordinates, each sorted alone, each
 * with a far limit by depth. A program that gives the list its memory, the words sent and the head tables uses
 * draw_list_work.h (#579).
 */

#ifndef _LAYER2D_DRAW_LIST_H_
#define _LAYER2D_DRAW_LIST_H_

#include <stdbool.h>
#include <stdint.h>

#include <sys/cdefs.h>

#include <vdp1/cmdt.h>
#include <vdp1/env.h>

__BEGIN_DECLS

/// The list opens with three tables, the system clip, the user clip and the local coordinates (the order
/// Janus's vdp1_env_preamble_populate writes), and closes with the end: four tables that are not the
/// program's.
#define DRAW_LIST_PREAMBLE_COUNT 3
/** The one table that closes every list, the end command, written after the last window's tables. */
#define DRAW_LIST_END_COUNT 1

/// A window takes two tables, a user clipping coordinate set and a local coordinate set (ST-013-R3 §7.2, p. 112;
/// §7.3, p. 116), the two the preamble writes after the system clip: the preamble's are the first window's.
#define DRAW_LIST_WINDOW_COUNT 2

/// The far limit of a window that has none: every depth is added.
#define DRAW_LIST_FAR_NONE UINT16_MAX

/// What an add the list can't take does (#572): a list with no room for the table and the end, or a vertex
/// outside -1024..1023 (§6.7, p. 105), or a window's coordinates outside what its commands hold.
typedef enum draw_list_mode {
	/// The assert that names it stops the program: the default, and draw_list's only behaviour before #572.
	DRAW_LIST_MODE_STOP,
	/// The call adds nothing and returns false; draw_list_refused_get counts them. A program error that is not
	/// a full list or a coordinate (a prohibited draw mode, a misaligned address, draw_list_begin not called)
	/// still stops the program.
	DRAW_LIST_MODE_REFUSE
} draw_list_mode_t;

/// A window: what the tables added after draw_list_window_open are drawn with, until the next one.
typedef struct draw_list_window {
	/// The user clip, its upper-left (XA, YA) and lower-right (XC, YC) corners, in frame buffer coordinates: the
	/// local coordinates are not added to them (§7.3, p. 117). The command's fields hold X 0..1023 and Y 0..511
	/// (§7.2, p. 112: CMDXA and CMDXC's upper 6 bits, CMDYA and CMDYC's upper 7, are 0), XA <= XC and YA <= YC, and
	/// the area inside the system clip (§7.2, User Clipping, p. 113: "Operation cannot be guaranteed" otherwise).
	/// It clips only the tables whose draw mode enables user clipping (CMDPMOD's Clip bit, §6.3, p. 84, and Cmod
	/// for inside or outside); the others are clipped by the system clip alone (p. 113).
	int16_vec2_t clip_ul;
	/**
	 * The user clip's lower-right corner (XC, YC) in frame buffer coordinates; X 0..1023 and Y 0..511, not less
	 * than the upper-left corner.
	 */
	int16_vec2_t clip_lr;
	/// The local coordinates, added to every vertex of the window's tables (§7.3, p. 117), -1024..1023 (the
	/// command's code extension, p. 116, as a vertex's, §6.7, p. 105).
	int16_vec2_t local;
	/// The far limit: a table of a larger depth is not added, and its call returns false in both modes, as a
	/// window's choice and not an error. DRAW_LIST_FAR_NONE for none.
	uint16_t far;
} draw_list_window_t;

/// How a sprite is placed: the command it becomes and which of points[] it reads (VDP1 User's Manual,
/// Table 6.6, p. 105).
typedef enum draw_list_form {
	/// Normal sprite: points[0] is the upper-left corner, the character drawn at its own size.
	DRAW_LIST_FORM_NORMAL,
	/// Scaled sprite from a zoom point: points[0] is where the zoom point goes, points[1] the width and
	/// height drawn (CMDXB, CMDYB), zoom_point which point of the sprite it is (§6.1, Figure 6.1, p. 73).
	DRAW_LIST_FORM_SCALED_ZOOM,
	/// Scaled sprite by two corners: points[0] is vertex A, points[1] the opposite corner C (§7.5, p. 120);
	/// A right of C or below it draws the character inverted that way.
	DRAW_LIST_FORM_SCALED_CORNERS,
	/// Distorted sprite: points[0..3] are vertices A, B, C and D (§7.6, p. 124).
	DRAW_LIST_FORM_DISTORTED,
	/// How many forms there are; not a form.
	DRAW_LIST_FORM_COUNT
} draw_list_form_t;

/// A sprite: a character placed in VDP1 VRAM (sprite_vram_alloc, #121), drawn in one form.
typedef struct draw_list_sprite {
	/**
	 * How the sprite is placed on screen: normal, scaled from a zoom point, scaled by two corners, or distorted; it
	 * picks the command and which of points[] the VDP1 reads.
	 */
	draw_list_form_t form;
	/// DRAW_LIST_FORM_SCALED_ZOOM only; VDP1_CMDT_ZOOM_POINT_NONE is not a zoom point.
	vdp1_cmdt_zoom_point_t zoom_point;
	/**
	 * The sprite's vertices, from one to four depending on form: the upper-left corner for a normal sprite, the
	 * zoom point and drawn size for a scaled-zoom sprite, the two corners for a scaled-corners sprite, or all four
	 * for a distorted sprite.
	 */
	int16_vec2_t points[4];
	/// The character: its VDP1 VRAM address and its size in dots.
	vdp1_vram_t char_base;
	/** The character's width in dots. */
	uint16_t width;
	/** The character's height in dots. */
	uint16_t height;
	/** How the character is turned over, set through vdp1_cmdt_char_flip_t. */
	vdp1_cmdt_char_flip_t flip;
	/// Everything CMDPMOD holds: colour mode, colour calculation, transparent pixel, end codes, mesh, MSB
	/// on, pre-clipping, user clipping, and high-speed shrink.
	///
	/// High-speed shrink (hss_enable) draws a scaled or distorted sprite faster where it is reduced, and less
	/// exactly: a line drawn with fewer dots than the character is wide takes only the character's even columns
	/// (0, 2, 4...), and those once each at half the width; the odd ones are never drawn, so a detail one dot wide
	/// can disappear or stay by the column it is in. Drawn as wide or wider nothing changes, and lines left out
	/// of a sprite reduced in height are the same with it or without. The end codes are ignored with it. On a
	/// normal sprite or a shape the bit is refused by an assert. On the console a 64 x 64 character drawn 64
	/// lines high took the VDP1 152,400 cycles at 32 dots wide and 52,600 with it, 114,900 and 82,700 at 16,
	/// and 90,300 and 59,200 at 8 (#524).
	vdp1_cmdt_draw_mode_t draw_mode;
	/// The colour bank in colour modes 0, 2, 3 and 4, its low 4, 6, 7 or 8 bits 0, where the dot goes;
	/// ignored in modes 1 and 5.
	uint16_t color_bank;
	/// The lookup table's VDP1 VRAM address in colour mode 1 (sprite_vram_alloc, SPRITE_VRAM_LUT).
	vdp1_vram_t lut_base;
	/// The Gouraud table's VDP1 VRAM address when the colour calculation is Gouraud (4, 6 or 7).
	vdp1_vram_t gouraud_base;
} draw_list_sprite_t;

/// A shape: no character.
typedef enum draw_list_shape_kind {
	/// points[0..3] are vertices A, B, C and D (§7.7, p. 126; §7.8, p. 128).
	DRAW_LIST_SHAPE_POLYGON,
	/// points[0..3] are vertices A, B, C and D, as the polygon's; only the four edges are drawn.
	DRAW_LIST_SHAPE_POLYLINE,
	/// points[0] and points[1] are the two ends (§7.9, p. 130).
	DRAW_LIST_SHAPE_LINE,
	/// How many shape kinds there are; not a kind.
	DRAW_LIST_SHAPE_KIND_COUNT
} draw_list_shape_kind_t;

/** A shape drawn without a character: a polygon, a polyline, or a line, with its own colour and draw mode. */
typedef struct draw_list_shape {
	/**
	 * What kind of shape it is: polygon, polyline, or line; it picks the command and which of points[] the VDP1
	 * reads.
	 */
	draw_list_shape_kind_t kind;
	/** The shape's vertices: all four for a polygon or polyline, the first two for a line. */
	int16_vec2_t points[4];
	/// CMDCOLR: an RGB1555 word (MSB set) or a colour bank code (MSB clear) (Table 6.3, p. 98).
	uint16_t color;
	/// The colour mode is 0 for a shape (§6.3, Colour Mode, p. 89).
	vdp1_cmdt_draw_mode_t draw_mode;
	/** The Gouraud table's VDP1 VRAM address, used when the draw mode's colour calculation is Gouraud. */
	vdp1_vram_t gouraud_base;
} draw_list_shape_t;

/// Cuts the list's tables in work RAM for the command table region vdp1_vram_partitions_set left (Janus
/// calls it at start with vdp1/vram.h's defaults): table 0 and the region after it. Again after a new
/// vdp1_vram_partitions_set; what was added before is dropped.
///
/// ### Example
/// @code{.c}
/// draw_list_init(); // call again after a new vdp1_vram_partitions_set
/// @endcode
void draw_list_init(void);

/// How many tables the list can hold, the preamble and the end among them.
///
/// @return How many tables the list can hold, the preamble and the end among them.
///
/// ### Example
/// @code{.c}
/// uint16_t cap = draw_list_capacity_get();
/// @endcode
uint16_t draw_list_capacity_get(void);

/// What a full list or a coordinate out of range does from now on (draw_list_mode_t); DRAW_LIST_MODE_STOP until a
/// program sets another. draw_list_init keeps it.
///
/// @param mode The mode for a full list or an out-of-range coordinate: stop the program or refuse the add.
///
/// ### Example
/// @code{.c}
/// draw_list_mode_set(DRAW_LIST_MODE_REFUSE);
/// @endcode
void draw_list_mode_set(draw_list_mode_t mode);
/**
 * The mode that decides what a full list or an out-of-range coordinate does: stop the program with an assert, or refuse
 * the add and return false.
 *
 * @return The mode in force; DRAW_LIST_MODE_STOP until a program sets another.
 *
 * ### Example
 * @code{.c}
 * draw_list_mode_t m = draw_list_mode_get();
 * @endcode
 */
draw_list_mode_t draw_list_mode_get(void);

/// Opens a frame's list: the preamble from coords, or with coords NULL from the display mode in force
/// (vdp2_tvmd_display_res_get): system clip and user clip the whole display, local coordinates (0, 0).
/// That is the frame's first window, with no far limit. Waits for the previous list's transfer to VDP1 VRAM
/// to end (vdp1_sync_put_wait) before writing over it.
///
/// @param coords The frame's environment coordinates, or NULL to take them from the display mode in force.
///
/// ### Example
/// @code{.c}
/// draw_list_begin(NULL); // NULL takes the clip from the display mode in force
/// @endcode
void draw_list_begin(const vdp1_env_coords_t *coords);

/// Opens a window: the tables added from now on are drawn with its user clip and local coordinates, sorted
/// among themselves alone, after (over) every table of the windows before it. Its two tables go after the
/// window before it; if that window has no table yet, the new window's are written over its two instead,
/// which draws the same (a clip or local coordinate set only changes what is drawn after it, §7.2, p. 113;
/// §7.3, p. 117) and saves two tables. Returns false, having changed nothing, when the list is full or the
/// window's coordinates are outside what draw_list_window_t says, in DRAW_LIST_MODE_REFUSE.
///
/// @param window The window to open: its user clip, local coordinates and far limit.
/// @return true when the window was opened; false when the list is full or the coordinates are outside what the window
/// 	        says, in DRAW_LIST_MODE_REFUSE.
///
/// ### Example
/// @code{.c}
/// draw_list_begin(NULL);
/// draw_list_window_t radar = {
/// 	{ 0, 0 }, { 255, 127 }, // clip_ul, clip_lr
/// 	{ 0, 0 },               // local
/// 	DRAW_LIST_FAR_NONE      // far
/// };
/// bool opened = draw_list_window_open(&radar);
/// @endcode
bool draw_list_window_open(const draw_list_window_t *window);

/// Adds one table to the window open now. The VDP1 draws the list in order, each table over what the ones
/// before it drew (§3.2, p. 29), so each window is sorted by depth: a larger depth is farther, drawn earlier
/// and under a nearer one; equal depths keep the order they were added in. Returns true when the table was
/// added; false for a depth past the window's far limit, and, in DRAW_LIST_MODE_REFUSE, for a list with no
/// room for the table and the end or a vertex outside -1024..1023.
///
/// @param sprite The sprite to add: its form, points, colour and draw mode.
/// @param depth The depth for sorting; a larger depth is farther and drawn earlier.
/// @return true when the table was added; false for a depth past the window's far limit, and, in DRAW_LIST_MODE_REFUSE,
/// 	        for a full list or a vertex outside -1024..1023.
///
/// ### Example
/// @code{.c}
/// extern const vdp1_vram_t ship_chars; // from sprite_vram_alloc
/// draw_list_begin(NULL);
/// draw_list_sprite_t ship = {
/// 	.form = DRAW_LIST_FORM_NORMAL, .points = { { 100, 80 } },
/// 	.char_base = ship_chars, .width = 32, .height = 32
/// };
/// bool added = draw_list_sprite_add(&ship, 10);
/// @endcode
bool draw_list_sprite_add(const draw_list_sprite_t *sprite, uint16_t depth);
/**
 * Adds one shape table to the window open now, sorted by depth among the tables of that window.
 *
 * @param shape The shape to add: its kind, vertices, colour and draw mode.
 * @param depth The depth for sorting; a larger depth is farther and drawn earlier.
 *
 * @return True when the table was added; false for a depth past the window's far limit, and, in DRAW_LIST_MODE_REFUSE,
 * for a full list or a vertex outside -1024..1023.
 *
 * ### Example
 * @code{.c}
 * draw_list_shape_t tri = { .kind = DRAW_LIST_SHAPE_POLYGON, .color = RGB1555(1, 31, 0, 0).raw,
 * 	.points = { { 0, -40 }, { 40, 40 }, { -40, 40 }, { -40, 40 } } };
 * draw_list_shape_add(&tri, 5);
 * @endcode
 */
bool draw_list_shape_add(const draw_list_shape_t *shape, uint16_t depth);

/// Tables in the list now, the preamble and the windows' tables included.
///
/// @return Tables in the list now, the preamble and the windows' tables included.
///
/// ### Example
/// @code{.c}
/// uint16_t used = draw_list_count_get();
/// uint16_t room = draw_list_capacity_get() - used - DRAW_LIST_END_COUNT;
/// @endcode
uint16_t draw_list_count_get(void);

/// The calls refused since draw_list_begin (DRAW_LIST_MODE_REFUSE); the far limit's are not counted.
///
/// @return The calls refused since draw_list_begin (DRAW_LIST_MODE_REFUSE); the far limit's are not counted.
///
/// ### Example
/// @code{.c}
/// extern const draw_list_sprite_t ship; // the program's sprite
/// draw_list_mode_set(DRAW_LIST_MODE_REFUSE);
/// draw_list_begin(NULL);
/// draw_list_sprite_add(&ship, 10);
/// uint16_t refused = draw_list_refused_get(); // sprites the full list took no room for
/// @endcode
uint16_t draw_list_refused_get(void);

/// Sorts the last window, closes the list with the end and puts it at table 0, where the VDP1 starts reading
/// every frame (§5.4, p. 66), with vdp1_sync_cmdt_put and vdp1_sync_render. The program then calls vdp1_sync
/// and vdp1_sync_wait as it always does.
///
/// ### Example
/// @code{.c}
/// extern const draw_list_sprite_t ship; // the program's sprite
/// draw_list_begin(NULL);
/// draw_list_sprite_add(&ship, 10);
/// draw_list_submit(); // the list goes to the VDP1 at the program's vdp1_sync()
/// @endcode
void draw_list_submit(void);

__END_DECLS

#endif /* !_LAYER2D_DRAW_LIST_H_ */
