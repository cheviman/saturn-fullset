/**
 *    Name:         mesh_cost.c
 *    Description:  What a model costs a game (mesh_cost.h).
 *    Version:      0.1.0
 *    Created:      27-12-2026
 *    Author:       Sebastian Toyos
 *
 *    THE VDP1'S TIME is vdp1_quad.c's, whose figures are a console's.
 *
 *    THE MASTER'S is a sum of what a frame has, each times what one of it takes. The figures are least squares over the frames
 *    of sdk/tests/model_cost's fit_ discs, each frame's miss as a share of it, measured on the native emulator by
 *    sdk/cost/model_cost.c on 27-12-2026 (sdk/tests/model_cost.py --fit works them out again), the master alone, the program and
 *    the model in high work RAM, the model wholly on the screen, unlit or lit a colour a face. Four models that aren't in
 *    them came within 7 % (sdk/README.md has the table).
 *    //? None is a console's: the native has no measurement of one to be held against yet (#1048). A model lit a point, one the
 *    screen cuts and the share the slave takes have no figure.
 */

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "mesh_cost.h"
#include "vdp1_quad.h"

// The system clock of a screen 352 dots wide, NTSC: the VDP1's too (SMPC User's Manual ST-169-R1 p. 3, table 1.1).
#define CLOCK_KHZ 28636.4
#define FIELD_MS (1000.0 / 59.94)

// Cycles of the master SH-2: a model drawn, a point of it, a face of it looked at, a face drawn, the light of one with no
// character, a colour a face, and the character of one that has it.
#define USUAL_MODEL 5971.5
#define USUAL_POINT 140.4
#define USUAL_FACE 84.5
#define USUAL_COMMAND 109.3
#define USUAL_LIT 212.3
#define USUAL_CHARACTER 79.7
// The same from a list, whose faces are all drawn and lit already.
#define LISTED_MODEL 5192.8
#define LISTED_POINT 142.1
#define LISTED_COMMAND 167.5
// A frame of an animated model worked out: a point or a normal of it, which frames.c makes with one function.
#define FRAME_VECTOR 40.5

double
mesh_cost_master(int points, int faces, int commands, int lit, int characters, int vectors, int listed)
{
	double cycles = listed ? LISTED_MODEL + LISTED_POINT * points + LISTED_COMMAND * commands
		: USUAL_MODEL + USUAL_POINT * points + USUAL_FACE * faces + USUAL_COMMAND * commands + USUAL_LIT * lit
			+ USUAL_CHARACTER * characters;
	return (cycles + FRAME_VECTOR * vectors) / CLOCK_KHZ;
}

double
mesh_cost_vdp1(int64_t time)
{
	return (double)time / VDP1_QUAD_CYCLE / CLOCK_KHZ;
}

static MeshCostWay
way_of(const MeshCost *cost, const MeshViewCost *view, int frame_points, int frame_normals, int listed)
{
	MeshCostWay way = { -1, -1, 0, 0, MESH_COST_UNKNOWN, MESH_COST_UNKNOWN, MESH_COST_UNKNOWN, 0 };
	if (view) {
		way.commands = view->faces;
		way.commands_most = view->faces_most;
		way.polygons = view->polygons;
		way.dots = view->dots;
		way.vdp1_ms = mesh_cost_vdp1(view->time);
		// A list reads no normal (render_frame_fixed_xform)
		way.master_ms = mesh_cost_master(cost->points, cost->faces, view->faces, cost->lights > 0 ? view->polygons : 0,
			view->faces - view->polygons, frame_points + (listed ? 0 : frame_normals), listed);
		way.wrong = view->wrong;
	}
	return way;
}

void
mesh_cost_frame(MeshCost *cost, int frame, const MeshViewCost *usual, const MeshViewCost *listed, int frame_points, int frame_normals)
{
	MeshCostFrame *f = &cost->frames[frame];
	f->distance = usual->distance;
	f->height = usual->height;
	f->turn = usual->turn;
	f->usual = way_of(cost, usual, frame_points, frame_normals, 0);
	f->listed = way_of(cost, listed, frame_points, frame_normals, 1);
}

