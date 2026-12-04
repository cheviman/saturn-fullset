/**
 *    Name:         main.c
 *    Description:  The VDP1 Gouraud disc (#285): lines, polygons and distorted sprites with a different Gouraud
 *                  shading table entry at each vertex (00H, 1FH, 10H), drawn once into the drawing frame buffer by a
 *                  PTMR write, read back by the CPU and shown a channel at a time along each part's edges, rows and
 *                  columns, so a photo of the console gives every dot's correction there. The controls: the same
 *                  entry at every vertex (10H, which leaves the colour, and 08H/18H/03H, which changes it), where
 *                  any stepping lands on the entry; the summary counts their dots that missed it.
 *    Version:      0.1.1
 *    Created:      04-12-2026
 *    Modified:     04-12-2026
 *    Author:       Sebastian Toyos
 */

#include <janus.h>
#include <stdio.h>
#include <string.h>

#define VERSION			"vdp1_gouraud 0.1.1 (#285)"

// ---------- The screen (vdp1_timing's escapes) ----------
#define STRINGIFY_(x)		#x
#define STRINGIFY(x)		STRINGIFY_(x)
#define AT(row, col)		"\x1b[" STRINGIFY(row) ";" STRINGIFY(col) "H"
#define CLEAR			"\x1b[2J"
#define ROW_AT			"\x1b[%lu;1H"
// 480 fields is 8 s at 60 Hz, long enough to photograph a page.
#define PAGE_FIELDS		480
// A TV hides the screen's outer rows: the pages use rows 2 to 27 of the 28 the 224 lines hold (8-dot font).
#define TITLE_ROW		2
#define FIRST_ROW		3
#define STATUS_ROW		27
// The values a channel row shows: 16 of two hex digits, a space after every four.
#define ROW_VALUES		16
#define GROUP_VALUES		4

// ---------- The VDP1 (ST-013-R3) ----------
// TVMR 0: 16 bits a dot, no rotation, no HDTV, VBE 0 (4.1, p. 36).
#define TVMR_16BPP		0x0000
// FBCR FCM 1, FCT 0, manual erase, erasing at the next field (4.2, p. 38): the frame buffers are never changed,
// so the drawn one stays the drawing screen, the one the CPU reaches (only the drawing screen is accessible,
// Figure 2.1, p. 18). The erase is the displayed buffer's.
#define FBCR_MANUAL_ERASE	0x0002
// PTMR (4.3, p. 45): 00B idle, 01B starts the drawing on the write.
#define PTMR_IDLE		0x0000
#define PTMR_PLOT		0x0001
// EDSR's CEF, bit 1: the draw end command has been fetched (4.6, p. 52).
#define EDSR_CEF		0x0002
// FBCR's FCM and FCT take effect at a field change (4.2, p. 38): two fields after the write, the manual mode
// is in force whichever field the write fell in.
#define SETTLE_FIELDS		2
// The CPU's interrupt mask during the draw: nothing comes in (vdp1_timing's).
#define MASK_ALL		15
// The draw end's wait on the master's FRT at clock / 8 (vdp1_timing's VT_TIMEOUT_TICKS): 0x80000 ticks is about
// 0.15 s, far past the parts here; past it the screen says the draw end timed out.
#define DRAW_TIMEOUT_TICKS	0x80000UL

// The frame buffer at TVM 000: 512 x 256 dots of 16 bits (Table 4.2, p. 37). The CPU clears the rows the parts use.
#define FB_WIDTH		512
#define FB_CLEAR_ROWS		224
#define FB_DOT(x, y)		(((volatile uint16_t *)VDP1_FB(0))[((y) * FB_WIDTH) + (x)])

// The system clipping area over the 320 x 224 screen user_init sets.
#define SCREEN_LAST_X		319
#define SCREEN_LAST_Y		223

