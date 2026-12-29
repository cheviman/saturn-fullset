/**
 *    Name:         frame.c
 *    Description:  libgame2d's frame (#46): initGame, endFrame, which closes the frame's list and changes the frame
 *                  buffers, the background, the camera and the copies to VDP1 VRAM.
 *    Version:      0.8.6
 *    Created:      30-11-2026
 *    Modified:     27-12-2026 (0.8.6: the split screens go with FRAME_SYNC_FIELD's registers, #1097; three tables for the
 *                  back's colour, #1104);
 *                  23-12-2026 (0.8.5: the pads of the last VBLANK-IN, #998);
 *                  22-12-2026 (0.8.4: the display stays off from a load to its frame, #920);
 *                  21-12-2026 (0.8.3: the back gradient filled when its colours change, #929; 0.8.2: the erase's rows
 *                  are Janus's vdp1_sync_erase_rows_get, #924);
 *                  14-12-2026 (0.8.1: #593 the V-blank erase back in FRAME_SYNC_LIST);
 *                  12-12-2026 (#720: the rotation map's tables and display; #721: two sprite levels and their colour calculation; #718: the back gradient, the windows' tables; #717: the VRAM tables written with the registers; #716: setFrameSync's one field a
 *                  frame; 08-12: #46 the list clears the whole screen,
 *                  no VDP1 erase; 01-12: #406)
 *    Author:       Sebastian Toyos
 *
 *    The facts are from the VDP1 User's Manual (ST-013-R3) and the VDP2 User's Manual (ST-058-R2); each names its
 *    page or section.
 */

#include <stddef.h>
#include <string.h>

#include <dbgio.h>
#include <input.h>
#include <vdp.h>
#include <vdp-internal.h>

#include "../liblayer2d/back_lines.h"
#include "../liblayer2d/draw_list-internal.h"
#include "../liblayer2d/sprite_vram.h"

#include "game2d-internal.h"

// vdp1_sync_interval_set's variable mode with no cap (vdp_sync.c): the change is asked for at the first VBLANK-IN
// after the VDP1 finished the list, and made in that blank, so a list longer than a field is shown late and whole.
// Janus's default, the change at every field, would cut it.
#define SYNC_INTERVAL		(-1)

// That change erases the buffer to draw in next during the vertical blank (VBE, FCM and FCT 1, ST-013-R3 4.2), which
// on NTSC has time for 58,812 dots (Table 4.5, p. 50): 179 rows of the screen's whole width, Janus's
// vdp1_sync_erase_rows_get() (#924), which works it out for the mode in use. What the blank doesn't reach is for the
// list to cover with polygons before it draws anything else (p. 49), so the erase area is those rows and the list
// opens with a polygon over the rest. Its colour is 0000H, the word the VDP2 shows nothing for, and the erase's too.
// Until #924 the rows were this file's own figure, 176, under the 183 that 58,812 makes at 320 dots a row; the area
// Table 4.5 counts is (X3 - X1 + 1) x (Y3 - Y1 + 1) x 8 with EWRR's X3, 40 for the whole 320 dots (p. 47): 328 a row.
// The console once erased the frame buffer on the screen with it (#46, SD folder L-46 hold 26a6714): Janus kept VBE a
// field more after each change, because it read CEF at VBLANK-OUT before the console's change, made at VBLANK-OUT
// (#604, #593, sdk/tests/vdp1_change); libgame2d ran without VBE meanwhile (be16aabb), its list clearing the whole
// screen with a polygon. Janus clears VBE once the change has come since, and the polygon is back to the lines the
// blank doesn't erase: 45 lines of dots for the VDP1 to draw a frame, not 224.
#define ERASE_COLOR		0x0000
// Under everything: the largest depth, and the first command of the list at it.
#define ERASE_DEPTH		UINT16_MAX

// FRAME_SYNC_FIELD's (#716): Janus's automatic mode, the VDP1's 1-cycle mode (FBCR 0, ST-013-R3 4.2, p. 38), with
// VBE 0 (clear both the VBE and FCT bits, p. 38) and the erase each field on the frame buffer shown
// (Table 4.3 (a), p. 41), over the whole screen in the transparent code: no polygon clears.
#define FIELD_INTERVAL		0

// The SCU DMA level Janus commits the VDP2's registers with (vdp_sync.c, _vdp2_sync_commit).
#define COMMIT_LEVEL		2

