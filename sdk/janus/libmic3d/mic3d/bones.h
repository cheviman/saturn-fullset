/**
 *    Name:         bones.h
 *    Description:  A model of bones turned as it is drawn, lit in shades of its palettes, as VDP1 commands in the
 *                  program's memory (#1162): alone, in a row by depth or linked by it, on either SH-2; or many of them
 *                  with loose commands in one order of depth, a scene that both SH-2s make. A loose quad or sprite placed
 *                  by the models' camera and arithmetic, and points projected once for the quads that share them (#1190)
 *    Version:      0.3.1
 *    Created:      29-12-2026
 *    Modified:     31-12-2026
 *    Author:       Sebastian Toyos
 *
 *    A third way to draw, beside render_mesh_xform and model_draw. A model animated by its points keeps every point of
 *    every frame (mesh_frames_t, #1047); one of bones keeps its points once, each on one bone, and twelve numbers of 16
 *    bits a bone and frame: some 300 points in 20 bones are 480 bytes a frame against 1,800, or 900 by its numbers
 *    of one byte.
 *
 *    What it takes of libmic3d and what it can't:
 *    - It reads no state of libmic3d's and needs no mic3d_init. Its commands reach libmic3d's list by
 *      render_cmdts_insert (#1145), a model a run at one depth, or go to VDP1 VRAM by the program's own put.
 *    - A lit face's colour is a palette code: the VDP1's Gouraud and libmic3d's lights add to RGB, and would change such
 *      a code's bits (ST-013-R3, 6.3). So shade_rules.h's colours aren't used here.
 *    - render_meshes_xform (#1125) deals whole meshes between the CPUs and has the master copy the slave's commands into
 *      libmic3d's pool, and render_meshes_post (#1140) gives them all to the slave: both sort into libmic3d's lists. A
 *      scene's commands stay where each CPU wrote them, once, and the VDP1's links are their order.
 *    - render_two_lists_set (#1142) turns libmic3d's own list. A scene's program has its own places, and changes them.
 *
 *    The axes are the screen's everywhere: x right, y down, z away from the viewer. A place is in 24.8 fixed point, in
 *    units that are a dot at the camera's focal distance; a turn is 2.14, by rows, for column vectors.
 *
 *    Costs, on chevoz (//? a console's aren't measured), of sdk/tests/mic3d_bones's figure: 19 bones, 494 points and 456
 *    faces, 265 of them drawn. In SH-2 cycles, from the call to the linked commands in work RAM:
 *    - alone, 206,400 in a row, 453 a face of the mesh, and 198,300 linked, 435 a face;
 *    - a scene of three of them and a ground, 1,432 faces and 639 commands: 579,600 with one CPU, 405 a face, and 380,500
 *      with both.
 *
 *    A loose quad or sprite: //? its SH-2 cycles aren't measured, on chevoz or a console. A corner is a place from the eye
 *    (bones_camera_place_get's products for a quad's, three rows of MAC.L for a sprite's), one division of the DIVU for
 *    each that isn't as far as the one before (39 cycles, SH7604 hardware manual 10.3, p.292), and two products.
 *
 *    A point of bones_points_project: //? its SH-2 cycles aren't measured either. It is a model's point, three rows of
 *    MAC.L and a division, with two more longwords written. A quad of such points has no product of the camera's and no
 *    division.
 */

/**
 * @file
 * @brief A model of bones turned as it is drawn, lit in shades of its palettes, as VDP1 commands in the program's memory
 * (#1162): alone, in a row by depth or linked by it, on either SH-2; or many of them with loose commands in one order of
 * depth, a scene that both SH-2s make.
 */

#ifndef _MIC3D_BONES_H_
#define _MIC3D_BONES_H_

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <sys/cdefs.h>

#include <vdp1/cmdt.h>

__BEGIN_DECLS

/// 1.0 in a turn's 2.14.
#define BONES_TURN_ONE			0x4000
/// 1.0 of a pose's scale and of its ratio, and a whole frame of bones_pose_frame_set.
#define BONES_ONE			0x1000
/// The shades of a palette code: 0 to 15.
#define BONES_SHADES			16
/// The shades that each palette of a texture is for.
#define BONES_TEXTURE_SHADES		2
/// The 16-bit words of a bone in a frame: three rows of three numbers of a turn and one of its place.
#define BONES_BONE_WORDS		12
/// How many times smaller, as a shift, the bones of a mesh drawn with a pose's wide are kept.
#define BONES_WIDE_SHIFT		4
/// The furthest a corner goes from the camera's centre, in dots, on each axis: a point past it is taken there, which the
/// VDP1's 11 bits and the products of a face's side hold. So a camera's centre can be 163 dots from the screen's origin.
#define BONES_DOTS_MAX			860
/// The faces that one build can have, whose numbers are 16 bits with a sign.
#define BONES_FACES_MAX			INT16_MAX
/// The shapes that bones_parts_t knows of a mesh.
#define BONES_PARTS			8
/// Every shape of a mesh, for a pose's shapes.
#define BONES_SHAPES_ALL		0xFFFFFFFFUL

/// A face's flag: both its sides are seen.
#define BONES_FACE_TWO_SIDED		0x0001
/// A face's flags: how many dots nearer it is taken to be, 0 to 127, to be over what it hides. It counts alone and in a
/// scene: it comes off the distance that its depth is made of, its corners' mean or a ground's furthest, and takes it no
/// nearer than the first step of depth.
#define BONES_FACE_NEARER(dots)		(((dots) & 0x7F) << 1)
/// A face's flags: the shape it is of, 0 to 31. A pose draws the shapes that its bits say.
#define BONES_FACE_SHAPE(shape)		((shape) << 8)

/// A turn, 2.14 fixed point, by rows: what multiplies a column vector.
typedef struct bones_turn {
	/** The rows, each of three columns. */
	int16_t m[3][3];
} bones_turn_t;

/// What has no turn.
#define BONES_TURN_IDENTITY		{ { { BONES_TURN_ONE, 0, 0 }, { 0, BONES_TURN_ONE, 0 }, { 0, 0, BONES_TURN_ONE } } }

