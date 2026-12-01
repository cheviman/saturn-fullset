/**
 *    Name:         dwarf_frame.h
 *    Description:  A reader for DWARF's call frame information (.debug_frame, and .eh_frame since #397):
 *                  for each FDE, where the CFA, the return address and r14 are at every address of its range.
 *    Version:      0.2.0
 *    Created:      18-11-2026
 *    Modified:     01-12-2026
 *    Author:       Sebastian Toyos
 */

#ifndef SATSYM_DWARF_FRAME_H
#define SATSYM_DWARF_FRAME_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

// The only registers a stack walk on the SH-2 needs: the CFA's (r15, or r14 when a function keeps a
// frame pointer), the return address (PR, DWARF register 17, named by the CIE) and r14 itself, so a
// frame pointer can be followed into the caller.
typedef struct dwarf_frame_row {
	uint32_t loc;			// the first address this row holds at
	uint8_t cfa_register;
	int32_t cfa_offset;		// CFA = cfa_register + cfa_offset
	bool ra_saved;			// false: still in its register (PR)
	int32_t ra_offset;		// saved at CFA + ra_offset
	bool r14_saved;			// false: unchanged
	int32_t r14_offset;		// saved at CFA + r14_offset
} dwarf_frame_row_t;

typedef struct dwarf_frame_fde {
	uint32_t start;			// initial_location
	uint32_t end;			// initial_location + address_range
	dwarf_frame_row_t *rows;	// the first one at start; a new row only where the CFA, ra or r14 rule changes
	uint32_t row_count;
	bool unsupported;		// a rule the reader doesn't model touched the CFA, ra or r14: no row is trustworthy
} dwarf_frame_fde_t;

typedef struct dwarf_frame {
	dwarf_frame_fde_t *fdes;	// in the order of the section
	uint32_t fde_count;
} dwarf_frame_t;

// Reads every CIE and FDE of .debug_frame (32-bit DWARF, CIE versions 1, 3 and 4, 4-byte addresses).
// On failure it returns false with a message in error and leaves out empty; dwarf_frame_free is safe
// on it either way.
bool dwarf_frame_read(dwarf_frame_t *out, const uint8_t *debug_frame, size_t size,
	char *error, size_t error_size);

// Reads every CIE and FDE of .eh_frame and adds its FDEs after those already in out (#397): what GCC writes for
// libgcc's functions, for assembly with .cfi lines and for C++ with exceptions, which .debug_frame doesn't hold.
// address is the section's (sh_addr): a pc-relative start counts from the address it is stored at. CIE versions 1,
// 3 and 4, augmentations "z" with R, P, L and S, pointers absolute or pc-relative. On failure it returns false with
// a message in error and leaves out empty, what was in it too.
bool dwarf_frame_read_eh(dwarf_frame_t *out, const uint8_t *eh_frame, size_t size, uint32_t address,
	char *error, size_t error_size);
void dwarf_frame_free(dwarf_frame_t *frames);

#endif
