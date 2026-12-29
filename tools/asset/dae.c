/**
 *    Name:         dae.c
 *    Description:  satasset's COLLADA reader (#1047, dae.h): the triangles of a .dae's scene, each corner's position, normal,
 *                  texture coordinate and colour, and each triangle's material, as gltf.c gives a glTF's.
 *    Version:      0.2.1
 *    Created:      26-12-2026
 *    Modified:     29-12-2026 (0.2.1: a mirroring node's faces look out, as gltf.c's, #1214)
 *                  29-12-2026 (0.2.0: a skin's joints and weights, and the animations' channels, #1088)
 *                  26-12-2026 (0.1.1: vcount is a polylist's alone, and the nodes gone through are counted, #1047)
 *    Author:       Sebastian Toyos
 *
 *    What it reads: the visual scene <scene> names, each node's matrix, translate, rotate and scale in the order they are
 *    written, its nodes and the ones instance_node names; of its geometries, the meshes' triangles, polylist and polygons, of
 *    three or four corners, with VERTEX, NORMAL, TEXCOORD and COLOR; of a material, its effect's diffuse colour or picture (an
 *    unlit effect's, constant, emission). up_axis is turned to Y, as libmic3d's other formats have it. The unit isn't
 *    applied: the numbers are the file's. A face that its nodes' matrices mirror (a negative scale on one or three axes, a
 *    chain's counted together) has its corners turned round, so its front stays the file's (#1214).
 *
 *    A skin (instance_controller, #1088): bind_shape_matrix, the joints by sid (Name_array) or id (IDREF_array), their
 *    inverse bind matrices and any count of weights a vertex, -1 the bind shape, into what gltf.c gives of a glTF's skin.
 *    An animation (#1088): the channels of the nodes' transforms, whole (a matrix) or a member (X, ANGLE, "(n)"), LINEAR,
 *    STEP, BEZIER and HERMITE, a matrix's numbers each on its own as the specification interpolates them; a clip of
 *    <library_animation_clips> is an animation, and with none the file's channels are one (animations_list).
 *
 *    What would leave part of the model out or move it wrong is refused, naming the line and the element: a morph, lines,
 *    strips and fans, splines, skew and lookat, CARDINAL and BSPLINE curves, "(i)(j)" of a matrix, and any element this file
 *    doesn't know where a model's shape is. What says nothing of the shape is passed over: cameras, lights, their
 *    channels, physics, extra.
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
// The most joints a vertex is on: this reader's bound.
#define INFLUENCES_MAX 256
// A curve's control point may be past its segment's ends by this part of it, a number rounded in the file, and the halvings
// that find the curve's parameter at a time, past a double's bits.
#define CURVE_SLACK 1e-4
#define CURVE_HALVINGS 60

// A 4x4 matrix, row by row as COLLADA writes it.
typedef struct {
	double m[4][4];
} Matrix;

// A node the scene draws, with its matrix in it, and where those under it end.
typedef struct {
	const XmlElement *node;
	Matrix world;
	int depth;
	int end;
} Place;

// A transform's numbers where an animation has them, and which of them a channel has written.
typedef struct {
	const XmlElement *e;
	double n[16];
	unsigned moved;
} Posed;

// The skin of the geometry being read (#1088).
typedef struct {
	Matrix shape;                  // bind_shape_matrix
	int count;                     // its vertices
	Matrix *blend;                 // each one's matrix, from the bind shape to the scene
	int *joint;                    // the joint that weighs most on it, -1 the bind shape
	double *lost;
} Skin;

// A channel of an animation, read.
typedef struct {
	const XmlElement *channel, *transform;
	int member;                    // of the transform's numbers, -1 all
	int width;                     // the numbers a key has
	int keys;
	double *times, *values;
	double *in, *out;              // a curve's tangents, a time and a value a key
	char **ways;                   // each key's interpolation, NULL all LINEAR
	char *text;                    // the ways' characters
} Channel;

typedef struct {
	const char *path;
	Gltf *out;
	const XmlElement **ids;        // every element with an id
	int id_count, id_cap;
	const XmlElement **materials;  // the <material> of each of out's
	int triangle_cap;
	int nodes;                     // gone through, the same one again too
	int based;                     // the vertices counted before the geometry being read
	Matrix axes;                   // the file's up_axis turned to Y
	const XmlElement *scene;       // the <visual_scene> drawn
	Place *places;                 // made for the first skin
	int place_count;
	int *joint_places;             // of each of out's joints
	Posed *posed;
	int posed_count;
	const Skin *skin;              // NULL with none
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

static int
transform_count(const XmlElement *e)
{
	return strcmp(e->name, "matrix") == 0 ? 16 : strcmp(e->name, "rotate") == 0 ? 4 : 3;
}

// A transform's numbers: the file's, or where the pose has them.
static int
transform_numbers(const Dae *d, const XmlElement *e, double *out)
{
	for (int i = 0; i < d->posed_count; i++) {
		if (d->posed[i].e == e) {
			memcpy(out, d->posed[i].n, (size_t)transform_count(e) * sizeof(double));
			return 0;
		}
	}
	return numbers_exact(d, e, transform_count(e), out);
}

// A transform's element into world, after what is there. Returns 0, or 1 with the message said.
static int
matrix_apply(const Dae *d, const XmlElement *e, Matrix *world)
{
	Matrix own = matrix_identity();
	double n[16];
	if (transform_numbers(d, e, n)) {
		return 1;
	}
	if (strcmp(e->name, "matrix") == 0) {
		memcpy(own.m, n, sizeof(own.m));
	} else if (strcmp(e->name, "rotate") == 0) {
		own = matrix_rotate(n, n[3]);
	} else {
		int scale = strcmp(e->name, "scale") == 0;
		for (int k = 0; k < 3; k++) {
			own.m[k][scale ? k : 3] = n[k];
		}
	}
	*world = matrix_multiply(world, &own);
	return 0;
}

// A node's own transforms into world, in the order they are written.
static int
node_world(const Dae *d, const XmlElement *node, Matrix *world)
{
	static const char *const transforms[] = { "matrix", "translate", "rotate", "scale", NULL };
	for (int i = 0; i < node->child_count; i++) {
		if (one_of(node->children[i]->name, transforms) && matrix_apply(d, node->children[i], world)) {
			return 1;
		}
	}
	return 0;
}

static double
matrix_determinant(const Matrix *m)
{
	return m->m[0][0] * (m->m[1][1] * m->m[2][2] - m->m[1][2] * m->m[2][1])
		- m->m[0][1] * (m->m[1][0] * m->m[2][2] - m->m[1][2] * m->m[2][0])
		+ m->m[0][2] * (m->m[1][0] * m->m[2][1] - m->m[1][1] * m->m[2][0]);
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

// The accessor of the <source> an <input> names, the array it reads, and how.
static int
accessor_of(const Dae *d, const XmlElement *input, const char *kind, const XmlElement **accessor, const XmlElement **array,
	int *count, int *stride, int *offset)
{
	const XmlElement *e = url_find(d, input, "source", "source");
	if (!e) {
		return 1;
	}
	*accessor = child_of(child_of(e, "technique_common"), "accessor");
	if (!*accessor) {
		return fail(d, e, "it has no accessor", "");
	}
	*array = url_find(d, *accessor, "source", kind);
	return !*array || attribute_whole(d, *accessor, "count", -1, count) || attribute_whole(d, *accessor, "stride", 1, stride)
		|| attribute_whole(d, *accessor, "offset", 0, offset);
}

// Every number of the elements of the source an input names, count of stride each, in memory the caller frees; NULL with
// the message said.
static double *
floats_read(const Dae *d, const XmlElement *input, int *count, int *stride)
{
	const XmlElement *accessor, *array;
	int offset, got;
	if (accessor_of(d, input, "float_array", &accessor, &array, count, stride, &offset)) {
		return NULL;
	}
	double *numbers = numbers_of(d, array, &got);
	if (numbers && (*stride < 1 || (double)offset + (double)*count * *stride > got)) {
		(void)fail(d, accessor, "it goes past its float_array", "");
		free(numbers);
		return NULL;
	}
	if (numbers) {
		memmove(numbers, numbers + offset, (size_t)*count * (size_t)*stride * sizeof(double));
	}
	return numbers;
}

// The names of the source an input names, a Name_array's, or, where by_id is given, an IDREF_array's, which sets it: the
// caller frees them and text, their characters. NULL with the message said.
static char **
names_read(const Dae *d, const XmlElement *input, int *count, char **text, int *by_id)
{
	const XmlElement *e = url_find(d, input, "source", "source");
	const int ids = by_id && child_of(e, "IDREF_array");
	const XmlElement *accessor, *array;
	int stride, offset;
	if (!e || accessor_of(d, input, ids ? "IDREF_array" : "Name_array", &accessor, &array, count, &stride, &offset)) {
		return NULL;
	}
	if (by_id) {
		*by_id = ids;
	}
	*text = text_of(array);
	char **words = NULL;
	int got = 0, cap = 0;
	for (char *p = *text; *p != '\0';) {
		if (got == cap) {
			cap = cap ? cap * 2 : 64;
			words = (char **)editor_grow(words, (size_t)cap, sizeof(char *));
		}
		words[got++] = p;
		while (*p != '\0' && !is_space(*p)) {
			p++;
		}
		while (is_space(*p)) {
			*p++ = '\0';
		}
	}
	if (stride != 1 || (double)offset + (double)*count > got) {
		(void)fail(d, accessor, "it goes past its names, or takes more than one an element", "");
		free(words);
		free(*text);
		*text = NULL;
		return NULL;
	}
	if (words) {
		memmove(words, words + offset, (size_t)*count * sizeof(char *));
		return words;
	}
	return (char **)editor_alloc(1, sizeof(char *));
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
	double normals[3][3], GltfCorner *corner, int *mirrored)
{
	double got[GIVES_COUNT][4] = { { 0.0 }, { 0.0 }, { 0.0, 1.0 }, { 1.0, 1.0, 1.0 } };
	memset(corner, 0, sizeof(*corner));
	int vertex = 0;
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
			vertex = (int)index;
			corner->vertex = d->based + vertex;
		}
	}
	const double *v = got[GIVES_POSITION], *n = got[GIVES_NORMAL];
	// A skin's vertex goes by its own matrix from the bind shape, the node's not in it (#1088).
	const Matrix *shape = d->skin ? &d->skin->shape : NULL;
	Matrix own;
	double own_normals[3][3];
	corner->joint = -1;
	if (d->skin) {
		own = matrix_multiply(&d->skin->blend[vertex], shape);
		world = &own;
		normals = own_normals;
		if (inputs->from[GIVES_NORMAL] && matrix_normals(&own, own_normals)) {
			return fail(d, p, "a vertex its joints flatten, which leaves its normal nowhere to point", "");
		}
		corner->joint = d->skin->joint[vertex];
		corner->lost = d->skin->lost[vertex];
	}
	// By the matrix that moves the point, every node over it in it: two mirrors in a chain are none.
	*mirrored = matrix_determinant(world) < 0.0;
	for (int k = 0; k < 3; k++) {
		corner->bound[k] = shape ? shape->m[k][0] * v[0] + shape->m[k][1] * v[1] + shape->m[k][2] * v[2] + shape->m[k][3] : v[k];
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
	int mirrored[4];
	if (corners < 3 || corners > 4) {
		return fail(d, p, "a face has three or four corners: the VDP1 draws quadrangles (split it in the modelling tool)", "");
	}
	for (int k = 0; k < corners; k++) {
		if (corner_make(d, p, inputs, indices + (size_t)k * (size_t)inputs->stride, world, normals, &made[k],
			&mirrored[k])) {
			return 1;
		}
	}
	for (int t = 0; t < corners - 2; t++) {
		if (d->out->triangle_count >= TRIANGLES_MAX) {
			return fail(d, p, "too many triangles", "");
		}
		GltfTriangle *triangle = triangle_new(d);
		triangle->corners[0] = made[0];
		// A mirror, of its nodes or of its joints, turns a face's front to the back: the order turns it round, as gltf.c's.
		triangle->corners[1] = made[mirrored[0] ? 2 + t : 1 + t];
		triangle->corners[2] = made[mirrored[0] ? 1 + t : 2 + t];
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
	if (!failed && d->skin && inputs.source[GIVES_POSITION].count != d->skin->count) {
		failed = fail(d, e, "its skin's vertex_weights are of another count of vertices", "");
	}
	if (!failed && d->out->normals >= 0 && d->out->normals != has) {
		failed = fail(d, e, "some of the scene's faces have a NORMAL and some don't: libmic3d takes a normal for every point or none", "");
	}
	if (!failed && has && !d->skin && matrix_normals(world, normals)) {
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
geometry_read(Dae *d, const XmlElement *instance, const XmlElement *geometry, const Matrix *world)
{
	static const char *const primitives[] = { "triangles", "polylist", "polygons", NULL };
	static const char *const passed[] = { "source", "vertices", "extra", NULL };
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

// ---------- Skins (#1088) ----------

// The nodes drawn under node, itself first, with their matrices: the joints' are asked for before the walk is at them.
static int
place_read(Dae *d, const XmlElement *node, const Matrix *parent, int depth)
{
	Matrix world = *parent;
	if (d->place_count >= NODES_MAX) {
		return fail(d, node, "more nodes than this converter goes through, each time one is drawn counted", "");
	}
	if (node_world(d, node, &world)) {
		return 1;
	}
	const int own = d->place_count;
	d->places = (Place *)editor_grow(d->places, (size_t)own + 1, sizeof(Place));
	d->places[own] = (Place){ node, world, depth, 0 };
	d->place_count++;
	for (int i = 0; i < node->child_count; i++) {
		const XmlElement *e = node->children[i];
		const int inline_node = strcmp(e->name, "node") == 0;
		if (!inline_node && strcmp(e->name, "instance_node") != 0) {
			continue;
		}
		const XmlElement *inside = inline_node ? e : url_find(d, e, "url", "node");
		if (inside && depth >= DEPTH_MAX) {
			return fail(d, e, "nodes too deep, or in a loop", "");
		}
		if (!inside || place_read(d, inside, &world, depth + 1)) {
			return 1;
		}
	}
	d->places[own].end = d->place_count;
	return 0;
}

static int
places_make(Dae *d)
{
	if (d->place_count > 0) {
		return 0;
	}
	for (int i = 0; i < d->scene->child_count; i++) {
		if (strcmp(d->scene->children[i]->name, "node") == 0 && place_read(d, d->scene->children[i], &d->axes, 0)) {
			return 1;
		}
	}
	return 0;
}

// Where the node is first drawn, -1 when the scene doesn't draw it.
static int
place_of(const Dae *d, const XmlElement *node)
{
	for (int i = 0; i < d->place_count; i++) {
		if (d->places[i].node == node) {
			return i;
		}
	}
	return -1;
}

// The least deep of the places from from to before end whose node has that sid, the first of them: -1 with none.
static int
place_of_sid(const Dae *d, const char *sid, int from, int end)
{
	int found = -1;
	for (int i = from; i < end; i++) {
		const char *own = xml_attribute(d->places[i].node, "sid");
		if (own && strcmp(own, sid) == 0 && (found < 0 || d->places[i].depth < d->places[found].depth)) {
			found = i;
		}
	}
	return found;
}

// The place of a joint's node: an IDREF_array names it by its id, a Name_array by its sid, looked for under each of the
// instance_controller's <skeleton>s in turn (COLLADA 1.4.1, <skin>, p. 5-115), and, with none, in the whole scene.
static int
joint_place(const Dae *d, const XmlElement *instance, const char *name, int by_id)
{
	if (by_id) {
		const XmlElement *node = id_find(d, name, "node");
		return node ? place_of(d, node) : -1;
	}
	int found = -1, skeletons = 0;
	for (int i = 0; found < 0 && i < instance->child_count; i++) {
		if (strcmp(instance->children[i]->name, "skeleton") != 0) {
			continue;
		}
		char *url = text_of(instance->children[i]);
		const XmlElement *node = url[0] == '#' ? id_find(d, url + 1, "node") : NULL;
		const int root = node ? place_of(d, node) : -1;
		free(url);
		skeletons++;
		found = root < 0 ? -1 : place_of_sid(d, name, root, d->places[root].end);
	}
	return skeletons ? found : place_of_sid(d, name, 0, d->place_count);
}

static void
matrix_columns(const Matrix *m, double *out)
{
	for (int r = 0; r < 4; r++) {
		for (int c = 0; c < 4; c++) {
			out[c * 4 + r] = m->m[r][c];
		}
	}
}

// The model's joint of the node at place bound by ibm: every skin's are one list, a node bound the same way once, so meshes
// that share an armature share its joints.
static int
joint_of(Dae *d, int place, const Matrix *ibm)
{
	Gltf *out = d->out;
	double bind[16];
	matrix_columns(ibm, bind);
	for (int j = 0; j < out->joint_count; j++) {
		if (d->joint_places[j] == place && memcmp(out->inverse_binds[j], bind, sizeof(bind)) == 0) {
			return j;
		}
	}
	const int j = out->joint_count;
	const size_t count = (size_t)j + 1;
	d->joint_places = (int *)editor_grow(d->joint_places, count, sizeof(int));
	out->joints = (double (*)[16])editor_grow(out->joints, count, sizeof(*out->joints));
	out->inverse_binds = (double (*)[16])editor_grow(out->inverse_binds, count, sizeof(*out->inverse_binds));
	out->joint_names = (char **)editor_grow(out->joint_names, count, sizeof(char *));
	d->joint_places[j] = place;
	matrix_columns(&d->places[place].world, out->joints[j]);
	memcpy(out->inverse_binds[j], bind, sizeof(bind));
	const XmlElement *node = d->places[place].node;
	const char *name = xml_attribute(node, "name");
	name = name ? name : xml_attribute(node, "id");
	name = name ? name : xml_attribute(node, "sid");
	out->joint_names[j] = editor_strdup(name ? name : "");
	out->joint_count++;
	return j;
}

static void
skin_free(Skin *skin)
{
	free(skin->blend);
	free(skin->joint);
	free(skin->lost);
}

// The inputs JOINT and second of an element of the skin, <joints> or <vertex_weights>.
static int
skin_inputs(const Dae *d, const XmlElement *e, const char *second, const XmlElement *inputs[2])
{
	inputs[0] = inputs[1] = NULL;
	for (int i = 0; i < e->child_count; i++) {
		const XmlElement *input = e->children[i];
		const char *semantic = strcmp(input->name, "input") == 0 ? xml_attribute(input, "semantic") : NULL;
		if (semantic && strcmp(semantic, "JOINT") == 0) {
			inputs[0] = input;
		} else if (semantic && strcmp(semantic, second) == 0) {
			inputs[1] = input;
		}
	}
	return inputs[0] && inputs[1] ? 0 : fail(d, e, "it has no JOINT and ", second);
}

// A skin's joints: each one's in the model, and the matrix it takes a point of the bind shape to the scene by.
typedef struct {
	int count;
	int *model;
	Matrix *matrix;
} Joints;

static int
skin_joints(Dae *d, const XmlElement *instance, const XmlElement *skin, Joints *joints)
{
	const XmlElement *e = child_of(skin, "joints");
	const XmlElement *inputs[2];
	if (!e) {
		return fail(d, skin, "it has no <joints>", "");
	}
	if (skin_inputs(d, e, "INV_BIND_MATRIX", inputs)) {
		return 1;
	}
	int binds_count = 0, stride = 0, by_id = 0, failed = 0;
	char *text = NULL;
	char **names = names_read(d, inputs[0], &joints->count, &text, &by_id);
	double *binds = names ? floats_read(d, inputs[1], &binds_count, &stride) : NULL;
	if (!binds) {
		failed = 1;
	} else if (joints->count < 1) {
		failed = fail(d, e, "no joints", "");
	} else if (stride != 16 || binds_count != joints->count) {
		failed = fail(d, e, "its INV_BIND_MATRIX isn't a matrix a joint", "");
	}
	if (!failed) {
		joints->model = (int *)editor_alloc((size_t)joints->count, sizeof(int));
		joints->matrix = (Matrix *)editor_alloc((size_t)joints->count, sizeof(Matrix));
	}
	for (int j = 0; !failed && j < joints->count; j++) {
		const int place = joint_place(d, instance, names[j], by_id);
		if (place < 0) {
			failed = fail(d, e, "a joint that is no node the scene draws, under its <skeleton>s: ", names[j]);
			break;
		}
		Matrix bind;
		memcpy(bind.m, binds + (size_t)j * 16, sizeof(bind.m));
		joints->model[j] = joint_of(d, place, &bind);
		// The joint's matrix in the scene, the axes turned in it. Neither the node that holds the instance_controller nor the
		// skeleton's own matrix is applied: the specification's text skins in the object space of that node, relative to the
		// skeleton's (p. 4-7 and 4-8), and says that with those the same it is world-space skinning. The world-space one is
		// taken, as glTF's, and as the files exporters write are meant.
		joints->matrix[j] = matrix_multiply(&d->places[place].world, &bind);
	}
	free(binds);
	free(names);
	free(text);
	return failed;
}

// The weights of each vertex, normalized (<v>, "Weights should be normalized before use", p. 5-132): its matrix, the joint
// that weighs most on it and the part that is on others.
static int
skin_weights(Dae *d, const XmlElement *skin, const Joints *joints, Skin *out)
{
	const XmlElement *e = child_of(skin, "vertex_weights");
	const XmlElement *inputs[2];
	if (!e) {
		return fail(d, skin, "it has no <vertex_weights>", "");
	}
	int offsets[2], count;
	if (skin_inputs(d, e, "WEIGHT", inputs) || attribute_whole(d, e, "count", -1, &count)
		|| attribute_whole(d, inputs[0], "offset", -1, &offsets[0]) || attribute_whole(d, inputs[1], "offset", -1, &offsets[1])) {
		return 1;
	}
	if (offsets[0] > OFFSET_MAX || offsets[1] > OFFSET_MAX) {
		return fail(d, e, "an offset past any this reader takes", "");
	}
	const int stride = (offsets[0] > offsets[1] ? offsets[0] : offsets[1]) + 1;
	const XmlElement *vcount = child_of(e, "vcount");
	const XmlElement *v = child_of(e, "v");
	if (!vcount || !v) {
		return fail(d, e, "it has no <vcount> and <v>", "");
	}
	int weight_count = 0, weight_stride = 0, counted = 0, got = 0, failed = 0;
	double *weights = floats_read(d, inputs[1], &weight_count, &weight_stride);
	double *counts = weights ? numbers_of(d, vcount, &counted) : NULL;
	double *indices = counts ? numbers_of(d, v, &got) : NULL;
	if (!indices) {
		failed = 1;
	} else if (weight_stride != 1) {
		failed = fail(d, e, "its WEIGHT isn't a number a weight", "");
	} else if (counted != count) {
		failed = fail(d, vcount, "it hasn't a count of joints a vertex", "");
	}
	if (!failed) {
		out->count = count;
		out->blend = (Matrix *)editor_alloc((size_t)count, sizeof(Matrix));
		out->joint = (int *)editor_alloc((size_t)count, sizeof(int));
		out->lost = (double *)editor_alloc((size_t)count, sizeof(double));
	}
	size_t at = 0;
	for (int i = 0; !failed && i < count; i++) {
		int named[INFLUENCES_MAX];
		double weighs[INFLUENCES_MAX], sum = 0.0;
		char why[128] = "";
		const double n = counts[i];
		if (!(n >= 0.0 && n <= INFLUENCES_MAX) || floor(n) != n) {
			snprintf(why, sizeof(why), "vertex %d: its count of joints is no number to %d", i, INFLUENCES_MAX);
		} else if ((at + (size_t)n) * (size_t)stride > (size_t)got) {
			snprintf(why, sizeof(why), "vertex %d: its <v> has fewer indices than its joints take", i);
		}
		for (int k = 0; why[0] == '\0' && k < (int)n; k++, at++) {
			const double joint = indices[at * (size_t)stride + (size_t)offsets[0]];
			const double weight = indices[at * (size_t)stride + (size_t)offsets[1]];
			if (!(joint >= -1.0 && joint < joints->count) || floor(joint) != joint) {
				snprintf(why, sizeof(why), "vertex %d names joint %g, and its skin has %d", i, joint, joints->count);
			} else if (!(weight >= 0.0 && weight < weight_count) || floor(weight) != weight) {
				snprintf(why, sizeof(why), "vertex %d names weight %g, and its skin has %d", i, weight, weight_count);
			} else if (weights[(int)weight] < 0.0) {
				snprintf(why, sizeof(why), "vertex %d: a weight of %g", i, weights[(int)weight]);
			} else {
				// Joint -1 is the bind shape, which no joint moves (<v>, p. 5-132).
				named[k] = (int)joint;
				weighs[k] = weights[(int)weight];
				sum += weighs[k];
			}
		}
		if (why[0] == '\0' && !(sum > 0.0)) {
			snprintf(why, sizeof(why), "vertex %d's weights add up to %g", i, sum);
		}
		if (why[0] != '\0') {
			failed = fail(d, v, why, "");
			break;
		}
		Matrix *blend = &out->blend[i];
		for (int k = 0; k < (int)n; k++) {
			const Matrix *m = named[k] < 0 ? &d->axes : &joints->matrix[named[k]];
			for (int r = 0; r < 4; r++) {
				for (int c = 0; c < 4; c++) {
					blend->m[r][c] += weighs[k] / sum * m->m[r][c];
				}
			}
			named[k] = named[k] < 0 ? -1 : joints->model[named[k]];
		}
		out->joint[i] = -1;
		gltf_weights_most(named, weighs, (int)n, &out->joint[i], &out->lost[i]);
	}
	if (!failed && at * (size_t)stride != (size_t)got) {
		failed = fail(d, v, "it has more indices than its vertices' joints take", "");
	}
	free(weights);
	free(counts);
	free(indices);
	return failed;
}

// The skin an instance_controller draws, and the geometry it is of.
static int
skin_read(Dae *d, const XmlElement *instance, Skin *out, const XmlElement **geometry)
{
	const XmlElement *controller = url_find(d, instance, "url", "controller");
	if (!controller) {
		return 1;
	}
	const XmlElement *skin = child_of(controller, "skin");
	if (!skin) {
		return fail(d, controller, "a controller with no <skin>: a morph is not read, export the frame's mesh with it applied", "");
	}
	const char *source = xml_attribute(skin, "source");
	if (source && source[0] == '#' && id_find(d, source + 1, "controller")) {
		return fail(d, skin, "a skin over another controller, a morph, is not read: apply it in the modelling tool", "");
	}
	*geometry = url_find(d, skin, "source", "geometry");
	if (!*geometry) {
		return 1;
	}
	out->shape = matrix_identity();
	const XmlElement *shape = child_of(skin, "bind_shape_matrix");
	double n[16];
	if (shape) {
		if (numbers_exact(d, shape, 16, n)) {
			return 1;
		}
		memcpy(out->shape.m, n, sizeof(out->shape.m));
	}
	if (places_make(d)) {
		return 1;
	}
	Joints joints = { 0 };
	const int failed = skin_joints(d, instance, skin, &joints) || skin_weights(d, skin, &joints, out);
	free(joints.model);
	free(joints.matrix);
	return failed;
}

// The geometry an instance_controller draws, skinned.
static int
controller_read(Dae *d, const XmlElement *instance)
{
	Skin skin;
	memset(&skin, 0, sizeof(skin));
	const XmlElement *geometry = NULL;
	int failed = skin_read(d, instance, &skin, &geometry);
	if (!failed) {
		const Matrix identity = matrix_identity();
		d->skin = &skin;
		d->out->skins = 1;
		failed = geometry_read(d, instance, geometry, &identity);
		d->skin = NULL;
	}
	skin_free(&skin);
	return failed;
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
	if (node_world(d, node, &world)) {
		return 1;
	}
	for (int i = 0; i < node->child_count; i++) {
		const XmlElement *e = node->children[i];
		int failed = 0;
		if (strcmp(e->name, "instance_geometry") == 0) {
			const XmlElement *geometry = url_find(d, e, "url", "geometry");
			d->out->meshes_unskinned++;
			failed = !geometry || geometry_read(d, e, geometry, &world);
		} else if (strcmp(e->name, "node") == 0 || strcmp(e->name, "instance_node") == 0) {
			const XmlElement *inside = strcmp(e->name, "node") == 0 ? e : url_find(d, e, "url", "node");
			if (inside && depth >= DEPTH_MAX) {
				return fail(d, e, "nodes too deep, or in a loop", "");
			}
			failed = !inside || node_read(d, inside, &world, depth + 1);
		} else if (strcmp(e->name, "instance_controller") == 0) {
			failed = controller_read(d, e);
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

// ---------- Animations (#1088) ----------

// Every element with that id, whatever it is; NULL when there is none.
static const XmlElement *
id_any(const Dae *d, const char *id)
{
	for (int i = 0; i < d->id_count; i++) {
		if (strcmp(xml_attribute(d->ids[i], "id"), id) == 0) {
			return d->ids[i];
		}
	}
	return NULL;
}

// The element under e whose sid that is, the least deep and first of them: a sid is found breadth first (COLLADA 1.4.1,
// "COLLADA Target Addressing", p. 3-3), and the elements between may be skipped (p. 3-4).
static const XmlElement *
sid_under(const XmlElement *e, const char *sid)
{
	const XmlElement **queue = (const XmlElement **)editor_alloc(1, sizeof(*queue));
	const XmlElement *found = NULL;
	int count = 1, cap = 1;
	queue[0] = e;
	for (int at = 0; !found && at < count; at++) {
		for (int i = 0; !found && i < queue[at]->child_count; i++) {
			const XmlElement *child = queue[at]->children[i];
			const char *own = xml_attribute(child, "sid");
			if (own && strcmp(own, sid) == 0) {
				found = child;
				continue;
			}
			if (count == cap) {
				cap *= 2;
				queue = (const XmlElement **)editor_grow(queue, (size_t)cap, sizeof(*queue));
			}
			queue[count++] = child;
		}
	}
	free(queue);
	return found;
}

// The member of a transform a target's last part names: by its name, ANGLE or X, Y and Z, or by its place, "(n)".
static int
member_read(const Dae *d, const XmlElement *channel, const XmlElement *transform, const char *member, int *out)
{
	const int count = transform_count(transform);
	if (member[0] == '(') {
		char *end;
		long n = strtol(member + 1, &end, 10);
		// A matrix has "(i)(j)" too, and the specification doesn't say which of the two is the row: refused.
		if (end == member + 1 || strcmp(end, ")") != 0 || n < 0 || n >= count) {
			return fail(d, channel, "a member this converter doesn't read, of a transform's numbers only \"(n)\": ", member);
		}
		*out = (int)n;
		return 0;
	}
	static const char *const names[] = { "X", "Y", "Z", "ANGLE" };
	const int named = strcmp(transform->name, "matrix") == 0 ? 0 : strcmp(transform->name, "rotate") == 0 ? 4 : 3;
	for (int k = 0; k < named; k++) {
		if (strcmp(member, names[k]) == 0) {
			*out = k;
			return 0;
		}
	}
	return fail(d, channel, "its transform has no member named ", member);
}

// What a channel moves: the transform of a node and which of its numbers, -1 all of them. transform is NULL for a channel
// of something else, a camera or a light, which says nothing of the shape.
static int
target_read(const Dae *d, const XmlElement *channel, const XmlElement **transform, int *member)
{
	static const char *const transforms[] = { "matrix", "translate", "rotate", "scale", NULL };
	const char *target = xml_attribute(channel, "target");
	*transform = NULL;
	*member = -1;
	if (!target || target[0] == '.') {
		return fail(d, channel, "a target that is no id and its sids: ", target ? target : "it has none");
	}
	char *path = editor_strdup(target);
	char *part = strchr(path, '/');
	if (part) {
		*part++ = '\0';
	}
	const XmlElement *first = id_any(d, path);
	const XmlElement *at = first;
	int failed = 0;
	if (!first) {
		failed = fail(d, channel, "its target names nothing of the file: ", target);
	} else if (strcmp(first->name, "node") != 0) {
		at = NULL;
	} else if (!part) {
		failed = fail(d, channel, "its target names a node and no transform of it: ", target);
	}
	while (!failed && at && part) {
		char *next = strchr(part, '/');
		if (next) {
			*next++ = '\0';
		}
		const XmlElement *found = sid_under(at, part);
		// A sid may have dots in it, so the whole part is tried before what is after its last one is taken as a member.
		const char *tail = NULL;
		if (!found && !next) {
			char *cut = strchr(part, '(');
			cut = cut ? cut : strrchr(part, '.');
			if (cut) {
				tail = target + strlen(target) - strlen(cut) + (cut[0] == '.');
				*cut = '\0';
				found = sid_under(at, part);
			}
		}
		if (!found) {
			failed = fail(d, channel, "its target names no sid of its node: ", target);
		} else if (!next) {
			if (!one_of(found->name, transforms)) {
				failed = fail(d, channel, "its target is no matrix, translate, rotate or scale: ", target);
			} else if (tail) {
				failed = member_read(d, channel, found, tail, member);
			}
			*transform = failed ? NULL : found;
		}
		at = found;
		part = next;
	}
	free(path);
	return failed;
}

static void
channel_free(Channel *c)
{
	free(c->times);
	free(c->values);
	free(c->in);
	free(c->out);
	free(c->ways);
	free(c->text);
}

// The control points of the cubic from key k to the next, a time and a value each (COLLADA 1.4.1, "Curve Interpolation",
// p. 4-3 to 4-5): BEZIER gives them, C0 the OUT_TANGENT of key k and C1 the IN_TANGENT of the next; HERMITE gives the
// tangents there, T0 = 3 (C0 - P0) and T1 = 3 (P1 - C1).
static void
curve_of(const Channel *c, int k, double time[4], double value[4])
{
	time[0] = c->times[k];
	time[3] = c->times[k + 1];
	value[0] = c->values[k];
	value[3] = c->values[k + 1];
	if (strcmp(c->ways[k], "HERMITE") == 0) {
		time[1] = time[0] + c->out[k * 2] / 3.0;
		value[1] = value[0] + c->out[k * 2 + 1] / 3.0;
		time[2] = time[3] - c->in[(k + 1) * 2] / 3.0;
		value[2] = value[3] - c->in[(k + 1) * 2 + 1] / 3.0;
	} else {
		time[1] = c->out[k * 2];
		value[1] = c->out[k * 2 + 1];
		time[2] = c->in[(k + 1) * 2];
		value[2] = c->in[(k + 1) * 2 + 1];
	}
}

static int
curved(const char *way)
{
	return strcmp(way, "BEZIER") == 0 || strcmp(way, "HERMITE") == 0;
}

// A channel's sampler into c: its keys, their numbers and how each segment goes to the next.
static int
sampler_read(const Dae *d, const XmlElement *channel, Channel *c)
{
	static const char *const semantics[] = { "INPUT", "OUTPUT", "INTERPOLATION", "IN_TANGENT", "OUT_TANGENT" };
	const XmlElement *sampler = url_find(d, channel, "source", "sampler");
	if (!sampler) {
		return 1;
	}
	const XmlElement *inputs[5] = { NULL };
	for (int i = 0; i < sampler->child_count; i++) {
		const char *semantic = xml_attribute(sampler->children[i], "semantic");
		for (int k = 0; semantic && k < 5; k++) {
			inputs[k] = strcmp(semantic, semantics[k]) == 0 ? sampler->children[i] : inputs[k];
		}
	}
	if (!inputs[0] || !inputs[1]) {
		return fail(d, sampler, "it has no INPUT and OUTPUT", "");
	}
	int stride, count;
	c->times = floats_read(d, inputs[0], &c->keys, &stride);
	if (!c->times) {
		return 1;
	}
	if (stride != 1 || c->keys < 1) {
		return fail(d, sampler, "its INPUT isn't a time a key", "");
	}
	for (int k = 1; k < c->keys; k++) {
		if (!(c->times[k] > c->times[k - 1])) {
			return fail(d, sampler, "its times don't rise", "");
		}
	}
	c->values = floats_read(d, inputs[1], &count, &stride);
	if (!c->values) {
		return 1;
	}
	if (count != c->keys || stride != c->width) {
		return fail(d, sampler, "its OUTPUT hasn't, for each key, as many numbers as its channel moves", "");
	}
	// With none every segment is LINEAR, the specification's default (<control_vertices>, p. 5-30).
	if (!inputs[2]) {
		return 0;
	}
	c->ways = names_read(d, inputs[2], &count, &c->text, NULL);
	if (!c->ways) {
		return 1;
	}
	if (count != c->keys) {
		return fail(d, sampler, "its INTERPOLATION isn't one a key", "");
	}
	int curves = 0;
	for (int k = 0; k < c->keys; k++) {
		// STEP isn't of 1.4.1's common profile: 1.5 and the exporters write it.
		if (strcmp(c->ways[k], "LINEAR") != 0 && strcmp(c->ways[k], "STEP") != 0 && !curved(c->ways[k])) {
			return fail(d, sampler, "an interpolation this converter doesn't read, LINEAR, STEP, BEZIER and HERMITE alone: ",
				c->ways[k]);
		}
		curves += k + 1 < c->keys && curved(c->ways[k]);
	}
	if (!curves) {
		return 0;
	}
	//? How the tangents of a key of several numbers are laid out isn't in the specification: a curve is read of one number.
	if (c->width != 1) {
		return fail(d, sampler, "a BEZIER or HERMITE curve of several numbers a key: key each member apart, or bake it", "");
	}
	if (!inputs[3] || !inputs[4]) {
		return fail(d, sampler, "a curve with no IN_TANGENT and OUT_TANGENT", "");
	}
	for (int side = 0; side < 2; side++) {
		double *tangents = floats_read(d, inputs[3 + side], &count, &stride);
		*(side ? &c->out : &c->in) = tangents;
		if (!tangents) {
			return 1;
		}
		if (count != c->keys || stride != 2) {
			return fail(d, sampler, "its tangents aren't a time and a value a key", "");
		}
	}
	for (int k = 0; k + 1 < c->keys; k++) {
		double time[4], value[4];
		if (!curved(c->ways[k])) {
			continue;
		}
		curve_of(c, k, time, value);
		const double slack = (time[3] - time[0]) * CURVE_SLACK;
		for (int i = 1; i < 3; i++) {
			if (!(time[i] >= time[0] - slack && time[i] <= time[3] + slack)) {
				return fail(d, sampler, "a curve whose control points go past its keys' times, and could go back in time", "");
			}
		}
	}
	return 0;
}

static double
cubic(const double p[4], double s)
{
	const double u = 1.0 - s;
	return u * u * u * p[0] + 3.0 * u * u * s * p[1] + 3.0 * u * s * s * p[2] + s * s * s * p[3];
}

// The channel's numbers at time: before the first key and after the last they stay.
static void
channel_value(const Channel *c, double time, double *out)
{
	int k = 0;
	while (k + 1 < c->keys && c->times[k + 1] <= time) {
		k++;
	}
	const double *from = c->values + (size_t)k * (size_t)c->width;
	const char *way = c->ways ? c->ways[k] : "LINEAR";
	if (k + 1 >= c->keys || time <= c->times[k] || strcmp(way, "STEP") == 0) {
		memcpy(out, from, (size_t)c->width * sizeof(double));
	} else if (curved(way)) {
		double times[4], values[4], low = 0.0, high = 1.0;
		curve_of(c, k, times, values);
		// The curve's parameter at that time: its times only go up.
		for (int i = 0; i < CURVE_HALVINGS; i++) {
			const double middle = (low + high) / 2.0;
			*(cubic(times, middle) < time ? &low : &high) = middle;
		}
		out[0] = cubic(values, (low + high) / 2.0);
	} else {
		const double part = (time - c->times[k]) / (c->times[k + 1] - c->times[k]);
		for (int i = 0; i < c->width; i++) {
			out[i] = from[i] + (from[i + c->width] - from[i]) * part;
		}
	}
}

// Every <channel> of an <animation> and of the ones inside it.
static void
channels_gather(const XmlElement *animation, const XmlElement ***channels, int *count, int *cap)
{
	for (int i = 0; i < animation->child_count; i++) {
		const XmlElement *e = animation->children[i];
		if (strcmp(e->name, "animation") == 0) {
			channels_gather(e, channels, count, cap);
		} else if (strcmp(e->name, "channel") == 0) {
			if (*count == *cap) {
				*cap = *cap ? *cap * 2 : 64;
				*channels = (const XmlElement **)editor_grow(*channels, (size_t)*cap, sizeof(**channels));
			}
			(*channels)[(*count)++] = e;
		}
	}
}

// The elements of that name in the root's libraries of that one, into list.
static int
library_gather(const XmlElement *root, const char *library, const char *name, const XmlElement ***list)
{
	int count = 0;
	*list = NULL;
	for (int l = 0; l < root->child_count; l++) {
		const XmlElement *from = root->children[l];
		for (int i = 0; strcmp(from->name, library) == 0 && i < from->child_count; i++) {
			if (strcmp(from->children[i]->name, name) == 0) {
				*list = (const XmlElement **)editor_grow(*list, (size_t)count + 1, sizeof(**list));
				(*list)[count++] = from->children[i];
			}
		}
	}
	return count;
}

static const char *
animation_name(const XmlElement *e)
{
	const char *name = xml_attribute(e, "name");
	const char *id = xml_attribute(e, "id");
	return name ? name : id ? id : "";
}

// Whether a channel may move a node: it names one, or nothing, which is refused when the animation is read.
static int
moves_nodes(const Dae *d, const XmlElement *const *animations, int count)
{
	const XmlElement **channels = NULL;
	int channel_count = 0, cap = 0, moves = 0;
	for (int a = 0; a < count; a++) {
		channels_gather(animations[a], &channels, &channel_count, &cap);
	}
	for (int c = 0; !moves && c < channel_count; c++) {
		const char *target = xml_attribute(channels[c], "target");
		char *id = editor_strdup(target ? target : "");
		char *slash = strchr(id, '/');
		if (slash) {
			*slash = '\0';
		}
		const XmlElement *e = id_any(d, id);
		moves = !e || strcmp(e->name, "node") == 0;
		free(id);
	}
	free(channels);
	return moves;
}

// The animations' names into the model, as gltf.c's: of a file with clips (<library_animation_clips>) each clip is one;
// of one without, all its <animation>s are one, by its name or id when there is one, as exporters that keep a whole action
// in one write, and "all" when there are several, as those that write one a bone do.
static void
animations_list(Dae *d, const XmlElement *root)
{
	const XmlElement **clips, **animations;
	int clip_count = library_gather(root, "library_animation_clips", "animation_clip", &clips);
	int count = library_gather(root, "library_animations", "animation", &animations);
	const int whole = clip_count == 0 && count > 0 && moves_nodes(d, animations, count);
	d->out->animations = (char **)editor_alloc((size_t)clip_count + 1, sizeof(char *));
	for (int i = 0; i < clip_count; i++) {
		d->out->animations[i] = editor_strdup(animation_name(clips[i]));
	}
	if (whole) {
		d->out->animations[0] = editor_strdup(count == 1 ? animation_name(animations[0]) : "all");
	}
	d->out->animation_count = clip_count ? clip_count : whole;
	free(clips);
	free(animations);
}

// A clip's start or end, otherwise when it has none.
static int
clip_time(const Dae *d, const XmlElement *clip, const char *name, double otherwise, double *out)
{
	const char *value = xml_attribute(clip, name);
	*out = otherwise;
	if (value) {
		char *end;
		*out = strtod(value, &end);
		if (end == value || *end != '\0' || !isfinite(*out)) {
			return fail(d, clip, "not a time: ", value);
		}
	}
	return 0;
}

// The posed numbers of a transform, the file's until a channel writes them.
static Posed *
posed_of(Dae *d, const XmlElement *transform)
{
	for (int i = 0; i < d->posed_count; i++) {
		if (d->posed[i].e == transform) {
			return &d->posed[i];
		}
	}
	Posed made;
	memset(&made, 0, sizeof(made));
	made.e = transform;
	if (numbers_exact(d, transform, transform_count(transform), made.n)) {
		return NULL;
	}
	d->posed = (Posed *)editor_grow(d->posed, (size_t)d->posed_count + 1, sizeof(Posed));
	d->posed[d->posed_count] = made;
	return &d->posed[d->posed_count++];
}

// The channels of the animations, a clip's or all, into read, those that move a node alone.
static int
channels_read(const Dae *d, const XmlElement *const *animations, int count, Channel **read, int *read_count)
{
	const XmlElement **channels = NULL;
	int channel_count = 0, cap = 0, failed = 0;
	for (int a = 0; a < count; a++) {
		channels_gather(animations[a], &channels, &channel_count, &cap);
	}
	*read = (Channel *)editor_alloc((size_t)channel_count + 1, sizeof(Channel));
	*read_count = 0;
	for (int i = 0; !failed && i < channel_count; i++) {
		Channel *c = &(*read)[*read_count];
		failed = target_read(d, channels[i], &c->transform, &c->member);
		if (!failed && c->transform) {
			c->channel = channels[i];
			c->width = c->member < 0 ? transform_count(c->transform) : 1;
			(*read_count)++;
			failed = sampler_read(d, channels[i], c);
		}
	}
	free(channels);
	return failed;
}

// Puts the transforms where the animation pose names has them, at pose's frame.
static int
animation_pose(Dae *d, const XmlElement *root, GltfPose *pose)
{
	int which = -1;
	for (int i = d->out->animation_count - 1; i >= 0; i--) {
		which = strcmp(d->out->animations[i], pose->animation) == 0 ? i : which;
	}
	if (which < 0) {
		fprintf(stderr, "satasset: %s: no animation named '%s'\n", d->path, pose->animation);
		return 1;
	}
	const XmlElement **clips, **animations;
	int clip_count = library_gather(root, "library_animation_clips", "animation_clip", &clips);
	int count = library_gather(root, "library_animations", "animation", &animations);
	const XmlElement *clip = clip_count ? clips[which] : NULL;
	int failed = 0;
	if (clip) {
		count = 0;
		for (int i = 0; !failed && i < clip->child_count; i++) {
			if (strcmp(clip->children[i]->name, "instance_animation") == 0) {
				animations = (const XmlElement **)editor_grow(animations, (size_t)count + 1, sizeof(*animations));
				animations[count] = url_find(d, clip->children[i], "url", "animation");
				failed = !animations[count++];
			}
		}
	}
	Channel *channels = NULL;
	int channel_count = 0;
	failed = failed || channels_read(d, animations, count, &channels, &channel_count);
	double start = 0.0, end = 0.0;
	size_t total = 0;
	for (int c = 0; !failed && c < channel_count; c++) {
		total += (size_t)channels[c].keys;
		const double last = channels[c].times[channels[c].keys - 1];
		end = c == 0 || last > end ? last : end;
	}
	if (!failed && total == 0) {
		fprintf(stderr, "satasset: %s: the animation '%s' moves no node\n", d->path, pose->animation);
		failed = 1;
	}
	if (!failed && clip) {
		failed = clip_time(d, clip, "start", 0.0, &start) || clip_time(d, clip, "end", end, &end);
		if (!failed && end < start) {
			failed = fail(d, clip, "it ends before it starts", "");
		}
	}
	if (!failed) {
		// A clip's moments are its two ends and the keys between.
		double *times = (double *)editor_alloc(total + 2, sizeof(double));
		int kept = 0;
		if (clip) {
			times[kept++] = start;
			times[kept++] = end;
		}
		for (int c = 0; c < channel_count; c++) {
			for (int k = 0; k < channels[c].keys; k++) {
				const double at = channels[c].times[k];
				if (!clip || (at > start && at < end)) {
					times[kept++] = at;
				}
			}
		}
		double time;
		gltf_pose_time(times, kept, pose, &time);
		free(times);
		for (int c = 0; !failed && c < channel_count; c++) {
			const Channel *channel = &channels[c];
			Posed *posed = posed_of(d, channel->transform);
			if (!posed) {
				failed = 1;
				break;
			}
			const unsigned mask = channel->member < 0 ? (1u << channel->width) - 1u : 1u << channel->member;
			if (posed->moved & mask) {
				failed = fail(d, channel->channel, "another channel of the animation moves the same number: ",
					xml_attribute(channel->channel, "target"));
				break;
			}
			posed->moved |= mask;
			channel_value(channel, time, posed->n + (channel->member < 0 ? 0 : channel->member));
		}
	}
	for (int c = 0; c < channel_count; c++) {
		channel_free(&channels[c]);
	}
	free(channels);
	free(clips);
	free(animations);
	return failed;
}

static int
scene_read(Dae *d, const XmlElement *root, GltfPose *pose)
{
	if (strcmp(root->name, "COLLADA") != 0) {
		return fail(d, root, "the file is no COLLADA model", "");
	}
	ids_gather(d, root);
	if (axes_read(d, root, &d->axes) || materials_read(d, root)) {
		return 1;
	}
	animations_list(d, root);
	if (pose && animation_pose(d, root, pose)) {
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
	d->scene = scene;
	for (int i = 0; i < scene->child_count; i++) {
		if (strcmp(scene->children[i]->name, "node") == 0 && node_read(d, scene->children[i], &d->axes, 0)) {
			return 1;
		}
	}
	if (d->out->triangle_count == 0) {
		return fail(d, scene, "no triangles in the scene", "");
	}
	return 0;
}

int
dae_read(const char *path, GltfPose *pose, Gltf *out)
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
	int failed = scene_read(&d, root, pose);
	xml_free(root);
	free(d.ids);
	free(d.materials);
	free(d.places);
	free(d.joint_places);
	free(d.posed);
	return failed;
}

int
dae_named(const char *path)
{
	static const char end[] = ".dae";
	const size_t n = strlen(path), k = sizeof(end) - 1;
	int same = n >= k;
	for (size_t i = 0; same && i < k; i++) {
		const char c = path[n - k + i];
		same = (c >= 'A' && c <= 'Z' ? c - 'A' + 'a' : c) == end[i];
	}
	return same;
}

int
scene_file_read(const char *path, GltfPose *pose, Gltf *out)
{
	return dae_named(path) ? dae_read(path, pose, out) : gltf_read(path, pose, out);
}
