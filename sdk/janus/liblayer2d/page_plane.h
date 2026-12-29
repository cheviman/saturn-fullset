/**
 *    Name:         page_plane.h
 *    Description:  The normal scroll screens whose characters, pattern names and line tables the program writes by
 *                  itself, in one copy or in two or three that change with the frame (#1146). The layer places them in VDP2
 *                  VRAM, plans the banks and cycle patterns (plane_banks, #123), writes the registers and gives the program
 *                  the addresses. It copies nothing and keeps nothing in work RAM: the program's loops write the words.
 *                  sdk/tests/page_planes judges it.
 *    Version:      0.4.0
 *    Created:      29-12-2026
 *    Modified:     29-12-2026 (0.4.0: three copies and three column tables, for registers that go with a list, #1189);
 *                  29-12-2026 (0.3.1: page_plane_lines_off, and what a frame given up does to the tables, #1163);
 *                  29-12-2026 (0.3.0: 16 x 16 characters, NBG2 and NBG3, three line tables, the special priority and
 *                  the exchange of planes, #1163);
 *                  29-12-2026 (0.2.0: page_plane_lines_fields_get, a line table's fields by frame, #1157)
 *    Author:       Sebastian Toyos
 */

/**
 * @file
 * @brief The normal scroll screens whose characters, pattern names and line tables the program writes by itself, in one
 * copy or in two or three that change with the frame (#1146).
 *
 * scroll_plane.h takes a tile set and a map and streams them. This one is for a program whose names and characters are
 * its own, written or changed while it runs.
 *
 * What a program gives (page_plane_layout_t): the bytes of characters, how many pages of names, and for each screen its
 * colours and the map of which pages planes A to D show (ST-058-R2 p. 87). Names are two words (Figure 4.9, p. 69).
 * Everything below a screen's colours, priority and map is off unless the layout asks for it.
 *
 * Screens. NBG0 and NBG1 take line scroll tables and the vertical cell scroll; NBG2 and NBG3 only scroll whole, with
 * vdp2_scrn_scroll_x_set() and _y_set() (integers, chapter 5), in 16 or 256 colours (p. 61). All read the layout's
 * characters, but NBG2 and NBG3 may have their own set (own_char_bytes), one for both copies, planned in the same
 * banks. page_plane_screen_show() takes NBG2 or NBG3 off the display and back while the rest goes on. All take their
 * names from the same pages.
 *
 * Characters and pages. A character is one cell of 8 x 8 dots, or four of 16 x 16 (char_size, CHCTLA NxCHSZ, p. 63),
 * its cells one after another: upper left, upper right, lower left, lower right (Figure 4.7, p. 59). A name's character
 * number counts 20H bytes from VRAM's start whatever the size (Table 4.2, p. 53), so a 16 x 16 character of 256 colours
 * is 8 numbers long. A screen's page is 64 x 64 names of one cell, 4000H bytes, or 32 x 32 of 16 x 16, 1000H (Table
 * 4.8,
 * p. 84). The layout's `pages`, its maps and page_plane_copy_t's page[] count the smallest page of its screens: 1000H
 * when one has 16 x 16 characters, else 4000H. There a screen of 8 x 8 characters takes 4 of them a page, one after
 * another from a multiple of 4. A plane of 2 or 4 pages is pages side by side (A B) and under them (C D), not one long
 * array: with 16 x 16 and a plane of 2 x 2, the name (cx, cy) of 64 x 64 is
 * page[map + (cy / 32) * 2 + cx / 32][(cy % 32) * 32 + cx % 32].
 *
 * The special priority by character (chapter 11): a screen with special_priority takes its priority number's bit 0 from
 * each name's PAGE_PLANE_NAME_PRIORITY, or from its dots' codes too (mode 2, vdp2_scrn_sf_codes_set).
 *
 * Copies. With two or three, each has its own of the layout's characters and pages; the registers name the pages of one
 * of them (the shown copy), and page_plane_copy_flip() names the next one's, the spare copy, in turn. A two-word name
 * holds its character's number, so the names of a copy name that copy's characters: the program adds
 * page_plane_copy_t's first_char to the numbers it writes. With one copy the same calls work, the shown and the spare
 * copy are one and the flip changes nothing.
 *
 * Everything goes to the VDP2 with the program's next vdp2_sync() (or the commit of vdp_frame.h). When a copy or a
 * table is free to be written again:
 * - the shown copy is written while it is on the screen: in the V blank, or the picture shows the writes half done;
 * - the spare copy and the tables that page_plane_lines_get() and page_plane_columns_get() give are written at any
 *   time, but only once the commit before has been taken: after vdp2_sync_wait() has returned. What a commit took off
 *   the screen is read until the V blank that applies it;
 * - after page_plane_copy_flip() the copy that was shown is the spare one once vdp2_sync_wait() has returned;
 * - a screen's own set is written as the shown copy is.
 * The calls that hand out a table, and the flip, stop with an assert while a vdp2_sync() is pending.
 *
 * Registers that go with a list (#1189). With draw_list.h's frames' region in the automatic interval (#1182), a
 * vdp2_sync() made with draw_list_show() is taken at one V blank and its registers are sent at the next one, and
 * vdp2_sync_wait() returns at the first. What the commit before took off is on the screen for that field still, so
 * two places aren't enough. A program that does this asks for three of what it writes while it runs: copies = 3,
 * line_tables = 3 on the screens with lines and column_tables = 3. What is handed out after vdp2_sync_wait() is then
 * off the screen, as long as each flip and each table handed out has its own vdp2_sync(). There the shown copy reaches
 * the screen a field after the V blank that vdp2_sync_wait() returned at, and the one before it is on the screen until
 * then.
 *
 * A commit that waits. With VDP1_SYNC_CHANGE_TOGETHER and a variable interval (vdp1_sync_change_set, #1147),
 * vdp2_sync() keeps the registers it found, and its V blank sends those when the VDP1's list has ended: the program
 * writes the next frame's while it waits. A screen with line_tables 3 has a table for that: one on the screen, one
 * waiting and one being written. There page_plane_lines_get() and page_plane_lines_fields_get() of such a screen,
 * page_plane_lines_off(), page_plane_planes_exchange() and page_plane_screen_show() work with a commit pending. Only one
 * may be pending: vdp2_sync_wait() before the next vdp2_sync(). The other calls that hand out a table, and the flip,
 * still wait.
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
 * Costs, measured on the native (chevoz_headless built 28-12-2026, a Release build with asserts, code in high work RAM,
 * cache on), in SH-2 cycles at 26.9 MHz, a call with its arguments and without the program's own loop
 * (sdk/tests/page_planes prints them). Each call is register writes and address sums. For two screens both with
 * lines and
 * columns:
 * - page_plane_copy_get(): under 10.
 * - page_plane_lines_get(): 215 (the line table's register, after asking whether a vdp2_sync is pending).
 * - page_plane_lines_fields_get(): 235. Writing a frame's two tables of 224 lines takes about 3700 with one field and
 *   6400 with two.
 * - page_plane_columns_get(): 140 (110 with one screen).
 * - page_plane_columns_off(): under 10.
 * - page_plane_map_set(): 1110 (vdp2_scrn_map_plane_set for each of the four planes).
 * - page_plane_copy_flip(): 1110 (610 with one screen).
 * With four screens (options.c):
 * - page_plane_screen_show(): 195.
 * - page_plane_planes_exchange(): 1470.
 * - page_plane_copy_flip(): 2140.
 *
 * Bytes of VRAM of each table (and of the pages and characters, which the program sizes). A screen's line table: the
 * screen's lines over line_interval, x 4 x the number of fields, x line_tables (2 or 3): 224 lines of x and y in 2
 * tables are 3584, in 3 tables 5376. The column tables: (screen width / 8 + 1) x 4 x the screens that take them, x
 * column_tables (2 or 3): 164 a table with one screen at 320 dots. A page: 4000H or 1000H (above).
 */

