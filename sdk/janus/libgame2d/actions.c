/**
 *    Name:         actions.c
 *    Description:  libgame2d's input by actions (#46): the game asks for what it does, and one table says which
 *                  player's buttons do it.
 *    Version:      0.1.0
 *    Created:      30-11-2026
 *    Modified:     30-11-2026
 *    Author:       Sebastian Toyos
 */

#include "buttons-internal.h"
#include "game2d-internal.h"

typedef struct action {
	unsigned int buttons;
	// 0: not bound.
	uint8_t player;
} action_t;

static action_t _actions[GAME_ACTIONS_MAX];

void
bindAction(int action, int player, unsigned int buttons)
{
	assert((action >= 0) && (action < GAME_ACTIONS_MAX) && "bindAction: an action outside 0..GAME_ACTIONS_MAX - 1");
	assert((player >= 1) && (player <= GAME_PLAYERS_MAX) && "bindAction: a player outside 1..GAME_PLAYERS_MAX");

	_actions[action].player = (uint8_t)player;
	_actions[action].buttons = buttons;
}

static bool
_is(int action, buttons_when_t when)
{
	assert((action >= 0) && (action < GAME_ACTIONS_MAX) && (_actions[action].player != 0) &&
	    "game2d: an action that isn't bound (bindAction)");

	return __game2d_buttons(_actions[action].player, _actions[action].buttons, when);
}

bool
isActionDown(int action)
{
	GAME2D_READY("isActionDown");
	return _is(action, BUTTONS_DOWN);
}

bool
isActionPressed(int action)
{
	GAME2D_READY("isActionPressed");
	return _is(action, BUTTONS_PRESSED);
}

bool
isActionReleased(int action)
{
	GAME2D_READY("isActionReleased");
	return _is(action, BUTTONS_RELEASED);
}
