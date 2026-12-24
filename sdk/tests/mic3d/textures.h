/**
 *    Name:         textures.h
 *    Description:  What libmic3d's texture set test disc (#700) and its check, textures.py, agree on: a wall of
 *                  pictures that together don't fit VDP1 VRAM, the camera's path along it, and the record left in VDP2
 *                  VRAM.
 *    Version:      0.1.0
 *    Created:      24-12-2026
 *    Author:       Sebastian Toyos
 */

#ifndef MIC3D_TEXTURES_TEST_H
#define MIC3D_TEXTURES_TEST_H

// The pictures: TEXTURES_COLUMNS by TEXTURES_ROWS quads, each with a picture of its own of TEXTURES_SIDE dots a side in
// 16-bit colour, TEXTURES_BYTES. All of them are 768 KB, and VDP1 VRAM's textures have 431 (vdp1/vram.h's default
// partition). One in TEXTURES_HIGH_EACH is in high work RAM, where the DMA takes it, and the rest in low work RAM.
#define TEXTURES_COLUMNS	12
#define TEXTURES_ROWS		8
#define TEXTURES_COUNT		96
#define TEXTURES_SIDE		64
#define TEXTURES_BYTES		8192
#define TEXTURES_HIGH_EACH	8
#define TEXTURES_HIGH_COUNT	12
#define TEXTURES_UPLOAD_MAX	32768

// Each quad is TEXTURES_HALF units from its middle to its sides, TEXTURES_STEP from the next one.
#define TEXTURES_HALF		10
#define TEXTURES_STEP		22

// The path, in frames. TEXTURES_PATH of them go from TEXTURES_NEAR units off the wall's left end to TEXTURES_FAR off
// its middle, where all of it is on the screen; TEXTURES_HOLD stay there; and in TEXTURES_FRONT the first row is at
// half that distance, so its pictures cover four times as much and must be the whole ones.
#define TEXTURES_PATH		64
#define TEXTURES_HOLD		48
#define TEXTURES_FRONT		48
#define TEXTURES_FRAMES		160
#define TEXTURES_NEAR		40
#define TEXTURES_FAR		150
#define TEXTURES_FOV_DEGREES	90
// render_far_level_set's: 8 times the view distance.
#define TEXTURES_SORT_FAR	3
#define TEXTURES_SORT_LISTS	256
// The words of a picture that are read back in each frame, over all of it.
#define TEXTURES_PROBES		16

// The record, in VDP2 VRAM bank B0 (dual.h's place: dbgio's text is in bank B1): longwords, big-endian. A row a frame:
// texture_set_stats_t's figures; the pictures of the first row drawn small; the ones whose dots in VDP1 VRAM weren't
// their own, in the frame's list and, once the next frame had loaded its own, in that list again; the list's hash; and
// the microseconds from texture_set_frame_begin() to texture_set_frame_load()'s end, the CPU's copies included.
#define TEXTURES_RECORD_OFFSET	0x5E000
#define TEXTURES_W_FRAMES	0
#define TEXTURES_W_DONE		1
#define TEXTURES_W_ROWS		2
#define TEXTURES_R_NEEDED	0
#define TEXTURES_R_RESIDENT	1
#define TEXTURES_R_LOADED	2
#define TEXTURES_R_BYTES	3
#define TEXTURES_R_EVICTED	4
#define TEXTURES_R_SMALL	5
#define TEXTURES_R_DELAYED	6
#define TEXTURES_R_NO_ROOM	7
#define TEXTURES_R_USED		8
#define TEXTURES_R_FRONT_SMALL	9
#define TEXTURES_R_WRONG	10
#define TEXTURES_R_WRONG_LAST	11
#define TEXTURES_R_HASH		12
#define TEXTURES_R_CHOICE_US	13
#define TEXTURES_ROW_WORDS	14
#define TEXTURES_DONE		0x54585452UL	/* "TXTR" */

// cull.h's: FNV-1a over the list and the longword that calls it.
#define TEXTURES_FNV_OFFSET	0x811C9DC5UL
#define TEXTURES_FNV_PRIME	0x01000193UL
#define TEXTURES_FIXED_TABLES	4
#define TEXTURES_SUBR_TABLE	2
#define TEXTURES_CMDT_WORDS	8

#endif /* !MIC3D_TEXTURES_TEST_H */
