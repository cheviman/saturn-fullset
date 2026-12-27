/*
 *    Name:         main.c
 *    Description:  What the VDP1 draws and does, five pages of 8 s. Every list is started by a PTMR write and its
 *                  frame buffer read back by the CPU before any change.
 *                  1. A picture (cheviman/saturn-chevoz#168): one LINE a cell, from the cell's centre 0x400, 0x7F0,
 *                     0x800, 0x810, 0xFFF and 0x1000 dots away in eight directions, each clipped to its cell by the
 *                     user clipping. Every vertex and the local coordinates are within 13 bits: the local is half the
 *                     line past the centre, the two vertices half before and after it. 2. Its cells' dot counts.
 *                  3. Slanted lines (#175): the row of each column's dot (the column of each row's for the steep
 *                     ones), and a slanted polygon's first and last dot of each row. A level line and a 45 degree one
 *                     are the controls; LD32 (31 across, 15 down) is the line whose box sum the console gave
 *                     (saturn-chevoz#108), which the nearest row gives.
 *                  4. ENDR (#234): twelve 64 x 64 polygons, ENDR written when COPR reaches the sixth; COPR, EDSR, the
 *                     SCU's sprite end bit and the dots left, against the same list run whole (the control); and a
 *                     PTMR start right after ENDR.
 *                  5. An invalid command, and a polygon that links to itself (#227): EDSR and COPR over fields, after a
 *                     second PTMR write and after a frame change; a list that ends is the control. Run last: the
 *                     self-linked polygon may not end until ENDR.
 *    Version:      0.1.0
 *    Created:      26-12-2026
 *    Modified:     26-12-2026
 *    Author:       Sebastian Toyos
 */

#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include <janus.h>

#define VERSION			"VDP1 DRAW 0.1.0"
#define PAGE_FIELDS		480
#define PAGES			5

// VDP1's registers (ST-013-R3 Table 4.1): TVMR, FBCR, PTMR, ENDR, EDSR, COPR.
#define VDP1_REG(o)		MEMORY_READ(16, VDP1_IOREG_BASE + (o))
#define VDP1_REG_SET(o, v)	MEMORY_WRITE(16, VDP1_IOREG_BASE + (o), (v))
#define R_TVMR			0x00
#define R_FBCR			0x02
#define R_PTMR			0x04
#define R_ENDR			0x0C
#define R_EDSR			0x10
#define R_COPR			0x14
#define FBCR_MANUAL_ERASE	0x0002
#define FBCR_MANUAL_CHANGE	0x0003
#define EDSR_CEF		0x0002

#define WIDTH			320
#define HEIGHT			224
#define COLOR			0xFFFF		// an RGB word, every dot
#define CMD_INVALID		0x000C		// a command code that names none (Table 5.1: CH)

#define TABLES			64

static vdp1_cmdt_t _cmdts[TABLES];
static uint32_t _n;

// ---------- Lists ----------

static void
_list_begin(void)
{
	const int16_vec2_t clip = INT16_VEC2_INITIALIZER(WIDTH - 1, HEIGHT - 1);
	const int16_vec2_t local = INT16_VEC2_INITIALIZER(0, 0);

	(void)memset(_cmdts, 0, sizeof(_cmdts));
	_n = 0;
	vdp1_cmdt_system_clip_coord_set(&_cmdts[_n]);
	vdp1_cmdt_vtx_system_clip_coord_set(&_cmdts[_n], clip);
	_n++;
	vdp1_cmdt_local_coord_set(&_cmdts[_n]);
	vdp1_cmdt_vtx_local_coord_set(&_cmdts[_n], local);
	_n++;
}

