/**
 *    Name:         debug.c
 *    Description:  The DWARF an ELF carries, read whole (debug.h).
 *    Version:      0.1.0
 *    Created:      24-12-2026 (out of satsym.c, for size.c, #692)
 *    Modified:     24-12-2026
 *    Author:       Sebastian Toyos
 */

#include "debug.h"

// A section's bytes; NULL and 0 when the ELF hasn't it or it is empty.
static const uint8_t *section_data(const elf_t *elf, const char *name, size_t *size) {
	const elf_section_t *sec = elf_section_find(elf, name);

	*size = (sec != NULL && sec->data != NULL) ? sec->size : 0;
	return (sec != NULL) ? sec->data : NULL;
}

bool debug_read(const elf_t *elf, dwarf_line_t *lines, dwarf_info_t *info, char *error, size_t error_size) {
	dwarf_info_sections_t s;
	const uint8_t *line;
	size_t line_size;

	line = section_data(elf, ".debug_line", &line_size);
	s.info = section_data(elf, ".debug_info", &s.info_size);
	s.abbrev = section_data(elf, ".debug_abbrev", &s.abbrev_size);
	s.str = section_data(elf, ".debug_str", &s.str_size);
	s.line_str = section_data(elf, ".debug_line_str", &s.line_str_size);
	s.str_offsets = section_data(elf, ".debug_str_offsets", &s.str_offsets_size);
	s.addr = section_data(elf, ".debug_addr", &s.addr_size);
	s.ranges = section_data(elf, ".debug_ranges", &s.ranges_size);
	s.rnglists = section_data(elf, ".debug_rnglists", &s.rnglists_size);
	return dwarf_line_read(lines, line, line_size, s.line_str, s.line_str_size, s.str, s.str_size, error, error_size) &&
		dwarf_info_read(info, &s, lines, error, error_size);
}
