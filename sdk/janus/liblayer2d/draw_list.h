/**
 *    Name:         draw_list.h
 *    Description:  What a frame draws through the VDP1 (#120): each sprite and shape the program adds becomes
 *                  one command table, the list is sorted by depth, opened with the preamble (system clip, user
 *                  clip, local coordinates) and closed with the end, and goes to VDP1 VRAM through Janus's
 *                  vdp1_sync_cmdt_put. What the hardware won't take stops the program with an assert that
 *                  names it, or, in the mode the program chooses, a full list or a vertex out of range is
 *                  refused (#572). A frame can hold more than one window (#572): each its own user clip and
 *                  local coordinates, each sorted alone, each with a far limit by depth. A program that gives
 *                  the list its memory, the words sent and the head tables uses draw_list_work.h (#579). What a
 *                  see-through sprite covers is drawn again inside it (#1164).
 *    Version:      0.5.0
 *    Created:      21-11-2026
 *    Modified:     29-12-2026 (0.5.0: see-through sprites and shapes, and the erase's cover, #1164);
 *                  29-12-2026 (0.4.0: the list in the program's memory, and draw_list_init() says when there is none, #1152);
 *                  28-12-2026 (0.3.0: kept runs of tables in VDP1 VRAM, #1144);
 *                  24-12-2026 (0.2.4: high-speed shrink, #706);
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
 *
 *    The list's memory comes from the heap (draw_list_init()) or from the program (draw_list_memory_init()), and a
 *    program that only calls the second links no malloc():
 *
 *        static uint8_t list_memory[DRAW_LIST_MEMORY_SIZE(331)] __aligned(DRAW_LIST_MEMORY_ALIGN);
 *
 *        draw_list_memory_init(list_memory, 331);      // 327 sprites, the preamble's 3 and the end
 *
 *    A shield the player is seen through, at a nearer depth than the player, whose colour code the VDP2 blends with
 *    the screens:
 *
 *        draw_list_sprite_add(&player, 20);
 *        draw_list_see_through_sprite_add(&shield, 10);     // the player is drawn again inside the shield's box
 *
 *    Tables that are the same frame after frame are kept in VDP1 VRAM instead (#1144, draw_list_kept_t): written
 *    when they change, and added to each frame's list at a depth at the cost of one table, which calls them.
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
#include <stddef.h>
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

/// The alignment the tables need in work RAM, in bytes: they are written a longword at a time.
#define DRAW_LIST_MEMORY_ALIGN	4
/// The alignment the sort's arrays need, in bytes: they are arrays of words.
#define DRAW_LIST_SORT_ALIGN	2

/// The bytes of the tables of a list of @p tables tables: 32 each (ST-013-R3 §6, the command table). The SCU's DMA
/// reads them, so they can't be in low work RAM.
#define DRAW_LIST_TABLES_SIZE(tables)	((size_t)(tables) * sizeof(vdp1_cmdt_t))
/// The bytes of the sort's arrays of a list of @p tables tables: a depth, an order and a scratch word each, 6 bytes a
/// table. Only the CPU reads them, so they may be in low work RAM.
#define DRAW_LIST_SORT_SIZE(tables)	((size_t)(tables) * 3 * sizeof(uint16_t))
/// The bytes of a whole list of @p tables tables, 38 each, for draw_list_memory_init(). @p tables counts every table
/// of the list, as draw_list_capacity_get() does: table 0 and the rest of the preamble (DRAW_LIST_PREAMBLE_COUNT),
/// the end (DRAW_LIST_END_COUNT), each sprite, shape and kept run added in a frame, and DRAW_LIST_WINDOW_COUNT for
/// each window after the first.
#define DRAW_LIST_MEMORY_SIZE(tables)	(DRAW_LIST_TABLES_SIZE(tables) + DRAW_LIST_SORT_SIZE(tables))

/// Takes from the heap a list as long as the command table region vdp1_vram_partitions_set left (Janus calls it at
/// start with vdp1/vram.h's defaults): table 0 and the region after it, 38 bytes a table. Again after a new
/// vdp1_vram_partitions_set; what was added before is dropped. A program with no heap to spare gives the memory
/// itself, draw_list_memory_init().
///
/// With no memory the list has no tables (#1152): draw_list_capacity_get() is 0, every add and every window returns
/// false, in both modes and with no assert, draw_list_refused_get() counts them, and draw_list_begin() and
/// draw_list_submit() write nothing.
///
/// @return false when the heap has no room for the list.
///
/// ### Example
/// @code{.c}
/// if (!draw_list_init()) { // call again after a new vdp1_vram_partitions_set
/// 	abort();
/// }
/// @endcode
bool draw_list_init(void);

/// As draw_list_init(), with the list in the program's memory (#1152): nothing is taken from the heap, and a program
/// that doesn't call draw_list_init() links no malloc() for the list. A static array is counted in the program's
/// size, so the link says whether it fits.
///
/// The list holds @p tables tables, or as many as the command table region and table 0 if that is fewer
/// (draw_list_capacity_get() says). The memory is the list's until the next init of either kind.
///
/// @param memory DRAW_LIST_MEMORY_SIZE(tables) bytes, on DRAW_LIST_MEMORY_ALIGN bytes, outside low work RAM; NULL
/// 	       leaves a list of no tables, as draw_list_init() with no memory.
/// @param tables The list's tables, table 0, the preamble and the end among them; 4 or more.
/// @return false, the list having no tables, for a NULL memory; and, in a Janus without asserts, for memory not
/// 	        aligned or in low work RAM and for fewer than 4 tables, which with asserts stop the program.
///
/// ### Example
/// @code{.c}
/// #define LIST_TABLES	(DRAW_LIST_PREAMBLE_COUNT + 327 + DRAW_LIST_END_COUNT)
///
/// static uint8_t list_memory[DRAW_LIST_MEMORY_SIZE(LIST_TABLES)] __aligned(DRAW_LIST_MEMORY_ALIGN);
///
/// draw_list_memory_init(list_memory, LIST_TABLES);
/// @endcode
bool draw_list_memory_init(void *memory, uint16_t tables);

/// As draw_list_memory_init(), the list's two parts apart: the sort's arrays, 6 bytes of each table's 38, may be in
/// low work RAM, which is slower (its bus is 16 bits wide, #117) and read only when a window has to be sorted.
///
/// @param tables_memory DRAW_LIST_TABLES_SIZE(tables) bytes, on DRAW_LIST_MEMORY_ALIGN bytes, outside low work RAM.
/// @param sort_memory DRAW_LIST_SORT_SIZE(tables) bytes, on DRAW_LIST_SORT_ALIGN bytes, anywhere in work RAM.
/// @param tables As draw_list_memory_init()'s.
/// @return As draw_list_memory_init()'s; either memory NULL leaves a list of no tables.
///
/// ### Example
/// @code{.c}
/// static uint8_t list_tables[DRAW_LIST_TABLES_SIZE(512)] __aligned(DRAW_LIST_MEMORY_ALIGN);
///
/// // 3,072 bytes at the start of low work RAM, in a program that places nothing else there.
/// draw_list_memory_split_init(list_tables, (void *)LWRAM(0), 512);
/// @endcode
bool draw_list_memory_split_init(void *tables_memory, void *sort_memory, uint16_t tables);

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

/// As draw_list_sprite_add(), for a sprite that is seen through, and draws again, inside it, what it covers (#1164).
///
/// The VDP2 blends a see-through sprite with the scroll screens and not with the sprites under it, which the VDP1 has
/// written over in the frame buffer (ST-058-R2 chapter 12, the colour calculation is between the sprite layer and the
/// screens). Where the see-through sprite's dots are its own colour code and nothing else was over them, drawing again
/// what it covers, after it and only inside it, shows those sprites through it: the player inside a shield.
///
/// ### What is drawn again
/// The tables of the window open now that were added before this one and are under it by depth (a depth as large or
/// larger) and whose box meets its box: normal, scaled and distorted sprites, polygons, polylines and lines, the box
/// from each table's own vertices and size. They are added after this one, in the order the VDP1 had drawn them, with
/// user clipping on and the user clip the smaller of this one's box and the window's own, which is in force again for
/// what is added next. All have this one's depth, so the sort leaves them after it whatever is added later.
///
/// Not drawn again: a table added by this call or by draw_list_see_through_shape_add() (they are see-through), the
/// copies made for one of them, the polygon of draw_list_erase_cover_add(), one with user clipping outside the clip (the
/// VDP1 keeps one user clip), and a kept run (its tables are in VRAM, where their boxes aren't read). So a program adds
/// every see-through sprite with this call.
///
/// ### What the box costs
/// A see-through sprite that isn't a rectangle draws again more than it hides, which changes nothing: the same dots.
/// What does change is that a sprite added before it and nearer by depth is over the copies, as it is over it, and that
/// a sprite added after it with a larger depth is under it and has no copy: add what a see-through one covers first.
///
/// ### The list's room
/// Besides this table, the copies take two more tables (the clip before them and the window's clip after) and one each.
/// With no room for them all, DRAW_LIST_MODE_STOP stops the program; DRAW_LIST_MODE_REFUSE adds as many of the
/// farthest as fit between the two clips and counts each one left out in draw_list_refused_get(). The sprite itself is
/// added either way.
///
/// ### Cost
/// The call looks at every table of the window added so far; a table looked at and a table copied take the cycles
/// sdk/README.md says (#1164), and draw_list_sprite_add() takes what it took.
///
/// @param sprite As draw_list_sprite_add()'s.
/// @param depth As draw_list_sprite_add()'s.
/// @return As draw_list_sprite_add()'s: true when the sprite was added, whatever room the copies found.
///
/// ### Example
/// @code{.c}
/// extern const draw_list_sprite_t player;
/// extern const draw_list_sprite_t shield; // its colour code is one the VDP2 blends
/// draw_list_begin(NULL);
/// draw_list_sprite_add(&player, 20);
/// draw_list_see_through_sprite_add(&shield, 10);
/// draw_list_submit();
/// @endcode
bool draw_list_see_through_sprite_add(const draw_list_sprite_t *sprite, uint16_t depth);

/// As draw_list_see_through_sprite_add(), for a shape: a beam or a water's surface.
///
/// @param shape As draw_list_shape_add()'s.
/// @param depth As draw_list_shape_add()'s.
/// @return As draw_list_shape_add()'s.
///
/// ### Example
/// @code{.c}
/// extern const draw_list_shape_t water; // a polygon whose colour code is one the VDP2 blends
/// draw_list_see_through_shape_add(&water, 5);
/// @endcode
bool draw_list_see_through_shape_add(const draw_list_shape_t *shape, uint16_t depth);

/// Adds the polygon over the rows the variable mode's V-blank erase doesn't reach, vdp1_sync_erase_cover_set()'s
/// (vdp1.h, #924), in the window's local coordinates, as the list's first table: farthest, whatever depths follow and
/// whatever the window's far limit. It takes one of the list's tables. A see-through sprite over those rows doesn't
/// draw it again, which would erase the see-through sprite's own dots; a polygon the program adds for this by itself
/// would be drawn again (#1164).
///
/// For a program in the variable mode (vdp1_sync_interval_set() negative) with the erase: the automatic and fixed
/// modes erase in the display, the whole area. Call it right after draw_list_begin(), before any add; a window may be
/// opened in between, and the polygon then has its local coordinates. After a table, it stops the program with an
/// assert.
///
/// @return true when the table was added; false, adding nothing, where the erase reaches every row, and, in
/// 	        DRAW_LIST_MODE_REFUSE, for a list with no room, which draw_list_refused_get() counts.
///
/// ### Example
/// @code{.c}
/// draw_list_begin(NULL);
/// draw_list_erase_cover_add(); // rows 179 to 223 at 320 x 224 on NTSC
/// draw_list_submit();
/// @endcode
bool draw_list_erase_cover_add(void);

/// The bytes of VDP1 VRAM a kept run of capacity tables takes in places places (1 or 2): each place holds the
/// run's tables and the one that goes back to the list, 32 bytes each (ST-013-R3 §6, the command table).
#define DRAW_LIST_KEPT_SIZE(capacity, places)	((uint32_t)(places) * ((uint32_t)(capacity) + 1U) * sizeof(vdp1_cmdt_t))

/// A kept run (#1144): command tables the program writes into its own VDP1 VRAM, with the rules of
/// draw_list_sprite_add and draw_list_shape_add, and draws in every frame at the cost of one table of the list.
/// For what is many tables and changes seldom: a window shown a line at a time, a HUD, a frame around the view.
/// Its fields are draw_list's.
///
/// ### How it is drawn
/// draw_list_kept_add puts one table in the frame's list, sorted by its depth like any other: a skip call (CMDCTRL's
/// JP 110B) to the run's first table (CMDLINK, its address / 8). The VDP1 doesn't draw that table, draws the run,
/// and the run's last one, a skip return (JP 111B), sends it back to the table after the caller (ST-013-R3 §6.1, p. 72,
/// the jump modes, and §6.2, p. 78, CMDLINK). So nothing of the run has to be worked out again when the list is sorted. The
/// run is drawn in the order it was added (§3.2, p. 29), all of it between what is farther and what is nearer than
/// its depth, with the clip and local coordinates of the window it was added to: a run may be in two windows, or
/// twice in one. The VDP1 keeps one return address, so a run is not called from a list that is itself called
/// (§9, "Return (return, jump return, skip return) is prohibited in command main routines"; draw_list's list is
/// the main one).
///
/// ### Writing it again while the VDP1 may be reading it
/// The VDP1 reads the run's tables as it draws, so a table written under it is drawn half old and half new. Give
/// draw_list_kept_init two places (DRAW_LIST_KEPT_SIZE(capacity, 2) bytes) and it writes the one the last list
/// didn't name, while the VDP1 may still be drawing the other. That place is free once a list naming the newer one
/// has been submitted and vdp1_sync_wait() has returned for it (in the automatic interval too, where the VDP1 draws
/// the list again every field, vdp1_sync_cmdt_unread_put's rules). So a program that does
/// draw_list_submit(); vdp1_sync(); vdp1_sync_wait(); each frame may rewrite a run once a frame, before the frame's
/// draw_list_kept_add of it. A rewrite after an add that named the run's newer place for the first time, with that
/// list not yet submitted, stops the program with an assert; one after the submit and before vdp1_sync_wait()
/// returns isn't seen, and tears.
///
/// With one place, the program waits for the VDP1 itself: a run no list has named since a vdp1_sync_wait(), or, in
/// the variable and fixed intervals (vdp1_sync_interval_set), any time between vdp1_sync_wait() and the next
/// submit. In the automatic interval, which double-density interlace needs, the VDP1 never rests: use two.
///
/// ### Who gives the VRAM
/// The program: any VDP1 VRAM on a 20H-byte boundary (CMDLINK's low 2 bits are 0, §9) that nothing else writes,
/// DRAW_LIST_KEPT_SIZE(capacity, places) bytes of it. sprite_vram_alloc(SPRITE_VRAM_CHAR, ...) with its default
/// 32-byte blocks gives such a place; so does the region vdp1_vram_partitions_get calls remaining.
///
/// ### Cost
/// In the frame's list a kept run is one table, 32 bytes to VDP1 VRAM, whatever it holds; one by one it is a table a
/// sprite or shape, each made, sorted and sent every frame. Writing the run is a table made and 8 longwords written
/// to VDP1 VRAM by the CPU for each. The VDP1 draws the same, and fetches two tables more (the call and the return).
//? The SH-2 cycles of both aren't measured yet: tests/draw_list_kept prints them on the native emulator.
typedef struct draw_list_kept {
	/// Where its first place starts.
	vdp1_vram_t vram;
	/// The tables a place holds, the return not counted.
	uint16_t capacity;
	/// The tables written since the last draw_list_kept_begin.
	uint16_t count;
	/// The list serial (draw_list_submit's) in which a list first named the place it names now.
	uint32_t named_serial;
	/// 1 or 2.
	uint8_t places;
	/// The place last closed by draw_list_kept_end, and the one the last list named.
	uint8_t written;
	/** The place the last list named. */
	uint8_t named;
	/** Whether draw_list_kept_begin is open. */
	bool writing;
} draw_list_kept_t;

