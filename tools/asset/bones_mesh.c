/**
 *    Name:         bones_mesh.c
 *    Description:  satasset's bones format (#1173): a glTF 2.0 or COLLADA (#1088) model with a skin, and its animations, as
 *                  the bones_mesh_t of mic3d/bones.h and its tables, in C or, with --disc, as a file for the disc
 *    Version:      0.2.0
 *    Created:      29-12-2026
 *    Modified:     29-12-2026 (0.2.0: a COLLADA skin, read by dae.c, #1088)
 *                  29-12-2026 (0.1.1: the header names the glTF without its folder on Windows too)
 *    Author:       Sebastian Toyos
 *
 *    The faces, their pictures and their colours are the mesh format's (model.c: triangles in pairs as quads, never merged),
 *    over the points where the mesh has them, each with its joint: the one that weighs most on it, the others' weights lost.
 *    A joint's axes are its own at the bind, in the model's units. A point is q = K s F (I p) and a frame's bone R = F (G / s) F
 *    with its place K F t: p the mesh's point, I the joint's inverseBindMatrix, G its matrix in the scene and t where it is, s
 *    how much I makes things smaller, K --scale, and F the half turn about x from glTF's axes, y up and z to the viewer, to
 *    the screen's, y down and z away. So R q + K F t is K F G I p, what the glTF skins that point to.
 */

#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "bones_mesh.h"
#include "colors.h"
#include "dae.h"
#include "disc.h"
#include "gltf.h"
#include "model.h"
#include "model_run.h"
#include "pixel.h"
#include "symbol.h"

// mic3d/bones.h: a bone's frame is 12 numbers, its turn's 2.14 and its place's 8.8; a point's are 8.8; a shape is in a byte of
// a face's flags, up to 31; a part's span is a byte; the faces of a build are 32,767; a shade is 0 to 15, two to a palette.
#define BONE_WORDS		12
#define TURN_ONE		16384.0
#define PLACE_ONE		256.0
#define WIDE_SHIFT		4
#define SPAN_MOST		255
#define FACES_MOST		32767
#define SHAPES			32
#define SHADES			16
#define TEXTURE_SHADES		2
#define FACE_TWO_SIDED		0x0001
#define SHAPE_SHIFT		8
#define NORMAL_ONE		127.0
#define POINTS_MOST		65535
#define FRAMES_MOST		65535
#define NUMBER_MOST		32767.0
// A palette of a character: 16 colours, the first one no dot's (CMDPMOD's SPD 0, ST-013-R3 p. 126).
#define PALETTE_COLORS		16
// CMDSRCA counts 8 bytes, and CMDSIZE's width 8 dots (ST-013-R3, 6.6 and 6.7).
#define CHARACTER_UNIT		8
#define CHANNEL_MOST		31
#define CHANNELS		3
// CMDCTRL's Dir: the character mirrored across and down (ST-013-R3, 6.2).
#define CTRL_FLIP_H		0x0010
#define CTRL_FLIP_V		0x0020

#define DARKEST_DEFAULT		8
#define LOST_DEFAULT		0.25
#define RATE_DEFAULT		30.0
#define PER_LINE		12

typedef struct {
	const char *input, *out_c, *out_h, *symbol, *depfile, *warp;
	double scale, rate, lost;
	int step, darkest;
	const char **animations;
	int animation_count;
	const char **shape_materials;
	int *shapes;
	int shape_count;
} Ask;

typedef struct {
	uint16_t points[4];
	uint16_t color, bone, flags, texture;
	int8_t normal[4];
	int order;          // its shape, then its place among the model's faces
} Face;

typedef struct {
	char name[64];
	int first, frames, step;
} Anim;

typedef struct {
	int slot, flip, material;
	uint16_t place, size;
} Character;

typedef struct {
	int material;       // -1 for none
	uint16_t first;     // its first palette
} PaletteSet;

typedef struct {
	int16_t *points;
	int point_count;
	uint8_t *spans;
	int bone_count;
	int *bone_joint;
	Face *faces;
	int face_count;
	int16_t *bones;
	int frame_count;
	int wide;
	Anim *anims;
	int anim_count;
	Character *characters;
	int character_count;
	uint8_t *dots;              // the characters' 4-bit dots, two a byte
	size_t dot_bytes;
	uint16_t *colors;           // ramps of a colour each
	int color_count;
	uint16_t *palettes;         // 16 words each
	int palette_count;
	double extent;              // the longest side of the model's box, in its units
} Mesh;

static const char *const usage = "usage: satasset bones <input.gltf|input.glb|input.dae> <output.c> <output.h> <symbol> [--scale <units>] "
	"[--rate <frames>] [--step <n>] [--animation <name>]... [--darkest <shade>] [--lost <part>] [--shape <material> <shape>]... "
	"[--warp <pixels>] [--depfile <path>]\n";

static void *
memory_new(size_t count, size_t size)
{
	void *p = calloc(count + 1, size);
	if (!p) {
		fprintf(stderr, "satasset: out of memory\n");
		exit(1);
	}
	return p;
}

static int
number_of(const char *s, double *out)
{
	char *end;
	*out = strtod(s, &end);
	return end == s || *end != '\0' || !isfinite(*out);
}

