/**
 *    Name:         scroll_plane.h
 *    Description:  Scroll planes (#122): NBG0 to NBG3 as a game has them, a tile set, a map and its palettes (or a
 *                  picture, a bit map on NBG0 and NBG1), placed by the layer in VDP2 VRAM and colour RAM, their
 *                  pattern names built, their banks and cycle patterns worked out (plane_banks, #123), and
 *                  scrolled each frame; a map larger than the plane is streamed into it as it scrolls. What a
 *                  screen can't take stops with an assert naming the screen and what it lacks.
 *    Version:      0.4.1
 *    Created:      23-11-2026
 *    Modified:     29-12-2026 (0.4.1: nothing here is read by DMA, #1154);
 *                  29-12-2026 (0.4.0: planes of two pages across for a screen wider than one page's window, and
 *                  plane_map_update's cost, #1143);
 *                  26-12-2026 (0.3.0: planes that share a tile set, and tile sets larger than a bank, #1067);
 *                  24-12-2026 (0.2.0: plane_map_update, and a tile set the program writes, #1008);
 *                  18-12-2026 (0.1.6: an example for every function, #44);
 *                  13-12-2026 (0.1.5: a doc comment for every public name, #44);
 *                  02-12-2026 (#388: plane_layer_usage_add)
 *    Author:       Sebastian Toyos
 *
 *    No DMA reads the program's memory here: the tiles, maps, pictures, palettes and line values are read by the CPU,
 *    during the call that takes them, so they may be in any memory the CPU reads, low work RAM among them (which the
 *    SCU's DMA doesn't reach: scu/dma_rules.h, #1154). The tiles and pictures start on an even address.
 *
 *    The facts are from the VDP2 User's Manual (ST-058-R2); each names its page, table or figure. Two
 *    planes, a 16-colour map on NBG0 over a 256-colour picture on NBG1:
 *
 *        static const plane_t planes[] = {
 *            { .screen = VDP2_SCRN_NBG0, .colours = PLANE_BANKS_COLOURS_16, .tiles = tiles,
 *              .tile_count = 8, .map = map, .map_width = 80, .map_height = 70, .palettes = pals,
 *              .palette_count = 2, .priority = 3, .pn_bank = PLANE_BANKS_ANY, .cg_bank = PLANE_BANKS_ANY },
 *            { .screen = VDP2_SCRN_NBG1, .colours = PLANE_BANKS_COLOURS_256, .bitmap = true,
 *              .picture = picture, .picture_width = 320, .picture_height = 224, .palettes = pal256,
 *              .palette_count = 1, .priority = 2, .pn_bank = PLANE_BANKS_ANY, .cg_bank = PLANE_BANKS_ANY }
 *        };
 *        plane_layer_t layer;
 *        plane_layer_set(&layer, planes, 2, &PLANE_LAYER_CONFIG_DEFAULT);
 *        while (true) {
 *            vdp2_sync();
 *            vdp2_sync_wait();
 *            plane_scroll_set(&layer, VDP2_SCRN_NBG0, x, y);
 *            x += FIX16(1.5);
 *        }
 *
 *    Where the layer puts things, so a program (and sdk/tests/planes/planes.py, which works it out apart) can
 *    tell:
 *    - Banks: plane_banks_set's plan (#123), from each plane's bytes below and the banks a program fixes.
 *    - In a bank: first a bit map, from the bank's start (its boundary is 20000H, Table 4.11, p. 97: one a
 *      bank, which plane_banks plans, #214), or the rest of one that began in the bank before. A tile set larger
 *      than a bank is there as a bit map is, from its bank's start, its bytes rounded up to 4000H, the largest page
 *      (Table 4.8), or to the bytes of a plane of two pages of two-word names (8000H), so that what follows it
 *      starts aligned (#1067, #1143). Then the
 *      pattern name tables of the planes that have their names there, by page size, larger first, then by
 *      screen, then the tile sets of the planes that have their characters there, by screen. A tile set two planes
 *      share (plane_t.cg_shared) is there once, by the first one's screen. A bit map's
 *      bytes are a multiple of 10000H (Table 4.9's sizes at 4 bits a dot and more), so what follows one starts
 *      aligned. Each size is a multiple of
 *      the alignment it needs (a page, Table 4.8, p. 84; 20H a character, Table 4.2, p. 53) and the
 *      alignments fall, so nothing is left between them and a bank holds the bytes plane_banks counted.
 *    - A cell plane is one page (PLSZ 1 H page x 1 V page), or two across (2 H pages x 1 V page, p. 79) where
 *      the screen is wider than one page's window and the map doesn't fill its page: at 640 and 704 dots the screen
 *      spans 81 to 89 cells of 8 dots, or 41 to 45 tiles of 16, more than a page's 64 (or 32) (#1143). Its four
 *      planes A to D (map registers, p. 87) are that plane, so the screen repeats every 512 dots both ways, or 1024
 *      across with two pages. The plane holds a window of the map: page tiles * pages tiles across and page tiles
 *      down, starting margin tiles left of and above the tile under the screen's top-left dot, margin = (the
 *      window's tiles - tiles the screen spans) / 2 with the screen spanning width / tile + 1 tiles (height
 *      likewise). Map tile (x, y) of the window is at plane tile (x mod window width, y mod page tiles), in the
 *      second page when its column is past a page's (page 0 then page 1 in VRAM, Figure 4.13, p. 79), and the map
 *      repeats past its edges: tile (x, y) is map entry (x mod map_width, y mod map_height).
 *    - A plane's names take its pages: 2000H bytes a page of 8x8 tiles in one word and 4000H in two, 800H and
 *      1000H for 16x16 tiles (Table 4.8, p. 84). A plane of two pages is on a boundary of its own bytes (Table
 *      4.8's note on the map number's low bit): 4000H in one word and 8000H in two, for 8x8 tiles. At 640 x 448
 *      dots, 88 x 60 cells of 256 colours and a tile set of the whole map (337,920 bytes, two-word names): 8000H
 *      bytes of names, after the tiles in their last bank or in another, as plane_banks places them.
 *    - Colour RAM: each plane with palettes gets a region from PLANE_CRAM_BLOCK-entry boundaries, from
 *      config->cram_first, by screen, its colour RAM address offset (CRAOFA NxCAOS, p. 217) pointing there;
 *      palette i of the plane is at entry i * colours of the region (16, 256 or 2048), so its palette number
 *      in the pattern names is i (16 colours) or i << 4 (256 colours: bits 6-4, Figure 4.18, p. 111). An entry
 *      is two bytes in colour RAM modes 0 and 1 and four in mode 2 (Figure 3.10, p. 44), which holds 1024 of
 *      them, as mode 0 does (#309).
 *    - Pattern names: one word, character number supplement mode 0 (PNCN NxPNB 1, NxCNSM 0, p. 77), when the
 *      map can be named that way: no cell asks for the special priority or colour calculation bit, the
 *      characters share the bits the supplement holds (14-10 for 8x8 tiles, 14-12 and 1-0 for 16x16; Figure
 *      4.10, pp. 71-73) and, at 16 colours, the palette numbers share bits 6-4. Otherwise two words
 *      (Figure 4.9, p. 69).
 *    - The per-line effects (#125, NBG0 and NBG1, section 5.3, pp. 131-141): the vertical cell scroll table in the
 *      bank plane_banks plans for it, after the tile sets there: one 32-bit entry a column of 8 dots, width / 8 +
 *      1 columns, NBG0's and NBG1's side by side in each column when both take it (Figure 5.8 is a picture our copy
 *      lost: the native emulator's reading, //?). The line scroll tables at the end of config->lines_bank, under its
 *      reserved bytes, NBG0's then NBG1's, each room for a table line a display line (12 bytes, Figure 5.5). A
 *      plane with a line scroll, a cell scroll or a reduction shows other rows and columns than its scroll's window,
 *      so its map must fill its page whole (a side a divisor of the page's tiles): the page then holds all of it.
 */

