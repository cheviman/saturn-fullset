/**
 *    Name:         dwarf_frame.c
 *    Description:  A reader for DWARF's call frame information (.debug_frame): for each FDE, where the
 *                  CFA, the return address and r14 are at every address of its range.
 *    Version:      0.1.1
 *    Created:      18-11-2026
 *    Modified:     19-11-2026
 *    Author:       Sebastian Toyos
 */

#include "dwarf_frame.h"

#include "cursor.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static uint32_t be32(const uint8_t *p) {
	return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3];
}

// --- frame state: the three things a stack walk needs ---

typedef struct frame_state {
	uint32_t cfa_register;
	int32_t cfa_offset;
	bool ra_saved;
	int32_t ra_offset;
	bool r14_saved;
	int32_t r14_offset;
} frame_state_t;

static bool state_eq(const frame_state_t *a, const frame_state_t *b) {
	return a->cfa_register == b->cfa_register && a->cfa_offset == b->cfa_offset &&
	       a->ra_saved == b->ra_saved && a->ra_offset == b->ra_offset &&
	       a->r14_saved == b->r14_saved && a->r14_offset == b->r14_offset;
}

// --- row sink: append or overwrite, bounded by the FDE's end ---

typedef struct row_sink {
	dwarf_frame_row_t *rows;
	uint32_t count;
	uint32_t cap;
	uint32_t end;
} row_sink_t;

static bool store_row(row_sink_t *sink, uint32_t loc, const frame_state_t *s,
                      char *error, size_t error_size) {
	if (!sink || loc >= sink->end) return true;
	if (sink->count > 0) {
		dwarf_frame_row_t *last = &sink->rows[sink->count - 1];
		if (last->loc == loc) {
			last->cfa_register = (uint8_t)s->cfa_register;
			last->cfa_offset = s->cfa_offset;
			last->ra_saved = s->ra_saved;
			last->ra_offset = s->ra_offset;
			last->r14_saved = s->r14_saved;
			last->r14_offset = s->r14_offset;
			return true;
		}
		frame_state_t ls = { last->cfa_register, last->cfa_offset, last->ra_saved,
		                     last->ra_offset, last->r14_saved, last->r14_offset };
		if (state_eq(s, &ls)) return true;
	}
	if (sink->count >= sink->cap) {
		uint32_t nc = sink->cap ? sink->cap * 2 : 4;
		dwarf_frame_row_t *nr = realloc(sink->rows, nc * sizeof(*nr));
		if (!nr) { snprintf(error, error_size, "out of memory"); return false; }
		sink->rows = nr;
		sink->cap = nc;
	}
	dwarf_frame_row_t *r = &sink->rows[sink->count++];
	r->loc = loc;
	r->cfa_register = (uint8_t)s->cfa_register;
	r->cfa_offset = s->cfa_offset;
	r->ra_saved = s->ra_saved;
	r->ra_offset = s->ra_offset;
	r->r14_saved = s->r14_saved;
	r->r14_offset = s->r14_offset;
	return true;
}

// --- CIE record (cached by section offset) ---

typedef struct cie {
	uint32_t offset;
	uint32_t code_align;
	int32_t data_align;
	uint32_t ra_register;
	const uint8_t *instr;
	uint32_t instr_len;
} cie_t;

// --- the single interpreter: one switch over all CFA opcodes ---
// sink is NULL when running a CIE's initial instructions (no rows to emit).