static int
ask_read(int argc, char **argv, Ask *ask)
{
	ask->input = argv[2];
	ask->out_c = argv[3];
	ask->out_h = argv[4];
	ask->symbol = argv[5];
	ask->scale = 1.0;
	ask->rate = RATE_DEFAULT;
	ask->lost = LOST_DEFAULT;
	ask->step = 1;
	ask->darkest = DARKEST_DEFAULT;
	ask->animations = (const char **)memory_new((size_t)argc, sizeof(char *));
	ask->shape_materials = (const char **)memory_new((size_t)argc, sizeof(char *));
	ask->shapes = (int *)memory_new((size_t)argc, sizeof(int));
	for (int i = 6; i < argc; i++) {
		const char *option = argv[i], *why = NULL;
		double number = 0.0;
		int more = i + 1 < argc;
		if (strcmp(option, "--depfile") == 0 && more) {
			ask->depfile = argv[++i];
		} else if (strcmp(option, "--warp") == 0 && more) {
			ask->warp = argv[++i];
		} else if (strcmp(option, "--animation") == 0 && more) {
			ask->animations[ask->animation_count++] = argv[++i];
		} else if (strcmp(option, "--scale") == 0 && more) {
			why = number_of(argv[++i], &ask->scale) || !(ask->scale > 0.0) ? "is a number more than 0" : NULL;
		} else if (strcmp(option, "--rate") == 0 && more) {
			why = number_of(argv[++i], &ask->rate) || !(ask->rate > 0.0 && ask->rate <= 1000.0)
				? "is frames a second, to 1000" : NULL;
		} else if (strcmp(option, "--lost") == 0 && more) {
			why = number_of(argv[++i], &ask->lost) || !(ask->lost >= 0.0 && ask->lost <= 1.0) ? "is a part, 0 to 1" : NULL;
		} else if (strcmp(option, "--step") == 0 && more) {
			why = number_of(argv[++i], &number) || number < 1.0 || number > 4096.0 || floor(number) != number
				? "is a whole number, 1 to 4096" : NULL;
			ask->step = (int)number;
		} else if (strcmp(option, "--darkest") == 0 && more) {
			why = number_of(argv[++i], &number) || number < 0.0 || number > 14.0 || fmod(number, 2.0) != 0.0
				? "is an even shade, 0 to 14" : NULL;
			ask->darkest = (int)number;
		} else if (strcmp(option, "--shape") == 0 && i + 2 < argc) {
			ask->shape_materials[ask->shape_count] = argv[++i];
			why = number_of(argv[++i], &number) || number < 0.0 || number >= SHAPES || floor(number) != number
				? "takes a material and a shape, 0 to 31" : NULL;
			ask->shapes[ask->shape_count++] = (int)number;
		} else {
			why = "is not an option of " BONES_FORMAT ", or lacks its arguments";
		}
		if (why) {
			fprintf(stderr, "satasset: '%s' %s\n%s", option, why, usage);
			return 1;
		}
	}
	return 0;
}

// ---- Matrices: 4x4 by columns, as glTF's.

static void
point_through(const double *m, const double *p, double *out)
{
	for (int r = 0; r < 3; r++) {
		out[r] = m[r] * p[0] + m[4 + r] * p[1] + m[8 + r] * p[2] + m[12 + r];
	}
}

static double
determinant(const double *m)
{
	return m[0] * (m[5] * m[10] - m[9] * m[6]) - m[4] * (m[1] * m[10] - m[9] * m[2]) + m[8] * (m[1] * m[6] - m[5] * m[2]);
}

// The bind's scale of a joint: how much its inverseBindMatrix makes a length smaller, taken back.
static double
joint_scale(const Gltf *g, int j)
{
	return 1.0 / cbrt(fabs(determinant(g->inverse_binds[j])));
}

// The half turn about x: y and z change their sign.
static double
half_turn(int axis)
{
	return axis == 0 ? 1.0 : -1.0;
}

// A frame's bone of joint j, 12 numbers: rows of a turn and a place, not yet in fixed point.
static int
bone_of(const Ask *ask, const Gltf *g, int j, double scale, double *out)
{
	const double *m = g->joints[j];
	for (int r = 0; r < 3; r++) {
		for (int k = 0; k < 3; k++) {
			out[r * 4 + k] = half_turn(r) * half_turn(k) * m[k * 4 + r] / scale;
			if (!(fabs(out[r * 4 + k]) < NUMBER_MOST / TURN_ONE)) {
				fprintf(stderr, "satasset: %s: joint %d (%s) grows %g times over its bind, and a bone's turn holds less than 2\n",
					ask->input, j, g->joint_names[j], fabs(out[r * 4 + k]));
				return 1;
			}
		}
		out[r * 4 + 3] = half_turn(r) * m[12 + r] * ask->scale;
	}
	return 0;
}

// ---- The frames.

// The bytes of a triangle corner's place in the mesh, which a pose's morph targets would change.
static int
morphed(const Gltf *a, const Gltf *b)
{
	if (a->triangle_count != b->triangle_count) {
		return 1;
	}
	for (int t = 0; t < a->triangle_count; t++) {
		for (int k = 0; k < 3; k++) {
			if (memcmp(a->triangles[t].corners[k].bound, b->triangles[t].corners[k].bound, sizeof(a->triangles[t].corners[k].bound))) {
				return 1;
			}
		}
	}
	return 0;
}

typedef struct {
	double *numbers;        // 12 a joint a frame
	int count, cap;         // frames
} Frames;

static int
frame_add(const Ask *ask, const Gltf *g, const double *scales, Frames *frames)
{
	size_t each = (size_t)g->joint_count * BONE_WORDS;
	if (frames->count == FRAMES_MOST) {
		fprintf(stderr, "satasset: %s: more than %d frames: a larger --step or a lower --rate keeps fewer\n", ask->input,
			FRAMES_MOST);
		return 1;
	}
	if (frames->count == frames->cap) {
		frames->cap = frames->cap ? frames->cap * 2 : 64;
		double *more = (double *)realloc(frames->numbers, (size_t)frames->cap * each * sizeof(double));
		if (!more) {
			fprintf(stderr, "satasset: out of memory\n");
			return 1;
		}
		frames->numbers = more;
	}
	for (int j = 0; j < g->joint_count; j++) {
		if (bone_of(ask, g, j, scales[j], &frames->numbers[(size_t)frames->count * each + (size_t)j * BONE_WORDS])) {
			return 1;
		}
	}
	frames->count++;
	return 0;
}

