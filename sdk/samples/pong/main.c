/**
 *    Name:         main.c
 *    Description:  A small Pong (#46), written with libgame2d alone: a title, a match to five points and its end. The
 *                  second player is the computer, or whoever has the second pad. sdk/tests/game2d/pong.py plays it
 *                  with a script and checks every frame against the rules here.
 *    Version:      0.1.0
 *    Created:      30-11-2026
 *    Modified:     30-11-2026
 *    Author:       Sebastian Toyos
 */

#include <game2d.h>

#include "point.h"
#include "tick.h"

// The court: the score is above it.
#define COURT_TOP 24
#define COURT_LINE 2
#define NET_WIDTH 2
#define NET_HEIGHT 8
#define NET_STEP 16

#define PADDLE_WIDTH 6
#define PADDLE_HEIGHT 36
#define PADDLE_MARGIN 16
#define PADDLE_SPEED 3
// The computer's paddle is slower than the player's, so it can be beaten.
#define COMPUTER_SPEED 2

#define BALL_RADIUS 3
#define BALL_SPEED 4
// How much the place where a paddle hits the ball turns it: the dots from the paddle's middle over this.
#ifndef HIT_DIVISOR
#define HIT_DIVISOR 4
#endif

// The frames before each serve, shown as a bar that shrinks, two dots a frame.
#define SERVE_FRAMES 45
#define SERVE_DOTS 2
#define SERVE_HEIGHT 4
#define SERVE_Y 60

#define SCORE_TO_WIN 5
#define SCORE_Y 8
#define SCORE_DISTANCE 40
#define TITLE_Y 80
#define START_Y 130
#define LETTER_SIDE 8

enum {
	LEFT,
	RIGHT,
	SIDES
};

enum {
	ACTION_LEFT_UP,
	ACTION_LEFT_DOWN,
	ACTION_RIGHT_UP,
	ACTION_RIGHT_DOWN,
	ACTION_START
};

typedef struct Ball {
	int x;
	int y;
	int dx;
	int dy;
} Ball;

static const SoundAsset tick_asset = SOUND_ASSET(tick, TICK);
static const SoundAsset point_asset = SOUND_ASSET(point, POINT);

static Sound tick_sound;
static Sound point_sound;

static Rectangle paddles[SIDES];
static int score[SIDES];
static Ball ball;
static int serve;

static void titleUpdate(void);
static void titleDraw(void);
static void matchEnter(void);
static void matchUpdate(void);
static void matchDraw(void);
static void endUpdate(void);
static void endDraw(void);

static const Scene title = { .update = titleUpdate, .draw = titleDraw };
static const Scene match = { .enter = matchEnter, .update = matchUpdate, .draw = matchDraw };
static const Scene end = { .update = endUpdate, .draw = endDraw };

void
main(void)
{
	initGame();

	tick_sound = loadSound(&tick_asset);
	point_sound = loadSound(&point_asset);

	bindAction(ACTION_LEFT_UP, 1, BUTTON_UP);
	bindAction(ACTION_LEFT_DOWN, 1, BUTTON_DOWN);
	bindAction(ACTION_RIGHT_UP, 2, BUTTON_UP);
	bindAction(ACTION_RIGHT_DOWN, 2, BUTTON_DOWN);
	bindAction(ACTION_START, 1, BUTTON_START | BUTTON_A);

	runScenes(&title);
}

static void
drawCentered(const char *text, int y, Color color)
{
	drawText(text, (GAME_WIDTH - measureText(text)) / 2, y, color);
}

static void
titleUpdate(void)
{
	if (isActionPressed(ACTION_START)) {
		setScene(&match);
	}
}

static void
titleDraw(void)
{
	clearBackground(COLOR_BLACK);
	drawCentered("PONG", TITLE_Y, COLOR_YELLOW);
	drawCentered("PRESS START", START_Y, COLOR_WHITE);
}

// The ball in the middle of the court, towards a side, waiting for the serve.
static void
serveTo(int side)
{
	ball.x = GAME_WIDTH / 2;
	ball.y = (COURT_TOP + GAME_HEIGHT) / 2;
	ball.dx = (side == LEFT) ? -BALL_SPEED : BALL_SPEED;
	ball.dy = 1;
	serve = SERVE_FRAMES;
}

static void
matchEnter(void)
{
	for (int side = LEFT; side < SIDES; side++) {
		paddles[side].width = PADDLE_WIDTH;
		paddles[side].height = PADDLE_HEIGHT;
		paddles[side].y = (COURT_TOP + GAME_HEIGHT - PADDLE_HEIGHT) / 2;
		score[side] = 0;
	}
	paddles[LEFT].x = PADDLE_MARGIN;
	paddles[RIGHT].x = GAME_WIDTH - PADDLE_MARGIN - PADDLE_WIDTH;
	serveTo(LEFT);
}

// Moves a paddle, and keeps it in the court.
static void
movePaddle(int side, int distance)
{
	Rectangle * const paddle = &paddles[side];

	paddle->y += distance;
	if (paddle->y < COURT_TOP) {
		paddle->y = COURT_TOP;
	}
	if (paddle->y > GAME_HEIGHT - PADDLE_HEIGHT) {
		paddle->y = GAME_HEIGHT - PADDLE_HEIGHT;
	}
}