// The back screen's one-colour table, three of them taken in turn (clearBackground): the last words of VRAM-B1, past
// dbgio's page and in the 16 KB plane_layer_config_t's default keeps off the planes. The last is the one Janus
// starts with (vdp_init.c). Three because in FRAME_SYNC_FIELD, while a frame writes its colour, the one before waits for
// the V blank and the one before that is on the screen: with two its table was written under it (#1104).
#define BACK_TABLES		3
#define BACK_BANK		3
#define BACK_OFFSET		0x1FFFA
#define BACK_WORD		2
#define BACK_VRAM(table)	VDP2_VRAM_ADDR(BACK_BANK, BACK_OFFSET + ((table) * BACK_WORD))

// The sprites' palettes: GAME_SPRITE_PALETTES_MAX of 256 colours, with RGB dots beside them.
#define SPRITE_COLOURS		(GAME_SPRITE_PALETTES_MAX * GAME_SPRITE_PALETTE_SIZE)

game2d_state_t __game2d;

// The colour on the screen and the one clearBackground asked for.
static Color _back_color;
// FRAME_SYNC_FIELD's copy of the VDP2's registers as the frame before left them, committed a field after its list
// (setFrameSync, #716), and whether the next endFrame takes the registers as they are instead (a load placed the
// screens again, and the copy is of the old ones).
static vdp2_ioregs_t _regs_shown;
static bool _regs_fresh;
// A list was sent in FRAME_SYNC_FIELD: from it on the VDP1 draws every field (Janus's automatic mode sets PTMR 2,
// ST-013-R3 4.3, p. 45), so CEF comes once a field. Before it nothing draws and CEF never comes.
static bool _field_drawing;
static Color _back_wanted;
static uint8_t _back_table = BACK_TABLES - 1;
// clearBackgroundGradient's (#718): wanted for this frame, its colours, and in force on the VDP2 (the back table's
// registers point at the gradient); FRAME_SYNC_FIELD's copy of the frame before's, committed a field later.
static bool _gradient_wanted;
static bool _gradient_on;
static Color _gradient_top;
static Color _gradient_bottom;
static rgb1555_t _gradient[GAME_HEIGHT];
static rgb1555_t _gradient_shown[GAME_HEIGHT];
static bool _gradient_shown_on;
// The colours _gradient holds, which a game keeps from one frame to the next: it is filled again when they change
// (#929). A colour has its MSB set (__game2d_color_check), so 0 is none.
static Color _gradient_filled_top;
static Color _gradient_filled_bottom;
// FRAME_SYNC_LIST's erase: the rows from the top the blank's erase reaches (vdp1_sync_erase_rows_get(), #924), its
// area, and the polygon's first row. Worked out with the environment (_env_set), after initGame's display mode.
static uint16_t _erase_rows;

// The colour the back screen never had: a clearBackground after a gradient writes its colour again.
#define BACK_NONE		0x0000

// Writes the colour in the table that isn't on the screen; the registers that point to it are committed with the
// frame, so a frame and its background change together.
static void
_back_set(Color color)
{
	const rgb1555_t word = { .raw = color };

	_back_table = (_back_table + 1) % BACK_TABLES;
	_back_color = color;
	vdp2_scrn_back_color_set(BACK_VRAM(_back_table), word);
}

// Whether any VRAM table goes in with the registers (#717, #718).
static bool
_tables_any(void)
{
	return (__game2d.tables_write != NULL) || (__game2d.windows_write != NULL) || (__game2d.rotation_write != NULL) ||
	    _gradient_on || _gradient_shown_on;
}

// The tables of the frame whose registers were just committed, in the vertical blank (#717, #718): the tile maps'
// line scroll, the windows' lines and the back gradient. shown: FRAME_SYNC_FIELD's, the frame before's.
static void
_tables_write(bool shown)
{
	if (__game2d.tables_write != NULL) {
		__game2d.tables_write(shown);
	}
	if (__game2d.windows_write != NULL) {
		__game2d.windows_write(shown);
	}
	if (__game2d.rotation_write != NULL) {
		__game2d.rotation_write(shown);
	}
	if (shown ? _gradient_shown_on : _gradient_on) {
		volatile uint16_t * const vram = (volatile uint16_t *)GAME_GRADIENT_VRAM;
		const rgb1555_t * const table = shown ? _gradient_shown : _gradient;

		for (uint32_t i = 0; i < GAME_HEIGHT; i++) {
			vram[i] = table[i].raw;
		}
	}
}

