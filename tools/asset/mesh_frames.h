/**
 *    Name:         mesh_frames.h
 *    Description:  A model animated by its points (#1047): the points that are one in every frame, and their numbers in 8
 *                  or 16 bits (mesh_frames.c). model.c reads the frames and writes them.
 *    Version:      0.1.0
 *    Created:      26-12-2026
 *    Modified:     26-12-2026
 *    Author:       Sebastian Toyos
 */

#ifndef SATASSET_MESH_FRAMES_H
#define SATASSET_MESH_FRAMES_H

#include <stdint.h>

// How a frame's coordinates are written, an axis: offset + step * n, n a signed number of bytes bytes, all in fix16.
typedef struct {
	int32_t offset[3];
	int32_t step[3];
	int bytes;            // 1 or 2
} MeshFramesScale;

// Gives each of count corners, width numbers each in values, the number of its point: corners whose numbers are all equal
// are one, and the points are numbered as they come. Returns how many there are, -1 with no memory.
int mesh_frames_join(const double *values, int count, int width, int *number);

// The scale for count vectors, x, y and z in fix16: each axis at the finest step its numbers reach, exact when they can
// be. Returns the farthest a coordinate comes back from where it was, in fix16 steps.
int32_t mesh_frames_scale(const int32_t *vectors, int count, int bytes, MeshFramesScale *scale);

// A coordinate of axis k as its number, and back.
int mesh_frames_pack(const MeshFramesScale *scale, int k, int32_t value);
int32_t mesh_frames_unpack(const MeshFramesScale *scale, int k, int number);

// A component of a normal, -1 to 1 in fix16, as a number of 1 byte, 64 to one, or 2, 16384 to one: what libmic3d's frames.c
// takes it back from.
int mesh_frames_normal_pack(int32_t value, int bytes);

#endif