#ifndef _LAYER2D_PAGE_PLANE_H_
#define _LAYER2D_PAGE_PLANE_H_

#include <stdbool.h>
#include <stdint.h>

#include <sys/cdefs.h>

#include <vdp2/scrn.h>

#include "plane_banks.h"

__BEGIN_DECLS

/// The screens the layer takes: NBG0 to NBG3, in that order in page_plane_layout_t.
#define PAGE_PLANE_SCREENS	4
/// NBG0 and NBG1, the ones with line and vertical cell scroll (ST-058-R2 p. 131, p. 134), which can exchange planes.
#define PAGE_PLANE_LINE_SCREENS	2
/// The planes of a normal screen's map, A to D (p. 87).
#define PAGE_PLANE_MAP_PLANES	4
/// The most pages of one copy: all the copies' pages together lie in one bank of 20000H bytes, so it is 32 pages of
/// 1000H
/// (screens of 16 x 16 characters) or 8 of 4000H (Table 4.8, p. 84). With two or three copies each starts on a multiple
/// of the largest plane of the screens, as a plane of 2 or 4 pages ignores the low bits of its map number (its note):
/// `pages` rounded up to that plane for each copy but the last, and `pages` for it, are what must fit in the bank. 3
/// pages of 4000H under a plane of 2 take 7 of its 8 with two copies.
#define PAGE_PLANE_PAGES_MAX	32
/// The bytes of one page of 8 x 8 characters: 64 x 64 names of 4 bytes.
#define PAGE_PLANE_PAGE_BYTES	0x4000UL
/// The names along the side of a page of 8 x 8 characters.
#define PAGE_PLANE_PAGE_NAMES	64
/// The bytes of one page of 16 x 16 characters: 32 x 32 names of 4 bytes.
#define PAGE_PLANE_PAGE_BYTES_16	0x1000UL
/// The names along the side of a page of 16 x 16 characters.
#define PAGE_PLANE_PAGE_NAMES_16	32
/// The most line tables of a screen (line_tables): one on the screen, one waiting for its commit and one being written.
#define PAGE_PLANE_LINE_TABLES_MAX	3
/// The most copies (layout.copies): the one on the screen, the one whose commit waits and one being written (#1189).
#define PAGE_PLANE_COPIES_MAX	3
/// The most column tables (layout.column_tables), for the same three.
#define PAGE_PLANE_COLUMN_TABLES_MAX	3
/// The special priority bit of a two-word pattern name, bit 29 (Figure 4.9, p. 69): OR it into a name of a screen with
/// special_priority.
#define PAGE_PLANE_NAME_PRIORITY	(1UL << 29)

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
	/// page takes consecutive pages from a multiple of its size. The same page may be named more than once. They
	/// count the
	/// layout's smallest page (the file's top): a screen of 8 x 8 characters among ones of 16 x 16 takes multiples
	/// of 4.
	uint8_t map[PAGE_PLANE_MAP_PLANES];
	/// The line scroll table's fields (SCRCTL, p. 137): VDP2_SCRN_LS_TYPE_HORZ, _VERT and _ZOOM_HORZ ORed, or 0 for no
	/// table. The most a frame's table has: page_plane_lines_fields_get() may ask for fewer.
	vdp2_scrn_ls_type_t lines;
	/// The lines an entry of the table holds for: 1, 2, 4 or 8 (NxLSS, p. 137). Ignored with no table.
	uint8_t line_interval;
	/// The screen takes the vertical cell scroll while page_plane_columns_get() has asked for it (p. 134). NBG0 and
	/// NBG1.
	bool columns;
	/// VDP2_SCRN_CHAR_SIZE_1X1 (8 x 8 dots, 0) or _2X2 (16 x 16; CHCTLA/CHCTLB NxCHSZ, pp. 59-63).
	vdp2_scrn_char_size_t char_size;
	/// The screen's special priority mode (SFPRMD, chapter 11), vdp2_scrn_sf_mode_t: 0 none, 1 by character
	/// (PAGE_PLANE_NAME_PRIORITY), 2 by dot too (vdp2_scrn_sf_codes_set). 0 leaves SFPRMD as it was.
	uint8_t special_priority;
	/// Mode 2's special function code, VDP2_SCRN_SF_CODE_A or _B (SFSEL).
	vdp2_scrn_sf_code_t special_code;
	/// The line tables of the screen, 2 (or 0) or PAGE_PLANE_LINE_TABLES_MAX (the file's top, "A commit that waits").
	uint8_t line_tables;
	/// NBG2 and NBG3: bytes of a character set of the screen's own, a multiple of 20H, or 0 for the layout's
	/// characters.
	uint32_t own_char_bytes;
	/// The bank (vdp2_vram_bank_t) of the screen's own set, or PLANE_BANKS_ANY. Ignored without one.
	uint8_t own_cg_bank;
} page_plane_screen_t;

