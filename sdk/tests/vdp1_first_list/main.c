/**
 *    Name:         main.c
 *    Description:  The first list disc (#983, #989): sets the variable or the fixed mode, starts a list at once and says
 *                  whether its draw ends, in each of the forms of vdp1_first_list_test.h. Shown on the screen for a
 *                  console and left in VDP2 VRAM for sdk/tests/vdp1_first_list.py.
 *    Version:      0.2.1
 *    Created:      23-12-2026
 *    Modified:     23-12-2026 (0.2.1: a line of the V blank the console's VCNT has, #989);
 *                  23-12-2026 (0.2.0: the fixed mode's forms, #989)
 *    Author:       Sebastian Toyos
 */

#include <janus.h>

#include <stdbool.h>
#include <stdint.h>

#include "vdp1_first_list_test.h"

#define VERSION "vdp1_first_list 0.2.1 (#989)"

// The preamble's commands: system clip, user clip, local coordinates (vdp1_env.c)
#define PREAMBLE_COUNT	3
#define LIST_COUNT	(PREAMBLE_COUNT + FL_POLYGONS + 1)

// ST-013-R3: 4.2 (FBCR), 4.3 (PTMR), 4.6 (EDSR)
#define FBCR_FCM_FCT	0x0003
#define PTMR_IDLE	0x0000
#define PTMR_PLOT	0x0001
#define EDSR_CEF	0x0002

// A line inside the display, far from both of its ends, where FL_FORM_LATE writes the change
#define LATE_LINE	100
// The line past the change's (vdp_sync.c's VDP1_CHANGE_DONE_LINE)
#define CHANGE_LINE	2

#define STRINGIFY(x)	#x
#define AT(row, col)	"\x1b[" STRINGIFY(row) ";" STRINGIFY(col) "H"
#define CLEAR		"\x1b[2J"

static const char * const _form_names[FL_FORMS] = { "janus ", "held  ", "line 0", "late  ", "fix 1 ", "fix 3 ", "old   " };
// Whether each form's lists must end. FL_FORM_LINE_0 isn't judged by this: the console cuts only some of its lists.
static const bool _form_ends[FL_FORMS] = { true, true, false, false, true, true, false };
static const uint16_t _call_lines[] = { FL_CALL_LINES };

// The draw ends, counted by the SCU's sprite draw end interrupt
static volatile uint32_t _ends;
// Whether the next V-blank-in's callback lasts until the display
static volatile bool _hold;

static uint32_t _record[FL_RECORD_WORDS];

static void
_sprite_end(void)
{
	_ends++;
}

static void
_vblank_in(void *work __unused)
{
	if (!_hold) {
		return;
	}

	_hold = false;

	while (!vdp2_tvmd_vblank_out()) {
	}
}

// The list, in VDP1 VRAM from the start: every trial draws the same one, so none waits for a put
static void
_list_put(void)
{
	static const vdp1_env_coords_t env_coords = {
		.system_clip  = INT16_VEC2_INITIALIZER(FL_SCREEN_WIDTH - 1, FL_SCREEN_HEIGHT - 1),
		.user_clip_ul = INT16_VEC2_INITIALIZER(0, 0),
		.user_clip_lr = INT16_VEC2_INITIALIZER(FL_SCREEN_WIDTH - 1, FL_SCREEN_HEIGHT - 1),
		.local        = INT16_VEC2_INITIALIZER(0, 0)
	};
	static const int16_vec2_t points[] = {
		INT16_VEC2_INITIALIZER(0, 0),
		INT16_VEC2_INITIALIZER(FL_SCREEN_WIDTH - 1, 0),
		INT16_VEC2_INITIALIZER(FL_SCREEN_WIDTH - 1, FL_SCREEN_HEIGHT - 1),
		INT16_VEC2_INITIALIZER(0, FL_SCREEN_HEIGHT - 1)
	};
	const vdp1_cmdt_draw_mode_t draw_mode = { .raw = 0x0000 };
	vdp1_cmdt_list_t * const list = vdp1_cmdt_list_alloc(LIST_COUNT);

	vdp1_env_preamble_populate(list->cmdts, &env_coords);

	for (uint32_t i = 0; i < FL_POLYGONS; i++) {
		vdp1_cmdt_t * const cmdt = &list->cmdts[PREAMBLE_COUNT + i];

		vdp1_cmdt_polygon_set(cmdt);
		vdp1_cmdt_draw_mode_set(cmdt, draw_mode);
		vdp1_cmdt_color_set(cmdt, RGB1555(1, (uint8_t)(i * 3), 0, 16));
		vdp1_cmdt_link_type_set(cmdt, VDP1_CMDT_LINK_TYPE_JUMP_NEXT);
		vdp1_cmdt_vtx_set(cmdt, points);
	}

	vdp1_cmdt_end_set(&list->cmdts[LIST_COUNT - 1]);

	const uint16_t * const from = (const uint16_t *)list->cmdts;
	volatile uint16_t * const to = (volatile uint16_t *)VDP1_VRAM(0);

	for (uint32_t i = 0; i < ((LIST_COUNT * sizeof(vdp1_cmdt_t)) / sizeof(uint16_t)); i++) {
		to[i] = from[i];
	}
}