// The colour the parts are drawn in: RGB code (MSB 1), 10H in each channel, so a dot's channel is the Gouraud
// entry the walk reached: the original colour plus (table RGB minus 10H), clamped to 00H-1FH (5.3, p. 64,
// Table 5.3 p. 65), and 10H + (e - 10H) = e for every entry e.
#define CHANNEL_BASE		0x10
#define BASE_COLOR		RGB1555(1, CHANNEL_BASE, CHANNEL_BASE, CHANNEL_BASE)
// A Gouraud table entry: R, G and B in 5 bits each, the RGB code's order (Table 5.2, p. 64).
#define GT(r, g, b)		((uint16_t)(((b) << 10) | ((g) << 5) | (r)))
#define CH_R(w)			((w) & 0x1F)
#define CH_G(w)			(((w) >> 5) & 0x1F)
#define CH_B(w)			(((w) >> 10) & 0x1F)
#define MSB			0x8000

// CMDPMOD (6.4, p. 79-82): ECD (bit 7) and SPD (bit 6) set, so no dot of the character is an end or transparent
// code; colour mode 5, RGB (bits 5-3); colour calculation 4, Gouraud shading (bits 2-0, p. 93).
#define PMOD_ECD		0x0080
#define PMOD_SPD		0x0040
#define PMOD_RGB		(5 << 3)
#define PMOD_GOURAUD		0x0004

// VDP1 VRAM past the command tables: the distorted sprites' character and the Gouraud tables (8 bytes each, on an
// 8-byte boundary, Figure 3.2, p. 28).
#define CHAR_OFFSET		0x40000
#define GOURAUD_OFFSET		0x48000
#define GOURAUD_TABLE_BYTES	8
// The character: 16 x 16 dots of RGB code, every one BASE_COLOR.
#define CHAR_SIDE		16

// ---------- The tables ----------
// Lines take A and B ("two points in the case of lines", p. 64); quads A, B, C and D in the vertices' order.
#define T_LINE			0
#define T_QUAD			1
#define T_FLAT			2
#define T_KNOWN			3
#define TABLE_COUNT		4
// T_KNOWN's entry at every vertex and the word it gives every dot.
#define KNOWN_R			0x08
#define KNOWN_G			0x18
#define KNOWN_B			0x03
#define KNOWN_WORD		(MSB | GT(KNOWN_R, KNOWN_G, KNOWN_B))

static const uint16_t _tables[TABLE_COUNT][4] = {
	// R rises 00H to 1FH, G falls 1FH to 00H, B goes 00H to 01H: where it turns says the rounding.
	{ GT(0x00, 0x1F, 0x00), GT(0x1F, 0x00, 0x01), 0, 0 },
	// R left to right, G top to bottom, B 1FH at A, 00H at B and D, 10H at C.
	{ GT(0x00, 0x00, 0x1F), GT(0x1F, 0x00, 0x00), GT(0x1F, 0x1F, 0x10), GT(0x00, 0x1F, 0x00) },
	{ GT(0x10, 0x10, 0x10), GT(0x10, 0x10, 0x10), GT(0x10, 0x10, 0x10), GT(0x10, 0x10, 0x10) },
	{ GT(KNOWN_R, KNOWN_G, KNOWN_B), GT(KNOWN_R, KNOWN_G, KNOWN_B), GT(KNOWN_R, KNOWN_G, KNOWN_B),
	  GT(KNOWN_R, KNOWN_G, KNOWN_B) }
};

// ---------- The parts ----------
#define K_LINE			0
#define K_POLYGON		1
#define K_SPRITE		2

typedef struct part {
	const char *name;
	uint8_t kind;
	uint8_t table;
	// A, B, C, D (a line A and B only)
	int16_t x[4];
	int16_t y[4];
} part_t;

#define P_L16			0
#define P_L64			1
#define P_L64R			2
#define P_LV32			3
#define P_LD32			4
#define P_LK			5
#define P_P16			6
#define P_S16			7
#define P_PK			8
#define P_PF			9
#define P_P32			10
#define PART_COUNT		11

