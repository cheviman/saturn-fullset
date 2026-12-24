/**
 *    Name:         point.h
 *    Description:  What point.c and point.py share (#958): how the room and the ball are seen, the lights and the record
 *                  the disc leaves
 *    Version:      0.1.0
 *    Created:      24-12-2026
 *    Author:       Sebastian Toyos
 */

#ifndef POINT_H
#define POINT_H

#define POINT_SCREEN_WIDTH 320
#define POINT_SCREEN_HEIGHT 224

// The meshes: lamps.py's room, with its baked light, its 16-colour pictures and its lamps that change, and a ball with a
// normal a point, under a sun, across the screen's edge. Each turned about x and y, in degrees, and then put at a place.
#define POINT_MESHES 2
#define POINT_ROOM_TURN_X 28
#define POINT_ROOM_TURN_Y -38
#define POINT_ROOM_X -40
#define POINT_ROOM_Y -14
#define POINT_ROOM_Z -100
#define POINT_BALL_TURN_X 40
#define POINT_BALL_TURN_Y 25
#define POINT_BALL_X -145
#define POINT_BALL_Y -10
#define POINT_BALL_Z -90

// The sun over the ball: the way it goes, in 256ths, one long but for their rounding, and its colour.
#define POINT_SUN_X 148
#define POINT_SUN_Y -148
#define POINT_SUN_Z -148
#define POINT_SUN_COLOR 14

// Each mesh's memory, in VDP1 VRAM: the room's characters and tables, its baked Gouraud tables, and the lit faces' of each.
#define POINT_VRAM 0x20000
#define POINT_VRAM_GOURAUDS 0x30000
#define POINT_VRAM_TABLES 0x32000
#define POINT_VRAM_TABLES_STRIDE 0x1000
// The pool of the faces turned on the screen's edge (light_gst_set).
#define POINT_VRAM_POOL 0x34000
#define POINT_POOL_TABLES 32

// The lights. One alone at each of POINT_PLACES places, then POINT_LIGHTS of them at once, at the first ones: x, y, z in
// the world, its reach and its colour's channels.
#define POINT_LIGHTS 3
#define POINT_PLACES 4
#define POINT_STAGES (POINT_PLACES + 1)
#define POINT_PLACE_NUMBERS 7
#define POINT_PLACE_LIST { \
	{ -40, -10, -70, 60, 31, 20, 8 }, \
	{ -72, 4, -84, 45, 8, 14, 31 }, \
	{ -117, 8, -60, 80, 20, 31, 12 }, \
	{ -8, -26, -62, 33, 31, 31, 31 } }
// The control's light is this many units off.
#define POINT_CONTROL_OFF 4

// The frames each time is the mean of.
#define POINT_TIMED 16
// The times of a frame: no light_mesh_t at all, and with 0, 1 and 3 lights that move, by the master alone and split.
#define POINT_SCENES 4
#define POINT_CPUS 2

// The torch's level when the frame that stays is drawn: lamp_group_set beside a point light.
#define POINT_LEVEL_TORCH 0

// The record, in VDP2 VRAM's bank A0, 32-bit words: POINT_DONE; for each scene and CPUs, the master's ticks, those of
// light_mesh_update among them, and the slave's; the ticks of an update of the room by a light out of its reach, by one
// that has not moved, by one whose sphere meets it and that reaches no point, by one that reaches it all, and by that one
// with another colour, and the tables this one wrote; the same six of the ball; the command list's hash with no
// light_mesh_t and with no light on; and the words of the room's lookup tables lamp_group_set changed after the last stage.
// Then a mesh after another: its points, its faces and whether it has normals; its points; its normals; and a face at a
// time its corners, two words, CMDPMOD over its table's slot, and its table without point lights, two words. And a
// stage after another, for each mesh: how many tables were written, and the tables, two words a face.
#define POINT_RECORD_OFFSET 0x0
#define POINT_TIMES_AT 1
#define POINT_COSTS 6
#define POINT_COSTS_AT (POINT_TIMES_AT + (3 * POINT_SCENES * POINT_CPUS))
#define POINT_HASHES_AT (POINT_COSTS_AT + (POINT_COSTS * POINT_MESHES))
#define POINT_DONE 0x504F494EUL

#endif /* !POINT_H */