static vdp1_cmdt_t *
_polygon(int16_t x, int16_t y, int16_t side)
{
	const int16_vec2_t p[4] = {
		INT16_VEC2_INITIALIZER(x, y), INT16_VEC2_INITIALIZER(x + side - 1, y),
		INT16_VEC2_INITIALIZER(x + side - 1, y + side - 1), INT16_VEC2_INITIALIZER(x, y + side - 1)
	};
	vdp1_cmdt_t * const c = &_cmdts[_n++];
	const vdp1_cmdt_draw_mode_t mode = { .raw = 0 };

	vdp1_cmdt_polygon_set(c);
	vdp1_cmdt_draw_mode_set(c, mode);
	vdp1_cmdt_color_set(c, (rgb1555_t){ .raw = COLOR });
	vdp1_cmdt_vtx_set(c, p);
	return c;
}

static void
_line(int16_t xa, int16_t ya, int16_t xb, int16_t yb, uint16_t pmod)
{
	const int16_vec2_t p[4] = {
		INT16_VEC2_INITIALIZER(xa, ya), INT16_VEC2_INITIALIZER(xb, yb),
		INT16_VEC2_INITIALIZER(0, 0), INT16_VEC2_INITIALIZER(0, 0)
	};
	vdp1_cmdt_t * const c = &_cmdts[_n++];
	const vdp1_cmdt_draw_mode_t mode = { .raw = pmod };

	vdp1_cmdt_line_set(c);
	vdp1_cmdt_draw_mode_set(c, mode);
	vdp1_cmdt_color_set(c, (rgb1555_t){ .raw = COLOR });
	vdp1_cmdt_vtx_set(c, p);
}

static void
_list_end(void)
{
	vdp1_cmdt_end_set(&_cmdts[_n++]);
}

static void
_list_copy(void)
{
	volatile uint16_t * const vram = (volatile uint16_t *)VDP1_VRAM(0);
	const uint16_t * const src = (const uint16_t *)_cmdts;

	for (uint32_t i = 0; i < ((_n * sizeof(vdp1_cmdt_t)) / 2); i++) {
		vram[i] = src[i];
	}
}

// ---------- The frame buffer and the run ----------

static inline volatile uint16_t *
_fb(uint32_t x, uint32_t y)
{
	return (volatile uint16_t *)VDP1_FB((y * 1024) + (x * 2));
}

static void
_fb_clear(void)
{
	for (uint32_t y = 0; y < HEIGHT; y++) {
		for (uint32_t x = 0; x < WIDTH; x++) {
			*_fb(x, y) = 0;
		}
	}
}

static uint32_t
_fb_dots(uint32_t x0, uint32_t y0, uint32_t w, uint32_t h)
{
	uint32_t dots = 0;

	for (uint32_t y = y0; y < (y0 + h); y++) {
		for (uint32_t x = x0; x < (x0 + w); x++) {
			dots += (*_fb(x, y) != 0) ? 1 : 0;
		}
	}
	return dots;
}

static void
_fields(uint32_t n)
{
	for (uint32_t i = 0; i < n; i++) {
		vdp2_tvmd_vblank_in_wait();
		vdp2_tvmd_vblank_out_wait();
	}
}

// Draws the list and waits for its draw end: false if it didn't come.
static bool
_draw(void)
{
	_list_copy();
	VDP1_REG_SET(R_PTMR, 1);
	for (uint32_t i = 0; i < 2000000; i++) {
		if ((i > 16) && ((VDP1_REG(R_EDSR) & EDSR_CEF) != 0)) {
			VDP1_REG_SET(R_PTMR, 0);
			return true;
		}
	}
	VDP1_REG_SET(R_PTMR, 0);
	return false;
}

// ---------- Page 1 and 2: long lines (#168) ----------

#define DIRS			8
#define DISTS			6
#define CELL			32
#define CELL_X0			40
#define CELL_Y0			24

static const int8_t _dir[DIRS][2] = {
	{1, 0}, {-1, 0}, {0, 1}, {0, -1}, {1, 1}, {-1, 1}, {1, -1}, {-1, -1}
};
static const char * const _dir_names[DIRS] = {"+x", "-x", "+y", "-y", "SE", "SW", "NE", "NW"};
static const int16_t _dists[DISTS] = {0x400, 0x7F0, 0x800, 0x810, 0xFFF, 0x1000};