/// A camera: the eye, where it looks and how much it sees.
typedef struct bones_camera {
	/** The world's axes to the eye's. Its rows may be longer or shorter than 1.0, for a picture wider than it is high. */
	bones_turn_t turn;
	/** The eye's place, 24.8. */
	int32_t x;
	/** Its y. */
	int32_t y;
	/** Its z. */
	int32_t z;
	/** The dot of the screen it looks at. */
	int16_t centre_x;
	/** Its y. */
	int16_t centre_y;
	/** How far from the eye a unit is a dot; less than 16,384. */
	int16_t focal;
	/** What is nearer than this isn't drawn, or is cut in a scene: at least a sixteenth of focal. */
	int16_t near;
	/// How far from the centre a face is still seen, in dots, to each side: 160 for a screen of 320 looked at in its middle.
	/// A scene leaves out a face wholly past it; at most BONES_DOTS_MAX. A model alone doesn't read it; a loose quad or
	/// sprite does.
	int16_t half_width;
	/** The same up and down. */
	int16_t half_height;
} bones_camera_t;

/// An animation: its frames, one kept in every step.
typedef struct bones_anim {
	/** The first of its frames among the mesh's, in frames kept. */
	uint16_t first;
	/** How many frames it lasts. */
	uint16_t frames;
	/** Frame n is the kept one first + n / step, or a blend of it and the next; at least 1. */
	uint16_t step;
	/** Not read. */
	uint16_t reserved;
} bones_anim_t;

/// A face's character, in the 16 colours of a palette. A mesh's textures are aligned to 4 bytes: a scene reads each with
/// one long word, and the SH-2 stops with an address error on a long at any other address.
/// An array of this type is aligned by itself; textures that are inside a file or a block of bytes must be put at one.
typedef struct __aligned(4) bones_texture {
	/** Where it is after the pose's first one, in CMDSRCA's units of 8 bytes. */
	uint16_t place;
	/** Its CMDSIZE. */
	uint16_t size;
} bones_texture_t;

/// A face: four corners, or three with the last one again.
typedef struct bones_face {
	/// Its corners' points, A to D, counterclockwise on the screen for the side that is seen. A character's first row goes
	/// from A to B and its last one from D to C (ST-013-R3, 7.6, p.124), so its left is the right of what is seen.
	uint16_t points[4];
	/// Without a texture, its colour's number: each has the shades from the pose's darkest to 15, one after another. With
	/// one, the number of its darkest palette.
	uint16_t color;
	/** The bone whose turn its normal takes. */
	uint16_t bone;
	/** BONES_FACE_TWO_SIDED, BONES_FACE_NEARER() and BONES_FACE_SHAPE(). */
	uint16_t flags;
	/** Its texture among the mesh's, from 1 on; 0 for a polygon of one colour. */
	uint16_t texture;
} bones_face_t;

/// A mesh of bones: what doesn't change from a frame to another, and its frames. `satasset bones` writes one from a glTF with
/// a skin (#1173), or the program makes it.
typedef struct bones_mesh {
	/// The points' x, y and z in 8.8 fixed point, each in its bone's axes: all of the first bone's, then the second's.
	const int16_t *points;
	/** How many points each bone has. */
	const uint8_t *spans;
	/** The faces. A shape's go together in a scene's mesh. */
	const bones_face_t *faces;
	/** Four numbers a face: its normal's x, y and z, 7FH a length of one, and one that isn't read. */
	const int8_t *normals;
	/// BONES_BONE_WORDS a bone, and a frame's bones after another's: rows of a turn, 2.14, and a place in 8.8, that take
	/// a point to the model's axes. NULL for bones the program turns (bones_scene_turned_add).
	const int16_t *bones;
	/** The animations, for bones_pose_frame_set. */
	const bones_anim_t *anims;
	/** The colours, for the program: nothing here reads them. */
	const uint16_t *palette;
	/** The faces' textures. */
	const bones_texture_t *textures;
	/** How many points there are. */
	uint32_t points_count;
	/** How many faces. */
	uint32_t faces_count;
	/** How many bones. */
	uint32_t bones_count;
	/** How many animations. */
	uint32_t anims_count;
} bones_mesh_t;

/// The part of a mesh that some of its shapes have. With no faces, it is all of it.
typedef struct bones_part {
	/** The first face. */
	uint16_t face;
	/** How many faces from it on. */
	uint16_t faces;
	/** The first point. */
	uint16_t point;
	/** How many points from it on; 0 is all, as in a mesh of more than one bone. */
	uint16_t points;
} bones_part_t;

/// Where each of a mesh's shapes is, for bones_part_get.
typedef struct bones_parts {
	struct {
		/** Its first face. */
		uint16_t face;
		/** The one after its last. */
		uint16_t face_end;
		/** Its first point. */
		uint16_t point;
		/** The one after its last. */
		uint16_t point_end;
	} shapes[BONES_PARTS]; /**< By the shape's number. */
	/** The mesh has no more shapes than BONES_PARTS. */
	bool known;
} bones_parts_t;

/// How a mesh is drawn: where, in which frame, and with which palettes.
typedef struct bones_pose {
	/** The mesh. */
	const bones_mesh_t *mesh;
	/// Four numbers: a face's shade is (light[0] + (light[1] n.x + light[2] n.y + light[3] n.z) / 128) / 256, n its normal
	/// as the eye sees it, on the side it shows, rounded down and kept from darkest to 15. So light[0] is the middle shade,
	/// 8.8, and the other three the light in the eye's axes, as long as the shades it adds.
	const int16_t *light;
	/** Its place, 24.8. */
	int32_t x;
	/** Its y. */
	int32_t y;
	/** Its z. */
	int32_t z;
	/** Its turn. */
	bones_turn_t turn;
	/** Its size on each of its axes, BONES_ONE its own; at most 8 times. */
	int32_t scale[3];
	/** The frame of its bones, among those the mesh keeps. */
	uint32_t frame;
	/** The frame it is blended from. */
	uint32_t from;
	/** How much of frame there is, BONES_ONE all: from there on, from isn't read. */
	int32_t ratio;
	/** A bit for each shape that is drawn, BONES_SHAPES_ALL for all. */
	uint32_t shapes;
	/** The part those shapes are in (bones_part_get), or 0: only bones_model_build reads it. */
	bones_part_t part;
	/** The light comes from the other side in x: light[1] is negated. */
	bool mirror_light;
	/** What a dot of the first colour is in its darkest shade: CMDCOLR of a face with no texture. */
	uint16_t code;
	/** CMDCOLR of the first texture palette. The next ones are 16 codes on, one for each BONES_TEXTURE_SHADES shades. */
	uint16_t bank;
	/** The least shade; its colours and palettes begin with it. Even. */
	uint8_t darkest;
	/** Where its textures begin: CMDSRCA. */
	uint16_t character;
	/** Bits added to every command's CMDPMOD: 0, or the mesh's or half transparency's. */
	uint16_t mode;
	/** Alone, faces are told apart by 1 << depth_shift dots of depth, in 128 steps around the first bone's place. */
	uint8_t depth_shift;
	/** Alone, how far something else is, in dots from the eye: see bones_model_build's behind. */
	int32_t split;
	/// Its bones' turns are kept 1 << BONES_WIDE_SHIFT times smaller, and their places, for a model that needs the range. The
	/// light's three numbers count as many times less.
	bool wide;
	/** Its scale turns it inside out, so the sides that are seen are the others. Alone only. */
	bool mirrored;
} bones_pose_t;

