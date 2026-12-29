/**
 *    Name:         gltf.c
 *    Description:  satasset's glTF 2.0 reader (#141): a .gltf with its buffers, or a .glb, into the
 *                  triangles of its default scene, each corner's position and normal in the scene's space
 *                  and each triangle's material, for model.c to make libmic3d's mesh from.
 *    Version:      0.5.0
 *    Created:      29-11-2026
 *    Modified:     27-12-2026 (0.5.0: skins, #1084)
 *                  27-12-2026 (0.4.2: a turned node's normals turn with it, and a mirrored node's faces look out, #141)
 *                  26-12-2026 (0.4.1: no network share or device is opened, and no memory taken for more elements than the
 *                  file can mean, #1047)
 *                  26-12-2026 (0.4.0: morph targets and animations, by their name and a moment; sparse accessors, #1047)
 *                  24-12-2026 (0.3.0: COLOR_0, #957)
 *                  24-12-2026 (0.2.1: every size, offset, count and index is a whole number in range, and a view and an
 *                  accessor are checked against what they are in without a sum that can wrap, #957)
 *                  24-12-2026 (0.2.0: baseColorTexture and its TEXCOORD, #699; a node's rotation, which turned by a
 *                  matrix that was no rotation)
 *    Author:       Sebastian Toyos
 *
 *    Written from the Khronos glTF 2.0 specification; no other reader's code was read.
 */

#include <limits.h>
#include <math.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cJSON.h"
#include "gltf.h"

// The magic of a .glb file, little-endian (glTF 2.0 specification, GLB File Format Specification).
#define GLTF_MAGIC 0x46546C67
// The version this reader takes (glTF 2.0 specification, GLB File Format Specification).
#define GLTF_VERSION 2
// The chunk types of a .glb (glTF 2.0 specification, GLB File Format Specification).
#define GLTF_CHUNK_JSON 0x4E4F534A
#define GLTF_CHUNK_BIN 0x004E4942

// The component types an accessor may have (glTF 2.0 specification, Accessors).
#define GLTF_COMPONENT_FLOAT 5126
#define GLTF_COMPONENT_UINT32 5125
#define GLTF_COMPONENT_UINT16 5123
#define GLTF_COMPONENT_UINT8 5121

// The primitive mode for triangles (glTF 2.0 specification, Meshes).
#define GLTF_MODE_TRIANGLES 4

// The most a size, an offset or a count of the file may be: 2 GB less a byte, an int's most. This reader's own bound.
#define GLTF_SIZE_MAX 2147483647.0
// The most triangles, whose array doubles inside an int. This reader's own bound.
#define GLTF_TRIANGLES_MAX (1 << 30)
// The most elements of an accessor with no bufferView, whose memory the converter takes on the file's word alone: 16 times the
// points libmic3d can number in a mesh.
#define GLTF_ZEROS_MAX (1 << 20)
// The most nodes from a scene's down to its last child's. This reader's own bound, which a cycle passes.
#define GLTF_DEPTH_MAX 1024
// The sets of four joints a vertex may have, JOINTS_0 to JOINTS_3. This reader's own bound: a tool writes one or two.
#define GLTF_SKIN_SETS 4
// How far from 1 the weights of a set may add up to: four numbers, each rounded to a 255th, half of one off at most. Within it
// they are divided by their sum, so that no point moves for it.
#define GLTF_SKIN_OFF (4 * 0.5 / 255.0)

// The base64 alphabet value of a character, -1 when not in the alphabet.
static int
b64_val(char c)
{
	if (c >= 'A' && c <= 'Z') {
		return c - 'A';
	}
	if (c >= 'a' && c <= 'z') {
		return c - 'a' + 26;
	}
	if (c >= '0' && c <= '9') {
		return c - '0' + 52;
	}
	if (c == '+') {
		return 62;
	}
	if (c == '/') {
		return 63;
	}
	return -1;
}

// Decodes base64 (RFC 4648) into *out (grows it); returns 0, or -1 on a character outside the alphabet.
// Each group of four characters gives three bytes; '=' pads the last group to two or one byte.
static int
base64_decode(const char *in, int in_len, uint8_t **out, int *out_len)
{
	*out = NULL;
	*out_len = 0;
	int cap = 0;
	int n = 0;
	int i = 0;
	while (i < in_len) {
		while (i < in_len && (in[i] == ' ' || in[i] == '\t' || in[i] == '\n' || in[i] == '\r')) {
			i++;
		}
		if (i >= in_len) {
			break;
		}
		// What a group cut short lacks is as '='.
		int v[4] = { -2, -2, -2, -2 };
		int cnt = 0;
		while (cnt < 4 && i < in_len) {
			if (in[i] == '=') {
				v[cnt++] = -2;
				i++;
			} else {
				int x = b64_val(in[i]);
				if (x < 0) {
					free(*out);
					*out = NULL;
					return -1;
				}
				v[cnt++] = x;
				i++;
			}
		}
		if (v[0] < 0 || v[1] < 0 || (v[2] < 0 && v[3] >= 0)) {
			free(*out);
			*out = NULL;
			return -1;
		}
		uint8_t bytes[3];
		int bc = 0;
		bytes[bc++] = (uint8_t)((v[0] << 2) | (v[1] >> 4));
		if (v[2] != -2) {
			bytes[bc++] = (uint8_t)((v[1] << 4) | (v[2] >> 2));
		}
		if (v[3] != -2) {
			bytes[bc++] = (uint8_t)((v[2] << 6) | v[3]);
		}
		if (n + bc > cap) {
			cap = cap ? cap * 2 : 256;
			while (n + bc > cap) {
				cap *= 2;
			}
			uint8_t *p = realloc(*out, (size_t)cap);
			if (!p) {
				free(*out);
				*out = NULL;
				*out_len = 0;
				return -1;
			}
			*out = p;
		}
		memcpy(*out + n, bytes, (size_t)bc);
		n += bc;
	}
	*out_len = n;
	return 0;
}

// Reads the whole file into *data (caller frees); returns 0, or -1 when it cannot be read.
static int
read_file(const char *path, uint8_t **data, size_t *size)
{
	FILE *f = fopen(path, "rb");
	if (!f) {
		return -1;
	}
	size_t cap = 4096;
	size_t n = 0;
	uint8_t *buf = (uint8_t *)malloc(cap);
	if (!buf) {
		fclose(f);
		return -1;
	}
	size_t got;
	while ((got = fread(buf + n, 1, cap - n, f)) > 0) {
		n += got;
		if (n == cap) {
			cap *= 2;
			uint8_t *p = realloc(buf, cap);
			if (!p) {
				free(buf);
				fclose(f);
				return -1;
			}
			buf = p;
		}
	}
	fclose(f);
	*data = buf;
	*size = n;
	return 0;
}

