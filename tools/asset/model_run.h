/**
 *    Name:         model_run.h
 *    Description:  satasset's mesh conversion for a program that wants what it makes and not only its files (#1049): the
 *                  same function the command line runs, with the model it read and the mesh it wrote given back. The model
 *                  editor (tools/model) previews and exports with it, so what it writes is what satasset writes.
 *    Version:      0.2.0
 *    Created:      26-12-2026
 *    Modified:     29-12-2026 (0.2.0: a skin's mesh for bones_mesh.c, #1173)
 *    Author:       Sebastian Toyos
 */

#ifndef SATASSET_MODEL_RUN_H
#define SATASSET_MODEL_RUN_H

#include <stdint.h>

#include "mesh_cost.h"
#include "mesh_decide.h"
#include "mesh_doc.h"

#ifdef __cplusplus
extern "C" {
#endif

// A picture of the model's materials, four bytes a pixel, red, green, blue and alpha, rows from the top.
typedef struct {
	char *path;
	int w, h;
	unsigned char *rgba;
} ModelRunPicture;

// Why a textured face of four corners can't be drawn, beside MESH_OPT_'s reasons for a triangle.
#define MODEL_RUN_NO_RECTANGLE -1

// A face of the mesh as the attribute and the polygon have it (mic3d/types.h).
typedef struct {
	uint16_t corners[MESH_DOC_CORNERS];
	uint16_t ctrl, pmod, colr;
	int slot;             // its texture, -1 none
	int sort;             // sort_type_t's value
	int gouraud;          // its table, -1 none
	int count;            // the corners it has, 3 when D repeats C
	int material;
	int first_part;       // the faces of the decided model it is made of: parts[first_part] to
	int part_count;       // parts[first_part + part_count - 1]
	int problem;          // it stops the conversion: a textured face the VDP1 can't draw. why says it, MESH_OPT_'s reason
	int why;              // or MODEL_RUN_NO_RECTANGLE
} ModelRunFace;

// texture_t: CMDSRCA counted from the characters' start and CMDSIZE.
typedef struct {
	uint16_t index;
	uint16_t size;
} ModelRunTexture;

typedef struct {
	MeshDoc read;         // the model as its file has it, once it could be read: read_done
	int read_done;
	MeshDoc decided;      // and as the decisions leave it, what is converted
	int decided_done;
	ModelRunPicture *pictures;
	int picture_count;
	int done;             // the rest is there: the mesh was made
	int *joints;          // of a skin asked for (#1173): each point's joint, and NULL otherwise
	double *lost;         // and the part of its weight that was on others
	int frames;           // 1 for a still model
	int point_count;
	int32_t *points;      // each frame's points one after another, in fix16, as the console works them out
	int *vertices;        // the vertex of the decided model each point is
	ModelRunFace *faces;  // the finest level's
	int face_count;
	int *parts;
	int part_count;
	uint16_t *characters; // the characters' words and then the lookup tables'
	int character_words;
	int lookup_words;     // of those, the tables'
	ModelRunTexture *textures;
	int texture_count;
	uint16_t *palette;    // of the faces of 256 colours
	int palette_count;
	uint16_t (*gourauds)[MESH_DOC_CORNERS];
	int gouraud_count;
	double warp;          // --warp's, the decisions' or the default
	MeshDecisions decisions;    // what came of each, and the points they name in decided
} ModelRun;

// What to do besides converting.
typedef struct {
	int preview;          // write no file, and give a mesh with its problems marked in place of stopping at one
	const char *decisions;      // the model's decisions as text, in place of the file's; NULL for the file's
	ModelRun *run;        // filled, NULL for none; the caller frees it with model_run_free
	MeshCost *cost;       // filled with what the model costs, writing no file; NULL for none, and mesh_cost_free frees it
	int skin;             // 1 for a glTF's skin (#1173): the points where the mesh has them, in no joint's place, each one of
	                      // them its joint's, and no normals
} ModelRunAsk;

// The conversion of "satasset mesh", with the same arguments and the same messages; ask NULL for the command line's own.
// 0, 1 when it can't be converted, 2 for wrong arguments.
int model_run(int argc, char **argv, const ModelRunAsk *ask);

void model_run_free(ModelRun *run);

#ifdef __cplusplus
}
#endif

#endif
