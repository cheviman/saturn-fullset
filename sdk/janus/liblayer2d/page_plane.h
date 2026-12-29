/**
 *    Name:         page_plane.h
 *    Description:  NBG0 and NBG1 whose characters, pattern names and line tables the program writes by itself, in one
 *                  copy or in two that change with the frame (#1146). The layer places them in VDP2 VRAM, plans the
 *                  banks and cycle patterns (plane_banks, #123), writes the registers and gives the program the
 *                  addresses. It copies nothing and keeps nothing in work RAM: the program's loops write the words.
 *                  sdk/tests/page_planes judges it.
 *    Version:      0.2.0
 *    Created:      29-12-2026
 *    Modified:     29-12-2026 (0.2.0: page_plane_lines_fields_get, a line table's fields by frame, #1157)
 *    Author:       Sebastian Toyos
 */

/**
 * @file
 * @brief NBG0 and NBG1 whose characters, pattern names and line tables the program writes by itself, in one copy or in
 * two that change with the frame (#1146).
 *
 * scroll_plane.h takes a tile set and a map and streams them. This one is for a program whose names and characters are
 * its own, written or changed while it runs.
 *
 * What a program gives (page_plane_layout_t): the bytes of characters, how many pages of 64 x 64 names, and for each
 * screen its colours and the map of which pages planes A to D show (ST-058-R2 p. 87). Characters are cells of 8 x 8
 * dots and names are two words (Figure 4.9, p. 69). Both screens read the same characters.
 *
 * Copies. With two, each has its own characters and pages; the registers name the pages of one of them (the shown
 * copy), and page_plane_copy_flip() names the other's. A two-word name holds its character's number, so the names of a
 * copy name that copy's characters: the program adds page_plane_copy_t's first_char to the numbers it writes. With one
 * copy the same calls work, the shown and the spare copy are one and the flip changes nothing.
 *
 * Everything goes to the VDP2 with the program's next vdp2_sync() (or the commit of vdp_frame.h). When a copy or a
 * table is free to be written again:
 * - the shown copy is written while it is on the screen: in the V blank, or the picture shows the writes half done;
 * - the spare copy and the tables that page_plane_lines_get() and page_plane_columns_get() give are written at any
 *   time, but only once the commit before has been taken: after vdp2_sync_wait() has returned. What a commit took off
 *   the screen is read until the V blank that applies it;
 * - after page_plane_copy_flip() the copy that was shown is the spare one once vdp2_sync_wait() has returned.
 * The calls that hand out a table, and the flip, stop with an assert while a vdp2_sync() is pending.
 *
 * A line table's fields. The layout says the most a screen's table has (page_plane_screen_t.lines) and the room is made
 * for them. page_plane_lines_get() gives a table of all of them; page_plane_lines_fields_get() gives one of some of
 * them, for a frame that needs, say, x alone. The fields are of the table handed out: its register goes with the same
 * vdp2_sync() as the table, and they stay until a later call gives that screen another table.
 *
 * A program's frame, with a layout of two screens that both have lines of x and y:
 * @code{.c}
 * extern page_plane_t planes; // set with page_plane_set
 * extern const uint32_t x[224], y[224]; // the frame's scroll, 16.16
 * vdp2_sync_wait();	// the last commit is taken, in the V blank
 * // Few cells: into the copy on the screen, now.
 * const page_plane_copy_t *const shown = page_plane_copy_get(&planes, PAGE_PLANE_SHOWN);
 * shown->page[0][64 * 3 + 5] = shown->first_char + 7;
 * // The frame's tables, during the display.
 * uint32_t *const lines = page_plane_lines_get(&planes, VDP2_SCRN_NBG0);
 * for (uint32_t i = 0; i < 224; i++) {
 * 	lines[2 * i] = x[i];
 * 	lines[2 * i + 1] = y[i];
 * }
 * vdp2_sync();
 * vdp2_sync_wait();
 *
 * // A whole scene: into the other copy, then ask for it.
 * const page_plane_copy_t *const spare = page_plane_copy_get(&planes, PAGE_PLANE_SPARE);
 * for (uint32_t i = 0; i < 64 * 64; i++) {
 * 	spare->page[0][i] = spare->first_char;
 * }
 * page_plane_copy_flip(&planes);
 * vdp2_sync();
 * vdp2_sync_wait();	// now the old copy is free
 * @endcode
 *
 * Costs, measured on the native (saturn-chevoz a9ed3799, a Release build with asserts, code in high work RAM, cache
 * on), in SH-2 cycles at 26.9 MHz, a call with its arguments and without the program's own loop, for two screens both
 * with lines and columns (sdk/tests/page_planes prints them). Each call is register writes and address sums:
 * - page_plane_copy_get(): under 10.
 * - page_plane_lines_get(): 155 (the line table's register, after asking whether a vdp2_sync is pending).
 * - page_plane_lines_fields_get(): not measured (sdk/tests/page_planes prints it, with the cycles of writing a frame's
 *   tables of one field and of two).
 * - page_plane_columns_get(): 140 (110 with one screen).
 * - page_plane_columns_off(): under 10.
 * - page_plane_map_set(): 920 (vdp2_scrn_map_plane_set for each of the four planes).
 * - page_plane_copy_flip(): 1040 (550 with one screen).
 */

