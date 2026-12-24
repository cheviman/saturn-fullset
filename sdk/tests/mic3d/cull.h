/**
 *    Name:         cull.h
 *    Description:  What cull.c and cull.py share (#870): the steps of libmic3d's cull test, each drawn with the
 *                  cull and without it, and the record the disc leaves in VDP2 VRAM.
 *    Version:      0.1.0
 *    Created:      24-12-2026
 *    Author:       Sebastian Toyos
 */

#ifndef MIC3D_CULL_TEST_H
#define MIC3D_CULL_TEST_H

// The scene of a step: CULL_MESHES meshes of CULL_POINTS points at random in a box, CULL_FACES faces over them, seen
// from both sides, so a face goes missing only for where it is. Each step has its own camera (one in four
// orthographic), field of view, near and far levels and places, and each mesh its own matrix, of the step's kind
// (step % CULL_KINDS): a rotation, one scaled, one stretched along two axes, or one that shears.
#define CULL_MESHES		24
#define CULL_POINTS		12
#define CULL_FACES		10
#define CULL_STEPS		400
#define CULL_SORT_LISTS		256
// The seed of the steps' random numbers (xorshift32).
#define CULL_SEED		0x870C0DE5UL
// The most an extent of a mesh's box is, in units, and where its middle can be from its axes' origin: a sphere's
// centre isn't the origin.
#define CULL_EXTENT_MAX		40
#define CULL_OFFSET_MAX		30

// The record, in VDP2 VRAM bank B0 (dual.h's place: dbgio's text is in bank B1): longwords, big-endian.
//	CULL_W_STEPS		the steps drawn
//	CULL_W_DIFFERENT	the steps whose list with the cull isn't the one without it
//	CULL_W_FIRST		the first of them, CULL_STEPS when none
//	CULL_W_COMMANDS		the commands of every step's list, without the cull
//	CULL_W_MESHES		the meshes given (render_mesh_stats_get), with the cull
//	CULL_W_CULLED		of them, the ones it left out
//	CULL_W_CULLED_NONE	the meshes left out with RENDER_CULL_NONE: must be 0
//	CULL_W_POINTS		the points transformed with the cull
//	CULL_W_POINTS_NONE	and without it
//	CULL_W_BOUND_WRONG	the meshes whose sphere (mesh_bound_make) leaves out one of their points: must be 0
//	CULL_W_KIND_CULLED	of the culled, by the kind of the step's matrices: CULL_KINDS words
//	CULL_W_DONE		CULL_DONE, written last
#define CULL_RECORD_OFFSET	0x5F000
#define CULL_KINDS		4
#define CULL_W_STEPS		0
#define CULL_W_DIFFERENT	1
#define CULL_W_FIRST		2
#define CULL_W_COMMANDS		3
#define CULL_W_MESHES		4
#define CULL_W_CULLED		5
#define CULL_W_CULLED_NONE	6
#define CULL_W_POINTS		7
#define CULL_W_POINTS_NONE	8
#define CULL_W_BOUND_WRONG	9
#define CULL_W_KIND_CULLED	10
#define CULL_W_DONE		14
#define CULL_RECORD_WORDS	15
#define CULL_DONE		0x43554C4CUL	/* "CULL" */

// The display modes the discs draw in (MIC3D_CULL_MODE): 352x224; 320x448 in double-density interlace, whose rows
// are half as tall; and 640x224, whose dots are half as wide, in an 8-bit frame buffer.
#define CULL_MODE_NORMAL	0
#define CULL_MODE_INTERLACE	1
#define CULL_MODE_HIRES		2

// mic3d_cull_control's spheres: this many eighths of the right radius.
#define CULL_CONTROL_EIGHTHS	6

// FNV-1a's 32-bit offset basis and prime (dual.h's); libmic3d's fixed tables before the list, of eight longwords (render.c,
// ORDER_INDEX), and the one whose first longword calls the list (ORDER_SUBR_INDEX): what is hashed is that call and the
// list. The rest of that table is the clear polygon, which double-density interlace moves each field.
#define CULL_FNV_OFFSET		0x811C9DC5UL
#define CULL_FNV_PRIME		0x01000193UL
#define CULL_FIXED_TABLES	4
#define CULL_SUBR_TABLE		2
#define CULL_CMDT_WORDS		8

#endif /* !MIC3D_CULL_TEST_H */
