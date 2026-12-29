/**
 *    Name:         replay.h
 *    Description:  What the cases sgl_list.py writes from spec/sgl/records/list_*.txt call (#18, #271): the calls
 *                  of each frame, and the comparison of VDP1's tables with the record
 *    Version:      0.4.0
 *    Created:      30-11-2026
 *    Modified:     02-12-2026 (0.2.0: slDispSpriteHV's turn read through the coordinate limits, #401)
 *                  07-12-2026 (0.3.0: each file's texture table, the 16 words compared, a program's start, #511;
 *                  DEGtoANG as the records use it, #506; replay_vram_last, #509)
 *                  15-12-2026 (0.4.0: replay_faces, each face its own model, and replay_vram_*, VDP1 VRAM's words
 *                  about slSetDepthTbl's tables, #543, #544, #545, #546; DEGtoANG is sl_def.h's, #546)
 *    Author:       Sebastian Toyos
 */

#ifndef REPLAY_H
#define REPLAY_H

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

#include <sgl.h>

/* toFIXED as the records use it (math.md: cut towards zero). */
#define toFIXED(a)	((FIXED)((a) * 65536.0))

#define REPLAY_WORDS	16	/* a command's, CMDCTRL to CMDGRDA, and the 16th, which the VDP1 doesn't read */

/* A command as the record gives it: the words of the mask are compared (bit k is word k). */
typedef struct {
	uint16_t mask;
	uint16_t words[REPLAY_WORDS];
} replay_command_t;

/* The texture table given to slInitSystem, which keeps it (system.md, "The texture table"): replay_file puts each
 * file's in it (sgl_list.py writes them from the records). */
extern TEXTURE replay_textures[];

/* A file of records: its texture table, slInitSystem's window, near plane and matrix, and SpriteBuf cleared. */
void replay_file(const char *name, const TEXTURE *textures, uint32_t count);
/* SpriteBuf as a program starts with it (work.c). */
void replay_work_clear(void);
/* SpriteBuf's words each holding its number from SpriteBuf's start, cut to 16 bits (sgl_list.py's write_halves). */
void replay_work_pattern(void);
/* A program of the records' starts (sgl_list.py's PROGRAM_STARTS): SpriteBuf cleared, slInitSystem's list. */
void replay_program_start(void);
/* The 16th word of count tables from first, as VDP1 VRAM holds it before a frame: mark | the table's number, or
 * 0 with a mark of 0 (sgl_list.py's write_vram). */
void replay_vram_last(uint32_t first, uint32_t count, uint16_t mark);
/* After the file's cases: prints what was compared. */
void replay_file_end(void);

void replay_case(const char *name);
/* The two frames that draw nothing between two scenarios. */
void replay_quiet(void);
/* slInitSystem's window, near plane and screen distance back. */
void replay_reset(void);

/* What a call returned, as a bool. */
void replay_returned(int value);
/* Ends the frame's calls: slSynch, and the list in VDP1 VRAM. */
void replay_frame(void);

/* The values returned since the last frame, as the record's text has them, then they are forgotten. */
void replay_returns(const char *expected, bool compared);
void replay_command(uint32_t table, const replay_command_t *expected);
void replay_end(uint32_t table);
/* The colors of the list's commands in its order, and END after them. */
void replay_colors(uint32_t count, const uint16_t *expected);

/* A call with one value changed. */
typedef int (*replay_call_t)(FIXED value);

/* count values from first on: the call must return 1 for the ones inside a run of runs (its first and last
 * value), and 0 for the others. */
void replay_sweep(replay_call_t call, FIXED first, FIXED step, uint32_t count, uint32_t runs, const FIXED (*run)[2]);
/* One value alone. */
void replay_value(replay_call_t call, FIXED value, int expected);

/* slDispSpriteHV's turn read as list_turns.txt and list_sines.txt were (#361, #271): one sprite at (x, y) with
 * this texture, scales, dir and z, whose x and y are moved by halving to the last value that returns 1 on each
 * side of each axis, the limits being limit_x and limit_y. */
void replay_turns_setup(uint16_t texno, FIXED scale_x, FIXED scale_y, uint16_t dir, FIXED z, FIXED limit_x,
    FIXED limit_y);
