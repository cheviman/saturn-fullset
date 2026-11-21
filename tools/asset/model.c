/**
 *    Name:         model.c
 *    Description:  satasset's mesh format (#85): a Wavefront OBJ model, coloured by the materials of its MTL
 *                  files, into the mesh libmic3d draws: its points, polygons, one attribute a polygon and, when
 *                  the model has them, a normal a point.
 *    Version:      0.1.0
 *    Created:      21-11-2026
 *    Modified:     21-11-2026
 *    Author:       Sebastian Toyos
 *
 *    Usage: satasset mesh <input.obj> <output.c> <output.h> <symbol> [--depfile <path>]
 *           --depfile writes the files the conversion read (the OBJ and its MTL files) as a make rule for
 *           <output.c>, so the build converts again when a material changes (saturn_add_asset).
 *
 *    What it reads (OBJ, one statement a line, "#" to the end of the line a comment):
 *      v x y z          a vertex; exactly three numbers.
 *      vn x y z         a normal.
 *      vt ...           a texture coordinate: only counted, since no texture is converted yet (#140); a
 *                       corner's vt index must still name one.
 *      f c c c [c]      a face of three or four corners, each v, v/vt, v//vn or v/vt/vn, the indices from 1
 *                       or, negative, counted back from the last one read. Either every corner of the file
 *                       names a normal or none does.
 *      mtllib a [b ...] the material files, beside the OBJ unless the name is absolute.
 *      usemtl name      the material of the faces that follow.
 *      o, g, s          read past: one file is one mesh, and the normals come from vn, not smoothing groups.
 *    and from MTL files: newmtl name, Kd r g b (each 0..1); map_Kd is refused (#140); Ka, Ks, Ke, Ns, Ni, d,
 *    Tr, Tf and illum are read past, since the VDP1 has nothing that takes them. Any other statement is
 *    refused naming its line, so a model is never drawn with part of it silently gone.
 *
 *    What it writes (the header declares, the C file defines; <SYMBOL> the symbol uppercased):
 *      <SYMBOL>_POINTS, <SYMBOL>_POLYGONS
 *      const fix16_vec3_t <symbol>_points[]     one a distinct (v) or (v, vn) the faces use, in the order the
 *                                               faces first use them;
 *      const fix16_vec3_t <symbol>_normals[]    only when the model has normals: the vn of each point,
 *                                               normalized;
 *      const polygon_t <symbol>_polygons[]      one a face, in the file's order;
 *      const attribute_t <symbol>_attributes[]  one a face: a VDP1 polygon in its material's colour;
 *      const mesh_t <symbol>                    the mesh render_mesh_xform takes.
 *
 *    Written from the statements above, as the OBJ and MTL files of the modelling tools write them; no other
 *    converter's code was read.
 */

#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "model.h"

// The coordinates go to fix16 through sums of products: the C file and satasset_test.py must round the
// same doubles, and a fused multiply-add (clang contracts by default on arm64) rounds once where the test
// rounds twice. -std=c11 keeps GCC from contracting; these keep clang and MSVC, each by its own pragma.
#if defined(__clang__)
#pragma STDC FP_CONTRACT OFF
#elif defined(_MSC_VER)
#pragma fp_contract(off)
#endif

// libmic3d's numbers are fix16 (gamemath's fix16_t): 16 integer bits with the sign, 16 fraction bits.
#define FIX16_ONE 65536.0
// The values a fix16 holds: -32768.0 up to just under 32768.0.
#define FIX16_LOWEST -32768.0
#define FIX16_LIMIT 32768.0

// polygon_t's indices are uint16_t (mic3d/types.h), so a mesh holds at most 65536 points. The program's
// own bound, libmic3d's CONFIG_MIC3D_POINTS_COUNT a render call, is checked where it is known: in the
// program's compile (the static_assert of the C file).
#define MESH_POINTS_MAX 65536
// A VDP1 polygon has four vertices (VDP1 User's Manual ST-013-R3, 7.7 Polygon Draw Command, p. 126).
#define MESH_CORNERS 4
// A triangle is a polygon with two vertices at the same coordinates (ST-013-R3 p. 127): corner D repeats C.
#define MESH_TRIANGLE 3

