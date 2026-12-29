/**
 *    Name:         page_plane.c
 *    Description:  The screens written by the program (#1146, page_plane.h): places the copies of the characters and
 *                  pages, the screens' own sets, two or three line tables a screen and column tables in VDP2 VRAM,
 *                  plans the banks with plane_banks, writes the registers through Janus's setters and hands out
 *                  addresses. sdk/tests/page_planes judges it.
 *    Version:      0.4.0
 *    Created:      29-12-2026
 *    Modified:     29-12-2026 (0.4.0: three copies and three column tables, #1189);
 *                  29-12-2026 (0.3.1: page_plane_lines_off, #1163);
 *                  29-12-2026 (0.3.0: 16 x 16 characters, NBG2 and NBG3, three line tables, special priority and the
 *                  exchange of planes, #1163);
 *                  29-12-2026 (0.2.0: page_plane_lines_fields_get, #1157)
 *    Author:       Sebastian Toyos
 *
 *    The facts are from the VDP2 User's Manual (ST-058-R2); each names its page, table or figure.
 */

#include <assert.h>
#include <stddef.h>
#include <string.h>

#include <dbgio/dbgio.h>
#include <vdp1.h>
#include <vdp2.h>

#include "page_plane.h"

// A character number counts in 20H bytes (Table 4.2, p. 53).
#define _CHAR_UNIT		0x20U
// TVMD HRESO (p. 16): bits 2-0, 010B and up the high resolution and the exclusive monitor.
#define _TVMD_HRESO_MASK	0x0007U
#define _TVMD_HRESO_HIGH	2U
// A vertical cell scroll column is a cell, 8 dots (p. 134).
#define _COLUMN_DOTS		8
// A line or column value is a longword (Figures 5.4 and 5.7, pp. 132, 135).
#define _ENTRY_BYTES		4
// SCRCTL (p. 137): NBG0's bits 5-0 (VCSC 0, LSCX 1, LSCY 2, LZMX 3, LSS 5-4), NBG1's 13-8.
#define _SCRCTL_SHIFT_NBG1	8
#define _SCRCTL_SCREEN_MASK	0x3FU
// The line scroll's bits of a screen's SCRCTL field: all but VCSC.
#define _SCRCTL_LINES_MASK	0x3EU
// BGON (p. 49): NxON at bit k, NxTPON at bit 8 + k.
#define _BGON_TPON_SHIFT	8
// The screens page_plane_screen_show() takes, NBG2 and NBG3: their first index.
#define _WHOLE_FIRST		PAGE_PLANE_LINE_SCREENS
// The bits of page_plane_t's hidden that index its cycle patterns: NBG2's and NBG3's.
#define _HIDDEN_SHIFT		_WHOLE_FIRST
#define _CYCP_COUNT		4
// The pattern name's size in longwords: two words.
#define _PND_SIZE		2
// The horizontal coordinate increment 1, as a line table holds it (Figure 5.4, p. 132).
#define _ZOOM_ONE		0x00010000UL
#define _LS_FIELDS_MASK		(VDP2_SCRN_LS_TYPE_HORZ | VDP2_SCRN_LS_TYPE_VERT | VDP2_SCRN_LS_TYPE_ZOOM_HORZ)
#define _PRIORITY_MAX		7

static const vdp2_scrn_t _SCREEN[PAGE_PLANE_SCREENS] = { VDP2_SCRN_NBG0, VDP2_SCRN_NBG1, VDP2_SCRN_NBG2,
    VDP2_SCRN_NBG3 };

static int
_screen_index(const page_plane_t *planes, vdp2_scrn_t screen)
{
	int k = 0;

	(void)planes;	// only the asserts read it
	while ((k < (PAGE_PLANE_SCREENS - 1)) && (_SCREEN[k] != screen)) {
		k++;
	}
	assert((_SCREEN[k] == screen) || !"page_plane: a screen other than NBG0 to NBG3");
	assert(planes->layout.nbg[k].on || !"page_plane: a screen the layout doesn't have");
	return k;
}

// Whether the registers written now wait for the next vdp2_sync(): no commit is pending, or the pending one took its
// registers at its vdp2_sync() (VDP1_SYNC_CHANGE_TOGETHER in the variable interval, #1147). Only the asserts ask.
static bool __unused
_registers_free(void)
{
	return !vdp2_sync_busy() ||
	    ((vdp1_sync_change_get() == VDP1_SYNC_CHANGE_TOGETHER) && (vdp1_sync_interval_get() < 0));
}

// The bytes of a screen's page: 64 x 64 names of 8 x 8 characters, 32 x 32 of 16 x 16 (Table 4.8, p. 84).
static uint32_t
_screen_page_bytes(const page_plane_screen_t *s)
{
	return (s->char_size == VDP2_SCRN_CHAR_SIZE_2X2) ? PAGE_PLANE_PAGE_BYTES_16 : PAGE_PLANE_PAGE_BYTES;
}

