/**
 *    Name:         main.c
 *    Description:  The erase cover discs (#924): a list synced with vdp1_sync alone in Janus's variable mode, drawing
 *                  a square that moves along a band of the screen's top rows and another along its bottom rows, and
 *                  what the frame buffer drawn holds in each band when the list ends: the square where it was drawn,
 *                  and dots of its colour anywhere else, left from the frames before. EC_COVER chooses the disc
 *                  (vdp1_erase_cover_test.h): POLYGON opens the list with vdp1_sync_erase_cover_set()'s polygon, NONE
 *                  skips that table, AREA skips it and cuts the erase area to the rows vdp1_sync_erase_rows_get()
 *                  gives. Shown on the screen for a console and left in VDP2 VRAM for sdk/tests/vdp1_erase_cover.py.
 *    Version:      0.1.0
 *    Created:      21-12-2026
 *    Modified:     21-12-2026
 *    Author:       Sebastian Toyos
 */

#include <janus.h>

#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "vdp1_erase_cover_test.h"

#ifndef EC_COVER
#define EC_COVER EC_COVER_POLYGON
#endif

#define VERSION "vdp1_erase_cover 0.1.0 (#924)"

static const char *_disc_name;

/* The screen's visible area, the OutRunners port's mode */
#define SCREEN_WIDTH  (EC_SCREEN_WIDTH)
#define SCREEN_HEIGHT (EC_SCREEN_HEIGHT)
/* The preamble's commands: system clip, user clip, local coords, which vdp1_env_preamble_populate() writes
 * (vdp1_env.c) */
#define PREAMBLE_COUNT (3)
/* The list: the preamble, the cover table, the two squares and the end */
#define LIST_COUNT    (PREAMBLE_COUNT + 4)
/* The cover table, the top square, the bottom square and the end's command indexes */
#define COVER_INDEX   (PREAMBLE_COUNT)
#define TOP_INDEX     (PREAMBLE_COUNT + 1)
#define BOTTOM_INDEX  (PREAMBLE_COUNT + 2)
#define END_INDEX     (PREAMBLE_COUNT + 3)
/* The squares' colours, RGB1555's yellow and magenta, so a dot of one band's colour is never the other's */
#define TOP_COLOR     RGB1555(1, 31, 31, 0)
#define BOTTOM_COLOR  RGB1555(1, 31, 0, 31)
/* The draw's end wait, in loops of a few instructions, before the frame is given up as stuck */
#define STUCK_LOOPS   (8000000UL)

/* The page's escapes, as vdp1_commit/main.c's */
#define STRINGIFY(x) #x
#define AT(row, col) "\x1b[" STRINGIFY(row) ";" STRINGIFY(col) "H"
#define CLEAR        "\x1b[2J"

/* ---------- State ---------- */

/* The draw ends counted by the SCU's sprite draw end interrupt, raised when a list's drawing ends (#387) */
static volatile uint32_t _ends;

static vdp1_cmdt_list_t *_list;

/* The record, copied to VDP2 VRAM at the end */
static uint32_t _record[EC_RECORD_WORDS];

/* ---------- The interrupt ---------- */

static void
_sprite_end(void)
{
	_ends++;
}

/* ---------- The list ---------- */

/* Sets cmdt's four corners to the square from (x, y) to (x + EC_SQUARE - 1, y + EC_SQUARE - 1), A to D clockwise from
 * the upper-left */
static void
_square_set(vdp1_cmdt_t *cmdt, int16_t x, int16_t y)
{
	const int16_t right = (int16_t)(x + EC_SQUARE - 1);
	const int16_t bottom = (int16_t)(y + EC_SQUARE - 1);
	const int16_vec2_t points[] = {
		INT16_VEC2_INITIALIZER(x, y),
		INT16_VEC2_INITIALIZER(right, y),
		INT16_VEC2_INITIALIZER(right, bottom),
		INT16_VEC2_INITIALIZER(x, bottom)
	};

	vdp1_cmdt_vtx_set(cmdt, points);
}

