/**
 *    Name:         main.c
 *    Description:  The two-console Pong (#47): each console plays every frame at once with the other player's buttons
 *                  guessed, and rollback puts it right when they come
 *    Version:      0.1.0
 *    Created:      27-12-2026
 *    Modified:     27-12-2026
 *    Author:       Sebastian Toyos
 *
 *    The same disc goes in both consoles. The cable tells who is the left one. A frame is always the same four things: the
 *    network's turn, the packets that came, rollback_frame() with this console's pad, and the drawing of the match as it is.
 *
 *    With NET_PONG_SCRIPT, sdk/tests/net_disc.py's build, the buttons are a script's, and at frame SCRIPT_FRAMES it writes
 *    the sum of an earlier frame's state to the emulator's debug port: both consoles must give the same.
 */

#include <game2d.h>

#include <stdio.h>
#include <string.h>

#ifdef NET_PONG_SCRIPT
#include <cpu/perf.h>
#endif
#include <netinet/in.h>
#include <sys/socket.h>

#include <net.h>
#include <net/rollback.h>

#include "match.h"
#include "point.h"
#include "tick.h"

#define PORT		7001

// The cable's lag is under a frame, and a packet is sent once a frame: 2 would do. The rest is for a frame that is late.
#define GUESS_FRAMES	6
#define DELAY_FRAMES	1

// Both consoles start from the same serve.
#define MATCH_CHANCE	0x5A7U

#define SCORE_Y		8
#define SCORE_DISTANCE	40
#define LETTER_SIDE	8
#define SERVE_Y		60
#define TITLE_Y		80
#define TEXT_Y		130

#ifdef NET_PONG_SCRIPT
#define SCRIPT_FRAMES	700
#define SCRIPT_CHECK	640
#define DEBUG_PORT	0x22100001UL
#define CYCLES_PER_TICK	8
#define REGIONS		(MATCH_REGIONS + 1)
#define STATE_SIZE	(sizeof(match_t) + sizeof(uint32_t))
#else
#define REGIONS		MATCH_REGIONS
#define STATE_SIZE	sizeof(match_t)
#endif

static const SoundAsset tick_asset = SOUND_ASSET(tick, TICK);
static const SoundAsset point_asset = SOUND_ASSET(point, POINT);

static Sound tick_sound;
static Sound point_sound;

static match_t match;
static rollback_t rollback;
static rollback_region_t regions[REGIONS];
static uint32_t states[((GUESS_FRAMES + 1) * STATE_SIZE) / sizeof(uint32_t)];
static uint32_t player;
static int packets;

#ifdef NET_PONG_SCRIPT
// The frames played, in the state as the rest: it goes back too, so step() knows which one it is playing.
static uint32_t script_frame;
// The state after frame SCRIPT_CHECK, written again each time that frame is: by SCRIPT_FRAMES nothing of it is a guess.
static match_t script_state;
static uint32_t script_most;

static void
debugLine(const char *text)
{
	for (; *text != '\0'; text++) {
		*(volatile uint8_t *)DEBUG_PORT = (uint8_t)*text;
	}
	*(volatile uint8_t *)DEBUG_PORT = '\n';
}

// Up for a while, down for another, and the two players not alike.
static uint32_t
buttonsGet(void)
{
	const uint32_t beat = (rollback.frame / (11 + (6 * player))) % 3;

	return (beat == 0) ? INPUT_UP : ((beat == 1) ? INPUT_DOWN : 0);
}

static void
scriptEnd(void)
{
	const rollback_counts_t * const counts = rollback_counts_get(&rollback);
	const uint32_t *longs = (const uint32_t *)&script_state;
	uint32_t sum = 0;
	char text[96];

	for (uint32_t i = 0; i < (sizeof(script_state) / sizeof(uint32_t)); i++) {
		sum = (sum * 31) + longs[i];
	}
	(void)snprintf(text, sizeof(text), "info again %lu returns %lu longest %lu waits %lu", (unsigned long)counts->again,
	    (unsigned long)counts->returns, (unsigned long)counts->longest, (unsigned long)counts->waits);
	debugLine(text);
	(void)snprintf(text, sizeof(text), "cost the longest rollback_frame %lu", (unsigned long)(script_most * CYCLES_PER_TICK));
	debugLine(text);

	net_sci_counts_t sci;
	net_link_counts_t link;

	net_sci_counts_get(&sci);
	net_link_counts_get(&link);
	(void)snprintf(text, sizeof(text), "info frames received %lu damaged %lu, characters overrun %lu framing %lu full %lu",
	    (unsigned long)link.received, (unsigned long)link.damaged, (unsigned long)sci.overruns, (unsigned long)sci.framings,
	    (unsigned long)sci.full);
	debugLine(text);
	debugLine(rollback_apart(&rollback, NULL) ? "FAIL the two came apart" : "ok the two are alike");
	(void)snprintf(text, sizeof(text), "state %08lX after %u frames, %ld to %ld", (unsigned long)sum, SCRIPT_CHECK,
	    (long)script_state.score.points[0], (long)script_state.score.points[1]);
	debugLine(text);
}
#else
static uint32_t
buttonsGet(void)
{
	return ((isPlayerButtonDown(1, BUTTON_UP) ? INPUT_UP : 0) | (isPlayerButtonDown(1, BUTTON_DOWN) ? INPUT_DOWN : 0));
}
#endif

