/**
 *    Name:         host.c
 *    Description:  liblayer2d's sprite_command (#587) on the PC: reads one operation a line from stdin, calls
 *                  sprite_command.h for it and prints what it gave, for sdk/tests/sprite_command.py to compare with
 *                  the header's arithmetic.
 *    Version:      0.1.0
 *    Created:      09-12-2026
 *    Modified:     09-12-2026
 *    Author:       Sebastian Toyos
 *
 *    Every number is decimal, signed or not as its field. An operation that builds a command fills the 16 words
 *    with PATTERN_BASE + w first and prints all 16 after, so a word it shouldn't write shows. The operations, and
 *    what each prints:
 *
 *        texture i width height address size       the table's entry i (nothing)
 *        dot p                                    dot WORD
 *        valid code                               valid 0|1
 *        zoom ctrl otherwise                      zoom CODE
 *        size size scale                          size WORD
 *        inside L T R B LX LY MX MY x y           inside 0|1      (x and y 64-bit)
 *        corners_inside L T R B LX LY MX MY xa ya xb yb xc yc xd yd       inside 0|1
 *        turned_inside L T R B LX LY MX MY xa ya ... yd (64-bit)          inside 0|1
 *        table w0 ... w14                         words W0 ... W15
 *        character LOOK                           words ...       LOOK: texture draw_mode color gouraud ctrl
 *        corners LOOK xa ya xb yb xc yc xd yd     words ...
 *        scaled LOOK x y scale_x scale_y otherwise                words ...
 *        turned LOOK rule zoom start xa ya ... yd (64-bit)        words ...
 *        zoom_start zoom w0 ... w15               words ...
 */

#include <inttypes.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "sprite_command.h"

// What a command's words hold before the call: word w is PATTERN_BASE + w (sprite_command.py's).
#define PATTERN_BASE	0xA500
#define TABLE_WORDS	16
#define TEXTURES	8
#define LINE_BYTES	1024
#define FIELDS_MAX	32
#define LIMITS_FIELDS	8
#define LOOK_FIELDS	5

static sprite_command_texture_t _table[TEXTURES];

static int64_t _field[FIELDS_MAX];
static int _fields;

static void
_pattern(uint16_t *command)
{
	for (uint32_t w = 0; w < TABLE_WORDS; w++) {
		command[w] = (uint16_t)(PATTERN_BASE + w);
	}
}

static void
_words(const uint16_t *command)
{
	printf("words");
	for (uint32_t w = 0; w < TABLE_WORDS; w++) {
		printf(" %04X", command[w]);
	}
	printf("\n");
}

static sprite_command_limits_t
_limits(int first)
{
	return (sprite_command_limits_t){
		.left = (int16_t)_field[first],
		.top = (int16_t)_field[first + 1],
		.right = (int16_t)_field[first + 2],
		.bottom = (int16_t)_field[first + 3],
		.local_x = (int16_t)_field[first + 4],
		.local_y = (int16_t)_field[first + 5],
		.margin_x = (uint16_t)_field[first + 6],
		.margin_y = (uint16_t)_field[first + 7]
	};
}

static sprite_command_look_t
_look(int first)
{
	return (sprite_command_look_t){
		.texture = (uint16_t)_field[first],
		.draw_mode = (uint16_t)_field[first + 1],
		.color = (uint16_t)_field[first + 2],
		.gouraud = (uint16_t)_field[first + 3],
		.ctrl = (uint16_t)_field[first + 4]
	};
}

static void
_fine_corners(int first, sprite_turn_fine_corner_t *corners)
{
	for (int k = 0; k < VDP1_CORNERS_COUNT; k++) {
		corners[k].x = _field[first + 2 * k];
		corners[k].y = _field[first + 2 * k + 1];
	}
}

static void
_corners32(int first, int32_t *corners)
{
	for (int k = 0; k < VDP1_CORNERS_COUNT * VDP1_CORNERS_WORDS; k++) {
		corners[k] = (int32_t)_field[first + k];
	}
}