// Each face's flags (mic3d/types.h): sorted by the centre of its A-C diagonal, as libmic3d's own default
// (SORT_TYPE_BFR falls to it, render.c), and single sided, so the back face cull takes the faces turned away.
#define MESH_SORT_TYPE "SORT_TYPE_CENTER"
#define MESH_PLANE_TYPE "PLANE_TYPE_SINGLE"

// CMDCTRL (ST-013-R3, appendix CMDCTRL p. 143, and Table 6.1 p. 71): JP bits 14-12 = 001 jump assign, the
// link libmic3d's sort writes into CMDLINK; Comm bits 3-0 = 0100 the polygon draw command.
#define MESH_CTRL_JUMP_ASSIGN 0x1000
#define MESH_CTRL_POLYGON 0x0004
#define MESH_CTRL (MESH_CTRL_JUMP_ASSIGN | MESH_CTRL_POLYGON)
// CMDPMOD of a polygon (ST-013-R3 p. 126): bits 7-6 (ECD, SPD) are 11 in the command's figure, the colour
// mode bits 5-3 are 000 ("Set the color mode to 000B for non-textures", p. 89), and the colour calculation
// bits 2-0 are 000, replace.
//? #109's scene (sdk/tests/mic3d/scene.h) gives its polygons colour mode 5 (0x00E8) and passes on
//? htmlsaturn; the manual says 000 for a non-textured command, and the hardware's answer to 5 is not
//? known. The manual's value is taken (docs/decisions.md).
#define MESH_PMOD_ECD 0x0080
#define MESH_PMOD_SPD 0x0040
#define MESH_PMOD (MESH_PMOD_ECD | MESH_PMOD_SPD)

// CMDCOLR of a polygon is its colour; an RGB code has its MSB set (ST-013-R3, Color Mode, Mode 5, p. 91),
// then blue, green and red from bit 14 down, five bits each (Janus's rgb1555_t, as satasset.c's pixels).
#define MESH_RGB_MSB 0x8000
#define MESH_BLUE_SHIFT 10
#define MESH_GREEN_SHIFT 5
#define MESH_RED_SHIFT 0
// A material's Kd (0..1) goes to 8 bits a channel and then drops 3, the same step a PNG's pixel takes in
// satasset.c, so a colour picked in a tool comes out the same in a model and in a picture.
#define MESH_CHANNEL_MAX 255.0
#define MESH_CHANNEL_DROP 3
// A face with no material: the file names no colour, so white is this tool's choice, so the model shows.
#define MESH_DEFAULT_COLOR 0xFFFF

// A line, a token and a name: sanity bounds of this tool, not of the format.
#define MESH_TOKENS_MAX 64
#define MESH_PATH_MAX 4096

typedef struct {
	double x, y, z;
} Vec3;

typedef struct {
	char *name;
	uint16_t color;
} Material;

// A point of the mesh: the OBJ vertex and normal it is made of (the normal -1 when the model has none),
// and the next point made from the same vertex.
typedef struct {
	int v;
	int vn;
	int next;
} Point;

typedef struct {
	uint16_t corners[MESH_CORNERS];
	uint16_t color;
} Face;

typedef struct {
	Vec3 *v;
	int v_count, v_cap;
	Vec3 *vn;
	int vn_count, vn_cap;
	int vt_count;         // the texture coordinates are only counted, for the corners' indices (#140)
	int *first;           // each vertex's first point, -1 none
	int first_cap;
	Point *points;
	int point_count, point_cap;
	Face *faces;
	int face_count, face_cap;
	Material *materials;
	int material_count, material_cap;
	int normals;          // -1 not known yet, 0 no corner names a normal, 1 every one does
	char **deps;          // the files read, the OBJ first
	int dep_count, dep_cap;
} Model;

// Where an error is: the file and its line, for every message.
typedef struct {
	const char *path;
	int line;
} Where;

static void
die_memory(void)
{
	fprintf(stderr, "satasset: out of memory\n");
	exit(1);
}

// Makes room for one more element of size bytes in a growing array.
static void
grow(void **items, int *cap, int count, size_t size)
{
	if (count < *cap) {
		return;
	}
	int next = *cap ? *cap * 2 : 16;
	void *p = realloc(*items, (size_t)next * size);
	if (!p) {
		die_memory();
	}
	*items = p;
	*cap = next;
}

