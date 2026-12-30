/**
 *    Name:         mesh_bake.h
 *    Description:  A character of a face's own, drawn from the picture its triangles map (#699): for model.c's --bake
 *                  (mesh_bake.c says how).
 *    Version:      0.1.0
 *    Created:      29-12-2026
 *    Author:       Sebastian Toyos
 */

#ifndef SATASSET_MESH_BAKE_H
#define SATASSET_MESH_BAKE_H

#include <stdint.h>

#include "mesh_opt.h"

#define MESH_BAKE_HALF 3

// A face to draw: its corners from A, D at C for a triangle, and its triangles, one or two: which corners each has, and
// where they are in the picture, in its dots from its upper left.
typedef struct {
	double corners[MESH_OPT_CORNERS][3];
	int halves[2][MESH_BAKE_HALF];
	double dots[2][MESH_BAKE_HALF][2];
	int half_count;
	double lengths[MESH_OPT_CORNERS];    // of the edges from each corner to the next, the longest of every frame; C to D 0
} MeshBakeFace;

// The size of the face's character, and how many corners it is turned by to have it: density is its dots a unit at most, 0
// for the picture's own.
void mesh_bake_size(const MeshBakeFace *face, double density, int *turn, int *w, int *h);

// Turns the face: its corner turn is A from here on.
void mesh_bake_turn(MeshBakeFace *face, int turn);

// The character's dots, w by h, from a picture of RGB words.
void mesh_bake_dots(const MeshBakeFace *face, const uint16_t *words, int picture_w, int picture_h, int w, int h,
	uint16_t *out);

#endif