const MeshCostWay *
mesh_cost_way(const MeshCost *cost, int frame)
{
	return cost->fixed ? &cost->frames[frame].listed : &cost->frames[frame].usual;
}

void
mesh_cost_worst(MeshCost *cost)
{
	cost->worst_vdp1 = cost->worst_master = cost->worst_commands = 0;
	for (int f = 1; cost->viewed && f < cost->frame_count; f++) {
		const MeshCostWay *way = mesh_cost_way(cost, f);
		cost->worst_vdp1 = way->vdp1_ms > mesh_cost_way(cost, cost->worst_vdp1)->vdp1_ms ? f : cost->worst_vdp1;
		cost->worst_master = way->master_ms > mesh_cost_way(cost, cost->worst_master)->master_ms ? f : cost->worst_master;
		cost->worst_commands = way->commands_most > mesh_cost_way(cost, cost->worst_commands)->commands_most ? f
			: cost->worst_commands;
	}
}

static void
way_print(const MeshCost *cost, const char *path, int f, const MeshCostWay *way, const char *name)
{
	int own = way == mesh_cost_way(cost, f);
	printf("satasset: %s: frame %d%s: %d points, %d faces, %d VDP1 commands, %ld dots: %.3f ms of the VDP1%s (%.1f %% of a field), %.3f of the master SH-2%s (%.1f %%), split with the slave not known\n",
		path, f, name, cost->points, cost->faces, way->commands, way->dots, way->vdp1_ms,
		own && cost->frame_count > 1 && f == cost->worst_vdp1 ? ", the most" : "", way->vdp1_ms / FIELD_MS * 100.0, way->master_ms,
		own && cost->frame_count > 1 && f == cost->worst_master ? ", the most" : "", way->master_ms / FIELD_MS * 100.0);
}

void
mesh_cost_print(const MeshCost *cost, const char *path)
{
	printf("satasset: %s: estimated: %ld bytes of work RAM for the model%s", path, cost->data_bytes,
		cost->vectors_bytes > 0 ? " and " : "");
	if (cost->vectors_bytes > 0) {
		printf("%ld to work a frame out in", cost->vectors_bytes);
	}
	printf(", %ld of VDP1 VRAM for its characters and tables", cost->vram_bytes);
	if (cost->viewed) {
		printf(" and %ld for its commands", cost->commands_bytes);
	}
	printf(", %ld of colour RAM", cost->cram_bytes);
	printf("%s\n", cost->viewed ? "" : "; what a frame takes is known from a side: --view");
	for (int f = 0; cost->viewed && f < cost->frame_count; f++) {
		way_print(cost, path, f, &cost->frames[f].usual, cost->fixed ? ", the usual way" : "");
		if (cost->fixed) {
			way_print(cost, path, f, &cost->frames[f].listed, ", from its list");
		}
	}
}

static void
way_write(FILE *f, const char *name, const MeshCostWay *way, int listed, const char *after)
{
	fprintf(f, "\t\t\t\"%s\": ", name);
	if (way->commands < 0) {
		fprintf(f, "null%s\n", after);
		return;
	}
	fprintf(f, "{ \"commands\": %d, \"commands_most\": %d, \"polygons\": %d, \"dots\": %ld, \"vdp1_ms\": %.4f, \"master_ms\": %.4f, \"split_ms\": null, \"dots_wrong\": ",
		way->commands, way->commands_most, way->polygons, way->dots, way->vdp1_ms, way->master_ms);
	if (listed) {
		fprintf(f, "%ld", way->wrong);
	} else {
		fprintf(f, "null");
	}
	fprintf(f, " }%s\n", after);
}

static void
text_write(FILE *f, const char *text)
{
	fputc('"', f);
	for (const unsigned char *p = (const unsigned char *)text; *p; p++) {
		if (*p == '"' || *p == '\\') {
			fputc('\\', f);
		}
		if (*p < ' ') {
			fprintf(f, "\\u%04X", *p);
		} else {
			fputc(*p, f);
		}
	}
	fputc('"', f);
}

