/**
 *    Name:         dae.c
 *    Description:  satasset's COLLADA reader (#1047, dae.h): the triangles of a .dae's scene, each corner's position, normal,
 *                  texture coordinate and colour, and each triangle's material, as gltf.c gives a glTF's.
 *    Version:      0.1.1
 *    Created:      26-12-2026
 *    Modified:     26-12-2026 (0.1.1: vcount is a polylist's alone, and the nodes gone through are counted, #1047)
 *    Author:       Sebastian Toyos
 *
 *    What it reads: the visual scene <scene> names, each node's matrix, translate, rotate and scale in the order they are
 *    written, its nodes and the ones instance_node names; of its geometries, the meshes' triangles, polylist and polygons, of
 *    three or four corners, with VERTEX, NORMAL, TEXCOORD and COLOR; of a material, its effect's diffuse colour or picture (an
 *    unlit effect's, constant, emission). up_axis is turned to Y, as libmic3d's other formats have it. The unit isn't
 *    applied: the numbers are the file's.
 *
 *    One file is one still model. What would leave part of it out is refused, naming the line and the element: a skin or a
 *    morph (instance_controller), lines, strips and fans, splines, skew and lookat, and any element this file doesn't know
 *    where a model's shape is. What says nothing of the shape is passed over: cameras, lights, animations, physics, extra.
 *    Nothing outside the file is read but its pictures: xml.c takes no external entity, and a url is an id of the file's.
 *
 *    Written from the COLLADA 1.4.1 and 1.5.0 specifications (Khronos); no other reader's code was read.
 */

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "dae.h"
#include "editor.h"
#include "xml.h"

// Nodes inside one another, instance_node's counted: more is a loop.
#define DEPTH_MAX 64
// Nodes gone through, a node counted each time it is drawn: the depth alone lets a file of 64 nodes, each with the next one
// twice, ask for 2 to the 64. libmic3d numbers a mesh's points in 16 bits, so a model of more nodes doesn't convert.
#define NODES_MAX 65536
// The offsets an <input> may have: this reader's bound.
#define OFFSET_MAX 63
// The most triangles, whose array doubles inside an int, as gltf.c's.
#define TRIANGLES_MAX (1 << 30)
#define DEGREES_HALF_TURN 180.0
#define PI 3.14159265358979323846

// A 4x4 matrix, row by row as COLLADA writes it.
typedef struct {
	double m[4][4];
} Matrix;

typedef struct {
	const char *path;
	Gltf *out;
	const XmlElement **ids;        // every element with an id
	int id_count, id_cap;
	const XmlElement **materials;  // the <material> of each of out's
	int triangle_cap;
	int nodes;                     // gone through, the same one again too
	int based;                     // the vertices counted before the geometry being read
} Dae;

// A source's numbers and how its accessor picks them: element i's number k is numbers[offset + i * stride + at[k]].
typedef struct {
	double *numbers;
	int count;
	int stride;
	int offset;
	int at[4];
	int width;                     // the numbers an element has, 4 at most
} Source;

// What of a corner an <input> gives.
typedef enum {
	GIVES_POSITION,
	GIVES_NORMAL,
	GIVES_COORD,
	GIVES_COLOR,
	GIVES_COUNT
} Gives;

typedef struct {
	const XmlElement *from[GIVES_COUNT];   // the <input>, NULL when there is none
	int offset[GIVES_COUNT];
	int set[GIVES_COUNT];
	Source source[GIVES_COUNT];
	int stride;
} Inputs;

static int
fail(const Dae *d, const XmlElement *e, const char *why, const char *what)
{
	fprintf(stderr, "satasset: %s: line %d: <%s>: %s%s\n", d->path, e->line, e->name, why, what);
	return 1;
}

static const XmlElement *
child_of(const XmlElement *e, const char *name)
{
	for (int i = 0; e && i < e->child_count; i++) {
		if (strcmp(e->children[i]->name, name) == 0) {
			return e->children[i];
		}
	}
	return NULL;
}

static int
one_of(const char *name, const char *const *names)
{
	for (; *names; names++) {
		if (strcmp(name, *names) == 0) {
			return 1;
		}
	}
	return 0;
}

static int
is_space(char c)
{
	return c == ' ' || c == '\t' || c == '\n' || c == '\r';
}

// An element's text without the spaces round it, in memory the caller frees.
static char *
text_of(const XmlElement *e)
{
	const char *from = e && e->text ? e->text : "";
	while (is_space(*from)) {
		from++;
	}
	char *text = editor_strdup(from);
	size_t n = strlen(text);
	while (n > 0 && is_space(text[n - 1])) {
		text[--n] = '\0';
	}
	return text;
}