// The animations asked for, all with none: each one's frames kept, one in every step, and at its end one. A file with none
// has one frame, as it stands.
static int
frames_read(const Ask *ask, const Gltf *rest, const double *scales, Mesh *mesh, Frames *frames)
{
	int count = ask->animation_count ? ask->animation_count : rest->animation_count;
	mesh->anims = (Anim *)memory_new((size_t)count + 1, sizeof(Anim));
	if (count == 0) {
		mesh->anims[0] = (Anim){ "still", 0, 1, 1 };
		mesh->anim_count = 1;
		return frame_add(ask, rest, scales, frames);
	}
	for (int a = 0; a < count; a++) {
		const char *name = ask->animation_count ? ask->animations[a] : rest->animations[a];
		if (name[0] == '\0') {
			fprintf(stderr, "satasset: %s: animation %d has no name, and it is taken by it\n", ask->input, a);
			return 1;
		}
		GltfPose pose = { name, 0, 1, 0, 0.0 };
		Gltf g;
		if (scene_file_read(ask->input, &pose, &g)) {
			return 1;
		}
		gltf_free(&g);
		// In frames of the rate; the kept ones are evenly apart, the last one at its end, so the length is a whole number of steps.
		double lasting = floor(pose.seconds * ask->rate + 0.5);
		if (lasting > 0.0 && lasting < 1.0 * ask->step) {
			lasting = ask->step;
		}
		if (lasting / ask->step >= FRAMES_MOST || lasting >= FRAMES_MOST) {
			fprintf(stderr, "satasset: %s: the animation '%s' lasts %g frames, and bones_anim_t holds %d\n", ask->input, name,
				lasting, FRAMES_MOST);
			return 1;
		}
		int kept = (int)floor(lasting / ask->step + 0.5) + 1;
		Anim *anim = &mesh->anims[mesh->anim_count++];
		snprintf(anim->name, sizeof(anim->name), "%s", name);
		anim->first = frames->count;
		anim->step = ask->step;
		anim->frames = (kept - 1) * ask->step + 1;
		for (int k = 0; k < kept; k++) {
			pose = (GltfPose){ name, k, kept, 0, 0.0 };
			if (scene_file_read(ask->input, &pose, &g)) {
				return 1;
			}
			int failed = morphed(rest, &g);
			if (failed) {
				fprintf(stderr, "satasset: %s: the animation '%s' moves morph targets, and bones move joints alone: satasset "
					"mesh's --animation keeps every point\n", ask->input, name);
			}
			failed = failed || frame_add(ask, &g, scales, frames);
			gltf_free(&g);
			if (failed) {
				return 1;
			}
		}
	}
	return 0;
}

// The frames in 2.14 and 8.8, or 16 times smaller when a place needs the range.
static int
frames_pack(const Ask *ask, const Frames *frames, int joints, Mesh *mesh)
{
	double farthest = 0.0;
	size_t count = (size_t)frames->count * (size_t)joints * BONE_WORDS;
	for (size_t i = 3; i < count; i += 4) {
		farthest = fabs(frames->numbers[i]) > farthest ? fabs(frames->numbers[i]) : farthest;
	}
	mesh->wide = farthest * PLACE_ONE > NUMBER_MOST;
	if (farthest * PLACE_ONE / (1 << WIDE_SHIFT) > NUMBER_MOST) {
		fprintf(stderr, "satasset: %s: a joint goes %g units from the model's origin, and a bone's place holds %g: a lower "
			"--scale\n", ask->input, farthest, NUMBER_MOST * (1 << WIDE_SHIFT) / PLACE_ONE);
		return 1;
	}
	mesh->frame_count = frames->count;
	mesh->bones = (int16_t *)memory_new((size_t)frames->count * (size_t)mesh->bone_count * BONE_WORDS, sizeof(int16_t));
	double smaller = mesh->wide ? 1.0 / (1 << WIDE_SHIFT) : 1.0;
	int16_t *to = mesh->bones;
	for (int f = 0; f < frames->count; f++) {
		for (int b = 0; b < mesh->bone_count; b++) {
			const double *from = &frames->numbers[((size_t)f * (size_t)joints + (size_t)mesh->bone_joint[b]) * BONE_WORDS];
			for (int k = 0; k < BONE_WORDS; k++) {
				*to++ = (int16_t)floor(from[k] * (k % 4 == 3 ? PLACE_ONE : TURN_ONE) * smaller + 0.5);
			}
		}
	}
	return 0;
}

// ---- The points and the faces.

// The points in the joints' order, a joint of more than 255 as bones enough with the same numbers, each in its bone's axes.
// number takes a point of the run's to its place.
static int
points_make(const Ask *ask, const ModelRun *run, const Gltf *rest, const double *scales, Mesh *mesh, int *number, int *bone_of_point,
	double (*at)[3])
{
	int joints = rest->joint_count;
	if (run->point_count > POINTS_MOST) {
		fprintf(stderr, "satasset: %s: %d points, and a face numbers %d\n", ask->input, run->point_count, POINTS_MOST);
		return 1;
	}
	int *of_joint = (int *)memory_new((size_t)joints, sizeof(int));
	int bones = 0;
	for (int i = 0; i < run->point_count; i++) {
		of_joint[run->joints[i]]++;
	}
	for (int j = 0; j < joints; j++) {
		bones += of_joint[j] > SPAN_MOST ? (of_joint[j] + SPAN_MOST - 1) / SPAN_MOST : 1;
	}
	mesh->bone_count = bones;
	mesh->spans = (uint8_t *)memory_new((size_t)bones, 1);
	mesh->bone_joint = (int *)memory_new((size_t)bones, sizeof(int));
	mesh->point_count = run->point_count;
	mesh->points = (int16_t *)memory_new((size_t)run->point_count * 3, sizeof(int16_t));
	double low[3] = { 0.0, 0.0, 0.0 }, high[3] = { 0.0, 0.0, 0.0 };
	int b = 0, next = 0, failed = 0;
	for (int j = 0; j < joints && !failed; j++) {
		int in_bone = 0;
		mesh->bone_joint[b] = j;
		for (int i = 0; i < run->point_count && !failed; i++) {
			if (run->joints[i] != j) {
				continue;
			}
			if (in_bone == SPAN_MOST) {
				mesh->bone_joint[++b] = j;
				in_bone = 0;
			}
			double p[3], q[3];
			for (int k = 0; k < 3; k++) {
				p[k] = run->points[i * 3 + k] / 65536.0;
			}
			point_through(rest->inverse_binds[j], p, q);
			for (int k = 0; k < 3; k++) {
				q[k] *= half_turn(k) * scales[j] * ask->scale;
				if (!(fabs(q[k]) * PLACE_ONE <= NUMBER_MOST)) {
					fprintf(stderr, "satasset: %s: a point is %g units from joint %d (%s), and a bone's points go %g: a lower "
						"--scale\n", ask->input, fabs(q[k]), j, rest->joint_names[j], NUMBER_MOST / PLACE_ONE);
					failed = 1;
					break;
				}
				mesh->points[next * 3 + k] = (int16_t)floor(q[k] * PLACE_ONE + 0.5);
			}
			// Where the glTF has it at rest, for the model's size
			double world[3];
			point_through(rest->inverse_binds[j], p, world);
			point_through(rest->joints[j], world, at[next]);
			for (int k = 0; k < 3; k++) {
				double v = at[next][k] * ask->scale;
				low[k] = next == 0 || v < low[k] ? v : low[k];
				high[k] = next == 0 || v > high[k] ? v : high[k];
			}
			bone_of_point[next] = b;
			number[i] = next++;
			mesh->spans[b]++;
			in_bone++;
		}
		b++;
	}
	for (int k = 0; k < 3; k++) {
		mesh->extent = high[k] - low[k] > mesh->extent ? high[k] - low[k] : mesh->extent;
	}
	free(of_joint);
	return failed;
}

