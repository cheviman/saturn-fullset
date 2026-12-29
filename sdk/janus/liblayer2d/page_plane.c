/**
 *    Name:         page_plane.c
 *    Description:  NBG0 and NBG1 written by the program (#1146, page_plane.h): places the copies of the characters and
 *                  pages and two line tables a screen and two column tables in VDP2 VRAM, plans the banks with
 *                  plane_banks, writes the registers through Janus's setters and hands out addresses.
 *                  sdk/tests/page_planes judges it.
 *    Version:      0.2.0
 *    Created:      29-12-2026
 *    Modified:     29-12-2026 (0.2.0: page_plane_lines_fields_get, #1157)
 *    Author:       Sebastian Toyos
 *
 *    The facts are from the VDP2 User's Manual (ST-058-R2); each names its page, table or figure.
 */

#include <assert.h>
#include <stddef.h>
#include <string.h>

#include <dbgio/dbgio.h>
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
// The horizontal coordinate increment 1, as a line table holds it (Figure 5.4, p. 132).
#define _ZOOM_ONE		0x00010000UL
#define _LS_FIELDS_MASK		(VDP2_SCRN_LS_TYPE_HORZ | VDP2_SCRN_LS_TYPE_VERT | VDP2_SCRN_LS_TYPE_ZOOM_HORZ)
#define _PRIORITY_MAX		7

static const vdp2_scrn_t _SCREEN[PAGE_PLANE_SCREENS] = { VDP2_SCRN_NBG0, VDP2_SCRN_NBG1 };

static int
_screen_index(const page_plane_t *planes, vdp2_scrn_t screen)
{
	const int k = (screen == VDP2_SCRN_NBG1) ? 1 : 0;

	(void)planes;	// only the asserts read it
	assert(((screen == VDP2_SCRN_NBG0) || (screen == VDP2_SCRN_NBG1)) ||
	    !"page_plane: a screen other than NBG0 and NBG1");
	assert(planes->layout.nbg[k].on || !"page_plane: a screen the layout doesn't have");
	return k;
}

// The largest plane of the screens, in bytes: what the pages' block must start on a multiple of.
static uint32_t
_plane_bytes_max(const page_plane_layout_t *layout)
{
	uint32_t pages = 1;

	for (int k = 0; k < PAGE_PLANE_SCREENS; k++) {
		if (layout->nbg[k].on && ((uint32_t)layout->nbg[k].plane_size > pages)) {
			pages = (uint32_t)layout->nbg[k].plane_size;
		}
	}
	return pages * PAGE_PLANE_PAGE_BYTES;
}

// From one copy's pages to the next one's, in pages: the pages rounded up to the largest plane, so that the second copy
// starts on a plane's boundary as the first does. A plane of 2 or 4 pages ignores the low bits of its map number
// (Table 4.8's note, p. 84): 3 pages after 3 pages would show a 2 x 1 plane at page 3 from page 2.
static uint32_t
_copy_pages(const page_plane_layout_t *layout)
{
	const uint32_t plane = _plane_bytes_max(layout) / PAGE_PLANE_PAGE_BYTES;

	return ((layout->pages + plane - 1) / plane) * plane;
}

// The bytes of the block of every copy's pages, the gap between the copies included.
static uint32_t
_pool_bytes(const page_plane_layout_t *layout)
{
	return ((layout->copies - 1U) * _copy_pages(layout) + layout->pages) * PAGE_PLANE_PAGE_BYTES;
}

