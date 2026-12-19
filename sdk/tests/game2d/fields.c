/**
 *    Name:         fields.c
 *    Description:  The fields probe (#46, #554): the Pong's court and ball, drawn as the Pong draws them, and how many
 *                  fields each frame takes, measured from Janus's VBLANK-IN and VBLANK-OUT callbacks. The console ran
 *                  the Pong at 30 frames a second (08-12-2026, SD folder P-46 pong 904837a), the native at 60: this
 *                  disc says which of Janus's two ways to keep a sync a field more the console takes.
 *                  After FIELDS_MEASURED fields it writes its record (fields_test.h) and shows it on the screen.
 *    Version:      0.2.1
 *    Created:      08-12-2026
 *    Modified:     12-12-2026 (the paddles stay in the court)
 *    Author:       Sebastian Toyos
 *
 *    The two ways (sdk/janus/libjanus/scu/bus/b/vdp/vdp_sync.c, the variable mode libgame2d runs in):
 *    - LATE: the VBLANK-IN handler writes FCM and FCT, and the VDP1 takes them at a point of the V blank the manual
 *      doesn't give (ST-013-R3 4.2, p.38; #554). If that point is before the write, the change comes at the next
 *      blank, CEF still reads 1 at this VBLANK-OUT, and the sync waits a field.
 *    - TVSTAT: _vdp1_change_requested reads TVSTAT's VBLANK right after the write; if it reads 0 there, the change is
 *      taken for one written in the display (#437) and the sync waits a field, though the change came.
 */

#include <stdbool.h>
#include <stdint.h>

#include <game2d.h>
#include <vdp.h>

#include "fields_test.h"

// Run the frame a field late, waiting for a VBLANK-IN before endFrame: every frame takes two fields or more, the
// change asked for in the display, which the counters must see (fields.py).
#ifndef EXTRA_FIELD
#define EXTRA_FIELD 0
#endif

// TVSTAT's VBLANK, bit 3: 1 in the V blank (ST-058-R2 p.21).
#define TVSTAT_VBLANK		0x0008

// The Pong's court and ball (sdk/samples/pong/main.c), so the VDP1 draws what the Pong drew.
#define COURT_TOP		24
#define COURT_LINE		2
#define NET_WIDTH		2
#define NET_HEIGHT		8
#define NET_STEP		16
#define PADDLE_WIDTH		6
#define PADDLE_HEIGHT		36
#define PADDLE_MARGIN		16
#define BALL_RADIUS		3
#define BALL_SPEED		4

// The results' lines: their left edge, the first one's top, and the step down.
#define TEXT_X			8
#define TEXT_Y			40
#define TEXT_STEP		12
// The longest line, with its numbers.
#define LINE_SIZE		48
// Digits of a 32-bit number, and its terminator.
#define NUMBER_SIZE		11
#define DECIMAL_BASE		10

static volatile uint32_t _record_words[FIELDS_RECORD_WORDS];

static volatile bool _measuring;
static volatile bool _in_end_frame;
static volatile bool _asked_pending;

static int _ball_x = GAME_WIDTH / 2;
static int _ball_y = (COURT_TOP + GAME_HEIGHT) / 2;
static int _ball_dx = BALL_SPEED;
static int _ball_dy = 1;

static uint16_t
_vcnt(void)
{
	vdp2_tvmd_extern_latch();

	return vdp2_tvmd_vcount_get();
}

static void
_least_most(uint32_t least, uint32_t most, uint32_t value)
{
	if (value < _record_words[least]) {
		_record_words[least] = value;
	}
	if (value > _record_words[most]) {
		_record_words[most] = value;
	}
}

// After Janus's own VBLANK-IN work for the VDP1, where it asks for the change (vdp_sync.c, _vblank_in_handler).
static void
_vblank_in(void *work)
{
	(void)work;

	if (!_measuring) {
		return;
	}

	const uint16_t tvstat = vdp2_tvmd_tvstat_get();
	const uint16_t vcnt = _vcnt();

	_record_words[FIELDS_W_INS]++;
	if ((tvstat & TVSTAT_VBLANK) == 0) {
		_record_words[FIELDS_W_VBLANK_0]++;
	}
	_least_most(FIELDS_W_VCNT_IN_MIN, FIELDS_W_VCNT_IN_MAX, vcnt);

	if (_in_end_frame) {
		_record_words[FIELDS_W_ASKED]++;
		_asked_pending = true;
	}
}