// Every part's box apart from the others', so a box's dots are its part's alone.
static const part_t _parts[PART_COUNT] = {
	{ "L16",  K_LINE,    T_LINE,  { 8, 23 },               { 8, 8 } },
	{ "L64",  K_LINE,    T_LINE,  { 8, 71 },               { 12, 12 } },
	// L64 drawn from its right end: A on the right
	{ "L64R", K_LINE,    T_LINE,  { 71, 8 },               { 16, 16 } },
	{ "LV32", K_LINE,    T_LINE,  { 90, 90 },              { 8, 39 } },
	// 31 across and 15 down: 32 dots, one a column
	{ "LD32", K_LINE,    T_LINE,  { 100, 131 },            { 8, 23 } },
	{ "LK",   K_LINE,    T_KNOWN, { 8, 71 },               { 20, 20 } },
	{ "P16",  K_POLYGON, T_QUAD,  { 150, 165, 165, 150 },  { 8, 8, 23, 23 } },
	{ "S16",  K_SPRITE,  T_QUAD,  { 180, 195, 195, 180 },  { 8, 8, 23, 23 } },
	{ "PK",   K_POLYGON, T_KNOWN, { 210, 225, 225, 210 },  { 8, 8, 23, 23 } },
	{ "PF",   K_POLYGON, T_FLAT,  { 240, 255, 255, 240 },  { 8, 8, 23, 23 } },
	{ "P32",  K_POLYGON, T_QUAD,  { 8, 39, 39, 8 },        { 40, 40, 103, 103 } }
};

// The list: the system clipping, the local coordinates, the parts and the draw end.
#define PREAMBLE_TABLES		2
#define LIST_TABLES		(PREAMBLE_TABLES + PART_COUNT + 1)

static vdp1_cmdt_t _cmdts[LIST_TABLES];
static uint32_t _draw_ticks;
static bool _draw_timed_out;

static void
_part_make(vdp1_cmdt_t *cmdt, const part_t *p)
{
	vdp1_cmdt_draw_mode_t draw_mode = { .raw = PMOD_GOURAUD };

	switch (p->kind) {
	case K_LINE:
		vdp1_cmdt_line_set(cmdt);
		break;
	case K_POLYGON:
		vdp1_cmdt_polygon_set(cmdt);
		break;
	default:
		vdp1_cmdt_distorted_sprite_set(cmdt);
		draw_mode.raw = PMOD_ECD | PMOD_SPD | PMOD_RGB | PMOD_GOURAUD;
		vdp1_cmdt_char_base_set(cmdt, VDP1_VRAM(CHAR_OFFSET));
		vdp1_cmdt_char_size_set(cmdt, CHAR_SIDE, CHAR_SIDE);
		break;
	}
	vdp1_cmdt_draw_mode_set(cmdt, draw_mode);
	if (p->kind != K_SPRITE) {
		vdp1_cmdt_color_set(cmdt, BASE_COLOR);
	}
	cmdt->cmd_xa = p->x[0];
	cmdt->cmd_ya = p->y[0];
	cmdt->cmd_xb = p->x[1];
	cmdt->cmd_yb = p->y[1];
	if (p->kind != K_LINE) {
		cmdt->cmd_xc = p->x[2];
		cmdt->cmd_yc = p->y[2];
		cmdt->cmd_xd = p->x[3];
		cmdt->cmd_yd = p->y[3];
	}
	vdp1_cmdt_gouraud_base_set(cmdt, VDP1_VRAM(GOURAUD_OFFSET + (p->table * GOURAUD_TABLE_BYTES)));
}