// The numbers of an element's text; NULL, with the message said, when a word is none.
static double *
numbers_of(const Dae *d, const XmlElement *e, int *count)
{
	const char *p = e->text ? e->text : "";
	double *numbers = NULL;
	int cap = 0;
	*count = 0;
	for (;;) {
		while (is_space(*p)) {
			p++;
		}
		if (*count == cap) {
			cap = cap ? cap * 2 : 64;
			numbers = (double *)editor_grow(numbers, (size_t)cap, sizeof(double));
		}
		if (*p == '\0') {
			return numbers;
		}
		char *end;
		double value = strtod(p, &end);
		if (end == p || (*end != '\0' && !is_space(*end)) || !isfinite(value)) {
			char word[32];
			size_t n = 0;
			while (n + 1 < sizeof(word) && p[n] != '\0' && !is_space(p[n])) {
				word[n] = p[n];
				n++;
			}
			word[n] = '\0';
			(void)fail(d, e, "not a number: ", word);
			free(numbers);
			return NULL;
		}
		numbers[(*count)++] = value;
		p = end;
	}
}

// Exactly count numbers into out.
static int
numbers_exact(const Dae *d, const XmlElement *e, int count, double *out)
{
	int got;
	double *numbers = numbers_of(d, e, &got);
	if (!numbers) {
		return 1;
	}
	int failed = got != count ? fail(d, e, "it has another count of numbers than it takes", "") : 0;
	if (!failed) {
		memcpy(out, numbers, (size_t)count * sizeof(double));
	}
	free(numbers);
	return failed;
}

// A whole number of an attribute, otherwise when it isn't there.
static int
attribute_whole(const Dae *d, const XmlElement *e, const char *name, int otherwise, int *out)
{
	const char *value = xml_attribute(e, name);
	*out = otherwise;
	if (!value) {
		return otherwise < 0 ? fail(d, e, "it has no ", name) : 0;
	}
	char *end;
	long whole = strtol(value, &end, 10);
	if (end == value || *end != '\0' || whole < 0 || whole > TRIANGLES_MAX) {
		return fail(d, e, "not a whole number: ", value);
	}
	*out = (int)whole;
	return 0;
}

static void
ids_gather(Dae *d, const XmlElement *e)
{
	if (xml_attribute(e, "id")) {
		if (d->id_count == d->id_cap) {
			d->id_cap = d->id_cap ? d->id_cap * 2 : 64;
			d->ids = (const XmlElement **)editor_grow(d->ids, (size_t)d->id_cap, sizeof(*d->ids));
		}
		d->ids[d->id_count++] = e;
	}
	for (int i = 0; i < e->child_count; i++) {
		ids_gather(d, e->children[i]);
	}
}

static const XmlElement *
id_find(const Dae *d, const char *id, const char *name)
{
	for (int i = 0; i < d->id_count; i++) {
		if (strcmp(d->ids[i]->name, name) == 0 && strcmp(xml_attribute(d->ids[i], "id"), id) == 0) {
			return d->ids[i];
		}
	}
	return NULL;
}

// The element called name that an attribute of e, "#" and its id, names; NULL with the message said. A url of another file
// isn't followed.
static const XmlElement *
url_find(const Dae *d, const XmlElement *e, const char *attribute, const char *name)
{
	const char *url = xml_attribute(e, attribute);
	const XmlElement *found = url && url[0] == '#' ? id_find(d, url + 1, name) : NULL;
	if (!found) {
		char why[96];
		snprintf(why, sizeof(why), "its %s names no <%s> of the file: ", attribute, name);
		(void)fail(d, e, why, url ? url : "it has none");
	}
	return found;
}

static Matrix
matrix_identity(void)
{
	Matrix r;
	memset(&r, 0, sizeof(r));
	for (int i = 0; i < 4; i++) {
		r.m[i][i] = 1.0;
	}
	return r;
}

static Matrix
matrix_multiply(const Matrix *a, const Matrix *b)
{
	Matrix r;
	for (int i = 0; i < 4; i++) {
		for (int j = 0; j < 4; j++) {
			r.m[i][j] = 0.0;
			for (int k = 0; k < 4; k++) {
				r.m[i][j] += a->m[i][k] * b->m[k][j];
			}
		}
	}
	return r;
}

