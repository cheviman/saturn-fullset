/**
 *    Name:         program-internal.h
 *    Description:  A program in the place of the one that runs, once its bytes are in memory: what the PC link (#1076) and
 *                  program_exec() (#1138) share
 *    Version:      0.1.0
 *    Created:      28-12-2026
 *    Modified:     28-12-2026
 *    Author:       Sebastian Toyos
 */

#ifndef _KERNEL_SYS_PROGRAM_INTERNAL_H_
#define _KERNEL_SYS_PROGRAM_INTERNAL_H_

#include <stdbool.h>
#include <stdint.h>

#include <sys/cdefs.h>

// Bytes to their place, or zeros there. Addresses without their partition's bits.
typedef struct program_move {
	uint32_t to;
	uint32_t from;	// 0 for zeros
	uint32_t size;	// 0 for none
} program_move_t;

// A program's two parts, the zeros between them and what is left for it.
#define PROGRAM_MOVES_MAX	4

// The bytes program_run.c takes at room: program_jump.sx and the moves with the one that ends them.
#define PROGRAM_ROOM_CODE_SIZE	160
#define PROGRAM_ROOM_SIZE	(PROGRAM_ROOM_CODE_SIZE + ((PROGRAM_MOVES_MAX + 1) * 12))

typedef struct program_run {
	program_move_t moves[PROGRAM_MOVES_MAX];
	uint32_t entry;
	// PROGRAM_ROOM_SIZE bytes, 4 bytes aligned, that no move lands on or comes from.
	void *room;
	// The VDP2 goes on showing what it shows.
	bool picture_kept;
} program_run_t;

// Stops what the running program started, does the moves in their order and enters the new program (program_run.c). run may
// be on the stack: it is read before the first move.
extern void __program_run(const program_run_t *run) __noreturn;

#endif /* !_KERNEL_SYS_PROGRAM_INTERNAL_H_ */