static void
_vram_make(void)
{
	(void)memset(_cmdts, 0, sizeof(_cmdts));

	uint32_t n = 0;
	const int16_vec2_t clip = INT16_VEC2_INITIALIZER(SCREEN_LAST_X, SCREEN_LAST_Y);
	const int16_vec2_t local = INT16_VEC2_INITIALIZER(0, 0);

	vdp1_cmdt_system_clip_coord_set(&_cmdts[n]);
	vdp1_cmdt_vtx_system_clip_coord_set(&_cmdts[n], clip);
	n++;
	vdp1_cmdt_local_coord_set(&_cmdts[n]);
	vdp1_cmdt_vtx_local_coord_set(&_cmdts[n], local);
	n++;
	for (uint32_t i = 0; i < PART_COUNT; i++, n++) {
		_part_make(&_cmdts[n], &_parts[i]);
	}
	vdp1_cmdt_end_set(&_cmdts[n]);

	// A word at a time, as vdp1_timing copies its lists.
	volatile uint16_t * const vram = (volatile uint16_t *)VDP1_VRAM(0);
	const uint16_t * const src = (const uint16_t *)_cmdts;

	for (uint32_t i = 0; i < sizeof(_cmdts) / 2; i++) {
		vram[i] = src[i];
	}

	volatile uint16_t * const chr = (volatile uint16_t *)VDP1_VRAM(CHAR_OFFSET);
	volatile uint16_t * const gouraud = (volatile uint16_t *)VDP1_VRAM(GOURAUD_OFFSET);

	for (uint32_t i = 0; i < CHAR_SIDE * CHAR_SIDE; i++) {
		chr[i] = BASE_COLOR.raw;
	}
	for (uint32_t t = 0; t < TABLE_COUNT; t++) {
		for (uint32_t v = 0; v < 4; v++) {
			gouraud[(t * 4) + v] = _tables[t][v];
		}
	}
}

static void
_fields_wait(uint32_t fields)
{
	for (uint32_t i = 0; i < fields; i++) {
		vdp2_tvmd_vblank_in_wait();
		vdp2_tvmd_vblank_out_wait();
	}
}

// The drawing screen cleared by the CPU, the list drawn once, and the wait for CEF on the FRT.
static void
_draw(void)
{
	volatile vdp1_ioregs_t * const vdp1_ioregs = (volatile vdp1_ioregs_t *)VDP1_IOREG_BASE;
	const uint8_t cpu_mask = cpu_intc_mask_get();
	const uint32_t scu_mask = scu_ic_mask_get();

	scu_ic_mask_set(SCU_IC_MASK_ALL);
	cpu_intc_mask_set(MASK_ALL);

	// FBCR right after a V-Blank-OUT, as the manual asks (4.2, p. 38), then the fields it needs to take.
	_fields_wait(1);
	vdp1_ioregs->ptmr = PTMR_IDLE;
	vdp1_ioregs->tvmr = TVMR_16BPP;
	vdp1_ioregs->fbcr = FBCR_MANUAL_ERASE;
	_fields_wait(SETTLE_FIELDS);

	_vram_make();
	for (uint32_t y = 0; y < FB_CLEAR_ROWS; y++) {
		for (uint32_t x = 0; x < FB_WIDTH; x++) {
			FB_DOT(x, y) = 0x0000;
		}
	}

	uint32_t high = 0;
	uint16_t before = 0;

	_draw_timed_out = true;
	cpu_frt_count_set(0);
	vdp1_ioregs->ptmr = PTMR_PLOT;
	for (;;) {
		const uint16_t frc = cpu_frt_count_get();

		if (frc < before) {
			high += 0x10000;
		}
		before = frc;
		_draw_ticks = high | frc;
		if ((vdp1_ioregs->edsr & EDSR_CEF) == EDSR_CEF) {
			_draw_timed_out = false;
			break;
		}
		if (_draw_ticks >= DRAW_TIMEOUT_TICKS) {
			break;
		}
	}
	vdp1_ioregs->ptmr = PTMR_IDLE;

	cpu_intc_mask_set(cpu_mask);
	scu_ic_mask_set(scu_mask);
}

// ---------- Reading back ----------

static int16_t
_min(int16_t a, int16_t b)
{
	return (a < b) ? a : b;
}

static int16_t
_max(int16_t a, int16_t b)
{
	return (a > b) ? a : b;
}