/**
 * @file
 * @brief Scroll planes (#122): NBG0 to NBG3 as a game has them, a tile set, a map and its palettes (or a picture, a bit
 * map on NBG0 and NBG1), placed by the layer in VDP2 VRAM and colour RAM, their pattern names built, their banks and
 * cycle patterns worked out (plane_banks, #123), and scrolled each frame; a map larger than the plane is streamed into
 * it as it scrolls. What a screen can't take stops with an assert naming the screen and what it lacks.
 */

#ifndef _LAYER2D_SCROLL_PLANE_H_
#define _LAYER2D_SCROLL_PLANE_H_

#include <stdbool.h>
#include <stdint.h>

#include <sys/cdefs.h>

#include <gamemath/fix16.h>
#include <vdp2/scrn.h>

#include "plane_banks.h"

__BEGIN_DECLS

/// NBG0 to NBG3.
#define PLANE_SCREENS		PLANE_BANKS_SCREENS

/// A page is 64 x 64 cells (Figure 4.8, p. 65; Figure 4.13, p. 79): 64 x 64 8x8 tiles, or 32 x 32 16x16 ones.
#define PLANE_PAGE_CELLS	64
/** Tiles on a page side when each tile is 16x16 dots (a page is 64x64 cells, so 32x32 big tiles). */
#define PLANE_PAGE_TILES_BIG	32
/// A cell is 8 x 8 dots (4.3, p. 53); a 16x16 tile is 2 x 2 cells (Figure 4.7, p. 59).
#define PLANE_CELL_DOTS		8
/** Dots on a side of a 16x16 tile (2x2 cells of 8x8 dots each, Figure 4.7, p. 59). */
#define PLANE_TILE_DOTS_BIG	16

