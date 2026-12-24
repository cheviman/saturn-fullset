/**
 *    Name:         mesh_levels.h
 *    Description:  A model with fewer faces (#1015), for its levels of detail: one run that takes faces off the model, the
 *                  least missed first, stopped at each level's count. For model.c, which reads the model and writes the
 *                  meshes (mesh_levels.c says the method, what is kept and what is given up).
 *    Version:      0.1.0
 *    Created:      24-12-2026
 *    Author:       Sebastian Toyos
 */

#ifndef SATASSET_MESH_LEVELS_H
#define SATASSET_MESH_LEVELS_H

#include "mesh_opt.h"

// The most faces of a model the levels are made of: the run looks at every face for each one it takes off.
#define MESH_LEVELS_FACES 4096

typedef struct MeshLevels MeshLevels;

// A run over the model's faces, MESH_LEVELS_FACES at most, which are copied; the points must stay. A face of no area is
// left out. NULL with no memory.
MeshLevels *mesh_levels_new(const MeshOptPoints *points, const MeshOptFace *faces, int count);

// Takes faces off until there are most or fewer, or none can go. Returns how many are left, -1 with no memory.
int mesh_levels_reduce(MeshLevels *run, int most);

// The faces left, in the model's order, into out, which has room for as many as mesh_levels_reduce said.
void mesh_levels_faces(const MeshLevels *run, MeshOptFace *out);

// How far the faces left are from the model, in its units: the farthest any of its points is from what draws the same as
// what was there (mesh_levels.c says it whole).
double mesh_levels_error(const MeshLevels *run);

void mesh_levels_free(MeshLevels *run);

#endif
