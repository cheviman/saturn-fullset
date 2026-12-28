/**
 *    Name:         mesh_doc.h
 *    Description:  A model as a tool has it, apart from what model.c converts it into: its vertices in every frame, its
 *                  normals, its faces of three or four corners and its materials. It is what the decisions on a model
 *                  change (mesh_decide.c) and what the model editor shows as the original (tools/model, #1049).
 *    Version:      0.2.0
 *    Created:      26-12-2026
 *    Modified:     28-12-2026 (0.2.0: a character's limits and a picture's size, #1083)
 *    Author:       Sebastian Toyos
 */

#ifndef SATASSET_MESH_DOC_H
#define SATASSET_MESH_DOC_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define MESH_DOC_CORNERS 4
// A character, the rectangle of a picture a face is drawn with: CMDSIZE has its width / 8 in bits 13-8 and its height in
// bits 7-0 (VDP1 User's Manual ST-013-R3 6.6, p. 104), and the width is a multiple of 8 dots (p. 124), so at most 63 * 8;
// the height at most 255.
#define MESH_CHAR_WIDTH_STEP 8
#define MESH_CHAR_WIDTH_MAX 504
#define MESH_CHAR_HEIGHT_MAX 255
// The light on a corner that changes nothing: 8 bits a channel, red in the low ones.
#define MESH_DOC_LIGHT_FULL 0xFFFFFFu

typedef struct {
	int corners[MESH_DOC_CORNERS];    // vertices, counterclockwise from the front
	int normals[MESH_DOC_CORNERS];    // -1 when the model has none
	int count;                        // 3 or 4
	int material;                     // -1 none
	double uv[MESH_DOC_CORNERS][2];   // an OBJ's: across the picture from its left, and up from its bottom
	uint32_t light[MESH_DOC_CORNERS];
	int source;                       // its line in an OBJ, or its triangle of the scene
	int origin;                       // the file's face it is, or was cut from; -1 for one that a decision made
	int other;                        // the other one, of a quad joined from two; -1 none
	int line;                         // of the decision that made it or fixed it, 0 none
	int fixed;                        // it is as it is meant to be: not paired, nor merged
	double warp;                      // --warp for this face alone, less than 0 for the model's
} MeshDocFace;

typedef struct {
	char *name;
	double rgb[3];                    // 0 to 1
	int picture;                      // among the model's pictures, -1 none
	int width, height;                // that picture's dots, 0 with none
} MeshDocMaterial;

typedef struct {
	int frames;                       // 1 for a still model
	int has_normals;
	double *v;                        // three numbers a frame a vertex, a vertex's frames together
	int v_count, v_cap;
	double *vn;                       // the same of the normals
	int vn_count, vn_cap;
	MeshDocFace *faces;
	int face_count, face_cap;
	MeshDocMaterial *materials;
	int material_count, material_cap;
} MeshDoc;

void mesh_doc_init(MeshDoc *doc, int frames, int has_normals);
void mesh_doc_free(MeshDoc *doc);

// Each adds one after the last and returns its number; with no memory they say so and end the program, as model.c does.
// A vertex and a normal are all their frames' numbers, zero until written.
int mesh_doc_vertex_add(MeshDoc *doc);
int mesh_doc_normal_add(MeshDoc *doc);
int mesh_doc_material_add(MeshDoc *doc, const char *name, const double *rgb, int picture);
// A face with no corners yet, lit in full, of no material and no face of the file.
MeshDocFace *mesh_doc_face_add(MeshDoc *doc);

// Vertex i's three numbers in a frame, and normal i's.
double *mesh_doc_v(const MeshDoc *doc, int i, int frame);
double *mesh_doc_vn(const MeshDoc *doc, int i, int frame);

#ifdef __cplusplus
}
#endif

#endif