static bool run_instr(cursor_t *c, uint32_t code_align, int32_t data_align, uint32_t ra_reg,
                      const frame_state_t *initial, frame_state_t *st, uint32_t *loc,
                      row_sink_t *sink, bool *unsupported, char *error, size_t error_size) {
	frame_state_t stack[32];
	uint32_t depth = 0;

	while (c->p < c->end) {
		uint8_t op;
		if (!cr_u8(c, &op)) { snprintf(error, error_size, "truncated CFA instruction"); return false; }

		// The high two bits pick the opcode: 1 advance_loc, 2 offset, 3 restore (0xC0 has the 0x40 bit too).
		if ((op >> 6) == 1) {
			if (!store_row(sink, *loc, st, error, error_size)) return false;
			*loc += (uint32_t)(op & 0x3f) * code_align;
		} else if ((op >> 6) == 2) {
			uint32_t reg = op & 0x3f, val;
			if (!cr_uleb(c, &val)) { snprintf(error, error_size, "truncated CFA offset operand"); return false; }
			int32_t off = (int32_t)((uint32_t)val * (uint32_t)data_align);
			if (reg == ra_reg) { st->ra_saved = true; st->ra_offset = off; }
			else if (reg == 14) { st->r14_saved = true; st->r14_offset = off; }
		} else if ((op >> 6) == 3) {
			uint32_t reg = op & 0x3f;
			if (reg == ra_reg) { st->ra_saved = initial->ra_saved; st->ra_offset = initial->ra_offset; }
			else if (reg == 14) { st->r14_saved = initial->r14_saved; st->r14_offset = initial->r14_offset; }
		} else {
			switch (op) {
			case 0x00:
				break;
			case 0x01: {
				uint32_t a;
				if (!cr_u32(c, &a)) { snprintf(error, error_size, "truncated set_loc"); return false; }
				*loc = a;
				break;
			}
			case 0x02: {
				uint8_t v;
				if (!cr_u8(c, &v)) { snprintf(error, error_size, "truncated advance_loc1"); return false; }
				if (!store_row(sink, *loc, st, error, error_size)) return false;
				*loc += (uint32_t)v * code_align;
				break;
			}
			case 0x03: {
				uint16_t v;
				if (!cr_u16(c, &v)) { snprintf(error, error_size, "truncated advance_loc2"); return false; }
				if (!store_row(sink, *loc, st, error, error_size)) return false;
				*loc += (uint32_t)v * code_align;
				break;
			}
			case 0x04: {
				uint32_t v;
				if (!cr_u32(c, &v)) { snprintf(error, error_size, "truncated advance_loc4"); return false; }
				if (!store_row(sink, *loc, st, error, error_size)) return false;
				*loc += v * code_align;
				break;
			}
			case 0x05: {
				uint32_t reg, val;
				if (!cr_uleb(c, &reg) || !cr_uleb(c, &val)) { snprintf(error, error_size, "truncated offset_extended"); return false; }
				int32_t off = (int32_t)((uint32_t)val * (uint32_t)data_align);
				if (reg == ra_reg) { st->ra_saved = true; st->ra_offset = off; }
				else if (reg == 14) { st->r14_saved = true; st->r14_offset = off; }
				break;
			}
			case 0x06: {
				uint32_t reg;
				if (!cr_uleb(c, &reg)) { snprintf(error, error_size, "truncated restore_extended"); return false; }
				if (reg == ra_reg) { st->ra_saved = initial->ra_saved; st->ra_offset = initial->ra_offset; }
				else if (reg == 14) { st->r14_saved = initial->r14_saved; st->r14_offset = initial->r14_offset; }
				break;
			}
			case 0x07: {
				uint32_t reg;
				if (!cr_uleb(c, &reg)) { snprintf(error, error_size, "truncated undefined"); return false; }
				if (reg == ra_reg) { st->ra_saved = false; st->ra_offset = 0; }
				else if (reg == 14) { st->r14_saved = false; st->r14_offset = 0; }
				break;
			}
			case 0x08: {
				uint32_t reg;
				if (!cr_uleb(c, &reg)) { snprintf(error, error_size, "truncated same_value"); return false; }
				if (reg == ra_reg) { st->ra_saved = false; st->ra_offset = 0; }
				else if (reg == 14) { st->r14_saved = false; st->r14_offset = 0; }
				break;
			}
			case 0x09: {
				uint32_t r1, r2;
				if (!cr_uleb(c, &r1) || !cr_uleb(c, &r2)) { snprintf(error, error_size, "truncated register"); return false; }
				(void)r2;
				if (r1 == ra_reg || r1 == 14) *unsupported = true;
				break;
			}
			case 0x0a: {
				if (depth >= 32) { snprintf(error, error_size, "remember_state stack overflow"); return false; }
				stack[depth++] = *st;
				break;
			}
			case 0x0b: {
				if (depth == 0) { snprintf(error, error_size, "restore_state on empty stack"); return false; }
				*st = stack[--depth];
				break;
			}
			case 0x0c: {
				uint32_t reg, off;
				if (!cr_uleb(c, &reg) || !cr_uleb(c, &off)) { snprintf(error, error_size, "truncated def_cfa"); return false; }
				st->cfa_register = reg;
				st->cfa_offset = (int32_t)off;
				break;
			}
			case 0x0d: {
				uint32_t reg;
				if (!cr_uleb(c, &reg)) { snprintf(error, error_size, "truncated def_cfa_register"); return false; }
				st->cfa_register = reg;
				break;
			}
			case 0x0e: {
				uint32_t off;
				if (!cr_uleb(c, &off)) { snprintf(error, error_size, "truncated def_cfa_offset"); return false; }
				st->cfa_offset = (int32_t)off;
				break;
			}
			case 0x0f: {
				uint32_t len;
				if (!cr_uleb(c, &len)) { snprintf(error, error_size, "truncated def_cfa_expression"); return false; }
				if (c->p + len > c->end) { snprintf(error, error_size, "truncated def_cfa_expression data"); return false; }
				c->p += len;
				*unsupported = true;
				break;
			}
			case 0x10: {
				uint32_t reg, len;
				if (!cr_uleb(c, &reg) || !cr_uleb(c, &len)) { snprintf(error, error_size, "truncated expression"); return false; }
				if (c->p + len > c->end) { snprintf(error, error_size, "truncated expression data"); return false; }
				c->p += len;
				if (reg == ra_reg || reg == 14) *unsupported = true;
				break;
			}
			case 0x11: {
				uint32_t reg;
				int32_t val;
				if (!cr_uleb(c, &reg) || !cr_sleb(c, &val)) { snprintf(error, error_size, "truncated offset_extended_sf"); return false; }
				int32_t off = val * data_align;
				if (reg == ra_reg) { st->ra_saved = true; st->ra_offset = off; }
				else if (reg == 14) { st->r14_saved = true; st->r14_offset = off; }
				break;
			}
			case 0x12: {
				uint32_t reg;
				int32_t val;
				if (!cr_uleb(c, &reg) || !cr_sleb(c, &val)) { snprintf(error, error_size, "truncated def_cfa_sf"); return false; }
				st->cfa_register = reg;
				st->cfa_offset = val * data_align;
				break;
			}
			case 0x13: {
				int32_t val;
				if (!cr_sleb(c, &val)) { snprintf(error, error_size, "truncated def_cfa_offset_sf"); return false; }
				st->cfa_offset = val * data_align;
				break;
			}
			case 0x14: {
				uint32_t reg, val;
				if (!cr_uleb(c, &reg) || !cr_uleb(c, &val)) { snprintf(error, error_size, "truncated val_offset"); return false; }
				(void)val;
				if (reg == ra_reg || reg == 14) *unsupported = true;
				break;
			}
			case 0x15: {
				uint32_t reg;
				int32_t val;
				if (!cr_uleb(c, &reg) || !cr_sleb(c, &val)) { snprintf(error, error_size, "truncated val_offset_sf"); return false; }
				(void)val;
				if (reg == ra_reg || reg == 14) *unsupported = true;
				break;
			}
			case 0x16: {
				uint32_t reg, len;
				if (!cr_uleb(c, &reg) || !cr_uleb(c, &len)) { snprintf(error, error_size, "truncated val_expression"); return false; }
				if (c->p + len > c->end) { snprintf(error, error_size, "truncated val_expression data"); return false; }
				c->p += len;
				if (reg == ra_reg || reg == 14) *unsupported = true;
				break;
			}
			case 0x2e: {
				uint32_t val;
				if (!cr_uleb(c, &val)) { snprintf(error, error_size, "truncated GNU_args_size"); return false; }
				(void)val;
				break;
			}
			case 0x2f: {
				uint32_t reg, val;
				if (!cr_uleb(c, &reg) || !cr_uleb(c, &val)) { snprintf(error, error_size, "truncated GNU_negative_offset_extended"); return false; }
				int32_t off = -(int32_t)((uint32_t)val * (uint32_t)data_align);
				if (reg == ra_reg) { st->ra_saved = true; st->ra_offset = off; }
				else if (reg == 14) { st->r14_saved = true; st->r14_offset = off; }
				break;
			}
			default:
				snprintf(error, error_size, "unknown CFA opcode 0x%02x", op);
				return false;
			}
		}
	}

	//ok, 18-11-2026: the spec requires a final row check after all instructions
	if (!store_row(sink, *loc, st, error, error_size)) return false;
	return true;
}

