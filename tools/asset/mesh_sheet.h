/**
 *    Name:         mesh_sheet.h
 *    Description:  A sheet of pictures of a model for a person to judge its conversion by (#1051): the model as its file has it
 *                  beside what the VDP1 draws of the converted one, a row for each frame shown.
 *    Version:      0.1.0
 *    Created:      27-12-2026
 *    Author:       Sebastian Toyos
 */

#ifndef SATASSET_MESH_SHEET_H
#define SATASSET_MESH_SHEET_H

#include <stdint.h>

// A face as it is seen: its corners on the screen, each with its distance ahead of the eye, the place of its picture each
// shows, in dots, and its colour, RGB1555. words is NULL for a face of colours alone.
typedef struct {
	double corners[4][3];
	double coords[4][2];
	int count;            // 3 or 4
	const uint16_t *words;
	int w, h;
	uint16_t colors[4];   // with a picture they are the light on it: see lit
	int lit;              // the picture's dots take the colours over MESH_SHEET_WHITE, each channel
	int gouraud;          // of a VDP1's: the colour is colors[0], and entries are added to it or to the picture
	uint16_t entries[4];
} MeshSheetFace;

#define MESH_SHEET_WHITE 31

typedef struct {
	int columns, rows;
	int x, y, w, h;       // the part of the screen every picture shows, from its middle
	uint8_t *rgba;
} MeshSheet;

// A sheet of pictures, each of the w by h dots from x, y.
void mesh_sheet_new(MeshSheet *sheet, int columns, int rows, int x, int y, int w, int h);

// Into a picture, the faces as they are: each dot the nearest one's, its picture seen in perspective. Both their sides show.
void mesh_sheet_exact(MeshSheet *sheet, int column, int row, const MeshSheetFace *faces, int count);

// The same by the VDP1's lines, in the order given: a face over the ones before it.
void mesh_sheet_drawn(MeshSheet *sheet, int column, int row, const MeshSheetFace *faces, const int *order, int count);

// How many dots of two pictures of a row are not equal.
long mesh_sheet_apart(const MeshSheet *sheet, int row, int column, int other);

// Writes it as a PNG, each dot as four. 0, or 1 with the reason on stderr.
int mesh_sheet_write(const MeshSheet *sheet, const char *path);

void mesh_sheet_free(MeshSheet *sheet);

#endif