static uint16_t _long_dots[DISTS][DIRS];
static bool _long_ended;

static void
_long_run(void)
{
	_fb_clear();
	_list_begin();
	for (uint32_t r = 0; r < DISTS; r++) {
		for (uint32_t c = 0; c < DIRS; c++) {
			const int16_t x = CELL_X0 + (c * CELL);
			const int16_t y = CELL_Y0 + (r * CELL);
			const int16_vec2_t ul = INT16_VEC2_INITIALIZER(x + 1, y + 1);
			const int16_vec2_t lr = INT16_VEC2_INITIALIZER(x + CELL - 2, y + CELL - 2);
			const int16_t half = _dists[r] / 2;
			const int16_t rest = _dists[r] - half;
			const int16_vec2_t local = INT16_VEC2_INITIALIZER(x + (CELL / 2) + (_dir[c][0] * half),
			    y + (CELL / 2) + (_dir[c][1] * half));

			vdp1_cmdt_user_clip_coord_set(&_cmdts[_n]);
			vdp1_cmdt_vtx_user_clip_coord_set(&_cmdts[_n], ul, lr);
			_n++;
			vdp1_cmdt_local_coord_set(&_cmdts[_n]);
			vdp1_cmdt_vtx_local_coord_set(&_cmdts[_n], local);
			_n++;
			// CMDPMOD 0400H: user clipping, drawn inside.
			_line(-_dir[c][0] * half, -_dir[c][1] * half, _dir[c][0] * rest, _dir[c][1] * rest, 0x0400);
		}
		// A list of 8 cells at a time: 2 + 24 + 1 tables.
		_list_end();
		_long_ended = _draw() && ((r == 0) || _long_ended);
		_list_begin();
	}
	for (uint32_t r = 0; r < DISTS; r++) {
		for (uint32_t c = 0; c < DIRS; c++) {
			_long_dots[r][c] = _fb_dots(CELL_X0 + (c * CELL), CELL_Y0 + (r * CELL), CELL, CELL);
		}
	}
}

// ---------- Page 3: slanted lines (#175) ----------

typedef struct {
	int8_t dx;
	int8_t dy;
} slope_t;

static const slope_t _slopes[] = {
	{31, 0}, {31, 31}, {31, 15}, {-31, 15}, {31, -15}, {-31, -15}, {15, 31}, {15, -31}, {-15, 31}, {-15, -31},
	{30, 15}, {-30, 15}, {15, 30}, {31, 7}, {31, 1}
};

#define SLOPES			15
#define SLOPE_LD32		2
#define BOX			48
#define POLY_ROWS		40

static char _slope_rows[SLOPES][33];
static uint8_t _poly[POLY_ROWS][2];
static uint32_t _ld32_nearest;		// LD32's columns at the nearest row, of 32
static bool _slopes_ok;

static const char _digits[] = "0123456789ABCDEFGHIJKLMNOPQRSTUV";

