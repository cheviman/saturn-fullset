/**
 *    Name:         jsym_write.c
 *    Description:  Builds the crash screen's symbol table (jsym.h) from the functions, lines and
 *                  unwinds jsym_write.h describes.
 *    Version:      0.2.0
 *    Created:      19-11-2026
 *    Modified:     02-12-2026 (#398: the table's version 2, with the inline rows)
 *    Author:       Sebastian Toyos
 */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>

#include "jsym.h"
#include "jsym_write.h"

// jsym.h fixes the header's layout and the function row's size; the address delta is shifted left
// by one to carry the new-file bit, so it must stay below 0x80000000.
#define JSYM_ADDR_DELTA_MAX	0x80000000u

typedef struct buf {
	uint8_t *data;
	uint32_t size;
	uint32_t capacity;
	bool failed;
} buf_t;

static void buf_fail(buf_t *b) {
	if (b->data != NULL) {
		free(b->data);
		b->data = NULL;
	}
	b->size = 0u;
	b->capacity = 0u;
	b->failed = true;
}

static bool buf_grow(buf_t *b, uint32_t need) {
	if (b->failed)
		return false;
	if (need <= b->capacity)
		return true;
	// The table is at most 0xFFFFFFFF bytes; a need above that can't fit.
	if (need > 0xFFFFFFFFu) {
		buf_fail(b);
		return false;
	}
	// Grow by doubling, at least 64 bytes, so a few hundred appends don't call realloc each time.
	uint32_t cap = b->capacity;
	if (cap == 0u)
		cap = 64u;
	while (cap < need) {
		if (cap > 0x7FFFFFFFu) {
			cap = 0xFFFFFFFFu;
			break;
		}
		cap *= 2u;
	}
	uint8_t *nd = realloc(b->data, cap);
	if (nd == NULL) {
		buf_fail(b);
		return false;
	}
	b->data = nd;
	b->capacity = cap;
	return true;
}

static void buf_byte(buf_t *b, uint8_t v) {
	if (!buf_grow(b, b->size + 1u))
		return;
	b->data[b->size++] = v;
}

static void buf_be32(buf_t *b, uint32_t v) {
	buf_byte(b, (uint8_t)(v >> 24));
	buf_byte(b, (uint8_t)((v >> 16) & 0xFFu));
	buf_byte(b, (uint8_t)((v >> 8) & 0xFFu));
	buf_byte(b, (uint8_t)(v & 0xFFu));
}

// ULEB128 of a uint32_t: up to 5 bytes, high bits first.
static void buf_uleb32(buf_t *b, uint32_t v) {
	do {
		uint8_t byte = (uint8_t)(v & 0x7Fu);
		v >>= 7u;
		if (v != 0u)
			byte |= 0x80u;
		buf_byte(b, byte);
	} while (v != 0u);
}

// LEB128 (DWARF 5, 7.6): groups of 7 bits, the low ones first, the top bit of a byte saying more follow.
#define SLEB_PAYLOAD	0x7Fu	// the 7 bits a byte carries
#define SLEB_GROUP	128	// 2^7: one group
#define SLEB_SIGN	0x40u	// the group's top bit: the sign of a finished signed value
#define SLEB_MORE	0x80u	// more bytes follow

// SLEB128 of an int32_t: up to 5 bytes.
static void buf_sleb32(buf_t *b, int32_t v) {
	bool more = true;
	while (more) {
		uint8_t byte = (uint8_t)((uint32_t)v & SLEB_PAYLOAD);
		// The shift by 7 as an exact division: >> of a negative value is implementation-defined
		// (C11 6.5.7), and v - byte is a multiple of 128.
		v = (v - (int32_t)byte) / SLEB_GROUP;
		// Done when what is left is only the sign: 0 with the group's sign bit clear, or -1 with
		// it set (DWARF 5, appendix C, figure C.2).
		more = !((v == 0 && (byte & SLEB_SIGN) == 0u) || (v == -1 && (byte & SLEB_SIGN) != 0u));
		if (more)
			byte |= SLEB_MORE;
		buf_byte(b, byte);
	}
}

static void buf_pad4(buf_t *b) {
	while (b->size & 3u)
		buf_byte(b, 0u);
}

