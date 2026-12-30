/**
 *    Name:         mesh_opt.h
 *    Description:  A model in fewer VDP1 commands (#699): pairs of triangles into quads, adjacent flat quads of one plane
 *                  into larger ones, and the faces in an order whose neighbours share points and characters. For model.c,
 *                  which reads the model and writes the mesh (mesh_opt.c says the rules and their limits).
 *    Version:      0.4.0
 *    Created:      24-12-2026
 *    Modified:     29-12-2026 (0.4.0: pairs whose character is drawn for them, --bake, #699)
 *                  26-12-2026 (0.3.0: which faces a face was made of, for the model editor, #1049)
 *                  24-12-2026 (0.2.0: the corners' colours, #957)
 *    Author:       Sebastian Toyos
 */

#ifndef SATASSET_MESH_OPT_H
#define SATASSET_MESH_OPT_H

#include <stdint.h>

#define MESH_OPT_CORNERS 4

// How far a face is taken (--optimize): as the model has it, paired, or paired and merged.
#define MESH_OPT_NONE 0
#define MESH_OPT_PAIR 1
#define MESH_OPT_MERGE 2

// The most a textured pair's picture may move from where its two triangles put it, in dots of the picture (--warp).
#define MESH_OPT_WARP 0.5

// The most degrees two textured triangles may be bent by to be one quad with a character of its own (--bake-bend).
#define MESH_OPT_BAKE_BEND 20.0

// Why a triangle has no partner, the farthest any of its neighbours got: model.c says it of a textured one.
typedef enum {
	MESH_OPT_ALONE,          // no triangle of its material on the other side of an edge
	MESH_OPT_BENT,           // the two are not in one plane
	MESH_OPT_CONCAVE,        // their outline is not a convex quad
	MESH_OPT_LIT,            // the two have other colours on the edge they share
	MESH_OPT_NO_RECTANGLE,   // their texture coordinates are no rectangle's
	MESH_OPT_WARPED,         // the picture would move more than the limit
	MESH_OPT_TAKEN,          // the partner it had went with another
	MESH_OPT_FIXED           // it is to stay as it is
} MeshOptReason;

// The points: position and, when normals isn't NULL, normal, three doubles each; and the texture coordinates, two each,
// across the picture and up or down it, 0 to 1.
typedef struct {
	const double *positions;
	const double *normals;
	int count;
	const double *coords;
	const double *frames;    // of a model animated by its points (#1047), the positions of its frames after the first, a
	int frame_count;         // frame after another: a pair must be one in every frame. NULL and 0 for a still one
} MeshOptPoints;

// A face of three or four corners, counterclockwise from its front. material tells which may go together. The rest is
// this module's.
typedef struct {
	int corners[MESH_OPT_CORNERS];
	int count;
	int material;
	int level;               // MESH_OPT_*
	int textured;
	int coords[MESH_OPT_CORNERS];         // each corner's texture coordinate: textured ones only
	uint32_t colors[MESH_OPT_CORNERS];    // each corner's colour, any numbers that say which are the same; D repeats C
	int size[2];             // and its picture's dots, across and down
	int slot;                // a textured face's character, once it has one: for mesh_opt_order
	int source;              // the model's face, for the caller's messages
	int fixed;               // it is as a person decided: not paired nor merged, but put in the order (#1049)
	double limit;            // how far its picture may move in a pair, in place of the model's warp; less than 0 for that
	int part;                // its place in ring, which goes round the faces one was made of: ring[part] is the next one's,
	int *ring;               // the caller's, each its own to begin with. NULL when nobody asks
	int problem;             // the caller's
	int baked;               // a pair whose texture coordinates are no rectangle's: its character is to be drawn (mesh_bake.c),
	int halves[2][3];        // from its two triangles: the corners each has, and its own texture coordinates there
	int half_coords[2][3];
	int bake;                // the caller's

	int merged;              // the paired faces it is made of
	int removed;
	MeshOptReason reason;    // of a triangle left alone
	double warp;             // and how far the picture would have moved, for MESH_OPT_WARPED
	double plane[4];         // the direction its faces' planes are within a sine of, and that sine
	double light[4];         // the same of its corners' normals
} MeshOptFace;

// Whether four texture coordinates, going round a quad, are the corners of a rectangle the VDP1 draws.
typedef int (*MeshOptRectangle)(const void *context, const MeshOptFace *quad);

// Pairs the triangles that may; the faces stay in the order of the first one of each pair. bake is the sine two textured
// triangles whose picture is no rectangle may be bent by to be paired as well, less than 0 for none. Returns the pairs made,
// -1 with no memory.
int mesh_opt_pair(const MeshOptPoints *points, MeshOptFace *faces, int *count, double warp, double bake,
	MeshOptRectangle rectangle, const void *context);

// Merges the flat faces that may, up to the limit mesh_opt.c states. Returns the faces it took away, -1 with no memory.
int mesh_opt_merge(const MeshOptPoints *points, MeshOptFace *faces, int *count);

// Puts each run of faces of one material in the order that shares most from one to the next. Returns 0, or -1 with no
// memory.
int mesh_opt_order(const MeshOptPoints *points, MeshOptFace *faces, int count);

#endif