static void
_list_init(void)
{
	static const vdp1_env_coords_t env_coords = {
		.system_clip  = INT16_VEC2_INITIALIZER(SCREEN_WIDTH - 1, SCREEN_HEIGHT - 1),
		.user_clip_ul = INT16_VEC2_INITIALIZER(0, 0),
		.user_clip_lr = INT16_VEC2_INITIALIZER(SCREEN_WIDTH - 1, SCREEN_HEIGHT - 1),
		.local        = INT16_VEC2_INITIALIZER(0, 0)
	};
	const vdp1_cmdt_draw_mode_t draw_mode = { .raw = 0x0000 };
	/* The preamble's local coordinates, which the cover's corners are taken from */
	const int16_vec2_t origin = INT16_VEC2_INITIALIZER(0, 0);

	_list = vdp1_cmdt_list_alloc(LIST_COUNT);

	vdp1_env_preamble_populate(_list->cmdts, &env_coords);

	/* The cover table, written on every disc: what it returns is recorded, and its link's JP bits are what the discs
	 * differ in. The VDP1 reads a skipped table and goes on to the next (ST-013-R3, CMDCTRL's JP) */
	_record[EC_W_COVERS] = vdp1_sync_erase_cover_set(&_list->cmdts[COVER_INDEX], origin) ? 1 : 0;
	vdp1_cmdt_link_type_set(&_list->cmdts[COVER_INDEX],
	    (EC_COVER == EC_COVER_POLYGON) ? VDP1_CMDT_LINK_TYPE_JUMP_NEXT : VDP1_CMDT_LINK_TYPE_SKIP_NEXT);

	vdp1_cmdt_polygon_set(&_list->cmdts[TOP_INDEX]);
	vdp1_cmdt_draw_mode_set(&_list->cmdts[TOP_INDEX], draw_mode);
	vdp1_cmdt_color_set(&_list->cmdts[TOP_INDEX], TOP_COLOR);
	vdp1_cmdt_link_type_set(&_list->cmdts[TOP_INDEX], VDP1_CMDT_LINK_TYPE_JUMP_NEXT);

	vdp1_cmdt_polygon_set(&_list->cmdts[BOTTOM_INDEX]);
	vdp1_cmdt_draw_mode_set(&_list->cmdts[BOTTOM_INDEX], draw_mode);
	vdp1_cmdt_color_set(&_list->cmdts[BOTTOM_INDEX], BOTTOM_COLOR);
	vdp1_cmdt_link_type_set(&_list->cmdts[BOTTOM_INDEX], VDP1_CMDT_LINK_TYPE_JUMP_NEXT);

	vdp1_cmdt_end_set(&_list->cmdts[END_INDEX]);

	_list->count = LIST_COUNT;
}

/* AREA's erase area, libgame2d's (frame.c): the rows 0 to the erase's last, so nothing erases the rows under them on
 * any machine */
static void
_area_set(void)
{
	vdp1_env_t env;

	(void)memcpy(&env, vdp1_env_get(), sizeof(env));

	env.erase_points[0].x = 0;
	env.erase_points[0].y = 0;
	env.erase_points[1].x = (int16_t)(SCREEN_WIDTH - 1);
	env.erase_points[1].y = (int16_t)(vdp1_sync_erase_rows_get() - 1);

	vdp1_env_set(&env);
}

/* ---------- The band check ---------- */

/* Reads the frame buffer being drawn, rows y0 to y0 + EC_SQUARE - 1 and dots 0 to EC_SCREEN_WIDTH - 1: the dots of
 * colour inside the square at x are the square's, those of the same colour outside it are stale. *found says whether
 * the square is whole in its band; returns the stale dots' count */
static uint32_t
_band_check(uint32_t y0, uint32_t x, uint16_t color, bool *found)
{
	uint32_t inside = 0;
	uint32_t stale = 0;
	uint32_t y;
	uint32_t dx;

	for (y = y0; y < (y0 + EC_SQUARE); y++) {
		const volatile uint16_t * const row = (volatile uint16_t *)VDP1_FB(y * EC_FB_WIDTH * 2);

		for (dx = 0; dx < EC_SCREEN_WIDTH; dx++) {
			if (row[dx] != color) {
				continue;
			}

			if ((dx >= x) && (dx < (x + EC_SQUARE))) {
				inside++;
			} else {
				stale++;
			}
		}
	}

	*found = (inside == (EC_SQUARE * EC_SQUARE));

	return stale;
}

