/**
 *    Name:         main.c
 *    Description:  The console probe of #419: what the VDP1 does with a vertex outside -1024..1023, whose bits 15-11
 *                  aren't the copies of bit 10 that ST-013-R3 6.7, p. 105 asks for. A grid of small squares drawn as
 *                  polylines (A upper left, B upper right, C lower right, D lower left), each in its own cell with
 *                  the cell as user clip. Row 0 and column "ctl" are the controls, every vertex in range. In the
 *                  other rows one corner (column A, B, C or D) gets the row's value added to its X or Y as 16 bits.
 *                  If the VDP1 takes 11 bits, every cell looks like its control: +0400 then sends the corner 1024
 *                  dots left. If it takes more bits, the corner's two edges run out of the cell (+0800 to the right
 *                  with 13+ bits, to the left with 12); +1000, +2000 and +8000 tell 12, 13, 14-15 and 16 bits apart
 *                  the same way. An empty cell is a command dropped. Polylines, not polygons: a corner 32768 dots
 *                  away costs a line of that many dots, a polygon its square, which could hold the list past
 *                  the frame. The frame counter in the corner stops if the VDP1 never ends the list. It draws; it
 *                  checks nothing: the console is the reference.
 *    Version:      0.1.0
 *    Created:      04-12-2026
 *    Modified:     04-12-2026
 *    Author:       Sebastian Toyos
 */

#include <janus.h>

#include <stdint.h>
#include <stdio.h>

// The disc's name on the screen, the value a photo is matched with (the SAROO folder starts with it).
#define DISC_ID			"419a"

// The screen: 320x224 (VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224).
#define SCREEN_WIDTH		320
#define SCREEN_HEIGHT		224

// The back screen: dark blue, so white and green lines stand out.
#define BACK_COLOR		RGB1555(1, 0, 0, 8)
// The back screen's word, at the end of VRAM-B1.
#define BACK_VRAM		VDP2_VRAM_ADDR(3, 0x01FFFE)

// The controls are green, the probes white.
#define COLOR_CONTROL		RGB1555(1, 0, 31, 0)
#define COLOR_PROBE		RGB1555(1, 31, 31, 31)

// The cells: 5 columns (control, then corners A to D) 48 dots wide from GRID_X, 8 rows 24 dots high from GRID_Y.
// Their sides fall on the 8-dot text grid, so each row's label sits beside it.
#define GRID_X			72
#define GRID_Y			32
#define CELL_WIDTH		48
#define CELL_HEIGHT		24
#define COLUMN_COUNT		5
#define COLUMN_CONTROL		0

// The square inside its cell: from (SQUARE_X, SQUARE_Y) to (SQUARE_X + SQUARE_SIZE, SQUARE_Y + SQUARE_SIZE), in
// the cell's middle.
#define SQUARE_X		18
#define SQUARE_Y		6
#define SQUARE_SIZE		12

// The top of the vertex range ST-013-R3 6.7, p. 105 gives (11 bits, -1024..1023): every control vertex is under it.
#define VERTEX_MAX		1023

// The user clip mode in CMDPMOD bits 10-9 (Clip = 1, Cmod = 0): draw inside the user clip rectangle
// (ST-013-R3, CMDPMOD, p. 84).
#define USER_CLIP_INSIDE	2

// The sprite layer's priority, above the back screen.
#define SPRITE_PRIORITY		6

// The text: the labels' column, the header's row (the one above the grid, 1-based for the escape), and the
// first row of labels (the middle of the first cell row).
#define TEXT_LABEL_COL		1
#define TEXT_HEADER_ROW		(GRID_Y / 8)
#define TEXT_FIRST_ROW		((GRID_Y / 8) + 2)
#define TEXT_ROW_STEP		(CELL_HEIGHT / 8)

// One row: the value added to one corner, on X or on Y, and its label.
typedef struct {
	uint16_t delta;
	bool on_y;
	const char *label;
} probe_row_t;

// Row 0 is the control. 0x0400 sets bit 10 with bits 15-11 clear; 0xF800 (-0x0800) sets bits 15-11 with bit 10
// clear; 0x0800, 0x1000, 0x2000 and 0x8000 set one bit above 10 each, which tells 12, 13, 14 and 16 bits apart.
static const probe_row_t _rows[] = {
	{ 0x0000, false, "control" },
	{ 0x0400, false, "X+0400" },
	{ 0x0800, false, "X+0800" },
	{ 0xF800, false, "X-0800" },
	{ 0x1000, false, "X+1000" },
	{ 0x2000, false, "X+2000" },
	{ 0x8000, false, "X+8000" },
	{ 0x0800, true,  "Y+0800" }
};

#define ROW_COUNT		(sizeof(_rows) / sizeof(_rows[0]))

// The command list: the preamble's system clip, user clip and local coordinates, then a user clip and a polyline
// per cell, then the end.
#define CMDT_SYSTEM_CLIP	0
#define CMDT_CELLS		3
#define CMDT_PER_CELL		2
#define CMDT_END		(CMDT_CELLS + (CMDT_PER_CELL * ROW_COUNT * COLUMN_COUNT))
#define CMDT_COUNT		(CMDT_END + 1)

static vdp1_cmdt_t _cmdts[CMDT_COUNT];

static_assert((GRID_Y + (ROW_COUNT * CELL_HEIGHT)) <= SCREEN_HEIGHT);
static_assert((GRID_X + (COLUMN_COUNT * CELL_WIDTH)) <= SCREEN_WIDTH);
static_assert((GRID_X + (COLUMN_COUNT * CELL_WIDTH)) <= VERTEX_MAX);