/** What a program asks the layer to place. */
typedef struct page_plane_layout {
	/** 1, 2 or PAGE_PLANE_COPIES_MAX (the file's top, "Registers that go with a list"). */
	uint8_t copies;
	/// Bytes of characters of one copy, a multiple of 20H, the character number's unit (Table 4.2, p. 53); the screens
	/// without a set of their own read them, and there is one at least.
	uint32_t char_bytes;
	/// Pages of one copy, 1 to PAGE_PLANE_PAGES_MAX; with more copies than one, the gaps between them count too
	/// (PAGE_PLANE_PAGES_MAX).
	uint8_t pages;
	/// The bank (vdp2_vram_bank_t) of the characters (all copies'; the first of two if they span), or PLANE_BANKS_ANY.
	uint8_t cg_bank;
	/** The bank of the pages (all copies'), or PLANE_BANKS_ANY. */
	uint8_t pn_bank;
	/** The bank of the line scroll and vertical cell scroll tables, or PLANE_BANKS_ANY. */
	uint8_t tables_bank;
	/** Bytes at the end of each bank the program keeps (plane_banks.h); dbgio's are kept by themselves. */
	uint32_t reserved[PLANE_BANKS_BANKS];
	/** Bit n: the CPU reads or writes bank n during the display (plane_banks.h's cpu_banks). */
	uint8_t cpu_banks;
	/** NBG0 to NBG3. */
	page_plane_screen_t nbg[PAGE_PLANE_SCREENS];
	/// The column tables, 2 (or 0) or PAGE_PLANE_COLUMN_TABLES_MAX (the file's top, "Registers that go with a
	/// list"). Ignored when no screen takes columns.
	uint8_t column_tables;
} page_plane_layout_t;

