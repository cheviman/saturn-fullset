/**
 *    Name:         state_pack.h
 *    Description:  Packs a program's state on the console, for a saved game that has to fit in the backup memory, and
 *                  unpacks it (#1259): grids of bytes and tables of records, each byte foretold from its neighbours.
 *    Version:      0.1.0
 *    Created:      30-12-2026
 *    Author:       Sebastian Toyos
 *
 *    The program describes its state once, in a function that calls state_pack_grid_code() and
 *    state_pack_records_code() for each piece, and runs it both ways: between state_pack_write_start() and
 *    state_pack_end() it packs what is there, and between state_pack_read_start() and state_pack_end() it puts it back.
 *
 *    The packed bytes are the same on the console and on a PC, whatever its byte order and the size of its long. They
 *    depend on the pieces' order and descriptions: a program that changes them can't read what it packed before, and
 *    state_pack_end() says so.
 *
 *    A state of records alone, or one that is never whole in memory, is save_pack.h's (#1226): quicker, in 53,248 bytes.
 */

/**
 * @file
 * @brief Packs a program's state on the console, for a saved game, and unpacks it: grids of bytes and tables of
 * records (#1259).
 */

#ifndef _STATE_PACK_H_
#define _STATE_PACK_H_

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* As bcl.h: the PC's builds, MSVC among them, have no sys/cdefs.h. */
#ifdef __cplusplus
extern "C" {
#endif

/** @defgroup STATE_PACK State packer */

/** @addtogroup STATE_PACK
 * @{ */

/** The bytes of memory packing or unpacking works in. The program gives them, at any address, and has them back after
 * state_pack_end(). High work RAM is the fastest. */
#define STATE_PACK_WORK_SIZE	(216 * 1024)

/** The other grids a grid can name, at most. */
#define STATE_PACK_OTHERS_MAX	3

/** The bytes a packed state has before its data: what it is, its size, its CRC-32 and the sum of the state. */
#define STATE_PACK_HEADER_SIZE	16

/** A state being packed or unpacked. It lives in the program's work memory. */
typedef struct state_pack state_pack_t;

/** What the bytes of a grid are, which says what foretells them. */
typedef enum state_pack_cells {
	STATE_PACK_CELLS_KINDS = 0,	/**< names of things: tiles, terrains, owners, flags */
	STATE_PACK_CELLS_AMOUNTS	/**< quantities that change little from a cell to the next: traffic, light, heat */
} state_pack_cells_t;

/** A grid of bytes. What isn't set is 0 and has a sense: rows one after another, a byte a cell, kinds, no others. */
typedef struct state_pack_grid {
	uint8_t *cells;		/**< the first cell of the first row */
	uint16_t width;		/**< cells in a row, not 0 */
	uint16_t height;	/**< rows, not 0 */
	uint32_t cell_step;	/**< bytes from a cell to the next one in its row; 0 is 1 */
	uint32_t row_step;	/**< bytes from a row to the next one; 0 is width cells */
	state_pack_cells_t type;	/**< what its bytes are */
	/** Grids that tell something of this one, the one that tells most first, NULL after the last. Each was given to
	 * state_pack_grid_code() before this one, and its width and its height are this one's or a multiple of them. */
	const struct state_pack_grid *others[STATE_PACK_OTHERS_MAX];
} state_pack_grid_t;

/** Starts packing.
 *
 * @param work STATE_PACK_WORK_SIZE bytes.
 * @param to Where the packed state goes.
 * @param room The bytes there: nothing is written past them.
 * @return The state being packed, in work, for the other calls; NULL if room isn't enough for the header.
 *
 * ### Example
 * @code{.c}
 * static uint8_t work[STATE_PACK_WORK_SIZE];
 * static uint8_t packed[28 * 1024];
 * static uint8_t map[64 * 64];
 * static const state_pack_grid_t map_grid = { .cells = map, .width = 64, .height = 64 };
 *
 * state_pack_t * const pack = state_pack_write_start(work, packed, sizeof packed);
 *
 * state_pack_grid_code(pack, &map_grid);
 *
 * const size_t size = state_pack_end(pack); // 0: it didn't fit
 * @endcode
 */
state_pack_t *state_pack_write_start(void *work, void *to, size_t room);

/** Starts unpacking. The packed bytes are checked whole here, before anything of the program's state is written: a
 * damaged one is refused and the state stays as it was. Nothing is read past size.
 *
 * @param work STATE_PACK_WORK_SIZE bytes.
 * @param from What was packed.
 * @param size The bytes there: the packed ones, or more.
 * @return The state being unpacked, in work, for the other calls; NULL if it isn't a packed state or is damaged.
 *
 * ### Example
 * @code{.c}
 * static uint8_t work[STATE_PACK_WORK_SIZE];
 * static uint8_t map[64 * 64];
 * static const state_pack_grid_t map_grid = { .cells = map, .width = 64, .height = 64 };
 * extern uint8_t packed[];	// what the backup memory had
 * extern size_t packed_size;
 *
 * state_pack_t * const pack = state_pack_read_start(work, packed, packed_size);
 *
 * if (pack != NULL) {
 * 	state_pack_grid_code(pack, &map_grid);
 * 	if (state_pack_end(pack) == 0) {
 * 		// packed by a program that describes its state in another way
 * 	}
 * }
 * @endcode
 */
state_pack_t *state_pack_read_start(void *work, const void *from, size_t size);

/** Packs a grid, or puts it back: whichever pack was started for. Packing leaves the grid as it is. A description that
 * breaks the rules of state_pack_grid_t makes state_pack_end() give 0.
 *
 * @param pack The state; NULL does nothing.
 * @param grid The grid.
 *
 * ### Example
 * @code{.c}
 * static uint8_t terrain[128 * 128];
 * static uint8_t building[128 * 128];
 * static uint8_t traffic[64 * 64];
 * static const state_pack_grid_t terrain_grid = { .cells = terrain, .width = 128, .height = 128 };
 * static const state_pack_grid_t building_grid = {
 * 	.cells = building, .width = 128, .height = 128, .others = { &terrain_grid }
 * };
 * static const state_pack_grid_t traffic_grid = {
 * 	.cells = traffic, .width = 64, .height = 64, .type = STATE_PACK_CELLS_AMOUNTS, .others = { &building_grid }
 * };
 *
 * // called to pack and to unpack
 * static void state_code(state_pack_t *pack)
 * {
 * 	state_pack_grid_code(pack, &terrain_grid);
 * 	state_pack_grid_code(pack, &building_grid);
 * 	state_pack_grid_code(pack, &traffic_grid);
 * }
 * @endcode
 */
void state_pack_grid_code(state_pack_t *pack, const state_pack_grid_t *grid);

/** Packs a table of records, or puts it back: whichever pack was started for. Packing leaves the table as it is.
 *
 * @param pack The state; NULL does nothing.
 * @param records The first record, aligned to value_size.
 * @param size The bytes of all of them, a multiple of value_size; 0 does nothing.
 * @param record_size The bytes of one, not 0. A table of one record, or bytes with no records, can say 1.
 * @param value_size 1, 2 or 4: the size of the numbers that a record is made of, so that a PC with the other byte
 *                   order packs the same bytes. 1 for bytes, or where only the console packs and unpacks.
 *
 * ### Example
 * @code{.c}
 * typedef struct {
 * 	uint16_t x, y, health, owner;
 * } unit_t;
 *
 * static unit_t units[150];
 * static int32_t money[12];
 *
 * static void state_code(state_pack_t *pack)
 * {
 * 	state_pack_records_code(pack, units, sizeof units, sizeof(unit_t), sizeof(uint16_t));
 * 	state_pack_records_code(pack, money, sizeof money, sizeof money[0], sizeof money[0]);
 * }
 * @endcode
 */
void state_pack_records_code(state_pack_t *pack, void *records, size_t size, uint32_t record_size,
    uint32_t value_size);

/** Ends packing or unpacking.
 *
 * @param pack The state; NULL gives 0.
 * @return The packed state's bytes, its header among them. 0 when it failed: packing, the room wasn't enough;
 *         unpacking, the state was packed from other pieces, and what is in the program's is no state at all; either
 *         way, a piece's description was wrong.
 *
 * ### Example
 * @code{.c}
 * extern state_pack_t *pack;	// state_pack_write_start()'s, with every piece given
 * const size_t size = state_pack_end(pack);
 *
 * if (size == 0) {
 * 	// it doesn't fit: leave out what the program can work out again, or ask for more room
 * }
 * @endcode
 */
size_t state_pack_end(state_pack_t *pack);

/** @} */

#ifdef __cplusplus
}
#endif

#endif /* _STATE_PACK_H_ */