// The pool's page: the smallest of the screens'.
static uint32_t
_page_bytes(const page_plane_layout_t *layout)
{
	for (int k = 0; k < PAGE_PLANE_SCREENS; k++) {
		if (layout->nbg[k].on && (layout->nbg[k].char_size == VDP2_SCRN_CHAR_SIZE_2X2)) {
			return PAGE_PLANE_PAGE_BYTES_16;
		}
	}
	return PAGE_PLANE_PAGE_BYTES;
}

// A screen's plane in the pool's pages: what its map entries are multiples of, and what they take.
static uint32_t
_plane_pages(const page_plane_layout_t *layout, const page_plane_screen_t *s)
{
	return (uint32_t)s->plane_size * (_screen_page_bytes(s) / _page_bytes(layout));
}

// The largest plane of the screens, in bytes: what the pages' block must start on a multiple of.
static uint32_t
_plane_bytes_max(const page_plane_layout_t *layout)
{
	uint32_t pages = 1;

	for (int k = 0; k < PAGE_PLANE_SCREENS; k++) {
		if (layout->nbg[k].on && (_plane_pages(layout, &layout->nbg[k]) > pages)) {
			pages = _plane_pages(layout, &layout->nbg[k]);
		}
	}
	return pages * _page_bytes(layout);
}

// From one copy's pages to the next one's, in pages: the pages rounded up to the largest plane, so that the second copy
// starts on a plane's boundary as the first does. A plane of 2 or 4 pages ignores the low bits of its map number
// (Table 4.8's note, p. 84): 3 pages after 3 pages would show a 2 x 1 plane at page 3 from page 2.
static uint32_t
_copy_pages(const page_plane_layout_t *layout)
{
	const uint32_t plane = _plane_bytes_max(layout) / _page_bytes(layout);

	return ((layout->pages + plane - 1) / plane) * plane;
}

// The bytes of the block of every copy's pages, the gap between the copies included.
static uint32_t
_pool_bytes(const page_plane_layout_t *layout)
{
	return ((layout->copies - 1U) * _copy_pages(layout) + layout->pages) * _page_bytes(layout);
}

// A set's bytes in the banks: one that goes on into the next bank ends on a plane's boundary, for the pages after it.
static uint32_t
_set_room(const page_plane_layout_t *layout, uint32_t bytes)
{
	const uint32_t align = _plane_bytes_max(layout);

	return (bytes <= PLANE_BANKS_BANK_SIZE) ? bytes : ((bytes + align - 1) & ~(align - 1));
}

static void
_map_check(const page_plane_layout_t *layout, const page_plane_screen_t *s, const uint8_t map[PAGE_PLANE_MAP_PLANES])
{
	const uint32_t size = _plane_pages(layout, s);

	// only the asserts read them
	(void)layout;
	(void)size;
	(void)map;
	for (int i = 0; i < PAGE_PLANE_MAP_PLANES; i++) {
		assert(((map[i] % size) == 0) ||
		    !"page_plane: a map entry that isn't a multiple of the plane's pages (Table 4.8's note, p. 84)");
		assert((((uint32_t)map[i] + size) <= layout->pages) || !"page_plane: a map entry past the pages");
	}
}

static void
_check(const page_plane_layout_t *layout)
{
	bool shared = false;

	assert(((layout->copies >= 1) && (layout->copies <= PAGE_PLANE_COPIES_MAX)) ||
	    !"page_plane: copies other than 1, 2 or 3");
	assert((layout->column_tables == 0) || (layout->column_tables == 2) ||
	    (layout->column_tables == PAGE_PLANE_COLUMN_TABLES_MAX) || !"page_plane: column tables other than 2 or 3");
	assert(((layout->char_bytes > 0) && ((layout->char_bytes % _CHAR_UNIT) == 0)) ||
	    !"page_plane: characters that aren't whole units of 20H bytes");
	assert(((layout->char_bytes * layout->copies) <= VDP2_VRAM_SIZE) ||
	    !"page_plane: the copies' characters are larger than VRAM");
	assert(((layout->pages > 0) && (_pool_bytes(layout) <= PLANE_BANKS_BANK_SIZE)) ||
	    !"page_plane: no pages, or the copies' pages are larger than a bank");
	for (int k = 0; k < PAGE_PLANE_SCREENS; k++) {
		const page_plane_screen_t * const s = &layout->nbg[k];

		if (!s->on) {
			continue;
		}
		assert((s->priority <= _PRIORITY_MAX) || !"page_plane: a priority above 7");
		assert(((s->plane_size == VDP2_SCRN_PLANE_SIZE_1X1) || (s->plane_size == VDP2_SCRN_PLANE_SIZE_2X1) ||
		    (s->plane_size == VDP2_SCRN_PLANE_SIZE_2X2)) || !"page_plane: a plane size that isn't one");
		assert(((s->char_size == VDP2_SCRN_CHAR_SIZE_1X1) || (s->char_size == VDP2_SCRN_CHAR_SIZE_2X2)) ||
		    !"page_plane: a character size that isn't one");
		assert((s->special_priority <= VDP2_SCRN_SF_MODE_2) || !"page_plane: a special priority mode that isn't one");
		assert(((s->reduction <= 2) || (s->reduction == 4)) ||
		    !"page_plane: a reduction other than none, 1/2 or 1/4 (ZMCTL)");
		if (k >= _WHOLE_FIRST) {
			assert(((s->lines == 0) && !s->columns && (s->reduction <= 1)) ||
			    !"page_plane: NBG2 and NBG3 scroll whole only: no line table, columns or reduction");
			assert((s->colours <= PLANE_BANKS_COLOURS_256) || !"page_plane: NBG2 and NBG3 take 16 or 256 colours");
		}
		assert(((s->own_char_bytes == 0) || (k >= _WHOLE_FIRST)) ||
		    !"page_plane: a set of its own on NBG0 or NBG1");
		assert(((s->own_char_bytes % _CHAR_UNIT) == 0) || !"page_plane: a set that isn't whole units of 20H bytes");
		shared = shared || (s->own_char_bytes == 0);
		assert(((s->lines & ~_LS_FIELDS_MASK) == 0) || !"page_plane: a line table field that isn't one");
		assert((s->lines == 0) || (s->line_interval == 1) || (s->line_interval == 2) || (s->line_interval == 4) ||
		    (s->line_interval == 8) || !"page_plane: a line interval other than 1, 2, 4 or 8 (NxLSS, p. 137)");
		assert((s->line_tables == 0) || (s->line_tables == 2) || (s->line_tables == PAGE_PLANE_LINE_TABLES_MAX) ||
		    !"page_plane: line tables other than 2 or 3");
		_map_check(layout, s, s->map);
	}
	assert(shared || !"page_plane: no screen reads the layout's characters");
	(void)shared;	// only the assert reads it
}