// FNV-1a over the bytes, 32-bit.
static uint32_t fnv1a(const uint8_t *s, size_t len) {
	uint32_t h = 2166136261u;
	for (size_t i = 0u; i < len; i++)
		h = (h ^ (uint32_t)s[i]) * 16777619u;
	return h;
}

typedef struct strmap {
	uint32_t *offsets;	// offset in the buffer, or 0xFFFFFFFF when empty
	uint32_t mask;		// capacity - 1; capacity is a power of two
} strmap_t;

static bool strmap_init(strmap_t *m, uint32_t count) {
	// Capacity is the smallest power of two at least twice the number of strings, so the load
	// factor stays below 0.5 and linear probing is short.
	uint32_t cap = 8u;
	while (cap < count * 2u)
		cap *= 2u;
	m->offsets = (uint32_t *)malloc(cap * sizeof(uint32_t));
	if (m->offsets == NULL)
		return false;
	for (uint32_t i = 0u; i < cap; i++)
		m->offsets[i] = 0xFFFFFFFFu;
	m->mask = cap - 1u;
	return true;
}

// Returns the offset of the string in the buffer, storing it at the current end when new.
static uint32_t strmap_get_or_add(strmap_t *m, buf_t *b, const char *s) {
	size_t len = strlen(s);
	uint32_t h = fnv1a((const uint8_t *)s, len);
	uint32_t idx = h & m->mask;
	for (;;) {
		uint32_t off = m->offsets[idx];
		if (off == 0xFFFFFFFFu) {
			uint32_t at = b->size;
			for (size_t i = 0u; i < len; i++)
				buf_byte(b, (uint8_t)s[i]);
			buf_byte(b, 0u);
			if (b->failed)
				return 0xFFFFFFFFu;
			m->offsets[idx] = at;
			return at;
		}
		const uint8_t *stored = b->data + off;
		// strcmp, not memcmp over len bytes: a shorter stored string near the buffer's end would be
		// read past it. Every stored string has its NUL inside the buffer.
		if (strcmp((const char *)stored, s) == 0)
			return off;
		idx = (idx + 1u) & m->mask;
	}
}

static void err(char *error, size_t error_size, const char *fmt, ...) {
	if (error == NULL || error_size == 0u)
		return;
	va_list ap;
	va_start(ap, fmt);
	vsnprintf(error, error_size, fmt, ap);
	va_end(ap);
}