static void
_map_check(const page_plane_layout_t *layout, uint32_t size, const uint8_t map[PAGE_PLANE_MAP_PLANES])
{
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
	assert(((layout->copies == 1) || (layout->copies == 2)) || !"page_plane: copies other than 1 or 2");
	assert(((layout->char_bytes > 0) && ((layout->char_bytes % _CHAR_UNIT) == 0)) ||
	    !"page_plane: characters that aren't whole units of 20H bytes");
	assert(((layout->char_bytes * layout->copies) <= VDP2_VRAM_SIZE) ||
	    !"page_plane: the copies' characters are larger than VRAM");
	assert(((layout->pages > 0) && (_pool_bytes(layout) <= PLANE_BANKS_BANK_SIZE)) ||
	    !"page_plane: no pages, or the copies' pages are larger than a bank (8 pages between the copies)");
	assert((layout->nbg[0].on || layout->nbg[1].on) || !"page_plane: no screen");
	for (int k = 0; k < PAGE_PLANE_SCREENS; k++) {
		const page_plane_screen_t * const s = &layout->nbg[k];

		if (!s->on) {
			continue;
		}
		assert((s->priority <= _PRIORITY_MAX) || !"page_plane: a priority above 7");
		assert(((s->plane_size == VDP2_SCRN_PLANE_SIZE_1X1) || (s->plane_size == VDP2_SCRN_PLANE_SIZE_2X1) ||
		    (s->plane_size == VDP2_SCRN_PLANE_SIZE_2X2)) || !"page_plane: a plane size that isn't one");
		assert(((s->reduction <= 2) || (s->reduction == 4)) ||
		    !"page_plane: a reduction other than none, 1/2 or 1/4 (ZMCTL)");
		assert(((s->lines & ~_LS_FIELDS_MASK) == 0) || !"page_plane: a line table field that isn't one");
		assert((s->lines == 0) || (s->line_interval == 1) || (s->line_interval == 2) || (s->line_interval == 4) ||
		    (s->line_interval == 8) || !"page_plane: a line interval other than 1, 2, 4 or 8 (NxLSS, p. 137)");
		_map_check(layout, (uint32_t)s->plane_size, s->map);
	}
}

// Fills the screens plane_banks plans, the pages in pn_bank and the tables in tables_bank.
static void
_screens_fill(const page_plane_t *planes, plane_banks_screens_t *screens, uint8_t pn_bank, uint8_t tables_bank)
{
	const page_plane_layout_t * const layout = &planes->layout;
	const uint32_t cg = (uint32_t)layout->copies * layout->char_bytes;
	// Characters that span banks end in their last one with the pages after them, which start aligned.
	const uint32_t align = _plane_bytes_max(layout);
	const uint32_t cg_room = (cg <= PLANE_BANKS_BANK_SIZE) ? cg : ((cg + align - 1) & ~(align - 1));
	int first = -1;

	memset(screens, 0, sizeof(*screens));
	for (int k = 0; k < PLANE_BANKS_SCREENS; k++) {
		screens->nbg[k].pn_bank = PLANE_BANKS_ANY;
		screens->nbg[k].cg_bank = PLANE_BANKS_ANY;
	}
	for (int k = 0; k < PAGE_PLANE_SCREENS; k++) {
		const page_plane_screen_t * const s = &layout->nbg[k];
		plane_banks_screen_t * const out = &screens->nbg[k];

		if (!s->on) {
			continue;
		}
		out->on = true;
		out->colours = s->colours;
		out->reduction = (s->reduction > 1) ? s->reduction : 1;
		out->vcs = s->columns;
		// The pages are one block: its bytes are counted once, and a screen that reads it too gets its reads in the
		// same bank with no bytes.
		out->pn_bank = pn_bank;
		out->pn_size = (first < 0) ? _pool_bytes(layout) : 0;
		out->cg_bank = layout->cg_bank;
		out->cg_size = cg_room;
		if (first >= 0) {
			out->cg_shared = PLANE_BANKS_CG_SHARED(first);
		} else {
			first = k;
		}
	}
	screens->hires = ((vdp2_regs_get()->tvmd & _TVMD_HRESO_MASK) >= _TVMD_HRESO_HIGH);
	screens->cpu_banks = layout->cpu_banks;
	screens->dbgio = dbgio_vdp2_default_started();
	screens->vcs_bank = tables_bank;
	screens->vcs_size = 2 * (uint32_t)planes->column_count * planes->column_stride * _ENTRY_BYTES;

	uint32_t lines = 0;

	for (int k = 0; k < PAGE_PLANE_SCREENS; k++) {
		lines += 2 * (uint32_t)planes->line_entries[k] * planes->line_fields[k] * _ENTRY_BYTES;
	}
	for (int b = 0; b < PLANE_BANKS_BANKS; b++) {
		screens->reserved[b] = plane_banks_kept((uint8_t)b, layout->reserved[b]) + ((b == tables_bank) ? lines : 0);
	}
}