// A part's box: the least and most x and y of its vertices.
static void
_box(const part_t *p, int16_t *x0, int16_t *y0, int16_t *x1, int16_t *y1)
{
	const uint32_t n = (p->kind == K_LINE) ? 2 : 4;

	*x0 = *x1 = p->x[0];
	*y0 = *y1 = p->y[0];
	for (uint32_t v = 1; v < n; v++) {
		*x0 = _min(*x0, p->x[v]);
		*x1 = _max(*x1, p->x[v]);
		*y0 = _min(*y0, p->y[v]);
		*y1 = _max(*y1, p->y[v]);
	}
}

// FNV-1a over the box's words, row by row: the native's run of the disc gives the same sum if every dot agrees.
#define FNV_BASIS		0x811C9DC5UL
#define FNV_PRIME		0x01000193UL

static uint32_t
_box_sum(const part_t *p, uint32_t *drawn, uint32_t *missed, uint16_t expected)
{
	int16_t x0, y0, x1, y1;
	uint32_t h = FNV_BASIS;

	_box(p, &x0, &y0, &x1, &y1);
	*drawn = 0;
	*missed = 0;
	for (int16_t y = y0; y <= y1; y++) {
		for (int16_t x = x0; x <= x1; x++) {
			const uint16_t w = FB_DOT(x, y);

			h = (h ^ (w & 0xFF)) * FNV_PRIME;
			h = (h ^ (w >> 8)) * FNV_PRIME;
			if (w != 0) {
				(*drawn)++;
				if (w != expected) {
					(*missed)++;
				}
			}
		}
	}
	return h;
}

// The dots a walk from (xa, ya) to (xb, yb) meets in that order, one a step along its longer axis. A line's walk
// (scan) takes at each step the first drawn dot across the shorter axis's span, so its single dot a column (or row)
// is found wherever the VDP1 put it; a walk inside a filled quad takes the dot on the straight line, the shorter
// axis's coordinate i * span / steps truncated (exact on a row, a column or a square's diagonal).
#define WALK_MAX		64

static uint32_t
_walk(int16_t xa, int16_t ya, int16_t xb, int16_t yb, bool scan, uint16_t *words)
{
	const int16_t dx = (int16_t)(xb - xa);
	const int16_t dy = (int16_t)(yb - ya);
	const bool across = ((dx < 0) ? -dx : dx) >= ((dy < 0) ? -dy : dy);
	const int16_t steps = across ? ((dx < 0) ? -dx : dx) : ((dy < 0) ? -dy : dy);
	const int16_t s = across ? ((dx < 0) ? -1 : 1) : ((dy < 0) ? -1 : 1);
	const int16_t lo = across ? _min(ya, yb) : _min(xa, xb);
	const int16_t hi = across ? _max(ya, yb) : _max(xa, xb);
	uint32_t n = 0;

	for (int16_t i = 0; (i <= steps) && (n < WALK_MAX); i++) {
		uint16_t w = 0;

		if (!scan) {
			const int16_t minor_a = across ? ya : xa;
			const int16_t minor_d = across ? dy : dx;
			const int16_t j = (int16_t)(minor_a + ((steps == 0) ? 0 : ((i * minor_d) / steps)));

			words[n++] = across ? FB_DOT(xa + (i * s), j) : FB_DOT(j, ya + (i * s));
			continue;
		}
		for (int16_t j = lo; j <= hi; j++) {
			w = across ? FB_DOT(xa + (i * s), j) : FB_DOT(j, ya + (i * s));
			if (w != 0) {
				break;
			}
		}
		words[n++] = w;
	}
	return n;
}

// ---------- The pages ----------

static void
_screen_show(void)
{
	dbgio_flush();
	vdp2_sync();
	vdp2_sync_wait();
}

static uint32_t _row;

static void
_line_print(const char *text)
{
	if (_row < STATUS_ROW) {
		dbgio_printf(ROW_AT "%s", (unsigned long)_row, text);
		_row++;
	}
}