#ifndef _LAYER2D_PAGE_PLANE_H_
#define _LAYER2D_PAGE_PLANE_H_

#include <stdbool.h>
#include <stdint.h>

#include <sys/cdefs.h>

#include <vdp2/scrn.h>

#include "plane_banks.h"

__BEGIN_DECLS

/// The screens the layer takes: NBG0 and NBG1, the ones with line and vertical cell scroll (ST-058-R2 p. 131, p. 134).
#define PAGE_PLANE_SCREENS	2
/// The planes of a normal screen's map, A to D (p. 87).
#define PAGE_PLANE_MAP_PLANES	4
/// The most pages of one copy: all the copies' pages together lie in one bank of 20000H bytes, a page of 64 x 64
/// two-word names being 4000H (Table 4.8, p. 84). With two copies the second starts on a multiple of the largest plane
/// of the screens, as a plane of 2 or 4 pages ignores the low bits of its map number (its note): `pages` rounded up to
/// that plane, and `pages` again, are what must fit in the 8. 3 pages under a plane of 2 take 7 of them.
#define PAGE_PLANE_PAGES_MAX	8
/// The bytes of one page: 64 x 64 names of 4 bytes.
#define PAGE_PLANE_PAGE_BYTES	0x4000UL
/// The names along a page's side.
#define PAGE_PLANE_PAGE_NAMES	64

/** One screen of a page_plane_layout_t: its colours, its map of pages and its line and column scroll. */
typedef struct page_plane_screen {
	/** True when the screen is displayed. */
	bool on;
	/** The characters' colour count, as CHCTLA takes it for that screen (pp. 59-61). */
	plane_banks_colours_t colours;
	/// ZMCTL's designation (p. 129): 1 or 0 for none, 2 (up to 1/2) or 4 (up to 1/4): the reads a horizontal
	/// coordinate increment above 1 needs.
	uint8_t reduction;
	/** Priority, 0 to 7; 0 hides the screen (PRINA). */
	uint8_t priority;
	/** The dot code 0 is drawn as a colour (NxTPON, p. 49) instead of being transparent. */
	bool opaque;
	/// The plane's size in pages (PLSZ): VDP2_SCRN_PLANE_SIZE_1X1 (64 x 64 names), 2X1 (128 x 64) or 2X2.
	vdp2_scrn_plane_size_t plane_size;
	/// The first page of each of planes A to D (A and B side by side, C and D under them). A plane of more than one
	/// page takes consecutive pages from a multiple of its size. The same page may be named more than once.
	uint8_t map[PAGE_PLANE_MAP_PLANES];
	/// The line scroll table's fields (SCRCTL, p. 137): VDP2_SCRN_LS_TYPE_HORZ, _VERT and _ZOOM_HORZ ORed, or 0 for no
	/// table. The most a frame's table has: page_plane_lines_fields_get() may ask for fewer.
	vdp2_scrn_ls_type_t lines;
	/// The lines an entry of the table holds for: 1, 2, 4 or 8 (NxLSS, p. 137). Ignored with no table.
	uint8_t line_interval;
	/// The screen takes the vertical cell scroll while page_plane_columns_get() has asked for it (p. 134).
	bool columns;
} page_plane_screen_t;

