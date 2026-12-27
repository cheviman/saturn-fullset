/**
 *    Name:         match.c
 *    Description:  The rules of the two-console Pong (#47): the pong sample's, over a match's memory alone
 *    Version:      0.1.0
 *    Created:      27-12-2026
 *    Modified:     27-12-2026
 *    Author:       Sebastian Toyos
 */

#include <string.h>

#include "match.h"

#define PADDLE_SPEED	3
#define BALL_SPEED	4
// How much the place where a paddle hits the ball turns it: the dots from the paddle's middle over this.
#define HIT_DIVISOR	4

#define LEFT		0
#define RIGHT		1

static uint32_t
_chance_next(court_t *court)
{
	court->chance ^= court->chance << 13;
	court->chance ^= court->chance >> 17;
	court->chance ^= court->chance << 5;

	return court->chance;
}

static void
_serve(court_t *court, uint32_t side)
{
	court->ball_x = COURT_WIDTH / 2;
	court->ball_y = (COURT_TOP + COURT_HEIGHT) / 2;
	court->ball_dx = (side == LEFT) ? -BALL_SPEED : BALL_SPEED;
	court->ball_dy = (int32_t)(_chance_next(court) % 5) - 2;
	court->serve = SERVE_FRAMES;
}

int32_t
match_paddle_x(uint32_t player)
{
	return (player == LEFT) ? PADDLE_MARGIN : (COURT_WIDTH - PADDLE_MARGIN - PADDLE_WIDTH);
}

void
match_start(match_t *match, uint32_t chance)
{
	(void)memset(match, 0, sizeof(*match));
	match->court.chance = (chance == 0) ? 1 : chance;
	match->court.paddles[LEFT] = (COURT_TOP + COURT_HEIGHT - PADDLE_HEIGHT) / 2;
	match->court.paddles[RIGHT] = match->court.paddles[LEFT];
	_serve(&match->court, LEFT);
}

void
match_regions(match_t *match, rollback_region_t regions[MATCH_REGIONS])
{
	regions[0].address = &match->court;
	regions[0].size = sizeof(match->court);
	regions[1].address = &match->score;
	regions[1].size = sizeof(match->score);
}

static void
_paddle_move(int32_t *top, uint32_t input)
{
	*top += (((input & INPUT_DOWN) != 0) ? PADDLE_SPEED : 0) - (((input & INPUT_UP) != 0) ? PADDLE_SPEED : 0);

	if (*top < COURT_TOP) {
		*top = COURT_TOP;
	}
	if (*top > (COURT_HEIGHT - PADDLE_HEIGHT)) {
		*top = COURT_HEIGHT - PADDLE_HEIGHT;
	}
}

static bool
_paddle_hit(const court_t *court, uint32_t player)
{
	const int32_t x = match_paddle_x(player);
	const int32_t top = court->paddles[player];

	return (((court->ball_x + BALL_RADIUS) >= x) && ((court->ball_x - BALL_RADIUS) < (x + PADDLE_WIDTH)) &&
	    ((court->ball_y + BALL_RADIUS) >= top) && ((court->ball_y - BALL_RADIUS) < (top + PADDLE_HEIGHT)));
}

uint32_t
match_step(match_t *match, const uint32_t inputs[PLAYERS])
{
	court_t * const court = &match->court;
	score_t * const score = &match->score;
	uint32_t heard = 0;

	if (score->over > 0) {
		score->over--;
		if (score->over == 0) {
			score->points[LEFT] = 0;
			score->points[RIGHT] = 0;
		}
		return 0;
	}

	for (uint32_t i = 0; i < PLAYERS; i++) {
		_paddle_move(&court->paddles[i], inputs[i]);
	}

	if (court->serve > 0) {
		court->serve--;
		return 0;
	}

	court->ball_x += court->ball_dx;
	court->ball_y += court->ball_dy;

	const int32_t highest = COURT_TOP + BALL_RADIUS;
	const int32_t lowest = COURT_HEIGHT - 1 - BALL_RADIUS;

	if ((court->ball_y < highest) || (court->ball_y > lowest)) {
		court->ball_y = (court->ball_y < highest) ? highest : lowest;
		court->ball_dy = -court->ball_dy;
		heard |= HEARD_TICK;
	}

	// Only on the paddle the ball comes to, so it never bounces twice on one.
	const uint32_t side = (court->ball_dx < 0) ? LEFT : RIGHT;

	if (_paddle_hit(court, side)) {
		const int32_t x = match_paddle_x(side);

		court->ball_x = (side == LEFT) ? (x + PADDLE_WIDTH + BALL_RADIUS) : (x - 1 - BALL_RADIUS);
		court->ball_dx = -court->ball_dx;
		court->ball_dy = (court->ball_y - (court->paddles[side] + (PADDLE_HEIGHT / 2))) / HIT_DIVISOR;
		heard |= HEARD_TICK;
	}

	if ((court->ball_x < -BALL_RADIUS) || (court->ball_x >= (COURT_WIDTH + BALL_RADIUS))) {
		const uint32_t winner = (court->ball_x < 0) ? RIGHT : LEFT;

		score->points[winner]++;
		if (score->points[winner] == SCORE_TO_WIN) {
			score->over = END_FRAMES;
		}
		// The one who lost the point receives the next serve.
		_serve(court, 1 - winner);
		heard |= HEARD_POINT;
	}

	return heard;
}
