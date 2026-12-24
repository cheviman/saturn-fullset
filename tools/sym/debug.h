/**
 *    Name:         debug.h
 *    Description:  The DWARF an ELF carries, read whole: its line programs and its inlined calls and places, from
 *                  the sections dwarf_line.c and dwarf_info.c take one by one.
 *    Version:      0.1.0
 *    Created:      24-12-2026 (out of satsym.c, for size.c, #692)
 *    Modified:     24-12-2026
 *    Author:       Sebastian Toyos
 */

#ifndef SATSYM_DEBUG_H
#define SATSYM_DEBUG_H

#include <stdbool.h>
#include <stddef.h>

#include "dwarf_info.h"
#include "dwarf_line.h"
#include "elf.h"

// Reads both. An ELF without DWARF gives them empty. On failure it returns false with a message in error; the
// caller frees both either way, and has zeroed them.
bool debug_read(const elf_t *elf, dwarf_line_t *lines, dwarf_info_t *info, char *error, size_t error_size);

#endif
