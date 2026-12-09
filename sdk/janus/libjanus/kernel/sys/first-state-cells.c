/**
 *    Name:         first-state-cells.c
 *    Description:  Janus's cell set (first-state.h, #584): the one copy of the block in a program that copies it
 *    Version:      0.1.0
 *    Created:      09-12-2026
 *    Modified:     09-12-2026
 *    Author:       Sebastian Toyos
 *
 *    Its own object file, so a program that names no cell links none, and one that does holds the block once: the
 *    judge finds it in a disc by its bytes and refuses a disc that holds it twice (#362). Four-aligned, so the copy
 *    reads it a longword at a time.
 */

#include <stdint.h>

#include <sys/first-state.h>

const uint8_t first_state_cells[FIRST_STATE_CELLS_BYTES] __aligned(4) = {
#include "first-state-cells.inc"
};