// Janus calls it at the VBLANK-IN that finds the list drawn (EDSR's CEF), where it asks for the frame buffers'
// change (vdp_sync.c, _vdp1_mode_variable_vblank_in), so the maps and the background change with the sprites. With
// vdp2_sync they would be committed at the first VBLANK-IN, a field or more ahead of a list that takes longer, and a
// vdp2_sync called here would be lost: Janus's handler has read its flags already.
static void
_drawn(void *work)
{
	(void)work;

	__vdp2_commit(COMMIT_LEVEL);
	__vdp2_commit_wait(COMMIT_LEVEL);
	// Still in the vertical blank: the frame's tables go in with its registers (#717).
	_tables_write(false);
}

// FRAME_SYNC_FIELD's (#717): Janus's last VBLANK-IN callback, after the commit endFrame asked for (vdp.h), writes
// the tables of the frame whose registers it committed, the frame before's, and lets the slot go.
static void
_field_tables(void *work)
{
	(void)work;

	_tables_write(true);
	vdp_sync_vblank_in_after_clear();
}

// Opens the frame's list: the preamble, and in FRAME_SYNC_LIST the polygon over the lines the blank didn't erase
// (FRAME_SYNC_FIELD's clear is the VDP1's erase alone), none where it erases every line (PAL's longer blank). The
// polygon is draw_list's, at its first command: Janus's vdp1_sync_erase_cover_set() writes the same one for a list a
// program builds itself.
static void
_list_begin(void)
{
	draw_list_begin(NULL);

	if ((__game2d.sync != FRAME_SYNC_FIELD) && (_erase_rows < GAME_HEIGHT)) {
		__draw_list_box_add(DRAW_LIST_VERTEX(0, _erase_rows), DRAW_LIST_VERTEX(SCREEN_LAST_X, SCREEN_LAST_Y),
		    ERASE_COLOR, ERASE_DEPTH);
	}
}

// drawSpriteBlend's priority number (#721), for the maps behind there are, and its two registers in Janus's shadow:
// the level's priority (S1PRIN) and the colour calculation's condition (SPCTL SPCCCS "=", SPCCN, p. 205).
static uint8_t _blend_number = PRIORITY_BLEND_UNDER;

static void
_blend_apply(void)
{
	vdp2_sprite_priority_set(SPRITE_LEVEL_BLEND, _blend_number);
	vdp2_sprite_cc_condition_set(VDP2_SPRITE_CC_PRIORITY_EQ, _blend_number);
}

void
__game2d_blend_priority_set(uint32_t behind)
{
	_blend_number = (behind < GAME_TILE_MAPS_MAX) ? PRIORITY_BLEND_UNDER : PRIORITY_BLEND_OVER;
	_blend_apply();
}

// The VDP1's environment for the sync in force: RGB dots beside palette ones (SPCTL SPCLMD 1, p. 207), and the
// erase's area, the lines the blank's erase reaches in FRAME_SYNC_LIST (_erase_rows) and the whole screen in
// FRAME_SYNC_FIELD.
// vdp1_env_set writes SPCTL's sprite type too, so sprite_format_set goes after it (sprite_format.h).
static void
_env_set(void)
{
	static const sprite_format_request_t request = {
		.priorities = 2,
		.colours = SPRITE_COLOURS,
		.ratios = GAME_BLEND_RATIOS,
		.rgb = true
	};
	static const uint8_t priorities[] = { PRIORITY_SPRITES, PRIORITY_BLEND_UNDER };
	vdp1_env_t env;

	_erase_rows = vdp1_sync_erase_rows_get();
	vdp1_env_default_init(&env);
	env.color_mode = VDP1_ENV_COLOR_MODE_RGB_PALETTE;
	env.erase_color.raw = ERASE_COLOR;
	if (__game2d.sync == FRAME_SYNC_FIELD) {
		env.erase_points[0].x = 0;
		env.erase_points[0].y = 0;
		env.erase_points[1].x = SCREEN_LAST_X;
		env.erase_points[1].y = SCREEN_LAST_Y;
	} else {
		env.erase_points[0].x = 0;
		env.erase_points[0].y = 0;
		env.erase_points[1].x = SCREEN_LAST_X;
		env.erase_points[1].y = (int16_t)(_erase_rows - 1);
	}
	vdp1_env_set(&env);
	sprite_format_set(&__game2d.format, &request, priorities, NULL, 0, CRAM_SPRITES_FIRST);
	// sprite_format_set wrote the levels' numbers as initGame has them: the blend's goes back to the maps' (#721).
	_blend_apply();
}

