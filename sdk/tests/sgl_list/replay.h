/**
 *    Name:         replay.h
 *    Description:  What the cases sgl_list.py writes from spec/sgl/records/list_*.txt call (#18, #271): the calls
 *                  of each frame, and the comparison of VDP1's tables with the record
 *    Version:      0.3.0
 *    Created:      30-11-2026
 *    Modified:     02-12-2026 (0.2.0: slDispSpriteHV's turn read through the coordinate limits, #401)
 *                  07-12-2026 (0.3.0: each file's texture table, the 16 words compared, a program's start, #511;
 *                  DEGtoANG as the records use it, #506; replay_vram_last, #509)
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

/* DEGtoANG as the records use it, sgl_math's and sgl_registers.py's: the degrees times 65536 / 360, cut towards
 * zero. //? Its value is not in spec/ (interface.json doesn't have the macro, #256). For the records' 60, 90 and
 * 120 degrees, cut or rounded give the same half angle in slPerspective's steps of 8 (polygon.md): 1365, 2048 and
 * 2731. */
#define DEGtoANG(d)	((ANGLE)((d) * 65536.0 / 360.0))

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

/* The quad of P and L, with this color: its own model (P), or the same one for every color (L). */
PDATA *replay_quad(uint32_t color);

/* The cases, written by sgl_list.py. */
void replay_cases(void);

#endif /* REPLAY_H */