/* ---------- The frames ---------- */

/* Draws one frame's list and waits for its draw's end, then checks the bands when counted. Returns false if the draw
 * doesn't end */
static bool
_frame_run(uint32_t frame, bool counted)
{
	const uint32_t x = (frame % EC_POSITIONS) * EC_STEP;
	const uint32_t ends = _ends;

	_square_set(&_list->cmdts[TOP_INDEX], (int16_t)x, (int16_t)EC_TOP_Y);
	_square_set(&_list->cmdts[BOTTOM_INDEX], (int16_t)x, (int16_t)EC_BOTTOM_Y);

	/* The variable mode changes the buffers only after vdp1_sync(), so between the draw's end and that call the
	 * buffer the CPU reads is the one just drawn, and nothing erases it */
	vdp1_sync_cmdt_list_put(_list, 0);
	vdp1_sync_render();

	for (uint32_t k = 0; _ends == ends; k++) {
		if (k >= STUCK_LOOPS) {
			return false;
		}
	}

	if (counted) {
		bool found;
		uint32_t stale;

		_record[EC_W_FRAMES]++;

		stale = _band_check(EC_TOP_Y, x, TOP_COLOR.raw, &found);

		if (found) {
			_record[EC_W_TOP_FOUND]++;
		}

		if (stale > 0) {
			_record[EC_W_TOP_STALE]++;
		}

		stale = _band_check(EC_BOTTOM_Y, x, BOTTOM_COLOR.raw, &found);

		if (found) {
			_record[EC_W_BOTTOM_FOUND]++;
		}

		if (stale > 0) {
			_record[EC_W_BOTTOM_STALE]++;

			if (_record[EC_W_STALE_FIRST] == EC_NONE) {
				_record[EC_W_STALE_FIRST] = frame - EC_SETTLE;
			}
		}

		/* Every counted frame, so the last frame's stays */
		_record[EC_W_STALE_LAST] = stale;
	}

	vdp1_sync();
	vdp1_sync_wait();

	return true;
}

/* ---------- The record ---------- */

static void
_record_write(void)
{
	volatile uint32_t * const record = (volatile uint32_t *)VDP2_VRAM_ADDR(0, EC_RECORD_OFFSET);
	uint32_t w;

	/* The magic first and the done mark last, so a record cut short has no done mark */
	record[EC_W_MAGIC] = EC_MAGIC;

	for (w = EC_W_MAGIC + 1; w < EC_W_DONE; w++) {
		record[w] = _record[w];
	}

	record[EC_W_DONE] = EC_DONE;
}

/* ---------- The page ---------- */