int
main(void)
{
	char line[LINE_BYTES];

	while (fgets(line, sizeof(line), stdin) != NULL) {
		char *op = strtok(line, " \r\n");

		if (op == NULL) {
			continue;
		}
		_fields = 0;
		for (char *t = strtok(NULL, " \r\n"); (t != NULL) && (_fields < FIELDS_MAX); t = strtok(NULL, " \r\n")) {
			_field[_fields++] = strtoll(t, NULL, 10);
		}

		uint16_t command[TABLE_WORDS];
		_pattern(command);

		if (strcmp(op, "texture") == 0) {
			_table[_field[0]] = (sprite_command_texture_t){ (uint16_t)_field[1], (uint16_t)_field[2],
			    (uint16_t)_field[3], (uint16_t)_field[4] };
		} else if (strcmp(op, "dot") == 0) {
			printf("dot %04X\n", sprite_command_dot((int32_t)_field[0]));
		} else if (strcmp(op, "valid") == 0) {
			printf("valid %d\n", sprite_command_zoom_point_valid((uint32_t)_field[0]) ? 1 : 0);
		} else if (strcmp(op, "zoom") == 0) {
			printf("zoom %" PRIX32 "\n", sprite_command_zoom_point((uint16_t)_field[0], (uint32_t)_field[1]));
		} else if (strcmp(op, "size") == 0) {
			printf("size %04X\n", sprite_command_scaled_size((uint16_t)_field[0], (int32_t)_field[1]));
		} else if (strcmp(op, "inside") == 0) {
			const sprite_command_limits_t limits = _limits(0);

			printf("inside %d\n", sprite_command_inside(&limits, _field[LIMITS_FIELDS], _field[LIMITS_FIELDS + 1])
			    ? 1 : 0);
		} else if (strcmp(op, "corners_inside") == 0) {
			const sprite_command_limits_t limits = _limits(0);
			int32_t corners[VDP1_CORNERS_COUNT * VDP1_CORNERS_WORDS];

			_corners32(LIMITS_FIELDS, corners);
			printf("inside %d\n", sprite_command_corners_inside(&limits, corners) ? 1 : 0);
		} else if (strcmp(op, "turned_inside") == 0) {
			const sprite_command_limits_t limits = _limits(0);
			sprite_turn_fine_corner_t corners[VDP1_CORNERS_COUNT];

			_fine_corners(LIMITS_FIELDS, corners);
			printf("inside %d\n", sprite_command_turned_inside(&limits, corners) ? 1 : 0);
		} else if (strcmp(op, "table") == 0) {
			uint16_t table[SPRITE_COMMAND_READ_WORDS + 1];

			for (int w = 0; w < SPRITE_COMMAND_READ_WORDS; w++) {
				table[w] = (uint16_t)_field[w];
			}
			// A 16th word in the source too: the call must not copy it.
			table[SPRITE_COMMAND_READ_WORDS] = 0x5A5A;
			sprite_command_table_set(command, table);
			_words(command);
		} else if (strcmp(op, "character") == 0) {
			const sprite_command_look_t look = _look(0);

			sprite_command_character_set(command, &look, _table);
			_words(command);
		} else if (strcmp(op, "corners") == 0) {
			const sprite_command_look_t look = _look(0);
			int32_t corners[VDP1_CORNERS_COUNT * VDP1_CORNERS_WORDS];

			_corners32(LOOK_FIELDS, corners);
			sprite_command_corners_set(command, &look, _table, corners);
			_words(command);
		} else if (strcmp(op, "scaled") == 0) {
			const sprite_command_look_t look = _look(0);
			const sprite_command_place_t place = { (int32_t)_field[LOOK_FIELDS], (int32_t)_field[LOOK_FIELDS + 1],
			    (int32_t)_field[LOOK_FIELDS + 2], (int32_t)_field[LOOK_FIELDS + 3] };

			sprite_command_scaled_set(command, &look, _table, &place, (uint32_t)_field[LOOK_FIELDS + 4]);
			_words(command);
		} else if (strcmp(op, "turned") == 0) {
			const sprite_command_look_t look = _look(0);
			sprite_turn_fine_corner_t corners[VDP1_CORNERS_COUNT];

			_fine_corners(LOOK_FIELDS + 3, corners);
			sprite_command_turned_set(command, &look, _table, corners, (sprite_turn_corners_rule_t)_field[LOOK_FIELDS],
			    (uint32_t)_field[LOOK_FIELDS + 1], (sprite_command_start_t)_field[LOOK_FIELDS + 2]);
			_words(command);
		} else if (strcmp(op, "zoom_start") == 0) {
			for (int w = 0; w < TABLE_WORDS; w++) {
				command[w] = (uint16_t)_field[1 + w];
			}
			sprite_command_zoom_start(command, (uint32_t)_field[0]);
			_words(command);
		} else {
			printf("unknown %s\n", op);
			return 1;
		}
	}

	return 0;
}