/// A bone as the eye sees it, for a program that turns its own (bones_scene_bones_get).
typedef struct bones_bone {
	/// The rows that give a point's z, x and y, in that order: each times the point's four bits up has its sum's high word
	/// in 1/16 of a dot (mac_row_high).
	int32_t turn[3][3];
	/** Its x, y and z from the eye, in 1/16 of a dot. */
	int32_t place[3];
	/** The light in the bone's axes, 8.8: all 0 for a bone with none. */
	int16_t light[3];
} bones_bone_t;

/// Memory of the program's, on a longword's address.
typedef struct bones_room {
	/** Where it is. */
	void *memory;
	/** Its bytes. */
	uint32_t size;
} bones_room_t;

/// The bytes of the room a model of that many bones and points is linked in (bones_model_linked_build).
#define BONES_LINKED_ROOM_SIZE(bones, points)							\
	(16 + ((bones) * sizeof(bones_bone_t)) + ((points) * 8) + (2 * 128 * sizeof(int16_t)))
/// The bytes of the room a model of that many bones, points and faces is put in a row in (bones_model_build).
#define BONES_ROOM_SIZE(bones, points, faces)							\
	(BONES_LINKED_ROOM_SIZE(bones, points) + ((faces) * 2 * sizeof(int16_t)))

/// A loose sprite's rectangle: how far its sides are from its place, along its own x and y, in 24.8 as a place is. A size
/// of the program's is in these numbers already; with left past right, or top past bottom, the picture is mirrored.
typedef struct bones_box {
	/** Where its x begins, the side of CMDXA. */
	int32_t left;
	/** Where its y begins, the side of CMDYA. */
	int32_t top;
	/** Where its x ends. */
	int32_t right;
	/** Where its y ends. */
	int32_t bottom;
} bones_box_t;

/// A point turned and projected once, for the quads that share it (bones_points_project, bones_point_project).
typedef struct bones_point {
	/** From the eye, to the right, in 1/16 of a dot. */
	int32_t x;
	/** Down. */
	int32_t y;
	/** Away. */
	int32_t z;
	/// On the screen from the camera's centre, to the right, in 1/16 of a dot, taken to BONES_DOTS_MAX dots as a model's
	/// point. It and down hold nothing for a point before the near side.
	int16_t across;
	/** And down. */
	int16_t down;
} bones_point_t;

/// bones_scene_points_quad_add's option: left out if (C - A) x (D - B), x by y less y by x of the corners on the screen,
/// is over 0, which is A, B, C and D going clockwise.
#define BONES_QUAD_CULL_CLOCKWISE		0x0001
/// Left out if that is under 0: counterclockwise, as the side of a model's face that is seen goes.
#define BONES_QUAD_CULL_COUNTERCLOCKWISE	0x0002
/// Its depth is its furthest corner's, and not the mean of the four.
#define BONES_QUAD_FURTHEST			0x0004

/// A model's commands in no order, for the VDP1 to go by their links.
typedef struct bones_list {
	/** How many there are; 0 for a model with nothing seen. */
	uint32_t count;
	/** The first to be drawn. */
	uint32_t first;
	/** The last one, whose link is the program's to put. */
	uint32_t last;
} bones_list_t;

/**
 * A turn after another.
 *
 * @param result a after b: what turns by b and then by a. It may be either of them.
 * @param a The second turn.
 * @param b The first one.
 *
 * ### Example
 * @code{.c}
 * #include <mic3d/bones.h>
 * extern const bones_turn_t tilt, heading; // the program's own
 * bones_turn_t turn;
 * bones_turn_multiply(&turn, &tilt, &heading);
 * @endcode
 */
extern void bones_turn_multiply(bones_turn_t *result, const bones_turn_t *a, const bones_turn_t *b);

/**
 * A place as a camera's eye sees it.
 *
 * @param place Its x, y and z from the eye, in 1/16 of a dot.
 * @param camera The camera.
 * @param x The place, 24.8.
 * @param y Its y.
 * @param z Its z.
 *
 * ### Example
 * @code{.c}
 * #include <mic3d/bones.h>
 * extern const bones_camera_t camera; // the program's own
 * int32_t place[3];
 * bones_camera_place_get(place, &camera, 40 << 8, 0, 300 << 8);
 * const int32_t far = place[2] / 16; // in dots
 * @endcode
 */
extern void bones_camera_place_get(int32_t place[3], const bones_camera_t *camera, int32_t x, int32_t y, int32_t z);

/**
 * The pose's bones: a frame of one of its mesh's animations, blended between the two kept ones it is between. A blend's
 * rows aren't made unit again, so a limb halfway through a wide swing is a little shorter. Past the last kept frame there
 * is no blend: a loop goes back to its start without one.
 *
 * @param pose The pose, with its mesh; its frame, from and ratio are set.
 * @param anim The animation, under the mesh's anims_count.
 * @param frame The frame, 20.12: 0 to under the animation's frames.
 *
 * ### Example
 * @code{.c}
 * #include <mic3d/bones.h>
 * extern bones_pose_t runner; // the program's own
 * bones_pose_frame_set(&runner, 2, (5 * BONES_ONE) + (BONES_ONE / 2)); // frame 5 and a half of the third animation
 * @endcode
 */
extern void bones_pose_frame_set(bones_pose_t *pose, uint32_t anim, int32_t frame);

/**
 * Finds where the faces and the points of each of a mesh's shapes are, once, for bones_part_get.
 *
 * @param parts Where they are.
 * @param mesh The mesh.
 *
 * ### Example
 * @code{.c}
 * #include <mic3d/bones.h>
 * extern const bones_mesh_t door; // the program's own, of several shapes
 * static bones_parts_t door_parts;
 * bones_parts_set(&door_parts, &door);
 * @endcode
 */
extern void bones_parts_set(bones_parts_t *parts, const bones_mesh_t *mesh);

