/**
 *    Name:         instances.h
 *    Description:  What instances.c and instances.py share (#1156): where the disc leaves what it counted, and what each row
 *                  is.
 *    Version:      0.1.0
 *    Created:      29-12-2026
 *    Author:       Sebastian Toyos
 */

#ifndef INSTANCES_H
#define INSTANCES_H

// The record, in VDP2 VRAM's bank A0, 32-bit words: INSTANCES_DONE, then INSTANCES_ROWS rows of
//	0	the lists compared
//	1	the commands of the four calls' lists
//	2	the lists of another number of commands
//	3	the words of the command tables that differ
//	4	the words of the Gouraud tables that differ
#define INSTANCES_RECORD_OFFSET 0x0
#define INSTANCES_ROW_WORDS 5
#define INSTANCES_DONE 0x494E5354UL

// The rows: each way of drawing the list, lit flat and lit a point. "posted" is render_meshes_post, "xform"
// render_meshes_xform, with one CPU and with two.
#define INSTANCES_ROW_NAMES { "posted two flat", "posted one flat", "xform one flat", "xform two flat", \
	"posted two lit", "posted one lit", "xform one lit", "xform two lit" }
#define INSTANCES_ROWS 8
// Lists a row compares, one for each frame of the walker's animation.
#define INSTANCES_LISTS 8

#endif /* !INSTANCES_H */
