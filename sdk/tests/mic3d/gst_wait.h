/**
 *    Name:         gst_wait.h
 *    Description:  The values gst_wait.c and gst_wait.py share (#113): the two cases, the back screen colours
 *                  that say whether gst_put_wait returned, and the Gouraud tables the "after" case puts with
 *                  gst_put from low work RAM.
 *    Version:      0.1.0
 *    Created:      21-11-2026
 *    Modified:     21-11-2026
 *    Author:       Sebastian Toyos
 *
 *    The form is scene.h's (layer2d's), so chipcheck.read_scene takes it: each value is one
 *    "#define SCENE_<NAME> <integer>" line, and each table one "static const <type> scene_<name>[] = { ... };".
 */

#ifndef GST_WAIT_H
#define GST_WAIT_H

#include <stdint.h>

// GST_WAIT_CASE: before any gst_put, gst_put_wait must return although CPU DMAC channel 0 is armed and never
// ends; after a gst_put from low work RAM (which goes on channel 0, gst.c), it must wait on that channel, so
// with channel 0 armed again it does not return.
#define SCENE_CASE_BEFORE 0
#define SCENE_CASE_AFTER 1

// The back screen colour, as RGB1555 channels: WAITING is set before gst_put_wait is called, RETURNED once it
// has returned. A frame of either says the program ran up to the call; black says it did not.
#define SCENE_WAITING_R 31
#define SCENE_WAITING_G 0
#define SCENE_WAITING_B 0
#define SCENE_RETURNED_R 0
#define SCENE_RETURNED_G 31
#define SCENE_RETURNED_B 0

// Where gst_put puts the tables: Janus's default Gouraud partition (vdp1/vram.h), as in scene.h.
#define SCENE_GST_VRAM 0x7BFE0
#define SCENE_GST_COUNT 2

// The tables, four RGB1555 words each (MSB set), different from each other and from zero, which is what
// Janus's init leaves in VDP1 VRAM.
static const uint16_t scene_gouraud[] = {
	0x801F, 0x83E0, 0xFC00, 0xFFFF,
	0x8421, 0x9CE7, 0xB5AD, 0xCE73
};

#endif /* GST_WAIT_H */