static char *
copy_string(const char *s)
{
	size_t n = strlen(s) + 1;
	char *p = (char *)malloc(n);
	if (!p) {
		die_memory();
	}
	memcpy(p, s, n);
	return p;
}

static int
fail(const Where *at, const char *why)
{
	fprintf(stderr, "satasset: %s:%d: %s\n", at->path, at->line, why);
	return 1;
}

// The whole file, NUL-terminated; NULL when it cannot be read.
static char *
read_file(const char *path)
{
	FILE *f = fopen(path, "rb");
	if (!f) {
		return NULL;
	}
	size_t cap = 4096;
	size_t n = 0;
	char *text = (char *)malloc(cap);
	if (!text) {
		die_memory();
	}
	size_t got;
	while ((got = fread(text + n, 1, cap - n - 1, f)) > 0) {
		n += got;
		if (n + 1 == cap) {
			cap *= 2;
			char *p = (char *)realloc(text, cap);
			if (!p) {
				die_memory();
			}
			text = p;
		}
	}
	int bad = ferror(f);
	fclose(f);
	if (bad) {
		free(text);
		return NULL;
	}
	text[n] = '\0';
	return text;
}

// Cuts the next line off *cursor (LF or CRLF), drops its comment and splits it at spaces and tabs.
// Returns the token count, -1 at the end of the text, -2 for a line of more than MESH_TOKENS_MAX tokens.
static int
next_line(char **cursor, char **tokens)
{
	char *line = *cursor;
	if (*line == '\0') {
		return -1;
	}
	char *end = strchr(line, '\n');
	if (end) {
		*end = '\0';
		*cursor = end + 1;
	} else {
		*cursor = line + strlen(line);
	}
	char *hash = strchr(line, '#');
	if (hash) {
		*hash = '\0';
	}
	int count = 0;
	char *p = line;
	for (;;) {
		while (*p == ' ' || *p == '\t' || *p == '\r') {
			p++;
		}
		if (*p == '\0') {
			return count;
		}
		if (count == MESH_TOKENS_MAX) {
			return -2;
		}
		tokens[count++] = p;
		while (*p != '\0' && *p != ' ' && *p != '\t' && *p != '\r') {
			p++;
		}
		if (*p != '\0') {
			*p++ = '\0';
		}
	}
}

// A finite decimal number and nothing else.
static int
parse_number(const char *s, double *out)
{
	char *end;
	double v = strtod(s, &end);
	if (end == s || *end != '\0' || !isfinite(v)) {
		return 1;
	}
	*out = v;
	return 0;
}

static int
parse_vec3(const Where *at, char **tokens, int count, Vec3 *out)
{
	if (count != 4) {
		return fail(at, "a vertex or normal is three numbers");
	}
	if (parse_number(tokens[1], &out->x) || parse_number(tokens[2], &out->y) || parse_number(tokens[3], &out->z)) {
		return fail(at, "not a number");
	}
	return 0;
}

// An OBJ index: from 1, or negative counting back from the last of count read; 0-based, -1 when out of range.
static int
parse_index(const char *s, int count)
{
	char *end;
	long i = strtol(s, &end, 10);
	if (end == s || *end != '\0') {
		return -1;
	}
	if (i > 0 && i <= count) {
		return (int)i - 1;
	}
	// Compared as i >= -count, not -i <= count: negating LONG_MIN is undefined.
	if (i < 0 && i >= -(long)count) {
		return count + (int)i;
	}
	return -1;
}

// The point a corner is: the one already made from its vertex and normal, or a new one.
static int
point_of(Model *m, int v, int vn)
{
	for (int p = m->first[v]; p >= 0; p = m->points[p].next) {
		if (m->points[p].vn == vn) {
			return p;
		}
	}
	grow((void **)&m->points, &m->point_cap, m->point_count, sizeof(Point));
	Point *pt = &m->points[m->point_count];
	pt->v = v;
	pt->vn = vn;
	pt->next = m->first[v];
	m->first[v] = m->point_count;
	return m->point_count++;
}