// degrees round an axis, counterclockwise as seen from its end.
static Matrix
matrix_rotate(const double *axis, double degrees)
{
	Matrix r = matrix_identity();
	double length = sqrt(axis[0] * axis[0] + axis[1] * axis[1] + axis[2] * axis[2]);
	if (!(length > 0.0)) {
		return r;
	}
	double x = axis[0] / length, y = axis[1] / length, z = axis[2] / length;
	double angle = degrees * PI / DEGREES_HALF_TURN;
	double s = sin(angle), c = cos(angle), o = 1.0 - c;
	r.m[0][0] = x * x * o + c;
	r.m[0][1] = x * y * o - z * s;
	r.m[0][2] = x * z * o + y * s;
	r.m[1][0] = y * x * o + z * s;
	r.m[1][1] = y * y * o + c;
	r.m[1][2] = y * z * o - x * s;
	r.m[2][0] = z * x * o - y * s;
	r.m[2][1] = z * y * o + x * s;
	r.m[2][2] = z * z * o + c;
	return r;
}

// A transform's element into world, after what is there. Returns 0, or 1 with the message said.
static int
matrix_apply(const Dae *d, const XmlElement *e, Matrix *world)
{
	Matrix own = matrix_identity();
	double n[16];
	if (strcmp(e->name, "matrix") == 0) {
		if (numbers_exact(d, e, 16, n)) {
			return 1;
		}
		memcpy(own.m, n, sizeof(own.m));
	} else if (strcmp(e->name, "rotate") == 0) {
		if (numbers_exact(d, e, 4, n)) {
			return 1;
		}
		own = matrix_rotate(n, n[3]);
	} else {
		int scale = strcmp(e->name, "scale") == 0;
		if (numbers_exact(d, e, 3, n)) {
			return 1;
		}
		for (int k = 0; k < 3; k++) {
			own.m[k][scale ? k : 3] = n[k];
		}
	}
	*world = matrix_multiply(world, &own);
	return 0;
}

// The normals' matrix: the inverse transpose of m's 3x3. Returns 1 when it has none.
static int
matrix_normals(const Matrix *m, double out[3][3])
{
	double c[3][3];
	for (int i = 0; i < 3; i++) {
		for (int j = 0; j < 3; j++) {
			int a = (i + 1) % 3, b = (i + 2) % 3, p = (j + 1) % 3, q = (j + 2) % 3;
			c[i][j] = m->m[a][p] * m->m[b][q] - m->m[a][q] * m->m[b][p];
		}
	}
	double determinant = m->m[0][0] * c[0][0] + m->m[0][1] * c[0][1] + m->m[0][2] * c[0][2];
	if (determinant == 0.0) {
		return 1;
	}
	for (int i = 0; i < 3; i++) {
		for (int j = 0; j < 3; j++) {
			out[i][j] = c[i][j] / determinant;
		}
	}
	return 0;
}

// The picture a <texture> names: its sampler's surface's image, or the image itself. Into the material.
static int
material_picture(const Dae *d, const XmlElement *profile, const XmlElement *texture, GltfMaterial *material)
{
	const char *sid = xml_attribute(texture, "texture");
	char *name = editor_strdup(sid ? sid : "");
	// The sampler's param, then its surface's; a file with neither gives the image's id here.
	for (int step = 0; step < 2; step++) {
		for (int i = 0; i < profile->child_count; i++) {
			const XmlElement *param = profile->children[i];
			const char *own = strcmp(param->name, "newparam") == 0 ? xml_attribute(param, "sid") : NULL;
			if (!own || strcmp(own, name) != 0) {
				continue;
			}
			const XmlElement *sampler = child_of(param, "sampler2D");
			const XmlElement *image = child_of(sampler, "instance_image");
			const char *url = image ? xml_attribute(image, "url") : NULL;
			const XmlElement *next = sampler ? child_of(sampler, "source") : child_of(child_of(param, "surface"), "init_from");
			if (url || next) {
				free(name);
				name = url ? editor_strdup(url + (url[0] == '#')) : text_of(next);
				break;
			}
		}
	}
	const XmlElement *image = id_find(d, name, "image");
	if (!image) {
		int failed = fail(d, texture, "it names no <image> of the file: ", name);
		free(name);
		return failed;
	}
	free(name);
	const XmlElement *from = child_of(image, "init_from");
	const XmlElement *ref = child_of(from, "ref");
	char *uri = text_of(ref ? ref : from);
	static const char scheme[] = "file://";
	const char *file = strncmp(uri, scheme, sizeof(scheme) - 1) == 0 ? uri + sizeof(scheme) - 1 : uri;
	// file:///C:/a.png is C:/a.png.
	file += file != uri && file[0] == '/' && file[1] != '\0' && file[2] == ':';
	if (file[0] == '\0') {
		free(uri);
		return fail(d, image, "it names no file", "");
	}
	size_t folder = 0;
	for (size_t i = 0; d->path[i] != '\0'; i++) {
		folder = d->path[i] == '/' || d->path[i] == '\\' ? i : folder;
	}
	char *base = editor_strdup(d->path);
	base[folder] = '\0';
	const char *why;
	material->picture = gltf_uri_path(folder ? base : ".", file, &why);
	free(base);
	if (!material->picture) {
		int failed = fail(d, ref ? ref : from, why, uri);
		free(uri);
		return failed;
	}
	free(uri);
	material->textured = 1;
	return 0;
}

