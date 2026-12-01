/**
 *    Name:         replay.h
 *    Description:  What the cases sgl_list.py writes from spec/sgl/records/list_*.txt call (#18, #271): the calls
 *                  of each frame, and the comparison of VDP1's tables with the record
 *    Version:      0.1.0
 *    Created:      30-11-2026
 *    Modified:     30-11-2026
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

#define REPLAY_WORDS	15	/* a command's, CMDCTRL to CMDGRDA */

/* A command as the record gives it: the words of the mask are compared (bit k is word k). */
typedef struct {
	uint16_t mask;
	uint16_t words[REPLAY_WORDS];
} replay_command_t;

/* The texture table the records' program gave slInitSystem (sgl_list.py writes it from the records). */
extern TEXTURE replay_textures[];

/* A file of records: slInitSystem's window, near plane and matrix. */
void replay_file(const char *name);
/* After the file's cases: prints what was compared. */
void replay_file_end(void);

void replay_case(const char *name);
/* The two frames that draw nothing between two scenarios. */
void replay_quiet(void);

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

/* The quad of P and L, with this color: its own model (P), or the same one for every color (L). */
PDATA *replay_quad(uint32_t color);

/* The cases, written by sgl_list.py. */
void replay_cases(void);

#endif /* REPLAY_H */