/**
 * The part of a mesh that has all of some shapes, for a pose's part: bones_model_build then goes through its faces, and
 * in a mesh of one bone through its points, and not through all of them.
 *
 * @param parts bones_parts_set's.
 * @param mesh The same mesh.
 * @param shapes A bit for each shape, the pose's shapes.
 * @return The part: all of the mesh when its shapes are more than BONES_PARTS or none of them has a face.
 *
 * ### Example
 * @code{.c}
 * #include <mic3d/bones.h>
 * extern const bones_mesh_t door; // the program's own
 * extern const bones_parts_t door_parts; // set once
 * extern bones_pose_t pose;
 * pose.shapes = 1 << 2;
 * pose.part = bones_part_get(&door_parts, &door, pose.shapes);
 * @endcode
 */
extern bones_part_t bones_part_get(const bones_parts_t *parts, const bones_mesh_t *mesh, uint32_t shapes);

/**
 * Writes a model's commands in a row, the furthest first, each word that the VDP1 reads but CMDLINK and CMDGRDA: a face is
 * a polygon of one palette code or a distorted sprite in 16 colours. Its faces are told apart in 128 steps of depth. One
 * whose back is seen is left out, and so is one with a point nearer than the camera's near side. Nothing is left out for
 * being off the screen.
 *
 * It writes to its arguments' memory alone, so each SH-2 can make a model at the same time, with a room for each. It
 * uses the division unit of its CPU: not from an interrupt handler (cpu/divu.h). The other CPU's cache is the caller's
 * to purge.
 *
 * @param room BONES_ROOM_SIZE() bytes for the mesh's bones, points and faces, which nothing keeps after it.
 * @param cmdts Where the commands go, on a longword's address: as many as the mesh's faces at most.
 * @param camera The camera.
 * @param pose The model.
 * @param behind Unless it is NULL, how many of the commands are further than the pose's split. They are the first ones, so
 * what goes between is drawn after them.
 * @return How many commands there are.
 *
 * ### Example
 * @code{.c}
 * #include <mic3d.h>
 * #include <mic3d/bones.h>
 * extern const bones_mesh_t runner; // the program's own: 20 bones, 312 points and 442 faces
 * extern const int16_t light[4];
 * extern const bones_camera_t camera;
 * static uint32_t memory[BONES_ROOM_SIZE(20, 312, 442) / sizeof(uint32_t)];
 * static vdp1_cmdt_t cmdts[442];
 * static const bones_room_t room = { .memory = memory, .size = sizeof(memory) };
 * bones_pose_t pose = {
 * 	.mesh = &runner, .light = light, .z = 400 << 8, .turn = BONES_TURN_IDENTITY,
 * 	.scale = { BONES_ONE, BONES_ONE, BONES_ONE }, .shapes = BONES_SHAPES_ALL, .code = 0x0010, .darkest = 8
 * };
 * bones_pose_frame_set(&pose, 0, 3 * BONES_ONE);
 * const uint32_t count = bones_model_build(&room, cmdts, &camera, &pose, NULL);
 * // Into libmic3d's list, all of it at one depth among its meshes
 * render_cmdts_insert(cmdts, count, FIX16(-40.0));
 * @endcode
 */
extern uint32_t bones_model_build(const bones_room_t *room, vdp1_cmdt_t *cmdts, const bones_camera_t *camera,
    const bones_pose_t *pose, uint32_t *behind);

/**
 * As bones_model_build, with the commands written once, in the order of the faces, and their order in their links: it
 * takes some 4% less. The program puts the commands in VDP1 VRAM from command table place on, links what comes before
 * to list's first and its last to what goes after. All the mesh's shapes are drawn.
 *
 * @param room BONES_LINKED_ROOM_SIZE() bytes for the mesh's bones and points, which nothing keeps after it.
 * @param cmdts Where the commands go, on a longword's address: as many as the mesh's faces at most.
 * @param camera The camera.
 * @param pose The model.
 * @param place The number of the command table that the first one goes to in VDP1 VRAM.
 * @param list How many there are, and which are the first and the last.
 *
 * ### Example
 * @code{.c}
 * #include <mic3d/bones.h>
 * extern const bones_camera_t camera; // the program's own
 * extern const bones_pose_t pose; // of a mesh of 20 bones, 312 points and 442 faces
 * static uint32_t memory[BONES_LINKED_ROOM_SIZE(20, 312) / sizeof(uint32_t)];
 * static const bones_room_t room = { .memory = memory, .size = sizeof(memory) };
 * static vdp1_cmdt_t cmdts[442];
 * bones_list_t list;
 * bones_model_linked_build(&room, cmdts, &camera, &pose, 100, &list);
 * if (list.count != 0) {
 * 	extern vdp1_cmdt_t before; // the program's command that is drawn before them
 * 	vdp1_cmdt_link_type_set(&before, VDP1_CMDT_LINK_TYPE_JUMP_ASSIGN);
 * 	vdp1_cmdt_link_set(&before, 100 + list.first);
 * 	vdp1_cmdt_link_set(&cmdts[list.last], 100 + list.count); // and what is after them in VDP1 VRAM
 * }
 * @endcode
 */
extern void bones_model_linked_build(const bones_room_t *room, vdp1_cmdt_t *cmdts, const bones_camera_t *camera,
    const bones_pose_t *pose, uint32_t place, bones_list_t *list);

/// The workers of a scene, one for each SH-2: which one is which is the program's to say.
#define BONES_SCENE_WORKERS		2
/// A scene's steps of depth: of two dots up to 1,024 dots from the eye, and of sixteen up to 9,216.
#define BONES_SCENE_STEPS		1024

/// The bytes of a worker's room for models of that many bones and points, and that many points nearer than the near side.
#define BONES_SCENE_ROOM_SIZE(bones, points, near_points)					\
	((20 * sizeof(void *)) + ((bones) * sizeof(bones_bone_t)) + ((points) * 8) + ((near_points) * 8) + (BONES_SCENE_STEPS * sizeof(int16_t)))

/// A worker's side of a scene: what an item's function draws with.
typedef struct bones_scene_work bones_scene_work_t;

/**
 * What draws an item of a scene, on either CPU: with bones_scene_model_add, bones_scene_turned_add and
 * bones_scene_cmdt_add. What it reads doesn't change until the scene is linked.
 */
typedef void (*bones_scene_draw_t)(bones_scene_work_t *work, const void *what, uint32_t index);

/// An item of a scene.
typedef struct bones_scene_item {
	/** Its function. */
	bones_scene_draw_t draw;
	/** Given to it. */
	const void *what;
	/** Given to it. */
	uint32_t index;
} bones_scene_item_t;