/// The colour RAM address offset counts in 256 entries: it is bits 10-8 of the 11-bit colour RAM address
/// (Figure 10.2, p. 214), bit 10 ignored in modes 0 and 2 (p. 217). In bytes, 200H in modes 0 and 1 and 400H in
/// mode 2, four bytes an entry (Figure 3.10, p. 44).
/// //? p. 217's own expression gives 200H in modes 0 and 2 and 400H in mode 1, which fits neither Figure 10.2's
/// //? address nor Figure 3.10's entry sizes; the layer takes Figure 10.2's, as the native emulator reads it (#309).
#define PLANE_CRAM_BLOCK	256

/// A map entry: the tile (bits 15-0, an index into the plane's tile set), the palette (bits 23-16, an index
/// into the plane's palettes) and the flags (bits 31-24). The flips are the reverse function bits (Table 4.7,
/// p. 75); the special priority and colour calculation bits are the pattern name's PR and CC (Figure 4.9).
typedef uint32_t plane_cell_t;

/** The horizontal flip bit of a cell's flags: one of the reverse function bits (Table 4.7, p. 75). */
#define PLANE_FLIP_H		0x01
/** The vertical flip bit of a cell's flags: one of the reverse function bits (Table 4.7, p. 75). */
#define PLANE_FLIP_V		0x02
/**
 * The special priority bit of a cell's flags: sets the pattern name's PR (Figure 4.9), so the cell needs two-word
 * names.
 */
#define PLANE_SPECIAL_PRIORITY	0x04
/**
 * The special colour calculation bit of a cell's flags: sets the pattern name's CC (Figure 4.9), so the cell needs
 * two-word names.
 */
#define PLANE_SPECIAL_COLOR	0x08

/** Builds a map entry from its tile index (bits 15-0), palette index (bits 23-16) and flags (bits 31-24). */
#define PLANE_CELL(tile, palette, flags)                                                                   \
	((plane_cell_t)(((uint32_t)(flags) << 24) | ((uint32_t)((palette) & 0xFF) << 16) |                \
	    (uint32_t)((tile) & 0xFFFF)))
/** The tile index of a map entry, an index into the plane's tile set (bits 15-0). */
#define PLANE_CELL_TILE(cell)		((uint16_t)((cell) & 0xFFFF))
/** The palette index of a map entry, an index into the plane's palettes (bits 23-16). */
#define PLANE_CELL_PALETTE(cell)	((uint8_t)(((cell) >> 16) & 0xFF))
/** The flags of a map entry (bits 31-24): the flip bits and the special priority and colour bits. */
#define PLANE_CELL_FLAGS(cell)		((uint8_t)(((cell) >> 24) & 0xFF))

