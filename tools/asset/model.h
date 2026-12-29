/**
 *    Name:         model.h
 *    Description:  satasset's mesh format (#85): a Wavefront OBJ model into libmic3d's mesh (model.c).
 *    Version:      0.2.0
 *    Created:      21-11-2026
 *    Modified:     27-12-2026 (0.2.0: model_cost, #1050)
 *    Author:       Sebastian Toyos
 */

#ifndef SATASSET_MODEL_H
#define SATASSET_MODEL_H

#include <stdio.h>

#include "mesh_cost.h"

// The format's name on satasset's command line.
#define MODEL_FORMAT "mesh"

#ifdef __cplusplus
extern "C" {
#endif

// satasset's main hands a mesh conversion over whole, with its own arguments: a model is not a picture,
// so none of the picture formats' steps (stb_image, the RGB1555 pixels) apply. Returns the exit code.
int model_main(int argc, char **argv);

// A path as a depfile takes it, for a format that writes its own (bones_mesh.c).
void model_dep_path(FILE *f, const char *path);

// What the model of those arguments costs (#1050): the conversion model_main does, with every option of it, --view's side among
// them, but no file is written, not even the output ones argv names, and no budget stops it. Returns model_main's exit code;
// with 0 cost is filled, and mesh_cost_free frees it.
int model_cost(int argc, char **argv, MeshCost *cost);

#ifdef __cplusplus
}
#endif

#endif
