/**
 *    Name:         gltf.h
 *    Description:  satasset's glTF 2.0 reader (#141): a .gltf with its buffers, or a .glb, into the
 *                  triangles of its default scene, each corner's position and normal in the scene's space
 *                  and each triangle's material, for model.c to make libmic3d's mesh from (gltf.c). COLLADA's reader
 *                  (dae.h) gives the same.
 *    Version:      0.5.0
 *    Created:      29-11-2026
 *    Modified:     29-12-2026 (0.5.0: what a mesh of bones needs of a skin, #1173)
 *                  27-12-2026 (0.4.1: a skin's joints, #1084)
 *                  26-12-2026 (0.4.0: an animation's poses, morph targets, and each corner's vertex, #1047)
 *                  24-12-2026 (0.3.0: COLOR_0, #957)
 *                  24-12-2026 (0.2.0: baseColorTexture, #699)
 *    Author:       Sebastian Toyos
 */

#ifndef SATASSET_GLTF_H
#define SATASSET_GLTF_H

#include <stddef.h>

// A corner of a triangle: its POSITION and its NORMAL (zeros when the model has no normals) turned by the
// node's world matrix, or, of a node with a skin, by its joints' (#1084), the normal by the inverse transpose of its 3x3 part and not normalized; and the TEXCOORD its
// material's baseColorTexture names (zeros when it has none), v down from the picture's top row; and its COLOR_0's
// red, green and blue, 0 to 1 (ones when the primitive has none), which multiply its material's colour.
typedef struct {
	double pos[3];
	double normal[3];
	double uv[2];
	double color[3];
	int vertex;            // its vertex among the file's, those of the primitives before it counted
	// Of a node with a skin (#1173): the joint of the skin that weighs most on it, -1 with none; the part of its weight that is
	// on others; and its position as the mesh has it, its morph targets added: in no joint's place.
	int joint;
	double lost;
	double bound[3];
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
	int two_sided;         // doubleSided
} GltfMaterial;

typedef struct {
	GltfTriangle *triangles;
	int triangle_count;
	GltfMaterial *materials;
	int material_count;
	// 1 when every primitive has NORMAL, 0 when none does (a model with some is refused).
	int normals;
	// The vertices the primitives have, whether a triangle uses them or not.
	int vertex_count;
	// The skin of the nodes that have one (#1173): each joint's matrix in the scene, as it stands or at the pose, and its
	// inverseBindMatrix, the identity with none, both 4x4 by columns; and its node's name. skins is how many different ones the
	// scene's meshes have: the joints are the first's. meshes_unskinned is how many nodes have a mesh and no skin.
	int joint_count;
	double (*joints)[16];
	double (*inverse_binds)[16];
	char **joint_names;
	int skins;
	int meshes_unskinned;
	// The animations' names, "" for one with none, in the file's order.
	char **animations;
	int animation_count;
	// The files read: the .gltf or .glb first, then every external buffer, in the order of "buffers".
	char **deps;
	int dep_count;
} Gltf;

// A moment of an animation (#1047): frame of frames, the first at the animation's first key and the last at its last one,
// evenly apart; or, with keyed set, at its keys' times, a frame a different one, which gltf_read counts into frames.
typedef struct {
	const char *animation;    // its name in the file
	int frame;
	int frames;
	int keyed;
	double seconds;           // from its first key to its last: gltf_read writes it
} GltfPose;

// Reads path (.gltf or .glb, told apart by the first four bytes, "glTF" a .glb) into out. Returns 0, or 1
// after a message on stderr that names the file and what is wrong with it ("satasset: <path>: ..."). pose is the moment of
// one of its animations the scene is read at; NULL reads it as it stands, its morph targets at the weights the file gives.
int gltf_read(const char *path, GltfPose *pose, Gltf *out);

// The path of a file a URI names, relative to the folder base_dir, its %XX resolved, in memory the caller frees; NULL with
// why, to go before the URI, with no memory and for a network share's or a device's path.
char *gltf_uri_path(const char *base_dir, const char *uri, const char **why);

// The time of pose's frame among the keys' times of an animation, total of them, one at least, which it sorts and may write
// over: and pose's seconds, and, when each different key is a frame, its frames. COLLADA's reader takes it too (#1088).
void gltf_pose_time(double *times, int total, GltfPose *pose, double *time);

// Of a vertex's count influences, the joint that weighs most, the first of two that weigh the same, into most, which is
// left as it is when none weighs anything, and the part of the weight that is on others into lost: a joint in two places
// weighs the sum of both (#1173). joints and weights are written over.
void gltf_weights_most(int *joints, double *weights, int count, int *most, double *lost);

// Frees what gltf_read allocated, also after a failure.
void gltf_free(Gltf *g);

#endif
