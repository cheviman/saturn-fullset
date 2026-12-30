/**
 *    Name:         game2d_host.c
 *    Description:  libgame2d on the PC (#27): the program's options, the frame, the pads from a text file and the trace
 *                  of the game's calls. The game's own main is saturn_main here (saturn_host.cmake renames it)
 *    Version:      0.2.0
 *    Created:      21-12-2026
 *    Modified:     30-12-2026 (0.2.0: endFrame calls sound_frame, #1243)
 *    Author:       Sebastian Toyos
 */

#include <errno.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <input.h>

#include "host-internal.h"

// A line of the input file, longer than any with every button named.
#define LINE_SIZE		256

// A line of the input file: from this frame on, the player holds these buttons.
typedef struct pad_step {
	uint32_t frame;
	int player;
	input_buttons_t held;
} pad_step_t;

static const struct {
	const char *name;
	input_buttons_t button;
} _names[] = {
	{ "RIGHT", BUTTON_RIGHT }, { "LEFT", BUTTON_LEFT }, { "DOWN", BUTTON_DOWN }, { "UP", BUTTON_UP },
	{ "START", BUTTON_START }, { "A", BUTTON_A }, { "B", BUTTON_B }, { "C", BUTTON_C },
	{ "X", BUTTON_X }, { "Y", BUTTON_Y }, { "Z", BUTTON_Z }, { "L", BUTTON_L }, { "R", BUTTON_R }
};
#define NAMES			(sizeof(_names) / sizeof(_names[0]))

game2d_state_t __game2d = { .ready = false };

static FILE *_trace;
static unsigned long _frames_max;
static uint32_t _loads;

static pad_step_t *_steps;
static size_t _steps_count;
static size_t _steps_next;
static input_device_t _pads[GAME_PLAYERS_MAX];
static uint8_t _pads_count = 1;

extern int saturn_main();

void
host_trace(const char *format, ...)
{
	va_list args;

	if (_trace == NULL) {
		return;
	}
	va_start(args, format);
	vfprintf(_trace, format, args);
	va_end(args);
	fputc('\n', _trace);
}

uint32_t
host_load(void)
{
	return ++_loads;
}

static void
_die(const char *path, unsigned int line, const char *what)
{
	fprintf(stderr, "%s:%u: %s\n", path, line, what);
	exit(2);
}

// "A+LEFT" or "-": the buttons; ends the program at a name that isn't one.
static input_buttons_t
_buttons_read(char *text, const char *path, unsigned int line)
{
	input_buttons_t held = 0;

	if (strcmp(text, "-") == 0) {
		return 0;
	}
	for (char *name = strtok(text, "+"); name != NULL; name = strtok(NULL, "+")) {
		size_t i = 0;

		while ((i < NAMES) && (strcmp(name, _names[i].name) != 0)) {
			i++;
		}
		if (i == NAMES) {
			_die(path, line, "not a button (RIGHT LEFT DOWN UP START A B C X Y Z L R, joined by +, or -)");
		}
		held |= _names[i].button;
	}
	return held;
}

static void
_input_read(const char *path)
{
	FILE * const file = fopen(path, "r");
	char text[LINE_SIZE];
	unsigned int line = 0;

	if (file == NULL) {
		fprintf(stderr, "%s: %s\n", path, strerror(errno));
		exit(2);
	}
	while (fgets(text, sizeof(text), file) != NULL) {
		unsigned long frame;
		int player;
		char buttons[LINE_SIZE];
		char more;

		line++;
		text[strcspn(text, "#\r\n")] = '\0';
		if (text[strspn(text, " \t")] == '\0') {
			continue;
		}
		if (sscanf(text, "%lu %d %255s %c", &frame, &player, buttons, &more) != 3) {
			_die(path, line, "not <frame> <player> <buttons>");
		}
		if ((player < 1) || (player > GAME_PLAYERS_MAX)) {
			_die(path, line, "a player outside 1..GAME_PLAYERS_MAX");
		}
		if ((_steps_count > 0) && (frame < _steps[_steps_count - 1].frame)) {
			_die(path, line, "a frame before the line above's");
		}

		pad_step_t * const steps = realloc(_steps, (_steps_count + 1) * sizeof(*_steps));

		if (steps == NULL) {
			_die(path, line, "no memory");
		}
		_steps = steps;
		_steps[_steps_count].frame = (uint32_t)frame;
		_steps[_steps_count].player = player;
		_steps[_steps_count].held = _buttons_read(buttons, path, line);
		_steps_count++;
		// The players the file names have a pad, and those before them.
		if (player > _pads_count) {
			_pads_count = (uint8_t)player;
		}
	}
	fclose(file);
}

