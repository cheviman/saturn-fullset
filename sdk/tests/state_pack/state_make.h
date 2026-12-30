/**
 *    Name:         state_make.h
 *    Description:  The state that sdk/tests/state_pack packs on the console and on the PC (#1259), made from a seed by
 *                  integers alone: a game's map of 128x128 in eight grids, 128 KB, and beside them three grids of
 *                  amounts and two tables of records.
 *    Version:      0.1.0
 *    Created:      30-12-2026
 *    Author:       Sebastian Toyos
 *
 *    The eight grids stand for the ones of #1259's port, with what makes them cost what they cost there: heights in
 *    steps, terrain that follows from them, water, blocks of zones between streets, buildings of 1 to 3 cells a side
 *    chosen at random inside a zone, flags that follow from the others with exceptions, and pipes. state_pack.py prints how
 *    many bytes they take, to hold beside the port's.
 */

#ifndef STATE_MAKE_H
#define STATE_MAKE_H

#include <stdint.h>
#include <string.h>

#include "state_pack.h"

#define MAP_SIDE	128
#define MAP_CELLS	(MAP_SIDE * MAP_SIDE)
#define HALF_SIDE	64
#define QUARTER_SIDE	32
#define UNITS		150
#define LEDGER		1200
#define STREET		6	// a street every so many cells

typedef struct {
	uint16_t x;
	uint16_t y;
	uint16_t health;
	uint16_t owner;
} unit_t;

// The first eight are the map's 128 KB, one after another.
typedef struct {
	uint8_t height[MAP_CELLS];
	uint8_t terrain[MAP_CELLS];
	uint8_t water[MAP_CELLS];
	uint8_t zone[MAP_CELLS];
	uint8_t building[MAP_CELLS];
	uint8_t flags[MAP_CELLS];
	uint8_t pipes[MAP_CELLS];
	uint8_t label[MAP_CELLS];
	uint8_t traffic[HALF_SIDE * HALF_SIDE];
	uint8_t smoke[HALF_SIDE * HALF_SIDE];
	uint8_t growth[QUARTER_SIDE * QUARTER_SIDE];
	unit_t units[UNITS];
	int32_t ledger[LEDGER];
} state_t;

#define MAP_BYTES	(8 * MAP_CELLS)

static uint32_t _make_seed;

static uint32_t
_make_random(uint32_t limit)
{
	_make_seed = (_make_seed * 1664525U) + 1013904223U;
	return (_make_seed >> 16) % limit;
}

static void
_state_heights(state_t *state)
{
	// Hills: cones cut to steps.
	for (uint32_t hill = 0; hill < 40; hill++) {
		const int32_t x = (int32_t)_make_random(MAP_SIDE);
		const int32_t y = (int32_t)_make_random(MAP_SIDE);
		const int32_t top = 3 + (int32_t)_make_random(9);
		const int32_t slope = 2 + (int32_t)_make_random(4);

		for (int32_t row = 0; row < MAP_SIDE; row++) {
			for (int32_t column = 0; column < MAP_SIDE; column++) {
				const int32_t dx = (column > x) ? (column - x) : (x - column);
				const int32_t dy = (row > y) ? (row - y) : (y - row);
				const int32_t far = (dx > dy) ? (dx + (dy / 2)) : (dy + (dx / 2));
				const int32_t level = 4 + top - (far / slope);
				uint8_t * const height = &state->height[(row * MAP_SIDE) + column];

				if (level > *height) {
					*height = (uint8_t)level;
				}
			}
		}
	}
}

static uint32_t
_make_height(const state_t *state, uint32_t row, uint32_t column)
{
	row = (row < MAP_SIDE) ? row : (MAP_SIDE - 1);
	column = (column < MAP_SIDE) ? column : (MAP_SIDE - 1);
	return state->height[(row * MAP_SIDE) + column];
}