static void
_slopes_run(void)
{
	_slopes_ok = true;
	for (uint32_t k = 0; k < SLOPES; k++) {
		const int16_t dx = _slopes[k].dx;
		const int16_t dy = _slopes[k].dy;
		const int16_t xa = (dx < 0) ? (8 - dx) : 8;
		const int16_t ya = (dy < 0) ? (8 - dy) : 8;
		const bool steep = ((dy < 0) ? -dy : dy) > ((dx < 0) ? -dx : dx);
		const uint32_t length = (steep ? ((dy < 0) ? -dy : dy) : ((dx < 0) ? -dx : dx)) + 1;

		_fb_clear();
		_list_begin();
		_line(xa, ya, xa + dx, ya + dy, 0);
		_list_end();
		_slopes_ok = _draw() && _slopes_ok;
		// Along the major axis from 8 up: the minor axis' dot, from 8 too; '.' none, '*' two or more.
		for (uint32_t i = 0; i < 32; i++) {
			char at = '.';

			for (uint32_t j = 0; j < 32; j++) {
				const uint32_t x = steep ? (8 + j) : (8 + i);
				const uint32_t y = steep ? (8 + i) : (8 + j);

				if (*_fb(x, y) != 0) {
					at = (at == '.') ? _digits[j] : '*';
				}
			}
			_slope_rows[k][i] = (i < length) ? at : ' ';
		}
		_slope_rows[k][32] = '\0';
		if (k == SLOPE_LD32) {
			_ld32_nearest = 0;
			for (uint32_t i = 0; i < 32; i++) {
				_ld32_nearest += (_slope_rows[k][i] == _digits[((15 * i) + 15) / 31]) ? 1 : 0;
			}
		}
	}

	_fb_clear();
	_list_begin();
	{
		const int16_vec2_t p[4] = {
			INT16_VEC2_INITIALIZER(8, 8), INT16_VEC2_INITIALIZER(39, 15),
			INT16_VEC2_INITIALIZER(47, 47), INT16_VEC2_INITIALIZER(16, 40)
		};
		vdp1_cmdt_t * const c = _polygon(8, 8, 2);

		vdp1_cmdt_vtx_set(c, p);
	}
	_list_end();
	_slopes_ok = _draw() && _slopes_ok;
	for (uint32_t y = 0; y < POLY_ROWS; y++) {
		_poly[y][0] = 0xFF;
		_poly[y][1] = 0xFF;
		for (uint32_t x = 0; x < BOX; x++) {
			if (*_fb(8 + x, 8 + y) != 0) {
				if (_poly[y][0] == 0xFF) {
					_poly[y][0] = x;
				}
				_poly[y][1] = x;
			}
		}
	}
}

// ---------- Page 4: ENDR (#234) ----------

#define POLYS			12
#define POLY_DOTS		(64 * 64)
// The sixth polygon's table: two tables of preamble before it (COPR is a table's address over 8, 4.8).
#define STOP_COPR		((2 + 5) * 4)

enum { E_WHOLE, E_ZERO, E_ONES, E_AGAIN, E_CASES };

static const char * const _endr_names[E_CASES] = {"no ENDR", "ENDR 0000", "ENDR FFFF", "ENDR, PTMR"};

typedef struct {
	uint16_t copr_at;	// COPR read right before the write
	uint16_t copr;		// after two fields
	uint16_t edsr_now;	// right after the write
	uint16_t edsr;		// after two fields
	uint16_t sprite_end;	// IST's bit, masked
	uint16_t ticks;		// FRT phi/8 from PTMR to the write
	uint32_t dots;
} endr_t;

static endr_t _endr[E_CASES];

static void
_endr_run(uint32_t k)
{
	endr_t * const e = &_endr[k];

	_fb_clear();
	_list_begin();
	for (uint32_t i = 0; i < POLYS; i++) {
		(void)_polygon((i % 4) * 64, (i / 4) * 64, 64);
	}
	_list_end();
	_list_copy();
	_fields(1);
	MEMORY_WRITE(32, SCU(IST), ~(uint32_t)SCU_IC_IST_SPRITE_END);
	cpu_frt_count_set(0);
	VDP1_REG_SET(R_PTMR, 1);
	e->copr_at = 0;
	e->ticks = 0;
	e->edsr_now = 0;
	if (k != E_WHOLE) {
		uint16_t copr = 0;

		for (uint32_t i = 0; i < 1000000; i++) {
			copr = VDP1_REG(R_COPR);
			if ((i > 16) && (copr >= STOP_COPR)) {
				break;
			}
		}
		VDP1_REG_SET(R_ENDR, (k == E_ONES) ? 0xFFFF : 0x0000);
		e->ticks = cpu_frt_count_get();
		e->edsr_now = VDP1_REG(R_EDSR);
		e->copr_at = copr;
		if (k == E_AGAIN) {
			VDP1_REG_SET(R_PTMR, 1);
		}
	}
	_fields(3);
	VDP1_REG_SET(R_PTMR, 0);
	e->copr = VDP1_REG(R_COPR);
	e->edsr = VDP1_REG(R_EDSR);
	e->sprite_end = ((MEMORY_READ(32, SCU(IST)) & SCU_IC_IST_SPRITE_END) != 0) ? 1 : 0;
	e->dots = _fb_dots(0, 0, 256, 192);
}