/** A scroll plane: its screen, tile set and map (or bit map), palettes, priority, and the banks a program fixes. */
typedef struct plane {
	/// VDP2_SCRN_NBG0 to VDP2_SCRN_NBG3.
	vdp2_scrn_t screen;
	/**
	 * The colour depth of the plane (16, 256 or 2048 colours), which sets the tile and bit map bytes a dot takes. A
	 * palette entry's size comes from the colour RAM mode instead: two bytes in modes 0 and 1, four in mode 2
	 * (Figure 3.10, p. 44).
	 */
	plane_banks_colours_t colours;
	/// A bit map (NBG0 and NBG1 only, CHCTLA NxBMEN, p. 59): picture instead of tiles and map.
	bool bitmap;

	/// Cells. The tiles as the VDP2 reads them: each cell's dots row by row, 4, 8, 16 or 32 bits a dot
	/// (Table 4.1, p. 53; Figure 4.5, p. 55), a 16x16 tile's four cells in Figure 4.7's order (top left, top
	/// right, bottom left, bottom right). One larger than a bank (PLANE_BANKS_BANK_SIZE) takes the banks after it.
	/// NULL: the tile set of tile_count tiles is left at 0, for the program to write (plane_vram_get), as
	/// text_plane.h does.
	const void *tiles;
	/** How many tiles the tile set holds. */
	uint16_t tile_count;
	/// 16x16-dot tiles (CHCTL NxCHSZ 1, p. 63), else 8x8.
	bool big;
	/// map_width x map_height entries, row by row; the map repeats past its edges.
	const plane_cell_t *map;
	/** Tiles across the map; the map repeats past its edges, so tile x is column x mod map_width. */
	uint16_t map_width;
	/** Tiles down the map; the map repeats past its edges, so tile y is row y mod map_height. */
	uint16_t map_height;

	/// Bit map. The picture's dots row by row, as Table 4.10 (p. 95) sizes them; the layer puts it at the top
	/// left of the smallest bit map that holds it (512 x 256, 512 x 512, 1024 x 256, 1024 x 512, Table 4.9,
	/// p. 93) and leaves the rest at 0, the transparent code. NULL: the bit map of picture_width x
	/// picture_height is left at 0, for the program to draw into (plane_vram_get).
	const void *picture;
	/**
	 * Dots across the bit map picture; the layer puts it at the top left of the smallest bit map that holds it
	 * (Table 4.9, p. 93).
	 */
	uint16_t picture_width;
	/** Dots down the bit map picture. */
	uint16_t picture_height;

	/// Palette format (16, 256, 2048 colours): palette_count palettes of 16, 256 or 2048 colours each; a bit map
	/// has one. RGB format (32,768 and 16,770,000 colours): none. In colour RAM modes 0 and 1 the colours are
	/// RGB555 words (palettes); in mode 2 (#309) they are 32-bit (palettes32), 8 bits a channel: red bits 7-0,
	/// green 15-8, blue 23-16 and bit 31 the colour calculation bit of special colour calculation mode 3 (Figure
	/// 3.9, p. 44), and 2048 colours are 1024 there (Table 4.1's note, p. 53), which the layer refuses. The other
	/// one is NULL.
	/// //? Mode 2 is measured on the native emulator only (sdk/tests/planes' and rotation's mode 2 scenes): the
	/// console
	/// //? hasn't run them; they wait on #169's bisection of what its cc_ratio disc shows on the console.
	const uint16_t *palettes;
	/**
	 * Palettes in colour RAM mode 2: 32-bit entries, 8 bits a channel (red 7-0, green 15-8, blue 23-16) and bit 31
	 * the colour calculation bit; NULL in modes 0 and 1.
	 */
	const uint32_t *palettes32;
	/** How many palettes the plane has; a bit map has one. */
	uint8_t palette_count;

	/// 1 (lowest) to 7 (PRINA/PRINB, p. 225); 0 is not displayed.
	uint8_t priority;
	/// The transparent code drawn as a colour (BGON NxTPON 1, p. 49): palette entry 0, or the RGB dot as it
	/// is. False: dots of the transparent code show what is under the plane.
	bool opaque;

	/// The banks a program fixes for the pattern names and the characters (or the bit map), or
	/// PLANE_BANKS_ANY (plane_banks_screen_t).
	uint8_t pn_bank;
	/** The bank a program fixes for the characters or the bit map, or PLANE_BANKS_ANY to let the layer choose. */
	uint8_t cg_bank;

	/// NBG0 and NBG1 only (#125). The furthest horizontal reduction (ZMCTL, p. 129): 0 or 1 none (a coordinate
	/// increment up to 1), 2 up to 1/2 (16 or 256 colours), 4 up to 1/4 (16 colours); it takes reads (Tables 3.2
	/// and 3.3) and may take NBG2 or NBG3 off the display (Table 5.2, p. 130), which the layer refuses.
	uint8_t reduction;
	/// A line scroll table (plane_lines_set) and the vertical cell scroll (plane_columns_set).
	bool line_scroll;
	/** Whether the plane uses the vertical cell scroll (NBG0 and NBG1 only, #125). */
	bool column_scroll;

	/// Cells only (#1067). The tile set is the one of an earlier screen's plane: PLANE_BANKS_CG_SHARED(n) for NBGn's,
	/// 0 for the plane's own. It is written and has room once, NBGn's: this plane's tiles and cg_bank aren't looked
	/// at. The map, the palettes and tile_count are this plane's, and its tiles may be of another size or colours,
	/// read from the set's start and no more bytes than it has. The reads aren't shared (plane_banks_screen_t's
	/// cg_shared). NBGn must have a plane of cells with a tile set of its own.
	uint8_t cg_shared;
} plane_t;