/// What a scene is made with.
typedef struct bones_scene_config {
	/** Each worker's memory, BONES_SCENE_ROOM_SIZE() bytes or more: what the first has over is bones_scene_memory_take's. */
	bones_room_t rooms[BONES_SCENE_WORKERS];
	/** The bones that a model has at most. */
	uint16_t bones_max;
	/** The points that a model has at most. */
	uint16_t points_max;
	/** The points of a model that can be nearer than the near side at once; a model with as many isn't drawn. */
	uint16_t near_points_max;
	/** The program's memory for the items. */
	bones_scene_item_t *items;
	/** How many fit. */
	uint32_t items_max;
} bones_scene_config_t;

/// A scene. Its fields are the module's.
typedef struct bones_scene {
	/** @cond */
	bones_scene_work_t *works[BONES_SCENE_WORKERS];
	bones_scene_item_t *items;
	uint32_t items_count;
	uint32_t items_max;
	uint8_t *memory;
	uint8_t *memory_end;
	// What both CPUs change, read and written through the cache
	uint32_t wants[BONES_SCENE_WORKERS];
	uint32_t turn;
	uint32_t next;
	/** @endcond */
} bones_scene_t;

/**
 * Gives a scene its memory. The faces of many models, and loose commands, come out in one order of depth. Its items are a
 * list that both SH-2s take from, the next one each time; each writes the faces of its items into commands of its own, and
 * they stay there: at the end their links are the order. A picture is, in this order:
 *
 * - on the master, bones_scene_begin and a bones_scene_item_add for each thing to draw;
 * - on each SH-2, bones_scene_work_begin and bones_scene_work, or bones_scene_work_one while there are items;
 * - on the master, once the other has ended and this CPU's cache is purged, bones_scene_link.
 *
 * The second SH-2's job starts by purging its cache whole, as the master wrote what it reads (SH7604 hardware manual,
 * 8.5.2 and 8.5.3, p.227). A single CPU can be both workers, one after the other.
 *
 * @param scene The scene.
 * @param config Its memory and how much it holds; copied.
 * @return false if a room is smaller than BONES_SCENE_ROOM_SIZE() says: the scene can't be used.
 *
 * ### Example
 * @code{.c}
 * #include <cpu/cache.h>
 * #include <cpu/job.h>
 * #include <mic3d/bones.h>
 * enum { SLAVE, MASTER };
 * extern const bones_camera_t camera; // the program's own
 * extern const bones_pose_t arena, players[2]; // of 20 bones and 312 points at most
 * static uint32_t rooms[2][BONES_SCENE_ROOM_SIZE(20, 312, 64) / sizeof(uint32_t)];
 * static bones_scene_item_t items[8];
 * static vdp1_cmdt_t cmdts[2][600];
 * static bones_scene_t scene;
 *
 * static void model_draw_item(bones_scene_work_t *work, const void *what, uint32_t ground)
 * {
 * 	(void)bones_scene_model_add(work, what, ground != 0);
 * }
 *
 * static void slave_run(void *arg __unused)
 * {
 * 	cpu_cache_purge();
 * 	(void)bones_scene_work_begin(&scene, SLAVE);
 * 	bones_scene_work(&scene, SLAVE);
 * }
 *
 * bool scene_start(void) // once, after cpu_jobs_init
 * {
 * 	return bones_scene_init(&scene, &(const bones_scene_config_t){
 * 		.rooms = { { rooms[SLAVE], sizeof(rooms[SLAVE]) }, { rooms[MASTER], sizeof(rooms[MASTER]) } },
 * 		.bones_max = 20, .points_max = 312, .near_points_max = 64, .items = items, .items_max = 8
 * 	});
 * }
 *
 * uint32_t scene_draw(uint32_t place) // the frame's, from VDP1 command table place on: the one after its last
 * {
 * 	const uint32_t most[2] = { 600, 600 };
 * 	const cpu_job_t job = { .run = slave_run, .where = CPU_JOB_SLAVE };
 * 	uint32_t counts[2];
 *
 * 	bones_scene_begin(&scene, &camera, (vdp1_cmdt_t *[2]){ cmdts[SLAVE], cmdts[MASTER] }, most);
 * 	bones_scene_item_add(&scene, model_draw_item, &players[0], false);
 * 	bones_scene_item_add(&scene, model_draw_item, &players[1], false);
 * 	bones_scene_item_add(&scene, model_draw_item, &arena, true);
 *
 * 	const cpu_job_id_t id = cpu_jobs_post(&job);
 *
 * 	(void)bones_scene_work_begin(&scene, MASTER);
 * 	bones_scene_work(&scene, MASTER);
 * 	cpu_jobs_job_wait(id);
 * 	cpu_cache_purge();
 *
 * 	const uint32_t after = bones_scene_link(&scene, place, 1200, counts);
 *
 * 	vdp1_sync_cmdt_put(cmdts[SLAVE], counts[SLAVE], place);
 * 	vdp1_sync_cmdt_put(cmdts[MASTER], counts[MASTER], place + counts[SLAVE]);
 *
 * 	return after;
 * }
 * @endcode
 */
extern bool bones_scene_init(bones_scene_t *scene, const bones_scene_config_t *config);

/**
 * Begins a picture of a scene, with no items: neither worker may be at the one before.
 *
 * @param scene The scene.
 * @param camera The camera, which stays as it is until bones_scene_link.
 * @param cmdts Each worker's own commands, on a longword's address.
 * @param most How many each has room for, at least one: what doesn't fit isn't drawn. The first worker's first command is the
 * scene's own.
 *
 * ### Example
 * @code{.c}
 * #include <mic3d/bones.h>
 * extern bones_scene_t scene; // the program's own
 * extern const bones_camera_t camera;
 * static vdp1_cmdt_t slaves[600], masters[600];
 * const uint32_t most[BONES_SCENE_WORKERS] = { 600, 600 };
 * bones_scene_begin(&scene, &camera, (vdp1_cmdt_t *[BONES_SCENE_WORKERS]){ slaves, masters }, most);
 * @endcode
 */
extern void bones_scene_begin(bones_scene_t *scene, const bones_camera_t *camera,
    vdp1_cmdt_t * const cmdts[BONES_SCENE_WORKERS], const uint32_t most[BONES_SCENE_WORKERS]);

/**
 * Adds an item, before any worker begins. Of what is as far, the first item is over the rest, and each of the others over
 * those before it. The longest ones first leave the CPUs less to wait for each other.
 *
 * @param scene The scene.
 * @param draw What draws it.
 * @param what Given to draw.
 * @param index Given to draw.
 * @return false if there is no place for it.
 *
 * ### Example
 * @code{.c}
 * #include <mic3d/bones.h>
 * extern bones_scene_t scene; // the program's own
 * extern const bones_pose_t runner;
 * extern void runner_draw(bones_scene_work_t *work, const void *what, uint32_t index);
 * if (!bones_scene_item_add(&scene, runner_draw, &runner, 0)) {
 * 	// it isn't drawn
 * }
 * @endcode
 */