/** What a program asks the layer to place. */
typedef struct page_plane_layout {
	/** 1 or 2. */
	uint8_t copies;
	/** Bytes of characters of one copy, a multiple of 20H, the character number's unit (Table 4.2, p. 53). */
	uint32_t char_bytes;
	/// Pages of one copy, 1 to PAGE_PLANE_PAGES_MAX; with two copies, the gap before the second counts too
	/// (PAGE_PLANE_PAGES_MAX).
	uint8_t pages;
	/** The bank (vdp2_vram_bank_t) of the characters (all copies'; the first of two if they span), or PLANE_BANKS_ANY. */
	uint8_t cg_bank;
	/** The bank of the pages (all copies'), or PLANE_BANKS_ANY. */
	uint8_t pn_bank;
	/** The bank of the line scroll and vertical cell scroll tables, or PLANE_BANKS_ANY. */
	uint8_t tables_bank;
	/** Bytes at the end of each bank the program keeps (plane_banks.h); dbgio's are kept by themselves. */
	uint32_t reserved[PLANE_BANKS_BANKS];
	/** Bit n: the CPU reads or writes bank n during the display (plane_banks.h's cpu_banks). */
	uint8_t cpu_banks;
	/** NBG0 and NBG1. */
	page_plane_screen_t nbg[PAGE_PLANE_SCREENS];
} page_plane_layout_t;

/** The addresses of one copy, all of them in VDP2 VRAM. */
typedef struct page_plane_copy {
	/** The characters, layout.char_bytes of them. */
	void *chars;
	/// The character number of the first one, for the names (Figure 4.9, p. 69): the character at byte n of chars is
	/// first_char + n / 20H.
	uint32_t first_char;
	/// Each page: PAGE_PLANE_PAGE_NAMES x PAGE_PLANE_PAGE_NAMES names of one longword, row after row. NULL past
	/// layout.pages.
	uint32_t *page[PAGE_PLANE_PAGES_MAX];
} page_plane_copy_t;

/** Which copy page_plane_copy_get() is asked for. */
typedef enum page_plane_which {
	/** The copy the registers name (the one on the screen, or the one the next commit puts there). */
	PAGE_PLANE_SHOWN,
	/** The other one; the same as the shown one with one copy. */
	PAGE_PLANE_SPARE
} page_plane_which_t;

/** The layer's state. The fields are read-only for the program. */
typedef struct page_plane {
	/** The layout page_plane_set() was given. */
	page_plane_layout_t layout;
	/** The banks and cycle patterns plane_banks worked out. */
	plane_banks_plan_t plan;
	/** The addresses of each copy. */
	page_plane_copy_t copy[2];
	/// Longwords of an entry of each screen's line table with all the layout's fields, in the order x, y, zoom (Figure
	/// 5.4, p. 132). A table of page_plane_lines_fields_get() has as many as the fields it asked, not these.
	uint8_t line_fields[PAGE_PLANE_SCREENS];
	/** Entries of each screen's line table: the screen's lines over the interval. 0 with no table. */
	uint16_t line_entries[PAGE_PLANE_SCREENS];
	/// Longwords between two columns' values in the column table: the number of screens that take it (2 with both,
	/// NBG0's value first; Figure 5.7, p. 135).
	uint8_t column_stride;
	/** Columns of 8 dots in the column table: the screen's width over 8, and one. */
	uint16_t column_count;
	/** Each screen's two line tables in VDP2 VRAM (byte offsets). */
	uint32_t lines_vram[PAGE_PLANE_SCREENS][2];
	/** The two column tables (byte offsets). */
	uint32_t columns_vram[2];
	/** The copy the registers name. */
	uint8_t shown;
	/** Which of each screen's two line tables the registers name. */
	uint8_t lines_shown[PAGE_PLANE_SCREENS];
	/** Which of the two column tables the registers name. */
	uint8_t columns_shown;
} page_plane_t;

