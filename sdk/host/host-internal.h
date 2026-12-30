/**
 *    Name:         host-internal.h
 *    Description:  What the PC side of libgame2d shares (#27): its state, the text its calls write and the numbers its
 *                  loads give
 *    Version:      0.2.0
 *    Created:      21-12-2026
 *    Modified:     30-12-2026 (0.2.0: sound_frame, #1243)
 *    Author:       Sebastian Toyos
 */

#ifndef HOST_INTERNAL_H
#define HOST_INTERNAL_H

#include <assert.h>
#include <stdbool.h>
#include <stdint.h>

#include "game2d.h"

// This file is game2d-internal.h's stand-in: libgame2d's sources that touch no chip (actions.c, animation.c, buttons.c,
// collision.c, scene.c) or only through scsp.h (music.c, sound.c) are compiled as they are, with this file ahead of them
// (saturn_host.cmake), so their own #include "game2d-internal.h", which brings the chips' headers, adds nothing.
#define _GAME2D_INTERNAL_H_

// What they take from input.h through it.
#include <input.h>

// The part of libgame2d's state (libgame2d/game2d-internal.h) a program on the PC has: no chip behind it.
typedef struct game2d_state {
	// initGame was called.
	bool ready;
	// Between beginCamera and endCamera, and the camera; (0, 0) outside.
	bool camera_on;
	Camera camera;
	// Frames closed since initGame.
	uint32_t frame;
	// setFrameSync's: the PC has one pace, so nothing else reads it.
	FrameSync sync;
	// sound.c's, once a slot was taken (#1243): endFrame calls it.
	void (*sound_frame)(void);
} game2d_state_t;

extern game2d_state_t __game2d;

// Stops, naming the call, when initGame wasn't called: the Saturn's (libgame2d/game2d-internal.h).
#define GAME2D_READY(call)	assert(__game2d.ready && (call ": initGame first"))

// Writes one line of the trace, printf's format; the newline is its own.
extern void host_trace(const char *format, ...) __attribute__((__format__(__printf__, 1, 2)));

// The number of the next load, from 1: what the trace names a sprite, a sound or a map by.
extern uint32_t host_load(void);

#endif /* !HOST_INTERNAL_H */