// A material's name, and the diffuse colour or picture of its effect.
static int
material_read(const Dae *d, const XmlElement *e, GltfMaterial *material)
{
	static const char *const shaders[] = { "phong", "lambert", "blinn", "constant", NULL };
	const char *name = xml_attribute(e, "name");
	const char *id = xml_attribute(e, "id");
	material->name = editor_strdup(name ? name : id ? id : "");
	material->rgb[0] = material->rgb[1] = material->rgb[2] = 1.0;
	const XmlElement *instance = child_of(e, "instance_effect");
	if (!instance) {
		return fail(d, e, "it has no instance_effect", "");
	}
	const XmlElement *effect = url_find(d, instance, "url", "effect");
	if (!effect) {
		return 1;
	}
	const XmlElement *profile = child_of(effect, "profile_COMMON");
	const XmlElement *technique = child_of(profile, "technique");
	const XmlElement *shader = NULL;
	for (int i = 0; technique && !shader && i < technique->child_count; i++) {
		shader = one_of(technique->children[i]->name, shaders) ? technique->children[i] : NULL;
	}
	if (!shader) {
		return fail(d, effect, "it has no phong, lambert, blinn or constant of the common profile", "");
	}
	const XmlElement *diffuse = child_of(shader, strcmp(shader->name, "constant") == 0 ? "emission" : "diffuse");
	const XmlElement *texture = child_of(diffuse, "texture");
	if (texture) {
		return material_picture(d, profile, texture, material);
	}
	const XmlElement *color = child_of(diffuse, "color");
	if (!color) {
		return 0;
	}
	int count;
	double *numbers = numbers_of(d, color, &count);
	if (!numbers) {
		return 1;
	}
	int failed = count != 3 && count != 4 ? fail(d, color, "a colour is three numbers and an alpha", "") : 0;
	for (int k = 0; !failed && k < 3; k++) {
		material->rgb[k] = numbers[k];
		if (numbers[k] < 0.0 || numbers[k] > 1.0) {
			failed = fail(d, color, "a colour's channel is 0 to 1", "");
		}
	}
	free(numbers);
	return failed;
}

static int
materials_read(Dae *d, const XmlElement *root)
{
	int count = 0;
	for (int pass = 0; pass < 2; pass++) {
		count = 0;
		for (int l = 0; l < root->child_count; l++) {
			const XmlElement *library = root->children[l];
			for (int i = 0; strcmp(library->name, "library_materials") == 0 && i < library->child_count; i++) {
				const XmlElement *e = library->children[i];
				if (strcmp(e->name, "material") != 0) {
					continue;
				}
				if (pass > 0) {
					d->materials[count] = e;
					d->out->material_count = count + 1;
					if (material_read(d, e, &d->out->materials[count])) {
						return 1;
					}
				}
				count++;
			}
		}
		if (pass == 0) {
			d->out->materials = (GltfMaterial *)editor_alloc((size_t)count + 1, sizeof(GltfMaterial));
			d->materials = (const XmlElement **)editor_alloc((size_t)count + 1, sizeof(*d->materials));
		}
	}
	return 0;
}