// One corner, v, v/vt, v//vn or v/vt/vn, into its point.
static int
parse_corner(Model *m, const Where *at, char *s, int *point)
{
	char *slash = strchr(s, '/');
	char *vt_text = NULL;
	char *vn_text = NULL;
	if (slash) {
		*slash = '\0';
		vt_text = slash + 1;
		char *second = strchr(vt_text, '/');
		if (second) {
			*second = '\0';
			vn_text = second + 1;
		}
	}
	int v = parse_index(s, m->v_count);
	if (v < 0) {
		return fail(at, "a corner names a vertex that is not there");
	}
	// The texture coordinate is not converted (#140), but one that is not there makes the file malformed.
	if (vt_text && *vt_text != '\0' && parse_index(vt_text, m->vt_count) < 0) {
		return fail(at, "a corner names a texture coordinate that is not there");
	}
	int vn = -1;
	if (vn_text && *vn_text != '\0') {
		vn = parse_index(vn_text, m->vn_count);
		if (vn < 0) {
			return fail(at, "a corner names a normal that is not there");
		}
	}
	int has = vn >= 0;
	if (m->normals >= 0 && m->normals != has) {
		return fail(at, "some corners name a normal and some do not: libmic3d takes a normal for every point or none");
	}
	m->normals = has;
	int p = point_of(m, v, vn);
	if (p >= MESH_POINTS_MAX) {
		return fail(at, "more points than polygon_t's 16-bit indices reach");
	}
	*point = p;
	return 0;
}

static int
parse_face(Model *m, const Where *at, char **tokens, int count, uint16_t color)
{
	int corners = count - 1;
	if (corners < MESH_TRIANGLE || corners > MESH_CORNERS) {
		return fail(at, "a face has three or four corners: the VDP1 draws quadrangles (split it in the modelling tool)");
	}
	grow((void **)&m->faces, &m->face_cap, m->face_count, sizeof(Face));
	Face *face = &m->faces[m->face_count];
	for (int i = 0; i < corners; i++) {
		int p;
		if (parse_corner(m, at, tokens[1 + i], &p)) {
			return 1;
		}
		face->corners[i] = (uint16_t)p;
	}
	if (corners == MESH_TRIANGLE) {
		face->corners[3] = face->corners[2];
	}
	face->color = color;
	m->face_count++;
	return 0;
}

// A material's Kd into the polygon's RGB code.
static int
parse_color(const Where *at, char **tokens, int count, uint16_t *color)
{
	if (count != 4) {
		return fail(at, "Kd is three numbers");
	}
	static const int shifts[3] = { MESH_RED_SHIFT, MESH_GREEN_SHIFT, MESH_BLUE_SHIFT };
	uint16_t word = MESH_RGB_MSB;
	for (int i = 0; i < 3; i++) {
		double c;
		if (parse_number(tokens[1 + i], &c)) {
			return fail(at, "not a number");
		}
		if (c < 0.0 || c > 1.0) {
			return fail(at, "a Kd channel is 0 to 1");
		}
		int channel = (int)floor(c * MESH_CHANNEL_MAX + 0.5);
		word |= (uint16_t)((channel >> MESH_CHANNEL_DROP) << shifts[i]);
	}
	*color = word;
	return 0;
}

static void
add_dep(Model *m, const char *path)
{
	grow((void **)&m->deps, &m->dep_cap, m->dep_count, sizeof(char *));
	m->deps[m->dep_count++] = copy_string(path);
}

// The MTL statements the VDP1 has nothing for.
static int
mtl_ignored(const char *s)
{
	static const char *const ignored[] = { "Ka", "Ks", "Ke", "Ns", "Ni", "d", "Tr", "Tf", "illum" };
	for (size_t i = 0; i < sizeof(ignored) / sizeof(ignored[0]); i++) {
		if (strcmp(s, ignored[i]) == 0) {
			return 1;
		}
	}
	return 0;
}