static void
_page_show(void)
{
	const uint32_t frames = _record[EC_W_FRAMES];
	const uint32_t top_found = _record[EC_W_TOP_FOUND];
	const uint32_t top_stale = _record[EC_W_TOP_STALE];
	const uint32_t bottom_found = _record[EC_W_BOTTOM_FOUND];
	const uint32_t bottom_stale = _record[EC_W_BOTTOM_STALE];
	const char *verdict;

	/* The verdict, as the header's comments say: POLYGON erases the whole area, so no stale dot anywhere; AREA is the
	 * control, its stale dots must be seen in the bottom band; NONE keeps the bottom band's squares, a trail */
	if (EC_COVER == EC_COVER_POLYGON) {
		verdict = ((frames == EC_FRAMES) && (top_found == frames) && (bottom_found == frames) &&
		    (top_stale == 0) && (bottom_stale == 0)) ? "ok" : "NO";
	} else if (EC_COVER == EC_COVER_AREA) {
		verdict = ((frames == EC_FRAMES) && (top_found == frames) && (bottom_found == frames) &&
		    (top_stale == 0) && (bottom_stale > 0)) ? "ok: stale seen" : "NO";
	} else {
		verdict = (bottom_stale > 0) ? "trail" : "no trail";
	}

	dbgio_printf(CLEAR);
	dbgio_printf(AT(5, 1) VERSION);
	dbgio_printf(AT(6, 1) "%s  rows %lu  covers %lu", _disc_name, (unsigned long)_record[EC_W_ROWS],
	    (unsigned long)_record[EC_W_COVERS]);
	dbgio_printf(AT(7, 1) "frames %lu", (unsigned long)frames);
	dbgio_printf(AT(8, 1) "top    found %lu stale %lu", (unsigned long)top_found, (unsigned long)top_stale);
	dbgio_printf(AT(9, 1) "bottom found %lu stale %lu", (unsigned long)bottom_found, (unsigned long)bottom_stale);

	if (_record[EC_W_STALE_FIRST] == EC_NONE) {
		dbgio_printf(AT(10, 1) "first stale --");
	} else {
		dbgio_printf(AT(10, 1) "first stale %lu", (unsigned long)_record[EC_W_STALE_FIRST]);
	}

	dbgio_printf(AT(11, 1) "last frame's stale dots %lu", (unsigned long)_record[EC_W_STALE_LAST]);
	dbgio_printf(AT(12, 1) "%s", verdict);

	dbgio_flush();
	vdp2_sync();
	vdp2_sync_wait();
}

/* ---------- Entry ---------- */

int
main(void)
{
	uint32_t frame;

	switch (EC_COVER) {
		case EC_COVER_POLYGON:
			_disc_name = "POLYGON";
			break;
		case EC_COVER_AREA:
			_disc_name = "AREA";
			break;
		default:
			_disc_name = "NONE";
			break;
	}

	dbgio_init();
	dbgio_dev_default_init(DBGIO_DEV_VDP2_ASYNC);
	dbgio_dev_font_load();

	/* Rows 5 and 6 of the text: the bands are on rows 2-3 and 25-26 */
	dbgio_printf(CLEAR AT(5, 1) VERSION AT(6, 1) "measuring...");
	dbgio_flush();
	vdp2_sync();
	vdp2_sync_wait();

	for (uint32_t w = 0; w < EC_RECORD_WORDS; w++) {
		_record[w] = 0;
	}

	_record[EC_W_STALE_FIRST] = EC_NONE;
	_record[EC_W_COVER] = EC_COVER;
	_record[EC_W_ROWS] = vdp1_sync_erase_rows_get();

	_list_init();

	{
		const uint8_t cpu_mask = cpu_intc_mask_get();

		cpu_intc_mask_set(15);
		scu_ic_ihr_set(SCU_IC_INTERRUPT_SPRITE_END, _sprite_end);
		scu_ic_mask_chg(SCU_IC_MASK_ALL & ~SCU_IC_MASK_SPRITE_END, SCU_IC_MASK_NONE);
		cpu_intc_mask_set(cpu_mask);
	}

	if (EC_COVER == EC_COVER_AREA) {
		_area_set();
	}

	/* Janus's variable mode with no cap, the OutRunners port's; its change erases in the V blank,
	 * VDP1_SYNC_MODE_ERASE_CHANGE being the default */
	vdp1_sync_interval_set(-1);

	for (frame = 0; frame < (EC_SETTLE + EC_FRAMES); frame++) {
		if (!_frame_run(frame, (frame >= EC_SETTLE))) {
			break;
		}
	}

	_record_write();
	_page_show();

	while (true) {
	}

	return 0;
}

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224);
	vdp2_scrn_back_color_set(VDP2_VRAM_ADDR(3, 0x01FFFE), RGB1555(1, 0, 0, 12));
	/* The sprites shown, for the console's photo: priority 7 for the sprite register 0 (the samples' blend does the
	 * same); the check reads the frame buffer and needs none of it */
	vdp2_sprite_priority_set(0, 7);
	vdp1_env_default_set();
	vdp2_tvmd_display_set();
}