// The numbers of the source an <input> names, wanted of them an element.
static int
source_read(const Dae *d, const XmlElement *input, int wanted, Source *source)
{
	const XmlElement *e = url_find(d, input, "source", "source");
	if (!e) {
		return 1;
	}
	const XmlElement *accessor = child_of(child_of(e, "technique_common"), "accessor");
	if (!accessor) {
		return fail(d, e, "it has no accessor", "");
	}
	const XmlElement *array = url_find(d, accessor, "source", "float_array");
	if (!array || attribute_whole(d, accessor, "count", -1, &source->count)
		|| attribute_whole(d, accessor, "stride", 1, &source->stride)
		|| attribute_whole(d, accessor, "offset", 0, &source->offset)) {
		return 1;
	}
	// A param with no name is a number to pass over.
	int params = 0, place = 0;
	for (int i = 0; i < accessor->child_count; i++) {
		const XmlElement *param = accessor->children[i];
		if (strcmp(param->name, "param") != 0) {
			continue;
		}
		if (xml_attribute(param, "name") && source->width < 4) {
			source->at[source->width++] = place;
		}
		place++;
		params++;
	}
	for (int k = 0; params == 0 && k < source->stride && k < 4; k++) {
		source->at[source->width++] = k;
	}
	if (source->width < wanted || place > source->stride) {
		return fail(d, accessor, "its params don't give the numbers its input takes", "");
	}
	int numbers;
	source->numbers = numbers_of(d, array, &numbers);
	if (!source->numbers) {
		return 1;
	}
	if ((double)source->offset + (double)source->count * source->stride > numbers) {
		return fail(d, accessor, "it goes past its float_array", "");
	}
	return 0;
}

static void
inputs_free(Inputs *inputs)
{
	for (int g = 0; g < GIVES_COUNT; g++) {
		free(inputs->source[g].numbers);
	}
}

// Takes an <input>: offset is its own, or that of the VERTEX whose <vertices> it is in.
static int
input_take(const Dae *d, const XmlElement *input, int offset, Inputs *inputs)
{
	static const char *const names[GIVES_COUNT] = { "POSITION", "NORMAL", "TEXCOORD", "COLOR" };
	const char *semantic = xml_attribute(input, "semantic");
	int set;
	if (attribute_whole(d, input, "set", 0, &set)) {
		return 1;
	}
	for (int g = 0; semantic && g < GIVES_COUNT; g++) {
		// Of several, the first set's.
		if (strcmp(semantic, names[g]) == 0 && (!inputs->from[g] || set < inputs->set[g])) {
			inputs->from[g] = input;
			inputs->offset[g] = offset;
			inputs->set[g] = set;
		}
	}
	return 0;
}

static int
inputs_read(const Dae *d, const XmlElement *primitive, Inputs *inputs)
{
	static const int wanted[GIVES_COUNT] = { 3, 3, 2, 3 };
	for (int i = 0; i < primitive->child_count; i++) {
		const XmlElement *input = primitive->children[i];
		if (strcmp(input->name, "input") != 0) {
			continue;
		}
		int offset;
		const char *semantic = xml_attribute(input, "semantic");
		if (attribute_whole(d, input, "offset", -1, &offset)) {
			return 1;
		}
		if (offset > OFFSET_MAX) {
			return fail(d, input, "an offset past any this reader takes", "");
		}
		inputs->stride = offset + 1 > inputs->stride ? offset + 1 : inputs->stride;
		if (semantic && strcmp(semantic, "VERTEX") == 0) {
			const XmlElement *vertices = url_find(d, input, "source", "vertices");
			if (!vertices) {
				return 1;
			}
			for (int k = 0; k < vertices->child_count; k++) {
				if (strcmp(vertices->children[k]->name, "input") == 0 && input_take(d, vertices->children[k], offset, inputs)) {
					return 1;
				}
			}
		} else if (input_take(d, input, offset, inputs)) {
			return 1;
		}
	}
	if (!inputs->from[GIVES_POSITION]) {
		return fail(d, primitive, "it has no VERTEX with a POSITION", "");
	}
	for (int g = 0; g < GIVES_COUNT; g++) {
		if (inputs->from[g] && source_read(d, inputs->from[g], wanted[g], &inputs->source[g])) {
			return 1;
		}
	}
	return 0;
}

