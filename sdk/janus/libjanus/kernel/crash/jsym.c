/**
 *    Name:         jsym.c
 *    Description:  Reads the crash screen's symbol table (jsym.h), on the Saturn and in satsym.
 *    Version:      0.3.1
 *    Created:      18-11-2026
 *    Modified:     23-12-2026 (0.3.1: MSVC's C4701 on call, #978);
 *                  02-12-2026 (#398: the inlined calls)
 *    Author:       Sebastian Toyos
 */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "jsym.h"

// The crash handler reads memory the crashed program may have overwritten, so every read is
// bounded; nothing from the C library, whose state a crash can't trust.

typedef struct cursor {
	const uint8_t *p;
	const uint8_t *end;
	bool bad;
} cursor_t;

// Big-endian reads assembled from bytes; the table may sit unaligned and the SH-2 faults on a
// misaligned 32-bit read.
static uint16_t be16(const uint8_t *p) {
	return (uint16_t)(((uint16_t)p[0] << 8) | (uint16_t)p[1]);
}

static uint32_t be32(const uint8_t *p) {
	return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | (uint32_t)p[3];
}

#define FNV_OFFSET	0x811C9DC5u
#define FNV_PRIME	0x01000193u

uint32_t jsym_sum(const void *table, uint32_t size) {
	const uint8_t *p = (const uint8_t *)table;
	uint32_t sum = FNV_OFFSET;
	for (uint32_t i = 0u; i < size; i++)
		sum = (sum ^ p[i]) * FNV_PRIME;
	return sum;
}

// ULEB128 into uint32_t: more than 5 bytes, or past end, sets bad (never read past end).
static uint32_t uleb128(cursor_t *c) {
	uint32_t value = 0u;
	uint32_t shift = 0u;
	for (;;) {
		if (c->bad || c->p >= c->end) {
			c->bad = true;
			return 0u;
		}
		uint8_t byte = *c->p++;
		value |= (uint32_t)(byte & 0x7Fu) << shift;
		if ((byte & 0x80u) == 0u)
			break;
		shift += 7u;
		if (shift >= 32u) {
			c->bad = true;
			return 0u;
		}
	}
	return value;
}

// SLEB128 into int32_t: more than 5 bytes, or past end, sets bad (never read past end).
static int32_t sleb128(cursor_t *c) {
	uint32_t value = 0u;
	uint32_t shift = 0u;
	for (;;) {
		if (c->bad || c->p >= c->end) {
			c->bad = true;
			return 0;
		}
		uint8_t byte = *c->p++;
		value |= (uint32_t)(byte & 0x7Fu) << shift;
		if ((byte & 0x80u) == 0u)
			break;
		shift += 7u;
		if (shift >= 32u) {
			c->bad = true;
			return 0;
		}
	}
	// The sign bit is the top bit of the last 7-bit group, at position shift+6 in value.
	uint32_t sign = shift + 6u;
	if (sign < 32u && (value & (1u << sign)) != 0u)
		value |= ~((1u << sign) - 1u);
	return (int32_t)value;
}

// A string offset is valid when it is below the strings' size and a NUL comes before the end of
// the strings block; the pointer is then table + strings offset + string offset.
static const char *jsym_string(const jsym_t *sym, uint32_t strings_offset, uint32_t strings_size,
	uint32_t offset) {
	if (offset >= strings_size)
		return NULL;
	const uint8_t *start = sym->table + strings_offset + offset;
	const uint8_t *s = start;
	const uint8_t *end = sym->table + strings_offset + strings_size;
	while (s < end) {
		if (*s == 0u)
			return (const char *)start;
		s++;
	}
	return NULL;
}

// The header fields, read once in jsym_open and carried here so the lookups don't re-parse.
typedef struct jsym_hdr {
	uint32_t function_count;
	uint32_t function_offset;
	uint32_t file_count;
	uint32_t file_offset;
	uint32_t strings_offset;
	uint32_t strings_size;
	uint32_t line_offset;
	uint32_t line_size;
	uint32_t unwind_offset;
	uint32_t unwind_size;
	uint32_t inline_offset;
	uint32_t inline_size;
} jsym_hdr_t;