/**
 * Places the screens: works out the banks and cycle patterns (plane_banks_set, cpu_banks included), places the
 * characters and pages of the copies and two of each table, zeroes them all (a zoom starting at 1) and writes the
 * registers: cell format, map, line scroll, reduction, scroll 0, priority and display. It stops with an assert naming
 * what a screen can't take (and plane_banks' assert what the banks can't feed). The screens it doesn't take are left
 * off, but dbgio's NBG3 is as dbgio has it. The vertical cell scroll starts off. The program loads the colour RAM
 * (vdp2_cram_offset_set) itself. It writes VRAM with the CPU: call it with the display off or before the screens
 * matter. The registers go with the next vdp2_sync().
 *
 * @param planes The layer's state, filled.
 * @param layout What to place; copied into planes.
 *
 * ### Example
 * @code{.c}
 * static page_plane_t planes;
 * const page_plane_layout_t layout = {
 * 	.copies = 2, .char_bytes = 0x10000, .pages = 4,
 * 	.cg_bank = PLANE_BANKS_ANY, .pn_bank = PLANE_BANKS_ANY, .tables_bank = PLANE_BANKS_ANY,
 * 	.cpu_banks = 0x0F,
 * 	.nbg = {
 * 		{ .on = true, .colours = PLANE_BANKS_COLOURS_16, .priority = 2, .plane_size = VDP2_SCRN_PLANE_SIZE_1X1,
 * 		    .map = { 0, 0, 1, 1 }, .lines = VDP2_SCRN_LS_TYPE_HORZ, .line_interval = 1, .columns = true },
 * 		{ .on = true, .colours = PLANE_BANKS_COLOURS_16, .priority = 3, .plane_size = VDP2_SCRN_PLANE_SIZE_2X1,
 * 		    .map = { 2, 2, 2, 2 } }
 * 	}
 * };
 * page_plane_set(&planes, &layout);
 * vdp2_sync();
 * @endcode
 */
extern void page_plane_set(page_plane_t *planes, const page_plane_layout_t *layout);

/**
 * The addresses of a copy: two address sums and no register.
 *
 * @param planes The layer, set.
 * @param which The copy shown or the spare one; the spare is free once the last commit is taken (see the file's top).
 * @return The copy, valid as long as planes; with one copy both are the same.
 *
 * ### Example
 * @code{.c}
 * extern page_plane_t planes; // set with page_plane_set
 * const page_plane_copy_t *const copy = page_plane_copy_get(&planes, PAGE_PLANE_SPARE);
 * copy->page[1][0] = copy->first_char + 3; // the character 60H bytes into copy->chars
 * @endcode
 */
extern const page_plane_copy_t *page_plane_copy_get(const page_plane_t *planes, page_plane_which_t which);

/**
 * Asks for the other copy to be shown: writes the screens' map registers, which the next vdp2_sync() takes. With one
 * copy it writes the same ones.
 *
 * @param planes The layer, set.
 *
 * ### Example
 * @code{.c}
 * extern page_plane_t planes; // set, the spare copy written
 * page_plane_copy_flip(&planes);
 * vdp2_sync();
 * @endcode
 */
extern void page_plane_copy_flip(page_plane_t *planes);

/**
 * Gives a screen its map of pages: map registers only, of the shown copy (the one the last flip named).
 *
 * @param planes The layer, set.
 * @param screen VDP2_SCRN_NBG0 or VDP2_SCRN_NBG1, one that is on.
 * @param map The first page of planes A to D, as page_plane_screen_t's map.
 *
 * ### Example
 * @code{.c}
 * extern page_plane_t planes; // set
 * static const uint8_t map[PAGE_PLANE_MAP_PLANES] = { 1, 1, 0, 0 };
 * page_plane_map_set(&planes, VDP2_SCRN_NBG0, map);
 * vdp2_sync();
 * @endcode
 */
extern void page_plane_map_set(page_plane_t *planes, vdp2_scrn_t screen, const uint8_t map[PAGE_PLANE_MAP_PLANES]);