// A normal of the mesh's into joint j's axes: by the inverse transpose of its inverseBindMatrix, the half turn and 7FH one.
static int
normal_make(const Gltf *rest, int j, const double *n, int8_t *out)
{
	const double *m = rest->inverse_binds[j];
	double sign = determinant(m) < 0.0 ? -1.0 : 1.0, turned[3];
	for (int r = 0; r < 3; r++) {
		int r1 = (r + 1) % 3, r2 = (r + 2) % 3;
		turned[r] = 0.0;
		for (int k = 0; k < 3; k++) {
			int k1 = (k + 1) % 3, k2 = (k + 2) % 3;
			turned[r] += sign * (m[k1 * 4 + r1] * m[k2 * 4 + r2] - m[k2 * 4 + r1] * m[k1 * 4 + r2]) * n[k];
		}
	}
	double length = sqrt(turned[0] * turned[0] + turned[1] * turned[1] + turned[2] * turned[2]);
	if (!(length > 0.0)) {
		return 1;
	}
	for (int k = 0; k < 3; k++) {
		out[k] = (int8_t)floor(half_turn(k) * turned[k] / length * NORMAL_ONE + 0.5);
	}
	out[3] = 0;
	return 0;
}

static uint16_t
shaded(uint16_t word, double brightness)
{
	uint16_t out = RGB1555_ALPHA;
	for (int c = 0; c < CHANNELS; c++) {
		int channel = (word >> (c * 5)) & CHANNEL_MOST;
		out |= (uint16_t)floor(channel * brightness + 0.5) << (c * 5);
	}
	return out;
}

// A flat colour's number: its ramp from the darkest shade to 15, made the first time it comes.
static int
color_of(const Ask *ask, Mesh *mesh, uint16_t word, uint16_t *seen)
{
	int shades = SHADES - ask->darkest;
	for (int i = 0; i < mesh->color_count; i++) {
		if (seen[i] == word) {
			return i;
		}
	}
	seen[mesh->color_count] = word;
	mesh->colors = (uint16_t *)realloc(mesh->colors, (size_t)(mesh->color_count + 1) * (size_t)shades * sizeof(uint16_t));
	if (!mesh->colors) {
		fprintf(stderr, "satasset: out of memory\n");
		exit(1);
	}
	for (int s = 0; s < shades; s++) {
		mesh->colors[mesh->color_count * shades + s] = shaded(word, (ask->darkest + s) / (double)(SHADES - 1));
	}
	return mesh->color_count++;
}

// The character of a face's texture as the run has it, mirrored as its command would: bones_face_t has no flips.
static uint16_t *
character_dots(const ModelRun *run, int slot, int flip, int *w, int *h)
{
	const ModelRunTexture *t = &run->textures[slot];
	*w = (t->size >> 8) * CHARACTER_UNIT;
	*h = t->size & 0xFF;
	const uint16_t *from = &run->characters[(size_t)t->index * (CHARACTER_UNIT / 2)];
	uint16_t *dots = (uint16_t *)memory_new((size_t)*w * (size_t)*h, sizeof(uint16_t));
	for (int y = 0; y < *h; y++) {
		for (int x = 0; x < *w; x++) {
			int fx = (flip & CTRL_FLIP_H) ? *w - 1 - x : x, fy = (flip & CTRL_FLIP_V) ? *h - 1 - y : y;
			dots[y * *w + x] = from[fy * *w + fx];
		}
	}
	return dots;
}

