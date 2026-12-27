/**
 *    Name:         mesh_view.h
 *    Description:  Where a model is seen from (#1048): the file satasset mesh's --view takes, the pictures the VDP1 makes of
 *                  the model from there, and the faces those need in the order that draws them right. mesh_view.c says the
 *                  file's format and how each is worked out.
 *    Version:      0.2.0
 *    Created:      26-12-2026
 *    Modified:     27-12-2026 (0.2.0: mesh_view_project, #1051); 27-12-2026 (0.1.1: the faces from the place that has the most, and the polygons, #1050)
 *    Author:       Sebastian Toyos
 */

#ifndef SATASSET_MESH_VIEW_H
#define SATASSET_MESH_VIEW_H

#include <stdint.h>

#define MESH_VIEW_CORNERS 4
#define MESH_VIEW_LIGHTS 3

typedef struct {
	int32_t dir[3];       // the way the light goes, in the model's axes, one long in fix16
	int color[3];         // each channel, 0 to 31
} MeshViewLight;

// The camera goes round the model's Y axis: its distance from it, its height and its turn, from +Z to +X, each from the
// first to the second; in units and degrees.
typedef struct {
	double distance[2];
	double height[2];
	double turn[2];
	int steps;            // the places looked at along each of those that isn't one value
	double target[3];     // what the camera looks at, the model's own middle when targeted is 0
	int targeted;
	double screen;        // how far the screen is from the eye, in dots, which are units there
	MeshViewLight lights[MESH_VIEW_LIGHTS];
	int light_count;
} MeshView;

// A frame of the model as it is drawn: its points in fix16, and each face's corners, character's width (0 for a polygon),
// lookup table and Gouraud table (vdp1_quad.h).
typedef struct {
	const int32_t *points;
	int point_count;
	const uint16_t (*corners)[MESH_VIEW_CORNERS];
	const int *widths;
	const uint8_t *lookups;
	const uint8_t *gourauds;
	int face_count;
} MeshViewFrame;

// What the VDP1 draws from one place: the commands, the dots walked and the time (vdp1_quad.h), and, for a list, the dots
// that aren't the exact picture's. The place is the range's values, the eye they make and the point it looks at.
typedef struct {
	int faces;
	int faces_most;       // and from the place that has the most
	int polygons;         // of faces, the ones with no character, which are the ones a light changes
	long dots;
	int64_t time;
	long wrong;
	double distance, height, turn;
	double eye[3], target[3];
} MeshViewCost;

// A frame's list: its faces, the first drawn first, and what it costs. The caller frees faces.
typedef struct {
	int *faces;
	int count;
	int rings;            // faces drawn when one they cover was still to come: no order is right for all of them
	int places;           // how many places were looked at
	long picture;         // the dots of the exact pictures, of all the places
	long wrong;           // and the ones the list has otherwise
	MeshViewCost worst;   // the place with the most wrong
	MeshViewCost most;    // the place that takes the VDP1 longest
} MeshViewList;

// Reads the file. 0, or 1 with the reason and its line on stderr.
int mesh_view_read(const char *path, MeshView *view);

// What libmic3d's own way of drawing the frame costs from the place of the range where it takes the VDP1 longest: the faces
// that look at the camera, whole. list is the frame's, or NULL, and listed what it costs from that same place. 0, or 1 with
// the reason on stderr.
int mesh_view_cost(const MeshView *view, const char *path, const MeshViewFrame *frame, MeshViewCost *most,
	const MeshViewList *list, MeshViewCost *listed);

// Where a point of the model, in its units, is seen from the place a cost has: the dots right and down of the screen's middle,
// whole ones where the VDP1 has a corner, and the distance ahead of the eye.
void mesh_view_project(const MeshView *view, const MeshViewCost *from, const double *point, double *seen);

// The faces that have a dot in the exact picture from any of the places, in the order that leaves the fewest dots wrong.
// 0, or 1 with the reason on stderr.
int mesh_view_list(const MeshView *view, const char *path, const MeshViewFrame *frame, MeshViewList *list);

// A polygon's colour word lit by the view's lights, as libmic3d's flat lighting does it: normal, the face's in fix16.
uint16_t mesh_view_shade(const MeshView *view, const int32_t *normal, uint16_t color);

#endif
