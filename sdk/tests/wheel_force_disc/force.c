/**
 *    Name:         force.c
 *    Description:  The input sample's input_update() with forces asked of both ports every frame (#1071): the panels it
 *                  draws have to be the ones it draws without them
 *    Version:      0.1.0
 *    Created:      26-12-2026
 *    Modified:     26-12-2026
 *    Author:       Sebastian Toyos
 */

#include <janus.h>

// The sample's definition renames the call in main.c; here it is Janus's own
#undef input_update

#define SHAKE_EVERY	32

#ifndef FORCE_KEEPS_PORT
#define FORCE_KEEPS_PORT 0
#endif

bool input_force_update(void);

bool
input_force_update(void)
{
	extern bool input_update(void);
	static uint32_t _frames = 0;

	const bool fresh = input_update();

	_frames++;
	for (uint8_t port = 1; port <= MAX_PORTS; port++) {
		// Another strength every frame, so that there is always something new to send
		smpc_wheel_force_spring(port, WHEEL_CENTER, (uint8_t)((_frames & 0x7F) + 1));
		smpc_wheel_force_constant(port, SMPC_WHEEL_FORCE_LEFT, (uint8_t)((_frames & 0x3F) + 1));
		if ((_frames % SHAKE_EVERY) == 0) {
			smpc_wheel_force_shake(port, 200, 20, 20);
		}
	}

#if FORCE_KEEPS_PORT
	// The control: a port that isn't given back
	smpc_port_direct_set(1, true);
	smpc_port_direct_set(2, true);
#endif

	return fresh;
}