/** The layer's settings: colour RAM range, reserved bytes per bank, CPU banks and the line scroll table bank. */
typedef struct plane_layer_config {
	/// The colour RAM entries the layer gives the planes' palettes: [cram_first, cram_first + cram_count),
	/// cram_first a multiple of PLANE_CRAM_BLOCK.
	uint16_t cram_first;
	/** How many colour RAM entries the layer gives the planes' palettes, starting at cram_first. */
	uint16_t cram_count;
	/// Bytes at the end of each bank no plane data takes (dbgio's pages, the back screen's table):
	/// plane_banks_screens_t.reserved, which the plan goes around (#179), with the line scroll tables under them in
	/// lines_bank. Planes that fit in no bank beside them stop plane_layer_set with plane_banks_set's assert. A bit
	/// map takes a bank with bytes kept when its own bytes stop short of them (#214). While dbgio is started with
	/// its default parameters (#345), its bytes of VRAM-B1 (dbgio_vdp2_default_size: 4000H, 6000H on a screen of
	/// 640 or 704 dots) are kept whatever is here, and its reads are planned with the planes'.
	uint32_t reserved[PLANE_BANKS_BANKS];
	/// The banks the CPU reads or writes during the display (plane_banks_screens_t.cpu_banks).
	uint8_t cpu_banks;
	/// The bank of the line scroll tables (#125): read in the horizontal blank, not in the cycle patterns (the
	/// accesses of section 3.3, p. 31, don't name them), so any bank, //?.
	uint8_t lines_bank;
} plane_layer_config_t;

/// Colour RAM from entry 0, all of it in mode 1 (Janus's), the top 16 KB of VRAM-B1 kept for dbgio
/// (dbgio's character pattern table at 7C000H and its page at 7E000H) and the back screen table at 7FFFEH.
extern const plane_layer_config_t PLANE_LAYER_CONFIG_DEFAULT;

/// What the layer keeps of a plane: where its data went, how its names are built, the window of the map its
/// page holds and its scroll.
typedef struct plane_state {
	/** The plane's definition this state was built from. */
	const plane_t *plane;
	/// The VRAM addresses of the pattern name table (cell plane) and of the characters or the bit map.
	uint32_t pn_vram;
	/** The VDP2 VRAM address of the characters or the bit map. */
	uint32_t cg_vram;
	/// The colour RAM region's first entry.
	uint16_t cram_region;
	/// Two-word pattern names, else one (mode 0).
	bool two_words;
	/// A tile's character number step, and the first tile's.
	uint16_t tile_chars;
	/** The character number of the first tile in the pattern name table. */
	uint16_t first_char;
	/// Tiles a page side, and the window's margin and top-left map tile.
	uint8_t page_tiles;
	/**
	 * Pages across the plane (#1143): 2 where the screen is wider than one page's window and the map streams, else 1.
	 * The window is page_tiles * pages tiles across and page_tiles down.
	 */
	uint8_t pages;
	/**
	 * Tiles of margin on each side of the plane's window horizontally, so the CPU can write ahead of the scroll
	 * without disturbing what is on screen.
	 */
	uint8_t margin_x;
	/** Tiles of margin on each side of the page's window vertically. */
	uint8_t margin_y;
	/** The map tile at the top-left of the page's window, in the horizontal direction. */
	int32_t window_x;
	/** The map tile at the top-left of the page's window, in the vertical direction. */
	int32_t window_y;
	/** The column of the map that tile is: window_x mod map_width. */
	uint16_t window_map_x;
	/** The row of the map that tile is: window_y mod map_height. */
	uint16_t window_map_y;
	/** The current horizontal scroll position in dots, as a fix16_t. */
	fix16_t scroll_x;
	/** The current vertical scroll position in dots, as a fix16_t. */
	fix16_t scroll_y;
	/// #125: the line scroll table's address, and the coordinate increments (ZMXIN, ZMYIN, p. 127).
	uint32_t lines_vram;
	/** The horizontal coordinate increment in plane dots per screen dot, as a fix16_t. */
	fix16_t zoom_x;
	/** The vertical coordinate increment in plane dots per screen dot, as a fix16_t. */
	fix16_t zoom_y;
} plane_state_t;