// The faces' characters, 4 bits a dot, and each textured material's colours, 15 at most, as a palette for each two shades.
static void
textures_make(const Ask *ask, const ModelRun *run, const int *materials_count, Mesh *mesh, PaletteSet *sets)
{
	int per_set = (SHADES - ask->darkest) / TEXTURE_SHADES;
	int set_count = 0;
	for (int material = 0; material < *materials_count; material++) {
		// All the material's dots, for its colours
		uint16_t *all = NULL;
		size_t all_count = 0;
		for (int f = 0; f < run->face_count; f++) {
			const ModelRunFace *face = &run->faces[f];
			if (face->material != material || face->slot < 0) {
				continue;
			}
			int w, h;
			uint16_t *dots = character_dots(run, face->slot, 0, &w, &h);
			all = (uint16_t *)realloc(all, (all_count + (size_t)w * (size_t)h) * sizeof(uint16_t));
			if (!all) {
				fprintf(stderr, "satasset: out of memory\n");
				exit(1);
			}
			memcpy(&all[all_count], dots, (size_t)w * (size_t)h * sizeof(uint16_t));
			all_count += (size_t)w * (size_t)h;
			free(dots);
		}
		if (!all) {
			continue;
		}
		uint16_t table[PALETTE_COLORS - 1];
		int count = colors_distinct(all, all_count, table, PALETTE_COLORS - 1);
		if (count < 0) {
			count = colors_reduce(all, all_count, table, PALETTE_COLORS - 1);
			if (count < 0) {
				fprintf(stderr, "satasset: out of memory\n");
				exit(1);
			}
		}
		free(all);
		sets[set_count++] = (PaletteSet){ material, (uint16_t)mesh->palette_count };
		mesh->palettes = (uint16_t *)realloc(mesh->palettes,
			(size_t)(mesh->palette_count + per_set) * PALETTE_COLORS * sizeof(uint16_t));
		if (!mesh->palettes) {
			fprintf(stderr, "satasset: out of memory\n");
			exit(1);
		}
		for (int p = 0; p < per_set; p++, mesh->palette_count++) {
			uint16_t *to = &mesh->palettes[mesh->palette_count * PALETTE_COLORS];
			double brightness = (ask->darkest + p * TEXTURE_SHADES + (TEXTURE_SHADES - 1) / 2.0) / (SHADES - 1);
			memset(to, 0, PALETTE_COLORS * sizeof(uint16_t));
			for (int i = 0; i < count; i++) {
				to[1 + i] = shaded(table[i], brightness);
			}
		}

		for (int f = 0; f < run->face_count; f++) {
			const ModelRunFace *face = &run->faces[f];
			if (face->material != material || face->slot < 0) {
				continue;
			}
			int flip = face->ctrl & (CTRL_FLIP_H | CTRL_FLIP_V), known = 0;
			for (int c = 0; c < mesh->character_count; c++) {
				const Character *k = &mesh->characters[c];
				known = known || (k->slot == face->slot && k->flip == flip && k->material == material);
			}
			if (known) {
				continue;
			}
			int w, h;
			uint16_t *dots = character_dots(run, face->slot, flip, &w, &h);
			size_t bytes = (size_t)(w / 2) * (size_t)h;
			size_t whole = (bytes + CHARACTER_UNIT - 1) / CHARACTER_UNIT * CHARACTER_UNIT;
			mesh->dots = (uint8_t *)realloc(mesh->dots, mesh->dot_bytes + whole);
			if (!mesh->dots) {
				fprintf(stderr, "satasset: out of memory\n");
				exit(1);
			}
			uint8_t *to = &mesh->dots[mesh->dot_bytes];
			memset(to, 0, whole);
			for (int i = 0; i < w * h; i++) {
				int index = (dots[i] & RGB1555_ALPHA) ? 1 + colors_nearest(table, count, dots[i]) : 0;
				to[i / 2] |= (uint8_t)(index << ((i & 1) ? 0 : 4));
			}
			free(dots);
			mesh->characters[mesh->character_count++] = (Character){ face->slot, flip, material,
				(uint16_t)(mesh->dot_bytes / CHARACTER_UNIT), run->textures[face->slot].size };
			mesh->dot_bytes += whole;
		}
	}
}

static int
face_compare(const void *x, const void *y)
{
	const Face *a = (const Face *)x, *b = (const Face *)y;
	return a->order - b->order;
}

static int
faces_make(const Ask *ask, const ModelRun *run, const Gltf *rest, const int *number, const int *bone_of_point, Mesh *mesh)
{
	if (run->face_count > FACES_MOST) {
		fprintf(stderr, "satasset: %s: %d faces, and a mesh of bones is drawn to %d\n", ask->input, run->face_count, FACES_MOST);
		return 1;
	}
	for (int s = 0; s < ask->shape_count; s++) {
		int found = 0;
		for (int m = 0; m < rest->material_count; m++) {
			found = found || strcmp(rest->materials[m].name, ask->shape_materials[s]) == 0;
		}
		if (!found) {
			fprintf(stderr, "satasset: %s: --shape: no material named '%s'\n", ask->input, ask->shape_materials[s]);
			return 1;
		}
	}
	mesh->face_count = run->face_count;
	mesh->faces = (Face *)memory_new((size_t)run->face_count, sizeof(Face));
	PaletteSet *sets = (PaletteSet *)memory_new((size_t)rest->material_count, sizeof(PaletteSet));
	mesh->characters = (Character *)memory_new((size_t)run->face_count, sizeof(Character));
	for (int s = 0; s < rest->material_count; s++) {
		sets[s].material = -1;
	}
	textures_make(ask, run, &rest->material_count, mesh, sets);
	if (mesh->dot_bytes / CHARACTER_UNIT > 0xFFFF) {
		fprintf(stderr, "satasset: %s: the characters take %zu bytes, more than CMDSRCA reaches\n", ask->input, mesh->dot_bytes);
		return 1;
	}
	uint16_t *seen = (uint16_t *)memory_new((size_t)run->face_count, sizeof(uint16_t));
	int failed = 0;
	for (int f = 0; f < run->face_count && !failed; f++) {
		const ModelRunFace *from = &run->faces[f];
		Face *face = &mesh->faces[f];
		double p[4][3], n[3], across[3], down[3];
		for (int k = 0; k < 4; k++) {
			int point = from->corners[k < from->count ? k : from->count - 1];
			face->points[k] = (uint16_t)number[point];
			for (int c = 0; c < 3; c++) {
				p[k][c] = run->points[point * 3 + c] / 65536.0;
			}
		}
		// The bone of the joint that has most corners, the first of two with as many
		int most = 0;
		for (int k = 0; k < from->count; k++) {
			int same = 0;
			for (int i = 0; i < from->count; i++) {
				same += run->joints[from->corners[i]] == run->joints[from->corners[k]];
			}
			if (same > most) {
				most = same;
				face->bone = (uint16_t)bone_of_point[face->points[k]];
			}
		}
		// (C - A) x (D - B) of a quad; of a triangle, whose D repeats C, (B - A) x (C - A)
		for (int c = 0; c < 3; c++) {
			across[c] = p[from->count == 4 ? 2 : 1][c] - p[0][c];
			down[c] = from->count == 4 ? p[3][c] - p[1][c] : p[2][c] - p[0][c];
		}
		for (int c = 0; c < 3; c++) {
			n[c] = across[(c + 1) % 3] * down[(c + 2) % 3] - across[(c + 2) % 3] * down[(c + 1) % 3];
		}
		if (normal_make(rest, mesh->bone_joint[face->bone], n, face->normal)) {
			fprintf(stderr, "satasset: %s: face %d has no area: its normal is 0\n", ask->input, f);
			failed = 1;
		}
		int shape = 0, two_sided = 0;
		if (from->material >= 0) {
			two_sided = rest->materials[from->material].two_sided;
			for (int s = 0; s < ask->shape_count; s++) {
				shape = strcmp(rest->materials[from->material].name, ask->shape_materials[s]) == 0 ? ask->shapes[s] : shape;
			}
		}
		face->flags = (uint16_t)((two_sided ? FACE_TWO_SIDED : 0) | (shape << SHAPE_SHIFT));
		face->order = shape * (FACES_MOST + 1) + f;
		if (from->slot < 0) {
			face->color = (uint16_t)color_of(ask, mesh, from->colr, seen);
			continue;
		}
		int flip = from->ctrl & (CTRL_FLIP_H | CTRL_FLIP_V);
		for (int c = 0; c < mesh->character_count; c++) {
			const Character *k = &mesh->characters[c];
			if (k->slot == from->slot && k->flip == flip && k->material == from->material) {
				face->texture = (uint16_t)(c + 1);
			}
		}
		for (int s = 0; s < rest->material_count; s++) {
			if (sets[s].material == from->material) {
				face->color = sets[s].first;
			}
		}
	}
	free(seen);
	free(sets);
	qsort(mesh->faces, (size_t)mesh->face_count, sizeof(Face), face_compare);
	return failed;
}