// The banks the data goes to, where the program or a plan before fixed them.
typedef struct _banks {
	uint8_t cg[PAGE_PLANE_SCREENS];	// each screen's characters: the layout's, or its own set's
	uint8_t pn;
	uint8_t tables;
} _banks_t;

// Fills the screens plane_banks plans, the pages in banks->pn and the tables in banks->tables, the screens in hidden
// (bit k NBGk) left out.
static void
_screens_fill(const page_plane_t *planes, plane_banks_screens_t *screens, const _banks_t *banks, uint32_t hidden)
{
	const page_plane_layout_t * const layout = &planes->layout;
	const uint32_t cg = (uint32_t)layout->copies * layout->char_bytes;
	const uint32_t cg_room = _set_room(layout, cg);
	int first = -1;	// the first screen, which counts the pages
	int reader = -1;	// the first screen of the layout's characters, which counts them

	memset(screens, 0, sizeof(*screens));
	for (int k = 0; k < PLANE_BANKS_SCREENS; k++) {
		screens->nbg[k].pn_bank = PLANE_BANKS_ANY;
		screens->nbg[k].cg_bank = PLANE_BANKS_ANY;
	}
	for (int k = 0; k < PAGE_PLANE_SCREENS; k++) {
		const page_plane_screen_t * const s = &layout->nbg[k];
		plane_banks_screen_t * const out = &screens->nbg[k];

		if (!s->on || ((hidden & (1U << k)) != 0)) {
			continue;
		}
		out->on = true;
		out->colours = s->colours;
		out->reduction = (s->reduction > 1) ? s->reduction : 1;
		out->vcs = s->columns;
		// The pages are one block: its bytes are counted once, and a screen that reads it too gets its reads in the
		// same bank with no bytes.
		out->pn_bank = banks->pn;
		out->pn_size = (first < 0) ? _pool_bytes(layout) : 0;
		first = (first < 0) ? k : first;
		out->cg_bank = banks->cg[k];
		if (s->own_char_bytes != 0) {
			out->cg_size = _set_room(layout, s->own_char_bytes);
			continue;
		}
		out->cg_size = cg_room;
		if (reader >= 0) {
			out->cg_shared = PLANE_BANKS_CG_SHARED(reader);
		} else {
			reader = k;
		}
	}
	screens->hires = ((vdp2_regs_get()->tvmd & _TVMD_HRESO_MASK) >= _TVMD_HRESO_HIGH);
	screens->cpu_banks = layout->cpu_banks;
	screens->dbgio = dbgio_vdp2_default_started();
	screens->vcs_bank = banks->tables;
	screens->vcs_size = (uint32_t)planes->column_tables * planes->column_count * planes->column_stride * _ENTRY_BYTES;

	uint32_t lines = 0;

	for (int k = 0; k < PAGE_PLANE_LINE_SCREENS; k++) {
		lines += (uint32_t)planes->line_tables[k] * planes->line_entries[k] * planes->line_fields[k] * _ENTRY_BYTES;
	}
	for (int b = 0; b < PLANE_BANKS_BANKS; b++) {
		screens->reserved[b] = plane_banks_kept((uint8_t)b, layout->reserved[b]) + ((b == banks->tables) ? lines : 0);
	}
}

