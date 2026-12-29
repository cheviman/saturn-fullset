/**
 *    Name:         functions.c
 *    Description:  The functions of a program, from its ELF's symbol table: the ranges of code the
 *                  crash screen can name.
 *    Version:      0.3.0
 *    Created:      19-11-2026
 *    Modified:     30-11-2026
 *                  21-12-2026 (0.3.0: an overlay's functions are left out, #905)
 *    Author:       Sebastian Toyos
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "elf.h"
#include "functions.h"

// The rule the crash screen's names come from (a test compares it address by address against
// binutils' readelf):
//
// 1. Candidates: the symbols of elf->symbols with type ELF_STT_FUNC, or ELF_STT_NOTYPE and binding
//    ELF_STB_GLOBAL, whose shndx is a real section (not ELF_SHN_UNDEF, below elf->section_count) and
//    whose section has ELF_SHF_EXECINSTR in its flags. The second kind is assembly with no .type:
//    picolibc's memcpy and memset, whose code went by the name of whatever function came before. An
//    ELF without a symbol table (symbols NULL or symbol_count 0) has no functions. Nor are the ones in
//    a section whose name starts with FUNCTIONS_OVERLAY_PREFIX (#905): a program's overlays share one
//    region's addresses, and which one is there at a crash is the running program's to know, not the
//    table's; one name for all of them would be a guess.
// 2. Sort the candidates by: value (ascending); then ELF_STT_FUNC first; then binding rank (ELF_STB_GLOBAL 0, ELF_STB_WEAK 1,
//    ELF_STB_LOCAL 2, any other binding 3); then name (strcmp, ascending); then size (ascending);
//    then shndx (ascending).
// 3. Keep one per address: of the candidates with the same value, the first one in that order. And
//    drop the ELF_STT_NOTYPE ones below the end (value + size) of an ELF_STT_FUNC one kept before
//    them: a label inside a function that has a size.
// 4. For each kept candidate, in order, with "next" being the kept candidate after it (if any) and
//    "section end" being its section's addr + size:
//    - if its size is 0: its size runs to next's value when next exists, is in the same section
//      (same shndx) and next's value <= section end; otherwise to the section end. If that end is
//      not above its value, the size stays 0.
//    - if next exists and value + size > next's value: size = next's value - value (a function is
//      cut where the next one starts).
//    - if the size is still 0, the candidate is dropped (note: "next" is always taken from the kept
//      list of step 3, also when that next one is dropped here).
//    Do these sums in uint64_t so nothing wraps.
// 5. The name loses one leading '_' (the SH-2 toolchain puts one in front of every C name):
//    name + 1 when name[0] == '_'.
//
// The result is sorted by start and not overlapping by construction.

typedef struct functions_candidate {
	uint32_t value;
	uint32_t size;
	uint8_t type;
	uint8_t bind;
	uint16_t shndx;
	const char *name;
} functions_candidate_t;

static int functions_bind_rank(uint8_t bind) {
	switch (bind) {
	case ELF_STB_GLOBAL:
		return 0;
	case ELF_STB_WEAK:
		return 1;
	case ELF_STB_LOCAL:
		return 2;
	default:
		return 3;
	}
}

static int functions_cmp(const void *a, const void *b) {
	const functions_candidate_t *x = (const functions_candidate_t *)a;
	const functions_candidate_t *y = (const functions_candidate_t *)b;

	if (x->value < y->value)
		return -1;
	if (x->value > y->value)
		return 1;

	if (x->type != y->type)
		return (x->type == ELF_STT_FUNC) ? -1 : 1;

	int rx = functions_bind_rank(x->bind);
	int ry = functions_bind_rank(y->bind);
	if (rx < ry)
		return -1;
	if (rx > ry)
		return 1;

	int cn = strcmp(x->name, y->name);
	if (cn < 0)
		return -1;
	if (cn > 0)
		return 1;

	if (x->size < y->size)
		return -1;
	if (x->size > y->size)
		return 1;

	if (x->shndx < y->shndx)
		return -1;
	if (x->shndx > y->shndx)
		return 1;

	return 0;
}

bool functions_read(const elf_t *elf, functions_function_t **out, uint32_t *count,
	char *error, size_t error_size) {
	*out = NULL;
	*count = 0u;

	if (elf == NULL || elf->symbols == NULL || elf->symbol_count == 0u)
		return true;

	functions_candidate_t *candidates =
		(functions_candidate_t *)malloc(sizeof(functions_candidate_t) * elf->symbol_count);
	if (candidates == NULL) {
		if (error != NULL && error_size > 0u)
			snprintf(error, error_size, "out of memory");
		return false;
	}

	uint32_t n = 0u;
	for (uint32_t i = 0u; i < elf->symbol_count; i++) {
		const elf_symbol_t *s = &elf->symbols[i];
		if (s->type != ELF_STT_FUNC && !(s->type == ELF_STT_NOTYPE && s->bind == ELF_STB_GLOBAL))
			continue;
		if (s->shndx == ELF_SHN_UNDEF)
			continue;
		if (s->shndx >= elf->section_count)
			continue;
		const elf_section_t *sec = &elf->sections[s->shndx];
		if ((sec->flags & ELF_SHF_EXECINSTR) == 0u)
			continue;
		if (strncmp(sec->name, FUNCTIONS_OVERLAY_PREFIX, sizeof(FUNCTIONS_OVERLAY_PREFIX) - 1u) == 0)
			continue;

		candidates[n].value = s->value;
		candidates[n].size = s->size;
		candidates[n].type = s->type;
		candidates[n].bind = s->bind;
		candidates[n].shndx = s->shndx;
		candidates[n].name = s->name;
		n++;
	}

	if (n == 0u) {
		free(candidates);
		return true;
	}

	qsort(candidates, n, sizeof(functions_candidate_t), functions_cmp);

	// Step 3: keep one per address (the first in sort order for each value), and no label inside a
	// function that has a size.
	uint32_t kept = 0u;
	uint64_t function_end = 0u;
	for (uint32_t i = 0u; i < n; i++) {
		const functions_candidate_t c = candidates[i];
		if (kept > 0u && c.value == candidates[kept - 1u].value)
			continue;
		if (c.type == ELF_STT_NOTYPE && (uint64_t)c.value < function_end)
			continue;
		if (c.type == ELF_STT_FUNC && (uint64_t)c.value + c.size > function_end)
			function_end = (uint64_t)c.value + c.size;
		candidates[kept] = c;
		kept++;
	}

	functions_function_t *result =
		(functions_function_t *)malloc(sizeof(functions_function_t) * kept);
	if (result == NULL) {
		free(candidates);
		if (error != NULL && error_size > 0u)
			snprintf(error, error_size, "out of memory");
		return false;
	}

	uint32_t out_n = 0u;
	for (uint32_t i = 0u; i < kept; i++) {
		const functions_candidate_t *c = &candidates[i];
		const elf_section_t *sec = &elf->sections[c->shndx];
		uint64_t section_end = (uint64_t)sec->addr + (uint64_t)sec->size;

		uint64_t v = (uint64_t)c->value;
		uint64_t sz = (uint64_t)c->size;

		// Step 4a: if size is 0, extend to next's value or section end.
		if (sz == 0u) {
			uint64_t end = section_end;
			if (i + 1u < kept) {
				const functions_candidate_t *next = &candidates[i + 1u];
				if (next->shndx == c->shndx && (uint64_t)next->value <= section_end)
					end = (uint64_t)next->value;
			}
			if (end > v)
				sz = end - v;
		}

		// Step 4b: cut where the next one starts.
		if (i + 1u < kept) {
			const functions_candidate_t *next = &candidates[i + 1u];
			if (v + sz > (uint64_t)next->value)
				sz = (uint64_t)next->value - v;
		}

		// Step 4c: drop if still 0.
		if (sz == 0u)
			continue;

		const char *name = c->name;
		if (name[0] == '_')
			name++;

		result[out_n].start = c->value;
		result[out_n].size = (uint32_t)sz;
		result[out_n].name = name;
		out_n++;
	}

	free(candidates);

	if (out_n == 0u) {
		free(result);
		*out = NULL;
		*count = 0u;
	} else {
		*out = result;
		*count = out_n;
	}

	return true;
}

const elf_section_t *functions_origin_section(const elf_t *elf)
{
	const elf_section_t *origin = NULL;
	uint32_t i;

	for (i = 0; i < elf->section_count; i++) {
		const elf_section_t *sec = &elf->sections[i];

		if (strncmp(sec->name, FUNCTIONS_LWRAM_PREFIX, sizeof(FUNCTIONS_LWRAM_PREFIX) - 1u) == 0 ||
			strncmp(sec->name, FUNCTIONS_OVERLAY_PREFIX, sizeof(FUNCTIONS_OVERLAY_PREFIX) - 1u) == 0)
			continue;
		if ((sec->flags & ELF_SHF_EXECINSTR) != 0u && sec->size > 0 && (origin == NULL || sec->addr < origin->addr))
			origin = sec;
	}
	return origin;
}
