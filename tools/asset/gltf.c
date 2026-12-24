/**
 *    Name:         gltf.c
 *    Description:  satasset's glTF 2.0 reader (#141): a .gltf with its buffers, or a .glb, into the
 *                  triangles of its default scene, each corner's position and normal in the scene's space
 *                  and each triangle's material, for model.c to make libmic3d's mesh from.
 *    Version:      0.2.0
 *    Created:      29-11-2026
 *    Modified:     24-12-2026 (0.2.0: baseColorTexture and its TEXCOORD, #699; a node's rotation, which turned by a
 *                  matrix that was no rotation)
 *    Author:       Sebastian Toyos
 *
 *    Written from the Khronos glTF 2.0 specification; no other reader's code was read.
 */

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
		int v[4];
		int cnt = 0;
		while (cnt < 4 && i < in_len) {
			if (in[i] == '=') {
				v[cnt++] = -2;
				i++;
			} else {
				int x = b64_val(in[i]);
				if (x < 0) {
					return -1;
				}
				v[cnt++] = x;
				i++;
			}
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

// Joins base_dir and uri into a file path (both '/' and '\\' are separators); the result is malloc'd.
static char *
uri_to_path(const char *base_dir, const char *uri)
{
	if (uri[0] == '/' || uri[0] == '\\' || (uri[0] && uri[1] == ':')) {
		char *p = (char *)malloc(strlen(uri) + 1);
		if (!p) {
			return NULL;
		}
		strcpy(p, uri);
		decode_percent(p);
		return p;
	}
	size_t bl = strlen(base_dir);
	size_t ul = strlen(uri);
	char *p = (char *)malloc(bl + ul + 2);
	if (!p) {
		return NULL;
	}
	memcpy(p, base_dir, bl);
	if (bl > 0 && p[bl - 1] != '/' && p[bl - 1] != '\\') {
		p[bl++] = '/';
	}
	memcpy(p + bl, uri, ul + 1);
	decode_percent(p);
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

// The inverse transpose of the 3x3 part of m, into out[3][3].
static void
mat3_inverse_transpose(const Mat4 *m, double out[3][3])
{
	double a00 = m->m[0], a01 = m->m[1], a02 = m->m[2];
	double a10 = m->m[4], a11 = m->m[5], a12 = m->m[6];
	double a20 = m->m[8], a21 = m->m[9], a22 = m->m[10];
	double det = a00 * (a11 * a22 - a12 * a21) - a01 * (a10 * a22 - a12 * a20) + a02 * (a10 * a21 - a11 * a20);
	if (det == 0.0) {
		return;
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

// An accessor (glTF 2.0 specification, Accessors).
typedef struct {
	int bufferView;
	size_t offset;
	int componentType;
	int count;
	int components;
} Accessor;

// A node's state during the walk.
typedef struct {
	Mat4 world;
	int *children;
	int child_count;
	int visited;
} Node;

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
	}
	free(s->nodes);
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

// Loads buffer index from its JSON object; the data is independently allocated.
static int
load_buffer(GltfState *s, int index, const cJSON *buf)
{
	const cJSON *uri_item = cJSON_GetObjectItemCaseSensitive(buf, "uri");
	const char *uri = (uri_item && cJSON_IsString(uri_item)) ? uri_item->valuestring : NULL;
	const cJSON *len_item = cJSON_GetObjectItemCaseSensitive(buf, "byteLength");
	if (!len_item || !cJSON_IsNumber(len_item)) {
		return fail(s->path, "buffer %d: no byteLength", index);
	}
	size_t byteLength = (size_t)len_item->valuedouble;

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
			char *fpath = uri_to_path(s->base_dir, uri);
			if (!fpath) {
				return fail(s->path, "buffer %d: cannot resolve URI", index);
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
read_vector(GltfState *s, const Accessor *acc, int i, double *out)
{
	if (i < 0 || i >= acc->count) {
		return 1;
	}
	const BufferView *bv = &s->bufferViews[acc->bufferView];
	const Buffer *buf = &s->buffers[bv->buffer];
	size_t each = acc->componentType == GLTF_COMPONENT_UINT8 ? 1 : acc->componentType == GLTF_COMPONENT_UINT16 ? 2 : 4;
	size_t elem = each * (size_t)acc->components;
	size_t stride = bv->stride ? bv->stride : elem;
	size_t off = bv->offset + acc->offset + (size_t)i * stride;
	if (off + elem > buf->length) {
		return 1;
	}
	for (int c = 0; c < acc->components; c++) {
		const uint8_t *at = buf->data + off + (size_t)c * each;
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
		out[c] = (double)f;
	}
	return 0;
}

// Reads element i of a SCALAR index accessor (uint8/16/32) into *out; returns 0 or 1.
static int
read_index(GltfState *s, const Accessor *acc, int i, int *out)
{
	if (i < 0 || i >= acc->count) {
		return 1;
	}
	const BufferView *bv = &s->bufferViews[acc->bufferView];
	const Buffer *buf = &s->buffers[bv->buffer];
	size_t elem = 0;
	switch (acc->componentType) {
	case GLTF_COMPONENT_UINT8:
		elem = 1;
		break;
	case GLTF_COMPONENT_UINT16:
		elem = 2;
		break;
	case GLTF_COMPONENT_UINT32:
		elem = 4;
		break;
	default:
		return 1;
	}
	size_t stride = bv->stride ? bv->stride : elem;
	size_t off = bv->offset + acc->offset + (size_t)i * stride;
	if (off + elem > buf->length) {
		return 1;
	}
	uint32_t val = 0;
	for (size_t b = 0; b < elem; b++) {
		val |= (uint32_t)buf->data[off + b] << (8 * b);
	}
	*out = (int)val;
	return 0;
}

// Walks node_index depth first, appending triangles to s->out.
static int
walk_node(GltfState *s, int node_index, const Mat4 *parent_world, int depth)
{
	if (depth > 1024) {
		return fail(s->path, "node graph too deep (cycle)");
	}
	if (node_index < 0 || node_index >= s->node_count) {
		return fail(s->path, "invalid node index %d", node_index);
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
				int mesh_index = (int)mesh_item->valuedouble;
				const cJSON *meshes_arr = cJSON_GetObjectItemCaseSensitive(s->root, "meshes");
				if (!meshes_arr || !cJSON_IsArray(meshes_arr) ||
				    mesh_index < 0 || mesh_index >= cJSON_GetArraySize(meshes_arr)) {
					return fail(s->path, "node %d: invalid mesh index %d", node_index, mesh_index);
				}
				cJSON *mesh_json = cJSON_GetArrayItem(meshes_arr, mesh_index);
				const cJSON *prims = cJSON_GetObjectItemCaseSensitive(mesh_json, "primitives");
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
							int mode = (int)mode_item->valuedouble;
							if (mode != GLTF_MODE_TRIANGLES) {
								return fail(s->path, "primitive %d: mode %d: only triangles (4) are read", p, mode);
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
						int pos_acc_idx = (int)pos_item->valuedouble;
						if (pos_acc_idx < 0 || pos_acc_idx >= s->accessor_count) {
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
							norm_acc_idx = (int)norm_item->valuedouble;
							if (norm_acc_idx < 0 || norm_acc_idx >= s->accessor_count) {
								return fail(s->path, "primitive %d: invalid NORMAL accessor", p);
							}
							const Accessor *norm_acc = &s->accessors[norm_acc_idx];
							if (norm_acc->componentType != GLTF_COMPONENT_FLOAT || norm_acc->components != 3) {
								return fail(s->path, "primitive %d: NORMAL is a VEC3 of floats (5126)", p);
							}
						}

						// Indices: absent means 0,1,2,...
						const cJSON *idx_item = cJSON_GetObjectItemCaseSensitive(prim_json, "indices");
						int idx_acc_idx = -1;
						if (idx_item && cJSON_IsNumber(idx_item)) {
							idx_acc_idx = (int)idx_item->valuedouble;
							if (idx_acc_idx < 0 || idx_acc_idx >= s->accessor_count) {
								return fail(s->path, "primitive %d: invalid indices accessor", p);
							}
							const Accessor *idx_acc = &s->accessors[idx_acc_idx];
							if (idx_acc->components != 1) {
								return fail(s->path, "primitive %d: indices must be SCALAR", p);
							}
							if (idx_acc->componentType != GLTF_COMPONENT_UINT8 &&
							    idx_acc->componentType != GLTF_COMPONENT_UINT16 &&
							    idx_acc->componentType != GLTF_COMPONENT_UINT32) {
								return fail(s->path, "primitive %d: indices must be uint8, uint16 or uint32", p);
							}
						}

						// Triangle count.
						int tri_count;
						if (idx_acc_idx >= 0) {
							const Accessor *idx_acc = &s->accessors[idx_acc_idx];
							if (idx_acc->count % 3 != 0) {
								return fail(s->path, "primitive %d: index count %d is not a multiple of 3", p, idx_acc->count);
							}
							tri_count = idx_acc->count / 3;
						} else {
							if (pos_acc->count % 3 != 0) {
								return fail(s->path, "primitive %d: vertex count %d is not a multiple of 3", p, pos_acc->count);
							}
							tri_count = pos_acc->count / 3;
						}

						// Material.
						const cJSON *mat_item = cJSON_GetObjectItemCaseSensitive(prim_json, "material");
						int mat_index = -1;
						if (mat_item && cJSON_IsNumber(mat_item)) {
							mat_index = (int)mat_item->valuedouble;
							if (mat_index < 0 || mat_index >= s->material_count) {
								return fail(s->path, "primitive %d: invalid material index %d", p, mat_index);
							}
						}

						// The texture coordinates its material's picture takes.
						const Accessor *uv_acc = NULL;
						if (mat_index >= 0 && s->materials[mat_index].textured && !s->materials[mat_index].refused) {
							char coord[32];
							snprintf(coord, sizeof(coord), "TEXCOORD_%d", s->materials[mat_index].coord);
							const cJSON *uv_item = cJSON_GetObjectItemCaseSensitive(attrs, coord);
							int uv_index = uv_item && cJSON_IsNumber(uv_item) ? (int)uv_item->valuedouble : -1;
							if (uv_index < 0 || uv_index >= s->accessor_count) {
								return fail(s->path, "primitive %d: no %s, which its material's baseColorTexture takes", p, coord);
							}
							uv_acc = &s->accessors[uv_index];
							if (uv_acc->components != 2 || uv_acc->componentType == GLTF_COMPONENT_UINT32) {
								return fail(s->path, "primitive %d: %s is a VEC2 of floats, uint8 or uint16", p, coord);
							}
						}

						// The inverse transpose of the world's 3x3, for normals.
						double nmat[3][3] = {{0.0}};
						if (has_normal) {
							double a00 = world.m[0], a01 = world.m[1], a02 = world.m[2];
							double a10 = world.m[4], a11 = world.m[5], a12 = world.m[6];
							double a20 = world.m[8], a21 = world.m[9], a22 = world.m[10];
							double det = a00 * (a11 * a22 - a12 * a21) - a01 * (a10 * a22 - a12 * a20) + a02 * (a10 * a21 - a11 * a20);
							if (det == 0.0) {
								return fail(s->path, "primitive %d: world matrix 3x3 has zero determinant", p);
							}
							mat3_inverse_transpose(&world, nmat);
						}

						// Grow the triangle array.
						int needed = s->out->triangle_count + tri_count;
						int cap = s->out->triangle_count ? s->out->triangle_count : 0;
						while (cap < needed) {
							cap = cap ? cap * 2 : 64;
						}
						GltfTriangle *nt = realloc(s->out->triangles, (size_t)cap * sizeof(GltfTriangle));
						if (!nt) {
							return fail(s->path, "out of memory");
						}
						s->out->triangles = nt;

						// Each triangle.
						for (int t = 0; t < tri_count; t++) {
							GltfTriangle *tri = &s->out->triangles[s->out->triangle_count + t];
							tri->material = mat_index;
							for (int c = 0; c < 3; c++) {
								int idx;
								if (idx_acc_idx >= 0) {
									if (read_index(s, &s->accessors[idx_acc_idx], t * 3 + c, &idx) != 0) {
										return fail(s->path, "primitive %d: cannot read index", p);
									}
								} else {
									idx = t * 3 + c;
								}
								if (idx < 0 || idx >= pos_acc->count) {
									return fail(s->path, "primitive %d: index %d out of range", p, idx);
								}
								double pos[3] = {0.0, 0.0, 0.0};
								if (read_vector(s, pos_acc, idx, pos) != 0) {
									return fail(s->path, "primitive %d: cannot read position", p);
								}
								tri->corners[c].pos[0] = world.m[0] * pos[0] + world.m[4] * pos[1] + world.m[8] * pos[2] + world.m[12];
								tri->corners[c].pos[1] = world.m[1] * pos[0] + world.m[5] * pos[1] + world.m[9] * pos[2] + world.m[13];
								tri->corners[c].pos[2] = world.m[2] * pos[0] + world.m[6] * pos[1] + world.m[10] * pos[2] + world.m[14];

								tri->corners[c].uv[0] = 0.0;
								tri->corners[c].uv[1] = 0.0;
								if (uv_acc && read_vector(s, uv_acc, idx, tri->corners[c].uv) != 0) {
									return fail(s->path, "primitive %d: cannot read texture coordinate", p);
								}

								if (has_normal) {
									double nrm[3] = {0.0, 0.0, 0.0};
									if (read_vector(s, &s->accessors[norm_acc_idx], idx, nrm) != 0) {
										return fail(s->path, "primitive %d: cannot read normal", p);
									}
									tri->corners[c].normal[0] = nmat[0][0] * nrm[0] + nmat[1][0] * nrm[1] + nmat[2][0] * nrm[2];
									tri->corners[c].normal[1] = nmat[0][1] * nrm[0] + nmat[1][1] * nrm[1] + nmat[2][1] * nrm[2];
									tri->corners[c].normal[2] = nmat[0][2] * nrm[0] + nmat[1][2] * nrm[1] + nmat[2][2] * nrm[2];
								} else {
									tri->corners[c].normal[0] = 0.0;
									tri->corners[c].normal[1] = 0.0;
									tri->corners[c].normal[2] = 0.0;
								}
							}
						}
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
	const cJSON *i = cJSON_GetObjectItemCaseSensitive(object, name);
	if (!cJSON_IsArray(items) || !cJSON_IsNumber(i)) {
		return NULL;
	}
	*index = (int)i->valuedouble;
	return *index >= 0 && *index < cJSON_GetArraySize(items) ? cJSON_GetArrayItem(items, *index) : NULL;
}

// A material's baseColorTexture (glTF 2.0 specification, Materials, Textures and Images): its picture, a file beside the
// model, a data URI or a bufferView's bytes, and the texture coordinates it takes; or why it isn't taken, which the
// caller says only when it wants the picture.
static void
material_texture(const GltfState *s, GltfMaterial *material, const cJSON *info)
{
	material->textured = 1;
	const cJSON *coord = cJSON_GetObjectItemCaseSensitive(info, "texCoord");
	material->coord = cJSON_IsNumber(coord) ? (int)coord->valuedouble : 0;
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
			material->picture = uri_to_path(s->base_dir, text);
			material->refused = material->picture ? NULL : "out of memory";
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
	const cJSON *view_item = cJSON_GetObjectItemCaseSensitive(image, "bufferView");
	int view = cJSON_IsNumber(view_item) ? (int)view_item->valuedouble : -1;
	if (view < 0 || view >= s->bufferView_count || s->bufferViews[view].length == 0) {
		return;
	}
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

int
gltf_read(const char *path, Gltf *out)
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
		while (off + 8 <= file_size) {
			uint32_t chunk_len = u32le(file_data + off);
			uint32_t chunk_type = u32le(file_data + off + 4);
			off += 8;
			if (off + chunk_len > file_size) {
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
			} else if (chunk_type == GLTF_CHUNK_BIN) {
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
			cJSON *bv = cJSON_GetArrayItem(bvs_arr, i);
			const cJSON *buf_i = cJSON_GetObjectItemCaseSensitive(bv, "buffer");
			const cJSON *off_i = cJSON_GetObjectItemCaseSensitive(bv, "byteOffset");
			const cJSON *len_i = cJSON_GetObjectItemCaseSensitive(bv, "byteLength");
			const cJSON *str_i = cJSON_GetObjectItemCaseSensitive(bv, "byteStride");
			if (!buf_i || !cJSON_IsNumber(buf_i) || !len_i || !cJSON_IsNumber(len_i)) {
				gltf_state_free(&s);
				for (int d = 0; d < out->dep_count; d++) {
					free(out->deps[d]);
				}
				free(out->deps);
				out->deps = NULL;
				out->dep_count = 0;
				free(file_data);
				return fail(path, "bufferView %d: missing buffer or byteLength", i);
			}
			int b = (int)buf_i->valuedouble;
			size_t o = off_i ? (size_t)off_i->valuedouble : 0;
			size_t l = (size_t)len_i->valuedouble;
			size_t st = str_i ? (size_t)str_i->valuedouble : 0;
			if (b < 0 || b >= s.buffer_count) {
				gltf_state_free(&s);
				for (int d = 0; d < out->dep_count; d++) {
					free(out->deps[d]);
				}
				free(out->deps);
				out->deps = NULL;
				out->dep_count = 0;
				free(file_data);
				return fail(path, "bufferView %d: invalid buffer index %d", i, b);
			}
			if (o + l > s.buffers[b].length) {
				gltf_state_free(&s);
				for (int d = 0; d < out->dep_count; d++) {
					free(out->deps[d]);
				}
				free(out->deps);
				out->deps = NULL;
				out->dep_count = 0;
				free(file_data);
				return fail(path, "bufferView %d: offset+length exceeds buffer", i);
			}
			s.bufferViews[i].buffer = b;
			s.bufferViews[i].offset = o;
			s.bufferViews[i].length = l;
			s.bufferViews[i].stride = st;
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
			cJSON *acc = cJSON_GetArrayItem(accs_arr, i);
			const cJSON *bv_i = cJSON_GetObjectItemCaseSensitive(acc, "bufferView");
			const cJSON *off_i = cJSON_GetObjectItemCaseSensitive(acc, "byteOffset");
			const cJSON *ct_i = cJSON_GetObjectItemCaseSensitive(acc, "componentType");
			const cJSON *cnt_i = cJSON_GetObjectItemCaseSensitive(acc, "count");
			const cJSON *ty_i = cJSON_GetObjectItemCaseSensitive(acc, "type");
			const cJSON *sp_i = cJSON_GetObjectItemCaseSensitive(acc, "sparse");
			if (sp_i) {
				gltf_state_free(&s);
				for (int d = 0; d < out->dep_count; d++) {
					free(out->deps[d]);
				}
				free(out->deps);
				out->deps = NULL;
				out->dep_count = 0;
				free(file_data);
				return fail(path, "accessor %d: sparse is not supported", i);
			}
			if (!bv_i || !cJSON_IsNumber(bv_i)) {
				gltf_state_free(&s);
				for (int d = 0; d < out->dep_count; d++) {
					free(out->deps[d]);
				}
				free(out->deps);
				out->deps = NULL;
				out->dep_count = 0;
				free(file_data);
				return fail(path, "accessor %d: no bufferView", i);
			}
			if (!ct_i || !cJSON_IsNumber(ct_i) || !cnt_i || !cJSON_IsNumber(cnt_i) || !ty_i || !cJSON_IsString(ty_i)) {
				gltf_state_free(&s);
				for (int d = 0; d < out->dep_count; d++) {
					free(out->deps[d]);
				}
				free(out->deps);
				out->deps = NULL;
				out->dep_count = 0;
				free(file_data);
				return fail(path, "accessor %d: missing required fields", i);
			}
			int bv = (int)bv_i->valuedouble;
			size_t o = off_i ? (size_t)off_i->valuedouble : 0;
			int ct = (int)ct_i->valuedouble;
			int cnt = (int)cnt_i->valuedouble;
			const char *ty = ty_i->valuestring;
			int comps = 0;
			if (strcmp(ty, "SCALAR") == 0) {
				comps = 1;
			} else if (strcmp(ty, "VEC2") == 0) {
				comps = 2;
			} else if (strcmp(ty, "VEC3") == 0) {
				comps = 3;
			} else if (strcmp(ty, "VEC4") == 0) {
				comps = 4;
			} else {
				// The type is cJSON's string: the message goes out before the tree is freed.
				fail(path, "accessor %d: type %s not supported", i, ty);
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
			if (bv < 0 || bv >= s.bufferView_count) {
				gltf_state_free(&s);
				for (int d = 0; d < out->dep_count; d++) {
					free(out->deps[d]);
				}
				free(out->deps);
				out->deps = NULL;
				out->dep_count = 0;
				free(file_data);
				return fail(path, "accessor %d: invalid bufferView index", i);
			}
			size_t elem = 0;
			switch (ct) {
			case GLTF_COMPONENT_FLOAT:
			case GLTF_COMPONENT_UINT32:
				elem = 4;
				break;
			case GLTF_COMPONENT_UINT16:
				elem = 2;
				break;
			case GLTF_COMPONENT_UINT8:
				elem = 1;
				break;
			default:
				gltf_state_free(&s);
				for (int d = 0; d < out->dep_count; d++) {
					free(out->deps[d]);
				}
				free(out->deps);
				out->deps = NULL;
				out->dep_count = 0;
				free(file_data);
				return fail(path, "accessor %d: componentType %d not supported", i, ct);
			}
			size_t stride = s.bufferViews[bv].stride ? s.bufferViews[bv].stride : elem * (size_t)comps;
			if (cnt > 0 && o + stride * (size_t)(cnt - 1) + elem * (size_t)comps > s.bufferViews[bv].length) {
				gltf_state_free(&s);
				for (int d = 0; d < out->dep_count; d++) {
					free(out->deps[d]);
				}
				free(out->deps);
				out->deps = NULL;
				out->dep_count = 0;
				free(file_data);
				return fail(path, "accessor %d: exceeds bufferView", i);
			}
			s.accessors[i].bufferView = bv;
			s.accessors[i].offset = o;
			s.accessors[i].componentType = ct;
			s.accessors[i].count = cnt;
			s.accessors[i].components = comps;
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
					s.nodes[i].children[j] = (int)cJSON_GetArrayItem(ch, j)->valuedouble;
				}
				s.nodes[i].child_count = nc;
			}
		}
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
	int scene_idx = (scene_i && cJSON_IsNumber(scene_i)) ? (int)scene_i->valuedouble : 0;
	const cJSON *scenes_arr = cJSON_GetObjectItemCaseSensitive(s.root, "scenes");
	if (!scenes_arr || !cJSON_IsArray(scenes_arr) || scene_idx < 0 || scene_idx >= cJSON_GetArraySize(scenes_arr)) {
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
		int ni = (int)cJSON_GetArrayItem(scene_nodes, i)->valuedouble;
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
}