/** The addresses of one copy, all of them in VDP2 VRAM. */
typedef struct page_plane_copy {
	/** The characters, layout.char_bytes of them. */
	void *chars;
	/// The character number of the first one, for the names (Figure 4.9, p. 69): the character at byte n of chars is
	/// first_char + n / 20H.
	uint32_t first_char;
	/// Each page, of page_plane_t's page_bytes: names of one longword, row after row, 64 x 64 of 8 x 8 characters or
	/// 32 x 32 of 16 x 16. A screen of 8 x 8 among 16 x 16 takes 4 of them a page, and page[u] is its first name.
	/// NULL past
	/// layout.pages.
	uint32_t *page[PAGE_PLANE_PAGES_MAX];
} page_plane_copy_t;

/** Which copy page_plane_copy_get() is asked for. */
typedef enum page_plane_which {
	/** The copy the registers name (the one on the screen, or the one the next commit puts there). */
	PAGE_PLANE_SHOWN,
	/** The one the next flip shows; the same as the shown one with one copy. */
	PAGE_PLANE_SPARE
} page_plane_which_t;

/** The layer's state. The fields are read-only for the program. */
typedef struct page_plane {
	/** The layout page_plane_set() was given. */
	page_plane_layout_t layout;
	/** The banks and cycle patterns plane_banks worked out. */
	plane_banks_plan_t plan;
	/** The addresses of each copy. */
	page_plane_copy_t copy[PAGE_PLANE_COPIES_MAX];
	/// The character number of the first character of a screen's own set, for its names; 0 without one.
	uint32_t own_first_char[PAGE_PLANE_SCREENS];
	/// A screen's own set, layout.nbg[k].own_char_bytes of it; NULL without one.
	void *own_chars[PAGE_PLANE_SCREENS];
	/// The bytes of a page of page[]: the smallest page of the layout's screens (4000H, or 1000H with 16 x 16).
	uint32_t page_bytes;
	/// Longwords of an entry of each screen's line table with all the layout's fields, in the order x, y, zoom (Figure
	/// 5.4, p. 132). A table of page_plane_lines_fields_get() has as many as the fields it asked, not these.
	uint8_t line_fields[PAGE_PLANE_LINE_SCREENS];
	/** Entries of each screen's line table: the screen's lines over the interval. 0 with no table. */
	uint16_t line_entries[PAGE_PLANE_LINE_SCREENS];
	/** Line tables of each screen: 2 or 3; 0 with no table. */
	uint8_t line_tables[PAGE_PLANE_LINE_SCREENS];
	/** The fields of the table each screen's registers name. */
	vdp2_scrn_ls_type_t line_named[PAGE_PLANE_LINE_SCREENS];
	/// Longwords between two columns' values in the column table: the number of screens that take it (2 with both,
	/// NBG0's value first; Figure 5.7, p. 135).
	uint8_t column_stride;
	/** Columns of 8 dots in the column table: the screen's width over 8, and one. */
	uint16_t column_count;
	/** Each screen's line tables in VDP2 VRAM (byte offsets). */
	uint32_t lines_vram[PAGE_PLANE_LINE_SCREENS][PAGE_PLANE_LINE_TABLES_MAX];
	/** The column tables (byte offsets). */
	uint32_t columns_vram[PAGE_PLANE_COLUMN_TABLES_MAX];
	/** The column tables: 2 or 3; 0 when no screen takes columns. */
	uint8_t column_tables;
	/** The copy the registers name. */
	uint8_t shown;
	/** Which of each screen's line tables the registers name. */
	uint8_t lines_shown[PAGE_PLANE_LINE_SCREENS];
	/** Which of the column tables the registers name. */
	uint8_t columns_shown;
	/** Bit k: NBG k is off by page_plane_screen_show(). */
	uint8_t hidden;
	/// The cycle patterns with NBG2 and NBG3 shown or not: bit 0 of the index NBG2 hidden, bit 1 NBG3.
	vdp2_vram_cycp_t cycp[4];
} page_plane_t;