// Re-read the header fields into a local; jsym_open already proved the table is big enough.
static void jsym_read_hdr(const jsym_t *sym, jsym_hdr_t *h) {
	const uint8_t *p = sym->table;
	h->function_count = be32(p + 8);
	h->function_offset = be32(p + 12);
	h->file_count = be32(p + 16);
	h->file_offset = be32(p + 20);
	h->strings_offset = be32(p + 24);
	h->strings_size = be32(p + 28);
	h->line_offset = be32(p + 32);
	h->line_size = be32(p + 36);
	h->unwind_offset = be32(p + 40);
	h->unwind_size = be32(p + 44);
	h->inline_offset = be32(p + 48);
	h->inline_size = be32(p + 52);
}

// The function whose code covers the address: binary search for the last start <= address, then
// check (address - start) < size. Returns the function's index, or -1.
static int jsym_find_function(const jsym_t *sym, uint32_t address) {
	jsym_hdr_t h;
	jsym_read_hdr(sym, &h);
	if (h.function_count == 0u)
		return -1;
	const uint8_t *base = sym->table + h.function_offset;
	uint32_t lo = 0u, hi = h.function_count;
	while (lo < hi) {
		uint32_t mid = lo + (hi - lo) / 2u;
		uint32_t start = be32(base + mid * JSYM_FUNCTION_SIZE);
		if (start <= address)
			lo = mid + 1u;
		else
			hi = mid;
	}
	if (lo == 0u)
		return -1;
	uint32_t idx = lo - 1u;
	uint32_t start = be32(base + idx * JSYM_FUNCTION_SIZE);
	uint32_t size = be32(base + idx * JSYM_FUNCTION_SIZE + 4);
	if (address - start >= size)
		return -1;
	return (int)idx;
}

bool jsym_open(jsym_t *sym, const void *table, uint32_t size) {
	if (size < JSYM_HEADER_SIZE) {
		sym->table = NULL;
		sym->size = 0;
		return false;
	}
	const uint8_t *p = (const uint8_t *)table;
	if (p[0] != 'J' || p[1] != 'S' || p[2] != 'Y' || p[3] != 'M') {
		sym->table = NULL;
		sym->size = 0;
		return false;
	}
	if (be16(p + 4) != JSYM_VERSION) {
		sym->table = NULL;
		sym->size = 0;
		return false;
	}
	// Bounds checks in 32 bits (the SH-2 has no 64-bit registers: 64-bit math would be libgcc calls
	// for nothing). Each check proves offset + count * stride <= size without the sum or the product
	// wrapping.
	uint32_t fc = be32(p + 8);
	uint32_t fo = be32(p + 12);
	uint32_t filc = be32(p + 16);
	uint32_t filo = be32(p + 20);
	uint32_t so = be32(p + 24);
	uint32_t ss = be32(p + 28);
	uint32_t lo = be32(p + 32);
	uint32_t ls = be32(p + 36);
	uint32_t uo = be32(p + 40);
	uint32_t us = be32(p + 44);
	uint32_t io = be32(p + 48);
	uint32_t is = be32(p + 52);
	if (fc > size / JSYM_FUNCTION_SIZE || fo > size - fc * JSYM_FUNCTION_SIZE) {
		sym->table = NULL;
		sym->size = 0;
		return false;
	}
	if (filc > size / 4u || filo > size - filc * 4u) {
		sym->table = NULL;
		sym->size = 0;
		return false;
	}
	if (so > size || ss > size - so) {
		sym->table = NULL;
		sym->size = 0;
		return false;
	}
	if (lo > size || ls > size - lo) {
		sym->table = NULL;
		sym->size = 0;
		return false;
	}
	if (uo > size || us > size - uo) {
		sym->table = NULL;
		sym->size = 0;
		return false;
	}
	if (io > size || is > size - io) {
		sym->table = NULL;
		sym->size = 0;
		return false;
	}
	sym->table = p;
	sym->size = size;
	return true;
}