// A walk's three channels, ROW_VALUES values a row, its title above them.
static void
_walk_print(const char *title, int16_t xa, int16_t ya, int16_t xb, int16_t yb, bool scan)
{
	static uint16_t words[WALK_MAX];
	const uint32_t n = _walk(xa, ya, xb, yb, scan, words);
	char text[48];
	uint32_t msb_off = 0;

	for (uint32_t i = 0; i < n; i++) {
		msb_off += ((words[i] & MSB) == 0) ? 1 : 0;
	}
	(void)snprintf(text, sizeof(text), "%s (%d,%d)>(%d,%d) n%lu m%lu", title, (int)xa, (int)ya, (int)xb, (int)yb, (unsigned long)n,
	    (unsigned long)msb_off);
	_line_print(text);

	static const char names[3] = { 'R', 'G', 'B' };

	for (uint32_t c = 0; c < 3; c++) {
		for (uint32_t base = 0; base < n; base += ROW_VALUES) {
			uint32_t at = 0;

			text[at++] = (base == 0) ? names[c] : ' ';
			text[at++] = ' ';
			for (uint32_t i = base; (i < n) && (i < base + ROW_VALUES); i++) {
				const uint16_t w = words[i];
				const uint32_t v = (c == 0) ? CH_R(w) : ((c == 1) ? CH_G(w) : CH_B(w));

				if ((i > base) && (((i - base) % GROUP_VALUES) == 0)) {
					text[at++] = ' ';
				}
				text[at++] = "0123456789ABCDEF"[v >> 4];
				text[at++] = "0123456789ABCDEF"[v & 0xF];
			}
			text[at] = '\0';
			_line_print(text);
		}
	}
}

static void
_title(uint32_t page, uint32_t pages, const char *what)
{
	dbgio_printf(CLEAR AT(TITLE_ROW, 1) "%s p%lu/%lu %s", VERSION, (unsigned long)(page + 1), (unsigned long)pages,
	    what);
	_row = FIRST_ROW;
}

// The summary: each part's box sum, its drawn dots, and for the controls the dots that missed their word; S16 against
// P16 dot for dot.
static void
_page_summary(void)
{
	char text[48];

	if (_draw_timed_out) {
		_line_print("TIMEOUT: draw end (EDSR CEF) not seen");
	} else {
		(void)snprintf(text, sizeof(text), "draw end after %lu FRT ticks", (unsigned long)_draw_ticks);
		_line_print(text);
	}
	_line_print("part  sum      drawn  missed");
	for (uint32_t i = 0; i < PART_COUNT; i++) {
		const part_t * const p = &_parts[i];
		const uint16_t expected = (p->table == T_KNOWN) ? KNOWN_WORD :
		    ((p->table == T_FLAT) ? BASE_COLOR.raw : 0xFFFF);
		uint32_t drawn;
		uint32_t missed;
		const uint32_t h = _box_sum(p, &drawn, &missed, expected);

		if (expected == 0xFFFF) {
			(void)snprintf(text, sizeof(text), "%-5s %08lx %5lu", p->name, (unsigned long)h, (unsigned long)drawn);
		} else {
			(void)snprintf(text, sizeof(text), "%-5s %08lx %5lu %5lu (%04x)", p->name, (unsigned long)h,
			    (unsigned long)drawn, (unsigned long)missed, (unsigned int)expected);
		}
		_line_print(text);
	}

	// S16 and P16 have the same table and box size: the dots that differ.
	const part_t * const s = &_parts[P_S16];
	const part_t * const q = &_parts[P_P16];
	uint32_t differ = 0;

	for (int16_t y = 0; y <= (q->y[2] - q->y[0]); y++) {
		for (int16_t x = 0; x <= (q->x[1] - q->x[0]); x++) {
			differ += (FB_DOT(s->x[0] + x, s->y[0] + y) != FB_DOT(q->x[0] + x, q->y[0] + y)) ? 1 : 0;
		}
	}
	(void)snprintf(text, sizeof(text), "S16 vs P16: %lu dots differ", (unsigned long)differ);
	_line_print(text);
}