// The first pair of banks for the pages and the tables that feeds the screens: B0 and B1 first, as the VDP2's two
// halves let the pages' reads and the column table's take timings apart, then the rest.
static void
_plan(page_plane_t *planes, plane_banks_screens_t *screens, _banks_t *banks)
{
	static const uint8_t pn_order[PLANE_BANKS_BANKS] = { 2, 3, 0, 1 };
	static const uint8_t tables_order[PLANE_BANKS_BANKS] = { 3, 2, 1, 0 };
	const page_plane_layout_t * const layout = &planes->layout;

	for (int k = 0; k < PAGE_PLANE_SCREENS; k++) {
		banks->cg[k] = (layout->nbg[k].own_char_bytes != 0) ? layout->nbg[k].own_cg_bank : layout->cg_bank;
	}
	for (int p = 0; p < PLANE_BANKS_BANKS; p++) {
		if ((layout->pn_bank != PLANE_BANKS_ANY) && (layout->pn_bank != pn_order[p])) {
			continue;
		}
		for (int t = 0; t < PLANE_BANKS_BANKS; t++) {
			if ((layout->tables_bank != PLANE_BANKS_ANY) && (layout->tables_bank != tables_order[t])) {
				continue;
			}
			banks->pn = pn_order[p];
			banks->tables = tables_order[t];
			_screens_fill(planes, screens, banks, 0);
			if (plane_banks_work_out(screens, &planes->plan).lack == PLANE_BANKS_FED) {
				return;
			}
		}
	}
	// Nothing fits: plane_banks_set's assert names the screen and what it lacks.
	banks->pn = (layout->pn_bank != PLANE_BANKS_ANY) ? layout->pn_bank : pn_order[0];
	banks->tables = (layout->tables_bank != PLANE_BANKS_ANY) ? layout->tables_bank : tables_order[0];
	_screens_fill(planes, screens, banks, 0);
}

// The cycle patterns without NBG2, NBG3 or both, the data where the plan has put it.
static void
_patterns_plan(page_plane_t *planes, const _banks_t *banks)
{
	_banks_t fixed = *banks;
	uint32_t on = 0;
	plane_banks_screens_t screens;
	plane_banks_plan_t plan;

	for (int k = 0; k < PAGE_PLANE_SCREENS; k++) {
		if (!planes->layout.nbg[k].on) {
			continue;
		}
		fixed.cg[k] = planes->plan.cg_bank[k];
		on |= (k >= _WHOLE_FIRST) ? (1U << k) : 0;
	}
	planes->cycp[0] = planes->plan.cycp;
	for (uint32_t m = 1; m < _CYCP_COUNT; m++) {
		const uint32_t hidden = m << _HIDDEN_SHIFT;

		if ((hidden & on) != hidden) {
			continue;	// a screen the layout doesn't have
		}
		_screens_fill(planes, &screens, &fixed, hidden);
		const plane_banks_fail_t fail = plane_banks_work_out(&screens, &plan);

		assert((fail.lack == PLANE_BANKS_FED) || !"page_plane: no cycle patterns with NBG2 or NBG3 hidden");
		(void)fail;
		planes->cycp[m] = plan.cycp;
	}
}