static int
read_mtl(Model *m, const char *path)
{
	Where at = { path, 0 };
	char *text = read_file(path);
	if (!text) {
		fprintf(stderr, "satasset: %s: cannot read\n", path);
		return 1;
	}
	add_dep(m, path);
	char *cursor = text;
	char *tokens[MESH_TOKENS_MAX];
	Material *current = NULL;
	int count;
	int failed = 0;
	while (!failed && (count = next_line(&cursor, tokens)) != -1) {
		at.line++;
		if (count == -2) {
			failed = fail(&at, "too many fields on the line");
		} else if (count == 0 || mtl_ignored(tokens[0])) {
			continue;
		} else if (strcmp(tokens[0], "newmtl") == 0) {
			if (count != 2) {
				failed = fail(&at, "newmtl takes one name");
				break;
			}
			grow((void **)&m->materials, &m->material_cap, m->material_count, sizeof(Material));
			current = &m->materials[m->material_count++];
			current->name = copy_string(tokens[1]);
			current->color = MESH_DEFAULT_COLOR;
		} else if (strcmp(tokens[0], "Kd") == 0) {
			if (!current) {
				failed = fail(&at, "Kd before any newmtl");
			} else {
				failed = parse_color(&at, tokens, count, &current->color);
			}
		} else if (strcmp(tokens[0], "map_Kd") == 0) {
			failed = fail(&at, "textures are not converted yet (#140)");
		} else {
			fprintf(stderr, "satasset: %s:%d: '%s' is not a statement this converter reads\n", path, at.line, tokens[0]);
			failed = 1;
		}
	}
	free(text);
	return failed;
}

// The material file's path: beside the OBJ unless the name is absolute.
static int
mtl_path(const char *obj, const char *name, char *out)
{
	int absolute = name[0] == '/' || name[0] == '\\' || (name[0] != '\0' && name[1] == ':');
	size_t dir = 0;
	if (!absolute) {
		for (size_t i = 0; obj[i] != '\0'; i++) {
			if (obj[i] == '/' || obj[i] == '\\') {
				dir = i + 1;
			}
		}
	}
	if (dir + strlen(name) + 1 > MESH_PATH_MAX) {
		return 1;
	}
	memcpy(out, obj, dir);
	strcpy(out + dir, name);
	return 0;
}

static int
read_obj(Model *m, const char *path)
{
	Where at = { path, 0 };
	char *text = read_file(path);
	if (!text) {
		fprintf(stderr, "satasset: %s: cannot read\n", path);
		return 1;
	}
	add_dep(m, path);
	char *cursor = text;
	char *tokens[MESH_TOKENS_MAX];
	uint16_t color = MESH_DEFAULT_COLOR;
	int count;
	int failed = 0;
	while (!failed && (count = next_line(&cursor, tokens)) != -1) {
		at.line++;
		if (count == -2) {
			failed = fail(&at, "too many fields on the line");
		} else if (count == 0 || strcmp(tokens[0], "o") == 0 || strcmp(tokens[0], "g") == 0
			|| strcmp(tokens[0], "s") == 0) {
			continue;
		} else if (strcmp(tokens[0], "vt") == 0) {
			m->vt_count++;
		} else if (strcmp(tokens[0], "v") == 0) {
			grow((void **)&m->v, &m->v_cap, m->v_count, sizeof(Vec3));
			grow((void **)&m->first, &m->first_cap, m->v_count, sizeof(int));
			m->first[m->v_count] = -1;
			failed = parse_vec3(&at, tokens, count, &m->v[m->v_count++]);
		} else if (strcmp(tokens[0], "vn") == 0) {
			grow((void **)&m->vn, &m->vn_cap, m->vn_count, sizeof(Vec3));
			failed = parse_vec3(&at, tokens, count, &m->vn[m->vn_count++]);
		} else if (strcmp(tokens[0], "f") == 0) {
			failed = parse_face(m, &at, tokens, count, color);
		} else if (strcmp(tokens[0], "mtllib") == 0) {
			if (count < 2) {
				failed = fail(&at, "mtllib names a file");
			}
			for (int i = 1; !failed && i < count; i++) {
				char mtl[MESH_PATH_MAX];
				if (mtl_path(path, tokens[i], mtl)) {
					failed = fail(&at, "the material file's path is too long");
				} else {
					failed = read_mtl(m, mtl);
				}
			}
		} else if (strcmp(tokens[0], "usemtl") == 0) {
			if (count != 2) {
				failed = fail(&at, "usemtl takes one name");
				break;
			}
			int found = -1;
			for (int i = 0; i < m->material_count; i++) {
				if (strcmp(m->materials[i].name, tokens[1]) == 0) {
					found = i;
				}
			}
			if (found < 0) {
				fprintf(stderr, "satasset: %s:%d: no material '%s' in the mtllib files read before it\n", path, at.line, tokens[1]);
				failed = 1;
			} else {
				color = m->materials[found].color;
			}
		} else {
			fprintf(stderr, "satasset: %s:%d: '%s' is not a statement this converter reads\n", path, at.line, tokens[0]);
			failed = 1;
		}
	}
	free(text);
	if (!failed && m->face_count == 0) {
		fprintf(stderr, "satasset: %s: no faces\n", path);
		failed = 1;
	}
	return failed;
}