// A quad's corners (A, B, C, D words) and its walks: rows top and bottom, columns left and right, and A to C.
static void
_page_quad_edges(const part_t *p)
{
	char text[48];

	(void)snprintf(text, sizeof(text), "%s A%04x B%04x C%04x D%04x", p->name, (unsigned int)FB_DOT(p->x[0], p->y[0]),
	    (unsigned int)FB_DOT(p->x[1], p->y[1]), (unsigned int)FB_DOT(p->x[2], p->y[2]),
	    (unsigned int)FB_DOT(p->x[3], p->y[3]));
	_line_print(text);
	_walk_print("AB", p->x[0], p->y[0], p->x[1], p->y[1], false);
	_walk_print("DC", p->x[3], p->y[3], p->x[2], p->y[2], false);
	_walk_print("AD", p->x[0], p->y[0], p->x[3], p->y[3], false);
	_walk_print("BC", p->x[1], p->y[1], p->x[2], p->y[2], false);
	_walk_print("AC", p->x[0], p->y[0], p->x[2], p->y[2], false);
}

#define PAGES			9

static void
_page(uint32_t page)
{
	const part_t * const p32 = &_parts[P_P32];

	switch (page) {
	case 0:
		_title(page, PAGES, "summary");
		_page_summary();
		break;
	case 1:
		_title(page, PAGES, "lines");
		_walk_print("L16", 8, 8, 23, 8, true);
		_walk_print("LV32", 90, 8, 90, 39, true);
		_walk_print("LD32", 100, 8, 131, 23, true);
		break;
	case 2:
		_title(page, PAGES, "L64");
		_walk_print("L64", 8, 12, 71, 12, true);
		break;
	case 3:
		_title(page, PAGES, "L64R, A right");
		_walk_print("L64R", 71, 16, 8, 16, true);
		break;
	case 4:
		_title(page, PAGES, "P16");
		_page_quad_edges(&_parts[P_P16]);
		break;
	case 5:
		_title(page, PAGES, "S16");
		_page_quad_edges(&_parts[P_S16]);
		break;
	case 6:
		_title(page, PAGES, "P32 rows");
		_walk_print("AB", p32->x[0], p32->y[0], p32->x[1], p32->y[1], false);
		_walk_print("DC", p32->x[3], p32->y[3], p32->x[2], p32->y[2], false);
		_walk_print("mid", p32->x[0], (int16_t)(p32->y[0] + 31), p32->x[1], (int16_t)(p32->y[0] + 31), false);
		break;
	case 7:
		_title(page, PAGES, "P32 left");
		_walk_print("AD", p32->x[0], p32->y[0], p32->x[3], p32->y[3], false);
		break;
	default:
		_title(page, PAGES, "P32 right");
		_walk_print("BC", p32->x[1], p32->y[1], p32->x[2], p32->y[2], false);
		break;
	}
}

// ---------- Entry ----------

void
main(void)
{
	dbgio_init();
	dbgio_dev_default_init(DBGIO_DEV_VDP2_ASYNC);
	dbgio_dev_font_load();

	cpu_frt_init(CPU_FRT_CLOCK_DIV_8);

	dbgio_printf(CLEAR AT(TITLE_ROW, 1) VERSION);
	dbgio_printf(AT(4, 1) "drawing...");
	_screen_show();

	_draw();

	for (uint32_t page = 0; ; page = (page + 1) % PAGES) {
		_page(page);
		dbgio_printf(ROW_AT "complete! page %lu of %lu", (unsigned long)STATUS_ROW, (unsigned long)(page + 1),
		    (unsigned long)PAGES);
		_screen_show();
		vdp2_tvmd_vblank_in_next_wait(PAGE_FIELDS);
	}
}

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224);
	vdp2_scrn_back_color_set(VDP2_VRAM_ADDR(3, 0x01FFFE), RGB1555(1, 0, 0, 0));
	vdp2_tvmd_display_set();
}