// The pads as this frame finds them, and what changed since the last one: input.h's held, pressed and released. true:
// input.h's, the devices were collected.
bool
input_update(void)
{
	input_buttons_t before[GAME_PLAYERS_MAX];

	for (uint8_t i = 0; i < _pads_count; i++) {
		before[i] = _pads[i].held;
	}
	while ((_steps_next < _steps_count) && (_steps[_steps_next].frame <= __game2d.frame)) {
		_pads[_steps[_steps_next].player - 1].held = _steps[_steps_next].held;
		_steps_next++;
	}
	for (uint8_t i = 0; i < _pads_count; i++) {
		_pads[i].kind = INPUT_KIND_PAD;
		_pads[i].port = 1;
		_pads[i].connector = i;
		_pads[i].pressed = _pads[i].held & ~before[i];
		_pads[i].released = before[i] & ~_pads[i].held;
	}
	return true;
}

uint8_t
input_count(void)
{
	return _pads_count;
}

const input_device_t *
input_get(uint8_t index)
{
	return (index < _pads_count) ? &_pads[index] : NULL;
}

void
initGame(void)
{
	assert(!__game2d.ready && "initGame: called twice");

	__game2d.ready = true;
	__game2d.sync = FRAME_SYNC_LIST;
	input_update();
	host_trace("initGame");
}

void
endFrame(void)
{
	GAME2D_READY("endFrame");
	assert(!__game2d.camera_on && "endFrame: beginCamera without endCamera");

	__game2d.frame++;
	host_trace("endFrame %u", (unsigned int)__game2d.frame);
	if (__game2d.frame >= _frames_max) {
		// A game never returns: the run ends here, and with it what the program left for atexit.
		exit(0);
	}
	input_update();
	if (__game2d.sound_frame != NULL) {
		__game2d.sound_frame();
	}
}

unsigned int
getFrameCount(void)
{
	return __game2d.frame;
}

void
setFrameSync(FrameSync sync)
{
	GAME2D_READY("setFrameSync");
	assert(((sync == FRAME_SYNC_LIST) || (sync == FRAME_SYNC_FIELD)) && "setFrameSync: not a FrameSync");

	__game2d.sync = sync;
	host_trace("setFrameSync %d", (int)sync);
}

static void
_usage(const char *program)
{
	fprintf(stderr, "usage: %s --frames N [--input FILE] [--trace FILE]\n"
	    "  --frames N    ends the game after N frames (endFrame calls)\n"
	    "  --input FILE  the pads: lines of <frame> <player> <buttons>, from that frame on the player holds them;\n"
	    "                buttons are names joined by + (A+LEFT), or - for none\n"
	    "  --trace FILE  writes a line for each call that draws, plays or loads; - is the standard output\n", program);
	exit(2);
}

int
main(int argc, char **argv)
{
	for (int i = 1; i < argc; i += 2) {
		if (i + 1 >= argc) {
			_usage(argv[0]);
		}
		const char * const value = argv[i + 1];

		if (strcmp(argv[i], "--frames") == 0) {
			char *end;

			_frames_max = strtoul(value, &end, 10);
			if ((*end != '\0') || (value[0] == '-')) {
				_usage(argv[0]);
			}
		} else if (strcmp(argv[i], "--input") == 0) {
			_input_read(value);
		} else if (strcmp(argv[i], "--trace") == 0) {
			_trace = (strcmp(value, "-") == 0) ? stdout : fopen(value, "wb");
			if (_trace == NULL) {
				fprintf(stderr, "%s: %s\n", value, strerror(errno));
				return 2;
			}
		} else {
			_usage(argv[0]);
		}
	}
	if (_frames_max == 0) {
		_usage(argv[0]);
	}
	saturn_main();
	return 0;
}