// A coordinate into fix16, rounded to the nearest step, halves away from zero; 1 when fix16 cannot hold it.
static int
to_fix16(double v, int32_t *out)
{
	if (!(v >= FIX16_LOWEST && v < FIX16_LIMIT)) {
		return 1;
	}
	double s = v * FIX16_ONE;
	double r = s < 0.0 ? -floor(-s + 0.5) : floor(s + 0.5);
	// Just under 32768.0 can round up to it, one past what fix16 holds.
	if (r >= FIX16_LIMIT * FIX16_ONE) {
		return 1;
	}
	*out = (int32_t)r;
	return 0;
}

// Every point's vertex, and normal, in fix16. The normals are normalized: libmic3d's light takes the dot
// product of a point's normal with each row of the light's intensity matrix as that channel's intensity
// (light.c), so a normal longer than one would light the point brighter than the light.
static int
points_fix16(const Model *m, const char *path, int32_t *points, int32_t *normals)
{
	for (int i = 0; i < m->point_count; i++) {
		const Vec3 *v = &m->v[m->points[i].v];
		int32_t *p = &points[i * 3];
		if (to_fix16(v->x, &p[0]) || to_fix16(v->y, &p[1]) || to_fix16(v->z, &p[2])) {
			fprintf(stderr, "satasset: %s: vertex %d is outside what fix16 holds (%g to under %g)\n", path,
				m->points[i].v + 1, FIX16_LOWEST, FIX16_LIMIT);
			return 1;
		}
		if (!normals) {
			continue;
		}
		const Vec3 *n = &m->vn[m->points[i].vn];
		double length = sqrt(n->x * n->x + n->y * n->y + n->z * n->z);
		int32_t *q = &normals[i * 3];
		if (!(length > 0.0) || to_fix16(n->x / length, &q[0]) || to_fix16(n->y / length, &q[1])
			|| to_fix16(n->z / length, &q[2])) {
			fprintf(stderr, "satasset: %s: normal %d has no direction\n", path, m->points[i].vn + 1);
			return 1;
		}
	}
	return 0;
}

static FILE *
open_or_fail(const char *path)
{
	FILE *f = fopen(path, "wb");
	if (!f) {
		fprintf(stderr, "satasset: %s: cannot write\n", path);
	}
	return f;
}

static int
close_or_fail(FILE *f, const char *path)
{
	if (fclose(f) != 0) {
		fprintf(stderr, "satasset: %s: cannot write\n", path);
		return 1;
	}
	return 0;
}

static const char *
base_name(const char *path)
{
	const char *base = path;
	for (const char *p = path; *p != '\0'; p++) {
		if (*p == '/' || *p == '\\') {
			base = p + 1;
		}
	}
	return base;
}

static void
print_vectors(FILE *f, const char *symbol, const char *upper, const char *what, const int32_t *values, int count)
{
	fprintf(f, "const fix16_vec3_t %s_%s[%s_POINTS] __attribute__((aligned(4))) = {\n", symbol, what, upper);
	for (int i = 0; i < count; i++) {
		fprintf(f, "\t{ %ld, %ld, %ld },\n", (long)values[i * 3], (long)values[i * 3 + 1], (long)values[i * 3 + 2]);
	}
	fprintf(f, "};\n");
	fprintf(f, "\n");
}

