/**
 *    Name:         functions.h
 *    Description:  The functions of a program, from its ELF's symbol table: the ranges of code the
 *                  crash screen can name.
 *    Version:      0.2.0
 *    Created:      19-11-2026
 *    Modified:     19-11-2026
 *                  21-12-2026 (0.2.0: an overlay's functions are left out, #905)
 *    Author:       Sebastian Toyos
 */

#ifndef SATSYM_FUNCTIONS_H
#define SATSYM_FUNCTIONS_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "elf.h"

// The start of the name saturn.cmake gives an overlay's sections (.overlay.<NAME>.<section>, #905).
#define FUNCTIONS_OVERLAY_PREFIX ".overlay."

typedef struct functions_function {
	uint32_t start;
	uint32_t size;			// never 0
	const char *name;		// inside the ELF's string table: it lives as long as the elf_t
} functions_function_t;

// The functions satsym keeps, sorted by start and not overlapping (functions.c documents the rule).
// *out comes from malloc and the caller frees it; an ELF without functions gives *count 0. On failure
// (no memory) it returns false with a message in error and leaves *out NULL.
bool functions_read(const elf_t *elf, functions_function_t **out, uint32_t *count,
	char *error, size_t error_size);

// Low work RAM's sections (janus.x, #502): LWRAM.BIN's, which a program's binary leaves out as it does the overlays'.
#define FUNCTIONS_LWRAM_PREFIX ".lwram"

// The section a program's binary starts with: the one of code at the lowest address. .uncached is code too, in the
// cache-through addresses, which are above. Not the code the binary leaves out, which saturn.cmake's objcopy -R names: low
// work RAM's sections and the overlays', which in low work RAM are below the program and would take the origin there. NULL
// with no code.
const elf_section_t *functions_origin_section(const elf_t *elf);

#endif
