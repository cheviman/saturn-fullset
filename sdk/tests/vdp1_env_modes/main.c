/**
 *    Name:         main.c
 *    Description:  The VDP1 default environment test's program (#384): for each TV mode of cases.h in its clock,
 *                  sets the mode, Janus's default VDP1 environment both ways (vdp1_env_default_set, and
 *                  vdp1_env_default_init with vdp1_env_set), and records MODR, TVMR, EWLR and EWRR in VDP2 VRAM
 *                  for vdp1_env_modes.py. The control sets the environment the code before #384 set.
 *    Version:      0.1.0
 *    Created:      01-12-2026
 *    Modified:     01-12-2026
 *    Author:       Sebastian Toyos
 */

#include <janus.h>

#include "cases.h"

// hello's back screen, for a person looking at the frame: vdp1_env_modes.py reads the records, not the picture.
#define BACKGROUND_COLOR	RGB1555(1, 0, 0, 16)

#ifndef VDP1_ENV_MODES_CLOCK
#define VDP1_ENV_MODES_CLOCK	CASE_CLOCK_26
#endif

#ifndef VDP1_ENV_MODES_CONTROL
#define VDP1_ENV_MODES_CONTROL	0
#endif

struct case_entry {
	uint8_t horizontal;
	uint8_t vertical;
	uint8_t interlace;
	uint8_t clock;
};

static const struct case_entry cases[] = {
#define CASE_ENTRY(name, horizontal, vertical, interlace, clock)	{ horizontal, vertical, interlace, clock },
	CASES(CASE_ENTRY)
#undef CASE_ENTRY
};

#define CASE_COUNT	(sizeof(cases) / sizeof(cases[0]))

// The disc's first mode, set in user_init with its clock: the clock's 224-line normal mode.
#if VDP1_ENV_MODES_CLOCK == CASE_CLOCK_28
#define FIRST_HORIZONTAL	VDP2_TVMD_HORZ_NORMAL_B
#else
#define FIRST_HORIZONTAL	VDP2_TVMD_HORZ_NORMAL_A
#endif

static volatile uint16_t * const _records = (volatile uint16_t *)VDP2_VRAM_ADDR(0, RECORD_VRAM_OFFSET);
static uint16_t _record_count;

#if VDP1_ENV_MODES_CONTROL
// The environment the default gave before #384 (vdp1_env.c's _env_default_erase_update then): HDTV off, whatever
// the mode, and the erase area up to the VDP2's dots and lines.
static void
_control_env(vdp1_env_t *env)
{
	uint16_t width;
	uint16_t height;

	vdp2_tvmd_display_res_get(&width, &height);

	env->hdtv = VDP1_ENV_HDTV_OFF;
	env->erase_points[1].x = (int16_t)width;
	env->erase_points[1].y = (int16_t)height;
}
#endif

static void
_env_set(uint16_t path)
{
	vdp1_env_t env;

	if (path == RECORD_PATH_SET) {
#if VDP1_ENV_MODES_CONTROL
		vdp1_env_default_init(&env);
		_control_env(&env);
		vdp1_env_set(&env);
#else
		vdp1_env_default_set();
#endif
	} else {
		vdp1_env_default_init(&env);
#if VDP1_ENV_MODES_CONTROL
		_control_env(&env);
#endif
		vdp1_env_set(&env);
	}
}

static void
_record(const struct case_entry *entry, uint16_t path)
{
	volatile vdp1_ioregs_t * const vdp1_ioregs = (volatile vdp1_ioregs_t *)VDP1_IOREG_BASE;
	const vdp1_ioregs_t * const written = vdp1_env_regs_get();
	volatile uint16_t * const record = &_records[2 + (_record_count * RECORD_WORDS)];

	vdp2_tvmd_vblank_in_next_wait(RECORD_WAIT_FRAMES);

	record[0] = entry->horizontal;
	record[1] = entry->vertical;
	record[2] = entry->interlace;
	record[3] = path;
	record[4] = vdp1_ioregs->modr;
	record[5] = written->tvmr;
	record[6] = written->ewlr;
	record[7] = written->ewrr;

	_record_count++;
	_records[1] = _record_count;
}

void
main(void)
{
	_records[0] = RECORD_MAGIC;
	_records[1] = 0;

	// user_init's display on in the chip: _record's wait polls TVSTAT's VBLANK, and with TVMD's DISP still 0 it
	// returned at once (measured on the native: every record's MODR was the one before the loop).
	vdp2_sync();
	vdp2_sync_wait();

	for (uint32_t i = 0; i < CASE_COUNT; i++) {
		const struct case_entry * const entry = &cases[i];

		if (entry->clock != VDP1_ENV_MODES_CLOCK) {
			continue;
		}

		// The mode in Janus's state only: the VDP2 keeps showing user_init's until a vdp2_sync, which the
		// environment doesn't need (vdp1_env.c reads the state's TVMD and resolution).
		vdp2_tvmd_display_res_set((vdp2_tvmd_interlace_t)entry->interlace, (vdp2_tvmd_horz_t)entry->horizontal,
		    (vdp2_tvmd_vert_t)entry->vertical);

		_env_set(RECORD_PATH_SET);
		_record(entry, RECORD_PATH_SET);
		_env_set(RECORD_PATH_INIT);
		_record(entry, RECORD_PATH_INIT);
	}

	// Back to the disc's first mode, so the frame is a mode the VDP2 shows.
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, FIRST_HORIZONTAL, VDP2_TVMD_VERT_224);
	vdp1_env_default_set();

	while (true) {
	}
}

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, FIRST_HORIZONTAL, VDP2_TVMD_VERT_224);
	vdp2_scrn_back_color_set(VDP2_VRAM_ADDR(3, 0x01FFFE), BACKGROUND_COLOR);
	vdp2_tvmd_display_set();
}