// The characters (those that span banks) first from their bank's start, then the pages, whose block starts on a plane's
// boundary, then the characters that fit a bank and the column tables, and the line tables at the end of their bank,
// under the kept bytes.
static void
_place(page_plane_t *planes, const plane_banks_screens_t *screens, const _banks_t *banks)
{
	const page_plane_layout_t * const layout = &planes->layout;
	uint32_t used[PLANE_BANKS_BANKS] = { 0 };
	uint32_t vram[PAGE_PLANE_SCREENS] = { 0 };	// each set, at its owner
	int reader = -1;
	uint8_t pn_bank = 0;

	for (int k = PAGE_PLANE_SCREENS - 1; k >= 0; k--) {
		if (!layout->nbg[k].on) {
			continue;
		}
		pn_bank = planes->plan.pn_bank[k];
		if (layout->nbg[k].own_char_bytes == 0) {
			reader = k;
		}
	}
	// Two passes over the sets: the ones that span banks, then the pages, then the rest.
	for (int pass = 0; pass < 2; pass++) {
		for (int k = 0; k < PAGE_PLANE_SCREENS; k++) {
			const page_plane_screen_t * const s = &layout->nbg[k];

			if (!s->on || ((s->own_char_bytes == 0) && (k != reader))) {
				continue;
			}
			const uint8_t bank = planes->plan.cg_bank[k];
			uint32_t left = screens->nbg[k].cg_size;

			if ((left > PLANE_BANKS_BANK_SIZE) != (pass == 0)) {
				continue;
			}
			vram[k] = (uint32_t)bank * PLANE_BANKS_BANK_SIZE + used[bank];
			for (uint8_t b = bank; left > 0; b++) {
				const uint32_t part = (left < PLANE_BANKS_BANK_SIZE) ? left : PLANE_BANKS_BANK_SIZE;

				used[b] += part;
				left -= part;
			}
		}
		if (pass == 0) {
			const uint32_t pn_vram = (uint32_t)pn_bank * PLANE_BANKS_BANK_SIZE + used[pn_bank];

			used[pn_bank] += _pool_bytes(layout);
			// A copy past layout.copies is the first.
			for (int c = 0; c < PAGE_PLANE_COPIES_MAX; c++) {
				const uint32_t n = (c < layout->copies) ? (uint32_t)c : 0;

				for (uint32_t u = 0; u < PAGE_PLANE_PAGES_MAX; u++) {
					planes->copy[c].page[u] = (u < layout->pages) ?
					    (uint32_t *)VDP2_VRAM_ADDR(0, pn_vram + (n * _copy_pages(layout) + u) * planes->page_bytes) :
					    NULL;
				}
			}
		}
	}
	if (planes->column_stride != 0) {
		const uint32_t bytes = (uint32_t)planes->column_count * planes->column_stride * _ENTRY_BYTES;
		const uint8_t b = planes->plan.vcs_bank;

		for (uint32_t i = 0; i < planes->column_tables; i++) {
			planes->columns_vram[i] = (uint32_t)b * PLANE_BANKS_BANK_SIZE + used[b] + i * bytes;
		}
	}

	uint32_t at = ((uint32_t)banks->tables + 1) * PLANE_BANKS_BANK_SIZE -
	    plane_banks_kept(banks->tables, layout->reserved[banks->tables]);

	for (int k = PAGE_PLANE_LINE_SCREENS - 1; k >= 0; k--) {
		const uint32_t bytes = (uint32_t)planes->line_entries[k] * planes->line_fields[k] * _ENTRY_BYTES;

		for (int i = planes->line_tables[k] - 1; i >= 0; i--) {
			at -= bytes;
			planes->lines_vram[k][i] = at;
		}
	}

	for (int k = 0; k < PAGE_PLANE_SCREENS; k++) {
		if (layout->nbg[k].on && (layout->nbg[k].own_char_bytes != 0)) {
			planes->own_chars[k] = (void *)VDP2_VRAM_ADDR(0, vram[k]);
			planes->own_first_char[k] = vram[k] / _CHAR_UNIT;
		}
	}
	for (int c = 0; c < PAGE_PLANE_COPIES_MAX; c++) {
		// A copy past layout.copies is the first.
		const uint32_t chars = vram[reader] + ((c < layout->copies) ? (uint32_t)c : 0) * layout->char_bytes;

		planes->copy[c].chars = (void *)VDP2_VRAM_ADDR(0, chars);
		planes->copy[c].first_char = chars / _CHAR_UNIT;
	}
}

static void
_zero(uint32_t vram, uint32_t bytes, uint32_t value)
{
	volatile uint32_t * const to = (volatile uint32_t *)VDP2_VRAM_ADDR(0, vram);

	for (uint32_t i = 0; i < (bytes / _ENTRY_BYTES); i++) {
		to[i] = value;
	}
}

static uint32_t
_vram_of(const void *address)
{
	return (uint32_t)(uintptr_t)address - (uint32_t)VDP2_VRAM_ADDR(0, 0);
}

static void
_tables_zero(const page_plane_t *planes)
{
	for (int k = 0; k < PAGE_PLANE_LINE_SCREENS; k++) {
		const uint32_t fields = planes->line_fields[k];

		for (int i = 0; i < planes->line_tables[k]; i++) {
			volatile uint32_t * const to = (volatile uint32_t *)VDP2_VRAM_ADDR(0, planes->lines_vram[k][i]);

			for (uint32_t e = 0; e < planes->line_entries[k]; e++) {
				for (uint32_t f = 0; f < fields; f++) {
					// The zoom is the last field of an entry (Figure 5.4, p. 132).
					const bool zoom = ((planes->layout.nbg[k].lines & VDP2_SCRN_LS_TYPE_ZOOM_HORZ) != 0) &&
					    (f == (fields - 1));

					to[e * fields + f] = zoom ? _ZOOM_ONE : 0;
				}
			}
		}
	}
	for (int i = 0; i < planes->column_tables; i++) {
		_zero(planes->columns_vram[i], (uint32_t)planes->column_count * planes->column_stride * _ENTRY_BYTES, 0);
	}
}

// The registers of screen k's line table: the one lines_shown names, with these fields; none of them with no fields.
static void
_lines_register(const page_plane_t *planes, int k, vdp2_scrn_ls_type_t fields)
{
	if (fields == 0) {
		vdp2_regs_get()->scrctl &= (uint16_t)~(_SCRCTL_LINES_MASK << (k * _SCRCTL_SHIFT_NBG1));
		return;
	}
	const vdp2_scrn_ls_format_t format = {
		.scroll_screen = _SCREEN[k],
		.table_base = VDP2_VRAM_ADDR(0, planes->lines_vram[k][planes->lines_shown[k]]),
		.interval = planes->layout.nbg[k].line_interval,
		.type = fields
	};

	vdp2_scrn_ls_set(&format);
}

// The map registers of one screen: the pages of the shown copy. The character size and the pattern name size are what
// vdp2_scrn_map_plane_set scales the address by.
static void
_map_registers(const page_plane_t *planes, int k)
{
	const page_plane_screen_t * const s = &planes->layout.nbg[k];
	const page_plane_copy_t * const copy = &planes->copy[planes->shown];
	const vdp2_scrn_cell_format_t format = {
		.scroll_screen = _SCREEN[k],
		.char_size = s->char_size,
		.pnd_size = _PND_SIZE
	};

	for (int i = 0; i < PAGE_PLANE_MAP_PLANES; i++) {
		vdp2_scrn_map_plane_set(&format, (vdp2_scrn_plane_t)i, (vdp2_vram_t)(uintptr_t)copy->page[s->map[i]]);
	}
}

