/**
 *    Name:         mesh_cost.h
 *    Description:  What a model costs a game, worked out while it is converted (#1050): the memory, and for each frame, from the
 *                  side --view says, the VDP1's commands, dots and time and the master SH-2's time. satasset mesh prints it
 *                  and stops at a budget; the model editor calls model_cost (model.h) for the same figures.
 *    Version:      0.1.0
 *    Created:      27-12-2026
 *    Author:       Sebastian Toyos
 *
 *    A figure is here because something was measured, and mesh_cost.c names what. MESH_COST_UNKNOWN is the value of one that has
 *    no measurement: it is shown as not known, never as a guess.
 */

#ifndef SATASSET_MESH_COST_H
#define SATASSET_MESH_COST_H

#include <stdint.h>

#include "mesh_view.h"

#ifdef __cplusplus
extern "C" {
#endif

#define MESH_COST_UNKNOWN (-1.0)

// A frame drawn one way: libmic3d's usual one, or from its list (--fixed).
typedef struct {
	int commands;         // the VDP1's, at the place below; -1 when there is no such way
	int commands_most;    // and from the place that has the most of them
	int polygons;         // of commands, the ones with no character: the light is worked out for them alone
	long dots;            // written: one covered twice counts twice
	double vdp1_ms;
	double master_ms;     // the master SH-2 alone, with both it is MESH_COST_UNKNOWN: how the slave shares isn't modelled
	double split_ms;
	long wrong;           // of a list: the dots that aren't the nearest face's
} MeshCostWay;

// From the place of the view where it takes the VDP1 longest.
typedef struct {
	double distance, height, turn;
	MeshCostWay usual;
	MeshCostWay listed;
} MeshCostFrame;

typedef struct {
	int points;
	int faces;            // of the model, the ones a frame shows are its commands
	int frame_count;      // 1 for a still model
	int viewed;           // there was a --view: the frames have what they cost
	int fixed;            // and --fixed: they have lists
	int lights;           // the view's
	long data_bytes;      // the model's arrays, in the program or in a file it reads: work RAM
	long vectors_bytes;   // what an animated model's frame is worked out in, one for all the models of a scene
	long vram_bytes;      // VDP1 VRAM: the characters and the lookup and Gouraud tables
	long commands_bytes;  // and the command tables of the frame with the most, for a list; two lists take twice
	long cram_bytes;      // colour RAM: the palette
	MeshCostFrame *frames;
	int worst_vdp1;       // the frame that takes each longest, the way the program draws it: from its list with --fixed
	int worst_master;
	int worst_commands;
} MeshCost;

// The most a model may take; 0 is no limit.
typedef struct {
	int faces;
	double ms;            // of the VDP1 or of the master, each alone: they work at the same time
} MeshBudget;

// The master's time for a frame, in milliseconds: the points and faces of the model, the ones drawn, the ones of those
// that are lit and the ones with a character, and, of an animated one, how many vectors are worked
// out for it, points and normals (0 for a still one).
double mesh_cost_master(int points, int faces, int commands, int lit, int characters, int vectors, int listed);

// The VDP1's time in milliseconds, from what vdp1_quad.h counts.
double mesh_cost_vdp1(int64_t time);

// Fills a frame from what mesh_view_cost says of it; listed is NULL without --fixed. cost has its counts already.
void mesh_cost_frame(MeshCost *cost, int frame, const MeshViewCost *usual, const MeshViewCost *listed, int frame_points,
	int frame_normals);

// The worst frames, once every frame is filled.
void mesh_cost_worst(MeshCost *cost);

// The way the program draws a frame.
const MeshCostWay *mesh_cost_way(const MeshCost *cost, int frame);

// Prints it, path in front of each line.
void mesh_cost_print(const MeshCost *cost, const char *path);

// Writes it as JSON. 0, or 1 with the reason on stderr.
int mesh_cost_write(const MeshCost *cost, const char *path, const char *model);

// 0 when the model is in the budget; 1 with the frame and its figures on stderr.
int mesh_cost_over(const MeshCost *cost, const MeshBudget *budget, const char *path);

void mesh_cost_free(MeshCost *cost);

#ifdef __cplusplus
}
#endif

#endif