// A u32, little-endian, from four bytes (the host's endianness is not assumed).
static uint32_t
u32le(const uint8_t *p)
{
	return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

// Decodes %XX percent-escapes in s in place; returns the new length.
static int
decode_percent(char *s)
{
	int i = 0;
	int j = 0;
	while (s[i]) {
		if (s[i] == '%' && s[i + 1] && s[i + 2]) {
			int hi = s[i + 1];
			int lo = s[i + 2];
			int val = 0;
			int ok = 1;
			if (hi >= '0' && hi <= '9') {
				val = (hi - '0') * 16;
			} else if (hi >= 'a' && hi <= 'f') {
				val = (hi - 'a' + 10) * 16;
			} else if (hi >= 'A' && hi <= 'F') {
				val = (hi - 'A' + 10) * 16;
			} else {
				ok = 0;
			}
			if (ok) {
				if (lo >= '0' && lo <= '9') {
					val += lo - '0';
				} else if (lo >= 'a' && lo <= 'f') {
					val += lo - 'a' + 10;
				} else if (lo >= 'A' && lo <= 'F') {
					val += lo - 'A' + 10;
				} else {
					ok = 0;
				}
			}
			if (ok) {
				s[j++] = (char)val;
				i += 3;
				continue;
			}
		}
		s[j++] = s[i++];
	}
	s[j] = '\0';
	return j;
}

// Joins base_dir and uri into a file path (both '/' and '\\' are separators); the result is malloc'd. NULL, and why, for one
// that isn't to be opened: a path that begins with two separators, or with \??\, is a network share's or a device's on
// Windows, and opening it alone gives the user's name to the server it names.
char *
gltf_uri_path(const char *base_dir, const char *uri, const char **why)
{
	size_t bl = strlen(base_dir);
	size_t ul = strlen(uri);
	char *p = (char *)malloc(bl + ul + 2);
	char *file = (char *)malloc(ul + 1);
	*why = "out of memory: ";
	if (!p || !file) {
		free(p);
		free(file);
		return NULL;
	}
	memcpy(file, uri, ul + 1);
	decode_percent(file);
	int rooted = file[0] == '/' || file[0] == '\\';
	if (rooted && (file[1] == '/' || file[1] == '\\' || (file[1] == '?' && file[2] == '?'))) {
		*why = "it names a network share or a device, not a file: ";
		free(p);
		free(file);
		return NULL;
	}
	if (rooted || (file[0] && file[1] == ':')) {
		free(p);
		return file;
	}
	memcpy(p, base_dir, bl);
	if (bl > 0 && p[bl - 1] != '/' && p[bl - 1] != '\\') {
		p[bl++] = '/';
	}
	strcpy(p + bl, file);
	free(file);
	return p;
}

// A 4x4 matrix, column-major (glTF 2.0 specification, Transformations).
typedef struct {
	double m[16];
} Mat4;

static Mat4
mat4_identity(void)
{
	Mat4 m;
	memset(m.m, 0, sizeof(m.m));
	m.m[0] = m.m[5] = m.m[10] = m.m[15] = 1.0;
	return m;
}

// c = a * b (column-major).
static Mat4
mat4_multiply(const Mat4 *a, const Mat4 *b)
{
	Mat4 c;
	for (int col = 0; col < 4; col++) {
		for (int row = 0; row < 4; row++) {
			double sum = 0.0;
			for (int k = 0; k < 4; k++) {
				sum += a->m[k * 4 + row] * b->m[col * 4 + k];
			}
			c.m[col * 4 + row] = sum;
		}
	}
	return c;
}

// Builds a matrix from translation, rotation (quaternion x,y,z,w) and scale (glTF 2.0 specification, Transformations).
static Mat4
mat4_from_trs(const double *t, const double *q, const double *s)
{
	Mat4 m = mat4_identity();
	double x = q[0], y = q[1], z = q[2], w = q[3];
	// Each product is in the matrix twice.
	double xx = 2.0 * x * x, yy = 2.0 * y * y, zz = 2.0 * z * z;
	double xy = 2.0 * x * y, xz = 2.0 * x * z, yz = 2.0 * y * z;
	double wx = 2.0 * w * x, wy = 2.0 * w * y, wz = 2.0 * w * z;
	m.m[0] = (1.0 - (yy + zz)) * s[0];
	m.m[1] = (xy + wz) * s[0];
	m.m[2] = (xz - wy) * s[0];
	m.m[3] = 0.0;
	m.m[4] = (xy - wz) * s[1];
	m.m[5] = (1.0 - (xx + zz)) * s[1];
	m.m[6] = (yz + wx) * s[1];
	m.m[7] = 0.0;
	m.m[8] = (xz + wy) * s[2];
	m.m[9] = (yz - wx) * s[2];
	m.m[10] = (1.0 - (xx + yy)) * s[2];
	m.m[11] = 0.0;
	m.m[12] = t[0];
	m.m[13] = t[1];
	m.m[14] = t[2];
	m.m[15] = 1.0;
	return m;
}

// Builds a matrix from a column-major array of 16 numbers (glTF 2.0 specification, Transformations).
static Mat4
mat4_from_array(const double *a)
{
	Mat4 m;
	memcpy(m.m, a, sizeof(m.m));
	return m;
}

// The determinant of the 3x3 part of m: negative when it mirrors.
static double
mat3_determinant(const Mat4 *m)
{
	return m->m[0] * (m->m[5] * m->m[10] - m->m[6] * m->m[9]) - m->m[1] * (m->m[4] * m->m[10] - m->m[6] * m->m[8])
		+ m->m[2] * (m->m[4] * m->m[9] - m->m[5] * m->m[8]);
}

// The inverse transpose of the 3x3 part of m, into out[3][3], a row and then a column. Returns 0, or 1 when it has none.
static int
mat3_inverse_transpose(const Mat4 *m, double out[3][3])
{
	double a00 = m->m[0], a01 = m->m[1], a02 = m->m[2];
	double a10 = m->m[4], a11 = m->m[5], a12 = m->m[6];
	double a20 = m->m[8], a21 = m->m[9], a22 = m->m[10];
	double det = mat3_determinant(m);
	if (det == 0.0) {
		return 1;
	}
	det = 1.0 / det;
	out[0][0] = (a11 * a22 - a12 * a21) * det;
	out[0][1] = (a02 * a21 - a01 * a22) * det;
	out[0][2] = (a01 * a12 - a02 * a11) * det;
	out[1][0] = (a12 * a20 - a10 * a22) * det;
	out[1][1] = (a00 * a22 - a02 * a20) * det;
	out[1][2] = (a02 * a10 - a00 * a12) * det;
	out[2][0] = (a10 * a21 - a11 * a20) * det;
	out[2][1] = (a01 * a20 - a00 * a21) * det;
	out[2][2] = (a00 * a11 - a01 * a10) * det;
	return 0;
}

// A buffer: its data (independently allocated) and total length.
typedef struct {
	uint8_t *data;
	size_t length;
} Buffer;

// A bufferView (glTF 2.0 specification, Buffers and Buffer Views).
typedef struct {
	int buffer;
	size_t offset;
	size_t length;
	size_t stride;
} BufferView;

// An accessor (glTF 2.0 specification, Accessors), checked when it is read (read_accessor): its elements 0 to count - 1 are
// inside its bufferView, and that inside its buffer.
typedef struct {
	int buffer;
	size_t offset;        // of element 0, from the buffer's start
	size_t stride;        // from one element to the next
	size_t component;     // a component's bytes
	int componentType;
	int count;
	int components;
} Accessor;

// A node's state during the walk.
typedef struct {
	Mat4 world;
	int turned;           // it has a matrix, which no animation can move (glTF 2.0 specification, Animations)
	double t[3], q[4], s[3];
	double *weights;      // its mesh's morph targets', NULL when neither the node nor the mesh gives any
	int weight_count;
	int *children;
	int child_count;
	int visited;
	int parent;           // one more than its parent's number, 0 for none; nodes_parents
	int placed;           // global has its matrix in the scene; node_global
	Mat4 global;
} Node;

// The joints of a primitive's vertices and what each weighs (glTF 2.0 specification, Skins), four a set.
typedef struct {
	int count;
	const Accessor *joints[GLTF_SKIN_SETS];
	const Accessor *weights[GLTF_SKIN_SETS];
} SkinSets;

// The state of a gltf_read call.
typedef struct {
	const char *path;
	char *base_dir;
	cJSON *root;
	Buffer *buffers;
	int buffer_count;
	BufferView *bufferViews;
	int bufferView_count;
	Accessor *accessors;
	int accessor_count;
	Node *nodes;
	int node_count;
	int parented;         // the nodes have their parents
	Mat4 *joints;         // the skin's of the node being read: from the mesh as it was bound to where each joint is now
	int joint_count;      // 0 for a node with no skin
	int skin;             // the first one read, one more than its number; 0 before it
	GltfMaterial *materials;
	int material_count;
	Gltf *out;
} GltfState;

static void
gltf_state_free(GltfState *s)
{
	for (int i = 0; i < s->buffer_count; i++) {
		free(s->buffers[i].data);
	}
	free(s->buffers);
	free(s->bufferViews);
	free(s->accessors);
	for (int i = 0; i < s->node_count; i++) {
		free(s->nodes[i].children);
		free(s->nodes[i].weights);
	}
	free(s->nodes);
	free(s->joints);
	for (int i = 0; i < s->material_count; i++) {
		free(s->materials[i].name);
		free(s->materials[i].picture);
		free(s->materials[i].data);
	}
	free(s->materials);
	if (s->root) {
		cJSON_Delete(s->root);
	}
	free(s->base_dir);
}

static int
fail(const char *path, const char *fmt, ...)
{
	va_list args;
	va_start(args, fmt);
	fprintf(stderr, "satasset: %s: ", path);
	vfprintf(stderr, fmt, args);
	fprintf(stderr, "\n");
	va_end(args);
	return 1;
}

static char *
name_copy(const char *name)
{
	size_t n = strlen(name) + 1;
	char *copy = (char *)malloc(n);
	if (copy) {
		memcpy(copy, name, n);
	}
	return copy;
}

// A JSON number as a size: whole, not negative and GLTF_SIZE_MAX at most, so a cast can't change it and two of them
// multiplied, and a third added, fit in 64 bits. Returns 0, or 1 when the item is none.
static int
size_of(const cJSON *item, size_t *out)
{
	if (!cJSON_IsNumber(item)) {
		return 1;
	}
	double v = item->valuedouble;
	if (!(v >= 0.0 && v <= GLTF_SIZE_MAX) || floor(v) != v) {
		return 1;
	}
	*out = (size_t)v;
	return 0;
}

// A JSON number as an index into count things; -1 when it is no number, or none of theirs.
static int
index_of(const cJSON *item, int count)
{
	size_t v;
	return size_of(item, &v) || v >= (size_t)(count > 0 ? count : 0) ? -1 : (int)v;
}

// The size name of item i of the model's what: 0 when it isn't there and needn't be.
static int
size_field(const char *path, const char *what, int i, const cJSON *object, const char *name, int needed, size_t *out)
{
	const cJSON *item = cJSON_GetObjectItemCaseSensitive(object, name);
	*out = 0;
	if (!item) {
		return needed ? fail(path, "%s %d: no %s", what, i, name) : 0;
	}
	if (size_of(item, out)) {
		return fail(path, "%s %d: %s is not a whole number from 0 to %.0f", what, i, name, GLTF_SIZE_MAX);
	}
	return 0;
}

// Loads buffer index from its JSON object; the data is independently allocated.
static int
load_buffer(GltfState *s, int index, const cJSON *buf)
{
	const cJSON *uri_item = cJSON_GetObjectItemCaseSensitive(buf, "uri");
	const char *uri = (uri_item && cJSON_IsString(uri_item)) ? uri_item->valuestring : NULL;
	size_t byteLength;
	if (size_field(s->path, "buffer", index, buf, "byteLength", 1, &byteLength)) {
		return 1;
	}

	uint8_t *data = NULL;
	size_t size = 0;

	if (uri) {
		if (strncmp(uri, "data:", 5) == 0) {
			const char *expected1 = "data:application/octet-stream;base64,";
			const char *expected2 = "data:application/gltf-buffer;base64,";
			const char *payload = NULL;
			if (strncmp(uri, expected1, strlen(expected1)) == 0) {
				payload = uri + strlen(expected1);
			} else if (strncmp(uri, expected2, strlen(expected2)) == 0) {
				payload = uri + strlen(expected2);
			} else {
				return fail(s->path, "buffer %d: unsupported data URI scheme", index);
			}
			int decoded;
			if (base64_decode(payload, (int)strlen(payload), &data, &decoded) != 0) {
				return fail(s->path, "buffer %d: bad base64 in data URI", index);
			}
			size = (size_t)decoded;
		} else {
			const char *why;
			char *fpath = gltf_uri_path(s->base_dir, uri, &why);
			if (!fpath) {
				return fail(s->path, "buffer %d: %s%s", index, why, uri);
			}
			if (read_file(fpath, &data, &size) != 0) {
				free(fpath);
				return fail(s->path, "buffer %d: cannot read %s", index, uri);
			}
			char **nd = realloc(s->out->deps, (size_t)(s->out->dep_count + 1) * sizeof(char *));
			if (!nd) {
				free(fpath);
				free(data);
				return fail(s->path, "out of memory");
			}
			s->out->deps = nd;
			s->out->deps[s->out->dep_count++] = fpath;
		}
	} else {
		// No URI: buffer 0 of a GLB takes the BIN chunk (already copied into a separate allocation
		// by the caller); otherwise it must be empty.
		if (index == 0 && s->buffers[0].data) {
			data = s->buffers[0].data;
			size = s->buffers[0].length;
			s->buffers[0].data = NULL;
			s->buffers[0].length = 0;
		} else if (byteLength == 0) {
			data = NULL;
			size = 0;
		} else {
			return fail(s->path, "buffer %d: no URI and not a GLB buffer", index);
		}
	}

	if (size < byteLength) {
		free(data);
		return fail(s->path, "buffer %d: data shorter than byteLength", index);
	}

	s->buffers[index].data = data;
	s->buffers[index].length = size;
	return 0;
}

// Reads element i of a vector accessor into out, acc->components numbers: floats, or unsigned integers as the part of
// their type's range they are, 0 to 1 (glTF 2.0 specification, Accessors: normalized). Returns 0 or 1.
static int
read_vector(const GltfState *s, const Accessor *acc, int i, double *out)
{
	if (i < 0 || i >= acc->count) {
		return 1;
	}
	size_t each = acc->component;
	const uint8_t *element = s->buffers[acc->buffer].data + acc->offset + (size_t)i * acc->stride;
	for (int c = 0; c < acc->components; c++) {
		const uint8_t *at = element + (size_t)c * each;
		if (each == 1) {
			out[c] = at[0] / 255.0;
			continue;
		}
		if (each == 2) {
			out[c] = (at[0] | at[1] << 8) / 65535.0;
			continue;
		}
		uint32_t bits = u32le(at);
		float f;
		memcpy(&f, &bits, sizeof(f));
		if (!isfinite(f)) {
			return 1;
		}
		out[c] = (double)f;
	}
	return 0;
}

// Reads element i of a SCALAR index accessor (uint8/16/32) into *out; returns 0 or 1.
static int
read_index(const GltfState *s, const Accessor *acc, int i, int *out)
{
	if (i < 0 || i >= acc->count) {
		return 1;
	}
	const uint8_t *element = s->buffers[acc->buffer].data + acc->offset + (size_t)i * acc->stride;
	uint32_t val = 0;
	for (size_t b = 0; b < acc->component; b++) {
		val |= (uint32_t)element[b] << (8 * b);
	}
	// No vertex has a number past an int's: the caller compares it with how many there are.
	if (val > INT_MAX) {
		return 1;
	}
	*out = (int)val;
	return 0;
}

// A primitive's morph targets (#1047): what each adds to a vertex's position and normal, times its weight, all summed.
typedef struct {
	double *add[2];       // three numbers a vertex, positions and normals; NULL when no target with a weight has any
} Morph;

static void
morph_free(Morph *morph)
{
	free(morph->add[0]);
	free(morph->add[1]);
}

static void
morph_add(const Morph *morph, int what, int vertex, double *to)
{
	for (int k = 0; morph->add[what] && k < 3; k++) {
		to[k] += morph->add[what][(size_t)vertex * 3 + (size_t)k];
	}
}

static int
morph_read(const GltfState *s, const cJSON *prim, int p, const Node *node, int count, Morph *morph)
{
	static const char *const names[2] = { "POSITION", "NORMAL" };
	const cJSON *targets = cJSON_GetObjectItemCaseSensitive(prim, "targets");
	memset(morph, 0, sizeof(*morph));
	int target_count = cJSON_IsArray(targets) ? cJSON_GetArraySize(targets) : 0;
	for (int t = 0; t < target_count && t < node->weight_count; t++) {
		double weight = node->weights[t];
		if (weight == 0.0) {
			continue;
		}
		const cJSON *target = cJSON_GetArrayItem(targets, t);
		for (int w = 0; w < 2; w++) {
			const cJSON *item = cJSON_GetObjectItemCaseSensitive(target, names[w]);
			if (!item) {
				continue;
			}
			int index = index_of(item, s->accessor_count);
			const Accessor *acc = index >= 0 ? &s->accessors[index] : NULL;
			if (!acc || acc->componentType != GLTF_COMPONENT_FLOAT || acc->components != 3 || acc->count != count) {
				morph_free(morph);
				return fail(s->path, "primitive %d: morph target %d: %s is a VEC3 of floats, one a vertex", p, t, names[w]);
			}
			if (!morph->add[w]) {
				morph->add[w] = (double *)calloc((size_t)count * 3 + 1, sizeof(double));
				if (!morph->add[w]) {
					morph_free(morph);
					return fail(s->path, "out of memory");
				}
			}
			for (int i = 0; i < count; i++) {
				double v[3];
				if (read_vector(s, acc, i, v) != 0) {
					morph_free(morph);
					return fail(s->path, "primitive %d: morph target %d: cannot read %s", p, t, names[w]);
				}
				for (int k = 0; k < 3; k++) {
					morph->add[w][(size_t)i * 3 + (size_t)k] += weight * v[k];
				}
			}
		}
	}
	return 0;
}

// The parent of each node (#1084), for the joints, whose matrices are wanted before the walk is at them, or out of its scene.
static int
nodes_parents(GltfState *s)
{
	if (s->parented) {
		return 0;
	}
	for (int n = 0; n < s->node_count; n++) {
		for (int i = 0; i < s->nodes[n].child_count; i++) {
			int child = s->nodes[n].children[i];
			if (child < 0) {
				return fail(s->path, "node %d: a child isn't one of the model's nodes", n);
			}
			if (s->nodes[child].parent) {
				return fail(s->path, "node %d is a child twice", child);
			}
			s->nodes[child].parent = n + 1;
		}
	}
	s->parented = 1;
	return 0;
}

// Leaves in node n's global its matrix in the scene.
static int
node_global(GltfState *s, int n, int depth)
{
	Node *node = &s->nodes[n];
	if (node->placed) {
		return 0;
	}
	if (depth > GLTF_DEPTH_MAX) {
		return fail(s->path, "node graph too deep (cycle)");
	}
	node->global = node->world;
	if (node->parent) {
		if (node_global(s, node->parent - 1, depth + 1)) {
			return 1;
		}
		node->global = mat4_multiply(&s->nodes[node->parent - 1].global, &node->world);
	}
	node->placed = 1;
	return 0;
}

// The first skin's joints into the model, for who writes their places and not the points (#1173).
static int
skin_keep(GltfState *s, int k, const cJSON *joints, const Accessor *bind)
{
	if (s->skin) {
		s->out->skins += s->skin != k + 1 && s->out->skins == 1;
		return 0;
	}
	int count = s->joint_count;
	s->skin = k + 1;
	s->out->skins = 1;
	s->out->joints = (double (*)[16])calloc((size_t)count, sizeof(*s->out->joints));
	s->out->inverse_binds = (double (*)[16])calloc((size_t)count, sizeof(*s->out->inverse_binds));
	s->out->joint_names = (char **)calloc((size_t)count, sizeof(char *));
	if (!s->out->joints || !s->out->inverse_binds || !s->out->joint_names) {
		return fail(s->path, "out of memory");
	}
	s->out->joint_count = count;
	const cJSON *nodes = cJSON_GetObjectItemCaseSensitive(s->root, "nodes");
	for (int j = 0; j < count; j++) {
		int at = index_of(cJSON_GetArrayItem(joints, j), s->node_count);
		Mat4 from = mat4_identity();
		if (bind && read_vector(s, bind, j, from.m)) {
			return fail(s->path, "skin %d: cannot read joint %d's inverseBindMatrix", k, j);
		}
		memcpy(s->out->joints[j], s->nodes[at].global.m, sizeof(from.m));
		memcpy(s->out->inverse_binds[j], from.m, sizeof(from.m));
		const cJSON *name = cJSON_GetObjectItemCaseSensitive(cJSON_GetArrayItem(nodes, at), "name");
		s->out->joint_names[j] = name_copy(cJSON_IsString(name) ? name->valuestring : "");
		if (!s->out->joint_names[j]) {
			return fail(s->path, "out of memory");
		}
	}
	return 0;
}

// The matrices of the joints of the skin of node n, whose JSON it is, into the state: none when it has no skin (glTF 2.0
// specification, Skins).
static int
skin_read(GltfState *s, int n, const cJSON *json)
{
	s->joint_count = 0;
	const cJSON *item = cJSON_GetObjectItemCaseSensitive(json, "skin");
	if (!item) {
		return 0;
	}
	const cJSON *skins = cJSON_GetObjectItemCaseSensitive(s->root, "skins");
	int k = index_of(item, cJSON_IsArray(skins) ? cJSON_GetArraySize(skins) : 0);
	if (k < 0) {
		return fail(s->path, "node %d: its skin isn't one of the model's", n);
	}
	const cJSON *skin = cJSON_GetArrayItem(skins, k);
	const cJSON *joints = cJSON_GetObjectItemCaseSensitive(skin, "joints");
	int count = cJSON_IsArray(joints) ? cJSON_GetArraySize(joints) : 0;
	if (count == 0) {
		return fail(s->path, "skin %d: no joints", k);
	}
	// With none the joints were where the scene starts when the mesh was bound
	const cJSON *bind_item = cJSON_GetObjectItemCaseSensitive(skin, "inverseBindMatrices");
	const Accessor *bind = NULL;
	if (bind_item) {
		int index = index_of(bind_item, s->accessor_count);
		bind = index >= 0 ? &s->accessors[index] : NULL;
		if (!bind || bind->components != 16 || bind->componentType != GLTF_COMPONENT_FLOAT) {
			return fail(s->path, "skin %d: inverseBindMatrices is no MAT4 accessor of floats", k);
		}
		if (bind->count < count) {
			return fail(s->path, "skin %d: %d inverseBindMatrices for its %d joints", k, bind->count, count);
		}
	}
	if (nodes_parents(s)) {
		return 1;
	}
	free(s->joints);
	s->joints = (Mat4 *)calloc((size_t)count, sizeof(Mat4));
	if (!s->joints) {
		return fail(s->path, "out of memory");
	}
	int j = 0;
	const cJSON *joint;
	cJSON_ArrayForEach(joint, joints) {
		int at = index_of(joint, s->node_count);
		if (at < 0) {
			return fail(s->path, "skin %d: joint %d isn't one of the model's nodes", k, j);
		}
		if (node_global(s, at, 0)) {
			return 1;
		}
		s->joints[j] = s->nodes[at].global;
		if (bind) {
			Mat4 from;
			if (read_vector(s, bind, j, from.m)) {
				return fail(s->path, "skin %d: cannot read joint %d's inverseBindMatrix", k, j);
			}
			s->joints[j] = mat4_multiply(&s->nodes[at].global, &from);
		}
		j++;
	}
	s->joint_count = count;
	return skin_keep(s, k, joints, bind);
}

// The sets of joints of primitive p, of count vertices, whose node has a skin.
static int
skin_sets(const GltfState *s, const cJSON *attrs, int p, int count, SkinSets *sets)
{
	memset(sets, 0, sizeof(*sets));
	for (int n = 0; ; n++) {
		char joints[32], weights[32];
		snprintf(joints, sizeof(joints), "JOINTS_%d", n);
		snprintf(weights, sizeof(weights), "WEIGHTS_%d", n);
		const cJSON *joint_item = cJSON_GetObjectItemCaseSensitive(attrs, joints);
		const cJSON *weight_item = cJSON_GetObjectItemCaseSensitive(attrs, weights);
		if (!joint_item && !weight_item && n > 0) {
			return 0;
		}
		if (!joint_item || !weight_item) {
			return fail(s->path, "primitive %d: no %s, which its node's skin takes", p, joint_item ? weights : joints);
		}
		if (n == GLTF_SKIN_SETS) {
			return fail(s->path, "primitive %d: more than %d joints a vertex", p, GLTF_SKIN_SETS * 4);
		}
		int joint_index = index_of(joint_item, s->accessor_count), weight_index = index_of(weight_item, s->accessor_count);
		const Accessor *j = joint_index >= 0 ? &s->accessors[joint_index] : NULL;
		const Accessor *w = weight_index >= 0 ? &s->accessors[weight_index] : NULL;
		if (!j || j->components != 4 || j->count != count
			|| (j->componentType != GLTF_COMPONENT_UINT8 && j->componentType != GLTF_COMPONENT_UINT16)) {
			return fail(s->path, "primitive %d: %s is a VEC4 of uint8 or uint16, one a vertex", p, joints);
		}
		if (!w || w->components != 4 || w->count != count || w->componentType == GLTF_COMPONENT_UINT32) {
			return fail(s->path, "primitive %d: %s is a VEC4 of floats, uint8 or uint16, one a vertex", p, weights);
		}
		sets->joints[n] = j;
		sets->weights[n] = w;
		sets->count = n + 1;
	}
}

void
gltf_weights_most(int *joints, double *weights, int count, int *most, double *lost)
{
	double sum = 0.0, best = 0.0;
	int different = 0;
	for (int i = 0; i < count; i++) {
		int joint = joints[i];
		double weight = weights[i];
		int at = 0;
		while (at < different && joints[at] != joint) {
			at++;
		}
		if (at == different) {
			joints[different] = joint;
			weights[different++] = 0.0;
		}
		weights[at] += weight;
		sum += weight;
	}
	for (int i = 0; i < different; i++) {
		if (weights[i] > best) {
			best = weights[i];
			*most = joints[i];
		}
	}
	*lost = sum > 0.0 ? 1.0 - best / sum : 0.0;
}

// gltf_weights_most's of a vertex skin_matrix took.
static void
skin_most(const GltfState *s, const SkinSets *sets, int vertex, int *most, double *lost)
{
	int joints[GLTF_SKIN_SETS * 4];
	double weights[GLTF_SKIN_SETS * 4];
	int count = 0;
	for (int n = 0; n < sets->count; n++) {
		const Accessor *from = sets->joints[n];
		const uint8_t *element = s->buffers[from->buffer].data + from->offset + (size_t)vertex * from->stride;
		double four[4];
		if (read_vector(s, sets->weights[n], vertex, four)) {
			return;
		}
		for (int k = 0; k < 4; k++) {
			joints[count] = from->component == 2 ? element[k * 2] | element[k * 2 + 1] << 8 : element[k];
			weights[count++] = four[k];
		}
	}
	gltf_weights_most(joints, weights, count, most, lost);
}

// The matrix of a vertex of primitive p, inside the accessors of its sets: its joints', each as much as it weighs.
static int
skin_matrix(const GltfState *s, const SkinSets *sets, int p, int vertex, Mat4 *out)
{
	double sum = 0.0;
	memset(out, 0, sizeof(*out));
	for (int n = 0; n < sets->count; n++) {
		const Accessor *joints = sets->joints[n];
		const uint8_t *element = s->buffers[joints->buffer].data + joints->offset + (size_t)vertex * joints->stride;
		double weights[4];
		if (read_vector(s, sets->weights[n], vertex, weights)) {
			return fail(s->path, "primitive %d: cannot read vertex %d's weights", p, vertex);
		}
		for (int k = 0; k < 4; k++) {
			int joint = joints->component == 2 ? element[k * 2] | element[k * 2 + 1] << 8 : element[k];
			// One that weighs nothing too: the file is broken all the same
			if (joint >= s->joint_count) {
				return fail(s->path, "primitive %d: vertex %d names joint %d, and its skin has %d", p, vertex, joint, s->joint_count);
			}
			if (weights[k] < 0.0) {
				return fail(s->path, "primitive %d: vertex %d: a weight of %g", p, vertex, weights[k]);
			}
			sum += weights[k];
			for (int c = 0; c < 16; c++) {
				out->m[c] += weights[k] * s->joints[joint].m[c];
			}
		}
	}
	if (fabs(sum - 1.0) > GLTF_SKIN_OFF * sets->count) {
		return fail(s->path, "primitive %d: vertex %d's weights add up to %g, and not to 1", p, vertex, sum);
	}
	for (int c = 0; c < 16; c++) {
		out->m[c] /= sum;
	}
	return 0;
}

// Walks node_index depth first, appending triangles to s->out.
static int
walk_node(GltfState *s, int node_index, const Mat4 *parent_world, int depth)
{
	if (depth > GLTF_DEPTH_MAX) {
		return fail(s->path, "node graph too deep (cycle)");
	}
	if (node_index < 0 || node_index >= s->node_count) {
		return fail(s->path, "a node of the scene or a child isn't one of the model's");
	}
	Node *node = &s->nodes[node_index];
	if (node->visited) {
		return fail(s->path, "node %d visited twice (cycle)", node_index);
	}
	node->visited = 1;

	Mat4 world = mat4_multiply(parent_world, &node->world);

	// The node's mesh: each primitive in order.
	const cJSON *nodes_arr = cJSON_GetObjectItemCaseSensitive(s->root, "nodes");
	if (nodes_arr && cJSON_IsArray(nodes_arr)) {
		cJSON *node_json = cJSON_GetArrayItem(nodes_arr, node_index);
		if (node_json) {
			const cJSON *mesh_item = cJSON_GetObjectItemCaseSensitive(node_json, "mesh");
			if (mesh_item && cJSON_IsNumber(mesh_item)) {
				const cJSON *meshes_arr = cJSON_GetObjectItemCaseSensitive(s->root, "meshes");
				int mesh_index = index_of(mesh_item, cJSON_IsArray(meshes_arr) ? cJSON_GetArraySize(meshes_arr) : 0);
				if (mesh_index < 0) {
					return fail(s->path, "node %d: invalid mesh index", node_index);
				}
				cJSON *mesh_json = cJSON_GetArrayItem(meshes_arr, mesh_index);
				const cJSON *prims = cJSON_GetObjectItemCaseSensitive(mesh_json, "primitives");
				if (skin_read(s, node_index, node_json)) {
					return 1;
				}
				s->out->meshes_unskinned += s->joint_count == 0;
				if (prims && cJSON_IsArray(prims)) {
					int prim_count = cJSON_GetArraySize(prims);
					for (int p = 0; p < prim_count; p++) {
						cJSON *prim_json = cJSON_GetArrayItem(prims, p);
						if (!prim_json) {
							return fail(s->path, "primitive %d: missing", p);
						}

						// Mode: absent or 4 (TRIANGLES).
						const cJSON *mode_item = cJSON_GetObjectItemCaseSensitive(prim_json, "mode");
						if (mode_item && cJSON_IsNumber(mode_item)) {
							if (mode_item->valuedouble != GLTF_MODE_TRIANGLES) {
								return fail(s->path, "primitive %d: mode %g: only triangles (4) are read", p, mode_item->valuedouble);
							}
						}

						// Attributes.
						const cJSON *attrs = cJSON_GetObjectItemCaseSensitive(prim_json, "attributes");
						if (!attrs || !cJSON_IsObject(attrs)) {
							return fail(s->path, "primitive %d: no attributes", p);
						}
						const cJSON *pos_item = cJSON_GetObjectItemCaseSensitive(attrs, "POSITION");
						if (!pos_item || !cJSON_IsNumber(pos_item)) {
							return fail(s->path, "primitive %d: no POSITION", p);
						}
						int pos_acc_idx = index_of(pos_item, s->accessor_count);
						if (pos_acc_idx < 0) {
							return fail(s->path, "primitive %d: invalid POSITION accessor", p);
						}
						const Accessor *pos_acc = &s->accessors[pos_acc_idx];
						if (pos_acc->componentType != GLTF_COMPONENT_FLOAT || pos_acc->components != 3) {
							return fail(s->path, "primitive %d: POSITION is a VEC3 of floats (5126)", p);
						}

						// NORMAL: every primitive has it or none does.
						const cJSON *norm_item = cJSON_GetObjectItemCaseSensitive(attrs, "NORMAL");
						int has_normal = (norm_item && cJSON_IsNumber(norm_item)) ? 1 : 0;
						if (s->out->normals == -1) {
							s->out->normals = has_normal;
						} else if (s->out->normals != has_normal) {
							return fail(s->path, "primitive %d: NORMAL present in some primitives, not all", p);
						}
						int norm_acc_idx = -1;
						if (has_normal) {
							norm_acc_idx = index_of(norm_item, s->accessor_count);
							if (norm_acc_idx < 0) {
								return fail(s->path, "primitive %d: invalid NORMAL accessor", p);
							}
							const Accessor *norm_acc = &s->accessors[norm_acc_idx];
							if (norm_acc->componentType != GLTF_COMPONENT_FLOAT || norm_acc->components != 3) {
								return fail(s->path, "primitive %d: NORMAL is a VEC3 of floats (5126)", p);
							}
						}

						// Before anything is made for them
						int first_vertex = s->out->vertex_count;
						if (pos_acc->count > GLTF_TRIANGLES_MAX - first_vertex) {
							return fail(s->path, "primitive %d: more than %d vertices", p, GLTF_TRIANGLES_MAX);
						}
						SkinSets sets = { 0 };
						if (s->joint_count > 0 && skin_sets(s, attrs, p, pos_acc->count, &sets)) {
							return 1;
						}
						Morph morph;
						if (morph_read(s, prim_json, p, node, pos_acc->count, &morph)) {
							return 1;
						}

						// Indices: absent means 0,1,2,...
						const cJSON *idx_item = cJSON_GetObjectItemCaseSensitive(prim_json, "indices");
						int idx_acc_idx = -1;
						if (idx_item && cJSON_IsNumber(idx_item)) {
							idx_acc_idx = index_of(idx_item, s->accessor_count);
							if (idx_acc_idx < 0) {
								morph_free(&morph);
								return fail(s->path, "primitive %d: invalid indices accessor", p);
							}
							const Accessor *idx_acc = &s->accessors[idx_acc_idx];
							if (idx_acc->components != 1) {
								morph_free(&morph);
								return fail(s->path, "primitive %d: indices must be SCALAR", p);
							}
							if (idx_acc->componentType != GLTF_COMPONENT_UINT8 &&
							    idx_acc->componentType != GLTF_COMPONENT_UINT16 &&
							    idx_acc->componentType != GLTF_COMPONENT_UINT32) {
								morph_free(&morph);
								return fail(s->path, "primitive %d: indices must be uint8, uint16 or uint32", p);
							}
						}

						// Triangle count.
						int tri_count;
						if (idx_acc_idx >= 0) {
							const Accessor *idx_acc = &s->accessors[idx_acc_idx];
							if (idx_acc->count % 3 != 0) {
								morph_free(&morph);
								return fail(s->path, "primitive %d: index count %d is not a multiple of 3", p, idx_acc->count);
							}
							tri_count = idx_acc->count / 3;
						} else {
							if (pos_acc->count % 3 != 0) {
								morph_free(&morph);
								return fail(s->path, "primitive %d: vertex count %d is not a multiple of 3", p, pos_acc->count);
							}
							tri_count = pos_acc->count / 3;
						}

						// Material.
						const cJSON *mat_item = cJSON_GetObjectItemCaseSensitive(prim_json, "material");
						int mat_index = -1;
						if (mat_item && cJSON_IsNumber(mat_item)) {
							mat_index = index_of(mat_item, s->material_count);
							if (mat_index < 0) {
								morph_free(&morph);
								return fail(s->path, "primitive %d: invalid material index", p);
							}
						}

						// The texture coordinates its material's picture takes.
						const Accessor *uv_acc = NULL;
						if (mat_index >= 0 && s->materials[mat_index].textured && !s->materials[mat_index].refused) {
							char coord[32];
							snprintf(coord, sizeof(coord), "TEXCOORD_%d", s->materials[mat_index].coord);
							const cJSON *uv_item = cJSON_GetObjectItemCaseSensitive(attrs, coord);
							int uv_index = index_of(uv_item, s->accessor_count);
							if (uv_index < 0) {
								morph_free(&morph);
								return fail(s->path, "primitive %d: no %s, which its material's baseColorTexture takes", p, coord);
							}
							uv_acc = &s->accessors[uv_index];
							if (uv_acc->components != 2 || uv_acc->componentType == GLTF_COMPONENT_UINT32) {
								morph_free(&morph);
								return fail(s->path, "primitive %d: %s is a VEC2 of floats, uint8 or uint16", p, coord);
							}
						}

						// The vertices' colours: the light a tool baked there (#957). An alpha, a fourth component, has nothing
						// to go to in a VDP1 command.
						const Accessor *color_acc = NULL;
						const cJSON *color_item = cJSON_GetObjectItemCaseSensitive(attrs, "COLOR_0");
						if (color_item) {
							int color_index = index_of(color_item, s->accessor_count);
							if (color_index < 0) {
								morph_free(&morph);
								return fail(s->path, "primitive %d: invalid COLOR_0 accessor", p);
							}
							color_acc = &s->accessors[color_index];
							if (color_acc->components < 3 || color_acc->components > 4 || color_acc->componentType == GLTF_COMPONENT_UINT32) {
								morph_free(&morph);
								return fail(s->path, "primitive %d: COLOR_0 is a VEC3 or VEC4 of floats, uint8 or uint16", p);
							}
						}

						// The inverse transpose of the world's 3x3, for normals; with a skin, each vertex's own.
						double nmat[3][3] = {{0.0}};
						if (has_normal && s->joint_count == 0 && mat3_inverse_transpose(&world, nmat)) {
							morph_free(&morph);
							return fail(s->path, "primitive %d: world matrix 3x3 has zero determinant", p);
						}

						// Grow the triangle array. Many primitives can name one accessor, so the file's size doesn't bound it.
						if (tri_count > GLTF_TRIANGLES_MAX - s->out->triangle_count) {
							morph_free(&morph);
							return fail(s->path, "primitive %d: more than %d triangles", p, GLTF_TRIANGLES_MAX);
						}
						int needed = s->out->triangle_count + tri_count;
						int cap = s->out->triangle_count ? s->out->triangle_count : 0;
						while (cap < needed) {
							cap = cap ? cap * 2 : 64;
						}
						GltfTriangle *nt = realloc(s->out->triangles, (size_t)cap * sizeof(GltfTriangle));
						if (!nt) {
							morph_free(&morph);
							return fail(s->path, "out of memory");
						}
						s->out->triangles = nt;

						s->out->vertex_count += pos_acc->count;

						// Each triangle.
						for (int t = 0; t < tri_count; t++) {
							GltfTriangle *tri = &s->out->triangles[s->out->triangle_count + t];
							tri->material = mat_index;
							// The node's place, or, with a skin, each vertex's own by its joints: the node's is not in it then (glTF 2.0
							// specification, Skins). They mirror the triangle when they do its first vertex.
							Mat4 place = world;
							int mirrored = mat3_determinant(&place) < 0.0;
							for (int c = 0; c < 3; c++) {
								int idx;
								if (idx_acc_idx >= 0) {
									if (read_index(s, &s->accessors[idx_acc_idx], t * 3 + c, &idx) != 0) {
										morph_free(&morph);
									return fail(s->path, "primitive %d: cannot read index", p);
									}
								} else {
									idx = t * 3 + c;
								}
								if (idx < 0 || idx >= pos_acc->count) {
									morph_free(&morph);
									return fail(s->path, "primitive %d: index %d out of range", p, idx);
								}
								double pos[3] = {0.0, 0.0, 0.0};
								if (read_vector(s, pos_acc, idx, pos) != 0) {
									morph_free(&morph);
									return fail(s->path, "primitive %d: cannot read position", p);
								}
								tri->corners[c].vertex = first_vertex + idx;
								if (s->joint_count > 0) {
									if (skin_matrix(s, &sets, p, idx, &place)) {
										morph_free(&morph);
										return 1;
									}
									if (has_normal && mat3_inverse_transpose(&place, nmat)) {
										morph_free(&morph);
										return fail(s->path, "primitive %d: vertex %d: its joints flatten it, and leave its normal nowhere to point", p, idx);
									}
									mirrored = c == 0 ? mat3_determinant(&place) < 0.0 : mirrored;
								}
								morph_add(&morph, 0, idx, pos);
								memcpy(tri->corners[c].bound, pos, sizeof(pos));
								tri->corners[c].joint = -1;
								tri->corners[c].lost = 0.0;
								if (s->joint_count > 0) {
									skin_most(s, &sets, idx, &tri->corners[c].joint, &tri->corners[c].lost);
								}
								tri->corners[c].pos[0] = place.m[0] * pos[0] + place.m[4] * pos[1] + place.m[8] * pos[2] + place.m[12];
								tri->corners[c].pos[1] = place.m[1] * pos[0] + place.m[5] * pos[1] + place.m[9] * pos[2] + place.m[13];
								tri->corners[c].pos[2] = place.m[2] * pos[0] + place.m[6] * pos[1] + place.m[10] * pos[2] + place.m[14];

								tri->corners[c].uv[0] = 0.0;
								tri->corners[c].uv[1] = 0.0;
								if (uv_acc && read_vector(s, uv_acc, idx, tri->corners[c].uv) != 0) {
									morph_free(&morph);
									return fail(s->path, "primitive %d: cannot read texture coordinate", p);
								}

								double color[4] = {1.0, 1.0, 1.0, 1.0};
								if (color_acc && read_vector(s, color_acc, idx, color) != 0) {
									morph_free(&morph);
									return fail(s->path, "primitive %d: cannot read colour", p);
								}
								for (int k = 0; k < 3; k++) {
									// The specification has no more than 1; a tool's sum of lights may pass it.
									tri->corners[c].color[k] = color[k] < 0.0 ? 0.0 : color[k] > 1.0 ? 1.0 : color[k];
								}

								if (has_normal) {
									double nrm[3] = {0.0, 0.0, 0.0};
									if (read_vector(s, &s->accessors[norm_acc_idx], idx, nrm) != 0) {
										morph_free(&morph);
									return fail(s->path, "primitive %d: cannot read normal", p);
									}
									morph_add(&morph, 1, idx, nrm);
									for (int k = 0; k < 3; k++) {
										tri->corners[c].normal[k] = nmat[k][0] * nrm[0] + nmat[k][1] * nrm[1] + nmat[k][2] * nrm[2];
									}
								} else {
									tri->corners[c].normal[0] = 0.0;
									tri->corners[c].normal[1] = 0.0;
									tri->corners[c].normal[2] = 0.0;
								}
							}
							// A mirrored triangle's front face goes clockwise (glTF 2.0 specification, Meshes).
							if (mirrored) {
								GltfCorner second = tri->corners[1];
								tri->corners[1] = tri->corners[2];
								tri->corners[2] = second;
							}
						}
						morph_free(&morph);
						s->out->triangle_count += tri_count;
					}
				}
			}
		}
	}

	// Children, in order.
	for (int i = 0; i < node->child_count; i++) {
		if (walk_node(s, node->children[i], &world, depth + 1) != 0) {
			return 1;
		}
	}
	return 0;
}

// An item of one of the model's arrays by the index an object has under name; NULL when either isn't there.
static const cJSON *
item_of(const GltfState *s, const char *array, const cJSON *object, const char *name, int *index)
{
	const cJSON *items = cJSON_GetObjectItemCaseSensitive(s->root, array);
	*index = index_of(cJSON_GetObjectItemCaseSensitive(object, name), cJSON_IsArray(items) ? cJSON_GetArraySize(items) : 0);
	return *index >= 0 ? cJSON_GetArrayItem(items, *index) : NULL;
}

// A material's baseColorTexture (glTF 2.0 specification, Materials, Textures and Images): its picture, a file beside the
// model, a data URI or a bufferView's bytes, and the texture coordinates it takes; or why it isn't taken, which the
// caller says only when it wants the picture.
static void
material_texture(const GltfState *s, GltfMaterial *material, const cJSON *info)
{
	material->textured = 1;
	const cJSON *coord = cJSON_GetObjectItemCaseSensitive(info, "texCoord");
	// Any other number names no TEXCOORD_n, and the primitive that lacks it is refused.
	material->coord = coord ? index_of(coord, INT_MAX) : 0;
	if (material->rgb[0] != 1.0 || material->rgb[1] != 1.0 || material->rgb[2] != 1.0) {
		material->refused = "its baseColorFactor would multiply its baseColorTexture: the VDP1 draws a character as it is, so the factor must be white";
		return;
	}
	const cJSON *extensions = cJSON_GetObjectItemCaseSensitive(info, "extensions");
	if (cJSON_GetObjectItemCaseSensitive(extensions, "KHR_texture_transform")) {
		material->refused = "its baseColorTexture has a KHR_texture_transform, which this reader does not take";
		return;
	}
	int index;
	const cJSON *texture = item_of(s, "textures", info, "index", &index);
	const cJSON *image = texture ? item_of(s, "images", texture, "source", &material->image) : NULL;
	material->refused = "its baseColorTexture names no image that is there";
	if (!image) {
		return;
	}
	const cJSON *uri = cJSON_GetObjectItemCaseSensitive(image, "uri");
	if (cJSON_IsString(uri)) {
		const char *text = uri->valuestring;
		if (strncmp(text, "data:", 5) != 0) {
			const char *why;
			material->picture = gltf_uri_path(s->base_dir, text, &why);
			material->refused = material->picture ? NULL
				: "its baseColorTexture's image can't be opened: no memory, or it names a network share or a device";
			return;
		}
		const char *payload = strstr(text, ";base64,");
		int size;
		if (payload && base64_decode(payload + 8, (int)strlen(payload + 8), &material->data, &size) == 0 && size > 0) {
			material->size = (size_t)size;
			material->refused = NULL;
		} else {
			material->refused = "its baseColorTexture's data URI is not base64";
		}
		return;
	}
	int view = index_of(cJSON_GetObjectItemCaseSensitive(image, "bufferView"), s->bufferView_count);
	if (view < 0 || s->bufferViews[view].length == 0) {
		return;
	}
	// read_view checked that the view is inside its buffer.
	const BufferView *bytes = &s->bufferViews[view];
	material->data = (uint8_t *)malloc(bytes->length);
	if (!material->data) {
		material->refused = "out of memory";
		return;
	}
	memcpy(material->data, s->buffers[bytes->buffer].data + bytes->offset, bytes->length);
	material->size = bytes->length;
	material->refused = NULL;
}

// Reads bufferView i: whole numbers, and inside its buffer.
static int
read_view(GltfState *s, int i, const cJSON *json)
{
	BufferView *view = &s->bufferViews[i];
	view->buffer = index_of(cJSON_GetObjectItemCaseSensitive(json, "buffer"), s->buffer_count);
	if (view->buffer < 0) {
		return fail(s->path, "bufferView %d: its buffer isn't one of the model's", i);
	}
	if (size_field(s->path, "bufferView", i, json, "byteOffset", 0, &view->offset)
		|| size_field(s->path, "bufferView", i, json, "byteLength", 1, &view->length)
		|| size_field(s->path, "bufferView", i, json, "byteStride", 0, &view->stride)) {
		return 1;
	}
	size_t size = s->buffers[view->buffer].length;
	if (view->length > size || view->offset > size - view->length) {
		return fail(s->path, "bufferView %d: byteOffset and byteLength go past its buffer's %lu bytes", i, (unsigned long)size);
	}
	return 0;
}

// A sparse accessor's elements (glTF 2.0 specification, Sparse Accessors) as an ordinary one's in a buffer of its own: what
// accessor i reads, or zeros, with the ones the sparse part gives in their places.
static int
accessor_sparse(GltfState *s, int i, const cJSON *sparse, int zeros)
{
	Accessor *acc = &s->accessors[i];
	const cJSON *indices = cJSON_GetObjectItemCaseSensitive(sparse, "indices");
	const cJSON *values = cJSON_GetObjectItemCaseSensitive(sparse, "values");
	size_t count, type, at_index, at_value;
	int index_view = index_of(cJSON_GetObjectItemCaseSensitive(indices, "bufferView"), s->bufferView_count);
	int value_view = index_of(cJSON_GetObjectItemCaseSensitive(values, "bufferView"), s->bufferView_count);
	if (index_view < 0 || value_view < 0) {
		return fail(s->path, "accessor %d: its sparse indices or values are in no bufferView of the model's", i);
	}
	if (size_field(s->path, "sparse accessor", i, sparse, "count", 1, &count)
		|| size_field(s->path, "sparse accessor", i, indices, "componentType", 1, &type)
		|| size_field(s->path, "sparse accessor", i, indices, "byteOffset", 0, &at_index)
		|| size_field(s->path, "sparse accessor", i, values, "byteOffset", 0, &at_value)) {
		return 1;
	}
	size_t wide = type == GLTF_COMPONENT_UINT32 ? 4 : type == GLTF_COMPONENT_UINT16 ? 2 : type == GLTF_COMPONENT_UINT8 ? 1 : 0;
	size_t element = acc->component * (size_t)acc->components;
	const BufferView *iv = &s->bufferViews[index_view], *vv = &s->bufferViews[value_view];
	if (wide == 0 || count > (size_t)acc->count || at_index > iv->length || (uint64_t)count * wide > iv->length - at_index
		|| at_value > vv->length || (uint64_t)count * element > vv->length - at_value) {
		return fail(s->path, "accessor %d: its sparse indices or values go past their bufferViews", i);
	}
	uint8_t *data = (uint8_t *)calloc((size_t)acc->count + 1, element);
	Buffer *more = data ? (Buffer *)realloc(s->buffers, ((size_t)s->buffer_count + 1) * sizeof(Buffer)) : NULL;
	if (!more) {
		free(data);
		return fail(s->path, "out of memory");
	}
	s->buffers = more;
	for (int e = 0; !zeros && e < acc->count; e++) {
		memcpy(data + (size_t)e * element, s->buffers[acc->buffer].data + acc->offset + (size_t)e * acc->stride, element);
	}
	s->buffers[s->buffer_count].data = data;
	s->buffers[s->buffer_count].length = (size_t)acc->count * element;
	acc->buffer = s->buffer_count++;
	acc->offset = 0;
	acc->stride = element;
	for (size_t k = 0; k < count; k++) {
		const uint8_t *from = s->buffers[iv->buffer].data + iv->offset + at_index + k * wide;
		uint32_t which = 0;
		for (size_t b = 0; b < wide; b++) {
			which |= (uint32_t)from[b] << (8 * b);
		}
		if (which >= (uint32_t)acc->count) {
			return fail(s->path, "accessor %d: a sparse index is past its %d elements", i, acc->count);
		}
		memcpy(data + (size_t)which * element, s->buffers[vv->buffer].data + vv->offset + at_value + k * element, element);
	}
	return 0;
}

// Reads accessor i: its last element ends inside its bufferView, which is inside its buffer, so no other read asks.
static int
read_accessor(GltfState *s, int i, const cJSON *json)
{
	static const struct {
		const char *name;
		int components;
	} types[] = { { "SCALAR", 1 }, { "VEC2", 2 }, { "VEC3", 3 }, { "VEC4", 4 }, { "MAT4", 16 } };
	Accessor *acc = &s->accessors[i];
	const cJSON *sparse = cJSON_GetObjectItemCaseSensitive(json, "sparse");
	const cJSON *view_item = cJSON_GetObjectItemCaseSensitive(json, "bufferView");
	int view_index = index_of(view_item, s->bufferView_count);
	if (view_index < 0 && (view_item || !sparse)) {
		return fail(s->path, "accessor %d: its bufferView isn't one of the model's", i);
	}
	const cJSON *type = cJSON_GetObjectItemCaseSensitive(json, "type");
	acc->components = 0;
	for (size_t t = 0; cJSON_IsString(type) && t < sizeof(types) / sizeof(types[0]); t++) {
		if (strcmp(type->valuestring, types[t].name) == 0) {
			acc->components = types[t].components;
		}
	}
	if (acc->components == 0) {
		return fail(s->path, "accessor %d: type %s not supported", i, cJSON_IsString(type) ? type->valuestring : "?");
	}
	size_t offset, component, count;
	if (size_field(s->path, "accessor", i, json, "byteOffset", 0, &offset)
		|| size_field(s->path, "accessor", i, json, "componentType", 1, &component)
		|| size_field(s->path, "accessor", i, json, "count", 1, &count)) {
		return 1;
	}
	acc->componentType = (int)component;
	switch (acc->componentType) {
	case GLTF_COMPONENT_FLOAT:
	case GLTF_COMPONENT_UINT32:
		acc->component = 4;
		break;
	case GLTF_COMPONENT_UINT16:
		acc->component = 2;
		break;
	case GLTF_COMPONENT_UINT8:
		acc->component = 1;
		break;
	default:
		return fail(s->path, "accessor %d: componentType %d not supported", i, acc->componentType);
	}
	size_t element = acc->component * (size_t)acc->components;
	if (view_index < 0) {
		// With none, its elements are zeros but the sparse ones (glTF 2.0 specification, Sparse Accessors): nothing of the
		// file's bounds how many.
		if (count > GLTF_ZEROS_MAX) {
			return fail(s->path, "accessor %d: %lu elements in no bufferView, more than this converter's %d", i,
				(unsigned long)count, GLTF_ZEROS_MAX);
		}
		acc->count = (int)count;
		acc->stride = element;
		return accessor_sparse(s, i, sparse, 1);
	}
	const BufferView *view = &s->bufferViews[view_index];
	acc->stride = view->stride ? view->stride : element;
	// The bytes from the first element to the last one's end: in 64 bits, whatever size_t is.
	uint64_t used = count > 0 ? (uint64_t)acc->stride * (count - 1) + element : 0;
	if (used > view->length || offset > view->length - used) {
		return fail(s->path, "accessor %d: its elements go past its bufferView's %lu bytes", i, (unsigned long)view->length);
	}
	if (count > GLTF_TRIANGLES_MAX) {
		return fail(s->path, "accessor %d: more than %d elements", i, GLTF_TRIANGLES_MAX);
	}
	acc->buffer = view->buffer;
	acc->offset = view->offset + offset;
	acc->count = (int)count;
	return sparse ? accessor_sparse(s, i, sparse, 0) : 0;
}

// The first and last keys of a sampler and how many it has, their times rising; the output's elements a key are for the
// caller to check.
static int
sampler_input(const GltfState *s, const cJSON *sampler, int c, const Accessor **input)
{
	int index = index_of(cJSON_GetObjectItemCaseSensitive(sampler, "input"), s->accessor_count);
	*input = index >= 0 ? &s->accessors[index] : NULL;
	if (!*input || (*input)->components != 1 || (*input)->componentType != GLTF_COMPONENT_FLOAT || (*input)->count == 0) {
		return fail(s->path, "animation channel %d: its times are no SCALAR accessor of floats", c);
	}
	double before = 0.0;
	for (int k = 0; k < (*input)->count; k++) {
		double time;
		if (read_vector(s, *input, k, &time) || (k > 0 && !(time > before))) {
			return fail(s->path, "animation channel %d: its times don't rise", c);
		}
		before = time;
	}
	return 0;
}

// The quaternion part of the way from a to b, along the shorter arc (glTF 2.0 specification, Appendix C).
static void
slerp(const double *a, const double *b, double part, double *out)
{
	double cosine = a[0] * b[0] + a[1] * b[1] + a[2] * b[2] + a[3] * b[3];
	double sign = cosine < 0.0 ? -1.0 : 1.0;
	double from = 1.0 - part, to = part;
	cosine = fabs(cosine);
	// Nearer than this the arc is straight, and its sine too small to divide by.
	if (cosine < 0.999999) {
		double angle = acos(cosine);
		from = sin((1.0 - part) * angle) / sin(angle);
		to = sin(part * angle) / sin(angle);
	}
	double length = 0.0;
	for (int k = 0; k < 4; k++) {
		out[k] = from * a[k] + sign * to * b[k];
		length += out[k] * out[k];
	}
	length = sqrt(length);
	for (int k = 0; length > 0.0 && k < 4; k++) {
		out[k] /= length;
	}
}

// Value v of the element of a sampler's output at time, size numbers; three elements a key, the tangents round each, when
// it is a cubic spline (glTF 2.0 specification, Animations and Appendix C).
static int
sampler_value(const GltfState *s, const cJSON *sampler, int c, const Accessor *input, double time, int size, int rotation,
	double *out)
{
	const cJSON *how_item = cJSON_GetObjectItemCaseSensitive(sampler, "interpolation");
	const char *how = cJSON_IsString(how_item) ? how_item->valuestring : "LINEAR";
	int cubic = strcmp(how, "CUBICSPLINE") == 0;
	int step = strcmp(how, "STEP") == 0;
	if (!cubic && !step && strcmp(how, "LINEAR") != 0) {
		return fail(s->path, "animation channel %d: interpolation %s is none of the specification's", c, how);
	}
	int index = index_of(cJSON_GetObjectItemCaseSensitive(sampler, "output"), s->accessor_count);
	const Accessor *output = index >= 0 ? &s->accessors[index] : NULL;
	int each = cubic ? 3 : 1;
	if (!output || output->componentType != GLTF_COMPONENT_FLOAT || output->components > 4 || size == 0
		|| (double)output->count * output->components != (double)input->count * each * size) {
		return fail(s->path, "animation channel %d: its values are not floats, %d a key", c, each * size);
	}
	// The key at or before time, and the next; before the first and after the last the value stays.
	int key = 0;
	double at = 0.0, next = 0.0;
	(void)read_vector(s, input, 0, &at);
	while (key + 1 < input->count && !read_vector(s, input, key + 1, &next) && next <= time) {
		at = next;
		key++;
	}
	int last = key + 1 >= input->count || time <= at || step;
	double part = last ? 0.0 : (time - at) / (next - at);
	double *values = (double *)malloc((size_t)size * 4 * sizeof(double));
	if (!values) {
		return fail(s->path, "out of memory");
	}
	// The value of this key, its tangent out, the next's tangent in and its value.
	const int element[4] = { key * each + (cubic ? 1 : 0), key * each + 2, (key + 1) * each, (key + 1) * each + (cubic ? 1 : 0) };
	int failed = 0;
	for (int e = 0; !failed && e < 4; e++) {
		if ((e > 0 && last) || ((e == 1 || e == 2) && !cubic)) {
			continue;
		}
		double one[4];
		for (int k = 0; !failed && k < size; k++) {
			int number = element[e] * size + k;
			failed = read_vector(s, output, number / output->components, one);
			values[e * size + k] = one[number % output->components];
		}
	}
	if (failed) {
		free(values);
		return fail(s->path, "animation channel %d: cannot read its values", c);
	}
	if (last) {
		memcpy(out, values, (size_t)size * sizeof(double));
	} else if (cubic) {
		double t = part, t2 = t * t, t3 = t2 * t, span = next - at;
		for (int k = 0; k < size; k++) {
			out[k] = (2.0 * t3 - 3.0 * t2 + 1.0) * values[k] + span * (t3 - 2.0 * t2 + t) * values[size + k]
				+ (3.0 * t2 - 2.0 * t3) * values[3 * size + k] + span * (t3 - t2) * values[2 * size + k];
		}
	} else if (rotation) {
		slerp(values, values + 3 * size, part, out);
	} else {
		for (int k = 0; k < size; k++) {
			out[k] = values[k] + (values[3 * size + k] - values[k]) * part;
		}
	}
	if (rotation && cubic) {
		slerp(out, out, 0.0, out);
	}
	free(values);
	return 0;
}

static int
time_compare(const void *x, const void *y)
{
	double a = *(const double *)x, b = *(const double *)y;
	return (a > b) - (a < b);
}

// The time of the pose's frame among the animation's channels' keys, and how many frames there are when each different key
// is one.
static int
pose_time(const GltfState *s, const cJSON *channels, const cJSON *samplers, GltfPose *pose, double *time)
{
	int count = cJSON_GetArraySize(channels);
	int total = 0;
	double *times = NULL;
	for (int c = 0; c < count; c++) {
		const cJSON *channel = cJSON_GetArrayItem(channels, c);
		int index = index_of(cJSON_GetObjectItemCaseSensitive(channel, "sampler"), cJSON_GetArraySize(samplers));
		const Accessor *input;
		if (index < 0) {
			free(times);
			return fail(s->path, "animation channel %d: its sampler isn't one of the animation's", c);
		}
		if (sampler_input(s, cJSON_GetArrayItem(samplers, index), c, &input)) {
			free(times);
			return 1;
		}
		double *more = (double *)realloc(times, ((size_t)total + (size_t)input->count) * sizeof(double));
		if (!more) {
			free(times);
			return fail(s->path, "out of memory");
		}
		times = more;
		for (int k = 0; k < input->count; k++) {
			(void)read_vector(s, input, k, &times[total++]);
		}
	}
	gltf_pose_time(times, total, pose, time);
	free(times);
	return 0;
}

void
gltf_pose_time(double *times, int total, GltfPose *pose, double *time)
{
	qsort(times, (size_t)total, sizeof(double), time_compare);
	double first = times[0], last = times[total - 1];
	pose->seconds = last - first;
	if (pose->keyed) {
		int kept = 0;
		for (int i = 0; i < total; i++) {
			if (kept == 0 || times[i] != times[kept - 1]) {
				times[kept++] = times[i];
			}
		}
		pose->frames = kept;
		*time = times[pose->frame < kept ? pose->frame : kept - 1];
	} else {
		*time = pose->frames > 1 ? first + (last - first) * pose->frame / (pose->frames - 1) : first;
	}
}

// Puts the nodes and their morph targets' weights where the animation of that name has them.
static int
animation_pose(GltfState *s, GltfPose *pose)
{
	const cJSON *animations = cJSON_GetObjectItemCaseSensitive(s->root, "animations");
	const cJSON *animation = NULL;
	const cJSON *each;
	cJSON_ArrayForEach(each, animations) {
		const cJSON *name = cJSON_GetObjectItemCaseSensitive(each, "name");
		if (!animation && cJSON_IsString(name) && strcmp(name->valuestring, pose->animation) == 0) {
			animation = each;
		}
	}
	if (!animation) {
		return fail(s->path, "no animation named '%s'", pose->animation);
	}
	const cJSON *channels = cJSON_GetObjectItemCaseSensitive(animation, "channels");
	const cJSON *samplers = cJSON_GetObjectItemCaseSensitive(animation, "samplers");
	if (!cJSON_IsArray(channels) || cJSON_GetArraySize(channels) == 0 || !cJSON_IsArray(samplers)) {
		return fail(s->path, "the animation '%s' has no channels", pose->animation);
	}
	double time;
	if (pose_time(s, channels, samplers, pose, &time)) {
		return 1;
	}
	for (int c = 0; c < cJSON_GetArraySize(channels); c++) {
		const cJSON *channel = cJSON_GetArrayItem(channels, c);
		const cJSON *sampler = cJSON_GetArrayItem(samplers, index_of(cJSON_GetObjectItemCaseSensitive(channel, "sampler"),
			cJSON_GetArraySize(samplers)));
		const cJSON *target = cJSON_GetObjectItemCaseSensitive(channel, "target");
		const cJSON *node_item = cJSON_GetObjectItemCaseSensitive(target, "node");
		const cJSON *path = cJSON_GetObjectItemCaseSensitive(target, "path");
		if (!node_item) {
			continue;      // the specification says to pass over it
		}
		int n = index_of(node_item, s->node_count);
		if (n < 0 || !cJSON_IsString(path)) {
			return fail(s->path, "animation channel %d: its target is no node of the model's", c);
		}
		Node *node = &s->nodes[n];
		const Accessor *input;
		if (sampler_input(s, sampler, c, &input)) {
			return 1;
		}
		int failed;
		if (strcmp(path->valuestring, "weights") == 0) {
			failed = sampler_value(s, sampler, c, input, time, node->weight_count, 0, node->weights);
		} else if (node->turned) {
			failed = fail(s->path, "animation channel %d: node %d has a matrix, which can't be animated", c, n);
		} else if (strcmp(path->valuestring, "translation") == 0) {
			failed = sampler_value(s, sampler, c, input, time, 3, 0, node->t);
		} else if (strcmp(path->valuestring, "rotation") == 0) {
			failed = sampler_value(s, sampler, c, input, time, 4, 1, node->q);
		} else if (strcmp(path->valuestring, "scale") == 0) {
			failed = sampler_value(s, sampler, c, input, time, 3, 0, node->s);
		} else {
			failed = fail(s->path, "animation channel %d: path %s is none of the specification's", c, path->valuestring);
		}
		if (failed) {
			return 1;
		}
		if (!node->turned) {
			node->world = mat4_from_trs(node->t, node->q, node->s);
		}
	}
	return 0;
}

// The weights of node i's morph targets, one a target of its mesh's first primitive: the node's, or the mesh's, or 0 (glTF
// 2.0 specification, Morph Targets).
static int
weights_read(GltfState *s, int i, const cJSON *json)
{
	Node *node = &s->nodes[i];
	const cJSON *meshes = cJSON_GetObjectItemCaseSensitive(s->root, "meshes");
	int m = index_of(cJSON_GetObjectItemCaseSensitive(json, "mesh"), cJSON_IsArray(meshes) ? cJSON_GetArraySize(meshes) : 0);
	const cJSON *mesh = m >= 0 ? cJSON_GetArrayItem(meshes, m) : NULL;
	const cJSON *prim = cJSON_GetArrayItem(cJSON_GetObjectItemCaseSensitive(mesh, "primitives"), 0);
	const cJSON *targets = cJSON_GetObjectItemCaseSensitive(prim, "targets");
	int count = cJSON_IsArray(targets) ? cJSON_GetArraySize(targets) : 0;
	if (count == 0) {
		return 0;
	}
	const cJSON *weights = cJSON_GetObjectItemCaseSensitive(json, "weights");
	weights = weights ? weights : cJSON_GetObjectItemCaseSensitive(mesh, "weights");
	node->weights = (double *)calloc((size_t)count, sizeof(double));
	if (!node->weights) {
		return fail(s->path, "out of memory");
	}
	node->weight_count = count;
	for (int t = 0; weights && t < count; t++) {
		const cJSON *weight = cJSON_GetArrayItem(weights, t);
		if (!cJSON_IsNumber(weight) || !isfinite(weight->valuedouble)) {
			return fail(s->path, "node %d: its weights are not a number a morph target", i);
		}
		node->weights[t] = weight->valuedouble;
	}
	return 0;
}

int
gltf_read(const char *path, GltfPose *pose, Gltf *out)
{
	memset(out, 0, sizeof(*out));
	out->normals = -1;

	GltfState s;
	memset(&s, 0, sizeof(s));
	s.path = path;
	s.out = out;

	// Read the file whole.
	uint8_t *file_data = NULL;
	size_t file_size = 0;
	if (read_file(path, &file_data, &file_size) != 0) {
		return fail(path, "cannot read file");
	}

	// deps[0] is the input file itself.
	out->deps = (char **)malloc(sizeof(char *));
	if (!out->deps) {
		free(file_data);
		return fail(path, "out of memory");
	}
	out->deps[0] = (char *)malloc(strlen(path) + 1);
	if (!out->deps[0]) {
		free(out->deps);
		out->deps = NULL;
		free(file_data);
		return fail(path, "out of memory");
	}
	strcpy(out->deps[0], path);
	out->dep_count = 1;

	// Tell .glb from .gltf by the first four bytes (glTF 2.0 specification, GLB File Format Specification).
	uint8_t *json_data = NULL;
	size_t json_size = 0;

	if (file_size >= 12 && u32le(file_data) == GLTF_MAGIC) {
		uint32_t version = u32le(file_data + 4);
		if (version != GLTF_VERSION) {
			free(out->deps[0]);
			free(out->deps);
			out->deps = NULL;
			out->dep_count = 0;
			free(file_data);
			return fail(path, "a .glb of version %u: glTF 2.0 is 2", version);
		}
		uint32_t length = u32le(file_data + 8);
		if (length != file_size) {
			free(out->deps[0]);
			free(out->deps);
			out->deps = NULL;
			out->dep_count = 0;
			free(file_data);
			return fail(path, "GLB header length does not match file size");
		}
		// Walk the chunks (glTF 2.0 specification, GLB File Format Specification).
		size_t off = 12;
		while (off <= file_size && file_size - off >= 8) {
			uint32_t chunk_len = u32le(file_data + off);
			uint32_t chunk_type = u32le(file_data + off + 4);
			off += 8;
			if (chunk_len > file_size - off) {
				gltf_state_free(&s);
				free(out->deps[0]);
				free(out->deps);
				out->deps = NULL;
				out->dep_count = 0;
				free(file_data);
				return fail(path, "GLB chunk exceeds file");
			}
			if (chunk_type == GLTF_CHUNK_JSON) {
				json_data = file_data + off;
				json_size = chunk_len;
			} else if (chunk_type == GLTF_CHUNK_BIN && !s.buffers) {
				// Copy the BIN chunk into a separate allocation so it can be freed independently
				// of file_data (glTF 2.0 specification, GLB File Format Specification).
				uint8_t *bin_copy = (uint8_t *)malloc(chunk_len);
				if (bin_copy) {
					memcpy(bin_copy, file_data + off, chunk_len);
					s.buffers = (Buffer *)calloc(1, sizeof(Buffer));
					if (s.buffers) {
						s.buffer_count = 1;
						s.buffers[0].data = bin_copy;
						s.buffers[0].length = chunk_len;
					} else {
						free(bin_copy);
					}
				}
			}
			off += chunk_len;
			off += (4 - (chunk_len & 3)) & 3;
		}
		if (!json_data) {
			gltf_state_free(&s);
			free(out->deps[0]);
			free(out->deps);
			out->deps = NULL;
			out->dep_count = 0;
			free(file_data);
			return fail(path, "GLB has no JSON chunk");
		}
	} else {
		json_data = file_data;
		json_size = file_size;
	}

	// Parse the JSON.
	s.root = cJSON_ParseWithLength((const char *)json_data, json_size);
	if (!s.root) {
		gltf_state_free(&s);
		free(out->deps[0]);
		free(out->deps);
		out->deps = NULL;
		out->dep_count = 0;
		free(file_data);
		return fail(path, "bad JSON");
	}

	// asset.version must start with "2." (glTF 2.0 specification, Asset).
	const cJSON *asset = cJSON_GetObjectItemCaseSensitive(s.root, "asset");
	if (asset && cJSON_IsObject(asset)) {
		const cJSON *ver = cJSON_GetObjectItemCaseSensitive(asset, "version");
		if (ver && cJSON_IsString(ver) && strncmp(ver->valuestring, "2.", 2) != 0) {
			// The version is cJSON's string: the message goes out before the tree is freed.
			fail(path, "asset.version is %s, not 2.x", ver->valuestring);
			gltf_state_free(&s);
			free(out->deps[0]);
			free(out->deps);
			out->deps = NULL;
			out->dep_count = 0;
			free(file_data);
			return 1;
		}
	}

	// extensionsRequired: any non-empty array is refused (glTF 2.0 specification, Specifying Extensions).
	const cJSON *ext_req = cJSON_GetObjectItemCaseSensitive(s.root, "extensionsRequired");
	if (ext_req && cJSON_IsArray(ext_req) && cJSON_GetArraySize(ext_req) > 0) {
		cJSON *first = cJSON_GetArrayItem(ext_req, 0);
		const char *name = (first && cJSON_IsString(first)) ? first->valuestring : "?";
		// The name is cJSON's, so the message goes out before the tree is freed.
		fail(path, "needs extension %s, which this reader does not take", name);
		gltf_state_free(&s);
		free(out->deps[0]);
		free(out->deps);
		out->deps = NULL;
		out->dep_count = 0;
		free(file_data);
		return 1;
	}

	// The directory of the input file, for resolving relative URIs.
	const char *last_sep = strrchr(path, '/');
	if (!last_sep) {
		last_sep = strrchr(path, '\\');
	}
	if (last_sep) {
		size_t dir_len = (size_t)(last_sep - path);
		s.base_dir = (char *)malloc(dir_len + 1);
		if (s.base_dir) {
			memcpy(s.base_dir, path, dir_len);
			s.base_dir[dir_len] = '\0';
		}
	} else {
		s.base_dir = (char *)malloc(2);
		if (s.base_dir) {
			memcpy(s.base_dir, ".", 2);
		}
	}

	// buffers (glTF 2.0 specification, Buffers and Buffer Views).
	const cJSON *buffers_arr = cJSON_GetObjectItemCaseSensitive(s.root, "buffers");
	if (buffers_arr && cJSON_IsArray(buffers_arr)) {
		s.buffer_count = cJSON_GetArraySize(buffers_arr);
		if (s.buffer_count > 0) {
			if (!s.buffers) {
				// Not a GLB (or GLB with no BIN chunk): allocate the array.
				s.buffers = (Buffer *)calloc((size_t)s.buffer_count, sizeof(Buffer));
				if (!s.buffers) {
					gltf_state_free(&s);
					free(out->deps[0]);
					free(out->deps);
					out->deps = NULL;
					out->dep_count = 0;
					free(file_data);
					return fail(path, "out of memory");
				}
			} else {
				// GLB with a BIN chunk: grow to hold all buffers.
				Buffer *nb = (Buffer *)realloc(s.buffers, (size_t)s.buffer_count * sizeof(Buffer));
				if (!nb) {
					gltf_state_free(&s);
					free(out->deps[0]);
					free(out->deps);
					out->deps = NULL;
					out->dep_count = 0;
					free(file_data);
					return fail(path, "out of memory");
				}
				s.buffers = nb;
				memset(s.buffers + 1, 0, (size_t)(s.buffer_count - 1) * sizeof(Buffer));
			}
		}
		for (int i = 0; i < s.buffer_count; i++) {
			if (load_buffer(&s, i, cJSON_GetArrayItem(buffers_arr, i)) != 0) {
				gltf_state_free(&s);
				for (int d = 0; d < out->dep_count; d++) {
					free(out->deps[d]);
				}
				free(out->deps);
				out->deps = NULL;
				out->dep_count = 0;
				free(file_data);
				return 1;
			}
		}
	}

	// bufferViews (glTF 2.0 specification, Buffers and Buffer Views).
	const cJSON *bvs_arr = cJSON_GetObjectItemCaseSensitive(s.root, "bufferViews");
	if (bvs_arr && cJSON_IsArray(bvs_arr)) {
		s.bufferView_count = cJSON_GetArraySize(bvs_arr);
		if (s.bufferView_count > 0) {
			s.bufferViews = (BufferView *)calloc((size_t)s.bufferView_count, sizeof(BufferView));
			if (!s.bufferViews) {
				gltf_state_free(&s);
				for (int d = 0; d < out->dep_count; d++) {
					free(out->deps[d]);
				}
				free(out->deps);
				out->deps = NULL;
				out->dep_count = 0;
				free(file_data);
				return fail(path, "out of memory");
			}
		}
		for (int i = 0; i < s.bufferView_count; i++) {
			if (read_view(&s, i, cJSON_GetArrayItem(bvs_arr, i)) != 0) {
				gltf_state_free(&s);
				for (int d = 0; d < out->dep_count; d++) {
					free(out->deps[d]);
				}
				free(out->deps);
				out->deps = NULL;
				out->dep_count = 0;
				free(file_data);
				return 1;
			}
		}
	}

	// accessors (glTF 2.0 specification, Accessors).
	const cJSON *accs_arr = cJSON_GetObjectItemCaseSensitive(s.root, "accessors");
	if (accs_arr && cJSON_IsArray(accs_arr)) {
		s.accessor_count = cJSON_GetArraySize(accs_arr);
		if (s.accessor_count > 0) {
			s.accessors = (Accessor *)calloc((size_t)s.accessor_count, sizeof(Accessor));
			if (!s.accessors) {
				gltf_state_free(&s);
				for (int d = 0; d < out->dep_count; d++) {
					free(out->deps[d]);
				}
				free(out->deps);
				out->deps = NULL;
				out->dep_count = 0;
				free(file_data);
				return fail(path, "out of memory");
			}
		}
		for (int i = 0; i < s.accessor_count; i++) {
			if (read_accessor(&s, i, cJSON_GetArrayItem(accs_arr, i)) != 0) {
				gltf_state_free(&s);
				for (int d = 0; d < out->dep_count; d++) {
					free(out->deps[d]);
				}
				free(out->deps);
				out->deps = NULL;
				out->dep_count = 0;
				free(file_data);
				return 1;
			}
		}
	}

	// nodes (glTF 2.0 specification, Nodes and Hierarchy).
	const cJSON *nodes_arr = cJSON_GetObjectItemCaseSensitive(s.root, "nodes");
	if (nodes_arr && cJSON_IsArray(nodes_arr)) {
		s.node_count = cJSON_GetArraySize(nodes_arr);
		if (s.node_count > 0) {
			s.nodes = (Node *)calloc((size_t)s.node_count, sizeof(Node));
			if (!s.nodes) {
				gltf_state_free(&s);
				for (int d = 0; d < out->dep_count; d++) {
					free(out->deps[d]);
				}
				free(out->deps);
				out->deps = NULL;
				out->dep_count = 0;
				free(file_data);
				return fail(path, "out of memory");
			}
		}
		for (int i = 0; i < s.node_count; i++) {
			cJSON *nd = cJSON_GetArrayItem(nodes_arr, i);
			const cJSON *mat_i = cJSON_GetObjectItemCaseSensitive(nd, "matrix");
			if (mat_i && cJSON_IsArray(mat_i) && cJSON_GetArraySize(mat_i) == 16) {
				double m[16];
				for (int j = 0; j < 16; j++) {
					m[j] = cJSON_GetArrayItem(mat_i, j)->valuedouble;
				}
				s.nodes[i].world = mat4_from_array(m);
				s.nodes[i].turned = 1;
			} else {
				double t[3] = {0.0, 0.0, 0.0};
				double q[4] = {0.0, 0.0, 0.0, 1.0};
				double sc[3] = {1.0, 1.0, 1.0};
				const cJSON *tr = cJSON_GetObjectItemCaseSensitive(nd, "translation");
				if (tr && cJSON_IsArray(tr) && cJSON_GetArraySize(tr) == 3) {
					for (int j = 0; j < 3; j++) {
						t[j] = cJSON_GetArrayItem(tr, j)->valuedouble;
					}
				}
				const cJSON *ro = cJSON_GetObjectItemCaseSensitive(nd, "rotation");
				if (ro && cJSON_IsArray(ro) && cJSON_GetArraySize(ro) == 4) {
					for (int j = 0; j < 4; j++) {
						q[j] = cJSON_GetArrayItem(ro, j)->valuedouble;
					}
				}
				const cJSON *sl = cJSON_GetObjectItemCaseSensitive(nd, "scale");
				if (sl && cJSON_IsArray(sl) && cJSON_GetArraySize(sl) == 3) {
					for (int j = 0; j < 3; j++) {
						sc[j] = cJSON_GetArrayItem(sl, j)->valuedouble;
					}
				}
				s.nodes[i].world = mat4_from_trs(t, q, sc);
				memcpy(s.nodes[i].t, t, sizeof(t));
				memcpy(s.nodes[i].q, q, sizeof(q));
				memcpy(s.nodes[i].s, sc, sizeof(sc));
			}
			if (weights_read(&s, i, nd) != 0) {
				gltf_state_free(&s);
				for (int d = 0; d < out->dep_count; d++) {
					free(out->deps[d]);
				}
				free(out->deps);
				out->deps = NULL;
				out->dep_count = 0;
				free(file_data);
				return 1;
			}
			const cJSON *ch = cJSON_GetObjectItemCaseSensitive(nd, "children");
			if (ch && cJSON_IsArray(ch)) {
				int nc = cJSON_GetArraySize(ch);
				s.nodes[i].children = (int *)malloc((size_t)nc * sizeof(int));
				if (!s.nodes[i].children) {
					gltf_state_free(&s);
					for (int d = 0; d < out->dep_count; d++) {
						free(out->deps[d]);
					}
					free(out->deps);
					out->deps = NULL;
					out->dep_count = 0;
					free(file_data);
					return fail(path, "out of memory");
				}
				for (int j = 0; j < nc; j++) {
					s.nodes[i].children[j] = index_of(cJSON_GetArrayItem(ch, j), s.node_count);
				}
				s.nodes[i].child_count = nc;
			}
		}
	}

	if (pose && animation_pose(&s, pose) != 0) {
		gltf_state_free(&s);
		for (int d = 0; d < out->dep_count; d++) {
			free(out->deps[d]);
		}
		free(out->deps);
		out->deps = NULL;
		out->dep_count = 0;
		free(file_data);
		return 1;
	}

	// materials (glTF 2.0 specification, Materials).
	const cJSON *mats_arr = cJSON_GetObjectItemCaseSensitive(s.root, "materials");
	if (mats_arr && cJSON_IsArray(mats_arr)) {
		s.material_count = cJSON_GetArraySize(mats_arr);
		if (s.material_count > 0) {
			s.materials = (GltfMaterial *)calloc((size_t)s.material_count, sizeof(GltfMaterial));
			if (!s.materials) {
				gltf_state_free(&s);
				for (int d = 0; d < out->dep_count; d++) {
					free(out->deps[d]);
				}
				free(out->deps);
				out->deps = NULL;
				out->dep_count = 0;
				free(file_data);
				return fail(path, "out of memory");
			}
		}
		for (int i = 0; i < s.material_count; i++) {
			cJSON *mt = cJSON_GetArrayItem(mats_arr, i);
			const cJSON *nm = cJSON_GetObjectItemCaseSensitive(mt, "name");
			const char *name_str = (nm && cJSON_IsString(nm)) ? nm->valuestring : "";
			s.materials[i].name = (char *)malloc(strlen(name_str) + 1);
			if (!s.materials[i].name) {
				gltf_state_free(&s);
				for (int d = 0; d < out->dep_count; d++) {
					free(out->deps[d]);
				}
				free(out->deps);
				out->deps = NULL;
				out->dep_count = 0;
				free(file_data);
				return fail(path, "out of memory");
			}
			strcpy(s.materials[i].name, name_str);
			s.materials[i].rgb[0] = 1.0;
			s.materials[i].rgb[1] = 1.0;
			s.materials[i].rgb[2] = 1.0;
			s.materials[i].two_sided = cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(mt, "doubleSided"));
			const cJSON *pbr = cJSON_GetObjectItemCaseSensitive(mt, "pbrMetallicRoughness");
			if (pbr && cJSON_IsObject(pbr)) {
				const cJSON *bcf = cJSON_GetObjectItemCaseSensitive(pbr, "baseColorFactor");
				if (bcf && cJSON_IsArray(bcf) && cJSON_GetArraySize(bcf) >= 3) {
					for (int j = 0; j < 3; j++) {
						s.materials[i].rgb[j] = cJSON_GetArrayItem(bcf, j)->valuedouble;
						if (s.materials[i].rgb[j] < 0.0 || s.materials[i].rgb[j] > 1.0) {
							gltf_state_free(&s);
							for (int d = 0; d < out->dep_count; d++) {
								free(out->deps[d]);
							}
							free(out->deps);
							out->deps = NULL;
							out->dep_count = 0;
							free(file_data);
							return fail(path, "material %d: baseColorFactor component %d out of [0,1]", i, j);
						}
					}
				}
				const cJSON *bct = cJSON_GetObjectItemCaseSensitive(pbr, "baseColorTexture");
				if (bct) {
					material_texture(&s, &s.materials[i], bct);
				}
			}
		}
	}

	// The default scene (glTF 2.0 specification, Scenes).
	const cJSON *scene_i = cJSON_GetObjectItemCaseSensitive(s.root, "scene");
	const cJSON *scenes_arr = cJSON_GetObjectItemCaseSensitive(s.root, "scenes");
	int scene_count = cJSON_IsArray(scenes_arr) ? cJSON_GetArraySize(scenes_arr) : 0;
	int scene_idx = scene_i ? index_of(scene_i, scene_count) : 0;
	if (scene_idx < 0 || scene_idx >= scene_count) {
		gltf_state_free(&s);
		for (int d = 0; d < out->dep_count; d++) {
			free(out->deps[d]);
		}
		free(out->deps);
		out->deps = NULL;
		out->dep_count = 0;
		free(file_data);
		return fail(path, "no scene to draw");
	}
	cJSON *scene = cJSON_GetArrayItem(scenes_arr, scene_idx);
	const cJSON *scene_nodes = cJSON_GetObjectItemCaseSensitive(scene, "nodes");
	if (!scene_nodes || !cJSON_IsArray(scene_nodes) || cJSON_GetArraySize(scene_nodes) == 0) {
		gltf_state_free(&s);
		for (int d = 0; d < out->dep_count; d++) {
			free(out->deps[d]);
		}
		free(out->deps);
		out->deps = NULL;
		out->dep_count = 0;
		free(file_data);
		return fail(path, "no triangles in the default scene");
	}

	Mat4 identity = mat4_identity();
	for (int i = 0; i < cJSON_GetArraySize(scene_nodes); i++) {
		int ni = index_of(cJSON_GetArrayItem(scene_nodes, i), s.node_count);
		if (walk_node(&s, ni, &identity, 0) != 0) {
			gltf_state_free(&s);
			for (int d = 0; d < out->dep_count; d++) {
				free(out->deps[d]);
			}
			free(out->deps);
			out->deps = NULL;
			out->dep_count = 0;
			free(out->triangles);
			out->triangles = NULL;
			out->triangle_count = 0;
			free(file_data);
			return 1;
		}
	}

	if (out->triangle_count == 0) {
		gltf_state_free(&s);
		for (int d = 0; d < out->dep_count; d++) {
			free(out->deps[d]);
		}
		free(out->deps);
		out->deps = NULL;
		out->dep_count = 0;
		free(out->triangles);
		out->triangles = NULL;
		out->triangle_count = 0;
		free(file_data);
		return fail(path, "no triangles in the default scene");
	}

	// Deep-copy the materials into out (the state's are freed with the state).
	if (s.material_count > 0) {
		out->materials = (GltfMaterial *)malloc((size_t)s.material_count * sizeof(GltfMaterial));
		if (!out->materials) {
			gltf_state_free(&s);
			for (int d = 0; d < out->dep_count; d++) {
				free(out->deps[d]);
			}
			free(out->deps);
			out->deps = NULL;
			out->dep_count = 0;
			free(out->triangles);
			out->triangles = NULL;
			out->triangle_count = 0;
			free(file_data);
			return fail(path, "out of memory");
		}
		for (int i = 0; i < s.material_count; i++) {
			out->materials[i].rgb[0] = s.materials[i].rgb[0];
			out->materials[i].rgb[1] = s.materials[i].rgb[1];
			out->materials[i].rgb[2] = s.materials[i].rgb[2];
			out->materials[i].textured = s.materials[i].textured;
			out->materials[i].refused = s.materials[i].refused;
			out->materials[i].image = s.materials[i].image;
			out->materials[i].coord = s.materials[i].coord;
			out->materials[i].two_sided = s.materials[i].two_sided;
			out->materials[i].size = s.materials[i].size;
			out->materials[i].picture = NULL;
			out->materials[i].data = NULL;
			size_t nl = strlen(s.materials[i].name) + 1;
			out->materials[i].name = (char *)malloc(nl);
			if (!out->materials[i].name) {
				for (int j = 0; j < i; j++) {
					free(out->materials[j].name);
				}
				free(out->materials);
				out->materials = NULL;
				gltf_state_free(&s);
				for (int d = 0; d < out->dep_count; d++) {
					free(out->deps[d]);
				}
				free(out->deps);
				out->deps = NULL;
				out->dep_count = 0;
				free(out->triangles);
				out->triangles = NULL;
				out->triangle_count = 0;
				free(file_data);
				return fail(path, "out of memory");
			}
			memcpy(out->materials[i].name, s.materials[i].name, nl);
		}
		// The pictures go over as they are.
		for (int i = 0; i < s.material_count; i++) {
			out->materials[i].picture = s.materials[i].picture;
			out->materials[i].data = s.materials[i].data;
			s.materials[i].picture = NULL;
			s.materials[i].data = NULL;
		}
		out->material_count = s.material_count;
	}

	// The animations' names, for who takes them all (#1173). With no memory there are fewer.
	const cJSON *animations = cJSON_GetObjectItemCaseSensitive(s.root, "animations");
	int named = cJSON_IsArray(animations) ? cJSON_GetArraySize(animations) : 0;
	out->animations = (char **)calloc((size_t)named + 1, sizeof(char *));
	for (int i = 0; out->animations && i < named; i++) {
		const cJSON *name = cJSON_GetObjectItemCaseSensitive(cJSON_GetArrayItem(animations, i), "name");
		out->animations[i] = name_copy(cJSON_IsString(name) ? name->valuestring : "");
		if (!out->animations[i]) {
			break;
		}
		out->animation_count = i + 1;
	}

	gltf_state_free(&s);
	free(file_data);
	return 0;
}

void
gltf_free(Gltf *g)
{
	if (!g) {
		return;
	}
	free(g->triangles);
	g->triangles = NULL;
	g->triangle_count = 0;
	for (int i = 0; i < g->material_count; i++) {
		free(g->materials[i].name);
		free(g->materials[i].picture);
		free(g->materials[i].data);
	}
	free(g->materials);
	g->materials = NULL;
	g->material_count = 0;
	for (int i = 0; i < g->dep_count; i++) {
		free(g->deps[i]);
	}
	free(g->deps);
	g->deps = NULL;
	g->dep_count = 0;
	g->normals = 0;
	for (int i = 0; g->joint_names && i < g->joint_count; i++) {
		free(g->joint_names[i]);
	}
	free(g->joint_names);
	free(g->joints);
	free(g->inverse_binds);
	g->joint_names = NULL;
	g->joints = g->inverse_binds = NULL;
	g->joint_count = 0;
	for (int i = 0; i < g->animation_count; i++) {
		free(g->animations[i]);
	}
	free(g->animations);
	g->animations = NULL;
	g->animation_count = 0;
}