bool jsym_where(const jsym_t *sym, uint32_t address, jsym_where_t *out) {
	if (sym->table == NULL)
		return false;
	int idx = jsym_find_function(sym, address);
	if (idx < 0)
		return false;
	jsym_hdr_t h;
	jsym_read_hdr(sym, &h);
	const uint8_t *fbase = sym->table + h.function_offset;
	const uint8_t *f = fbase + (uint32_t)idx * JSYM_FUNCTION_SIZE;
	uint32_t start = be32(f);
	uint32_t name_off = be32(f + 8);
	const char *name = jsym_string(sym, h.strings_offset, h.strings_size, name_off);
	if (name == NULL)
		return false;
	out->function = name;
	out->function_start = start;
	out->function_size = be32(f + 4);
	out->file = NULL;
	out->line = 0;
	uint32_t line_off = be32(f + 12);
	if (line_off == JSYM_NONE)
		return true;
	// The offset must be inside the line rows block, else return true with no line.
	if (line_off >= h.line_size)
		return true;
	cursor_t c;
	c.p = sym->table + h.line_offset + line_off;
	c.end = sym->table + h.line_offset + h.line_size;
	c.bad = false;
	uint32_t count = uleb128(&c);
	if (c.bad)
		return true;
	// State: row address = start, line = 0, file = none.
	uint32_t row_addr = start;
	// Unsigned, so a corrupted delta wraps instead of overflowing a signed int.
	uint32_t line = 0;
	uint32_t file_idx = JSYM_NONE;
	bool held = false;
	uint32_t held_line = 0;
	uint32_t held_file = JSYM_NONE;
	for (uint32_t i = 0u; i < count && !c.bad; i++) {
		uint32_t v = uleb128(&c);
		if (c.bad)
			break;
		row_addr += v >> 1;
		if (v & 1u) {
			file_idx = uleb128(&c);
			if (c.bad)
				break;
		}
		int32_t delta = sleb128(&c);
		if (c.bad)
			break;
		line += (uint32_t)delta;
		if (row_addr > address)
			break;
		// This row holds.
		held = true;
		held_line = line;
		held_file = file_idx;
	}
	if (held && held_line != 0u && held_file < h.file_count) {
		const uint8_t *fbase2 = sym->table + h.file_offset;
		uint32_t path_off = be32(fbase2 + held_file * 4u);
		const char *path = jsym_string(sym, h.strings_offset, h.strings_size, path_off);
		if (path != NULL) {
			out->file = path;
			out->line = held_line;
		}
	}
	return true;
}

bool jsym_rule(const jsym_t *sym, uint32_t address, jsym_rule_t *out) {
	if (sym->table == NULL)
		return false;
	int idx = jsym_find_function(sym, address);
	if (idx < 0)
		return false;
	jsym_hdr_t h;
	jsym_read_hdr(sym, &h);
	const uint8_t *fbase = sym->table + h.function_offset;
	const uint8_t *f = fbase + (uint32_t)idx * JSYM_FUNCTION_SIZE;
	uint32_t start = be32(f);
	uint32_t unwind_off = be32(f + 16);
	if (unwind_off == JSYM_NONE || unwind_off >= h.unwind_size)
		return false;
	cursor_t c;
	c.p = sym->table + h.unwind_offset + unwind_off;
	c.end = sym->table + h.unwind_offset + h.unwind_size;
	c.bad = false;
	uint32_t count = uleb128(&c);
	if (c.bad)
		return false;
	uint32_t row_addr = start;
	bool held = false;
	uint32_t held_cfa = 0u;
	int32_t held_pr = 0;
	int32_t held_r14 = 0;
	for (uint32_t i = 0u; i < count && !c.bad; i++) {
		uint32_t delta = uleb128(&c);
		if (c.bad)
			break;
		row_addr += delta;
		uint32_t cfa = uleb128(&c);
		if (c.bad)
			break;
		int32_t pr = sleb128(&c);
		if (c.bad)
			break;
		int32_t r14 = sleb128(&c);
		if (c.bad)
			break;
		if (row_addr > address)
			break;
		held = true;
		held_cfa = cfa;
		held_pr = pr;
		held_r14 = r14;
	}
	if (!held)
		return false;
	out->cfa_r14 = (held_cfa & 1u) != 0u;
	out->cfa_offset = held_cfa >> 1;
	out->pr_offset = held_pr;
	out->r14_offset = held_r14;
	return true;
}