// The first pair of banks for the pages and the tables that feeds the screens: B0 and B1 first, as the VDP2's two
// halves let the pages' reads and the column table's take timings apart, then the rest.
static void
_plan(page_plane_t *planes, plane_banks_screens_t *screens, uint8_t *tables)
{
	static const uint8_t pn_order[PLANE_BANKS_BANKS] = { 2, 3, 0, 1 };
	static const uint8_t tables_order[PLANE_BANKS_BANKS] = { 3, 2, 1, 0 };
	const page_plane_layout_t * const layout = &planes->layout;

	for (int p = 0; p < PLANE_BANKS_BANKS; p++) {
		if ((layout->pn_bank != PLANE_BANKS_ANY) && (layout->pn_bank != pn_order[p])) {
			continue;
		}
		for (int t = 0; t < PLANE_BANKS_BANKS; t++) {
			if ((layout->tables_bank != PLANE_BANKS_ANY) && (layout->tables_bank != tables_order[t])) {
				continue;
			}
			_screens_fill(planes, screens, pn_order[p], tables_order[t]);
			if (plane_banks_work_out(screens, &planes->plan).lack == PLANE_BANKS_FED) {
				*tables = tables_order[t];
				return;
			}
		}
	}
	// Nothing fits: plane_banks_set's assert names the screen and what it lacks.
	*tables = (layout->tables_bank != PLANE_BANKS_ANY) ? layout->tables_bank : tables_order[0];
	_screens_fill(planes, screens, (layout->pn_bank != PLANE_BANKS_ANY) ? layout->pn_bank : pn_order[0], *tables);
}