// ---------- Page 5: no draw end (#227) ----------

enum { N_CONTROL, N_INVALID, N_SELF, N_CASES };

static const char * const _no_end_names[N_CASES] = {"ends (control)", "invalid cmd", "self-link poly"};

#define SEEN			6

static const char * const _seen_names[SEEN] = {"at once", "1 field", "4 fields", "PTMR again", "after change", "ENDR"};

typedef struct {
	uint16_t edsr[SEEN];
	uint16_t copr[SEEN];
	uint32_t dots;
} no_end_t;

static no_end_t _no_end[N_CASES];

static void
_seen(no_end_t *s, uint32_t i)
{
	s->edsr[i] = VDP1_REG(R_EDSR);
	s->copr[i] = VDP1_REG(R_COPR);
}

static void
_no_end_run(uint32_t k)
{
	no_end_t * const s = &_no_end[k];

	_fb_clear();
	_list_begin();
	if (k == N_INVALID) {
		_cmdts[_n++].cmd_ctrl = CMD_INVALID;
		_list_end();
	} else if (k == N_SELF) {
		vdp1_cmdt_t * const c = _polygon(8, 8, 16);

		vdp1_cmdt_link_type_set(c, VDP1_CMDT_LINK_TYPE_JUMP_ASSIGN);
		vdp1_cmdt_link_set(c, _n - 1);
	} else {
		(void)_polygon(8, 8, 16);
		_list_end();
	}
	_list_copy();
	_fields(1);
	VDP1_REG_SET(R_PTMR, 1);
	_seen(s, 0);
	_fields(1);
	_seen(s, 1);
	_fields(3);
	_seen(s, 2);
	s->dots = _fb_dots(0, 0, 64, 64);
	VDP1_REG_SET(R_PTMR, 0);
	VDP1_REG_SET(R_PTMR, 1);
	_seen(s, 3);
	VDP1_REG_SET(R_FBCR, FBCR_MANUAL_CHANGE);
	_fields(3);
	_seen(s, 4);
	VDP1_REG_SET(R_PTMR, 0);
	VDP1_REG_SET(R_ENDR, 0);
	_fields(2);
	_seen(s, 5);
}

// ---------- The pages ----------

static void
_show(void)
{
	dbgio_flush();
	vdp2_sync();
	vdp2_sync_wait();
}

static void
_priority(uint8_t priority)
{
	for (uint32_t i = 0; i < 8; i++) {
		vdp2_sprite_priority_set(i, priority);
	}
}

