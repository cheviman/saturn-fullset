/**
 *    Name:         buttons-internal.h
 *    Description:  A player's buttons and their edges, for buttons.c and actions.c (#46). Not installed.
 *    Version:      0.1.0
 *    Created:      30-11-2026
 *    Modified:     30-11-2026
 *    Author:       Sebastian Toyos
 */

#ifndef _GAME2D_BUTTONS_INTERNAL_H_
#define _GAME2D_BUTTONS_INTERNAL_H_

#include <stdbool.h>

typedef enum buttons_when {
	BUTTONS_DOWN,
	BUTTONS_PRESSED,
	BUTTONS_RELEASED
} buttons_when_t;

// Whether any of the player's buttons is down, or went down or up since the frame before.
extern bool __game2d_buttons(int player, unsigned int buttons, buttons_when_t when);

#endif /* !_GAME2D_BUTTONS_INTERNAL_H_ */