// A frame of the rules. One played again was already heard.
static void
step(void *work __unused, const uint32_t inputs[ROLLBACK_PLAYERS], bool again)
{
	const uint32_t heard = match_step(&match, inputs);

#ifdef NET_PONG_SCRIPT
	script_frame++;
	if (script_frame == SCRIPT_CHECK) {
		script_state = match;
	}
#endif

	if (again) {
		return;
	}
	if ((heard & HEARD_TICK) != 0) {
		playSound(tick_sound);
	}
	if ((heard & HEARD_POINT) != 0) {
		playSound(point_sound);
	}
}

static void
packetSend(void *work __unused, const uint8_t *bytes, uint32_t size)
{
	(void)send(packets, bytes, size, MSG_DONTWAIT);
}

static void
packetsReceive(void)
{
	uint8_t bytes[ROLLBACK_PACKET_SIZE];
	ssize_t size;

	while ((size = recv(packets, bytes, sizeof(bytes), MSG_DONTWAIT)) > 0) {
		(void)rollback_receive(&rollback, bytes, (uint32_t)size);
	}
}

static void
matchBegin(void)
{
	player = (net_link_end_get() == NET_LINK_END_FIRST) ? 0 : 1;

	struct sockaddr_in address;

	(void)memset(&address, 0, sizeof(address));
	address.sin_family = AF_INET;
	address.sin_port = htons(PORT);

	packets = socket(AF_INET, SOCK_DGRAM, 0);
	(void)bind(packets, (const struct sockaddr *)&address, sizeof(address));
	address.sin_addr.s_addr = htonl((player == 0) ? NET_LINK_ADDRESS_SECOND : NET_LINK_ADDRESS_FIRST);
	(void)connect(packets, (const struct sockaddr *)&address, sizeof(address));

	match_start(&match, MATCH_CHANCE);
	match_regions(&match, regions);
#ifdef NET_PONG_SCRIPT
	regions[MATCH_REGIONS] = (rollback_region_t){&script_frame, sizeof(script_frame)};
#endif

	const rollback_config_t config = {
		.regions = regions,
		.regions_count = REGIONS,
		.memory = states,
		.memory_size = sizeof(states),
		.frames = GUESS_FRAMES,
		.delay = DELAY_FRAMES,
		.player = player,
		.step = step,
		.send = packetSend
	};

	(void)rollback_start(&rollback, &config);
}

static void
drawCentered(const char *text, int y, Color color)
{
	drawText(text, (GAME_WIDTH - measureText(text)) / 2, y, color);
}

static void
matchDraw(void)
{
	clearBackground(COLOR_BLACK);
	drawRectangle(0, COURT_TOP - 2, COURT_WIDTH, 2, COLOR_GRAY);
	drawRectangle((COURT_WIDTH / 2) - match.court.serve, SERVE_Y, match.court.serve * 2, 4, COLOR_YELLOW);

	for (uint32_t i = 0; i < PLAYERS; i++) {
		const char text[] = {(char)('0' + match.score.points[i]), '\0'};

		drawText(text, (i == 0) ? ((COURT_WIDTH / 2) - SCORE_DISTANCE - LETTER_SIDE) : ((COURT_WIDTH / 2) + SCORE_DISTANCE),
		    SCORE_Y, (i == player) ? COLOR_YELLOW : COLOR_WHITE);
		drawRectangle(match_paddle_x(i), match.court.paddles[i], PADDLE_WIDTH, PADDLE_HEIGHT,
		    (i == 0) ? COLOR_CYAN : COLOR_ORANGE);
	}
	drawCircle(match.court.ball_x, match.court.ball_y, BALL_RADIUS, COLOR_WHITE);

	if (match.score.over > 0) {
		drawCentered((match.score.points[0] > match.score.points[1]) ? "LEFT WINS" : "RIGHT WINS", TITLE_Y, COLOR_YELLOW);
	}
	if (rollback_apart(&rollback, NULL)) {
		drawCentered("THE TWO MATCHES CAME APART", TEXT_Y, COLOR_RED);
	} else if (!net_link_up()) {
		drawCentered("THE CABLE IS OUT", TEXT_Y, COLOR_RED);
	}
}

void
main(void)
{
	initGame();
	tick_sound = loadSound(&tick_asset);
	point_sound = loadSound(&point_asset);

	const net_link_config_t config = {.serial = net_sci_open(NULL)};

	(void)net_link_open(&config);
	while (!net_link_up()) {
		net_poll();
		clearBackground(COLOR_BLACK);
		drawCentered("PONG", TITLE_Y, COLOR_YELLOW);
		drawCentered("WAITING FOR THE OTHER CONSOLE", TEXT_Y, COLOR_WHITE);
		endFrame();
	}

	matchBegin();

	while (true) {
		net_poll();
		packetsReceive();
#ifdef NET_PONG_SCRIPT
		if (rollback.frame == SCRIPT_FRAMES) {
			scriptEnd();
			// The other end still needs this one's last buttons.
			for (uint32_t i = 0; i < 60; i++) {
				(void)rollback_frame(&rollback, 0);
				net_poll();
				packetsReceive();
				endFrame();
			}
			debugLine("end");
			while (true) {
			}
		}

		const uint32_t start = cpu_perf_count_get();

		(void)rollback_frame(&rollback, buttonsGet());

		const uint32_t ticks = cpu_perf_count_get() - start;

		script_most = (ticks > script_most) ? ticks : script_most;
#else
		(void)rollback_frame(&rollback, buttonsGet());
#endif
		matchDraw();
		endFrame();
	}
}