// ---- Writing.

typedef struct {
	const char *suffix, *ctype;
	int bytes, per;        // a value's bytes, and the values of an element
	int count;             // elements
	const uint32_t *values;
} Array;

#define ARRAYS 10

static uint32_t *
values_new(size_t count)
{
	return (uint32_t *)memory_new(count, sizeof(uint32_t));
}

// The mesh's arrays as numbers, the empty ones left out.
static int
arrays_make(const Mesh *mesh, int shades, Array *arrays)
{
	int count = 0;
#define ARRAY(suffix_, ctype_, bytes_, per_, elements_, expression) do { \
		size_t n_ = (size_t)(elements_) * (per_); \
		if (n_ != 0) { \
			uint32_t *v_ = values_new(n_); \
			for (size_t i = 0; i < n_; i++) { \
				v_[i] = (uint32_t)(expression); \
			} \
			arrays[count++] = (Array){ suffix_, ctype_, bytes_, per_, (int)(elements_), v_ }; \
		} \
	} while (0)
	ARRAY("points", "int16_t", 2, 1, mesh->point_count * 3, mesh->points[i]);
	ARRAY("spans", "uint8_t", 1, 1, mesh->bone_count, mesh->spans[i]);
	ARRAY("faces", "bones_face_t", 2, 8, mesh->face_count,
		i % 8 < 4 ? mesh->faces[i / 8].points[i % 8] : i % 8 == 4 ? mesh->faces[i / 8].color :
		i % 8 == 5 ? mesh->faces[i / 8].bone : i % 8 == 6 ? mesh->faces[i / 8].flags : mesh->faces[i / 8].texture);
	ARRAY("normals", "int8_t", 1, 1, mesh->face_count * 4, mesh->faces[i / 4].normal[i % 4]);
	ARRAY("bones", "int16_t", 2, 1, mesh->frame_count * mesh->bone_count * BONE_WORDS, mesh->bones[i]);
	ARRAY("anims", "bones_anim_t", 2, 4, mesh->anim_count,
		i % 4 == 0 ? mesh->anims[i / 4].first : i % 4 == 1 ? mesh->anims[i / 4].frames : i % 4 == 2 ? mesh->anims[i / 4].step : 0);
	ARRAY("textures", "bones_texture_t", 2, 2, mesh->character_count,
		i % 2 == 0 ? mesh->characters[i / 2].place : mesh->characters[i / 2].size);
	ARRAY("characters", "uint16_t", 2, 1, mesh->dot_bytes / 2, (mesh->dots[i * 2] << 8) | mesh->dots[i * 2 + 1]);
	ARRAY("colors", "uint16_t", 2, 1, mesh->color_count * shades, mesh->colors[i]);
	ARRAY("palettes", "uint16_t", 2, 1, mesh->palette_count * PALETTE_COLORS, mesh->palettes[i]);
#undef ARRAY
	return count;
}

static int
has(const Array *arrays, int count, const char *suffix)
{
	for (int i = 0; i < count; i++) {
		if (strcmp(arrays[i].suffix, suffix) == 0) {
			return 1;
		}
	}
	return 0;
}