static int
write_header(const Model *m, const char *out_h, const char *in_base, const char *symbol, const char *upper)
{
	FILE *f = open_or_fail(out_h);
	if (!f) {
		return 1;
	}
	fprintf(f, "/* Generated by satasset from %s (%s): the build writes it again, do not edit. */\n", in_base, MODEL_FORMAT);
	fprintf(f, "#ifndef SATASSET_%s_H\n", upper);
	fprintf(f, "#define SATASSET_%s_H\n", upper);
	fprintf(f, "\n");
	fprintf(f, "#include <mic3d.h>\n");
	fprintf(f, "\n");
	fprintf(f, "#define %s_POINTS %d\n", upper, m->point_count);
	fprintf(f, "#define %s_POLYGONS %d\n", upper, m->face_count);
	fprintf(f, "\n");
	fprintf(f, "extern const fix16_vec3_t %s_points[%s_POINTS];\n", symbol, upper);
	if (m->normals == 1) {
		fprintf(f, "extern const fix16_vec3_t %s_normals[%s_POINTS];\n", symbol, upper);
	}
	fprintf(f, "extern const polygon_t %s_polygons[%s_POLYGONS];\n", symbol, upper);
	fprintf(f, "extern const attribute_t %s_attributes[%s_POLYGONS];\n", symbol, upper);
	fprintf(f, "extern const mesh_t %s;\n", symbol);
	fprintf(f, "\n");
	fprintf(f, "#endif\n");
	return close_or_fail(f, out_h);
}

static int
write_source(const Model *m, const char *out_c, const char *in_base, const char *h_base, const char *symbol,
	const char *upper, const int32_t *points, const int32_t *normals)
{
	FILE *f = open_or_fail(out_c);
	if (!f) {
		return 1;
	}
	fprintf(f, "/* Generated by satasset from %s (%s): the build writes it again, do not edit. */\n", in_base, MODEL_FORMAT);
	fprintf(f, "#include \"%s\"\n", h_base);
	fprintf(f, "\n");
	// Janus's static_assert takes the condition alone (assert.h, as libmic3d's types.h uses it), so the
	// reason goes on the line above, where the compiler's error points.
	fprintf(f, "/* More points than libmic3d transforms in a render call (CONFIG_MIC3D_POINTS_COUNT) fail here. */\n");
	fprintf(f, "static_assert(%s_POINTS <= CONFIG_MIC3D_POINTS_COUNT);\n", upper);
	fprintf(f, "\n");
	print_vectors(f, symbol, upper, "points", points, m->point_count);
	if (normals) {
		print_vectors(f, symbol, upper, "normals", normals, m->point_count);
	}
	fprintf(f, "const polygon_t %s_polygons[%s_POLYGONS] __attribute__((aligned(4))) = {\n", symbol, upper);
	for (int i = 0; i < m->face_count; i++) {
		const uint16_t *c = m->faces[i].corners;
		fprintf(f, "\t{ .flags = { .sort_type = %s, .plane_type = %s, .use_texture = false }, .indices = { .p = { %u, %u, %u, %u } } },\n",
			MESH_SORT_TYPE, MESH_PLANE_TYPE, (unsigned)c[0], (unsigned)c[1], (unsigned)c[2], (unsigned)c[3]);
	}
	fprintf(f, "};\n");
	fprintf(f, "\n");
	fprintf(f, "const attribute_t %s_attributes[%s_POLYGONS] __attribute__((aligned(4))) = {\n", symbol, upper);
	for (int i = 0; i < m->face_count; i++) {
		fprintf(f, "\t{ .control = { .raw = 0x%04X }, .draw_mode = { .raw = 0x%04X }, .palette_data = { .raw = 0x%04X }, .texture_slot = 0, .shading_slot = 0 },\n",
			(unsigned)MESH_CTRL, (unsigned)MESH_PMOD, (unsigned)m->faces[i].color);
	}
	fprintf(f, "};\n");
	fprintf(f, "\n");
	fprintf(f, "const mesh_t %s = {\n", symbol);
	fprintf(f, "\t.points = %s_points,\n", symbol);
	fprintf(f, "\t.points_count = %s_POINTS,\n", upper);
	if (normals) {
		fprintf(f, "\t.normals = %s_normals,\n", symbol);
	} else {
		fprintf(f, "\t.normals = NULL,\n");
	}
	fprintf(f, "\t.polygons = %s_polygons,\n", symbol);
	fprintf(f, "\t.attributes = %s_attributes,\n", symbol);
	fprintf(f, "\t.polygons_count = %s_POLYGONS,\n", upper);
	fprintf(f, "};\n");
	return close_or_fail(f, out_c);
}