// --- CIE parser: reads one CIE at a given section offset ---

static bool parse_cie(const uint8_t *sec, size_t sec_size, uint32_t off, cie_t *out,
                      char *error, size_t error_size) {
	// In size_t and by subtraction: off + 4 + length in 32 bits wraps with a hostile length and
	// would pass as "inside the section".
	if (sec_size < 4u || (size_t)off > sec_size - 4u) {
		snprintf(error, error_size, "CIE at offset %u is out of bounds", off);
		return false;
	}
	cursor_t c = { sec + off, sec + sec_size, false };
	uint32_t length;
	if (!cr_u32(&c, &length)) { snprintf(error, error_size, "truncated CIE length"); return false; }
	if (length == 0xffffffff) { snprintf(error, error_size, "64-bit DWARF not supported"); return false; }
	if ((size_t)length > sec_size - (size_t)off - 4u) {
		snprintf(error, error_size, "CIE at offset %u extends past end of section", off);
		return false;
	}
	// The CIE's own fields are read inside the CIE: one shorter than its header must fail here, not
	// leave its instructions with a length below zero.
	const uint8_t *cie_end = c.p + length;
	c.end = cie_end;

	uint32_t id;
	if (!cr_u32(&c, &id)) { snprintf(error, error_size, "truncated CIE id"); return false; }
	if (id != 0xffffffff) {
		snprintf(error, error_size, "expected CIE id 0xffffffff at offset %u", off);
		return false;
	}

	uint8_t version;
	if (!cr_u8(&c, &version)) { snprintf(error, error_size, "truncated CIE version"); return false; }
	if (version != 1 && version != 3 && version != 4) {
		snprintf(error, error_size, "unsupported CIE version %u", version);
		return false;
	}

	// the augmentation string must be empty for this reader
	if (c.p >= c.end || *c.p != 0) {
		snprintf(error, error_size, "augmentation not supported");
		return false;
	}
	c.p++;

	if (version == 4) {
		uint8_t addr_sz, seg_sz;
		if (!cr_u8(&c, &addr_sz) || !cr_u8(&c, &seg_sz)) {
			snprintf(error, error_size, "truncated CIE address/segment size");
			return false;
		}
		if (addr_sz != 4) {
			snprintf(error, error_size, "unsupported address size %u", addr_sz);
			return false;
		}
	}

	uint32_t code_align;
	int32_t data_align;
	if (!cr_uleb(&c, &code_align) || !cr_sleb(&c, &data_align)) {
		snprintf(error, error_size, "truncated CIE alignment factors");
		return false;
	}

	uint32_t ra_reg;
	if (version == 1) {
		uint8_t v;
		if (!cr_u8(&c, &v)) { snprintf(error, error_size, "truncated CIE return address register"); return false; }
		ra_reg = v;
	} else {
		if (!cr_uleb(&c, &ra_reg)) { snprintf(error, error_size, "truncated CIE return address register"); return false; }
	}

	out->offset = off;
	out->code_align = code_align;
	out->data_align = data_align;
	out->ra_register = ra_reg;
	out->instr = c.p;
	out->instr_len = (uint32_t)(cie_end - c.p);	// the cursor never passes its end, so this is not below 0
	return true;
}

