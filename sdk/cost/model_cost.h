/**
 *    Name:         model_cost.h
 *    Description:  The record model_cost.c's disc leaves in VDP2 VRAM, one #define a value, for it and for
 *                  sdk/tests/model_cost.py, which reads this file.
 *    Version:      0.1.0
 *    Created:      26-12-2026
 *    Author:       Sebastian Toyos
 */

#ifndef MODEL_COST_H
#define MODEL_COST_H

// The ways each frame is drawn: libmic3d's own with the master alone, the same split between the two SH-2s, and the list
// of a model converted with FIXED.
#define COST_WAY_MASTER		0
#define COST_WAY_SPLIT		1
#define COST_WAY_FIXED		2
#define COST_WAYS		3
// Each figure is the median of so many drawings of the frame.
#define COST_PASSES		3
// The most frames that are measured: the record's room.
#define COST_FRAMES_MAX		256

// The screen the model is drawn on.
#define COST_WIDTH		352
#define COST_HEIGHT		224

// 32-bit words, big-endian, from COST_RECORD_OFFSET of VDP2 VRAM (bank A0, which no screen reads here), where --dump
// writes them as vdp2-vram.bin. COST_W_DONE is written last.
#define COST_RECORD_OFFSET	0
#define COST_MAGIC		0x434F5354UL	// "COST"
#define COST_DONE		0x444F4E45UL	// "DONE"
#define COST_W_MAGIC		0
#define COST_W_DONE		1
#define COST_W_CLOCK		2		// cpu_perf_clock_t
#define COST_W_CLOCK_DIV	3		// TCR's CKS1-0 of the ticks: 8 cycles a tick at 0
#define COST_W_FRAMES		4
#define COST_W_WAYS		5		// a bit each
#define COST_W_POINTS		6
#define COST_W_FACES		7
// What a list with no model in it takes, which is off every row: the master's render_end, and the VDP1's drawing of the
// tables libmic3d puts before a model and of the rows the V blank's erase doesn't reach.
#define COST_W_EMPTY_MASTER	8
#define COST_W_EMPTY_VDP1	9
#define COST_W_ROWS		16
// Then the rows: for each frame COST_WAYS rows of COST_ROW_WORDS words.
#define COST_ROW_WORDS		8
#define COST_ROW_MASTER		0
#define COST_ROW_SLAVE		1
#define COST_ROW_VDP1		2
#define COST_ROW_UNSURE		3		// the drawings whose VDP1 time libmeter wasn't sure of
#define COST_ROW_COMMANDS	4
#define COST_ROW_DOTS		5		// of the picture that have the model on them
#define COST_ROW_OTHER		6		// of the picture that aren't as COST_WAY_MASTER's

#endif /* !MODEL_COST_H */
