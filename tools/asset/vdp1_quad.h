/**
 *    Name:         vdp1_quad.h
 *    Description:  The dots the VDP1 walks to draw a quad and the time it takes, for a tool of the PC (#1048, #1050).
 *                  vdp1_quad.c says where both come from.
 *    Version:      0.1.0
 *    Created:      26-12-2026
 *    Author:       Sebastian Toyos
 */

#ifndef SATASSET_VDP1_QUAD_H
#define SATASSET_VDP1_QUAD_H

#include <stdint.h>

// A cycle of the VDP1's clock, the system's own, in the times.
#define VDP1_QUAD_CYCLE 10000

// A dot of the quad, in the order it is walked: one can come more than once. depth is the corners', a fraction of the way
// along an edge and of the way between two, which is right for what is a plane on the screen, as one over the distance is.
typedef void (*Vdp1QuadDot)(void *context, int x, int y, double depth);

typedef struct {
	long lines;
	long dots;            // walked, which is what takes time: some more than once, and a character's transparent ones
	int64_t time;         // of the part, its table included, in VDP1_QUAD_CYCLEths of a cycle
} Vdp1QuadWalk;

// Walks a quad of corners A to D wholly on the screen. width is its character's, 0 for a polygon; lookup, that it has a
// lookup table; gouraud, a Gouraud table. depths and dot may be NULL. Adds to walk.
void vdp1_quad_walk(const int (*corners)[2], const double *depths, int width, int lookup, int gouraud, Vdp1QuadDot dot,
	void *context, Vdp1QuadWalk *walk);

// What every command table takes to be read, a part or not, in VDP1_QUAD_CYCLEths of a cycle.
int64_t vdp1_table_time(void);

#endif