bool jsym_write(const jsym_write_table_t *in, uint8_t **out, uint32_t *out_size,
	char *error, size_t error_size) {
	*out = NULL;
	*out_size = 0u;
	if (in == NULL) {
		err(error, error_size, "jsym_write: in is NULL");
		return false;
	}

	// Check the input.
	for (uint32_t i = 0u; i < in->function_count; i++) {
		const jsym_write_function_t *f = &in->functions[i];
		if (f->name == NULL) {
			err(error, error_size, "jsym_write: function %u has no name", i);
			return false;
		}
		if (f->size == 0u) {
			err(error, error_size, "jsym_write: function %u has size 0", i);
			return false;
		}
		if (f->start > 0xFFFFFFFFu - f->size) {
			err(error, error_size, "jsym_write: function %u start+size wraps", i);
			return false;
		}
		if (i > 0u) {
			const jsym_write_function_t *prev = &in->functions[i - 1];
			if (prev->start + prev->size > f->start) {
				err(error, error_size, "jsym_write: functions %u and %u overlap or are unsorted",
					i - 1u, i);
				return false;
			}
		}
		uint32_t f_end = f->start + f->size;
		for (uint32_t j = 0u; j < f->line_count; j++) {
			const jsym_write_line_t *l = &f->lines[j];
			if (l->address < f->start || l->address >= f_end) {
				err(error, error_size, "jsym_write: function %u line %u address outside function",
					i, j);
				return false;
			}
			if (j > 0u && l->address <= f->lines[j - 1].address) {
				err(error, error_size,
					"jsym_write: function %u line addresses not strictly increasing", i);
				return false;
			}
			if (j == 0u && l->line == 0u) {
				err(error, error_size, "jsym_write: function %u first line row has line 0", i);
				return false;
			}
			if (l->line != 0u && l->file >= in->file_count) {
				err(error, error_size, "jsym_write: function %u line %u file index out of range",
					i, j);
				return false;
			}
		}
		for (uint32_t j = 0u; j < f->unwind_count; j++) {
			const jsym_write_unwind_t *u = &f->unwinds[j];
			if (u->address < f->start || u->address >= f_end) {
				err(error, error_size, "jsym_write: function %u unwind %u address outside function",
					i, j);
				return false;
			}
			if (j > 0u && u->address <= f->unwinds[j - 1].address) {
				err(error, error_size,
					"jsym_write: function %u unwind addresses not strictly increasing", i);
				return false;
			}
			if (u->cfa_offset > 0x7FFFFFFFu) {
				err(error, error_size, "jsym_write: function %u unwind %u cfa_offset too large",
					i, j);
				return false;
			}
		}
		for (uint32_t j = 0u; j < f->inline_count; j++) {
			const jsym_write_inline_t *call = &f->inlines[j];
			if (call->name == NULL || (call->parent != JSYM_NONE && call->parent >= j)) {
				err(error, error_size, "jsym_write: function %u inline %u has no name or a parent after it",
					i, j);
				return false;
			}
			if (call->call_line != 0u && call->call_file >= in->file_count) {
				err(error, error_size, "jsym_write: function %u inline %u file index out of range", i, j);
				return false;
			}
			for (uint32_t k = 0u; k < call->range_count; k++) {
				const jsym_write_range_t *r = &call->ranges[k];
				if (r->size == 0u || r->size > f->size || r->address < f->start ||
				    r->address - f->start > f->size - r->size) {
					err(error, error_size, "jsym_write: function %u inline %u range %u outside function",
						i, j, k);
					return false;
				}
			}
		}
	}
	for (uint32_t i = 0u; i < in->file_count; i++) {
		if (in->files[i] == NULL) {
			err(error, error_size, "jsym_write: file %u is NULL", i);
			return false;
		}
	}

	uint32_t string_count = in->function_count + in->file_count;
	for (uint32_t i = 0u; i < in->function_count; i++)
		string_count += in->functions[i].inline_count;
	strmap_t map;
	if (!strmap_init(&map, string_count)) {
		err(error, error_size, "jsym_write: out of memory");
		return false;
	}

	buf_t b;
	b.data = NULL;
	b.size = 0u;
	b.capacity = 0u;
	b.failed = false;

	uint32_t *func_line_off = (uint32_t *)calloc(in->function_count, sizeof(uint32_t));
	uint32_t *func_unwind_off = (uint32_t *)calloc(in->function_count, sizeof(uint32_t));
	uint32_t *func_inline_off = (uint32_t *)calloc(in->function_count, sizeof(uint32_t));
	if (func_line_off == NULL || func_unwind_off == NULL || func_inline_off == NULL) {
		free(func_line_off);
		free(func_unwind_off);
		free(func_inline_off);
		free(map.offsets);
		buf_fail(&b);
		err(error, error_size, "jsym_write: out of memory");
		return false;
	}

	// 1. Header.
	buf_pad4(&b);
	uint32_t hdr_off = b.size;
	for (uint32_t i = 0u; i < JSYM_HEADER_SIZE; i++)
		buf_byte(&b, 0u);

	// 2. Functions.
	buf_pad4(&b);
	uint32_t func_off = b.size;
	for (uint32_t i = 0u; i < in->function_count; i++) {
		const jsym_write_function_t *f = &in->functions[i];
		buf_be32(&b, f->start);
		buf_be32(&b, f->size);
		buf_be32(&b, 0u);
		buf_be32(&b, JSYM_NONE);
		buf_be32(&b, JSYM_NONE);
		buf_be32(&b, JSYM_NONE);
	}

	// 3. Files.
	buf_pad4(&b);
	uint32_t file_off = b.size;
	for (uint32_t i = 0u; i < in->file_count; i++)
		buf_be32(&b, 0u);

	// 4. Strings.
	buf_pad4(&b);
	uint32_t strings_off = b.size;
	for (uint32_t i = 0u; i < in->function_count; i++)
		strmap_get_or_add(&map, &b, in->functions[i].name);
	for (uint32_t i = 0u; i < in->file_count; i++)
		strmap_get_or_add(&map, &b, in->files[i]);
	for (uint32_t i = 0u; i < in->function_count; i++)
		for (uint32_t j = 0u; j < in->functions[i].inline_count; j++)
			strmap_get_or_add(&map, &b, in->functions[i].inlines[j].name);
	if (b.failed)
		goto fail;
	uint32_t strings_size = b.size - strings_off;

	// Patch function name offsets. jsym.c resolves a name as table + strings offset + name offset,
	// so the stored value is relative to the start of the strings block, not of the table.
	for (uint32_t i = 0u; i < in->function_count; i++) {
		uint32_t off = strmap_get_or_add(&map, &b, in->functions[i].name) - strings_off;
		uint32_t pos = func_off + i * JSYM_FUNCTION_SIZE + 8u;
		b.data[pos + 0u] = (uint8_t)(off >> 24);
		b.data[pos + 1u] = (uint8_t)((off >> 16) & 0xFFu);
		b.data[pos + 2u] = (uint8_t)((off >> 8) & 0xFFu);
		b.data[pos + 3u] = (uint8_t)(off & 0xFFu);
	}

	// Patch file path offsets, relative to the strings block the same way.
	for (uint32_t i = 0u; i < in->file_count; i++) {
		uint32_t off = strmap_get_or_add(&map, &b, in->files[i]) - strings_off;
		uint32_t pos = file_off + i * 4u;
		b.data[pos + 0u] = (uint8_t)(off >> 24);
		b.data[pos + 1u] = (uint8_t)((off >> 16) & 0xFFu);
		b.data[pos + 2u] = (uint8_t)((off >> 8) & 0xFFu);
		b.data[pos + 3u] = (uint8_t)(off & 0xFFu);
	}

	// 5. Line rows.
	buf_pad4(&b);
	uint32_t line_off = b.size;
	for (uint32_t i = 0u; i < in->function_count; i++) {
		const jsym_write_function_t *f = &in->functions[i];
		if (f->line_count == 0u)
			continue;
		func_line_off[i] = b.size - line_off;
		buf_uleb32(&b, f->line_count);
		uint32_t state_addr = f->start;
		uint32_t state_line = 0u;
		uint32_t state_file = 0xFFFFFFFFu;
		for (uint32_t j = 0u; j < f->line_count; j++) {
			const jsym_write_line_t *l = &f->lines[j];
			uint32_t delta = l->address - state_addr;
			if (delta >= JSYM_ADDR_DELTA_MAX) {
				err(error, error_size, "jsym_write: function %u line %u address delta too large",
					i, j);
				goto fail;
			}
			bool new_file = (l->line != 0u) && (l->file != state_file);
			buf_uleb32(&b, (delta << 1) | (new_file ? 1u : 0u));
			if (new_file) {
				buf_uleb32(&b, l->file);
				state_file = l->file;
			}
			int32_t line_delta = (int32_t)(l->line - state_line);
			buf_sleb32(&b, line_delta);
			state_addr = l->address;
			state_line = l->line;
		}
	}
	uint32_t line_size = b.size - line_off;

	// 6. Unwind rows.
	buf_pad4(&b);
	uint32_t unwind_off = b.size;
	for (uint32_t i = 0u; i < in->function_count; i++) {
		const jsym_write_function_t *f = &in->functions[i];
		if (f->unwind_count == 0u)
			continue;
		func_unwind_off[i] = b.size - unwind_off;
		buf_uleb32(&b, f->unwind_count);
		uint32_t prev_addr = f->start;
		for (uint32_t j = 0u; j < f->unwind_count; j++) {
			const jsym_write_unwind_t *u = &f->unwinds[j];
			uint32_t delta = u->address - prev_addr;
			buf_uleb32(&b, delta);
			buf_uleb32(&b, (u->cfa_offset << 1) | (u->cfa_r14 ? 1u : 0u));
			buf_sleb32(&b, u->pr_offset);
			buf_sleb32(&b, u->r14_offset);
			prev_addr = u->address;
		}
	}
	uint32_t unwind_size = b.size - unwind_off;

	// 7. Inline rows (#398). A name's offset is relative to the strings block, as a function's.
	buf_pad4(&b);
	uint32_t inline_off = b.size;
	for (uint32_t i = 0u; i < in->function_count; i++) {
		const jsym_write_function_t *f = &in->functions[i];
		if (f->inline_count == 0u)
			continue;
		func_inline_off[i] = b.size - inline_off;
		buf_uleb32(&b, f->inline_count);
		for (uint32_t j = 0u; j < f->inline_count; j++) {
			const jsym_write_inline_t *call = &f->inlines[j];
			buf_uleb32(&b, (call->parent == JSYM_NONE) ? 0u : call->parent + 1u);
			buf_uleb32(&b, strmap_get_or_add(&map, &b, call->name) - strings_off);
			buf_uleb32(&b, call->call_line);
			if (call->call_line != 0u)
				buf_uleb32(&b, call->call_file);
			buf_uleb32(&b, call->range_count);
			for (uint32_t k = 0u; k < call->range_count; k++) {
				buf_uleb32(&b, call->ranges[k].address - f->start);
				buf_uleb32(&b, call->ranges[k].size);
			}
		}
	}
	uint32_t inline_size = b.size - inline_off;

	// Patch line and unwind offsets into the function rows.
	for (uint32_t i = 0u; i < in->function_count; i++) {
		uint32_t pos = func_off + i * JSYM_FUNCTION_SIZE + 12u;
		uint32_t lv = (in->functions[i].line_count > 0u) ? func_line_off[i] : JSYM_NONE;
		b.data[pos + 0u] = (uint8_t)(lv >> 24);
		b.data[pos + 1u] = (uint8_t)((lv >> 16) & 0xFFu);
		b.data[pos + 2u] = (uint8_t)((lv >> 8) & 0xFFu);
		b.data[pos + 3u] = (uint8_t)(lv & 0xFFu);
		pos = func_off + i * JSYM_FUNCTION_SIZE + 16u;
		uint32_t uv = (in->functions[i].unwind_count > 0u) ? func_unwind_off[i] : JSYM_NONE;
		b.data[pos + 0u] = (uint8_t)(uv >> 24);
		b.data[pos + 1u] = (uint8_t)((uv >> 16) & 0xFFu);
		b.data[pos + 2u] = (uint8_t)((uv >> 8) & 0xFFu);
		b.data[pos + 3u] = (uint8_t)(uv & 0xFFu);
		pos = func_off + i * JSYM_FUNCTION_SIZE + 20u;
		uint32_t iv = (in->functions[i].inline_count > 0u) ? func_inline_off[i] : JSYM_NONE;
		b.data[pos + 0u] = (uint8_t)(iv >> 24);
		b.data[pos + 1u] = (uint8_t)((iv >> 16) & 0xFFu);
		b.data[pos + 2u] = (uint8_t)((iv >> 8) & 0xFFu);
		b.data[pos + 3u] = (uint8_t)(iv & 0xFFu);
	}

	// Pad the whole table to a multiple of 4.
	buf_pad4(&b);
	if (b.failed)
		goto fail;
	if (b.size > 0xFFFFFFFFu) {
		err(error, error_size, "jsym_write: table too large");
		goto fail;
	}

	// Fill in the header.
	b.data[hdr_off + 0u] = 'J';
	b.data[hdr_off + 1u] = 'S';
	b.data[hdr_off + 2u] = 'Y';
	b.data[hdr_off + 3u] = 'M';
	b.data[hdr_off + 4u] = (uint8_t)(JSYM_VERSION >> 8);
	b.data[hdr_off + 5u] = (uint8_t)(JSYM_VERSION & 0xFFu);
	b.data[hdr_off + 6u] = 0u;
	b.data[hdr_off + 7u] = 0u;
	{
		uint32_t pos = hdr_off + 8u;
		b.data[pos + 0u] = (uint8_t)(in->function_count >> 24);
		b.data[pos + 1u] = (uint8_t)((in->function_count >> 16) & 0xFFu);
		b.data[pos + 2u] = (uint8_t)((in->function_count >> 8) & 0xFFu);
		b.data[pos + 3u] = (uint8_t)(in->function_count & 0xFFu);
		pos = hdr_off + 12u;
		b.data[pos + 0u] = (uint8_t)(func_off >> 24);
		b.data[pos + 1u] = (uint8_t)((func_off >> 16) & 0xFFu);
		b.data[pos + 2u] = (uint8_t)((func_off >> 8) & 0xFFu);
		b.data[pos + 3u] = (uint8_t)(func_off & 0xFFu);
		pos = hdr_off + 16u;
		b.data[pos + 0u] = (uint8_t)(in->file_count >> 24);
		b.data[pos + 1u] = (uint8_t)((in->file_count >> 16) & 0xFFu);
		b.data[pos + 2u] = (uint8_t)((in->file_count >> 8) & 0xFFu);
		b.data[pos + 3u] = (uint8_t)(in->file_count & 0xFFu);
		pos = hdr_off + 20u;
		b.data[pos + 0u] = (uint8_t)(file_off >> 24);
		b.data[pos + 1u] = (uint8_t)((file_off >> 16) & 0xFFu);
		b.data[pos + 2u] = (uint8_t)((file_off >> 8) & 0xFFu);
		b.data[pos + 3u] = (uint8_t)(file_off & 0xFFu);
		pos = hdr_off + 24u;
		b.data[pos + 0u] = (uint8_t)(strings_off >> 24);
		b.data[pos + 1u] = (uint8_t)((strings_off >> 16) & 0xFFu);
		b.data[pos + 2u] = (uint8_t)((strings_off >> 8) & 0xFFu);
		b.data[pos + 3u] = (uint8_t)(strings_off & 0xFFu);
		pos = hdr_off + 28u;
		b.data[pos + 0u] = (uint8_t)(strings_size >> 24);
		b.data[pos + 1u] = (uint8_t)((strings_size >> 16) & 0xFFu);
		b.data[pos + 2u] = (uint8_t)((strings_size >> 8) & 0xFFu);
		b.data[pos + 3u] = (uint8_t)(strings_size & 0xFFu);
		pos = hdr_off + 32u;
		b.data[pos + 0u] = (uint8_t)(line_off >> 24);
		b.data[pos + 1u] = (uint8_t)((line_off >> 16) & 0xFFu);
		b.data[pos + 2u] = (uint8_t)((line_off >> 8) & 0xFFu);
		b.data[pos + 3u] = (uint8_t)(line_off & 0xFFu);
		pos = hdr_off + 36u;
		b.data[pos + 0u] = (uint8_t)(line_size >> 24);
		b.data[pos + 1u] = (uint8_t)((line_size >> 16) & 0xFFu);
		b.data[pos + 2u] = (uint8_t)((line_size >> 8) & 0xFFu);
		b.data[pos + 3u] = (uint8_t)(line_size & 0xFFu);
		pos = hdr_off + 40u;
		b.data[pos + 0u] = (uint8_t)(unwind_off >> 24);
		b.data[pos + 1u] = (uint8_t)((unwind_off >> 16) & 0xFFu);
		b.data[pos + 2u] = (uint8_t)((unwind_off >> 8) & 0xFFu);
		b.data[pos + 3u] = (uint8_t)(unwind_off & 0xFFu);
		pos = hdr_off + 44u;
		b.data[pos + 0u] = (uint8_t)(unwind_size >> 24);
		b.data[pos + 1u] = (uint8_t)((unwind_size >> 16) & 0xFFu);
		b.data[pos + 2u] = (uint8_t)((unwind_size >> 8) & 0xFFu);
		b.data[pos + 3u] = (uint8_t)(unwind_size & 0xFFu);
		pos = hdr_off + 48u;
		b.data[pos + 0u] = (uint8_t)(inline_off >> 24);
		b.data[pos + 1u] = (uint8_t)((inline_off >> 16) & 0xFFu);
		b.data[pos + 2u] = (uint8_t)((inline_off >> 8) & 0xFFu);
		b.data[pos + 3u] = (uint8_t)(inline_off & 0xFFu);
		pos = hdr_off + 52u;
		b.data[pos + 0u] = (uint8_t)(inline_size >> 24);
		b.data[pos + 1u] = (uint8_t)((inline_size >> 16) & 0xFFu);
		b.data[pos + 2u] = (uint8_t)((inline_size >> 8) & 0xFFu);
		b.data[pos + 3u] = (uint8_t)(inline_size & 0xFFu);
	}

	free(func_line_off);
	free(func_unwind_off);
	free(func_inline_off);
	free(map.offsets);
	*out = b.data;
	*out_size = b.size;
	return true;

fail:
	free(func_line_off);
	free(func_unwind_off);
	free(func_inline_off);
	free(map.offsets);
	if (b.data != NULL)
		free(b.data);
	err(error, error_size, "jsym_write: failed");
	return false;
}