// A path as a make rule takes it, which is how Ninja reads a depfile too: forward slashes, a space or a
// "#" kept in the name with a backslash (unescaped, they end the name or start a comment), "$" doubled.
static void
print_dep_path(FILE *f, const char *path)
{
	for (const char *p = path; *p != '\0'; p++) {
		if (*p == '\\') {
			fputc('/', f);
		} else if (*p == ' ' || *p == '#') {
			fputc('\\', f);
			fputc(*p, f);
		} else if (*p == '$') {
			fputs("$$", f);
		} else {
			fputc(*p, f);
		}
	}
}

static int
write_depfile(const Model *m, const char *depfile, const char *out_c)
{
	FILE *f = open_or_fail(depfile);
	if (!f) {
		return 1;
	}
	print_dep_path(f, out_c);
	fputc(':', f);
	for (int i = 0; i < m->dep_count; i++) {
		fputc(' ', f);
		print_dep_path(f, m->deps[i]);
	}
	fputc('\n', f);
	return close_or_fail(f, depfile);
}

static int
is_identifier(const char *s)
{
	if (!((*s >= 'A' && *s <= 'Z') || (*s >= 'a' && *s <= 'z') || *s == '_')) {
		return 0;
	}
	for (s++; *s != '\0'; s++) {
		if (!((*s >= 'A' && *s <= 'Z') || (*s >= 'a' && *s <= 'z') || (*s >= '0' && *s <= '9') || *s == '_')) {
			return 0;
		}
	}
	return 1;
}

static void
model_free(Model *m)
{
	free(m->v);
	free(m->vn);
	free(m->first);
	free(m->points);
	free(m->faces);
	for (int i = 0; i < m->material_count; i++) {
		free(m->materials[i].name);
	}
	free(m->materials);
	for (int i = 0; i < m->dep_count; i++) {
		free(m->deps[i]);
	}
	free(m->deps);
}

int
model_main(int argc, char **argv)
{
	const char *input = argv[2];
	const char *out_c = argv[3];
	const char *out_h = argv[4];
	const char *symbol = argv[5];
	if (!is_identifier(symbol)) {
		fprintf(stderr, "satasset: '%s' is not a C identifier\n", symbol);
		return 2;
	}
	const char *depfile = NULL;
	for (int i = 6; i < argc; i++) {
		if (strcmp(argv[i], "--depfile") == 0 && i + 1 < argc) {
			depfile = argv[++i];
		} else {
			fprintf(stderr, "satasset: '%s' is not an option of %s\n", argv[i], MODEL_FORMAT);
			fprintf(stderr, "usage: satasset %s <input.obj> <output.c> <output.h> <symbol> [--depfile <path>]\n", MODEL_FORMAT);
			return 2;
		}
	}

	char *upper = copy_string(symbol);
	for (char *p = upper; *p != '\0'; p++) {
		if (*p >= 'a' && *p <= 'z') {
			*p = (char)(*p - 'a' + 'A');
		}
	}

	Model m;
	memset(&m, 0, sizeof(m));
	m.normals = -1;
	int failed = read_obj(&m, input);
	int32_t *points = NULL;
	int32_t *normals = NULL;
	if (!failed) {
		points = (int32_t *)malloc((size_t)m.point_count * 3 * sizeof(int32_t));
		if (m.normals == 1) {
			normals = (int32_t *)malloc((size_t)m.point_count * 3 * sizeof(int32_t));
		}
		if (!points || (m.normals == 1 && !normals)) {
			die_memory();
		}
		failed = points_fix16(&m, input, points, normals);
	}
	if (!failed) {
		failed = write_header(&m, out_h, base_name(input), symbol, upper)
			|| write_source(&m, out_c, base_name(input), base_name(out_h), symbol, upper, points, normals)
			|| (depfile && write_depfile(&m, depfile, out_c));
	}
	free(points);
	free(normals);
	free(upper);
	model_free(&m);
	return failed ? 1 : 0;
}
