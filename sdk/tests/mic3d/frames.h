/**
 *    Name:         frames.h
 *    Description:  What frames.c and frames.py share (#1047): where the disc leaves what it counted, and what each row is
 *    Version:      0.1.0
 *    Created:      26-12-2026
 *    Author:       Sebastian Toyos
 */

#ifndef FRAMES_H
#define FRAMES_H

// The record, in VDP2 VRAM's bank A0, 32-bit words: FRAMES_DONE, then FRAMES_ROWS rows of
//	0	the lists compared
//	1	the commands of the still models' lists
//	2	the lists of another number of commands
//	3	the coordinates that differ
//	4	by how many dots at most
//	5	the other words that differ
//	6	the corners' colours that differ, of the lit rows' Gouraud tables
//	7	by how many of the 32 levels at most
#define FRAMES_RECORD_OFFSET 0x0
#define FRAMES_ROW_WORDS 8
#define FRAMES_DONE 0x4652414DUL

// The rows: how the frame and its still model are drawn. 16 bits a number and then 8, each unlit, lit flat and lit a point,
// and the 16 bits' lit flat on both CPUs; then half way between two frames, whose points and sphere are compared, not lists.
#define FRAMES_ROW_NAMES { "16 bits", "16 bits flat", "16 bits lit", "16 bits split", "8 bits", "8 bits flat", "8 bits lit", "between" }
#define FRAMES_ROWS 8

// After the rows, the master's FRT counts, the least of FRAMES_TIMES: a frame worked out in 16 bits, in 8, half way between
// two in 16, and a still model drawn, unlit.
#define FRAMES_COSTS 4
#define FRAMES_TIMES 8

#endif /* !FRAMES_H */
