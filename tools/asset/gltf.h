/**
 *    Name:         gltf.h
 *    Description:  satasset's glTF 2.0 reader (#141): a .gltf with its buffers, or a .glb, into the
 *                  triangles of its default scene, each corner's position and normal in the scene's space
 *                  and each triangle's material, for model.c to make libmic3d's mesh from (gltf.c).
 *    Version:      0.3.0
 *    Created:      29-11-2026
 *    Modified:     24-12-2026 (0.3.0: COLOR_0, #957)
 *                  24-12-2026 (0.2.0: baseColorTexture, #699)
 *    Author:       Sebastian Toyos
 */

#ifndef SATASSET_GLTF_H
#define SATASSET_GLTF_H

#include <stddef.h>

// A corner of a triangle: its POSITION and its NORMAL (zeros when the model has no normals) turned by the
// node's world matrix, the normal by the inverse transpose of its 3x3 part and not normalized; and the TEXCOORD its
// material's baseColorTexture names (zeros when it has none), v down from the picture's top row; and its COLOR_0's
// red, green and blue, 0 to 1 (ones when the primitive has none), which multiply its material's colour.
typedef struct {
	double pos[3];
	double normal[3];
	double uv[2];
	double color[3];
} GltfCorner;

// A triangle in the order of its indices (glTF's front faces go counter-clockwise, as OBJ's), and its
// material, -1 for none.
typedef struct {
	GltfCorner corners[3];
	int material;
} GltfTriangle;

// A material: its name ("" when it has none), pbrMetallicRoughness.baseColorFactor's red, green and blue
// (1, 1, 1 when not given, as the specification's default), and whether it has a baseColorTexture (#699): then either why
// the VDP1 can't take it, refused, or its picture, image image of the model: a file, or size bytes of its buffers.
typedef struct {
	char *name;
	double rgb[3];
	int textured;
	const char *refused;
	int image;
	char *picture;
	unsigned char *data;
	size_t size;
	int coord;             // the TEXCOORD_ it takes
} GltfMaterial;

typedef struct {
	GltfTriangle *triangles;
	int triangle_count;
	GltfMaterial *materials;
	int material_count;
	// 1 when every primitive has NORMAL, 0 when none does (a model with some is refused).
	int normals;
	// The files read: the .gltf or .glb first, then every external buffer, in the order of "buffers".
	char **deps;
	int dep_count;
} Gltf;

// Reads path (.gltf or .glb, told apart by the first four bytes, "glTF" a .glb) into out. Returns 0, or 1
// after a message on stderr that names the file and what is wrong with it ("satasset: <path>: ...").
int gltf_read(const char *path, Gltf *out);

// Frees what gltf_read allocated, also after a failure.
void gltf_free(Gltf *g);

#endif
