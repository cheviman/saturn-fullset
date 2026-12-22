/**
 *    Name:         ember_state.c
 *    Description:  EMBER TIDE's play.c as it is, and at the run's end its variables in a file, for sdk/tests/host.py to
 *                  compare with the same variables in the native emulator's work RAM (#27)
 *    Version:      0.1.0
 *    Created:      21-12-2026
 *    Modified:     21-12-2026
 *    Author:       Sebastian Toyos
 */

#include <stdio.h>
#include <stdlib.h>

// play.c's variables are static, so the file that reads them includes it.
#include "play.c"

static FILE *_out;

// A line for a value: its variable, the byte it is at in it, its bytes and what it holds. An int, a short, a bool and
// an enum have the same size and place in a struct for the SH-2's GCC as here, so the emulator's dump is read with
// these numbers.
#define VALUE(variable, value)	fprintf(_out, "%s %d %d %ld\n", #variable, (int)((char *)&(value) - (char *)&(variable)), \
	(int)sizeof(value), (long)(value))
#define EACH(array)		for (size_t i = 0; i < sizeof(array) / sizeof((array)[0]); i++)

#define ANIMATION(variable, value) do {			\
	VALUE(variable, (value).first);			\
	VALUE(variable, (value).count);			\
	VALUE(variable, (value).ticks);			\
	VALUE(variable, (value).loop);			\
	VALUE(variable, (value).elapsed);		\
} while (0)

static void
_state_write(void)
{
	const char * const path = getenv("HOST_STATE");

	if (path == NULL) {
		return;
	}
	_out = fopen(path, "w");
	if (_out == NULL) {
		perror(path);
		_Exit(2);
	}
	VALUE(score, score);
	VALUE(high_score, high_score);
	VALUE(practice, practice);
	VALUE(_stage_frame, _stage_frame);
	VALUE(_scroll, _scroll);
	VALUE(_next_spawn, _next_spawn);
	VALUE(_round, _round);
	VALUE(_kills, _kills);
	VALUE(_paused, _paused);
	VALUE(_random, _random);
	VALUE(_beam_top, _beam_top);
	VALUE(_beam_count, _beam_count);
	VALUE(_moth, _moth.x);
	VALUE(_moth, _moth.y);
	VALUE(_moth, _moth.lives);
	VALUE(_moth, _moth.power);
	VALUE(_moth, _moth.charge);
	VALUE(_moth, _moth.shot_timer);
	VALUE(_moth, _moth.dead);
	VALUE(_moth, _moth.safe);
	ANIMATION(_moth, _moth.flap);
	VALUE(_boss, _boss.state);
	VALUE(_boss, _boss.x);
	VALUE(_boss, _boss.y);
	VALUE(_boss, _boss.hp);
	VALUE(_boss, _boss.timer);
	VALUE(_boss, _boss.flash);
	VALUE(_boss, _boss.arm_angle);
	VALUE(_boss, _boss.beam);
	VALUE(_boss, _boss.beam_lit);
	VALUE(_boss, _boss.beam_slope);
	VALUE(_charged, _charged.alive);
	VALUE(_charged, _charged.x);
	VALUE(_charged, _charged.y);
	ANIMATION(_charged, _charged.animation);
	EACH(_spawn_left) {
		VALUE(_spawn_left, _spawn_left[i]);
	}
	EACH(_sea_lines) {
		VALUE(_sea_lines, _sea_lines[i]);
	}
	EACH(_beam_spans) {
		VALUE(_beam_spans, _beam_spans[i].x);
		VALUE(_beam_spans, _beam_spans[i].width);
	}
	EACH(_bolts) {
		VALUE(_bolts, _bolts[i].alive);
		VALUE(_bolts, _bolts[i].x);
		VALUE(_bolts, _bolts[i].y);
		VALUE(_bolts, _bolts[i].dy);
	}
	EACH(_enemies) {
		VALUE(_enemies, _enemies[i].alive);
		VALUE(_enemies, _enemies[i].kind);
		VALUE(_enemies, _enemies[i].x);
		VALUE(_enemies, _enemies[i].y);
		VALUE(_enemies, _enemies[i].base_y);
		VALUE(_enemies, _enemies[i].hp);
		VALUE(_enemies, _enemies[i].timer);
		VALUE(_enemies, _enemies[i].flash);
	}
	EACH(_bullets) {
		VALUE(_bullets, _bullets[i].alive);
		VALUE(_bullets, _bullets[i].x);
		VALUE(_bullets, _bullets[i].y);
		VALUE(_bullets, _bullets[i].dx);
		VALUE(_bullets, _bullets[i].dy);
	}
	EACH(_items) {
		VALUE(_items, _items[i].alive);
		VALUE(_items, _items[i].x);
		VALUE(_items, _items[i].y);
		VALUE(_items, _items[i].base_y);
		VALUE(_items, _items[i].timer);
	}
	EACH(_explosions) {
		VALUE(_explosions, _explosions[i].alive);
		VALUE(_explosions, _explosions[i].x);
		VALUE(_explosions, _explosions[i].y);
		ANIMATION(_explosions, _explosions[i].animation);
	}
	fclose(_out);
}

__attribute__((__constructor__)) static void
_state_begin(void)
{
	atexit(_state_write);
}