// After Janus's own VBLANK-OUT work, where the sync ends if the change came.
static void
_vblank_out(void *work)
{
	(void)work;

	if (!_measuring) {
		return;
	}

	const vdp1_transfer_status_t status = vdp1_transfer_status_get();

	_record_words[FIELDS_W_OUTS]++;
	_least_most(FIELDS_W_VCNT_OUT_MIN, FIELDS_W_VCNT_OUT_MAX, _vcnt());
	if (status.cef) {
		_record_words[FIELDS_W_CEF_OUT]++;
	}

	if (_asked_pending) {
		_asked_pending = false;
		if (status.bef) {
			_record_words[FIELDS_W_BEF_OUT]++;
		}
		if (status.cef) {
			_record_words[FIELDS_W_LATE]++;
		} else {
			_record_words[FIELDS_W_ON_TIME]++;
		}
	}
}

static void
_measure_start(void)
{
	for (uint32_t i = 0; i < FIELDS_RECORD_WORDS; i++) {
		_record_words[i] = 0;
	}
	_record_words[FIELDS_W_CONTROL] = EXTRA_FIELD;
	_record_words[FIELDS_W_VCNT_IN_MIN] = UINT32_MAX;
	_record_words[FIELDS_W_VCNT_OUT_MIN] = UINT32_MAX;
	_record_words[FIELDS_W_VCNT_CALL_MIN] = UINT32_MAX;
	_asked_pending = false;
	_measuring = true;
}

// The record in VDP2 VRAM, the magic last.
static void
_record_write(void)
{
	volatile uint32_t * const record = (volatile uint32_t *)VDP2_VRAM_ADDR(FIELDS_RECORD_BANK,
	    FIELDS_RECORD_OFFSET);

	for (uint32_t i = 1; i < FIELDS_RECORD_WORDS; i++) {
		record[i] = _record_words[i];
	}
	record[FIELDS_W_MAGIC] = FIELDS_MAGIC;
}

// The Pong's walls and paddles, without the players: the ball turns at the paddles' faces.
static void
_ball_move(void)
{
	const int left = PADDLE_MARGIN + PADDLE_WIDTH + BALL_RADIUS;
	const int right = GAME_WIDTH - PADDLE_MARGIN - PADDLE_WIDTH - 1 - BALL_RADIUS;
	const int highest = COURT_TOP + BALL_RADIUS;
	const int lowest = GAME_HEIGHT - 1 - BALL_RADIUS;

	_ball_x += _ball_dx;
	_ball_y += _ball_dy;
	if ((_ball_x < left) || (_ball_x > right)) {
		_ball_x = (_ball_x < left) ? left : right;
		_ball_dx = -_ball_dx;
	}
	if ((_ball_y < highest) || (_ball_y > lowest)) {
		_ball_y = (_ball_y < highest) ? highest : lowest;
		_ball_dy = -_ball_dy;
	}
}

// The Pong's matchDraw without the score. Both paddles follow the ball, kept in the court as the Pong's movePaddle
// keeps them: until 0.2.1 they crossed the court's line and went past the screen's last line (Sebas, 08-12-2026 and
// 12-12-2026, on the console).
static void
_court_draw(void)
{
	int paddle_y = _ball_y - (PADDLE_HEIGHT / 2);

	if (paddle_y < COURT_TOP) {
		paddle_y = COURT_TOP;
	}
	if (paddle_y > GAME_HEIGHT - PADDLE_HEIGHT) {
		paddle_y = GAME_HEIGHT - PADDLE_HEIGHT;
	}

	clearBackground(COLOR_BLACK);
	drawRectangle(0, COURT_TOP - COURT_LINE, GAME_WIDTH, COURT_LINE, COLOR_GRAY);
	for (int y = COURT_TOP + (NET_STEP - NET_HEIGHT) / 2; y < GAME_HEIGHT; y += NET_STEP) {
		drawRectangle((GAME_WIDTH - NET_WIDTH) / 2, y, NET_WIDTH, NET_HEIGHT, COLOR_GRAY);
	}
	drawRectangle(PADDLE_MARGIN, paddle_y, PADDLE_WIDTH, PADDLE_HEIGHT, COLOR_CYAN);
	drawRectangle(GAME_WIDTH - PADDLE_MARGIN - PADDLE_WIDTH, paddle_y, PADDLE_WIDTH, PADDLE_HEIGHT, COLOR_ORANGE);
	drawCircle(_ball_x, _ball_y, BALL_RADIUS, COLOR_WHITE);
}

