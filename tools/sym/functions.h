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

#endif
