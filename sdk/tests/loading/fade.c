/**
 *    Name:         fade.c
 *    Description:  The loading screen's fade (#1187): a back screen with a colour a line, and LOADING_FADE taking it
 *                  out of white and to black while blocking fs_load()s read. First it shows every offset the fades
 *                  go through, set by the program itself (REF lines): the pictures loading.py knows each field of a
 *                  fade by. Then the passes of fade_test.h, each between a SET and a BACK line.
 *    Version:      0.1.0
 *    Created:      29-12-2026
 *    Modified:     29-12-2026
 *    Author:       Sebastian Toyos
 *
 *    LOADING_STILL: the control, the same disc without loading_start.
 */

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

#include <janus.h>

#include <fs_load.h>

#include <fade.h>
#include <loading.h>

#include "fade_test.h"
#include "loading_test.h"

#ifndef LOADING_STILL
#define LOADING_STILL		0
#endif

// The back screen's colour table, a word a line, at the end of VRAM's bank B1.
#define BACK_LINES		224
#define BACK_VRAM		VDP2_VRAM_ADDR(3, 0x1F000)

// The fields a picture set by the program stands before its line, and after it.
#define SET_FIELDS		2
#define REF_FIELDS		4

static rgb1555_t _back[BACK_LINES];
static volatile uint32_t _vblanks;

static void
_vblank_in(void *work)
{
	(void)work;

	_vblanks++;
}

static void
_fields_wait(uint32_t count)
{
	const uint32_t first = _vblanks;

	while ((_vblanks - first) < count) {
	}
}

// The program's own offset, on the screen when it returns.
static void
_offset_show(vdp2_scrn_coff_t select, int16_t offset)
{
	const vdp2_scrn_coff_rgb_t rgb = { offset, offset, offset };

	vdp2_scrn_coff_rgb_set(select, &rgb);
	vdp2_sync();
	vdp2_sync_wait();
	_fields_wait(SET_FIELDS);
}

// Channels from 0 to 31 down the lines, so no two offsets of the fades give one picture.
static void
_picture_set(void)
{
	for (uint32_t k = 0; k < BACK_LINES; k++) {
		_back[k] = RGB1555(1, k & 31, (k >> 3) & 31, 31 - (k & 31));
	}
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224);
	vdp2_scrn_back_buffer_set(BACK_VRAM, _back, BACK_LINES);
	vdp2_scrn_back_sync();
	vdp2_tvmd_display_set();
	vdp2_sync();
	vdp2_sync_wait();
}

static void
_references_show(void)
{
	vdp2_scrn_coff_set(VDP2_SCRN_BACK, VDP2_SCRN_COFF_A);
	for (int32_t offset = FADE_TO_WHITE; offset >= FADE_TO_BLACK; offset -= FT_STEP) {
		_offset_show(VDP2_SCRN_COFF_A, (int16_t)offset);
		printf("REF %ld\n", (long)offset);
		_fields_wait(REF_FIELDS);
	}
}

// The screen white, by the offset of the pass, and said so.
static void
_pass_begin(uint32_t pass, vdp2_scrn_coff_t select)
{
	const vdp2_scrn_coff_rgb_t white = { FADE_TO_WHITE, FADE_TO_WHITE, FADE_TO_WHITE };

	// The offset before the screen takes it, in one commit.
	vdp2_scrn_coff_rgb_set(select, &white);
	vdp2_scrn_coff_set(VDP2_SCRN_BACK, select);
	_offset_show(select, FADE_TO_WHITE);
	printf("SET %lu\n", (unsigned long)pass);
	_fields_wait(REF_FIELDS);
}

static void
_pass_end(void)
{
	loading_stop();
	// The shadow's commit after the fade: the same picture, if the shadow holds what the VDP2 does.
	vdp2_sync();
	vdp2_sync_wait();
	_fields_wait(REF_FIELDS);
}

// Out of white in a read, then to black in the next: the fade out is asked for before the load ends.
static void
_load_pass(void)
{
	static loading_piece_t pieces[] = { LOADING_FADE(VDP2_SCRN_COFF_A, FADE_TO_WHITE, 0, FT_FIELDS) };
	uint32_t fields[2] = { 0, 0 };
	bool done[2] = { false, false };
	bool good = true;

	_pass_begin(FT_LOAD, VDP2_SCRN_COFF_A);
	if (!LOADING_STILL) {
		loading_start(pieces, 1);
	}
	for (uint32_t k = 0; k < 2; k++) {
		const uint32_t first = _vblanks;
		size_t size = 0;

		if (!LOADING_STILL && (k == 1)) {
			loading_fade_to(&pieces[0], FADE_TO_BLACK, FT_FIELDS);
		}
		good = (fs_load("LOAD.BIN", (void *)LWRAM(0), LT_FILE_BYTES, &size) == FS_LOAD_OK) &&
		    (size == LT_FILE_BYTES) && good;
		fields[k] = _vblanks - first;
		// The fade went on inside the read.
		done[k] = !LOADING_STILL && loading_fade_done(&pieces[0]);
	}
	_pass_end();
	printf("BACK %u fields %lu %lu done %u %u load %u\n", FT_LOAD, (unsigned long)fields[0], (unsigned long)fields[1],
	    done[0], done[1], good);
}

// The other offset, sent back to white on its way out of it: from where it is.
static void
_turn_pass(void)
{
	static loading_piece_t pieces[] = { LOADING_FADE(VDP2_SCRN_COFF_B, FADE_TO_WHITE, 0, FT_FIELDS) };

	_pass_begin(FT_TURN, VDP2_SCRN_COFF_B);
	if (!LOADING_STILL) {
		loading_start(pieces, 1);
		while (loading_fields_get() < (FT_TURN_STEPS + 1)) {
		}
		loading_fade_to(&pieces[0], FADE_TO_WHITE, FT_TURN_STEPS);
		while (!loading_fade_done(&pieces[0])) {
		}
	}
	_pass_end();
	printf("BACK %u\n", FT_TURN);
}

int
main(void)
{
	vdp_sync_vblank_in_set(_vblank_in, NULL);
	_picture_set();
	_references_show();
	_load_pass();
	_turn_pass();
	printf("DONE\n");

	while (true) {
	}
}