extern bool bones_scene_item_add(bones_scene_t *scene, bones_scene_draw_t draw, const void *what, uint32_t index);

/**
 * Memory for what the items read, a pose say, out of what the first worker's room has over, until the next
 * bones_scene_begin.
 *
 * @param scene The scene.
 * @param size The bytes.
 * @return The memory, on 8 bytes from the room's own address, or NULL if there is no more.
 *
 * ### Example
 * @code{.c}
 * #include <mic3d/bones.h>
 * extern bones_scene_t scene; // the program's own
 * extern const bones_pose_t runner;
 * extern void runner_draw(bones_scene_work_t *work, const void *what, uint32_t index);
 * bones_pose_t * const pose = bones_scene_memory_take(&scene, sizeof(*pose));
 * if (pose != NULL) {
 * 	*pose = runner;
 * 	pose->x += 40 << 8;
 * 	(void)bones_scene_item_add(&scene, runner_draw, pose, 0);
 * }
 * @endcode
 */
extern void *bones_scene_memory_take(bones_scene_t *scene, uint32_t size);

/**
 * Begins a worker's part, on its CPU, once the items are all there. bones_scene_cmdt_add can be called with what it gives
 * before the worker takes its items: such a command goes, of what is as far, over the first item and under the rest.
 *
 * @param scene The scene.
 * @param worker The worker, 0 or 1.
 * @return Its side of the scene.
 *
 * ### Example
 * @code{.c}
 * #include <mic3d/bones.h>
 * extern bones_scene_t scene; // the program's own
 * extern const vdp1_cmdt_t spark;
 * bones_scene_work_t * const work = bones_scene_work_begin(&scene, 1);
 * bones_scene_cmdt_add(work, &spark, 300 * 16);
 * bones_scene_work(&scene, 1);
 * @endcode
 */
extern bones_scene_work_t *bones_scene_work_begin(bones_scene_t *scene, uint32_t worker);

/**
 * Draws items, on the worker's CPU, until there are no more. It uses the division unit of its CPU: not from an interrupt
 * handler (cpu/divu.h).
 *
 * @param scene The scene.
 * @param worker The worker, which has begun.
 *
 * ### Example
 * @code{.c}
 * #include <mic3d/bones.h>
 * extern bones_scene_t scene; // the program's own
 * (void)bones_scene_work_begin(&scene, 1);
 * bones_scene_work(&scene, 1);
 * @endcode
 */
extern void bones_scene_work(bones_scene_t *scene, uint32_t worker);

/**
 * Draws one item, for a CPU with something else to do between them.
 *
 * @param scene The scene.
 * @param worker The worker, which has begun.
 * @return false when there are no more.
 *
 * ### Example
 * @code{.c}
 * #include <mic3d/bones.h>
 * extern bones_scene_t scene; // the program's own
 * extern void sound_update(void);
 * while (bones_scene_work_one(&scene, 1)) {
 * 	sound_update();
 * }
 * @endcode
 */
extern bool bones_scene_work_one(bones_scene_t *scene, uint32_t worker);

/**
 * How many commands a worker has made, once it has ended.
 *
 * @param scene The scene.
 * @param worker The worker.
 * @return The commands, the scene's own among the first worker's.
 *
 * ### Example
 * @code{.c}
 * #include <mic3d/bones.h>
 * extern bones_scene_t scene; // the program's own
 * const uint32_t made = bones_scene_count_get(&scene, 0) + bones_scene_count_get(&scene, 1);
 * @endcode
 */
extern uint32_t bones_scene_count_get(const bones_scene_t *scene, uint32_t worker);

/**
 * Draws a model in an item. A face that crosses the near side is cut there, into two commands if five corners are left; one
 * with a texture whose rows come towards the eye goes in slices, each with its own rows. A face past a side of the camera's
 * half_width and half_height is left out. Of the pose, part, depth_shift, split and mirrored aren't read.
 *
 * @param work The worker's side.
 * @param pose The model, free when it returns, as its mesh.
 * @param ground A face goes by its furthest corner and not by its middle: for what the others stand on, whose faces that go
 * under a foot are behind it.
 * @return false if it isn't drawn: it has more points or bones than the scene's models, or too many of them are too near.
 *
 * ### Example
 * @code{.c}
 * #include <mic3d/bones.h>
 * static void model_item(bones_scene_work_t *work, const void *what, uint32_t ground)
 * {
 * 	(void)bones_scene_model_add(work, what, ground != 0);
 * }
 * @endcode
 */
extern bool bones_scene_model_add(bones_scene_work_t *work, const bones_pose_t *pose, bool ground);

/**
 * The worker's bones, for the program to turn them itself and call bones_scene_turned_add, once or for several meshes on
 * the same ones.
 *
 * @param work The worker's side.
 * @return The scene's bones_max of them.
 *
 * ### Example
 * @code{.c}
 * #include <mic3d/bones.h>
 * extern void bones_turn_own(bones_bone_t *bones); // the program's own
 * static void part_item(bones_scene_work_t *work, const void *what, uint32_t index __unused)
 * {
 * 	bones_turn_own(bones_scene_bones_get(work));
 * 	(void)bones_scene_turned_add(work, what, false);
 * }
 * @endcode
 */
extern bones_bone_t *bones_scene_bones_get(bones_scene_work_t *work);

/**
 * As bones_scene_model_add, with the bones as bones_scene_bones_get's are. Of the pose, only light[0], shapes, code, bank,
 * darkest, character and mode are read, and of the mesh all but its bones.
 *
 * @param work The worker's side.
 * @param pose The model.
 * @param ground As bones_scene_model_add's.
 * @return As bones_scene_model_add's.
 *
 * ### Example
 * @code{.c}
 * #include <mic3d/bones.h>
 * extern bones_scene_work_t *work; // given to the item's function
 * extern const bones_pose_t shell; // over the bones the last model left
 * (void)bones_scene_turned_add(work, &shell, true);
 * @endcode
 */
extern bool bones_scene_turned_add(bones_scene_work_t *work, const bones_pose_t *pose, bool ground);