// A screen's own set, blank, and the pages its map shows, which name its first character: a name of 0 is character 0 of
// VRAM, which isn't its set's.
static void
_own_zero(const page_plane_t *planes, int k)
{
	const page_plane_layout_t * const layout = &planes->layout;
	const page_plane_screen_t * const s = &layout->nbg[k];

	_zero(_vram_of(planes->own_chars[k]), s->own_char_bytes, 0);
	for (int c = 0; c < layout->copies; c++) {
		for (int i = 0; i < PAGE_PLANE_MAP_PLANES; i++) {
			for (uint32_t u = 0; u < _plane_pages(layout, s); u++) {
				_zero(_vram_of(planes->copy[c].page[s->map[i] + u]), planes->page_bytes, planes->own_first_char[k]);
			}
		}
	}
}

void
page_plane_set(page_plane_t *planes, const page_plane_layout_t *layout)
{
	assert(planes != NULL);
	assert(layout != NULL);
	memset(planes, 0, sizeof(*planes));
	planes->layout = *layout;
	_check(layout);
	planes->page_bytes = _page_bytes(layout);

	uint16_t width;
	uint16_t height;

	vdp2_tvmd_display_res_get(&width, &height);
	for (int k = 0; k < PAGE_PLANE_LINE_SCREENS; k++) {
		const page_plane_screen_t * const s = &layout->nbg[k];

		if (!s->on) {
			continue;
		}
		if (s->lines != 0) {
			planes->line_fields[k] = (uint8_t)(((s->lines & VDP2_SCRN_LS_TYPE_HORZ) != 0) +
			    ((s->lines & VDP2_SCRN_LS_TYPE_VERT) != 0) + ((s->lines & VDP2_SCRN_LS_TYPE_ZOOM_HORZ) != 0));
			planes->line_entries[k] = (uint16_t)(height / s->line_interval);
			planes->line_tables[k] = (s->line_tables == 0) ? 2 : s->line_tables;
			planes->line_named[k] = s->lines;
		}
		planes->column_stride += s->columns ? 1 : 0;
	}
	planes->column_count = (uint16_t)(width / _COLUMN_DOTS + 1);
	if (planes->column_stride != 0) {
		planes->column_tables = (layout->column_tables == 0) ? 2 : layout->column_tables;
	}

	plane_banks_screens_t screens;
	_banks_t banks;

	_plan(planes, &screens, &banks);
	(void)plane_banks_set(&screens, &planes->plan);
	_patterns_plan(planes, &banks);
	_place(planes, &screens, &banks);

	for (int c = 0; c < layout->copies; c++) {
		_zero(_vram_of(planes->copy[c].chars), layout->char_bytes, 0);
		for (uint32_t u = 0; u < layout->pages; u++) {
			// A name of 0 is character 0 of VRAM: the copy's own first one is blank.
			_zero(_vram_of(planes->copy[c].page[u]), planes->page_bytes, planes->copy[c].first_char);
		}
	}
	for (int k = _WHOLE_FIRST; k < PAGE_PLANE_SCREENS; k++) {
		if (planes->own_chars[k] != NULL) {
			_own_zero(planes, k);
		}
	}
	_tables_zero(planes);

	vdp2_ioregs_t * const regs = vdp2_regs_get();
	const vdp2_scrn_disp_t shown = vdp2_scrn_display_get();
	uint16_t disp = (uint16_t)shown;

	for (int k = 0; k < PLANE_BANKS_SCREENS; k++) {
		// dbgio's screen is on or off as dbgio has it (#345).
		if ((k != PLANE_BANKS_DBGIO_SCREEN) || !dbgio_vdp2_default_started()) {
			disp &= (uint16_t)~((1U << k) | (1U << (_BGON_TPON_SHIFT + k)));
		}
	}
	for (int k = 0; k < PAGE_PLANE_SCREENS; k++) {
		const page_plane_screen_t * const s = &layout->nbg[k];

		if (!s->on) {
			continue;
		}
		const vdp2_cram_t palette = (vdp2_cram_t)VDP2_CRAM_ADDR(0);
		const vdp2_scrn_cell_format_t format = {
			.scroll_screen = _SCREEN[k],
			.ccc = (vdp2_scrn_ccc_t)s->colours,
			.char_size = s->char_size,
			.pnd_size = _PND_SIZE,
			.aux_mode = VDP2_SCRN_AUX_MODE_0,
			.plane_size = s->plane_size,
			.cpd_base = (vdp2_vram_t)(uintptr_t)((s->own_char_bytes != 0) ? planes->own_chars[k] :
			    planes->copy[0].chars),
			.palette_base = palette
		};
		const vdp2_scrn_normal_map_t map = {
			.plane_a = (vdp2_vram_t)(uintptr_t)planes->copy[0].page[s->map[0]],
			.plane_b = (vdp2_vram_t)(uintptr_t)planes->copy[0].page[s->map[1]],
			.plane_c = (vdp2_vram_t)(uintptr_t)planes->copy[0].page[s->map[2]],
			.plane_d = (vdp2_vram_t)(uintptr_t)planes->copy[0].page[s->map[3]]
		};

		vdp2_scrn_cell_format_set(&format, &map);

		if (k < PAGE_PLANE_LINE_SCREENS) {
			const fix16_vec2_t one = { .x = FIX16(1.0), .y = FIX16(1.0) };

			vdp2_scrn_reduction_set(_SCREEN[k], (s->reduction == 4) ? VDP2_SCRN_REDUCTION_QUARTER :
			    ((s->reduction == 2) ? VDP2_SCRN_REDUCTION_HALF : VDP2_SCRN_REDUCTION_NONE));
			vdp2_scrn_reduction_xy_set(_SCREEN[k], &one);
			regs->scrctl &= (uint16_t)~(_SCRCTL_SCREEN_MASK << (k * _SCRCTL_SHIFT_NBG1));
			if (s->lines != 0) {
				_lines_register(planes, k, s->lines);
			}
		}
		if (s->special_priority != 0) {
			vdp2_scrn_sf_set(_SCREEN[k], s->special_priority, VDP2_SCRN_SF_TYPE_NONE, s->special_code);
		}
		vdp2_scrn_priority_set(_SCREEN[k], s->priority);
		vdp2_scrn_scroll_x_set(_SCREEN[k], 0);
		vdp2_scrn_scroll_y_set(_SCREEN[k], 0);
		disp |= (uint16_t)((1U << k) | (s->opaque ? (1U << (_BGON_TPON_SHIFT + k)) : 0));
	}
	vdp2_scrn_display_set((vdp2_scrn_disp_t)disp);
}