// A corner from its indices, one an offset.
static int
corner_make(const Dae *d, const XmlElement *p, const Inputs *inputs, const double *indices, const Matrix *world,
	double normals[3][3], GltfCorner *corner)
{
	double got[GIVES_COUNT][4] = { { 0.0 }, { 0.0 }, { 0.0, 1.0 }, { 1.0, 1.0, 1.0 } };
	memset(corner, 0, sizeof(*corner));
	for (int g = 0; g < GIVES_COUNT; g++) {
		const Source *source = &inputs->source[g];
		if (!inputs->from[g]) {
			continue;
		}
		double index = indices[inputs->offset[g]];
		if (!(index >= 0.0 && index < source->count) || floor(index) != index) {
			return fail(d, p, "an index past what it names has: of ", xml_attribute(inputs->from[g], "semantic"));
		}
		for (int k = 0; k < source->width; k++) {
			got[g][k] = source->numbers[source->offset + (int)index * source->stride + source->at[k]];
		}
		if (g == GIVES_POSITION) {
			corner->vertex = d->based + (int)index;
		}
	}
	const double *v = got[GIVES_POSITION], *n = got[GIVES_NORMAL];
	for (int k = 0; k < 3; k++) {
		corner->pos[k] = world->m[k][0] * v[0] + world->m[k][1] * v[1] + world->m[k][2] * v[2] + world->m[k][3];
		if (inputs->from[GIVES_NORMAL]) {
			corner->normal[k] = normals[k][0] * n[0] + normals[k][1] * n[1] + normals[k][2] * n[2];
		}
		double c = got[GIVES_COLOR][k];
		corner->color[k] = c < 0.0 ? 0.0 : c > 1.0 ? 1.0 : c;
	}
	// COLLADA's t goes up from the picture's bottom row, gltf.h's v down from its top.
	corner->uv[0] = got[GIVES_COORD][0];
	corner->uv[1] = 1.0 - got[GIVES_COORD][1];
	return 0;
}

static GltfTriangle *
triangle_new(Dae *d)
{
	Gltf *out = d->out;
	if (out->triangle_count == d->triangle_cap) {
		d->triangle_cap = d->triangle_cap ? d->triangle_cap * 2 : 64;
		out->triangles = (GltfTriangle *)editor_grow(out->triangles, (size_t)d->triangle_cap, sizeof(GltfTriangle));
	}
	return &out->triangles[out->triangle_count++];
}

// A face of corners corners, whose indices are at indices: a triangle, or the two of four corners.
static int
face_read(Dae *d, const XmlElement *p, const Inputs *inputs, const double *indices, int corners, const Matrix *world,
	double normals[3][3], int material)
{
	GltfCorner made[4];
	if (corners < 3 || corners > 4) {
		return fail(d, p, "a face has three or four corners: the VDP1 draws quadrangles (split it in the modelling tool)", "");
	}
	for (int k = 0; k < corners; k++) {
		if (corner_make(d, p, inputs, indices + (size_t)k * (size_t)inputs->stride, world, normals, &made[k])) {
			return 1;
		}
	}
	for (int t = 0; t < corners - 2; t++) {
		if (d->out->triangle_count >= TRIANGLES_MAX) {
			return fail(d, p, "too many triangles", "");
		}
		GltfTriangle *triangle = triangle_new(d);
		triangle->corners[0] = made[0];
		triangle->corners[1] = made[1 + t];
		triangle->corners[2] = made[2 + t];
		triangle->material = material;
	}
	return 0;
}

// The faces of a <p>, of the corners counts gives, or three each when it is NULL, or one with all of them when faces is -1.
static int
faces_read(Dae *d, const XmlElement *p, const Inputs *inputs, const double *counts, int faces, const Matrix *world,
	double normals[3][3], int material)
{
	int got;
	double *indices = numbers_of(d, p, &got);
	if (!indices) {
		return 1;
	}
	int whole = faces < 0;
	int failed = whole && got % inputs->stride != 0 ? fail(d, p, "its indices aren't one an input a corner", "") : 0;
	double at = 0.0;
	for (int f = 0; !failed && f < (whole ? 1 : faces); f++) {
		double corners = whole ? got / inputs->stride : counts ? counts[f] : 3.0;
		if (!(corners >= 0.0) || (at + corners) * inputs->stride > got || floor(corners) != corners) {
			failed = fail(d, p, "it has fewer indices than its faces take", "");
			break;
		}
		failed = face_read(d, p, inputs, indices + (size_t)at * (size_t)inputs->stride, (int)corners, world, normals, material);
		at += corners;
	}
	if (!failed && at * inputs->stride != got) {
		failed = fail(d, p, "it has more indices than its faces take", "");
	}
	free(indices);
	return failed;
}