static void
_state_ground(state_t *state)
{
	for (uint32_t row = 0; row < MAP_SIDE; row++) {
		for (uint32_t column = 0; column < MAP_SIDE; column++) {
			const uint32_t at = (row * MAP_SIDE) + column;
			const uint32_t here = _make_height(state, row, column);
			uint32_t slope = 0;

			slope |= (_make_height(state, row, column + 1) > here) ? 1 : 0;
			slope |= (_make_height(state, row + 1, column) > here) ? 2 : 0;
			slope |= (_make_height(state, row + 1, column + 1) > here) ? 4 : 0;
			state->water[at] = (here <= 4) ? 1 : 0;
			state->terrain[at] = (uint8_t)(slope | ((here <= 4) ? 0x10 : 0));
		}
	}
}

static void
_state_city(state_t *state)
{
	uint8_t kinds[(MAP_SIDE / STREET) + 1];

	for (uint32_t row = 0; row < MAP_SIDE; row++) {
		if ((row % STREET) == 0) {
			for (uint32_t i = 0; i < sizeof kinds; i++) {
				kinds[i] = (uint8_t)((_make_random(4) == 0) ? 0 : (1 + _make_random(6)));
			}
		}
		for (uint32_t column = 0; column < MAP_SIDE; column++) {
			const uint32_t at = (row * MAP_SIDE) + column;
			const bool street = (row % STREET) == 0 || (column % STREET) == 0;

			if (state->water[at] != 0 || (state->terrain[at] & 7) != 0) {
				// Trees where nothing is built.
				state->building[at] = (uint8_t)((state->water[at] == 0 && _make_random(3) == 0) ?
				    (6 + _make_random(7)) : 0);
			} else if (street) {
				state->building[at] = (uint8_t)(((row % STREET) == 0) ?
				    (((column % STREET) == 0) ? 0x2B : 0x1D) : 0x1E);
			} else {
				state->zone[at] = kinds[column / STREET];
				if (state->zone[at] == 0 && _make_random(4) == 0) {
					state->building[at] = (uint8_t)(6 + _make_random(7));
				}
			}
		}
	}

	// Buildings of 1 to 3 cells a side, where all of their cells are free and of one zone.
	for (uint32_t row = 0; row < MAP_SIDE; row++) {
		for (uint32_t column = 0; column < MAP_SIDE; column++) {
			const uint32_t zone = state->zone[(row * MAP_SIDE) + column];
			uint32_t side = 1 + _make_random(3);

			if (zone == 0 || state->building[(row * MAP_SIDE) + column] != 0 || _make_random(8) == 0) {
				continue;
			}
			for (uint32_t i = 0; i < (side * side); i++) {
				const uint32_t y = row + (i / side);
				const uint32_t x = column + (i % side);

				if (y >= MAP_SIDE || x >= MAP_SIDE || state->zone[(y * MAP_SIDE) + x] != zone ||
				    state->building[(y * MAP_SIDE) + x] != 0) {
					side = 1;
					break;
				}
			}

			const uint32_t kind = 0x60 + (zone * 12) + ((side - 1) * 4) + _make_random(4);

			for (uint32_t i = 0; i < (side * side); i++) {
				state->building[((row + (i / side)) * MAP_SIDE) + column + (i % side)] = (uint8_t)kind;
			}
		}
	}

	for (uint32_t at = 0; at < MAP_CELLS; at++) {
		const uint32_t building = state->building[at];
		const bool built = building >= 0x60;

		state->flags[at] = (uint8_t)((built ? 0xC0 : 0) | ((built && _make_random(12) != 0) ? 0x20 : 0) |
		    ((state->water[at] != 0) ? 4 : 0));
		state->pipes[at] = (uint8_t)((building == 0x1D || building == 0x1E || building == 0x2B) ?
		    (building - 0x1C) : ((built && _make_random(10) == 0) ? 0x10 : 0));
		state->label[at] = (uint8_t)((_make_random(500) == 0) ? (1 + _make_random(200)) : 0);
	}
}

static void
_state_amounts(state_t *state)
{
	uint32_t level = 40;

	for (uint32_t row = 0; row < HALF_SIDE; row++) {
		for (uint32_t column = 0; column < HALF_SIDE; column++) {
			const uint32_t at = (row * HALF_SIDE) + column;
			const uint32_t building = state->building[(row * 2 * MAP_SIDE) + (column * 2)];
			const uint32_t up = (row != 0) ? state->smoke[at - HALF_SIDE] : 40;

			state->traffic[at] = (uint8_t)((building >= 0x1D && building <= 0x2B) ? (60 + _make_random(24)) : 0);
			level = (level + up + _make_random(9)) / 2;
			level = (level > 2) ? (level - 2) : 0;
			state->smoke[at] = (uint8_t)level;
		}
	}
	for (uint32_t at = 0; at < sizeof state->growth; at++) {
		state->growth[at] = (uint8_t)(100 + _make_random(12));
	}
}