/**
 * The layer's state: what each plane's data is and where it went, the bank plan, the screen size, and the cell scroll
 * table.
 */
typedef struct plane_layer {
	/** The state of each of the four NBG screens (PLANE_SCREENS entries). */
	plane_state_t nbg[PLANE_SCREENS];
	/**
	 * The bank plan plane_banks_set worked out: which bank holds each screen's data and how the cycle patterns are
	 * set.
	 */
	plane_banks_plan_t plan;
	/** The display width in dots, set from the TV mode before the planes are placed. */
	uint16_t width;
	/** The display height in dots, set from the TV mode before the planes are placed. */
	uint16_t height;
	/// The vertical cell scroll table (#125), and the screens it holds a column for (bit k for NBGk).
	uint32_t columns_vram;
	/** Bitmask of the screens that take the vertical cell scroll: bit k set means NBGk has a column table. */
	uint8_t columns_screens;
} plane_layer_t;

/// A line scroll table (SCRCTL, p. 138; Figure 5.5, p. 133): which fields a table line holds, every how many display
/// lines (NxLSS, p. 137: 1 << interval lines in non-interlace and double-density interlace, 2 << interval in
/// single-density interlace), and their values, count = the display lines over that, rounded up. x and y are added
/// to the scroll registers (p. 131), the horizontal coordinate increment takes ZMXIN's place; between two read lines
/// the vertical coordinate goes on by ZMYIN (p. 137's note).
typedef struct plane_lines {
	/**
	 * How often the table line's values are read, as a power of 2: the values apply every 1 << interval display
	 * lines (2 << interval in single-density interlace).
	 */
	uint8_t interval;
	/** Array of horizontal scroll offsets added to the scroll registers, one entry per table line. */
	const fix16_t *x;
	/** Array of vertical scroll offsets added to the scroll registers, one entry per table line. */
	const fix16_t *y;
	/** Array of horizontal coordinate increments replacing ZMXIN between read lines, one entry per table line. */
	const fix16_t *zoom;
} plane_lines_t;

/// Places the planes, writes their tiles, the window of each map at scroll (0, 0), the pictures and the palettes into
/// VRAM and colour RAM (the CPU writes them now), and puts in Janus's VDP2 register shadow their formats, maps, pattern
/// name control, colour RAM offsets, priorities, scroll (0, 0), the display of NBG0 to NBG3 (screens not among planes
/// are turned off) and the cycle patterns; the registers reach the VDP2 at the next vdp2_sync. While dbgio is started
/// with its default parameters NBG3 is dbgio's (#345): it stays as dbgio has it, and a plane on it stops with an
/// assert. The TV mode is set before. A plane a screen can't take stops with an assert naming it. The layer keeps
/// pointers to the planes and their maps: they stay where they are while it scrolls them.
///
/// @param layer The layer to fill; its previous contents are cleared.
/// @param planes The array of planes to place, one per screen among NBG0 to NBG3.
/// @param count The number of planes in the array; at most PLANE_SCREENS.
/// @param config The layout: banks, colour RAM offsets, reserved bytes, the line scroll bank.
///
/// ### Example
/// @code{.c}
/// extern const uint8_t tiles[]; // the program's tiles, two of them
/// extern const uint16_t palette[16];
/// static const plane_cell_t map[4 * 4];
/// static const plane_t plane = { .screen = VDP2_SCRN_NBG0, .colours = PLANE_BANKS_COLOURS_16,
/// 	.tiles = tiles, .tile_count = 2, .map = map, .map_width = 4, .map_height = 4,
/// 	.palettes = palette, .palette_count = 1, .priority = 3 };
/// plane_layer_t layer;
/// vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224);
/// plane_layer_set(&layer, &plane, 1, &PLANE_LAYER_CONFIG_DEFAULT);
/// @endcode
extern void plane_layer_set(plane_layer_t *layer, const plane_t *planes, uint8_t count,
    const plane_layer_config_t *config);