static void
upper_of(const char *from, char *to, size_t size)
{
	size_t i = 0;
	for (; from[i] != '\0' && i + 1 < size; i++) {
		char c = from[i];
		to[i] = (char)(c >= 'a' && c <= 'z' ? c - 'a' + 'A' : (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ? c : '_');
	}
	to[i] = '\0';
}

// The bones_mesh_t's members, by what each array is called and from: "" for the C's symbols, the functions' calls for a file.
static void
mesh_members(FILE *f, const Ask *ask, const Mesh *mesh, const Array *arrays, int count, int file, const char *tab,
	const char *end)
{
	static const struct {
		const char *member, *suffix;
	} members[] = {
		{ "points", "points" }, { "spans", "spans" }, { "faces", "faces" }, { "normals", "normals" }, { "bones", "bones" },
		{ "anims", "anims" }, { "palette", "colors" }, { "textures", "textures" }
	};
	for (size_t i = 0; i < sizeof(members) / sizeof(members[0]); i++) {
		if (!has(arrays, count, members[i].suffix)) {
			fprintf(f, "%s.%s = NULL%s\n", tab, members[i].member, end);
		} else if (file) {
			fprintf(f, "%s.%s = %s_%s(file)%s\n", tab, members[i].member, ask->symbol, members[i].suffix, end);
		} else {
			fprintf(f, "%s.%s = %s_%s%s\n", tab, members[i].member, ask->symbol, members[i].suffix, end);
		}
	}
	fprintf(f, "%s.points_count = %d%s\n", tab, mesh->point_count, end);
	fprintf(f, "%s.faces_count = %d%s\n", tab, mesh->face_count, end);
	fprintf(f, "%s.bones_count = %d%s\n", tab, mesh->bone_count, end);
	fprintf(f, "%s.anims_count = %d%s\n", tab, mesh->anim_count, end);
}

/* A path's last name: Windows takes both separators */
static const char *
base_of(const char *path)
{
	const char *base = path;

	for (; *path; path++) {
		if (*path == '/' || *path == '\\') {
			base = path + 1;
		}
	}
	return base;
}

static int
header_write(const Ask *ask, const Mesh *mesh, const Array *arrays, int count, const char *upper)
{
	FILE *f = fopen(ask->out_h, "w");
	if (!f) {
		fprintf(stderr, "satasset: cannot write %s\n", ask->out_h);
		return 1;
	}
	fprintf(f, "/* Generated by satasset from %s (%s): the build writes it again, do not edit. */\n",
		base_of(ask->input), BONES_FORMAT);
	fprintf(f, "#ifndef SATASSET_%s_H\n#define SATASSET_%s_H\n\n#include <mic3d/bones.h>\n\n", upper, upper);
	fprintf(f, "#define %s_POINTS %d\n#define %s_FACES %d\n#define %s_BONES %d\n#define %s_FRAMES %d\n", upper,
		mesh->point_count, upper, mesh->face_count, upper, mesh->bone_count, upper, mesh->frame_count);
	fprintf(f, "/* The pose's wide: 1 when its bones are kept 16 times smaller, and then its light[1] to light[3] are to be 16\n"
		" * times larger */\n#define %s_WIDE %d\n", upper, mesh->wide);
	fprintf(f, "/* The pose's darkest, which its colours and palettes begin with */\n#define %s_DARKEST %d\n", upper, ask->darkest);
	fprintf(f, "/* %s_colors: %d colours of %d shades each, from the pose's code on. %s_palettes: %d of 16, from its bank */\n",
		ask->symbol, mesh->color_count, SHADES - ask->darkest, ask->symbol, mesh->palette_count);
	fprintf(f, "#define %s_COLORS %d\n#define %s_PALETTES %d\n", upper, mesh->color_count, upper, mesh->palette_count);
	fprintf(f, "/* %s_characters goes to VDP1 VRAM at the pose's character */\n#define %s_CHARACTERS_BYTES %zu\n", ask->symbol,
		upper, mesh->dot_bytes);
	for (int a = 0; a < mesh->anim_count; a++) {
		char name[64];
		upper_of(mesh->anims[a].name, name, sizeof(name));
		fprintf(f, "#define %s_ANIM_%s %d\n", upper, name, a);
	}
	if (disc_asked) {
		fprintf(f, "\n");
		disc_declare(f, ask->symbol, upper);
		fprintf(f, "\n/* The mesh over the file the program read */\nstatic inline void %s_mesh_set(bones_mesh_t *mesh, const void *file) {\n",
			ask->symbol);
		fprintf(f, "\t*mesh = (bones_mesh_t){\n");
		mesh_members(f, ask, mesh, arrays, count, 1, "\t\t", ",");
		fprintf(f, "\t};\n}\n");
	} else {
		fprintf(f, "\n");
		for (int i = 0; i < count; i++) {
			fprintf(f, "extern const %s %s_%s[%d];\n", arrays[i].ctype, ask->symbol, arrays[i].suffix, arrays[i].count);
		}
		fprintf(f, "extern const bones_mesh_t %s;\n", ask->symbol);
	}
	fprintf(f, "\n#endif\n");
	return fclose(f) != 0;
}

static void
value_put(FILE *f, const Array *a, int i)
{
	uint32_t v = a->values[i];
	if (strcmp(a->ctype, "int16_t") == 0) {
		fprintf(f, "%d", (int16_t)v);
	} else if (strcmp(a->ctype, "int8_t") == 0) {
		fprintf(f, "%d", (int8_t)v);
	} else {
		fprintf(f, "%u", (unsigned)v);
	}
}

static int
source_write(const Ask *ask, const Mesh *mesh, const Array *arrays, int count)
{
	FILE *f = fopen(ask->out_c, "w");
	if (!f) {
		fprintf(stderr, "satasset: cannot write %s\n", ask->out_c);
		return 1;
	}
	const char *base = ask->out_h;
	for (const char *p = ask->out_h; *p != '\0'; p++) {
		base = (*p == '/' || *p == '\\') ? p + 1 : base;
	}
	fprintf(f, "/* Generated by satasset (%s): the build writes it again, do not edit. */\n#include \"%s\"\n", BONES_FORMAT, base);
	for (int i = 0; i < count; i++) {
		const Array *a = &arrays[i];
		fprintf(f, "\nconst %s %s_%s[%d] = {", a->ctype, ask->symbol, a->suffix, a->count);
		if (strcmp(a->suffix, "faces") == 0) {
			for (int e = 0; e < a->count; e++) {
				const uint32_t *v = &a->values[e * 8];
				fprintf(f, "\n\t{ { %u, %u, %u, %u }, %u, %u, %u, %u },", v[0], v[1], v[2], v[3], v[4], v[5], v[6], v[7]);
			}
		} else {
			for (int e = 0; e < a->count; e++) {
				fprintf(f, "%s", e % (a->per > 1 ? 4 : PER_LINE) == 0 ? "\n\t" : " ");
				fprintf(f, a->per > 1 ? "{ " : "");
				for (int k = 0; k < a->per; k++) {
					fprintf(f, k ? ", " : "");
					value_put(f, a, e * a->per + k);
				}
				fprintf(f, a->per > 1 ? " }," : ",");
			}
		}
		fprintf(f, "\n};\n");
	}
	fprintf(f, "\nconst bones_mesh_t %s = {\n", ask->symbol);
	mesh_members(f, ask, mesh, arrays, count, 0, "\t", ",");
	fprintf(f, "};\n");
	return fclose(f) != 0;
}

static int
disc_file_write(const Ask *ask, const Array *arrays, int count)
{
	for (int i = 0; i < count; i++) {
		disc_array(arrays[i].suffix, arrays[i].ctype, 0);
		for (int k = 0; k < arrays[i].count * arrays[i].per; k++) {
			disc_value(arrays[i].values[k], arrays[i].bytes);
		}
	}
	return disc_write(ask->out_c);
}

static int
depfile_write(const Ask *ask, const Gltf *rest, const ModelRun *run)
{
	FILE *f = fopen(ask->depfile, "w");
	if (!f) {
		fprintf(stderr, "satasset: cannot write %s\n", ask->depfile);
		return 1;
	}
	model_dep_path(f, ask->out_c);
	fprintf(f, ":");
	for (int i = 0; i < rest->dep_count; i++) {
		fprintf(f, " ");
		model_dep_path(f, rest->deps[i]);
	}
	for (int i = 0; i < run->picture_count; i++) {
		// A picture inside the model has no file of its own
		FILE *there = fopen(run->pictures[i].path, "rb");
		if (there) {
			fclose(there);
			fprintf(f, " ");
			model_dep_path(f, run->pictures[i].path);
		}
	}
	fprintf(f, "\n");
	return fclose(f) != 0;
}

// What the tool says of the mesh.
static void
report(const Ask *ask, const ModelRun *run, const Mesh *mesh)
{
	int lose = 0;
	double worst = 0.0;
	for (int i = 0; i < run->point_count; i++) {
		lose += run->lost[i] > ask->lost;
		worst = run->lost[i] > worst ? run->lost[i] : worst;
	}
	printf("satasset: %s: %d points, %d faces, %d bones, %d frames kept of %d animations; %g units across%s\n", ask->input,
		mesh->point_count, mesh->face_count, mesh->bone_count, mesh->frame_count, mesh->anim_count, mesh->extent,
		mesh->wide ? "; wide: the pose's wide is to be set, and its light[1] to [3] 16 times larger" : "");
	printf("satasset: %s: %d points lose more than %g of their weight, the worst %.3f\n", ask->input, lose, ask->lost, worst);
	printf("satasset: %s: a frame's bones are %d bytes, and its points would be %d\n", ask->input,
		mesh->bone_count * BONE_WORDS * 2, mesh->point_count * 6);
}

static int
skin_check(const Ask *ask, const Gltf *g)
{
	const char *why = NULL;
	if (g->joint_count == 0) {
		why = "has no skin: a mesh of bones moves its points by joints (satasset mesh keeps every point of every frame)";
	} else if (g->skins > 1) {
		why = "has meshes of more than one skin, and a mesh of bones has one set of them";
	} else if (g->meshes_unskinned > 0) {
		why = "has a mesh with no skin beside those with one: each point goes with a joint";
	}
	for (int j = 0; !why && j < g->joint_count; j++) {
		double bind = determinant(g->inverse_binds[j]);
		if (!(fabs(bind) > 0.0) || !(bind * determinant(g->joints[j]) > 0.0)) {
			why = "has a joint that flattens or mirrors what it moves";
		}
	}
	if (why) {
		fprintf(stderr, "satasset: %s: %s\n", ask->input, why);
	}
	return why != NULL;
}

// The faces, their pictures and colours, as satasset mesh makes them of the points where the mesh has them.
static int
model_convert(const Ask *ask, ModelRun *run)
{
	const char *argv[16] = {
		"satasset", MODEL_FORMAT, ask->input, ask->out_c, ask->out_h, ask->symbol, "--no-decisions", "--optimize", "pair"
	};
	int argc = 9;
	if (ask->warp) {
		argv[argc++] = "--warp";
		argv[argc++] = ask->warp;
	}
	MeshCost cost;
	memset(&cost, 0, sizeof(cost));
	// With a cost asked for, model.c writes no file
	ModelRunAsk mesh_ask = { 0 };
	mesh_ask.run = run;
	mesh_ask.skin = 1;
	mesh_ask.cost = &cost;
	int failed = model_run(argc, (char **)argv, &mesh_ask);
	mesh_cost_free(&cost);
	return failed;
}

int
bones_main(int argc, char **argv)
{
	if (argc < 6) {
		fputs(usage, stderr);
		return 2;
	}
	Ask ask;
	memset(&ask, 0, sizeof(ask));
	if (symbol_refused(argv[5]) || ask_read(argc, argv, &ask)) {
		return 2;
	}
	Gltf rest;
	if (scene_file_read(ask.input, NULL, &rest)) {
		return 1;
	}
	ModelRun run;
	memset(&run, 0, sizeof(run));
	Mesh mesh;
	memset(&mesh, 0, sizeof(mesh));
	Frames frames = { 0 };
	Array arrays[ARRAYS];
	int count = 0;
	int *number = NULL, *bone_of_point = NULL;
	double (*at)[3] = NULL;
	double *scales = NULL;
	int failed = skin_check(&ask, &rest) || model_convert(&ask, &run);
	if (!failed) {
		scales = (double *)memory_new((size_t)rest.joint_count, sizeof(double));
		for (int j = 0; j < rest.joint_count; j++) {
			scales[j] = joint_scale(&rest, j);
		}
		number = (int *)memory_new((size_t)run.point_count, sizeof(int));
		bone_of_point = (int *)memory_new((size_t)run.point_count, sizeof(int));
		at = (double (*)[3])memory_new((size_t)run.point_count, sizeof(*at));
		failed = points_make(&ask, &run, &rest, scales, &mesh, number, bone_of_point, at)
			|| faces_make(&ask, &run, &rest, number, bone_of_point, &mesh)
			|| frames_read(&ask, &rest, scales, &mesh, &frames)
			|| frames_pack(&ask, &frames, rest.joint_count, &mesh);
	}
	if (!failed) {
		char upper[128];
		upper_of(ask.symbol, upper, sizeof(upper));
		count = arrays_make(&mesh, SHADES - ask.darkest, arrays);
		// The file first with --disc: the header says where its arrays are
		failed = disc_asked ? disc_file_write(&ask, arrays, count) || header_write(&ask, &mesh, arrays, count, upper)
			: header_write(&ask, &mesh, arrays, count, upper) || source_write(&ask, &mesh, arrays, count);
		failed = failed || (ask.depfile && depfile_write(&ask, &rest, &run));
		if (!failed) {
			report(&ask, &run, &mesh);
		}
	}
	for (int i = 0; i < count; i++) {
		free((void *)arrays[i].values);
	}
	free(number);
	free(bone_of_point);
	free(at);
	free(scales);
	free(frames.numbers);
	free(mesh.points);
	free(mesh.spans);
	free(mesh.bone_joint);
	free(mesh.faces);
	free(mesh.bones);
	free(mesh.anims);
	free(mesh.characters);
	free(mesh.dots);
	free(mesh.colors);
	free(mesh.palettes);
	model_run_free(&run);
	gltf_free(&rest);
	free(ask.animations);
	free(ask.shape_materials);
	free(ask.shapes);
	return failed ? 1 : 0;
}