static void
_page(uint32_t page)
{
	dbgio_printf("\x1b[2J\x1b[1;1H" VERSION "  %lu/%d", (unsigned long)(page + 1), PAGES);
	_priority((page == 0) ? 7 : 0);
	switch (page) {
	case 0:
		dbgio_printf("\x1b[2;6H");
		for (uint32_t c = 0; c < DIRS; c++) {
			dbgio_printf(" %-3s", _dir_names[c]);
		}
		for (uint32_t r = 0; r < DISTS; r++) {
			dbgio_printf("\x1b[%lu;1H%X", (unsigned long)(5 + (r * 4)), _dists[r]);
		}
		break;
	case 1:
		dbgio_printf("\x1b[3;1Hdots left in each cell");
		dbgio_printf("\x1b[4;6H");
		for (uint32_t c = 0; c < DIRS; c++) {
			dbgio_printf("%4s", _dir_names[c]);
		}
		for (uint32_t r = 0; r < DISTS; r++) {
			dbgio_printf("\x1b[%lu;1H%4X ", (unsigned long)(5 + r), _dists[r]);
			for (uint32_t c = 0; c < DIRS; c++) {
				dbgio_printf("%4u", _long_dots[r][c]);
			}
		}
		dbgio_printf("\x1b[12;1Hdraw ends: %s", _long_ended ? "all" : "NOT ALL");
		break;
	case 2:
		dbgio_printf("\x1b[2;1Hdx,dy: minor dot at major 0..31");
		for (uint32_t k = 0; k < SLOPES; k++) {
			dbgio_printf("\x1b[%lu;1H%3d,%3d%c%s", (unsigned long)(3 + k), _slopes[k].dx, _slopes[k].dy,
			    (k < 2) ? '*' : ' ', _slope_rows[k]);
		}
		dbgio_printf("\x1b[18;1H* control. LD32 (31,15) nearest %lu/32", (unsigned long)_ld32_nearest);
		dbgio_printf("\x1b[19;1Hpolygon rows: first,last as 0-9A-V+32");
		for (uint32_t r = 0; r < 4; r++) {
			dbgio_printf("\x1b[%lu;1H", (unsigned long)(20 + r));
			for (uint32_t i = 0; i < 10; i++) {
				const uint8_t * const p = _poly[(r * 10) + i];

				for (uint32_t j = 0; j < 2; j++) {
					const uint8_t v = p[j];

					// 32 and more as lower case.
					dbgio_printf("%c", (v == 0xFF) ? '.' : ((v < 32) ? _digits[v] : ('a' + (v - 32))));
				}
				dbgio_printf(" ");
			}
		}
		break;
	case 3:
		dbgio_printf("\x1b[2;1H12 polygons 64x64, ENDR at COPR %04X", STOP_COPR);
		dbgio_printf("\x1b[3;1Hcase       at   COPR EDSR->EDSR int");
		for (uint32_t k = 0; k < E_CASES; k++) {
			const endr_t * const e = &_endr[k];

			dbgio_printf("\x1b[%lu;1H%-10s %04X %04X %04X %04X  %u", (unsigned long)(4 + (k * 2)), _endr_names[k],
			    e->copr_at, e->copr, e->edsr_now, e->edsr, e->sprite_end);
			dbgio_printf("\x1b[%lu;1H  dots %lu (%lu whole + %lu)  t %u", (unsigned long)(5 + (k * 2)),
			    (unsigned long)e->dots, (unsigned long)(e->dots / POLY_DOTS), (unsigned long)(e->dots % POLY_DOTS),
			    e->ticks);
		}
		break;
	default:
		dbgio_printf("\x1b[2;1HEDSR/COPR");
		for (uint32_t k = 0; k < N_CASES; k++) {
			dbgio_printf("\x1b[%lu;1H%s, %lu dots", (unsigned long)(3 + (k * 7)), _no_end_names[k],
			    (unsigned long)_no_end[k].dots);
			for (uint32_t i = 0; i < SEEN; i++) {
				dbgio_printf("\x1b[%lu;2H%-12s %04X %04X", (unsigned long)(4 + (k * 7) + i), _seen_names[i],
				    _no_end[k].edsr[i], _no_end[k].copr[i]);
			}
		}
		break;
	}
}

static bool
_control_ok(void)
{
	// The level and 45 degree lines at their rows, the whole list's dots and its draw end, and the list that ends.
	bool ok = _slopes_ok && (_endr[E_WHOLE].dots == (POLYS * POLY_DOTS)) && ((_endr[E_WHOLE].edsr & EDSR_CEF) != 0) &&
	    ((_no_end[N_CONTROL].edsr[2] & EDSR_CEF) != 0) && (_no_end[N_CONTROL].dots == 256);

	for (uint32_t i = 0; i < 32; i++) {
		ok = ok && (_slope_rows[0][i] == '0') && (_slope_rows[1][i] == _digits[i]);
	}
	return ok;
}