/// Scrolls the screen's plane to (x, y) dots: its scroll registers' shadow (fractions on NBG0 and NBG1 only,
/// SCXDN0/SCXDN1, p. 123), and for a cell plane the map tiles that enter the window, written into the page by
/// the CPU now. The margin keeps a write off the tiles on screen for a scroll of less than margin tiles a
/// frame; a program calls it in the vertical blank, or gives the pattern names' bank to the CPU (cpu_banks).
///
/// @param layer The layer holding the plane.
/// @param screen The screen whose plane to scroll.
/// @param x The horizontal scroll in dots; fractions on NBG0 and NBG1 only.
/// @param y The vertical scroll in dots; fractions on NBG0 and NBG1 only.
///
/// ### Example
/// @code{.c}
/// extern plane_layer_t layer; // filled by plane_layer_set
/// plane_scroll_set(&layer, VDP2_SCRN_NBG0, FIX16(48.0), FIX16(32.0));
/// @endcode
extern void plane_scroll_set(plane_layer_t *layer, vdp2_scrn_t screen, fix16_t x, fix16_t y);

/// Shows what the program changed of the plane's map (plane_t.map, which it writes itself): the pattern names of a box of
/// its entries are written, now and by the CPU, wherever the plane holds it (more than once where the window is larger
/// than the map). A program calls it in the vertical blank, or gives the pattern names' bank to the CPU (cpu_banks). The
/// new entries' palettes and flags must be ones the plane's names can have: one word when the map it was placed with
/// could be named so (this file's first comment).
///
/// Cost on the native (sdk/tests/planes/update.py, #1143), a box of 4 x 2 cells of 256 colours in two-word names on a
/// plane of two pages at 640 x 448, its bank given to the CPU and written during the display: 860 CPU cycles a call
/// where the window holds the box once, 1,416 where it holds it twice (part of the map is in the window twice when the
/// window is larger than the map), 2,601 four times, 1,222 on average over boxes all over the map. A loop a program
/// writes by hand for the same eight names, working each from the cell's place and writing one copy, takes 109.
/// //? The console hasn't run it.
///
/// @param layer The layer holding the plane.
/// @param screen The screen whose plane's map changed.
/// @param column The box's first entry across.
/// @param row The box's first entry down.
/// @param width The box's entries across, up to the map's side.
/// @param height The box's entries down, up to the map's side.
///
/// ### Example
/// @code{.c}
/// extern plane_layer_t layer; // filled by plane_layer_set, its NBG0's map being this one
/// extern plane_cell_t map[64 * 64];
/// map[(10 * 64) + 20] = PLANE_CELL(7, 0, 0); // the door is open now
/// vdp2_sync_wait();
/// plane_map_update(&layer, VDP2_SCRN_NBG0, 20, 10, 1, 1);
///
/// extern plane_cell_t floor[60 * 88];
/// extern const uint16_t tile[8]; // the box's tiles, and where it is
/// extern uint16_t column;
/// extern uint16_t row;
/// extern uint8_t light; // the palette lit
/// // A light on a floor of 88 x 60 cells at 640 x 448: the boxes of 4 x 2 cells whose palette changed.
/// for (uint32_t i = 0; i < 8; i++) {
/// 	floor[((row + (i / 4)) * 88) + column + (i % 4)] = PLANE_CELL(tile[i], light, 0);
/// }
/// plane_map_update(&layer, VDP2_SCRN_NBG0, column, row, 4, 2);
/// @endcode
extern void plane_map_update(plane_layer_t *layer, vdp2_scrn_t screen, uint16_t column, uint16_t row, uint16_t width,
    uint16_t height);

/// #125. The coordinate increments of NBG0 or NBG1 (ZMXIN, ZMXDN, ZMYIN, ZMYDN, p. 127): plane dots a screen dot,
/// in steps of 1/256. Above 1 is a reduction: x must stay within the plane's ZMCTL designation (p. 129), and both
/// under 8 (three integer bits); an assert names what is past.
///
/// @param layer The layer holding the plane.
/// @param screen The screen whose plane to zoom; NBG0 or NBG1 only.
/// @param x The horizontal coordinate increment in plane dots per screen dot, 1/256 to under 8.
/// @param y The vertical coordinate increment in plane dots per screen dot, 1/256 to under 8.
///
/// ### Example
/// @code{.c}
/// extern plane_layer_t layer; // filled by plane_layer_set
/// plane_zoom_set(&layer, VDP2_SCRN_NBG0, FIX16(0.5), FIX16(0.5)); // twice the size
/// @endcode
extern void plane_zoom_set(plane_layer_t *layer, vdp2_scrn_t screen, fix16_t x, fix16_t y);

