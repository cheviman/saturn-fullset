/**
 *    Name:         buttons.c
 *    Description:  libgame2d's buttons (#46): each player's, over Janus's input layer (input.h, #36), read once a
 *                  frame by endFrame.
 *    Version:      0.1.0
 *    Created:      30-11-2026
 *    Modified:     30-11-2026
 *    Author:       Sebastian Toyos
 */

#include <stddef.h>

#include <input.h>

#include "buttons-internal.h"
#include "game2d-internal.h"

// The player's device: the devices with buttons, in input.h's order, port 1 first and each port's multitap in order.
static const input_device_t *
_device(int player)
{
	assert((player >= 1) && (player <= GAME_PLAYERS_MAX) && "game2d: a player outside 1..GAME_PLAYERS_MAX");

	const uint8_t count = input_count();

	for (uint8_t i = 0; i < count; i++) {
		const input_device_t * const device = input_get(i);

		switch (device->kind) {
		case INPUT_KIND_NONE:
		case INPUT_KIND_KEYBOARD:
		case INPUT_KIND_UNKNOWN:
			break;
		default:
			player--;
			if (player == 0) {
				return device;
			}
			break;
		}
	}
	return NULL;
}

bool
__game2d_buttons(int player, unsigned int buttons, buttons_when_t when)
{
	const input_device_t * const device = _device(player);

	if (device == NULL) {
		return false;
	}

	// Several buttons together are one: down while any of them is, so a second one pressed over the first, or one
	// of two let go, is no edge.
	const input_buttons_t before = (device->held & ~device->pressed) | device->released;
	const bool is = ((device->held & buttons) != 0);
	const bool was = ((before & buttons) != 0);

	switch (when) {
	case BUTTONS_PRESSED:
		return is && !was;
	case BUTTONS_RELEASED:
		return !is && was;
	default:
		return is;
	}
}

bool
isButtonDown(unsigned int buttons)
{
	GAME2D_READY("isButtonDown");
	return __game2d_buttons(1, buttons, BUTTONS_DOWN);
}

bool
isButtonPressed(unsigned int buttons)
{
	GAME2D_READY("isButtonPressed");
	return __game2d_buttons(1, buttons, BUTTONS_PRESSED);
}

bool
isButtonReleased(unsigned int buttons)
{
	GAME2D_READY("isButtonReleased");
	return __game2d_buttons(1, buttons, BUTTONS_RELEASED);
}

bool
isPlayerButtonDown(int player, unsigned int buttons)
{
	GAME2D_READY("isPlayerButtonDown");
	return __game2d_buttons(player, buttons, BUTTONS_DOWN);
}

bool
isPlayerButtonPressed(int player, unsigned int buttons)
{
	GAME2D_READY("isPlayerButtonPressed");
	return __game2d_buttons(player, buttons, BUTTONS_PRESSED);
}

bool
isPlayerConnected(int player)
{
	GAME2D_READY("isPlayerConnected");
	return _device(player) != NULL;
}
