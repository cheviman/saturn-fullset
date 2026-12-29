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
 *    Version:      0.11.1
 *    Created:      21-11-2026
 *    Modified:     29-12-2026 (0.11.1: what of the program's memory the SCU's DMA reads, #1154);
 *                  29-12-2026 (0.11.0: see-through sprites and shapes, and the erase's cover, #1164);
 *                  29-12-2026 (0.10.0: in the automatic interval draw_list_show() returns at once, #1182);
 *                  29-12-2026 (0.9.0: called runs in the frames' region, #1183);
 *                  29-12-2026 (0.8.0: the frame's list beside the one the VDP1 has, #1182);
 *                  29-12-2026 (0.7.0: a called run of several arrays, and in parts at depths of their own, #1181);
 *                  29-12-2026 (0.6.0: the program's own command tables at a depth, copied or called, #1180);
 *                  29-12-2026 (0.5.0: draw_list_deinit() gives the list back, #1153);
 *                  29-12-2026 (0.4.0: the list in the program's memory, and draw_list_init() says when there is none, #1152);
 *                  28-12-2026 (0.3.0: kept runs of tables in VDP1 VRAM, #1144);
 *                  24-12-2026 (0.2.4: high-speed shrink, #706);
 *                  18-12-2026 (0.2.3: examples under ### Example, which clangd's hover shows as a title, #867; an
 *                  example for every function, #44);
 *                  13-12-2026 (0.2.2: a doc comment for every public name, #44);
 *                  08-12-2026 (0.2.0: windows and the refusing mode, #572; 0.2.1: draw_list_work, #579)
 *    Author:       Sebastian Toyos
 *
 *    What the SCU's DMA reads of the program's memory must be in work RAM-H or on the A-bus (a cartridge), not in low
 *    work RAM (SCU User's Manual, Figure 2.2, p. 17) nor on the B-bus, where the list goes (scu/dma_rules.h, #1154):
 *    the list's tables (draw_list_memory_init's memory, or the first of draw_list_memory_split_init's) and the tables
 *    of a called run (draw_list_run_put and the other puts). The CPU alone reads the rest, from any memory: the sort's
 *    arrays, the tables draw_list_cmdts_add copies and what the add calls are given. Characters and lookup tables are
 *    drawn from VDP1 VRAM, where sprite_vram_load put them.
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
 *    The frame's list is at table 0 and on, so a program waits for the VDP1 to end with it before the next submit.
 *    With draw_list_frames_set() (#1182) each list goes beside the one the VDP1 has, and draw_list_show() takes the
 *    place of those two calls, so that a frame's list is made while the one before is drawn.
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
 *
 *    Command tables that somebody else made (another library, the other SH-2) are drawn at a depth too (#1180):
 *    a few copied into the frame's list (draw_list_cmdts_add), many sent to the program's VDP1 VRAM and called
 *    with one table (draw_list_run_t).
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
/// the end (DRAW_LIST_END_COUNT), each sprite, shape, kept run and called run added in a frame, each table that
/// draw_list_cmdts_add copies (and one more for a copy that sets local coordinates), and DRAW_LIST_WINDOW_COUNT
/// for each window after the first.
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
/// (draw_list_capacity_get() says). The memory is the list's until the next init of either kind or draw_list_deinit().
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

/// Gives the list back, whichever way it was got (#1153): the heap's blocks are freed, and the program's memory is its
/// own again. It waits until the last list sent has been read, and what was added after that one is dropped. With no
/// list it does nothing.
///
/// The list has no tables from here to the next init, as after a draw_list_init() with no memory: every add is refused
/// and nothing is written. The VDP1 goes on drawing the last list sent, which is in its own memory.
///
/// ### Example
/// @code{.c}
/// extern uint8_t list_memory[32768]; // what draw_list_init was given
/// extern void level_load(void *memory, size_t size); // the program's own
/// draw_list_deinit(); // the title is over: its list's memory is the level's now
/// level_load(list_memory, sizeof(list_memory));
/// @endcode
void draw_list_deinit(void);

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
/// VDP1 keeps one user clip), a kept or called run (its tables are in VRAM, where their boxes aren't read), and of the
/// program's own tables (draw_list_cmdts_add()) those after one that sets local coordinates, which aren't the window's.
/// So a program adds every see-through sprite with this call.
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
/// On chevoz, tests/draw_list_kept's 45 tables against 1,389: 23,552 SH-2 cycles a frame against 557,728; the run, 311,136.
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
/// sprite_vram_init(SPRITE_VRAM_CHAR_BLOCK_DEFAULT); // once, before the first alloc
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

/// Command tables of the program's own (#1180). What another library made (a libmic3d model, say), or the slave
/// SH-2, is drawn at a depth of the frame's list in one of two ways:
///
/// - draw_list_cmdts_add copies them into the frame's list. Each takes one of the list's tables and one entry of the
///   sort, is read by the CPU and goes to VDP1 VRAM with the list. For a few tables (a handful of polygons, a
///   digit counter) that are ready when the add is made.
/// - a draw_list_run_t puts them in VDP1 VRAM of the program's own, by the SCU's DMA, and the list has one table
///   that calls them, one entry of the sort. For many tables (a model of hundreds): the CPU reads none of them, and
///   they may be sent after the call was added, any time until draw_list_submit(), so the other CPU has all that
///   time to make them.
///
/// Either way the tables are drawn in their own order, all of them over what is farther and under what is nearer,
/// with the user clip and local coordinates of the window they were added to: their vertices are relative to that
/// window's local coordinates, and their user clipping bits (CMDPMOD, §6.3, p. 84) work against its user clip.
///
/// ### What a table may have
/// A drawing command (CMDCTRL bits 3-0 0000B to 0111B) or a local coordinate set (1010B, §7.3, p. 116). The
/// program answers for the words of a drawing command: nothing of them is checked. Not allowed, and each stopped by
/// an assert that names it:
/// - the end bit (CMDCTRL bit 15, §6.1, p. 70): the list would end there;
/// - a jump mode the array's form doesn't have: in order, only next (000B and skip next 100B); linked by CMDLINK,
///   only assign (001B) and skip assign (101B). A call or a return would take the VDP1 out of the list, which keeps
///   one return address (§6.1, p. 72);
/// - a system clip or a user clip coordinate set: they would hold for what is drawn after the tables too (§7.2,
///   p. 113).
/// A local coordinate set in the tables holds only among them: after them the window's local coordinates are set
/// again.
///
/// ### Linked by CMDLINK
/// An array whose order is in its links (bones_model_linked_build's) has each table's jump mode assign or skip
/// assign, and CMDLINK the address / 8 of the table it goes to (§6.2, p. 78): table n of VDP1 VRAM is link n * 4.
/// place is the table number that element 0 was made for, first the element drawn first, count the elements that are
/// drawn: the chain is followed for count tables, and the last one's link isn't.
///
/// ### The other CPU's writes
/// Nothing needs purging: draw_list_cmdts_add reads the tables through the cache-through area, and a run's are read
/// by the SCU's DMA, which reads work RAM itself (the SH-2's cache writes through). The program waits for the
/// other CPU to have written them before the call that sends them.
///
/// ### Cost
/// //? Measured on chevoz (tests/draw_list_cmdts, two models of 440 polygons), not on a console. In SH-2 cycles, a
/// program built without asserts:
/// - copied, 68,880 for 440 tables in order and 83,800 linked (157 and 190 a table), and every table is one more
///   entry of the sort and 32 more bytes sent with the list: that frame's list, from draw_list_begin to
///   draw_list_submit's return, took 261,544;
/// - called, 1,904 for a put and its add, and 1,536 for an add and a linked put, whatever the run holds (a put
///   waits for a transfer still going, none here): the same frame's list took 17,624.
/// With asserts each table's words are read and checked: 125,768 and 154,048 copied, 27,688 and 47,168 called.
/// The VDP1 draws the same either way, and fetches four tables more for a run.
///
/// A run of several arrays or in parts (#1181), //? on chevoz too (tests/draw_list_run_arrays), in SH-2 cycles,
/// without asserts and with them, the transfer of an earlier array still going:
/// - one put of 261 tables, 1,096 and 8,880; the same tables as a put and two appends, 4,424 and 10,720: some 1,700
///   an array more, the wait for the transfer before and the tables that go around the run;
/// - a scene's two arrays, 640 tables, as one chain: 4,384 and 36,360;
/// - 261 tables cut in two parts: 4,168 and 13,288; two models in a run of two parts, four arrays: 8,720 and 20,240;
/// - each part is one table of the list and three more of the run's, which the VDP1 fetches.

/// Copies count of the program's command tables into the window open now at depth, in their order: tables
/// cmdts[0] to cmdts[count - 1], cmdts[0] drawn first. They are copied by the call, so the array is the program's
/// again when it returns. See "Command tables of the program's own" above.
///
/// All of them go or none: each takes one of the list's tables (and one more when any of them sets local
/// coordinates). A count of 0 adds nothing and returns true.
///
/// @param cmdts The tables, on a longword's address; NULL only with a count of 0.
/// @param count How many.
/// @param depth The depth for sorting; a larger depth is farther and drawn earlier.
/// @return true when they were added; false for a depth past the window's far limit, and, in DRAW_LIST_MODE_REFUSE,
/// 	        for a list with no room for all of them.
///
/// ### Example
/// @code{.c}
/// extern const vdp1_cmdt_t counter[4]; // the program's own
/// draw_list_begin(NULL);
/// draw_list_cmdts_add(counter, 4, 1);
/// draw_list_submit();
/// @endcode
bool draw_list_cmdts_add(const vdp1_cmdt_t *cmdts, uint16_t count, uint16_t depth);

/// As draw_list_cmdts_add, for an array linked by CMDLINK: the tables are copied in the order of their links,
/// with the jump modes made next and skip next. See "Linked by CMDLINK" above.
///
/// @param cmdts The array, on a longword's address.
/// @param place The table number that cmdts[0] was made for.
/// @param first The element drawn first.
/// @param count How many tables the chain has.
/// @param depth As draw_list_cmdts_add's.
/// @return As draw_list_cmdts_add's.
///
/// ### Example
/// @code{.c}
/// extern vdp1_cmdt_t cmdts[8]; // linked as for table 100 of VDP1 VRAM, cmdts[5] the first
/// draw_list_begin(NULL);
/// draw_list_cmdts_linked_add(cmdts, 100, 5, 8, 20);
/// draw_list_submit();
/// @endcode
bool draw_list_cmdts_linked_add(const vdp1_cmdt_t *cmdts, uint32_t place, uint16_t first, uint16_t count,
    uint16_t depth);

/// The most parts a called run has: draw_list_run_t keeps a few words for each.
#define DRAW_LIST_RUN_PARTS_MAX		4

/// The bytes of VDP1 VRAM a called run of capacity tables in parts parts (1 to DRAW_LIST_RUN_PARTS_MAX) takes in
/// places places (1 or 2): each place holds the run's tables, which its parts share, and three more for each part
/// (the one that its call goes to, the one that sets the local coordinates again and the one that goes back to the
/// list), 32 bytes each (ST-013-R3 §6).
#define DRAW_LIST_RUN_PARTS_SIZE(capacity, places, parts)							\
	((uint32_t)(places) * ((uint32_t)(capacity) + (3U * (uint32_t)(parts))) * sizeof(vdp1_cmdt_t))

/// The most called runs of the frames' region in one list (draw_list_run_region_init, #1183): four times a fight's one
/// scene. //? no program has asked for more
#define DRAW_LIST_RUN_REGION_MAX 8

/// DRAW_LIST_RUN_PARTS_SIZE of a run of one part.
#define DRAW_LIST_RUN_SIZE(capacity, places)	DRAW_LIST_RUN_PARTS_SIZE(capacity, places, 1)

/// A called run (#1180): the program's command tables, sent to VDP1 VRAM of the program's own by the SCU's DMA and
/// drawn by one table of the list, a skip call, at a depth (ST-013-R3 §6.1, p. 72, and §6.2, p. 78), as a kept run
/// is (draw_list_kept_t), for tables made again every frame by somebody else. Its fields are draw_list's.
///
/// ### A frame
/// draw_list_run_add takes the place in the sort, when the list is made; draw_list_run_put or
/// draw_list_run_linked_put sends the tables, before or after it, until draw_list_submit(). A list in which a
/// run was added and not sent stops the program at draw_list_submit. Sending 0 tables draws nothing. The order of
/// the two is free, one call each a frame; a second add of the run in the same list draws it again, in a window with
/// the same local coordinates.
///
/// ### Several arrays
/// A run's tables may come from more than one array (#1181), as long as all of them together are no more than it
/// holds. draw_list_run_put is the run's tables; draw_list_run_append sends another array after what the run has in
/// this list, each when it is ready, until draw_list_submit(). An array linked by CMDLINK goes first
/// (draw_list_run_linked_put), and the arrays of one chain, as a scene of the two SH-2s leaves them
/// (bones_scene_link, mic3d/bones.h), go together with draw_list_run_chain_put:
///
///     static draw_list_run_t scene_run;   // draw_list_run_init(&scene_run, vram, 1200, 2), once
///
///     draw_list_begin(NULL);
///     draw_list_sprite_add(&mountains, 30);
///     draw_list_run_add(&scene_run, 20);
///     draw_list_sprite_add(&counter, 10);
///     // ... both SH-2s make the scene in slaves and masters ...
///     const uint32_t place = draw_list_run_place_get(&scene_run);
///
///     bones_scene_link(&scene, place, 1200, counts);
///     draw_list_run_chain_put(&scene_run, (vdp1_cmdt_t *[]){ slaves, masters }, counts, BONES_SCENE_WORKERS);
///     draw_list_submit();
///
/// ### Parts
/// A run made by draw_list_run_parts_init is cut in parts (#1181), each added at a depth of its own, in its own
/// window if the program likes (draw_list_run_part_add), before or after the tables are sent: what goes between two
/// parts goes through what the run holds, as the model bones_model_build leaves with its behind count. The parts are
/// sent in their order, every array of part 0, then every array of part 1, and so on (draw_list_run_part_append; an
/// earlier part can't be sent after a later one). A part with no tables draws nothing. draw_list_run_cut_put is one
/// array cut in parts 0 and 1:
///
///     static draw_list_run_t model_run;   // draw_list_run_parts_init(&model_run, vram, 442, 2, 2), once
///
///     draw_list_begin(NULL);
///     draw_list_run_part_add(&model_run, 0, 30);
///     draw_list_sprite_add(&ring, 20);    // through the model
///     draw_list_run_part_add(&model_run, 1, 10);
///     const uint32_t count = bones_model_build(&room, cmdts, &camera, &pose, &behind);
///     draw_list_run_cut_put(&model_run, cmdts, count, behind);
///     draw_list_submit();
///
/// A run of one part is the run of draw_list_run_init. The linked forms take a run of one part.
///
/// ### Two places
/// The VDP1 reads the run's tables while it draws them, so with two places (DRAW_LIST_RUN_SIZE(capacity, 2)) each
/// list writes the place the list before didn't name. That place is free once the list naming the newer one was
/// submitted and vdp1_sync_wait() has returned for it: draw_list_submit(); vdp1_sync(); vdp1_sync_wait(); each
/// frame, and the next frame's put after that. With one place the program waits for the VDP1 itself, as a kept
/// run of one place (draw_list_kept_t).
///
/// ### The transfer
/// vdp1_sync_cmdt_unread_put (#1106): the tables are in high work RAM (the SCU's DMA can't read low work RAM) and
/// stay as they are until vdp1_sync_put_wait() returns, which draw_list_submit() does before it sends the list.
typedef struct draw_list_run {
	/// Where its first place starts.
	vdp1_vram_t vram;
	/// The list serial (draw_list_submit's) its place was last chosen for.
	uint32_t serial;
	/// The list serial the tables were last sent for.
	uint32_t put_serial;
	/// The list being made when it was last added.
	uint32_t add_opened;
	/// The list being made when each part was last added.
	uint32_t part_opened[DRAW_LIST_RUN_PARTS_MAX];
	/// The local coordinates of the window of each part's last add.
	int16_vec2_t local[DRAW_LIST_RUN_PARTS_MAX];
	/// Where each part's tables start in a place.
	uint16_t part_first[DRAW_LIST_RUN_PARTS_MAX];
	/// How many tables each part has.
	uint16_t part_count[DRAW_LIST_RUN_PARTS_MAX];
	/// The most tables it holds.
	uint16_t capacity;
	/// The tables sent for this list.
	uint16_t count;
	/// 1 or 2.
	uint8_t places;
	/// The place being filled.
	uint8_t place;
	/// How many parts it has.
	uint8_t parts;
	/// The part being filled.
	uint8_t part;
	/// A run of the frames' region (places 0, #1183): the list it last took room for.
	uint32_t taken;
	/// Whether it had that room.
	bool room;
	/// Which run of that list's it is.
	uint8_t slot;
} draw_list_run_t;

/// Makes a called run in the program's VDP1 VRAM, with nothing in it.
///
/// @param run The run.
/// @param vram The VDP1 VRAM address of DRAW_LIST_RUN_SIZE(capacity, places) bytes, on 20H bytes, that nothing else
/// 	       writes (sprite_vram_alloc(SPRITE_VRAM_CHAR, ...) gives such a place).
/// @param capacity The most tables it holds.
/// @param places 2 to send it while the VDP1 draws the other, or 1 when the program waits for the VDP1 itself.
///
/// ### Example
/// @code{.c}
/// #include <sprite_vram.h>
///
/// static draw_list_run_t model;
/// sprite_vram_init(SPRITE_VRAM_CHAR_BLOCK_DEFAULT); // once, before the first alloc
/// void *vram = sprite_vram_alloc(SPRITE_VRAM_CHAR, DRAW_LIST_RUN_SIZE(442, 2), NULL);
/// draw_list_run_init(&model, (vdp1_vram_t)vram, 442, 2);
/// @endcode
void draw_list_run_init(draw_list_run_t *run, vdp1_vram_t vram, uint16_t capacity, uint8_t places);

/// The table number of VDP1 VRAM where element 0 of the next tables sent goes: the place for
/// bones_model_linked_build and for links made by hand. It holds from the call until the next draw_list_submit().
///
/// @param run The run.
/// @return The table number (VDP1 VRAM address / 32).
///
/// ### Example
/// @code{.c}
/// extern draw_list_run_t model;
/// const uint32_t place = draw_list_run_place_get(&model);
/// @endcode
uint32_t draw_list_run_place_get(draw_list_run_t *run);

/// Adds to the window open now the one table that calls the run, sorted by depth among the window's others. The
/// tables it draws are the ones sent for this list, before this call or after it.
///
/// @param run The run.
/// @param depth The depth for sorting, as draw_list_sprite_add's.
/// @return true when the table was added; false for a depth past the window's far limit, and, in
/// 	        DRAW_LIST_MODE_REFUSE, for a full list.
///
/// ### Example
/// @code{.c}
/// extern draw_list_run_t model;
/// draw_list_begin(NULL);
/// draw_list_run_add(&model, 10);
/// // ... the slave makes the model's tables, then draw_list_run_put ...
/// @endcode
bool draw_list_run_add(draw_list_run_t *run, uint16_t depth);

/// Sends the run's tables, in their order: cmdts[0] is drawn first. See "What a table may have" above.
///
/// @param run The run.
/// @param cmdts The tables, in high work RAM; NULL only with a count of 0.
/// @param count How many; 0 draws nothing.
/// @return true when they were sent; false, the run drawing nothing, in DRAW_LIST_MODE_REFUSE, when count is more
/// 	        than the run holds.
///
/// ### Example
/// @code{.c}
/// extern draw_list_run_t model;
/// extern vdp1_cmdt_t cmdts[442]; // the program's own
/// extern uint16_t count;
/// draw_list_run_put(&model, cmdts, count);
/// draw_list_submit();
/// @endcode
bool draw_list_run_put(draw_list_run_t *run, const vdp1_cmdt_t *cmdts, uint16_t count);

/// As draw_list_run_put, for an array linked by CMDLINK as bones_model_linked_build leaves it (mic3d/bones.h), made
/// for draw_list_run_place_get(run): element first is drawn first. It writes cmdts[last]'s CMDLINK, to what goes
/// after the run.
///
/// @param run The run.
/// @param cmdts The array, in high work RAM; NULL only with a count of 0.
/// @param count How many tables, the whole array's.
/// @param first The element drawn first.
/// @param last The element drawn last.
/// @return As draw_list_run_put's.
///
/// ### Example
/// @code{.c}
/// extern draw_list_run_t model;
/// extern vdp1_cmdt_t cmdts[442]; // the program's own
/// // The program's: it links the tables as for that place, as bones_model_linked_build does.
/// extern void model_linked_make(vdp1_cmdt_t *to, uint32_t place, uint16_t *count, uint16_t *first, uint16_t *last);
/// uint16_t count, first, last;
/// model_linked_make(cmdts, draw_list_run_place_get(&model), &count, &first, &last);
/// draw_list_run_linked_put(&model, cmdts, count, first, last);
/// @endcode
bool draw_list_run_linked_put(draw_list_run_t *run, vdp1_cmdt_t *cmdts, uint16_t count, uint16_t first,
    uint16_t last);

/// Sends another array after what the run has in this list, in order (#1181): its cmdts[0] is drawn after the last
/// table sent before. With nothing sent yet it is the run's first. It may follow draw_list_run_put,
/// draw_list_run_linked_put or draw_list_run_chain_put; in a run of parts it goes to the part being filled. The array
/// is the DMA's until vdp1_sync_put_wait() returns, as draw_list_run_put's is, and the call waits for the transfer of
/// the array before it.
///
/// @param run The run.
/// @param cmdts The tables, in high work RAM; NULL only with a count of 0.
/// @param count How many.
/// @return true when they were sent; false, the run keeping what it had, in DRAW_LIST_MODE_REFUSE, when they are more
/// 	        than the room the run has left.
///
/// ### Example
/// @code{.c}
/// extern draw_list_run_t models;
/// extern vdp1_cmdt_t first[200], second[200]; // the program's own
/// extern uint16_t first_count, second_count;
/// draw_list_run_put(&models, first, first_count);
/// draw_list_run_append(&models, second, second_count);
/// @endcode
bool draw_list_run_append(draw_list_run_t *run, const vdp1_cmdt_t *cmdts, uint16_t count);

/// Sends the arrays of one chain, linked by CMDLINK, one after the other (#1181): the chain starts at element 0 of
/// cmdts[0], and its last table's link is the table after the last array, with the arrays made for
/// draw_list_run_place_get(run), as bones_scene_link() leaves a scene's two. Every table's jump mode is assign or skip
/// assign, and each links to a table of the arrays or to the one after them. A run of one part. The arrays are the
/// DMA's as draw_list_run_put's.
///
/// @param run The run.
/// @param cmdts The arrays, each in high work RAM, in the order they go to VDP1 VRAM.
/// @param counts How many tables of each are sent; one of 0 is passed over.
/// @param arrays How many arrays.
/// @return true when they were sent; false, the run drawing nothing, in DRAW_LIST_MODE_REFUSE, when they are more than
/// 	        the run holds.
///
/// ### Example
/// @code{.c}
/// #include <mic3d/bones.h>
/// extern draw_list_run_t scene_run;
/// extern bones_scene_t scene;
/// extern vdp1_cmdt_t slaves[600], masters[600]; // bones_scene_begin's
/// uint32_t counts[BONES_SCENE_WORKERS];
/// bones_scene_link(&scene, draw_list_run_place_get(&scene_run), 1200, counts);
/// draw_list_run_chain_put(&scene_run, (vdp1_cmdt_t *[]){ slaves, masters }, counts, BONES_SCENE_WORKERS);
/// @endcode
bool draw_list_run_chain_put(draw_list_run_t *run, vdp1_cmdt_t * const *cmdts, const uint32_t *counts,
    uint32_t arrays);

/// draw_list_run_init for a run cut in parts (#1181); see "Parts" above.
///
/// @param run The run.
/// @param vram The VDP1 VRAM address of DRAW_LIST_RUN_PARTS_SIZE(capacity, places, parts) bytes, as
/// 	       draw_list_run_init's.
/// @param capacity The most tables it holds, all its parts together.
/// @param places As draw_list_run_init's.
/// @param parts 1 to DRAW_LIST_RUN_PARTS_MAX.
///
/// ### Example
/// @code{.c}
/// #include <sprite_vram.h>
///
/// static draw_list_run_t model;
/// sprite_vram_init(SPRITE_VRAM_CHAR_BLOCK_DEFAULT); // once, before the first alloc
/// void *vram = sprite_vram_alloc(SPRITE_VRAM_CHAR, DRAW_LIST_RUN_PARTS_SIZE(442, 2, 2), NULL);
/// draw_list_run_parts_init(&model, (vdp1_vram_t)vram, 442, 2, 2);
/// @endcode
void draw_list_run_parts_init(draw_list_run_t *run, vdp1_vram_t vram, uint16_t capacity, uint8_t places,
    uint8_t parts);

/// As draw_list_run_add, for one part of the run: draw_list_run_add is part 0's.
///
/// @param run The run.
/// @param part The part, under the run's parts.
/// @param depth As draw_list_run_add's.
/// @return As draw_list_run_add's.
///
/// ### Example
/// @code{.c}
/// extern draw_list_run_t model;
/// draw_list_begin(NULL);
/// draw_list_run_part_add(&model, 0, 30); // the far side
/// draw_list_run_part_add(&model, 1, 10); // the near side
/// @endcode
bool draw_list_run_part_add(draw_list_run_t *run, uint8_t part, uint16_t depth);

/// As draw_list_run_append, to one part of the run: the one being filled or a later one.
///
/// @param run The run.
/// @param part The part, under the run's parts and not under the one of the send before.
/// @param cmdts As draw_list_run_append's.
/// @param count How many.
/// @return As draw_list_run_append's.
///
/// ### Example
/// @code{.c}
/// extern draw_list_run_t models; // of 2 parts
/// extern vdp1_cmdt_t a[200], b[200]; // two models, as bones_model_build leaves them
/// extern uint32_t a_count, a_behind, b_count, b_behind;
/// draw_list_run_part_append(&models, 0, a, a_behind);
/// draw_list_run_part_append(&models, 0, b, b_behind);
/// draw_list_run_part_append(&models, 1, &a[a_behind], a_count - a_behind);
/// draw_list_run_part_append(&models, 1, &b[b_behind], b_count - b_behind);
/// @endcode
bool draw_list_run_part_append(draw_list_run_t *run, uint8_t part, const vdp1_cmdt_t *cmdts, uint16_t count);

/// Sends one array cut in two (#1181), replacing what the run had: cmdts[0] to cmdts[cut - 1] are part 0 and the rest
/// part 1.
///
/// @param run The run, of 2 parts or more.
/// @param cmdts As draw_list_run_put's.
/// @param count How many in the whole array.
/// @param cut How many of them are part 0's, up to count.
/// @return As draw_list_run_put's.
///
/// ### Example
/// @code{.c}
/// #include <mic3d/bones.h>
/// extern draw_list_run_t model; // of 2 parts
/// extern const bones_room_t room;
/// extern const bones_camera_t camera;
/// extern const bones_pose_t pose;
/// extern vdp1_cmdt_t cmdts[442];
/// uint32_t behind;
/// const uint32_t count = bones_model_build(&room, cmdts, &camera, &pose, &behind);
/// draw_list_run_cut_put(&model, cmdts, count, behind);
/// @endcode
bool draw_list_run_cut_put(draw_list_run_t *run, const vdp1_cmdt_t *cmdts, uint16_t count, uint16_t cut);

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

/// The list in two places (#1182). The VDP1 reads the list's tables while it draws, so with the list at table 0 the
/// program waits for it to end before the next submit, and the CPU's work and the VDP1's of a frame are one after the
/// other. With a frames' region, draw_list_submit() sends the list, by the SCU's DMA, to a place of the region that
/// the list shown isn't in, and draws nothing: draw_list_show() makes it the list that is drawn, by writing one word,
/// table 0's CMDLINK (ST-013-R3 §6.2, p. 78), table 0 being a skip assign to the list. The loop:
///
///     draw_list_frames_set(VDP1_VRAM(0x20), 800);   // once: room for two lists of 400 tables
///
///     for (;;) {
///         draw_list_begin(NULL);
///         // ... adds, while the VDP1 draws the list before ...
///         draw_list_submit();   // doesn't wait for the VDP1
///         draw_list_show();     // waits for the list before to be on the screen; this one starts to be drawn
///     }
///
/// The list shown is drawn while the next frame is made, so what it reads besides the list has to be left alone too: a
/// called run has two places (one place stops the program), a kept run that is written again has two, and the textures
/// and Gouraud tables of the list shown are not written over until the next draw_list_show(). A kept run written for a
/// list that was refused is written again over the place the list shown calls.
///
/// draw_list_show() makes the calls of vdp1_sync_wait() and vdp1_sync() itself: the program makes neither for its
/// lists. What the program has to have done before the next draw_list_begin() or submit is draw_list_show(), and no
/// called run or kept run of two places is written between a submit and its show. In the automatic interval the loop is
/// another: see "The automatic interval" below.
///
/// The region holds two frames: with the two lists no longer than it, nothing waits in the submit. A list that doesn't
/// fit beside the one shown waits for that one to be drawn and on the screen, and then has the region to itself; one
/// longer than the region stops the program, or is refused in DRAW_LIST_MODE_REFUSE: it is not shown, the one before
/// stays, and draw_list_refused_get() counts it.
///
/// ### The automatic interval
/// With vdp1_sync_interval_set(0) the VDP1 draws from table 0 at every change (ST-013-R3 §4.2, p. 38), and
/// draw_list_show() returns at once: the next V-blank-in writes table 0's CMDLINK, and the program goes on with the next
/// frame. The loop, with the VDP2 registers that go with a list (scrolls, the back screen):
///
///     draw_list_begin(NULL);
///     // ... adds ...
///     draw_list_submit();
///
///     const uint32_t sr_mask = cpu_intc_mask_get();
///     cpu_intc_mask_set(15);
///     draw_list_show();
///     // ... this frame's VDP2 registers ...
///     vdp2_sync();
///     cpu_intc_mask_set(sr_mask);
///
/// - A vdp2_sync() made with the show, both with interrupts masked and the show first, is taken by the same V blank as
///   the CMDLINK, and its registers are sent one V blank later: that is when they show with the list's sprites, two
///   fields after the CMDLINK. The registers are as they were in the V blank of the CMDLINK, so the next frame's are
///   written after it, as in the loop above. VRAM and color RAM, written or queued, don't wait: what a list's picture
///   needs there is written over only once it is on the screen.
/// - A second draw_list_show() before the first one's change waits for it: a loop faster than a field waits there.
///   vdp1_sync_wait() after a show returns at the change, as after vdp1_sync().
/// - Between a show and its change there are two lists about, the one being drawn and the pending one.
///   draw_list_submit() and draw_list_run_room_take() take what neither has, and only without room wait for the change.
///   Writing a called run or a kept run of two places waits for it too, both places being read. Textures and Gouraud
///   tables of the list before are read until then (vdp1_sync_busy() false).
/// - For nothing to wait, the region holds three of the longest frames; two hold the program as long as before the
///   change. After the change only the list shown is left, which may be in the middle of the region when the lengths
///   differ: with less than three of the longest, a frame may find no place for a piece of it, and stops the program or
///   is refused.
///
/// ### Frame change modes
/// The picture is one whole list in each:
/// - variable interval (vdp1_sync_interval_set() negative; the VDP1's manual change mode, ST-013-R3 §4.2, p. 38): the
///   list shown is drawn once, from draw_list_show(), and the buffers change when it has ended;
/// - fixed interval (positive): the same, at the interval's change. A list that takes the VDP1 longer than the interval
///   is cut there, as with one place;
/// - automatic interval (0): see above. A list longer than a field is cut, as with one place;
/// - VDP1_SYNC_CHANGE_COMMIT and VDP1_SYNC_CHANGE_TOGETHER (vdp1_sync_change_set()): the buffers change with the
///   program's VDP2 commit, so vdp2_sync() for the list shown is called before the next draw_list_show(), or
///   draw_list_submit() of a list that has to wait, which would otherwise never return.
///
/// ### Cost
/// //? Measured on chevoz (tests/draw_list_frames and draw_list_auto), not on a console. A list of 35 tables that takes
/// the VDP1 most of a field, made by a CPU that takes half of one, was shown 60 times a second in two places and 30 in
/// one. Its submit, which only starts the DMA, took 930 SH-2 cycles at most without asserts and 1,060 with them; a
/// submit waits for the transfer of what was sent before it, as the called runs' DMA. In the automatic interval, with
/// the CPU and the VDP1 each some 80 % of a field, 120 lists took 120 fields, and a draw_list_show() with nothing to
/// wait for 1,256 cycles.
///
/// ### Called runs in the region
/// A called run with two places holds twice the longest it can be, always. A run made with draw_list_run_region_init
/// (#1183) has no VRAM of its own: each frame it takes, from the same region as the list, the tables it is going to
/// have (draw_list_run_room_take), so the region holds two frames of what they are, whatever the split between the list
/// and the runs:
///
///     draw_list_run_region_init(&scene_run, 1);      // once
///     ...
///     draw_list_begin(NULL);
///     draw_list_run_add(&scene_run, 20);
///     // ... adds, and both SH-2s make the scene ...
///     const uint32_t made = bones_scene_count_get(&scene, 0) + bones_scene_count_get(&scene, 1);
///
///     draw_list_run_room_take(&scene_run, made);      // waits for the VDP1 only if it doesn't fit beside
///     bones_scene_link(&scene, draw_list_run_place_get(&scene_run), made, counts);
///     draw_list_run_chain_put(&scene_run, cmdts, counts, BONES_SCENE_WORKERS);
///     draw_list_submit();
///     draw_list_show();
///
/// The list's own tables are taken at draw_list_submit(), when their count is known, and the runs' calls are written
/// then: draw_list_run_add() may be before or after draw_list_run_room_take(). A frame takes its runs' tables, 3 more for
/// each part, and the list's; one that doesn't fit beside the frame shown waits for it in the take or in the submit, and
/// is drawn whole.
///
/// ### Frame change modes
/// The picture is one whole list in each:
/// - variable interval (vdp1_sync_interval_set() negative; the VDP1's manual change mode, ST-013-R3 §4.2, p. 38): the
///   list shown is drawn once, from draw_list_show(), and the buffers change when it has ended;
/// - fixed interval (positive): the same, at the interval's change. A list that takes the VDP1 longer than the interval
///   is cut there, as with one place;
/// - automatic interval (0, ST-013-R3 §4.2, p. 38): the VDP1 draws from table 0 at every change. draw_list_show()
///   returns after the change that starts the new list's drawing, so it takes a field and the CPU's work of a frame is
///   what is left of the one after. A list longer than a field is cut, as with one place, and two lists always have to
///   fit in the region together;
/// - VDP1_SYNC_CHANGE_COMMIT and VDP1_SYNC_CHANGE_TOGETHER (vdp1_sync_change_set()): the buffers change with the
///   program's VDP2 commit, so vdp2_sync() for the list shown is called before the next draw_list_show(), or
///   draw_list_submit() of a list that has to wait, which would otherwise never return.
///
/// ### Cost
/// //? Measured on chevoz (tests/draw_list_frames), not on a console. A list of 35 tables that takes the VDP1 most of a
/// field, made by a CPU that takes half of one, was shown 60 times a second in two places and 30 in one. Its
/// submit, which only starts the DMA, took 930 SH-2 cycles at most without asserts and 1,060 with them.

/// Gives the frames' region, or takes it back with tables 0: from the next draw_list_begin() on, each list goes to a
/// place of it that the VDP1 isn't reading. See "The list in two places" above. It waits for the last list to be drawn,
/// and until the first draw_list_show() nothing is drawn. Call it with no list begun.
///
/// @param vram Where the region starts, on 20H bytes and not table 0: VDP1_VRAM(0x20) for the command table region,
/// 	       which vdp1_vram_partitions_set() then sizes for two lists, or any VRAM nothing else writes.
/// @param tables Its length in tables of 32 bytes: two of the longest lists, for no submit ever to wait; 0 for the list
/// 	       at table 0 again.
///
/// ### Example
/// @code{.c}
/// draw_list_frames_set(VDP1_VRAM(0x20), 800);
/// @endcode
void draw_list_frames_set(vdp1_vram_t vram, uint16_t tables);

/// Draws the list last submitted (#1182): waits for the list shown before to be drawn and on the screen, writes table
/// 0's CMDLINK, and starts the drawing and the sync (vdp1_sync_render, vdp1_sync). In the automatic interval the
/// CMDLINK is written by the next V-blank-in and the call returns at once. With nothing submitted since the last one it
/// does nothing. See "The list in two places" above.
///
/// ### Example
/// @code{.c}
/// draw_list_frames_set(VDP1_VRAM(0x20), 800); // once
/// draw_list_begin(NULL);
/// draw_list_submit();
/// draw_list_show();
/// @endcode
void draw_list_show(void);

/// A called run whose tables go in the frames' region (#1183): no VRAM of its own, and no capacity but what each frame
/// takes with draw_list_run_room_take(). Every other call of a run holds for it. See "Called runs in the region" above.
///
/// @param run The run to make; its memory is the program's.
/// @param parts 1, or 2 to DRAW_LIST_RUN_PARTS_MAX for a run cut in parts.
///
/// ### Example
/// @code{.c}
/// static draw_list_run_t scene_run;
///
/// draw_list_run_region_init(&scene_run, 1);
/// @endcode
void draw_list_run_region_init(draw_list_run_t *run, uint8_t parts);

/// Takes room in the frames' region for this list's tables of a run made with draw_list_run_region_init(): once a list,
/// after draw_list_begin() and before the run's sends and draw_list_run_place_get(). It waits for the frame shown when
/// there is no room beside it. false, with the tables not drawn and draw_list_refused_get() counting it, when the region
/// has no room for them in DRAW_LIST_MODE_REFUSE; in DRAW_LIST_MODE_STOP that stops the program.
///
/// @param run The run, made with draw_list_run_region_init().
/// @param count The tables the run is going to be sent, all its parts together.
/// @return Whether it has the room.
///
/// ### Example
/// @code{.c}
/// static draw_list_run_t scene_run;                  // draw_list_run_region_init() once
/// static vdp1_cmdt_t cmdts[640] __aligned(32);
///
/// draw_list_run_room_take(&scene_run, 640);
/// draw_list_run_put(&scene_run, cmdts, 640);
/// @endcode
bool draw_list_run_room_take(draw_list_run_t *run, uint16_t count);

/// Sorts the last window, closes the list with the end and puts it at table 0, where the VDP1 starts reading
/// every frame (§5.4, p. 66), with vdp1_sync_cmdt_put and vdp1_sync_render. The program then calls vdp1_sync
/// and vdp1_sync_wait as it always does.
///
/// With a frames' region (draw_list_frames_set) it sends the list to the region instead and neither draws it nor waits
/// for the VDP1: draw_list_show() follows.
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
