/**
 *    Name:         scene.h
 *    Description:  What the draw_list windows test (#572) draws: main.c's constants and tables, which
 *                  draw_list_windows.py reads with chipcheck.read_scene to work out the command tables, the frame
 *                  and the calls' results the disc must leave, from the VDP1 User's Manual (ST-013-R3) alone.
 *    Version:      0.1.1
 *    Created:      08-12-2026
 *    Modified:     21-12-2026 (0.1.1: a refused shape, #929);
 *                  08-12-2026
 *    Author:       Sebastian Toyos
 */

#ifndef DRAW_LIST_WINDOWS_SCENE_H
#define DRAW_LIST_WINDOWS_SCENE_H

// The display: 320x224, VDP2 TVMD HRESO 0 and VRESO 0 (ST-058-R2, p. 17). draw_list_begin(NULL) sets the system
// clip to its last dot (ST-013-R3 §7.1, p. 110).
#define SCENE_WIDTH		320
#define SCENE_HEIGHT		224

// VDP1 VRAM's regions (vdp1_vram_partitions_set): SCENE_CMDT_COUNT command tables after Janus's own table 0, so the
// list holds 32 tables (table 0 and these) and the texture region starts at table 32's address, 32 * 20H.
#define SCENE_CMDT_COUNT	31
#define SCENE_TEXTURE_VRAM	0x400

// The characters: one a colour, SCENE_CHAR_WIDTH x SCENE_CHAR_HEIGHT dots of colour mode 5 (RGB, 16 bits a dot,
// ST-013-R3 §6.4, p. 99), every dot the colour's word, one after another from SCENE_TEXTURE_VRAM, each on 20H
// bytes (§6.5, p. 103). The words have the MSB set (RGB) and are not 7FFFH, the end code (§6.3, p. 96).
#define SCENE_CHAR_WIDTH	32
#define SCENE_CHAR_HEIGHT	32
#define SCENE_CHAR_BYTES	0x800
#define SCENE_COLOR_COUNT	4
// Red, green, blue and yellow, 0BBBBBGGGGGRRRRR with the MSB set (ST-013-R3 Table 6.3, p. 98).
static const uint16_t scene_colors[] = { 0x801F, 0x83E0, 0xFC00, 0x83FF };

// Each sprite's draw mode, CMDPMOD (§6.3, p. 79): user clipping on with the inside drawn (Clip 1, Cmod 0, bits
// 10-9 = 10B, p. 84), end codes and transparent dots off (ECD and SPD 1, bits 7-6), colour mode 5 (bits 5-3),
// replace (bits 2-0).
#define SCENE_PMOD		0x04E8

// The windows, in the order they are opened: the user clip's upper-left and lower-right corners in frame buffer
// coordinates (§7.2, p. 112), the local coordinates (§7.3, p. 116) and the far limit (65535: none). Both clips
// are inside the system clip and apart.
#define SCENE_WINDOW_FIELDS	7
static const int32_t scene_windows[] = {
	16, 16, 143, 111, 40, 30, 50,
	176, 112, 303, 207, 200, 120, 65535
};

// The sprites, in the order they are added: their window, the upper-left corner in local coordinates, their
// colour and their depth. Each is a normal sprite of the whole character (§7.4, p. 118), so in the frame buffer it
// covers SCENE_CHAR_WIDTH x SCENE_CHAR_HEIGHT dots from the corner plus the window's local coordinates (§7.3, p.
// 117). Window 0's: added nearest first, so the sort moves them; one crosses the clip's upper-left corner, two its
// lower-right, overlapping; the yellow one is past the far limit (60 > 50) and inside the clip. Window 1's: one
// across each corner of its clip, two of equal depth overlapping (the later one is drawn over), and a blue one
// inside window 0's clip and outside its own.
#define SCENE_SPRITE_FIELDS	5
static const int32_t scene_sprites[] = {
	0, 80, 60, 1, 10,
	0, -40, -30, 0, 20,
	0, 70, 50, 2, 30,
	0, 20, 20, 3, 60,
	1, -40, -24, 1, 5,
	1, -24, -8, 2, 5,
	1, -150, -80, 2, 6,
	1, 88, 72, 0, 7
};

// The calls that must be refused (DRAW_LIST_MODE_REFUSE), between window 0's sprites and window 1's opening: a
// sprite with X 1024, one past the vertex's -1024..1023 (§6.7, p. 105), a line whose second end has it, and a window
// whose clip ends at X 320, outside the system clip (§7.2, p. 113).
#define SCENE_BAD_X		1024
#define SCENE_BAD_DEPTH		1
#define SCENE_BAD_CLIP_X	320

// The fill: after window 1's sprites, this sprite again until the list refuses it, full. Its corner puts it at the
// frame buffer's (0, 0), outside window 1's clip and across window 0's upper-left corner. SCENE_FILL_MAX bounds the
// loop of a list that never refuses.
#define SCENE_FILL_X		-200
#define SCENE_FILL_Y		-120
#define SCENE_FILL_COLOR	3
#define SCENE_FILL_DEPTH	0
#define SCENE_FILL_MAX		64

// Where the program leaves the calls' results each frame, in VDP1 VRAM after the characters, a word each:
// SCENE_RESULT_MAGIC, the calls' returns as bits (bit n the n-th call: window 0's opening, its sprites, the
// refused sprite, the refused line, the refused window, window 1's opening, its sprites), the fill's sprites added, the calls
// refused (draw_list_refused_get), the tables in the list (draw_list_count_get) and its capacity.
#define SCENE_RESULT_VRAM	0x2400
#define SCENE_RESULT_MAGIC	0x5752

// The back screen under every dot no sprite draws: blue 16 with the MSB set, RGB1555(1, 0, 0, 16), draw_list_heap's.
#define SCENE_BACK_COLOR	0xC000

#endif /* DRAW_LIST_WINDOWS_SCENE_H */