/**
 * The frame's line table of a screen: the one that isn't on the screen, which the registers now name, so the next
 * vdp2_sync() shows it. The program writes all of it, line_entries entries of line_fields longwords each (x, y, zoom
 * increment, as 16.16 of which the chip reads 11 and 8 bits, Figure 5.4, p. 132; only the fields the layout asked).
 * The registers take those fields too, whatever a page_plane_lines_fields_get() before asked.
 * Call it once a screen a commit: a second call gives back the table on the screen. A frame that doesn't call it
 * keeps the table shown.
 *
 * @param planes The layer, set.
 * @param screen A screen with a line table.
 * @return The table, in VDP2 VRAM.
 *
 * ### Example
 * @code{.c}
 * extern page_plane_t planes; // set, NBG0 with a table of x alone
 * uint32_t *const lines = page_plane_lines_get(&planes, VDP2_SCRN_NBG0);
 * for (uint32_t i = 0; i < planes.line_entries[0]; i++) {
 * 	lines[i] = i << 16; // a dot further each line
 * }
 * vdp2_sync();
 * @endcode
 */
extern uint32_t *page_plane_lines_get(page_plane_t *planes, vdp2_scrn_t screen);

/**
 * page_plane_lines_get() with the frame's fields: the table that isn't on the screen, which the registers now name with
 * those fields alone. An entry is one longword for each field asked, next to each other in the order x, y, zoom
 * (Figures 5.4 and 5.5, pp. 132-133): x alone is line_entries longwords, x and zoom are two a line, the zoom second.
 * The interval is the layout's. Without y the lines go by the screen's vertical scroll register and increment
 * (vdp2_scrn_scroll_y_set; page_plane_set leaves 0), without x by its horizontal one. Call it, or
 * page_plane_lines_get(), once a screen a commit.
 *
 * @param planes The layer, set.
 * @param screen A screen with a line table.
 * @param fields VDP2_SCRN_LS_TYPE_HORZ, _VERT and _ZOOM_HORZ ORed: one at least, and only fields of the layout.
 * @return The table, in VDP2 VRAM.
 *
 * ### Example
 * @code{.c}
 * extern page_plane_t planes; // set, NBG0 with a table of x and y
 * uint32_t *const lines = page_plane_lines_fields_get(&planes, VDP2_SCRN_NBG0, VDP2_SCRN_LS_TYPE_HORZ);
 * for (uint32_t i = 0; i < planes.line_entries[0]; i++) {
 * 	lines[i] = i << 16; // x alone: a longword a line
 * }
 * vdp2_sync();
 * @endcode
 */
extern uint32_t *page_plane_lines_fields_get(page_plane_t *planes, vdp2_scrn_t screen, vdp2_scrn_ls_type_t fields);

/**
 * The frame's column table, and turns the vertical cell scroll on for the screens of the layout that take it: the
 * table that isn't on the screen, which the registers now name. column_count columns of column_stride longwords each
 * (a scroll as 16.16, Figure 5.7, p. 135), NBG0's before NBG1's. Call it once a commit, as page_plane_lines_get(). A
 * frame that doesn't call it keeps the table shown.
 *
 * @param planes The layer, set, with a screen that takes columns.
 * @return The table, in VDP2 VRAM.
 *
 * ### Example
 * @code{.c}
 * extern page_plane_t planes; // set, both screens with columns
 * uint32_t *const columns = page_plane_columns_get(&planes);
 * for (uint32_t c = 0; c < planes.column_count; c++) {
 * 	columns[c * planes.column_stride] = (c & 1) << 16; // NBG0's
 * 	columns[c * planes.column_stride + 1] = 0; // NBG1's
 * }
 * vdp2_sync();
 * @endcode
 */
extern uint32_t *page_plane_columns_get(page_plane_t *planes);

/**
 * Turns the vertical cell scroll off for both screens; the next vdp2_sync() takes it. page_plane_columns_get() turns
 * it on again.
 *
 * @param planes The layer, set.
 *
 * ### Example
 * @code{.c}
 * extern page_plane_t planes; // set
 * page_plane_columns_off(&planes);
 * vdp2_sync();
 * @endcode
 */
extern void page_plane_columns_off(page_plane_t *planes);

__END_DECLS

#endif /* !_LAYER2D_PAGE_PLANE_H_ */