/**
 * Another camera for what this worker adds from here on: the same eye with another near side or centre, for an item, which
 * puts the last one back.
 *
 * @param work The worker's side.
 * @param camera The camera, which stays as long as it is used.
 * @return The one there was.
 *
 * ### Example
 * @code{.c}
 * #include <mic3d/bones.h>
 * extern bones_scene_work_t *work; // given to the item's function
 * extern const bones_camera_t closer; // the scene's camera with a nearer near side
 * extern const bones_pose_t rail;
 * const bones_camera_t * const others = bones_scene_camera_set(work, &closer);
 * (void)bones_scene_model_add(work, &rail, false);
 * (void)bones_scene_camera_set(work, others);
 * @endcode
 */
extern const bones_camera_t *bones_scene_camera_set(bones_scene_work_t *work, const bones_camera_t *camera);

/**
 * Adds a command of the program's, a sprite placed in the scene say, which is copied.
 *
 * @param work The worker's side.
 * @param cmdt The command, with CMDCTRL's bits 15 to 12 at 0.
 * @param far How far it is from the eye, in 1/16 of a dot (bones_camera_place_get's third).
 * @return false if there is no room for it.
 *
 * ### Example
 * @code{.c}
 * #include <mic3d/bones.h>
 * extern bones_scene_work_t *work; // given to the item's function, or bones_scene_work_begin's
 * extern const vdp1_cmdt_t spark; // the program's own
 * (void)bones_scene_cmdt_add(work, &spark, 300 * 16);
 * @endcode
 */
extern bool bones_scene_cmdt_add(bones_scene_work_t *work, const vdp1_cmdt_t *cmdt, int32_t far);

/**
 * Puts four points of the world in a command's CMDXA to CMDYD, as the corners of a model's face at the same places: a
 * polygon, a distorted sprite or lines, as the program made the command. Nothing else of it is written. Its side isn't
 * looked at: what is seen from behind is kept.
 *
 * It is left out if a corner is nearer than the camera's near side or past BONES_DOTS_MAX from its centre, or if the four
 * are past one side of its half_width and half_height. The points are within 8,192 dots of the eye on each axis. It uses
 * the division unit of its CPU: either SH-2, an item's function too, not an interrupt handler (cpu/divu.h).
 *
 * @param cmdt The command, on a longword's address; as it was if false.
 * @param camera The camera.
 * @param corners A, B, C and D: each one's x, y and z, 24.8.
 * @param far Unless it is NULL, how far it is, the mean of its corners, in 1/16 of a dot: bones_scene_cmdt_add()'s.
 * @return false if it isn't seen.
 *
 * ### Example
 * @code{.c}
 * #include <mic3d/bones.h>
 * extern const bones_camera_t camera; // the program's own
 * extern vdp1_cmdt_t flag; // a polygon, with its mode and colour
 * const int32_t corners[4][3] = {
 * 	{ 0, 0, 300 << 8 }, { 40 << 8, 0, 310 << 8 }, { 40 << 8, 24 << 8, 310 << 8 }, { 0, 24 << 8, 300 << 8 }
 * };
 * int32_t far;
 * if (bones_quad_build(&flag, &camera, corners, &far)) {
 * 	// flag is placed: it goes where far says
 * }
 * @endcode
 */
extern bool bones_quad_build(vdp1_cmdt_t *cmdt, const bones_camera_t *camera, const int32_t corners[4][3], int32_t *far);

/**
 * Places a rectangle around a place: the command's CMDXA to CMDYD, from (left, top) to the right, down and back, and in
 * CMDCTRL a scaled sprite when they are an upright rectangle, or else a distorted one. CMDCTRL's flips, jump and end bits
 * stay, its zoom point is 0, and nothing else of the command is written. Turned, its corners are those of a model's face
 * of the same points and turn.
 *
 * What is left out, and what it uses, as bones_quad_build()'s.
 *
 * @param cmdt The command, on a longword's address, with its mode, colour, character and size; as it was if false.
 * @param camera The camera.
 * @param place Its x, y and z, 24.8.
 * @param turn Its turn in the world; NULL for one that faces the camera, along the eye's x and y, as wide and high as the
 * camera's rows make it.
 * @param box Its sides from its place.
 * @param far As bones_quad_build()'s.
 * @return false if it isn't seen.
 *
 * ### Example
 * @code{.c}
 * #include <mic3d/bones.h>
 * extern const bones_camera_t camera; // the program's own
 * extern vdp1_cmdt_t ring; // a sprite of 16 by 16, with its mode, colour, character and size
 * static const bones_box_t box = { -(8 << 8), -(8 << 8), 7 << 8, 7 << 8 };
 * const int32_t place[3] = { 40 << 8, 0, 300 << 8 };
 * int32_t far;
 * if (bones_sprite_build(&ring, &camera, place, NULL, &box, &far)) {
 * 	// ring is placed: it goes where far says
 * }
 * @endcode
 */
extern bool bones_sprite_build(vdp1_cmdt_t *cmdt, const bones_camera_t *camera, const int32_t place[3],
    const bones_turn_t *turn, const bones_box_t *box, int32_t *far);

/**
 * As bones_quad_build, into a scene, by the worker's camera and at the depth of a model's face there: the command is
 * copied, and placed.
 *
 * @param work The worker's side.
 * @param cmdt The command, with CMDCTRL's bits 15 to 12 at 0; it isn't changed.
 * @param corners As bones_quad_build()'s.
 * @return false if it isn't seen or there is no room for it.
 *
 * ### Example
 * @code{.c}
 * #include <mic3d/bones.h>
 * extern const vdp1_cmdt_t flag; // the program's own
 * typedef struct { int32_t corners[4][3]; } flag_t;
 * static void flag_item(bones_scene_work_t *work, const void *what, uint32_t index __unused)
 * {
 * 	const flag_t * const at = what;
 * 	(void)bones_scene_quad_add(work, &flag, at->corners);
 * }
 * @endcode
 */
extern bool bones_scene_quad_add(bones_scene_work_t *work, const vdp1_cmdt_t *cmdt, const int32_t corners[4][3]);

/**
 * As bones_sprite_build, into a scene, by the worker's camera and at the depth of a model's face there: the command is
 * copied, and placed.
 *
 * @param work The worker's side.
 * @param cmdt The command, with CMDCTRL's bits 15 to 12 at 0; it isn't changed.
 * @param place As bones_sprite_build()'s.
 * @param turn As bones_sprite_build()'s.
 * @param box As bones_sprite_build()'s.
 * @return false if it isn't seen or there is no room for it.
 *
 * ### Example
 * @code{.c}
 * #include <mic3d/bones.h>
 * extern const vdp1_cmdt_t spark; // the program's own
 * static const bones_box_t box = { -(4 << 8), -(4 << 8), 3 << 8, 3 << 8 };
 * typedef struct { int32_t place[3]; } spark_t;
 * static void sparks_item(bones_scene_work_t *work, const void *what, uint32_t count)
 * {
 * 	const spark_t * const sparks = what;
 * 	for (uint32_t i = 0; i < count; i++) {
 * 		(void)bones_scene_sprite_add(work, &spark, sparks[i].place, NULL, &box);
 * 	}
 * }
 * @endcode
 */