void
initGame(void)
{
	assert(!__game2d.ready && "initGame: called twice");

	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224);
	vdp2_cram_mode_set(CRAM_MODE);
	_back_wanted = COLOR_BLACK;
	_back_set(_back_wanted);

	__game2d.sync = FRAME_SYNC_LIST;
	_env_set();

	const int cut = sprite_vram_init(SPRITE_VRAM_CHAR_BLOCK_DEFAULT);

	assert((cut == 0) && "initGame: sprite_vram_init");
	(void)cut;

	const bool listed = draw_list_init();

	assert(listed && "initGame: draw_list_init");
	(void)listed;
	input_init();
	// endFrame reads the pads after the frame's change, at VBLANK-OUT, about when the SMPC's collection comes in, and
	// after copies whose length is the game's (_field_end): the steady way, so a press has one delay (#998).
	smpc_peripheral_steady_set(true);

	__game2d.ready = true;
	__game2d_text_init();

	vdp1_sync_interval_set(SYNC_INTERVAL);
	vdp1_sync_mode_set(VDP1_SYNC_MODE_ERASE_CHANGE);
	vdp1_sync_render_set(_drawn, NULL);
	vdp2_tvmd_display_set();
	vdp2_sync();
	vdp2_sync_wait();

	_list_begin();
}

// FRAME_SYNC_FIELD's end of a frame (#716). The VDP1 draws a list in the field after the one it is written in and
// shows it in the next, so the registers committed at this field's VBLANK-IN are the frame before's, those of the
// list the VDP1 drew in this field; this frame's are kept for the next endFrame.
static void
_field_end(void)
{
	// The VDP1 draws the list before in this field, from VDP1 VRAM's command tables: they are written again only once
	// it has ended (EDSR CEF, ST-013-R3 4.6, p. 52), or the list it is drawing would change under it. CEF is 0 from a
	// frame buffer change until the list's end, and the change of every field starts the list again.
	//? A list that ends so near the field's end that the SCU DMA's copy goes past the change would be read half old,
	//? half new in the next field; a game that keeps its list well inside its field doesn't meet it (#716).
	while (_field_drawing && !vdp1_transfer_status_get().cef) {
	}
	_field_drawing = true;

	vdp2_ioregs_t regs_now;

	memcpy(&regs_now, &vdp2_regs_shadow, sizeof(regs_now));
	// The frame's split screens wait a frame as its registers do (vdp2/split.h, #1097).
	if (__vdp2_split_hold != NULL) {
		__vdp2_split_hold(_regs_fresh);
	}
	if (_regs_fresh) {
		_regs_fresh = false;
	} else {
		memcpy(&vdp2_regs_shadow, &_regs_shown, sizeof(regs_now));
	}

	draw_list_submit();
	vdp1_sync();
	if (_tables_any()) {
		vdp_sync_vblank_in_after_set(_field_tables, NULL);
	}
	vdp2_sync();
	// Ends at the VBLANK-OUT after this field's VBLANK-IN, which committed the registers.
	vdp1_sync_wait();

	memcpy(&_regs_shown, &regs_now, sizeof(regs_now));
	memcpy(&vdp2_regs_shadow, &regs_now, sizeof(regs_now));
	if (__game2d.tables_keep != NULL) {
		__game2d.tables_keep();
	}
	if (__game2d.windows_keep != NULL) {
		__game2d.windows_keep();
	}
	if (__game2d.rotation_keep != NULL) {
		__game2d.rotation_keep();
	}
	memcpy(_gradient_shown, _gradient, sizeof(_gradient));
	_gradient_shown_on = _gradient_on;
}

void
setFrameSync(FrameSync sync)
{
	GAME2D_READY("setFrameSync");
	assert(((sync == FRAME_SYNC_LIST) || (sync == FRAME_SYNC_FIELD)) && "setFrameSync: not a FrameSync");

	if (sync == __game2d.sync) {
		return;
	}

	// The frame opened so far goes: its list is begun again in the new mode, the game's calls after this one fill it.
	__game2d.sync = sync;
	_field_drawing = false;
	_env_set();
	if (sync == FRAME_SYNC_FIELD) {
		vdp1_sync_render_clear();
		vdp1_sync_mode_set(VDP1_SYNC_MODE_ERASE_CHANGE);
		vdp1_sync_interval_set(FIELD_INTERVAL);
	} else {
		vdp1_sync_interval_set(SYNC_INTERVAL);
		vdp1_sync_mode_set(VDP1_SYNC_MODE_ERASE_CHANGE);
		vdp1_sync_render_set(_drawn, NULL);
	}
	__game2d_regs_fresh();
	vdp2_sync();
	vdp2_sync_wait();

	_list_begin();
}

void
__game2d_regs_fresh(void)
{
	_regs_fresh = true;
}