/**
 * Places the screens: works out the banks and cycle patterns (plane_banks_set, cpu_banks included, and the patterns
 * without NBG2, NBG3 or both), places the characters and pages of the copies, the screens' own sets and the tables,
 * zeroes them all (a zoom starting at 1, a screen's own pages naming its set) and writes the registers: cell format,
 * map, line scroll, reduction, scroll 0, priority, special priority and display. It stops with an assert naming what a
 * screen can't take (and plane_banks' assert what the banks can't feed). The screens it doesn't take are left off, but
 * dbgio's NBG3 is as dbgio has it. The vertical cell scroll starts off. The program loads the colour RAM
 * (vdp2_cram_offset_set) itself. It writes VRAM with the CPU: call it with the display off or before the screens
 * matter. The registers go with the next vdp2_sync().
 *
 * @param planes The layer's state, filled.
 * @param layout What to place; copied into planes.
 *
 * ### Example
 * @code{.c}
 * // Three planes of 1024 x 1024 dots (64 x 64 names of 16 x 16 characters, four pages each) in 256 colours over 1024
 * // characters, two that move by lines and one that moves whole, and a text of 8 x 8 cells on NBG3 over them with a
 * // set of its own. The planes' names are in B0, the text's in B0 too (pages 12 to 15), the lines in B1.
 * static page_plane_t planes;
 * const page_plane_layout_t layout = {
 * 	.copies = 1, .char_bytes = 1024 * 256, .pages = 16,
 * 	.cg_bank = VDP2_VRAM_BANK_A0, .pn_bank = VDP2_VRAM_BANK_B0, .tables_bank = VDP2_VRAM_BANK_B1,
 * 	.cpu_banks = 0x0F,
 * 	.nbg = {
 * 		{ .on = true, .colours = PLANE_BANKS_COLOURS_256, .priority = 3, .char_size = VDP2_SCRN_CHAR_SIZE_2X2,
 * 		    .plane_size = VDP2_SCRN_PLANE_SIZE_2X2, .map = { 0, 0, 0, 0 }, .lines = VDP2_SCRN_LS_TYPE_HORZ,
 * 		    .line_interval = 1, .line_tables = 3 },
 * 		{ .on = true, .colours = PLANE_BANKS_COLOURS_256, .priority = 2, .char_size = VDP2_SCRN_CHAR_SIZE_2X2,
 * 		    .plane_size = VDP2_SCRN_PLANE_SIZE_2X2, .map = { 4, 4, 4, 4 }, .lines = VDP2_SCRN_LS_TYPE_HORZ,
 * 		    .line_interval = 1, .line_tables = 3 },
 * 		{ .on = true, .colours = PLANE_BANKS_COLOURS_256, .priority = 1, .char_size = VDP2_SCRN_CHAR_SIZE_2X2,
 * 		    .plane_size = VDP2_SCRN_PLANE_SIZE_2X2, .map = { 8, 8, 8, 8 } },
 * 		{ .on = true, .colours = PLANE_BANKS_COLOURS_16, .priority = 7, .plane_size = VDP2_SCRN_PLANE_SIZE_1X1,
 * 		    .map = { 12, 12, 12, 12 }, .own_char_bytes = 0x2000, .own_cg_bank = VDP2_VRAM_BANK_B1 }
 * 	}
 * };
 * page_plane_set(&planes, &layout);
 * page_plane_screen_show(&planes, VDP2_SCRN_NBG2, false);	// no second background in this scene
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
 * Asks for the spare copy to be shown: writes the screens' map registers, which the next vdp2_sync() takes. With one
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
 * @param screen VDP2_SCRN_NBG0 to VDP2_SCRN_NBG3, one that is on. A screen with its own set names its set's characters
 *  there (own_first_char).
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
 * The frame's line table of a screen: one that isn't on the screen nor waiting for a commit, which the registers now
 * name, so the next vdp2_sync() shows it. The program writes all of it, line_entries entries of line_fields
 * longwords each (x, y, zoom
 * increment, as 16.16 of which the chip reads 11 and 8 bits, Figure 5.4, p. 132; only the fields the layout asked).
 * The registers take those fields too, whatever a page_plane_lines_fields_get() before asked.
 * A frame that doesn't call it keeps the table shown.
 *
 * Call it, or page_plane_lines_fields_get(), once a screen a commit, and give each table handed out its vdp2_sync():
 * the layer counts calls, not commits. A program that gives a frame up after the call, with no vdp2_sync(), keeps the
 * pointer and writes the next frame's lines there without calling again: the registers still name that table, so it
 * must be whole at any vdp2_sync() made in between. Calls with no vdp2_sync() between them reach the table on the
 * screen: the second one with 2 tables, or with 3 and a commit pending; the third one with 3 and none pending.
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
 * page_plane_lines_get() with the frame's fields: a table that isn't on the screen, which the registers now name with
 * those fields alone. An entry is one longword for each field asked, next to each other in the order x, y, zoom
 * (Figures 5.4 and 5.5, pp. 132-133): x alone is line_entries longwords, x and zoom are two a line, the zoom second.
 * The interval is the layout's. Without y the lines go by the screen's vertical scroll register and increment
 * (vdp2_scrn_scroll_y_set; page_plane_set leaves 0), without x by its horizontal one. Once a screen a commit, as
 * page_plane_lines_get() says.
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
 * The screen goes without its line table: its SCRCTL line scroll fields are 0 with the next vdp2_sync(), and it moves
 * by its scroll registers (vdp2_scrn_scroll_x_set, _y_set) until page_plane_lines_get() or
 * page_plane_lines_fields_get() turns the lines on again, with a table that is neither on the screen nor waiting. It
 * hands out no table and uses none up, so it may be called frame after frame. With a commit pending it needs the
 * registers held (the file's top, "A commit that waits"). The column scroll stays as it is.
 *
 * @param planes The layer, set.
 * @param screen A screen with a line table.
 *
 * ### Example
 * @code{.c}
 * extern page_plane_t planes; // set, NBG0 with a table of x
 * page_plane_lines_off(&planes, VDP2_SCRN_NBG0);	// this frame the plane goes whole
 * vdp2_scrn_scroll_x_set(VDP2_SCRN_NBG0, FIX16(12));
 * vdp2_sync();
 * @endcode
 */