// A number in decimal, at the end of a buffer of NUMBER_SIZE; returns its first digit.
static char *
_decimal(char *buffer, uint32_t value)
{
	char *digit = &buffer[NUMBER_SIZE - 1];

	*digit = '\0';
	do {
		*--digit = (char)('0' + (value % DECIMAL_BASE));
		value /= DECIMAL_BASE;
	} while (value != 0);

	return digit;
}

// "<label> <word> <word>": a label and one or two of the record's words.
static void
_line_draw(int line, const char *label, uint32_t first, int32_t second)
{
	char text[LINE_SIZE];
	char number[NUMBER_SIZE];
	uint32_t at = 0;

	for (const char *c = label; *c != '\0'; c++) {
		text[at++] = *c;
	}
	for (const char *c = _decimal(number, _record_words[first]); *c != '\0'; c++) {
		text[at++] = *c;
	}
	if (second >= 0) {
		text[at++] = ' ';
		for (const char *c = _decimal(number, _record_words[second]); *c != '\0'; c++) {
			text[at++] = *c;
		}
	}
	text[at] = '\0';

	drawText(text, TEXT_X, TEXT_Y + (line * TEXT_STEP), COLOR_WHITE);
}

static void
_results_draw(void)
{
	clearBackground(COLOR_BLACK);
	drawText(EXTRA_FIELD ? "FIELDS PROBE: CONTROL" : "FIELDS PROBE", TEXT_X, TEXT_Y - (2 * TEXT_STEP), COLOR_YELLOW);
	_line_draw(0, "FRAMES ", FIELDS_W_FRAMES, -1);
	_line_draw(1, "VBLANK IN OUT ", FIELDS_W_INS, FIELDS_W_OUTS);
	_line_draw(2, "FRAMES OF 1 FIELD ", FIELDS_W_ONE, -1);
	_line_draw(3, "FRAMES OF 2 FIELDS ", FIELDS_W_TWO, -1);
	_line_draw(4, "FRAMES OF 3+ FIELDS ", FIELDS_W_MORE, -1);
	_line_draw(5, "CHANGES ASKED ", FIELDS_W_ASKED, -1);
	_line_draw(6, "CEF AT OUT 1 0 ", FIELDS_W_LATE, FIELDS_W_ON_TIME);
	_line_draw(7, "CEF 1 AT ANY OUT ", FIELDS_W_CEF_OUT, -1);
	_line_draw(12, "BEF 1 AT OUT AFTER ASK ", FIELDS_W_BEF_OUT, -1);
	_line_draw(8, "VBLANK 0 AT IN ", FIELDS_W_VBLANK_0, -1);
	_line_draw(9, "VCNT AT IN ", FIELDS_W_VCNT_IN_MIN, FIELDS_W_VCNT_IN_MAX);
	_line_draw(10, "VCNT AT OUT ", FIELDS_W_VCNT_OUT_MIN, FIELDS_W_VCNT_OUT_MAX);
	_line_draw(11, "VCNT AT ENDFRAME ", FIELDS_W_VCNT_CALL_MIN, FIELDS_W_VCNT_CALL_MAX);
}

void
main(void)
{
	initGame();

	vdp_sync_vblank_in_set(_vblank_in, NULL);
	vdp_sync_vblank_out_set(_vblank_out, NULL);

	bool done = false;
	uint32_t outs_before = 0;

	while (true) {
		if (done) {
			_results_draw();
		} else {
			_ball_move();
			_court_draw();
		}

		if (EXTRA_FIELD) {
			vdp2_tvmd_vblank_in_next_wait(1);
		}

		if (_measuring) {
			_least_most(FIELDS_W_VCNT_CALL_MIN, FIELDS_W_VCNT_CALL_MAX, _vcnt());
		}
		_in_end_frame = true;
		endFrame();
		_in_end_frame = false;

		if (_measuring) {
			const uint32_t outs = _record_words[FIELDS_W_OUTS];
			const uint32_t fields = outs - outs_before;

			outs_before = outs;
			_record_words[FIELDS_W_FRAMES]++;
			if (fields <= 1) {
				_record_words[FIELDS_W_ONE]++;
			} else if (fields == 2) {
				_record_words[FIELDS_W_TWO]++;
			} else {
				_record_words[FIELDS_W_MORE]++;
			}

			if (_record_words[FIELDS_W_INS] >= FIELDS_MEASURED) {
				_measuring = false;
				_record_write();
				done = true;
			}
		} else if (!done && (getFrameCount() == FIELDS_WARMUP_FRAMES)) {
			outs_before = 0;
			_measure_start();
		}
	}
}