// --- public API ---

bool dwarf_frame_read(dwarf_frame_t *out, const uint8_t *debug_frame, size_t size,
                      char *error, size_t error_size) {
	memset(out, 0, sizeof(*out));
	if (!debug_frame || size < 4) {
		snprintf(error, error_size, "empty or too-small .debug_frame section");
		return false;
	}

	dwarf_frame_fde_t *fdes = NULL;
	uint32_t fde_count = 0, fde_cap = 0;
	cie_t *cies = NULL;
	uint32_t cie_count = 0, cie_cap = 0;

	size_t pos = 0;
	while (pos + 4 <= size) {
		size_t entry_start = pos;
		uint32_t length = be32(debug_frame + pos);
		pos += 4;

		if (length == 0xffffffff) { snprintf(error, error_size, "64-bit DWARF not supported"); goto fail; }
		if (length == 0) continue;
		if ((size_t)length > size - pos) {
			snprintf(error, error_size, "entry at offset %zu extends past end of section", entry_start);
			goto fail;
		}
		size_t body_end = pos + length;
		// Every entry starts with its 4-byte id: a shorter one at the section's end would be read
		// past it.
		if (length < 4u) {
			snprintf(error, error_size, "entry at offset %zu is too short for its id", entry_start);
			goto fail;
		}

		uint32_t id = be32(debug_frame + pos);
		pos += 4;

		if (id == 0xffffffff) {
			cie_t cie;
			if (!parse_cie(debug_frame, size, (uint32_t)entry_start, &cie, error, error_size))
				goto fail;
			if (cie_count >= cie_cap) {
				uint32_t nc = cie_cap ? cie_cap * 2 : 4;
				cie_t *tmp = realloc(cies, nc * sizeof(cie_t));
				if (!tmp) { snprintf(error, error_size, "out of memory"); goto fail; }
				cies = tmp;
				cie_cap = nc;
			}
			cies[cie_count++] = cie;
		} else {
			const cie_t *cie = NULL;
			for (uint32_t i = 0; i < cie_count; i++)
				if (cies[i].offset == id) { cie = &cies[i]; break; }
			if (!cie) {
				snprintf(error, error_size, "FDE references unknown CIE at offset %u", id);
				goto fail;
			}

			if (body_end - pos < 8u) {	// inside the FDE, not just inside the section
				snprintf(error, error_size, "truncated FDE location/range");
				goto fail;
			}
			uint32_t init_loc = be32(debug_frame + pos);
			pos += 4;
			uint32_t addr_range = be32(debug_frame + pos);
			pos += 4;

			uint32_t start = init_loc;
			uint32_t end = init_loc + addr_range;
			const uint8_t *fde_instr = debug_frame + pos;
			const uint8_t *fde_instr_end = debug_frame + body_end;

			frame_state_t init_st = { 0, 0, false, 0, false, 0 };
			frame_state_t st = init_st;
			bool unsupported = false;

			// run the CIE's initial instructions to establish the initial state
			cursor_t cc = { cie->instr, cie->instr + cie->instr_len, false };
			uint32_t dummy_loc = start;
			if (!run_instr(&cc, cie->code_align, cie->data_align, cie->ra_register,
			               &init_st, &st, &dummy_loc, NULL, &unsupported, error, error_size))
				goto fail;

			// run the FDE's instructions, emitting rows
			row_sink_t sink = { NULL, 0, 0, end };
			cursor_t fc = { fde_instr, fde_instr_end, false };
			uint32_t loc = start;
			if (!run_instr(&fc, cie->code_align, cie->data_align, cie->ra_register,
			               &init_st, &st, &loc, &sink, &unsupported, error, error_size)) {
				free(sink.rows);
				goto fail;
			}

			if (fde_count >= fde_cap) {
				uint32_t nc = fde_cap ? fde_cap * 2 : 4;
				dwarf_frame_fde_t *tmp = realloc(fdes, nc * sizeof(dwarf_frame_fde_t));
				if (!tmp) { snprintf(error, error_size, "out of memory"); free(sink.rows); goto fail; }
				fdes = tmp;
				fde_cap = nc;
			}
			fdes[fde_count].start = start;
			fdes[fde_count].end = end;
			fdes[fde_count].rows = sink.rows;
			fdes[fde_count].row_count = sink.count;
			fdes[fde_count].unsupported = unsupported;
			fde_count++;
		}

		pos = body_end;
	}

	out->fdes = fdes;
	out->fde_count = fde_count;
	free(cies);
	return true;

fail:
	for (uint32_t i = 0; i < fde_count; i++)
		free(fdes[i].rows);
	free(fdes);
	free(cies);
	memset(out, 0, sizeof(*out));
	return false;
}

void dwarf_frame_free(dwarf_frame_t *frames) {
	if (!frames) return;
	for (uint32_t i = 0; i < frames->fde_count; i++)
		free(frames->fdes[i].rows);
	free(frames->fdes);
	memset(frames, 0, sizeof(*frames));
}