static void
_cell_set(vdp1_cmdt_t *clip, vdp1_cmdt_t *line, uint32_t row, uint32_t column)
{
	const int16_t x = (int16_t)(GRID_X + (column * CELL_WIDTH));
	const int16_t y = (int16_t)(GRID_Y + (row * CELL_HEIGHT));

	vdp1_cmdt_user_clip_coord_set(clip);
	vdp1_cmdt_vtx_user_clip_coord_set(clip, (int16_vec2_t)INT16_VEC2_INITIALIZER(x, y),
	    (int16_vec2_t)INT16_VEC2_INITIALIZER(x + CELL_WIDTH - 1, y + CELL_HEIGHT - 1));

	int16_vec2_t v[4] = {
		INT16_VEC2_INITIALIZER(x + SQUARE_X, y + SQUARE_Y),
		INT16_VEC2_INITIALIZER(x + SQUARE_X + SQUARE_SIZE, y + SQUARE_Y),
		INT16_VEC2_INITIALIZER(x + SQUARE_X + SQUARE_SIZE, y + SQUARE_Y + SQUARE_SIZE),
		INT16_VEC2_INITIALIZER(x + SQUARE_X, y + SQUARE_Y + SQUARE_SIZE)
	};

	const bool control = (row == 0) || (column == COLUMN_CONTROL);

	if (!control) {
		// Column 1 moves A, 2 B, 3 C, 4 D: the delta wraps in 16 bits, as the word the VDP1 reads.
		int16_vec2_t * const corner = &v[column - 1];
		const probe_row_t * const r = &_rows[row];

		if (r->on_y) {
			corner->y = (int16_t)(uint16_t)((uint16_t)corner->y + r->delta);
		} else {
			corner->x = (int16_t)(uint16_t)((uint16_t)corner->x + r->delta);
		}
	}

	const vdp1_cmdt_draw_mode_t draw_mode = {
		.user_clipping_mode = USER_CLIP_INSIDE,
		.cc_mode = VDP1_CMDT_CC_REPLACE
	};

	vdp1_cmdt_polyline_set(line);
	vdp1_cmdt_draw_mode_set(line, draw_mode);
	vdp1_cmdt_color_set(line, control ? COLOR_CONTROL : COLOR_PROBE);
	vdp1_cmdt_vtx_set(line, v);
}

static void
_list_set(void)
{
	vdp1_env_t env;

	vdp1_env_default_init(&env);
	env.color_mode = VDP1_ENV_COLOR_MODE_RGB_PALETTE;
	vdp1_env_set(&env);
	vdp2_sprite_priority_set(0, SPRITE_PRIORITY);

	const vdp1_env_coords_t coords = {
		.system_clip = INT16_VEC2_INITIALIZER(SCREEN_WIDTH - 1, SCREEN_HEIGHT - 1),
		.user_clip_ul = INT16_VEC2_INITIALIZER(0, 0),
		.user_clip_lr = INT16_VEC2_INITIALIZER(SCREEN_WIDTH - 1, SCREEN_HEIGHT - 1),
		.local = INT16_VEC2_INITIALIZER(0, 0)
	};

	vdp1_env_preamble_populate(_cmdts, &coords);

	for (uint32_t row = 0; row < ROW_COUNT; row++) {
		for (uint32_t column = 0; column < COLUMN_COUNT; column++) {
			vdp1_cmdt_t * const cell = &_cmdts[CMDT_CELLS + (CMDT_PER_CELL * ((row * COLUMN_COUNT) + column))];

			_cell_set(&cell[0], &cell[1], row, column);
		}
	}

	vdp1_cmdt_end_set(&_cmdts[CMDT_END]);
}

static void
_text_put(void)
{
	char line[64];

	dbgio_puts("\x1B[1;2H#" DISC_ID ": vertex bits 15-11 != bit 10");
	dbgio_puts("\x1B[2;2Hsame as ctl = 11 bits, empty = dropped");
	(void)snprintf(line, sizeof(line), "\x1B[%d;%dHctl   A     B     C     D",
	    TEXT_HEADER_ROW, (GRID_X / 8) + 4);
	dbgio_puts(line);

	for (uint32_t row = 0; row < ROW_COUNT; row++) {
		(void)snprintf(line, sizeof(line), "\x1B[%lu;%dH%s",
		    (unsigned long)(TEXT_FIRST_ROW + (row * TEXT_ROW_STEP)), TEXT_LABEL_COL + 1, _rows[row].label);
		dbgio_puts(line);
	}
}

void
main(void)
{
	_list_set();

	dbgio_init();
	dbgio_dev_default_init(DBGIO_DEV_VDP2_ASYNC);
	dbgio_dev_font_load();

	// The list goes to VDP1 VRAM every frame; the counter counts the lists the VDP1 ended.
	uint32_t frames = 0;
	char line[32];

	while (true) {
		_text_put();
		(void)snprintf(line, sizeof(line), "\x1B[3;2Hframes %lu", (unsigned long)frames);
		dbgio_puts(line);
		dbgio_flush();
		vdp2_sync();
		vdp2_sync_wait();

		vdp1_sync_cmdt_put(_cmdts, CMDT_COUNT, CMDT_SYSTEM_CLIP);
		vdp1_sync_render();
		vdp1_sync();
		vdp1_sync_wait();
		frames++;
	}
}

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224);
	vdp2_scrn_back_color_set(BACK_VRAM, BACK_COLOR);
	vdp2_tvmd_display_set();
}