int
mesh_cost_write(const MeshCost *cost, const char *path, const char *model)
{
	FILE *f = fopen(path, "wb");
	if (!f) {
		fprintf(stderr, "satasset: cannot write %s\n", path);
		return 1;
	}
	fprintf(f, "{\n\t\"model\": ");
	text_write(f, model);
	fprintf(f, ",\n\t\"estimated\": true,\n");
	fprintf(f, "\t\"sources\": { \"vdp1_ms\": \"a console's\", \"master_ms\": \"the native emulator's\", \"split_ms\": null },\n");
	fprintf(f, "\t\"points\": %d,\n\t\"faces\": %d,\n\t\"lights\": %d,\n", cost->points, cost->faces, cost->lights);
	fprintf(f, "\t\"bytes\": { \"model\": %ld, \"vectors\": %ld, \"vdp1_vram\": %ld, \"commands\": ", cost->data_bytes,
		cost->vectors_bytes, cost->vram_bytes);
	if (cost->viewed) {
		fprintf(f, "%ld", cost->commands_bytes);
	} else {
		fprintf(f, "null");
	}
	fprintf(f, ", \"colour_ram\": %ld },\n", cost->cram_bytes);
	fprintf(f, "\t\"field_ms\": %.4f,\n", FIELD_MS);
	if (cost->viewed) {
		fprintf(f, "\t\"drawn\": \"%s\",\n", cost->fixed ? "list" : "usual");
		fprintf(f, "\t\"worst\": { \"commands\": %d, \"vdp1\": %d, \"master\": %d },\n", cost->worst_commands, cost->worst_vdp1,
			cost->worst_master);
	}
	fprintf(f, "\t\"frames\": [");
	for (int i = 0; cost->viewed && i < cost->frame_count; i++) {
		const MeshCostFrame *frame = &cost->frames[i];
		fprintf(f, "%s\n\t\t{\n\t\t\t\"distance\": %g, \"height\": %g, \"turn\": %g,\n", i ? "," : "", frame->distance, frame->height,
			frame->turn);
		way_write(f, "usual", &frame->usual, 0, ",");
		way_write(f, "list", &frame->listed, 1, "");
		fprintf(f, "\t\t}");
	}
	fprintf(f, "%s]\n}\n", cost->viewed ? "\n\t" : "");
	int failed = ferror(f) != 0;
	if (fclose(f) != 0 || failed) {
		fprintf(stderr, "satasset: cannot write %s\n", path);
		return 1;
	}
	return 0;
}

int
mesh_cost_over(const MeshCost *cost, const MeshBudget *budget, const char *path)
{
	int over = 0;
	if (budget->faces > 0) {
		int faces = cost->viewed ? mesh_cost_way(cost, cost->worst_commands)->commands_most : cost->faces;
		if (faces > budget->faces) {
			fprintf(stderr, "satasset: %s: over its budget: frame %d %s %d faces, %d more than --max-faces %d\n", path,
				cost->worst_commands, cost->viewed ? "draws" : "has", faces, faces - budget->faces, budget->faces);
			over = 1;
		}
	}
	if (budget->ms > 0.0 && cost->viewed) {
		const MeshCostWay *vdp1 = mesh_cost_way(cost, cost->worst_vdp1);
		const MeshCostWay *master = mesh_cost_way(cost, cost->worst_master);
		if (vdp1->vdp1_ms > budget->ms) {
			fprintf(stderr, "satasset: %s: over its budget: frame %d takes the VDP1 %.3f ms, estimated, with %d commands and %ld dots, more than --max-ms %g\n",
				path, cost->worst_vdp1, vdp1->vdp1_ms, vdp1->commands, vdp1->dots, budget->ms);
			over = 1;
		}
		if (master->master_ms > budget->ms) {
			fprintf(stderr, "satasset: %s: over its budget: frame %d takes the master SH-2 %.3f ms, estimated, with %d points and %d faces drawn, more than --max-ms %g\n",
				path, cost->worst_master, master->master_ms, cost->points, master->commands, budget->ms);
			over = 1;
		}
	}
	return over;
}

void
mesh_cost_free(MeshCost *cost)
{
	free(cost->frames);
	memset(cost, 0, sizeof(*cost));
}