// One inlined call of a function's inline rows: what a lookup reads of it.
typedef struct jsym_call {
	uint32_t parent;		// the index of the call it is in, or JSYM_NONE
	uint32_t name;			// offset in the strings
	uint32_t line;
	uint32_t file;			// JSYM_NONE when line is 0
	uint32_t range_count;
} jsym_call_t;

// Reads a call's fields up to its ranges, which are left at the cursor. A parent at or after the call's own index
// can only be damage: bad.
static void jsym_call_read(cursor_t *c, uint32_t index, jsym_call_t *call) {
	uint32_t parent = uleb128(c);

	if (parent > index)
		c->bad = true;
	call->parent = (parent == 0u) ? JSYM_NONE : parent - 1u;
	call->name = uleb128(c);
	call->line = uleb128(c);
	call->file = (call->line != 0u) ? uleb128(c) : JSYM_NONE;
	call->range_count = uleb128(c);
}

bool jsym_inline(const jsym_t *sym, uint32_t address, uint32_t level, jsym_inline_t *out) {
	if (sym->table == NULL)
		return false;
	int idx = jsym_find_function(sym, address);
	if (idx < 0)
		return false;
	jsym_hdr_t h;
	jsym_read_hdr(sym, &h);
	const uint8_t *f = sym->table + h.function_offset + (uint32_t)idx * JSYM_FUNCTION_SIZE;
	uint32_t start = be32(f);
	uint32_t inline_off = be32(f + 20);
	if (inline_off == JSYM_NONE || inline_off >= h.inline_size)
		return false;
	const uint8_t *rows = sym->table + h.inline_offset + inline_off;
	const uint8_t *end = sym->table + h.inline_offset + h.inline_size;

	// The innermost call: the smallest range that holds the address, the later call when two are as small.
	cursor_t c = { rows, end, false };
	uint32_t count = uleb128(&c);
	uint32_t best = JSYM_NONE;
	uint32_t best_size = 0u;
	for (uint32_t i = 0u; (i < count) && !c.bad; i++) {
		jsym_call_t call;
		jsym_call_read(&c, i, &call);
		for (uint32_t r = 0u; (r < call.range_count) && !c.bad; r++) {
			uint32_t offset = uleb128(&c);
			uint32_t size = uleb128(&c);
			if (!c.bad && ((address - start - offset) < size) && ((best == JSYM_NONE) || (size <= best_size))) {
				best = i;
				best_size = size;
			}
		}
	}
	if (c.bad || (best == JSYM_NONE))
		return false;

	// Out from it, one call a level. Every parent comes before its call, so the walk ends.
#if defined(_MSC_VER)
	// The loop below always reads call or returns (c.bad), which MSVC does not see: without a value it warns C4701.
	// GCC for the SH-2 gets none, as it would add 10 instructions here (#978).
	jsym_call_t call = { 0 };
#else
	jsym_call_t call;
#endif
	uint32_t want = best;
	for (uint32_t k = 0u; ; k++) {
		c.p = rows;
		c.bad = false;
		(void)uleb128(&c);
		for (uint32_t i = 0u; (i <= want) && !c.bad; i++) {
			jsym_call_read(&c, i, &call);
			for (uint32_t r = 0u; (r < call.range_count) && !c.bad; r++) {
				(void)uleb128(&c);
				(void)uleb128(&c);
			}
		}
		if (c.bad)
			return false;
		if (k == level)
			break;
		if (call.parent == JSYM_NONE)
			return false;
		want = call.parent;
	}

	const char *name = jsym_string(sym, h.strings_offset, h.strings_size, call.name);
	if (name == NULL)
		return false;
	out->function = name;
	out->file = NULL;
	out->line = 0u;
	if ((call.line != 0u) && (call.file < h.file_count)) {
		const char *path = jsym_string(sym, h.strings_offset, h.strings_size,
			be32(sym->table + h.file_offset + call.file * 4u));
		if (path != NULL) {
			out->file = path;
			out->line = call.line;
		}
	}
	return true;
}