static void
_report(void)
{
	for (uint32_t r = 0; r < DISTS; r++) {
		(void)printf("draw long %X", _dists[r]);
		for (uint32_t c = 0; c < DIRS; c++) {
			(void)printf(" %u", _long_dots[r][c]);
		}
		(void)printf("\n");
	}
	for (uint32_t k = 0; k < SLOPES; k++) {
		(void)printf("draw line %d %d %s\n", _slopes[k].dx, _slopes[k].dy, _slope_rows[k]);
	}
	(void)printf("draw ld32 nearest %lu\n", (unsigned long)_ld32_nearest);
	(void)printf("draw poly");
	for (uint32_t y = 0; y < POLY_ROWS; y++) {
		(void)printf(" %u-%u", _poly[y][0], _poly[y][1]);
	}
	(void)printf("\n");
	for (uint32_t k = 0; k < E_CASES; k++) {
		const endr_t * const e = &_endr[k];

		(void)printf("draw endr %s: at %04X copr %04X edsr %04X %04X int %u dots %lu ticks %u\n", _endr_names[k],
		    e->copr_at, e->copr, e->edsr_now, e->edsr, e->sprite_end, (unsigned long)e->dots, e->ticks);
	}
	for (uint32_t k = 0; k < N_CASES; k++) {
		(void)printf("draw noend %s: dots %lu", _no_end_names[k], (unsigned long)_no_end[k].dots);
		for (uint32_t i = 0; i < SEEN; i++) {
			(void)printf(" %04X/%04X", _no_end[k].edsr[i], _no_end[k].copr[i]);
		}
		(void)printf("\n");
	}
	(void)printf("draw done control %s\n", _control_ok() ? "OK" : "FAIL");
}

int
main(void)
{
	dbgio_init();
	dbgio_dev_default_init(DBGIO_DEV_VDP2_ASYNC);
	dbgio_dev_font_load();
	cpu_frt_init(CPU_FRT_CLOCK_DIV_8);
	_priority(0);
	dbgio_printf("\x1b[1;1H" VERSION "  running");
	_show();

	const uint8_t cpu_mask = cpu_intc_mask_get();
	const uint32_t scu_mask = scu_ic_mask_get();

	scu_ic_mask_set(SCU_IC_MASK_ALL);
	cpu_intc_mask_set(15);
	// Manual mode: the frame buffers change only when asked (FBCR right after a V-Blank-OUT, 4.2).
	_fields(1);
	VDP1_REG_SET(R_PTMR, 0);
	VDP1_REG_SET(R_TVMR, 0);
	VDP1_REG_SET(R_FBCR, FBCR_MANUAL_ERASE);
	_fields(2);

	_slopes_run();
	for (uint32_t k = 0; k < E_CASES; k++) {
		_endr_run(k);
	}
	for (uint32_t k = 0; k < N_CASES; k++) {
		_no_end_run(k);
	}
	// The picture last, then one change to show it: nothing erases it after.
	_long_run();
	_fields(1);
	VDP1_REG_SET(R_FBCR, FBCR_MANUAL_CHANGE);
	_fields(2);

	scu_ic_mask_set(scu_mask);
	cpu_intc_mask_set(cpu_mask);

	_report();

	for (;;) {
		for (uint32_t page = 0; page < PAGES; page++) {
			_page(page);
			_show();
			vdp2_tvmd_vblank_in_next_wait(PAGE_FIELDS);
		}
	}
}

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224);
	vdp2_scrn_back_color_set(VDP2_VRAM_ADDR(3, 0x01FFFE), RGB1555(1, 0, 0, 0));
	vdp2_tvmd_display_set();
}