/// Makes a kept run in the program's VDP1 VRAM, with nothing in it: added before its first draw_list_kept_end it
/// draws nothing.
///
/// @param kept The run.
/// @param vram The VDP1 VRAM address of DRAW_LIST_KEPT_SIZE(capacity, places) bytes, on 20H bytes.
/// @param capacity The most tables the run holds.
/// @param places 2 to rewrite it while the VDP1 draws it, or 1 when the program waits for the VDP1 itself.
///
/// ### Example
/// @code{.c}
/// #include <sprite_vram.h>
///
/// static draw_list_kept_t window;
/// void *vram = sprite_vram_alloc(SPRITE_VRAM_CHAR, DRAW_LIST_KEPT_SIZE(704, 2), NULL);
/// draw_list_kept_init(&window, (vdp1_vram_t)vram, 704, 2);
/// @endcode
void draw_list_kept_init(draw_list_kept_t *kept, vdp1_vram_t vram, uint16_t capacity, uint8_t places);

/// Starts writing the run again, from no tables: the place no list still being drawn names (see
/// draw_list_kept_t). What draw_list_kept_add draws meanwhile is what the last draw_list_kept_end closed.
///
/// @param kept The run.
///
/// ### Example
/// @code{.c}
/// extern draw_list_kept_t window;
/// extern const draw_list_sprite_t line; // the program's sprite
/// draw_list_kept_begin(&window);
/// draw_list_kept_sprite_add(&window, &line);
/// draw_list_kept_end(&window);
/// @endcode
void draw_list_kept_begin(draw_list_kept_t *kept);