// The material a primitive's symbol is bound to by its instance_geometry; -1 when it names none.
static int
material_of(const Dae *d, const XmlElement *instance, const XmlElement *primitive, int *material)
{
	const char *symbol = xml_attribute(primitive, "material");
	*material = -1;
	if (!symbol) {
		return 0;
	}
	const XmlElement *common = child_of(child_of(instance, "bind_material"), "technique_common");
	for (int i = 0; common && i < common->child_count; i++) {
		const XmlElement *bound = common->children[i];
		const char *own = strcmp(bound->name, "instance_material") == 0 ? xml_attribute(bound, "symbol") : NULL;
		if (!own || strcmp(own, symbol) != 0) {
			continue;
		}
		const XmlElement *target = url_find(d, bound, "target", "material");
		for (int m = 0; target && m < d->out->material_count; m++) {
			if (d->materials[m] == target) {
				*material = m;
				return 0;
			}
		}
		return target ? fail(d, bound, "its target is in no library_materials", "") : 1;
	}
	return fail(d, primitive, "no instance_material of its instance_geometry has its material's symbol: ", symbol);
}

static int
primitive_read(Dae *d, const XmlElement *instance, const XmlElement *e, const Matrix *world, int *vertices)
{
	Inputs inputs;
	memset(&inputs, 0, sizeof(inputs));
	double normals[3][3] = { { 0.0 } };
	int count = 0, material = -1;
	int polygons = strcmp(e->name, "polygons") == 0;
	int failed = material_of(d, instance, e, &material) || attribute_whole(d, e, "count", polygons ? 0 : -1, &count)
		|| inputs_read(d, e, &inputs);
	int has = inputs.from[GIVES_NORMAL] != NULL;
	if (!failed && d->out->normals >= 0 && d->out->normals != has) {
		failed = fail(d, e, "some of the scene's faces have a NORMAL and some don't: libmic3d takes a normal for every point or none", "");
	}
	if (!failed && has && matrix_normals(world, normals)) {
		failed = fail(d, instance, "its nodes' matrix flattens it, so its normals have no direction", "");
	}
	if (!failed) {
		d->out->normals = has;
		*vertices = inputs.source[GIVES_POSITION].count;
	}
	int counted = 0;
	// Only a polylist has one: another's is refused below, as any element it doesn't take.
	int polylist = strcmp(e->name, "polylist") == 0;
	const XmlElement *vcount = polylist ? child_of(e, "vcount") : NULL;
	double *counts = !failed && vcount ? numbers_of(d, vcount, &counted) : NULL;
	failed = failed || (vcount && !counts);
	if (!failed && polylist && counted != count) {
		failed = fail(d, vcount ? vcount : e, "it hasn't a count of corners a face", "");
	}
	int paragraphs = 0;
	for (int i = 0; !failed && i < e->child_count; i++) {
		static const char *const known[] = { "input", "extra", NULL };
		const XmlElement *p = e->children[i];
		if (strcmp(p->name, "p") == 0) {
			paragraphs++;
			failed = faces_read(d, p, &inputs, counts, polygons ? -1 : count, world, normals, material);
		} else if (!one_of(p->name, known) && !(polylist && strcmp(p->name, "vcount") == 0)) {
			failed = fail(d, p, "not an element this converter reads in <", e->name);
		}
	}
	if (!failed && !polygons && paragraphs != (count > 0)) {
		failed = fail(d, e, "it hasn't one <p> for its faces", "");
	}
	free(counts);
	inputs_free(&inputs);
	return failed;
}

static int
geometry_read(Dae *d, const XmlElement *instance, const Matrix *world)
{
	static const char *const primitives[] = { "triangles", "polylist", "polygons", NULL };
	static const char *const passed[] = { "source", "vertices", "extra", NULL };
	const XmlElement *geometry = url_find(d, instance, "url", "geometry");
	if (!geometry) {
		return 1;
	}
	int vertices = 0;
	for (int i = 0; i < geometry->child_count; i++) {
		const XmlElement *mesh = geometry->children[i];
		if (strcmp(mesh->name, "asset") == 0 || strcmp(mesh->name, "extra") == 0) {
			continue;
		}
		if (strcmp(mesh->name, "mesh") != 0) {
			return fail(d, mesh, "a geometry this converter doesn't read: only a <mesh>", "");
		}
		for (int k = 0; k < mesh->child_count; k++) {
			const XmlElement *e = mesh->children[k];
			if (one_of(e->name, primitives)) {
				if (primitive_read(d, instance, e, world, &vertices)) {
					return 1;
				}
			} else if (!one_of(e->name, passed)) {
				return fail(d, e, "not an element this converter reads: a mesh is drawn from triangles, polylist and polygons", "");
			}
		}
	}
	if (vertices > TRIANGLES_MAX - d->based) {
		return fail(d, instance, "more vertices than this converter counts", "");
	}
	d->based += vertices;
	d->out->vertex_count = d->based;
	return 0;
}