extern void page_plane_lines_off(page_plane_t *planes, vdp2_scrn_t screen);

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
 * Takes NBG2 or NBG3 off the display, or shows it again, with the cycle patterns that go with it (worked out by
 * page_plane_set()): the next vdp2_sync() takes both at once. The screen's registers, names and set stay as they are.
 *
 * @param planes The layer, set.
 * @param screen VDP2_SCRN_NBG2 or VDP2_SCRN_NBG3, one the layout has on.
 * @param shown True to show it, false to hide it.
 *
 * ### Example
 * @code{.c}
 * extern page_plane_t planes; // set, with NBG2
 * page_plane_screen_show(&planes, VDP2_SCRN_NBG2, false);
 * vdp2_sync();
 * @endcode
 */
extern void page_plane_screen_show(page_plane_t *planes, vdp2_scrn_t screen, bool shown);

/**
 * Exchanges the planes of NBG0 and NBG1: each takes the other's map and plane size, and its line tables, with their
 * fields and interval. A plane's line table follows it: the table handed out for it shows with it, and the next
 * page_plane_lines_get() of a screen gives the table of the plane it now shows. What stays with the screen is its
 * priority, scroll, opacity, special priority and column values. Both must be on, with the same colours, character size
 * and reduction. The registers go with the next vdp2_sync().
 *
 * @param planes The layer, set.
 *
 * ### Example
 * @code{.c}
 * extern page_plane_t planes; // set, NBG0 and NBG1 alike
 * page_plane_planes_exchange(&planes);
 * vdp2_sync();
 * @endcode
 */
extern void page_plane_planes_exchange(page_plane_t *planes);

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