static void
state_make(state_t *state, uint32_t seed)
{
	(void)memset(state, 0, sizeof *state);
	_make_seed = seed;
	(void)memset(state->height, 4, sizeof state->height);
	_state_heights(state);
	_state_ground(state);
	_state_city(state);
	_state_amounts(state);
	for (uint32_t i = 0; i < UNITS; i++) {
		if (i < 90) {
			state->units[i].x = (uint16_t)_make_random(MAP_SIDE * 16);
			state->units[i].y = (uint16_t)_make_random(MAP_SIDE * 16);
			state->units[i].health = (uint16_t)(1000 - (_make_random(4) * 100));
			state->units[i].owner = (uint16_t)_make_random(3);
		}
	}
	// Money of a hundred years by months: steps up and down of one number.
	int32_t money = 20000;

	for (uint32_t i = 0; i < LEDGER; i++) {
		money += (int32_t)_make_random(900) - 420;
		state->ledger[i] = money;
	}
}

// The map alone, or all of it: packs, or puts back.
static void
state_code(state_pack_t *pack, state_t *state, bool whole)
{
	const state_pack_grid_t height = { .cells = state->height, .width = MAP_SIDE, .height = MAP_SIDE };
	const state_pack_grid_t terrain = {
		.cells = state->terrain, .width = MAP_SIDE, .height = MAP_SIDE, .others = { &height }
	};
	const state_pack_grid_t water = {
		.cells = state->water, .width = MAP_SIDE, .height = MAP_SIDE, .others = { &terrain, &height }
	};
	const state_pack_grid_t zone = {
		.cells = state->zone, .width = MAP_SIDE, .height = MAP_SIDE, .others = { &terrain }
	};
	const state_pack_grid_t building = {
		.cells = state->building, .width = MAP_SIDE, .height = MAP_SIDE, .others = { &zone, &terrain }
	};
	const state_pack_grid_t flags = {
		.cells = state->flags, .width = MAP_SIDE, .height = MAP_SIDE, .others = { &building, &zone, &terrain }
	};
	const state_pack_grid_t pipes = {
		.cells = state->pipes, .width = MAP_SIDE, .height = MAP_SIDE, .others = { &flags, &building }
	};
	const state_pack_grid_t label = {
		.cells = state->label, .width = MAP_SIDE, .height = MAP_SIDE, .others = { &building }
	};
	const state_pack_grid_t traffic = {
		.cells = state->traffic, .width = HALF_SIDE, .height = HALF_SIDE, .type = STATE_PACK_CELLS_AMOUNTS,
		.others = { &building, &zone }
	};
	const state_pack_grid_t smoke = {
		.cells = state->smoke, .width = HALF_SIDE, .height = HALF_SIDE, .type = STATE_PACK_CELLS_AMOUNTS,
		.others = { &building, &traffic }
	};
	const state_pack_grid_t growth = {
		.cells = state->growth, .width = QUARTER_SIDE, .height = QUARTER_SIDE, .type = STATE_PACK_CELLS_AMOUNTS
	};

	state_pack_grid_code(pack, &height);
	state_pack_grid_code(pack, &terrain);
	state_pack_grid_code(pack, &water);
	state_pack_grid_code(pack, &zone);
	state_pack_grid_code(pack, &building);
	state_pack_grid_code(pack, &flags);
	state_pack_grid_code(pack, &pipes);
	state_pack_grid_code(pack, &label);
	if (whole) {
		state_pack_grid_code(pack, &traffic);
		state_pack_grid_code(pack, &smoke);
		state_pack_grid_code(pack, &growth);
		state_pack_records_code(pack, state->units, sizeof state->units, sizeof(unit_t), sizeof(uint16_t));
		state_pack_records_code(pack, state->ledger, sizeof state->ledger, sizeof(int32_t), sizeof(int32_t));
	}
}

#endif /* STATE_MAKE_H */