/// #125. Writes the plane's line scroll table (the CPU, now) and turns it on: a program calls it in the vertical
/// blank. NULL takes the line scroll off.
///
/// @param layer The layer holding the plane.
/// @param screen The screen whose plane to configure; NBG0 or NBG1 only.
/// @param lines The line scroll table, or NULL to turn the line scroll off.
///
/// ### Example
/// @code{.c}
/// extern plane_layer_t layer; // filled by plane_layer_set
/// static fix16_t offsets[112]; // a line of the table every two of 224
/// const plane_lines_t lines = { .interval = 1, .x = offsets, .y = offsets, .zoom = NULL };
/// plane_lines_set(&layer, VDP2_SCRN_NBG0, &lines); // in the V-blank
/// @endcode
extern void plane_lines_set(plane_layer_t *layer, vdp2_scrn_t screen, const plane_lines_t *lines);

/// #125. Writes the plane's vertical cell scroll values (the CPU, now): width / 8 + 1 of them, a column of 8 dots
/// each, added to the vertical scroll.
/// //? Whether a column is the screen's or the plane's (moved by the horizontal scroll) is on p. 134's figure, which
/// //? our copy lost; the native emulator takes the screen's. The test keeps its horizontal scrolls on whole columns.
///
/// @param layer The layer holding the plane.
/// @param screen The screen whose plane to configure; NBG0 or NBG1 only.
/// @param values The vertical cell scroll values, width / 8 + 1 of them, a column of 8 dots each.
///
/// ### Example
/// @code{.c}
/// extern plane_layer_t layer; // filled by plane_layer_set
/// static fix16_t columns[320 / 8 + 1]; // a 320-dot screen
/// plane_columns_set(&layer, VDP2_SCRN_NBG0, columns);
/// @endcode
extern void plane_columns_set(plane_layer_t *layer, vdp2_scrn_t screen, const fix16_t *values);

/// #125. The mosaic (MZCTL, p. 118): the screens of the mask (NBG0 to NBG3, RBG0; vdp2_scrn_t bits) drawn in
/// blocks of h x v dots, each its top-left dot. 1 to 16 each way; RBG0 horizontally only (p. 117); on NBG0 or NBG1
/// it can't go with the vertical cell scroll (p. 117), which the layer refuses.
///
/// @param layer The layer whose screens are mosaiced.
/// @param screens The vdp2_scrn_t bits of the screens to mosaic: NBG0 to NBG3 and RBG0.
/// @param h The horizontal mosaic block size in dots, 1 to 16.
/// @param v The vertical mosaic block size in dots, 1 to 16.
///
/// ### Example
/// @code{.c}
/// extern plane_layer_t layer; // filled by plane_layer_set
/// plane_mosaic_set(&layer, VDP2_SCRN_NBG0 | VDP2_SCRN_NBG1, 4, 4);
/// @endcode
extern void plane_mosaic_set(plane_layer_t *layer, uint8_t screens, uint8_t h, uint8_t v);

/// The VDP2 address of the screen's characters, or of its bit map's top-left dot (a row is the bit map's width).
///
/// @param layer The layer holding the plane.
/// @param screen The screen whose plane's VRAM address to return.
/// @return The VDP2 address of the screen's characters, or of its bit map's top-left dot.
///
/// ### Example
/// @code{.c}
/// extern plane_layer_t layer; // filled by plane_layer_set
/// vdp2_vram_t picture = plane_vram_get(&layer, VDP2_SCRN_NBG1);
/// @endcode
extern vdp2_vram_t plane_vram_get(const plane_layer_t *layer, vdp2_scrn_t screen);

/// #388: adds the VDP2 VRAM the layer's pieces take to vdp2/usage.h's ranges, with the layer as their owner, in
/// place of what it added before: its pattern name tables and tile sets, or bit maps, and its line and cell scroll
/// tables. Called after plane_layer_set, again after each one. Its colour RAM is counted without it (the palettes'
/// claim, vdp2/usage.h). false when vdp2/usage.h kept no room for a piece. vdp2_usage_clear(layer) takes it away.
///
/// @param layer The layer whose pieces to register.
/// @return true when every piece fit in the ranges vdp2/usage.h kept.
///
/// ### Example
/// @code{.c}
/// extern plane_layer_t layer; // filled by plane_layer_set
/// if (!plane_layer_usage_add(&layer)) {
/// 	// vdp2/usage.h kept no room for a piece
/// }
/// @endcode
extern bool plane_layer_usage_add(const plane_layer_t *layer);

__END_DECLS

#endif /* !_LAYER2D_SCROLL_PLANE_H_ */