// The copy the next flip shows: the one that has been off the screen longest.
static uint8_t
_copy_next(const page_plane_t *planes)
{
	const uint8_t next = (uint8_t)(planes->shown + 1);

	return (next < planes->layout.copies) ? next : 0;
}

const page_plane_copy_t *
page_plane_copy_get(const page_plane_t *planes, page_plane_which_t which)
{
	assert(planes != NULL);

	return &planes->copy[(which == PAGE_PLANE_SPARE) ? _copy_next(planes) : planes->shown];
}

void
page_plane_copy_flip(page_plane_t *planes)
{
	assert(planes != NULL);
	assert(!vdp2_sync_busy() || !"page_plane: a flip with a vdp2_sync pending: vdp2_sync_wait first");
	planes->shown = _copy_next(planes);
	for (int k = 0; k < PAGE_PLANE_SCREENS; k++) {
		if (planes->layout.nbg[k].on) {
			_map_registers(planes, k);
		}
	}
}

void
page_plane_map_set(page_plane_t *planes, vdp2_scrn_t screen, const uint8_t map[PAGE_PLANE_MAP_PLANES])
{
	assert(planes != NULL);
	assert(map != NULL);
	const int k = _screen_index(planes, screen);
	page_plane_screen_t * const s = &planes->layout.nbg[k];

	_map_check(&planes->layout, s, map);
	for (int i = 0; i < PAGE_PLANE_MAP_PLANES; i++) {
		s->map[i] = map[i];
	}
	_map_registers(planes, k);
}

// Hands out screen k's next line table and names it in the registers with these fields. With three, the one named last
// and the one before are the screen's or a pending commit's.
static uint32_t *
_lines_next(page_plane_t *planes, int k, vdp2_scrn_ls_type_t fields)
{
	assert((planes->layout.nbg[k].lines != 0) || !"page_plane: a screen with no line table");
	assert(!vdp2_sync_busy() || ((planes->line_tables[k] == PAGE_PLANE_LINE_TABLES_MAX) && _registers_free()) ||
	    !"page_plane: a line table asked with a vdp2_sync pending: vdp2_sync_wait first");
	const uint8_t next = (uint8_t)(planes->lines_shown[k] + 1);

	planes->lines_shown[k] = (next < planes->line_tables[k]) ? next : 0;
	planes->line_named[k] = fields;
	_lines_register(planes, k, fields);

	return (uint32_t *)VDP2_VRAM_ADDR(0, planes->lines_vram[k][planes->lines_shown[k]]);
}

uint32_t *
page_plane_lines_get(page_plane_t *planes, vdp2_scrn_t screen)
{
	assert(planes != NULL);
	const int k = _screen_index(planes, screen);

	return _lines_next(planes, k, planes->layout.nbg[k].lines);
}

uint32_t *
page_plane_lines_fields_get(page_plane_t *planes, vdp2_scrn_t screen, vdp2_scrn_ls_type_t fields)
{
	assert(planes != NULL);
	const int k = _screen_index(planes, screen);

	// The room is the layout's fields' (_place), and a table of none isn't read.
	assert(((fields != 0) && ((fields & ~planes->layout.nbg[k].lines) == 0)) ||
	    !"page_plane: line table fields that are none or aren't the layout's");

	return _lines_next(planes, k, fields);
}

