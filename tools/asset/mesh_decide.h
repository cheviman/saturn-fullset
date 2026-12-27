/**
 *    Name:         mesh_decide.h
 *    Description:  A model's decisions (#1049): what a person changed of it in the model editor, or wrote by hand, as a text
 *                  file beside the model. The model's own file stays as its tool wrote it, and what was decided is applied
 *                  again after it is exported anew. tools/model/README.md has the format.
 *    Version:      0.1.0
 *    Created:      27-12-2026
 *    Author:       Sebastian Toyos
 *
 *    satasset mesh reads the file (model.c), and the editor writes it (tools/model). A decision names points by numbers the
 *    file gives them by their place in the model, so a model whose vertices were numbered another way still finds them. One
 *    that no longer fits the model isn't applied, and says so.
 */

#ifndef SATASSET_MESH_DECIDE_H
#define SATASSET_MESH_DECIDE_H

#include <stddef.h>

#include "mesh_doc.h"

#ifdef __cplusplus
extern "C" {
#endif

// The file's first line, and what its name adds to the model's.
#define MESH_DECISIONS_FIRST "janus-model-decisions 1"
#define MESH_DECISIONS_EXTENSION ".decisions"

// A point's number is 1 to this, and a line has at most this many characters.
#define MESH_DECISIONS_NUMBER_MAX 1000000
#define MESH_DECISIONS_LINE_MAX 1024

// What came of a line that decides something.
typedef struct {
	int line;
	int fits;             // it was applied
	char *text;           // the line as it is written
	char why[200];        // why not
} MeshDecision;

// A number of the file: the vertices of the model it is, once the decisions are applied. They are at one place.
typedef struct {
	int number;
	int vertex;           // one of them, -1 when its line didn't fit
} MeshDecisionPoint;

typedef struct {
	MeshDecision *items;
	int count, cap;
	int unfit;            // how many weren't applied
	MeshDecisionPoint *points;
	int point_count, point_cap;
	int *places;          // of each vertex of the decided model, the place it is of, -1 for one no number names
	int place_count;
	double warp;          // the file's own --warp, less than 0 for none
} MeshDecisions;

// The decisions of a text, size bytes of it; name is what messages call it. 0, or 1 when a line can't be read, with the
// reason on stderr: the file is wrong, whatever the model is.
int mesh_decisions_parse(const char *name, const char *text, size_t size, MeshDecisions *out);
// The same of a file. 0, 1, or -1 with no message when there is no such file.
int mesh_decisions_read(const char *path, MeshDecisions *out);
void mesh_decisions_free(MeshDecisions *decisions);

// Applies them to doc one after another, and leaves what came of each in decisions.
void mesh_decisions_apply(MeshDecisions *decisions, MeshDoc *doc);

// The <which> a point's line needs for vertex of doc, as it is after the decisions: 0 when its place needs none.
int mesh_decisions_which(const MeshDoc *doc, int vertex);

#ifdef __cplusplus
}
#endif

#endif