/* The cosine and the sine with their sign: on each axis one side shows the value and the other 0. */
void replay_turn(uint16_t angle, FIXED cosine, FIXED sine);
/* Their sizes: each limit less the last value that returns 1 on its far side. */
void replay_turn_sizes(uint16_t angle, FIXED cosine, FIXED sine);
/* Prints "TURN aaaa cosine sine" for every angle from 0001 to FFFF, as replay_turn reads them. */
void replay_turns_all(void);

/* What a face's ATTR has when it isn't replay_faces' usual one, and how it is drawn. */
typedef struct {
	uint16_t atrb;
	uint16_t gstb;
	uint16_t texno;
	uint16_t grda_mask;	/* the bits of CMDGRDA the record gives: the others aren't compared */
	bool flat;		/* slDispPolygon and not slPutPolygon */
} replay_face_own_t;

/* A face of the records that draw each face as its own model (list_projection, list_near_far, list_near_levels,
 * list_light_start, list_depth_tbl): a quad of four points, its normal and vertices 0 1 2 3, its ATTR's sort byte
 * and color with Dual_Plane, CL32KRGB and sprPolygon, drawn with slPushMatrix, slLoadMatrix(matrix) or the unit
 * matrix, slPutPolygon and slPopMatrix. expected's mask 0: the face has no command. */
typedef struct {
	FIXED points[4][3];
	FIXED normal[3];
	uint16_t sort;
	uint16_t color;
	const FIXED *matrix;	/* slLoadMatrix's 12 longwords, or NULL for the unit matrix */
	replay_command_t expected;
	const replay_face_own_t *own;	/* or NULL */
} replay_face_t;

/* One frame of count faces: each drawn, the frame, and then each face's command compared. With by_order false a
 * face's command is the one whose CMDCOLR is the face's color, and none for a face with none; with by_order true the
 * faces are all drawn and their commands are the frame's in the order they were drawn. END follows the commands.
 * With returned_one every slPutPolygon must return 1 (the records' heads say so where they printed it). */
void replay_faces(const replay_face_t *faces, uint32_t count, bool by_order, bool returned_one);

/* In a face's sort: Single_Plane in place of Dual_Plane. Above ATTR's sort byte. */
#define REPLAY_SINGLE_PLANE	0x0100

/* One frame of count faces, each drawn and returning 1, where what is compared is the list's order: before commands
 * come ahead of the first face's, and END follows count commands (list_near_key.txt's "key" lines, #1056). */
void replay_faces_before(const replay_face_t *faces, uint32_t count, uint32_t before);

/* The function replay_faces draws a face with that isn't flat: slPutPolygon at the start. REPLAY_POLYGON_X draws the
 * quad as an XPDATA with a normal (0, 0, -1) for each vertex and the light (0, 0, 1.0), REPLAY_POLYGON_X_GOURAUD with
 * UseGouraud and CL_Gouraud too and slInitGouraud's table (list_far_calls.txt's head, #1056). slPutPolygonX returns
 * nothing: returned_one is false for both. */
typedef enum {
	REPLAY_POLYGON,
	REPLAY_POLYGON_S,
	REPLAY_POLYGON_X,
	REPLAY_POLYGON_X_GOURAUD
} replay_function_t;
void replay_face_function(replay_function_t function);

/* VDP1 VRAM's words from first to last (byte offsets in VRAM, last not included) set to value. */
void replay_vram_fill(uint32_t first, uint32_t last, uint16_t value);
/* VDP1 VRAM's words from first to last: the count listed (offset and word, in order) must hold their word, and every
 * other one value. */
void replay_vram_words(uint32_t first, uint32_t last, uint16_t value, uint32_t count, const uint32_t (*listed)[2]);

/* A model's matrix, slTranslate(x, y, z) and slRotX(angle) after the unit one, as slGetMatrix gives it. */
void replay_matrix_turned(FIXED *matrix, FIXED x, FIXED y, FIXED z, ANGLE angle);

/* The quad of P and L, with this color: its own model (P), or the same one for every color (L). */
PDATA *replay_quad(uint32_t color);

/* The cases, written by sgl_list.py. */
void replay_cases(void);

#endif /* REPLAY_H */