/// Writes one sprite after the run's tables, by draw_list_sprite_add's rules; the run has no depths, its tables
/// are drawn in the order they are added. draw_list_mode_set's mode holds: in DRAW_LIST_MODE_REFUSE a full run or a
/// vertex outside -1024..1023 adds nothing, returns false and is counted by draw_list_refused_get.
///
/// @param kept The run, between draw_list_kept_begin and draw_list_kept_end.
/// @param sprite The sprite to write.
/// @return true when the table was written.
///
/// ### Example
/// @code{.c}
/// extern draw_list_kept_t window;
/// extern const draw_list_sprite_t line; // the program's sprite
/// draw_list_kept_begin(&window);
/// bool written = draw_list_kept_sprite_add(&window, &line);
/// draw_list_kept_end(&window);
/// @endcode
bool draw_list_kept_sprite_add(draw_list_kept_t *kept, const draw_list_sprite_t *sprite);

/// As draw_list_kept_sprite_add, for a shape, by draw_list_shape_add's rules.
///
/// @param kept The run, between draw_list_kept_begin and draw_list_kept_end.
/// @param shape The shape to write.
/// @return true when the table was written.
///
/// ### Example
/// @code{.c}
/// extern draw_list_kept_t window;
/// draw_list_shape_t edge = { .kind = DRAW_LIST_SHAPE_LINE, .color = 0xFFFF, .points = { { 0, 0 }, { 99, 0 } } };
/// draw_list_kept_begin(&window);
/// draw_list_kept_shape_add(&window, &edge);
/// draw_list_kept_end(&window);
/// @endcode
bool draw_list_kept_shape_add(draw_list_kept_t *kept, const draw_list_shape_t *shape);

/// Closes the run with the table that goes back to the list: from now on draw_list_kept_add draws what was written.
///
/// @param kept The run.
///
/// ### Example
/// @code{.c}
/// extern draw_list_kept_t window;
/// draw_list_kept_begin(&window);
/// draw_list_kept_end(&window); // an empty run
/// @endcode
void draw_list_kept_end(draw_list_kept_t *kept);

/// Draws the run in this frame: adds to the window open now the one table that calls it, sorted by depth among the
/// window's others. The run is drawn whole there, over what is farther and under what is nearer. It takes one of the
/// list's tables, whatever the run holds.
///
/// @param kept The run.
/// @param depth The depth for sorting, as draw_list_sprite_add's.
/// @return true when the table was added; false for a depth past the window's far limit, and, in
/// 	        DRAW_LIST_MODE_REFUSE, for a full list.
///
/// ### Example
/// @code{.c}
/// extern draw_list_kept_t window;
/// draw_list_begin(NULL);
/// draw_list_kept_add(&window, 2); // over depth 3 and more, under 1 and 0
/// draw_list_submit();
/// @endcode
bool draw_list_kept_add(draw_list_kept_t *kept, uint16_t depth);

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
