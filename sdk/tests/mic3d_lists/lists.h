/**
 *    Name:         lists.h
 *    Description:  libmic3d's two lists' discs and record (#1142): shared by main.c and sdk/tests/mic3d_lists.py, which
 *                  parses this file.
 *    Version:      0.1.0
 *    Created:      28-12-2026
 *    Author:       Sebastian Toyos
 */

#ifndef LISTS_H
#define LISTS_H

// ---------- The discs ----------
// ML_DISC_ONE		one list, the loop that waits for the change before render_end(), as before #1142.
// ML_DISC_TWO		render_two_lists_set(), and no wait before render_end().
// ML_DISC_LONG		two lists and one command more than a half of the region holds.
// ML_DISC_AUTO		two lists in the automatic interval.
// ML_DISC_DOUBLE	two lists in double-density interlace.
#define ML_DISC_ONE		0
#define ML_DISC_TWO		1
#define ML_DISC_LONG		2
#define ML_DISC_AUTO		3
#define ML_DISC_DOUBLE		4
// ML_DISC_SPLIT	two lists, render_list_send() and render_list_call() in the VBLANK-OUT, unlit.
// ML_DISC_UNLIT	ML_DISC_TWO unlit: what ML_DISC_SPLIT's pictures and time are compared with.
#define ML_DISC_SPLIT		5
#define ML_DISC_UNLIT		6

// The screen, libmic3d's origin its centre
#define ML_SCREEN_WIDTH		320
#define ML_SCREEN_HEIGHT	224

// A frame's commands: ML_BIG polygons over the whole screen, which are what the VDP1 takes most of its time on, then
// small ones in ML_COLUMNS columns of ML_PITCH dots, each ML_SIDE dots a side, all in colours of the frame's, and a lit
// mesh of ML_MESH_FACES faces whose Gouraud tables change every frame. With the mesh's faces they are all a half of
// Janus's default command tables holds (2048, less libmic3d's preamble and end of 4 tables, in two halves).
#define ML_HALF			1022
#define ML_BIG			4
#define ML_MESH_SIDE		4
#define ML_MESH_FACES		(ML_MESH_SIDE * ML_MESH_SIDE)
#define ML_COMMANDS		(ML_HALF - ML_MESH_FACES)
#define ML_COLUMNS		40
#define ML_PITCH		8
#define ML_SIDE			6
// The first frames' line isn't counted: the loop isn't going yet
#define ML_SKIP			4

// ---------- The record ----------
// In VDP2 VRAM at ML_RECORD_OFFSET (from VRAM's start, as the emulator's --dump writes it), 32-bit words, big-endian.
#define ML_RECORD_OFFSET	0x5C000
// "MLST" first and "DONE" last, so a record cut short has no done mark.
#define ML_MAGIC		0x4D4C5354
#define ML_DONE			0x444F4E45

#define ML_W_MAGIC		0
#define ML_W_DISC		1
#define ML_W_FRAMES		2	// frames drawn
#define ML_W_LINE_MIN		3	// the line vdp1_sync_render() returned at, the drawing just started
#define ML_W_LINE_MAX		4
#define ML_W_LINE_SUM		5
#define ML_W_FIELDS		6	// V-blank-ins from frame ML_SKIP's start to the last's
#define ML_W_CALLED_DRAWING	7	// render_end() calls with the list before still being drawn
#define ML_W_RETURNED_IDLE	8	// render_end() returns with no list being drawn
#define ML_W_SEND_MAX		9	// the FRT's ticks (phi/8) in render_end() or render_list_send(), the longest
#define ML_W_SEND_SUM		10
#define ML_W_DONE		11

#endif /* !LISTS_H */