static int
node_read(Dae *d, const XmlElement *node, const Matrix *parent, int depth)
{
	static const char *const transforms[] = { "matrix", "translate", "rotate", "scale", NULL };
	static const char *const passed[] = { "asset", "instance_camera", "instance_light", "extra", NULL };
	Matrix world = *parent;
	if (++d->nodes > NODES_MAX) {
		return fail(d, node, "more nodes than this converter goes through, each time one is drawn counted", "");
	}
	// The transforms come first in a node, whatever order a tool writes the rest in.
	for (int i = 0; i < node->child_count; i++) {
		if (one_of(node->children[i]->name, transforms) && matrix_apply(d, node->children[i], &world)) {
			return 1;
		}
	}
	for (int i = 0; i < node->child_count; i++) {
		const XmlElement *e = node->children[i];
		int failed = 0;
		if (strcmp(e->name, "instance_geometry") == 0) {
			failed = geometry_read(d, e, &world);
		} else if (strcmp(e->name, "node") == 0 || strcmp(e->name, "instance_node") == 0) {
			const XmlElement *inside = strcmp(e->name, "node") == 0 ? e : url_find(d, e, "url", "node");
			if (inside && depth >= DEPTH_MAX) {
				return fail(d, e, "nodes too deep, or in a loop", "");
			}
			failed = !inside || node_read(d, inside, &world, depth + 1);
		} else if (strcmp(e->name, "instance_controller") == 0) {
			failed = fail(d, e, "a skin or a morph is not read: export the frame's mesh with its modifiers applied", "");
		} else if (!one_of(e->name, transforms) && !one_of(e->name, passed)) {
			failed = fail(d, e, "not an element this converter reads in a node", "");
		}
		if (failed) {
			return 1;
		}
	}
	return 0;
}

// The matrix that turns the file's axes to X right, Y up and Z to the eye.
static int
axes_read(const Dae *d, const XmlElement *root, Matrix *world)
{
	const XmlElement *e = child_of(child_of(root, "asset"), "up_axis");
	char *axis = text_of(e);
	int failed = 0;
	*world = matrix_identity();
	if (strcmp(axis, "Z_UP") == 0) {
		static const Matrix turned = { { { 1, 0, 0, 0 }, { 0, 0, 1, 0 }, { 0, -1, 0, 0 }, { 0, 0, 0, 1 } } };
		*world = turned;
	} else if (strcmp(axis, "X_UP") == 0) {
		static const Matrix turned = { { { 0, -1, 0, 0 }, { 1, 0, 0, 0 }, { 0, 0, 1, 0 }, { 0, 0, 0, 1 } } };
		*world = turned;
	} else if (e && strcmp(axis, "Y_UP") != 0) {
		failed = fail(d, e, "not one of COLLADA's axes: ", axis);
	}
	free(axis);
	return failed;
}

static int
scene_read(Dae *d, const XmlElement *root)
{
	if (strcmp(root->name, "COLLADA") != 0) {
		return fail(d, root, "the file is no COLLADA model", "");
	}
	ids_gather(d, root);
	Matrix world;
	if (axes_read(d, root, &world) || materials_read(d, root)) {
		return 1;
	}
	const XmlElement *instance = child_of(child_of(root, "scene"), "instance_visual_scene");
	if (!instance) {
		return fail(d, root, "it has no scene to draw: no <instance_visual_scene>", "");
	}
	const XmlElement *scene = url_find(d, instance, "url", "visual_scene");
	if (!scene) {
		return 1;
	}
	for (int i = 0; i < scene->child_count; i++) {
		if (strcmp(scene->children[i]->name, "node") == 0 && node_read(d, scene->children[i], &world, 0)) {
			return 1;
		}
	}
	if (d->out->triangle_count == 0) {
		return fail(d, scene, "no triangles in the scene", "");
	}
	return 0;
}

int
dae_read(const char *path, Gltf *out)
{
	Dae d;
	size_t size;
	memset(&d, 0, sizeof(d));
	memset(out, 0, sizeof(*out));
	out->normals = -1;
	d.path = path;
	d.out = out;
	char *text = editor_read(path, &size);
	XmlElement *root = xml_parse(path, text, size);
	free(text);
	out->deps = (char **)editor_alloc(1, sizeof(char *));
	out->deps[0] = editor_strdup(path);
	out->dep_count = 1;
	int failed = scene_read(&d, root);
	xml_free(root);
	free(d.ids);
	free(d.materials);
	return failed;
}