// The player's paddle with its buttons; with both down it stays.
static void
playPaddle(int side, int up, int down)
{
	if (isActionDown(up)) {
		movePaddle(side, -PADDLE_SPEED);
	}
	if (isActionDown(down)) {
		movePaddle(side, PADDLE_SPEED);
	}
}

// The computer's goes after the ball while the ball comes.
static void
playComputer(void)
{
	const int middle = paddles[RIGHT].y + (PADDLE_HEIGHT / 2);

	if (ball.dx > 0) {
		if (ball.y < middle - COMPUTER_SPEED) {
			movePaddle(RIGHT, -COMPUTER_SPEED);
		} else if (ball.y > middle + COMPUTER_SPEED) {
			movePaddle(RIGHT, COMPUTER_SPEED);
		}
	}
}

static void
bounceOnWalls(void)
{
	const int highest = COURT_TOP + BALL_RADIUS;
	const int lowest = GAME_HEIGHT - 1 - BALL_RADIUS;

	if ((ball.y < highest) || (ball.y > lowest)) {
		ball.y = (ball.y < highest) ? highest : lowest;
		ball.dy = -ball.dy;
		playSound(tick_sound);
	}
}

// Only on the paddle the ball comes to, so it never bounces twice on one.
static void
bounceOnPaddles(void)
{
	const int side = (ball.dx < 0) ? LEFT : RIGHT;
	const Rectangle paddle = paddles[side];

	if (checkCollisionCircleRectangle(ball.x, ball.y, BALL_RADIUS, paddle)) {
		ball.x = (side == LEFT) ? (paddle.x + paddle.width + BALL_RADIUS) : (paddle.x - 1 - BALL_RADIUS);
		ball.dx = -ball.dx;
		ball.dy = (ball.y - (paddle.y + (PADDLE_HEIGHT / 2))) / HIT_DIVISOR;
		playSound(tick_sound);
	}
}

static void
scorePoint(int side)
{
	score[side]++;
	playSound(point_sound);
	if (score[side] == SCORE_TO_WIN) {
		setScene(&end);
	}
	// The one who lost the point receives the next serve.
	serveTo((side == LEFT) ? RIGHT : LEFT);
}

static void
matchUpdate(void)
{
	playPaddle(LEFT, ACTION_LEFT_UP, ACTION_LEFT_DOWN);
	if (isPlayerConnected(2)) {
		playPaddle(RIGHT, ACTION_RIGHT_UP, ACTION_RIGHT_DOWN);
	} else {
		playComputer();
	}

	if (serve > 0) {
		serve--;
		return;
	}

	ball.x += ball.dx;
	ball.y += ball.dy;
	bounceOnWalls();
	bounceOnPaddles();

	if (ball.x < -BALL_RADIUS) {
		scorePoint(RIGHT);
	} else if (ball.x >= GAME_WIDTH + BALL_RADIUS) {
		scorePoint(LEFT);
	}
}

static void
drawScore(int side, int x)
{
	const char text[] = { (char)('0' + score[side]), '\0' };

	drawText(text, x, SCORE_Y, COLOR_WHITE);
}

static void
drawCourt(void)
{
	clearBackground(COLOR_BLACK);
	drawRectangle(0, COURT_TOP - COURT_LINE, GAME_WIDTH, COURT_LINE, COLOR_GRAY);
	for (int y = COURT_TOP + (NET_STEP - NET_HEIGHT) / 2; y < GAME_HEIGHT; y += NET_STEP) {
		drawRectangle((GAME_WIDTH - NET_WIDTH) / 2, y, NET_WIDTH, NET_HEIGHT, COLOR_GRAY);
	}
	drawScore(LEFT, (GAME_WIDTH / 2) - SCORE_DISTANCE - LETTER_SIDE);
	drawScore(RIGHT, (GAME_WIDTH / 2) + SCORE_DISTANCE);
}

static void
matchDraw(void)
{
	drawCourt();
	drawRectangle((GAME_WIDTH / 2) - (serve * SERVE_DOTS / 2), SERVE_Y, serve * SERVE_DOTS, SERVE_HEIGHT,
	    COLOR_YELLOW);
	for (int side = LEFT; side < SIDES; side++) {
		drawRectangle(paddles[side].x, paddles[side].y, paddles[side].width, paddles[side].height,
		    (side == LEFT) ? COLOR_CYAN : COLOR_ORANGE);
	}
	drawCircle(ball.x, ball.y, BALL_RADIUS, COLOR_WHITE);
}

static void
endUpdate(void)
{
	if (isActionPressed(ACTION_START)) {
		setScene(&title);
	}
}

static void
endDraw(void)
{
	drawCourt();
	drawCentered((score[LEFT] > score[RIGHT]) ? "LEFT WINS" : "RIGHT WINS", TITLE_Y, COLOR_YELLOW);
	drawCentered("PRESS START", START_Y, COLOR_WHITE);
}