void
__game2d_display_hold(void)
{
	__game2d.display_held = true;
	// The registers this commits are the program's as they are now, not FRAME_SYNC_FIELD's copy of the frame before's,
	// which would turn the screens it hid on again.
	__game2d_regs_fresh();
	vdp2_tvmd_display_clear();
	vdp2_sync();
	vdp2_sync_wait();
}

void
endFrame(void)
{
	GAME2D_READY("endFrame");
	assert(!__game2d.camera_on && "endFrame: beginCamera without endCamera");
	// loadSprite stops a fourth 256-colour palette while dbgio's text is on the VDP2; this, dbgio (the meter)
	// started after it (#406).
	assert((!__game2d.dbgio_colors || !dbgio_vdp2_default_started()) &&
	    "endFrame: dbgio's text (the meter's) started, and its colours are the fourth 256-colour palette's entries 2032 to 2047");

	if (__game2d.frame_end != NULL) {
		__game2d.frame_end();
	}
	__game2d_rotation_frame_end();
	// A load's display off ends here (__game2d_display_hold): the registers of this frame are committed with it on.
	if (__game2d.display_held) {
		__game2d.display_held = false;
		vdp2_tvmd_display_set();
	}

	if (_gradient_wanted) {
		// The back table's registers at the gradient, a colour a line (BKCLMD, p. 175), in Janus's shadow; its colours
		// go into VRAM in the blank where they are committed (_tables_write).
		const rgb1555_t top = { .raw = _gradient_top };
		const rgb1555_t bottom = { .raw = _gradient_bottom };

		if ((_gradient_filled_top != _gradient_top) || (_gradient_filled_bottom != _gradient_bottom)) {
			back_gradient_fill(_gradient, GAME_HEIGHT, top, bottom);
			_gradient_filled_top = _gradient_top;
			_gradient_filled_bottom = _gradient_bottom;
		}
		if (!_gradient_on) {
			vdp2_scrn_back_buffer_set(GAME_GRADIENT_VRAM, _gradient, GAME_HEIGHT);
			_gradient_on = true;
			_back_color = BACK_NONE;
		}
	} else {
		_gradient_on = false;
		if (_back_wanted != _back_color) {
			_back_set(_back_wanted);
		}
	}

	if (__game2d.sync == FRAME_SYNC_FIELD) {
		_field_end();
	} else {
		draw_list_submit();

		// The VDP1 draws from here (PTMR 1), and _drawn commits the VDP2's registers where the frame buffers change.
		vdp1_sync();
		vdp1_sync_wait();
	}
	// The frame's RBG0 tables are in VRAM and kept by now (_drawn, _field_end): the next frame shows RBG0 only if it
	// draws it, as a tile map.
	__game2d_rotation_frame_next();
	if (__game2d.fonts_next != NULL) {
		__game2d.fonts_next();
	}

	input_update();
	__game2d.frame++;

	_list_begin();
}

unsigned int
getFrameCount(void)
{
	return __game2d.frame;
}

void
clearBackground(Color color)
{
	GAME2D_READY("clearBackground");
	__game2d_color_check(color);

	// endFrame writes it, so the frame's last colour is the one that shows.
	_back_wanted = color;
	_gradient_wanted = false;
}

void
clearBackgroundGradient(Color top, Color bottom)
{
	GAME2D_READY("clearBackgroundGradient");
	__game2d_color_check(top);
	__game2d_color_check(bottom);

	__game2d_tables_reserve();
	_gradient_wanted = true;
	_gradient_top = top;
	_gradient_bottom = bottom;
}

void
beginCamera(Camera camera)
{
	assert(!__game2d.camera_on && "beginCamera: a camera is on already (endCamera first)");

	__game2d.camera = camera;
	__game2d.camera_on = true;
}

void
endCamera(void)
{
	assert(__game2d.camera_on && "endCamera: beginCamera first");

	__game2d.camera.x = 0;
	__game2d.camera.y = 0;
	__game2d.camera_on = false;
}

void
__game2d_load(uint32_t dst, const void *src, uint32_t size)
{
	assert((((dst | (uintptr_t)src | size) % sizeof(uint32_t)) == 0) &&
	    "game2d: a sheet or a font that isn't on 4 bytes, or whose size isn't a multiple of 4");

	// By the CPU and not sprite_vram_load's queue: the VDP1 draws only while endFrame waits, so it is idle here and
	// nothing waits for a VBLANK-IN, where the queue runs 64 KB a field at most. The copy is over when this returns,
	// so the source is free.
	volatile uint32_t * const to = (volatile uint32_t *)dst;
	const uint32_t * const from = src;

	for (uint32_t i = 0; i < size / sizeof(uint32_t); i++) {
		to[i] = from[i];
	}
}