extern bool bones_scene_sprite_add(bones_scene_work_t *work, const vdp1_cmdt_t *cmdt, const int32_t place[3],
    const bones_turn_t *turn, const bones_box_t *box);

/**
 * A bone from a turn and a place that are the eye's already, for bones_points_project, or for bones_scene_turned_add
 * without a light. A point p, in 8.8, is then turn p and place from the eye. A turn longer than a model's can have is a
 * scale: each number is under 128.0.
 *
 * @param bone The bone, its light 0.
 * @param turn By rows, the eye's x, y and z, each for the point's three: 16.16.
 * @param place Where the point (0, 0, 0) is from the eye, x, y and z in 1/16 of a dot (bones_camera_place_get).
 *
 * ### Example
 * @code{.c}
 * #include <mic3d/bones.h>
 * static const int32_t turn[3][3] = { { 0x20000, 0, 0 }, { 0, 0x20000, 0 }, { 0, 0, 0x20000 } }; // twice its size
 * static const int32_t place[3] = { 0, 40 * 16, 300 * 16 };
 * bones_bone_t bone;
 * bones_bone_set(&bone, turn, place);
 * @endcode
 */
extern void bones_bone_set(bones_bone_t *bone, const int32_t turn[3][3], const int32_t place[3]);

/**
 * Turns and projects points once, by a bone, as a model's points are: one division a point ahead of the near side. The
 * camera's focal and near are read, and not its turn nor its place: the bone is the eye's. It uses the division unit of
 * its CPU: either SH-2, an item's function too, not an interrupt handler (cpu/divu.h).
 *
 * @param to As many as the points.
 * @param camera The camera that the quads of them are added with.
 * @param bone The turn and the place (bones_bone_set).
 * @param points Each one's x, y and z in 8.8, in the bone's axes, as a mesh's.
 * @param count How many.
 *
 * ### Example
 * @code{.c}
 * #include <mic3d/bones.h>
 * extern const bones_camera_t camera; // the program's own
 * extern const bones_bone_t bone; // bones_bone_set's
 * extern const int16_t points[99 * 3];
 * static bones_point_t projected[99];
 * bones_points_project(projected, &camera, &bone, points, 99);
 * @endcode
 */
extern void bones_points_project(bones_point_t *to, const bones_camera_t *camera, const bones_bone_t *bone,
    const int16_t *points, uint32_t count);

/**
 * Projects a point whose x, y and z the program made, halfway between two others say: its across and down, as
 * bones_points_project's. One before the near side is left as it was.
 *
 * @param point The point.
 * @param camera The camera.
 *
 * ### Example
 * @code{.c}
 * #include <mic3d/bones.h>
 * extern const bones_camera_t camera; // the program's own
 * extern const bones_point_t a, b;
 * bones_point_t half = { .x = (a.x + b.x) / 2, .y = (a.y + b.y) / 2, .z = (a.z + b.z) / 2 };
 * bones_point_project(&half, &camera);
 * @endcode
 */
extern void bones_point_project(bones_point_t *point, const bones_camera_t *camera);

/**
 * A command on four points already projected, into a scene: the command is copied, with A, B, C and D where the points
 * are on the screen of the worker's camera, and nothing is projected again. It is left out if a point is before the
 * camera's near side, if the four are past one side of its half_width and half_height, or by the options. A point past
 * BONES_DOTS_MAX is where bones_points_project took it, as a model's face's.
 *
 * @param work The worker's side.
 * @param cmdt The command, with CMDCTRL's bits 15 to 12 at 0; it isn't changed.
 * @param a The corner A.
 * @param b B.
 * @param c C.
 * @param d D.
 * @param options 0, or BONES_QUAD_CULL_CLOCKWISE, BONES_QUAD_CULL_COUNTERCLOCKWISE and BONES_QUAD_FURTHEST.
 * @param offset Added to its depth, in 1/16 of a dot: further if over 0.
 * @return false if it isn't added.
 *
 * ### Example
 * @code{.c}
 * #include <mic3d/bones.h>
 * extern bones_scene_work_t *work; // given to the item's function
 * extern const vdp1_cmdt_t tile; // the program's own
 * extern const bones_point_t ring[2][2]; // bones_points_project's
 * (void)bones_scene_points_quad_add(work, &tile, &ring[1][0], &ring[1][1], &ring[0][1], &ring[0][0],
 *     BONES_QUAD_CULL_COUNTERCLOCKWISE | BONES_QUAD_FURTHEST, 0);
 * @endcode
 */
extern bool bones_scene_points_quad_add(bones_scene_work_t *work, const vdp1_cmdt_t *cmdt, const bones_point_t *a,
    const bones_point_t *b, const bones_point_t *c, const bones_point_t *d, uint32_t options, int32_t offset);

/**
 * Links a scene's commands, from the furthest to the nearest, once both workers have ended and neither's writes are missing
 * from this CPU's cache. The VDP1 is to have the first worker's from command table place on and the second's after them.
 *
 * @param scene The scene.
 * @param place The number of the command table that the first one goes to in VDP1 VRAM.
 * @param most How many there is room for in all, at least one. //? The ones left out are each worker's last, not the furthest.
 * @param counts How many of each worker's to put.
 * @return The command table after them, which the last one drawn is linked to.
 *
 * ### Example
 * @code{.c}
 * #include <mic3d/bones.h>
 * extern bones_scene_t scene; // the program's own
 * extern vdp1_cmdt_t slaves[600], masters[600]; // bones_scene_begin's
 * uint32_t counts[BONES_SCENE_WORKERS];
 * const uint32_t after = bones_scene_link(&scene, 4, 1200, counts);
 * vdp1_sync_cmdt_put(slaves, counts[0], 4);
 * vdp1_sync_cmdt_put(masters, counts[1], 4 + counts[0]);
 * // the program's next command goes to after
 * @endcode
 */
extern uint32_t bones_scene_link(bones_scene_t *scene, uint32_t place, uint32_t most, uint32_t counts[BONES_SCENE_WORKERS]);

__END_DECLS

#endif /* !_MIC3D_BONES_H_ */