static void
_mode_set(uint32_t form, uint32_t trial)
{
	volatile vdp1_ioregs_t * const vdp1_ioregs = (volatile vdp1_ioregs_t *)VDP1_IOREG_BASE;

	// The fixed forms' call comes at a line of the field, a different one each trial
	if (form >= FL_FORM_FIXED_1) {
		vdp2_tvmd_vcount_wait(_call_lines[trial % (sizeof(_call_lines) / sizeof(*_call_lines))]);
	}

	switch (form) {
		case FL_FORM_FIXED_1:
			vdp1_sync_interval_set(1);
			break;
		case FL_FORM_FIXED_3:
			vdp1_sync_interval_set(3);
			break;
		case FL_FORM_FIXED_OLD:
			vdp1_ioregs->fbcr = FBCR_FCM_FCT;
			break;
		case FL_FORM_HELD:
			_hold = true;
			vdp1_sync_interval_set(-1);
			break;
		case FL_FORM_LINE_0:
			vdp2_tvmd_vblank_in_next_wait(1);
			vdp1_ioregs->ptmr = PTMR_IDLE;
			vdp1_ioregs->fbcr = FBCR_FCM_FCT;
			vdp2_tvmd_vcount_wait(0);
			break;
		case FL_FORM_LATE:
			vdp2_tvmd_vblank_in_next_wait(1);
			vdp2_tvmd_vcount_wait(LATE_LINE);
			vdp1_ioregs->ptmr = PTMR_IDLE;
			vdp1_ioregs->fbcr = FBCR_FCM_FCT;
			// The line is past already: this is the wait that sees nothing to wait for
			while (vdp2_tvmd_vcount_get() < CHANGE_LINE) {
			}
			break;
		default:
			vdp1_sync_interval_set(-1);
			break;
	}
}

static void
_trial(uint32_t form, uint32_t trial)
{
	volatile vdp1_ioregs_t * const vdp1_ioregs = (volatile vdp1_ioregs_t *)VDP1_IOREG_BASE;

	_mode_set(form, trial);

	const uint32_t ends = _ends;

	vdp1_ioregs->ptmr = PTMR_PLOT;

	vdp2_tvmd_vblank_in_next_wait(FL_FIELDS);

	if (_ends != ends) {
		_record[FL_W_ENDS + form]++;
	}

	if ((vdp1_ioregs->edsr & EDSR_CEF) != 0) {
		_record[FL_W_CEF + form]++;
	}

	// The callback's hold never goes on to the next trial
	_hold = false;
}

int
main(void)
{
	dbgio_init();
	dbgio_dev_default_init(DBGIO_DEV_VDP2_ASYNC);
	dbgio_dev_font_load();

	dbgio_printf(CLEAR AT(5, 1) VERSION AT(6, 1) "measuring, about 15 seconds...");
	dbgio_flush();
	vdp2_sync();
	vdp2_sync_wait();

	const uint8_t cpu_mask = cpu_intc_mask_get();

	cpu_intc_mask_set(15);
	scu_ic_ihr_set(SCU_IC_INTERRUPT_SPRITE_END, _sprite_end);
	scu_ic_mask_chg(SCU_IC_MASK_ALL & ~SCU_IC_MASK_SPRITE_END, SCU_IC_MASK_NONE);
	cpu_intc_mask_set(cpu_mask);

	vdp_sync_vblank_in_set(_vblank_in, NULL);

	_list_put();

	// The forms in turn, so a drift in time reaches them all alike
	for (uint32_t trial = 0; trial < FL_TRIALS; trial++) {
		for (uint32_t form = 0; form < FL_FORMS; form++) {
			_trial(form, trial);
		}
	}

	_record[FL_W_TRIALS] = FL_TRIALS;

	volatile uint32_t * const record = (volatile uint32_t *)VDP2_VRAM_ADDR(0, FL_RECORD_OFFSET);

	record[FL_W_MAGIC] = FL_MAGIC;

	for (uint32_t w = FL_W_MAGIC + 1; w < FL_W_DONE; w++) {
		record[w] = _record[w];
	}

	record[FL_W_DONE] = FL_DONE;

	dbgio_printf(CLEAR AT(5, 1) VERSION AT(6, 1) "lists that ended, of %u", FL_TRIALS);

	bool ok = true;

	for (uint32_t form = 0; form < FL_FORMS; form++) {
		const uint32_t want = _form_ends[form] ? FL_TRIALS : 0;
		const uint32_t ends = _record[FL_W_ENDS + form];

		// FL_FORM_LINE_0 cuts some of its lists on the console and all of them on the native.
		ok = ok && ((form == FL_FORM_LINE_0) ? (ends < FL_TRIALS) : (ends == want));
		dbgio_printf("\n%s %2lu, CEF %2lu, want %s%2lu", _form_names[form], (unsigned long)ends,
		    (unsigned long)_record[FL_W_CEF + form], (form == FL_FORM_LINE_0) ? "under " : "",
		    (unsigned long)((form == FL_FORM_LINE_0) ? FL_TRIALS : want));
	}

	dbgio_printf("\n%s", ok ? "ALL OK" : "NO");
	dbgio_flush();
	vdp2_sync();
	vdp2_sync_wait();

	while (true) {
	}

	return 0;
}

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224);
	vdp2_scrn_back_color_set(VDP2_VRAM_ADDR(3, 0x01FFFE), RGB1555(1, 0, 0, 12));
	vdp1_env_default_set();
	vdp2_tvmd_display_set();
}