void
page_plane_lines_off(page_plane_t *planes, vdp2_scrn_t screen)
{
	assert(planes != NULL);
	const int k = _screen_index(planes, screen);

	assert((planes->layout.nbg[k].lines != 0) || !"page_plane: a screen with no line table");
	assert(_registers_free() || !"page_plane: line tables off with a vdp2_sync pending: vdp2_sync_wait first");
	// lines_shown stays: the next table handed out is the one after it, which no commit since has named. No fields
	// named keeps the lines off through an exchange of planes.
	planes->line_named[k] = 0;
	_lines_register(planes, k, 0);
}

uint32_t *
page_plane_columns_get(page_plane_t *planes)
{
	assert(planes != NULL);
	assert((planes->column_stride != 0) || !"page_plane: no screen takes columns");
	assert(!vdp2_sync_busy() || !"page_plane: a column table asked with a vdp2_sync pending: vdp2_sync_wait first");
	const uint8_t next = (uint8_t)(planes->columns_shown + 1);

	planes->columns_shown = (next < planes->column_tables) ? next : 0;

	const uint32_t vram = planes->columns_vram[planes->columns_shown];

	for (int k = 0; k < PAGE_PLANE_LINE_SCREENS; k++) {
		if (planes->layout.nbg[k].on && planes->layout.nbg[k].columns) {
			const vdp2_scrn_vcs_format_t format = {
				.scroll_screen = _SCREEN[k],
				.table_base = VDP2_VRAM_ADDR(0, vram)
			};

			vdp2_scrn_vcs_set(&format);
		}
	}
	return (uint32_t *)VDP2_VRAM_ADDR(0, vram);
}

void
page_plane_columns_off(page_plane_t *planes)
{
	assert(planes != NULL);
	(void)planes;
	vdp2_scrn_vcs_clear();
}

void
page_plane_screen_show(page_plane_t *planes, vdp2_scrn_t screen, bool shown)
{
	assert(planes != NULL);
	const int k = _screen_index(planes, screen);

	assert((k >= _WHOLE_FIRST) || !"page_plane: only NBG2 and NBG3 are shown and hidden");
	assert(_registers_free() || !"page_plane: a screen shown or hidden with a vdp2_sync pending: vdp2_sync_wait first");
	const uint8_t bit = (uint8_t)(1U << k);

	planes->hidden = shown ? (uint8_t)(planes->hidden & ~bit) : (uint8_t)(planes->hidden | bit);
	vdp2_vram_cycp_set(&planes->cycp[planes->hidden >> _HIDDEN_SHIFT]);

	const vdp2_scrn_disp_t on = vdp2_scrn_display_get();
	const uint16_t disp = (uint16_t)on;

	vdp2_scrn_display_set((vdp2_scrn_disp_t)(shown ? (disp | bit) : (disp & ~bit)));
}

// The fields of a's and b's planes change places.
#define _SWAP(a, b) do {		\
	__typeof__(a) held = (a);	\
					\
	(a) = (b);			\
	(b) = held;			\
} while (0)

void
page_plane_planes_exchange(page_plane_t *planes)
{
	assert(planes != NULL);
	page_plane_screen_t * const a = &planes->layout.nbg[0];
	page_plane_screen_t * const b = &planes->layout.nbg[1];

	assert((a->on && b->on) || !"page_plane: an exchange without both NBG0 and NBG1");
	assert(((a->colours == b->colours) && (a->char_size == b->char_size) && (a->reduction == b->reduction)) ||
	    !"page_plane: an exchange of screens with other colours, character sizes or reductions");
	assert(_registers_free() || !"page_plane: an exchange with a vdp2_sync pending: vdp2_sync_wait first");
	for (int i = 0; i < PAGE_PLANE_MAP_PLANES; i++) {
		_SWAP(a->map[i], b->map[i]);
	}
	_SWAP(a->plane_size, b->plane_size);
	_SWAP(a->lines, b->lines);
	_SWAP(a->line_interval, b->line_interval);
	_SWAP(a->line_tables, b->line_tables);
	_SWAP(planes->line_fields[0], planes->line_fields[1]);
	_SWAP(planes->line_entries[0], planes->line_entries[1]);
	_SWAP(planes->line_tables[0], planes->line_tables[1]);
	_SWAP(planes->line_named[0], planes->line_named[1]);
	_SWAP(planes->lines_shown[0], planes->lines_shown[1]);
	for (int i = 0; i < PAGE_PLANE_LINE_TABLES_MAX; i++) {
		_SWAP(planes->lines_vram[0][i], planes->lines_vram[1][i]);
	}
	for (int k = 0; k < PAGE_PLANE_LINE_SCREENS; k++) {
		const vdp2_scrn_cell_format_t format = {
			.scroll_screen = _SCREEN[k],
			.plane_size = planes->layout.nbg[k].plane_size
		};

		vdp2_scrn_plane_size_set(&format);
		_map_registers(planes, k);
		_lines_register(planes, k, planes->line_named[k]);
	}
}