// The characters (those that span banks) first from their bank's start, then the pages, whose block starts on a plane's
// boundary, then the characters that fit a bank and the column tables, and the line tables at the end of their bank,
// under the kept bytes.
static void
_place(page_plane_t *planes, const plane_banks_screens_t *screens, uint8_t tables)
{
	const page_plane_layout_t * const layout = &planes->layout;
	uint32_t used[PLANE_BANKS_BANKS] = { 0 };
	const int first = layout->nbg[0].on ? 0 : 1;
	const uint8_t cg_bank = planes->plan.cg_bank[first];
	const uint8_t pn_bank = planes->plan.pn_bank[first];
	const uint32_t cg = (uint32_t)layout->copies * layout->char_bytes;
	const bool cg_spans = (cg > PLANE_BANKS_BANK_SIZE);
	uint32_t cg_vram = (uint32_t)cg_bank * PLANE_BANKS_BANK_SIZE;

	if (cg_spans) {
		uint32_t left = screens->nbg[first].cg_size;

		for (uint8_t b = cg_bank; left > 0; b++) {
			const uint32_t part = (left < PLANE_BANKS_BANK_SIZE) ? left : PLANE_BANKS_BANK_SIZE;

			used[b] += part;
			left -= part;
		}
	}
	const uint32_t pn_vram = (uint32_t)pn_bank * PLANE_BANKS_BANK_SIZE + used[pn_bank];

	used[pn_bank] += _pool_bytes(layout);
	if (!cg_spans) {
		cg_vram += used[cg_bank];
		used[cg_bank] += cg;
	}
	if (planes->column_stride != 0) {
		const uint32_t bytes = (uint32_t)planes->column_count * planes->column_stride * _ENTRY_BYTES;
		const uint8_t b = planes->plan.vcs_bank;

		planes->columns_vram[0] = (uint32_t)b * PLANE_BANKS_BANK_SIZE + used[b];
		planes->columns_vram[1] = planes->columns_vram[0] + bytes;
	}

	uint32_t at = ((uint32_t)tables + 1) * PLANE_BANKS_BANK_SIZE -
	    plane_banks_kept(tables, layout->reserved[tables]);

	for (int k = PAGE_PLANE_SCREENS - 1; k >= 0; k--) {
		const uint32_t bytes = (uint32_t)planes->line_entries[k] * planes->line_fields[k] * _ENTRY_BYTES;

		for (int i = 1; i >= 0; i--) {
			at -= bytes;
			planes->lines_vram[k][i] = at;
		}
	}

	for (int c = 0; c < 2; c++) {
		page_plane_copy_t * const copy = &planes->copy[c];
		// With one copy the second is the first.
		const uint32_t n = (layout->copies == 2) ? (uint32_t)c : 0;
		const uint32_t chars = cg_vram + n * layout->char_bytes;

		copy->chars = (void *)VDP2_VRAM_ADDR(0, chars);
		copy->first_char = chars / _CHAR_UNIT;
		for (uint32_t p = 0; p < PAGE_PLANE_PAGES_MAX; p++) {
			copy->page[p] = (p < layout->pages) ?
			    (uint32_t *)VDP2_VRAM_ADDR(0, pn_vram + (n * _copy_pages(layout) + p) *
			    PAGE_PLANE_PAGE_BYTES) : NULL;
		}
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
	for (int k = 0; k < PAGE_PLANE_SCREENS; k++) {
		const uint32_t fields = planes->line_fields[k];

		for (int i = 0; i < 2; i++) {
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
	for (int i = 0; (i < 2) && (planes->column_stride != 0); i++) {
		_zero(planes->columns_vram[i], (uint32_t)planes->column_count * planes->column_stride * _ENTRY_BYTES, 0);
	}
}

// The registers of screen k's line table: the one lines_shown names, with these fields.
static void
_lines_register(const page_plane_t *planes, int k, vdp2_scrn_ls_type_t fields)
{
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
		.char_size = VDP2_SCRN_CHAR_SIZE_1X1,
		.pnd_size = 2
	};

	for (int i = 0; i < PAGE_PLANE_MAP_PLANES; i++) {
		vdp2_scrn_map_plane_set(&format, (vdp2_scrn_plane_t)i, (vdp2_vram_t)(uintptr_t)copy->page[s->map[i]]);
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

	uint16_t width;
	uint16_t height;

	vdp2_tvmd_display_res_get(&width, &height);
	for (int k = 0; k < PAGE_PLANE_SCREENS; k++) {
		const page_plane_screen_t * const s = &layout->nbg[k];

		if (!s->on) {
			continue;
		}
		if (s->lines != 0) {
			planes->line_fields[k] = (uint8_t)(((s->lines & VDP2_SCRN_LS_TYPE_HORZ) != 0) +
			    ((s->lines & VDP2_SCRN_LS_TYPE_VERT) != 0) + ((s->lines & VDP2_SCRN_LS_TYPE_ZOOM_HORZ) != 0));
			planes->line_entries[k] = (uint16_t)(height / s->line_interval);
		}
		planes->column_stride += s->columns ? 1 : 0;
	}
	planes->column_count = (uint16_t)(width / _COLUMN_DOTS + 1);

	plane_banks_screens_t screens;
	uint8_t tables;

	_plan(planes, &screens, &tables);
	(void)plane_banks_set(&screens, &planes->plan);
	_place(planes, &screens, tables);

	for (int c = 0; c < layout->copies; c++) {
		_zero(_vram_of(planes->copy[c].chars), layout->char_bytes, 0);
		for (uint32_t p = 0; p < layout->pages; p++) {
			// A name of 0 is character 0 of VRAM: the copy's own first one is blank.
			_zero(_vram_of(planes->copy[c].page[p]), PAGE_PLANE_PAGE_BYTES, planes->copy[c].first_char);
		}
	}
	_tables_zero(planes);

	vdp2_ioregs_t * const regs = vdp2_regs_get();
	const vdp2_scrn_disp_t shown = vdp2_scrn_display_get();
	uint16_t disp = (uint16_t)shown;

	for (int k = 0; k < PLANE_BANKS_SCREENS; k++) {
		// dbgio's screen is on or off as dbgio has it (#345). BGON: NxON bit k, NxTPON bit 8 + k (p. 49).
		if ((k != PLANE_BANKS_DBGIO_SCREEN) || !dbgio_vdp2_default_started()) {
			disp &= (uint16_t)~((1U << k) | (0x0100U << k));
		}
	}
	for (int k = 0; k < PAGE_PLANE_SCREENS; k++) {
		const page_plane_screen_t * const s = &layout->nbg[k];

		if (!s->on) {
			continue;
		}
		const vdp2_scrn_cell_format_t format = {
			.scroll_screen = _SCREEN[k],
			.ccc = (vdp2_scrn_ccc_t)s->colours,
			.char_size = VDP2_SCRN_CHAR_SIZE_1X1,
			.pnd_size = 2,
			.aux_mode = VDP2_SCRN_AUX_MODE_0,
			.plane_size = s->plane_size,
			.cpd_base = (vdp2_vram_t)(uintptr_t)planes->copy[0].chars,
			.palette_base = (vdp2_cram_t)VDP2_CRAM_ADDR(0)
		};
		const vdp2_scrn_normal_map_t map = {
			.plane_a = (vdp2_vram_t)(uintptr_t)planes->copy[0].page[s->map[0]],
			.plane_b = (vdp2_vram_t)(uintptr_t)planes->copy[0].page[s->map[1]],
			.plane_c = (vdp2_vram_t)(uintptr_t)planes->copy[0].page[s->map[2]],
			.plane_d = (vdp2_vram_t)(uintptr_t)planes->copy[0].page[s->map[3]]
		};

		vdp2_scrn_cell_format_set(&format, &map);

		const fix16_vec2_t one = { .x = FIX16(1.0), .y = FIX16(1.0) };

		vdp2_scrn_reduction_set(_SCREEN[k], (s->reduction == 4) ? VDP2_SCRN_REDUCTION_QUARTER :
		    ((s->reduction == 2) ? VDP2_SCRN_REDUCTION_HALF : VDP2_SCRN_REDUCTION_NONE));
		vdp2_scrn_reduction_xy_set(_SCREEN[k], &one);
		regs->scrctl &= (uint16_t)~(_SCRCTL_SCREEN_MASK << (k * _SCRCTL_SHIFT_NBG1));
		if (s->lines != 0) {
			_lines_register(planes, k, s->lines);
		}
		vdp2_scrn_priority_set(_SCREEN[k], s->priority);
		vdp2_scrn_scroll_x_set(_SCREEN[k], 0);
		vdp2_scrn_scroll_y_set(_SCREEN[k], 0);
		disp |= (uint16_t)((1U << k) | (s->opaque ? (0x0100U << k) : 0));
	}
	vdp2_scrn_display_set((vdp2_scrn_disp_t)disp);
}

const page_plane_copy_t *
page_plane_copy_get(const page_plane_t *planes, page_plane_which_t which)
{
	assert(planes != NULL);

	return &planes->copy[planes->shown ^ ((which == PAGE_PLANE_SPARE) ? (planes->layout.copies - 1) : 0)];
}

void
page_plane_copy_flip(page_plane_t *planes)
{
	assert(planes != NULL);
	assert(!vdp2_sync_busy() || !"page_plane: a flip with a vdp2_sync pending: vdp2_sync_wait first");
	planes->shown ^= (uint8_t)(planes->layout.copies - 1);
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

	_map_check(&planes->layout, (uint32_t)s->plane_size, map);
	for (int i = 0; i < PAGE_PLANE_MAP_PLANES; i++) {
		s->map[i] = map[i];
	}
	_map_registers(planes, k);
}

// Hands out screen k's other line table and names it in the registers with these fields.
static uint32_t *
_lines_next(page_plane_t *planes, int k, vdp2_scrn_ls_type_t fields)
{
	assert((planes->layout.nbg[k].lines != 0) || !"page_plane: a screen with no line table");
	assert(!vdp2_sync_busy() || !"page_plane: a line table asked with a vdp2_sync pending: vdp2_sync_wait first");
	planes->lines_shown[k] ^= 1;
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

uint32_t *
page_plane_columns_get(page_plane_t *planes)
{
	assert(planes != NULL);
	assert((planes->column_stride != 0) || !"page_plane: no screen takes columns");
	assert(!vdp2_sync_busy() || !"page_plane: a column table asked with a vdp2_sync pending: vdp2_sync_wait first");
	planes->columns_shown ^= 1;

	const uint32_t vram = planes->columns_vram[planes->columns_shown];

	for (int k = 0; k < PAGE_PLANE_SCREENS; k++) {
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
