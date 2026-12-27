/**
 *    Name:         match.h
 *    Description:  The rules of the two-console Pong (#47): a match as memory and a function that plays a frame of it with the
 *                  two players' buttons. Nothing of the Saturn's, so that sdk/tests/rollback plays the same rules on the PC
 *    Version:      0.1.0
 *    Created:      27-12-2026
 *    Modified:     27-12-2026
 *    Author:       Sebastian Toyos
 */

#ifndef MATCH_H
#define MATCH_H

#include <stdbool.h>
#include <stdint.h>

#include <net/rollback.h>

#define COURT_WIDTH	320
#define COURT_HEIGHT	224
#define COURT_TOP	24

#define PADDLE_WIDTH	6
#define PADDLE_HEIGHT	36
#define PADDLE_MARGIN	16
#define BALL_RADIUS	3

#define PLAYERS		2
#define SCORE_TO_WIN	5
#define SERVE_FRAMES	45
#define END_FRAMES	180

// A player's buttons, as they go to the other machine.
#define INPUT_UP	0x01U
#define INPUT_DOWN	0x02U

// What a frame did that is heard.
#define HEARD_TICK	0x01U
#define HEARD_POINT	0x02U

typedef struct court {
	int32_t paddles[PLAYERS];	// Their tops
	int32_t ball_x;
	int32_t ball_y;
	int32_t ball_dx;
	int32_t ball_dy;
	int32_t serve;			// Frames until the ball moves
	uint32_t chance;		// Of the serves' angle
} court_t;

typedef struct score {
	int32_t points[PLAYERS];
	int32_t over;			// Frames the end is shown
} score_t;

typedef struct match {
	court_t court;
	score_t score;
} match_t;

#define MATCH_REGIONS	2

void match_start(match_t *match, uint32_t chance);
// HEARD_ of what happened.
uint32_t match_step(match_t *match, const uint32_t inputs[PLAYERS]);
// The state's pieces for rollback_config_t: all of it, or the two machines come apart.
void match_regions(match_t *match, rollback_region_t regions[MATCH_REGIONS]);
int32_t match_paddle_x(uint32_t player);

#endif /* !MATCH_H */
