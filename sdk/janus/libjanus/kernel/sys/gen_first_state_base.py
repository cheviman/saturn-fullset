#!/usr/bin/env python3
#	Name:         gen_first_state_base.py
#	Description:  Writes first-state-base.inc, Janus's base state (first-state.h, #584), from spec/sgl/system.md's
#	              "The state slInitSystem and the frames leave": VDP2's registers, the rotation parameter tables in
#	              VDP2 VRAM, VDP1's command tables, Gouraud tables and registers, color RAM, for a display of 320 by
#	              224 and what changes for the other sizes measured
#	Version:      0.5.0
#	Created:      28-11-2026
#	Modified:     22-12-2026 (0.5.0: the rotation tables' screen start by the display's size checked against the four
#	              sizes, FIRST_STATE_VDP2_ROTATION_START, #677)
#	              05-12-2026 (0.3.0: of the command tables, only the words system.md says slInitSystem writes, #319, #350)
#	              09-12-2026 (0.4.0: Janus's, in kernel/sys, from libsgl's gen_base_state.py; Janus's names and step
#	              data; the TV mode's and the display's rules checked against each size's changes; VDP1's registers
#	              and the greys' address read from system.md, #584)
#	Author:       Sebastian Toyos
#
#	    py sdk/janus/libjanus/kernel/sys/gen_first_state_base.py           writes first-state-base.inc
#	    py sdk/janus/libjanus/kernel/sys/gen_first_state_base.py --check   fails if it differs from what it would write
#
#	Every value is read from system.md, the spec's record of a state measured on the console's native emulator
#	(docs/cleanroom.md: the spec is read freely on this side); the registers' offsets are Janus's (vdp2/map.h and
#	vdp1/map.h, the manuals' names). What system.md gives only as a place, a size and a hash (19552 bytes of
#	character data in VDP2 VRAM) is not here: a program puts its own there, Janus's cell set for one
#	(gen_first_state_cells.py, #362).
#
#	Three rules of Janus's are checked against each size system.md measured. Two replace a size's changes, so the data
#	holds only what they don't give: FIRST_STATE_TV_MODE gives TVMD's LSMD, VRESO and HRESO (ST-058-R2 TVMD, p. 17),
#	and FIRST_STATE_VDP1_CMDT_DISPLAY the clipping corner (width - 1, height - 1) and the local coordinates (width / 2,
#	height / 2) of command tables 0, 1 and 2 (ST-013-R3 7.1 to 7.3). The third, FIRST_STATE_VDP2_ROTATION_START, the
#	rotation parameter tables' screen start Xst and Yst (256 - width / 4, 256 - height / 4, #677), gives the sizes
#	system.md didn't measure; the four measured keep their bytes. A size whose change one of them doesn't give stops
#	the script.

import argparse
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
LIBJANUS = os.path.normpath(os.path.join(HERE, "..", ".."))
ROOT = os.path.normpath(os.path.join(LIBJANUS, "..", "..", ".."))
SPEC = os.path.join(ROOT, "spec", "sgl", "system.md")
VDP_DIR = os.path.join(LIBJANUS, "scu", "bus", "b", "vdp")
VDP2_MAP_H = os.path.join(VDP_DIR, "vdp2", "map.h")
VDP1_MAP_H = os.path.join(VDP_DIR, "vdp1", "map.h")
OUT = os.path.join(HERE, "first-state-base.inc")

SECTION = "## The state slInitSystem and the frames leave"
# The sizes system.md measured, its run for each, and the TV mode's fields for the size (ST-058-R2 TVMD, p. 17: LSMD's
# code, VRESO's, HRESO's). 320 by 224 is the base the others differ from; 704 by 480 is 704 dots (HRESO 011) of 240
# lines (VRESO 01) in double-density interlace (LSMD 11).
SIZES = (
	("320x224", "m224", 320, 224, (0b00, 0b00, 0b000)),
	("320x240", "m240tex", 320, 240, (0b00, 0b01, 0b000)),
	("320x256", "m256", 320, 256, (0b00, 0b10, 0b000)),
	("704x480", "m704", 704, 480, (0b11, 0b01, 0b011)),
)
# The rotation parameter tables (ST-058-R2 6.3, Figure 6.3): table A's place in system.md's VDP2 VRAM, table B 80H
# after it, and Xst's and Yst's integer words, their first at each table's start.
ROTATION_TABLES = (0x25E3FF00, 0x25E3FF80)
ROTATION_XST_OFFSET = 0x00
ROTATION_YST_OFFSET = 0x04
# first-state.c's FIRST_STATE_ROTATION_BASE: Xst and Yst are this less the display's size over 4.
ROTATION_START_BASE = 256
# TVMD's fields (ST-058-R2 TVMD, p. 17), first_state.c's FIRST_STATE_TVMD_*.
TVMD_LSMD_SHIFT = 6
TVMD_VRESO_SHIFT = 4
TVMD_FIELDS = 0x00F7
VDP2_REG_COUNT = 144		# 0x000 to 0x11E, the registers the frame writes (system.md, "One frame")
# The two words in that range the VDP2 manual names no register for, which system.md's table therefore
# doesn't give. 0x00C's high byte is 01 in the reference: the judge's first verdict on #18 (#259, 28-11-2026,
# "VDP2 registers: 0x0000c ref 01 cand 00"; its low byte and 0x0FE did not differ, so 0). //? What it means is not in
# spec/ (#255).
VDP2_RESERVED = {0x00C: 0x0100, 0x0FE: 0x0000}
VDP1_TABLE_WORDS = 15		# CMDCTRL to CMDGRDA; the 16th word (dummy) isn't given
VDP1_TABLE_BYTES = 32		# a command table, 16 words (ST-013-R3 5.4, p. 66)
VDP1_TABLE_FIELDS = ("CMDCTRL", "CMDLINK", "CMDPMOD", "CMDCOLR", "CMDSRCA", "CMDSIZE", "CMDXA", "CMDYA",
	"CMDXB", "CMDYB", "CMDXC", "CMDYC", "CMDXD", "CMDYD", "CMDGRDA")
# The words of each command table the base state writes are read from system.md's "Which of those words SGL writes"
# (#350, #319), never copied here: every other word keeps what was in VDP1 VRAM.
WRITTEN_HEAD = "- slInitSystem writes these, and no other word"
# Table 3 is END (system.md, "VDP1 VRAM"): its CMDCTRL is the value system.md gives; the 14 words after it are
# addresses of the program's own (a program's list writes them), 0 here.
END_TABLE = 3
# The tables FIRST_STATE_VDP1_CMDT_DISPLAY writes (first-state.h's FIRST_STATE_BASE_VDP1_*) and the fields of each.
SYSTEM_CLIP, USER_CLIP, LOCAL = 0, 1, 2
DISPLAY_FIELDS = ((SYSTEM_CLIP, "CMDXC", lambda w, h: w - 1), (SYSTEM_CLIP, "CMDYC", lambda w, h: h - 1),
	(USER_CLIP, "CMDXC", lambda w, h: w - 1), (USER_CLIP, "CMDYC", lambda w, h: h - 1),
	(LOCAL, "CMDXA", lambda w, h: w // 2), (LOCAL, "CMDYA", lambda w, h: h // 2))
# A Gouraud shading table: 4 words, one a corner (ST-013-R3 5.3, p. 64).
GOURAUD_WORDS = 4


def section():
	text = open(SPEC, encoding="utf-8").read()
	start = text.index(SECTION)
	return text[start:text.index("\n## ", start + 1)]


def subsection(text, title):
	start = text.index("### " + title)
	end = text.find("\n### ", start + 1)
	return text[start:end if end >= 0 else None]


def map_offsets(path):
	offsets = {}
	for m in re.finditer(r"#define\s+([A-Z0-9]+)\s+0x([0-9A-F]+)UL", open(path, encoding="utf-8").read()):
		offsets.setdefault(m.group(1), int(m.group(2), 16))
	return offsets


def tvmd_of(base, fields):
	lsmd, vreso, hreso = fields
	return (base & ~TVMD_FIELDS) | (lsmd << TVMD_LSMD_SHIFT) | (vreso << TVMD_VRESO_SHIFT) | hreso


def vdp2_registers(text, offsets):
	regs = subsection(text, "VDP2 registers")
	table = regs[:regs.index("Right after slInitSystem")]
	base = {}
	for name, value in re.findall(r"\b([A-Z][A-Z0-9]+) ([0-9A-F]{4})\*?", table):
		if name not in offsets:
			raise SystemExit(f"gen_first_state_base: register {name} is not in Janus's vdp2/map.h")
		base[offsets[name]] = int(value, 16)
	for offset, value in VDP2_RESERVED.items():
		base.setdefault(offset, value)
	if len(base) != VDP2_REG_COUNT:
		raise SystemExit(f"gen_first_state_base: {len(base)} VDP2 registers in system.md, the frame writes {VDP2_REG_COUNT}")
	names = {v: k for k, v in offsets.items()}
	diffs = {}
	for size, run, _w, _h, fields in SIZES:
		if run == "m224":
			if tvmd_of(base[offsets["TVMD"]], fields) != base[offsets["TVMD"]]:
				raise SystemExit("gen_first_state_base: 320 by 224's TVMD isn't the TV mode's rule")
			continue
		m = re.search(rf"\({run}\), the registers that differ from m224: ([^\n]+)", regs)
		changes = {offsets[n]: int(v, 16) for n, v in re.findall(r"([A-Z][A-Z0-9]+) ([0-9A-F]{4})", m.group(1))}
		tvmd = changes.pop(offsets["TVMD"], base[offsets["TVMD"]])
		if tvmd != tvmd_of(base[offsets["TVMD"]], fields):
			raise SystemExit(f"gen_first_state_base: {size}'s TVMD {tvmd:04X} isn't the TV mode's rule")
		diffs[size] = sorted((names[o], v) for o, v in changes.items())
	return base, diffs


def vdp1_tables(text):
	vdp1 = subsection(text, "VDP1 VRAM")
	tables = []
	for k in range(4):
		m = re.search(rf"- table {k} \(0x[0-9A-F]+\): [^:]+: ([^\n]+)", vdp1)
		fields = dict(re.findall(r"(CMD[A-Z]+) ([0-9A-F]{4})", m.group(1)))
		tables.append([int(fields[f], 16) if f in fields else None for f in VDP1_TABLE_FIELDS])
	diffs = {}
	for size, run, _w, _h, _fields in SIZES[1:]:
		m = re.search(rf"- {run}: ([^\n]+)", vdp1)
		d = {}
		# The same table can name several fields in a line ("table 0: CMDXC ..., CMDYC ...": the second has no "table k").
		for k_str, rest in re.findall(r"table (\d): ((?:CMD[A-Z]+ [0-9A-F]{4} to [0-9A-F]{4}(?:, )?)+)", m.group(1)):
			for field, old, new in re.findall(r"(CMD[A-Z]+) ([0-9A-F]{4}) to ([0-9A-F]{4})", rest):
				w = VDP1_TABLE_FIELDS.index(field)
				if tables[int(k_str)][w] != int(old, 16):
					raise SystemExit(f"gen_first_state_base: {run} table {k_str} {field} starts at {old}, not m224's")
				d[(int(k_str), w)] = int(new, 16)
		diffs[size] = d
	m = re.search(r"The (\d+) bytes at 0x([0-9A-F]+) are (\d+) groups of (\d+) words, group k holding k times "
		r"([0-9A-F]{4}) \(k = 0 to (\d+)", vdp1)
	if not m:
		raise SystemExit("gen_first_state_base: system.md's greys can't be read")
	size, address, groups, words, step, last = (int(m.group(1)), int(m.group(2), 16), int(m.group(3)),
		int(m.group(4)), int(m.group(5), 16), int(m.group(6)))
	if words != GOURAUD_WORDS or last + 1 != groups or size != 2 * words * groups:
		raise SystemExit("gen_first_state_base: system.md's greys aren't Gouraud tables of 4 words")
	greys = [k * step for k in range(groups) for _ in range(words)]
	return tables, diffs, address, greys


def check_display(tables, table_diffs):
	"""FIRST_STATE_VDP1_CMDT_DISPLAY's rule gives 320 by 224's words and every other size's changes."""
	for size, _run, w, h, _fields in SIZES:
		changes = table_diffs.get(size, {})
		for t, field, rule in DISPLAY_FIELDS:
			k = VDP1_TABLE_FIELDS.index(field)
			got = changes.get((t, k), tables[t][k])
			if got != rule(w, h):
				raise SystemExit(f"gen_first_state_base: {size}'s table {t} {field} {got:04X} isn't the display's rule")
		other = set(changes) - {(t, VDP1_TABLE_FIELDS.index(f)) for t, f, _r in DISPLAY_FIELDS}
		if other:
			raise SystemExit(f"gen_first_state_base: {size} changes table words the display's rule doesn't give: {sorted(other)}")


def written_fields(text):
	"""system.md's list of the words slInitSystem writes (#350): for each table, the fields, in VDP1_TABLE_FIELDS's
	order. Each line's byte ranges must be the fields' own, so a field misread fails here."""
	vdp1 = subsection(text, "VDP1 VRAM")
	head = vdp1.index(WRITTEN_HEAD)
	found = {}
	for k, names, ranges in re.findall(r"\n  - table (\d): ([^\n(]+?) \(([^)]+)\)[;.]", vdp1[head:]):
		names = names.strip()
		span = re.fullmatch(r"its (\d+) words, (CMD[A-Z]+) to (CMD[A-Z]+)", names)
		if span:
			first, last = VDP1_TABLE_FIELDS.index(span.group(2)), VDP1_TABLE_FIELDS.index(span.group(3))
			fields = list(range(first, last + 1))
			if len(fields) != int(span.group(1)):
				raise SystemExit(f"gen_first_state_base: table {k}: {names} isn't {span.group(1)} words")
		else:
			fields = sorted(VDP1_TABLE_FIELDS.index(f) for f in names.split(", "))
		base = int(k) * VDP1_TABLE_BYTES
		got = set()
		for r in ranges.split(", "):
			a, b = (int(x, 16) for x in r.split("-"))
			got |= set(range(a, b + 1))
		want = {base + 2 * w + i for w in fields for i in range(2)}
		if got != want:
			raise SystemExit(f"gen_first_state_base: table {k}: the fields {names} aren't the bytes ({ranges})")
		found[int(k)] = fields
	if sorted(found) != list(range(4)):
		raise SystemExit(f"gen_first_state_base: system.md's list of the words slInitSystem writes has tables {sorted(found)}")
	return [found[k] for k in range(4)]


# system.md's color RAM rule (#412): "only at <address>, <n> bytes, the <k> words after the first one: FFFF; a grey,
# bit <msb> and <level> in each of blue (bits 14 to 10), green (bits 9 to 5) and red (bits 4 to 0); <c> blues, bit 15 and
# blue <first>, <second>, ... up to <last>, green and red 0; FFFF". RGB 5:5:5 (ST-058-R2, color RAM modes 0 and 1).
CRAM_RULE = (r"slInitSystem wrote color RAM only at 0x([0-9A-F]+), (\d+) bytes, the (\d+) words after the first one: "
	r"([0-9A-F]{4}); a grey, bit (\d+) and (\d+) in each of blue \(bits 14 to 10\), green \(bits 9 to 5\) and red "
	r"\(bits 4 to 0\); (\d+) blues, bit 15 and blue (\d+), (\d+), (\d+) and so on up to (\d+), green and red 0; "
	r"([0-9A-F]{4})\.")
CRAM_BLUE_SHIFT = 10
CRAM_GREEN_SHIFT = 5
CRAM_MSB = 15		# the bit "bit 15" names in the blues, which the rule gives without a variable


def color_ram(text):
	"""The words of color RAM, made from system.md's rule (#412)."""
	m = re.search(CRAM_RULE, text)
	if not m:
		raise SystemExit("gen_first_state_base: system.md's color RAM rule can't be read")
	address, size, count = int(m.group(1), 16), int(m.group(2)), int(m.group(3))
	(first_word, msb, level, blues, blue0, blue1, blue2, blue_last, last_word) = (m.group(k) for k in range(4, 13))
	level = int(level)
	grey = (1 << int(msb)) | (level << CRAM_BLUE_SHIFT) | (level << CRAM_GREEN_SHIFT) | level
	step = int(blue1) - int(blue0)
	levels = list(range(int(blue0), int(blue_last) + 1, step))
	if int(blue2) - int(blue1) != step or len(levels) != int(blues) or levels[-1] != int(blue_last):
		raise SystemExit("gen_first_state_base: system.md's blues aren't a row of the step it gives")
	words = [int(first_word, 16), grey] + [(1 << CRAM_MSB) | (b << CRAM_BLUE_SHIFT) for b in levels] + [int(last_word, 16)]
	if len(words) != count or 2 * count != size:
		raise SystemExit(f"gen_first_state_base: the color RAM rule makes {len(words)} words, system.md says {count}")
	return address, words


def vdp2_vram(text):
	"""The regions system.md gives byte for byte (rows "+NN" of 16 bytes), and each size's changes."""
	vram = subsection(text, "VDP2 VRAM")
	regions = []
	for m in re.finditer(r"- 0x([0-9A-F]+)-0x([0-9A-F]+), (\d+) bytes, \d+ non-zero: (\+00 [^\n]+)", vram):
		start, size = int(m.group(1), 16), int(m.group(3))
		data = bytearray(size)
		for off, row in re.findall(r"\+([0-9A-F]{2}) ([0-9A-F]{32})", m.group(4)):
			data[int(off, 16):int(off, 16) + 16] = bytes.fromhex(row)
		regions.append((start, bytes(data)))
	diffs = {}
	for size, run, _w, _h, _fields in SIZES[1:]:
		m = re.search(rf"- {run}: ([^\n]+)", vram)
		diffs[size] = [(int(a, 16), bytes.fromhex(old), bytes.fromhex(new))
			for a, old, new in re.findall(r"0x([0-9A-F]+): ([0-9A-F]+) to ([0-9A-F]+)", m.group(1))]
	for size, changes in diffs.items():
		for addr, old, new in changes:
			if not any(start <= addr and addr + len(old) <= start + len(data) and
					data[addr - start:addr - start + len(old)] == old for start, data in regions):
				raise SystemExit(f"gen_first_state_base: {size}'s change at {addr:08X} starts from other bytes")
	return regions, diffs


def check_rotation(regions, diffs):
	"""FIRST_STATE_VDP2_ROTATION_START's rule gives both tables' Xst and Yst in every size system.md measured, and
	no size changes another byte of the regions."""
	for size, _run, w, h, _fields in SIZES:
		image = {start: bytearray(data) for start, data in regions}
		written = set()
		for addr, _old, new in diffs.get(size, []):
			for start, data in image.items():
				if start <= addr < start + len(data):
					data[addr - start:addr - start + len(new)] = new
			written.update(range(addr, addr + len(new)))
		rule = set()
		for table in ROTATION_TABLES:
			start = next(s for s in image if s <= table < s + len(image[s]))
			for offset, extent in ((ROTATION_XST_OFFSET, w), (ROTATION_YST_OFFSET, h)):
				at = table - start + offset
				got = int.from_bytes(image[start][at:at + 2], "big")
				if got != ROTATION_START_BASE - extent // 4:
					raise SystemExit(f"gen_first_state_base: {size}'s rotation table {table:08X} +{offset:02X} is {got:04X}, "
						f"not the rule's {ROTATION_START_BASE - extent // 4:04X}")
				rule.update((table + offset, table + offset + 1))
		other = [a for a in written - rule
			if any(a - s < len(d) and a >= s and d[a - s] != dict(regions)[s][a - s] for s, d in image.items())]
		if other:
			raise SystemExit(f"gen_first_state_base: {size} changes VRAM bytes the rotation's rule doesn't give: "
				+ ", ".join(f"{a:08X}" for a in sorted(other)))


def vdp1_registers(text, offsets):
	"""The VDP1 registers slInitSystem writes, in order, up to the first that comes again (the V-blank-out's FBCR
	writes that follow are the frames', system.md "One frame"); each a register of vdp1/map.h."""
	chips = subsection(text, "What slInitSystem writes to the chips' registers")
	m = re.search(r"\n- VDP1: ([^\n]+)", chips)
	if not m:
		raise SystemExit("gen_first_state_base: system.md's VDP1 writes can't be read")
	writes = []
	for name, value in re.findall(r"VDP1 ([A-Z]+) ([0-9A-F]{4})", m.group(1)):
		if name in (n for n, _v in writes):
			break
		if name not in offsets:
			raise SystemExit(f"gen_first_state_base: VDP1 register {name} is not in Janus's vdp1/map.h")
		writes.append((name, int(value, 16)))
	return writes


def c_words(values, per_line=8, width=4):
	out = []
	for k in range(0, len(values), per_line):
		out.append("\t" + ", ".join(f"0x{v:0{width}X}" for v in values[k:k + per_line]) + ",")
	return out


def bytes_list(o, name, blocks, what):
	"""A first_state_bytes_t list and its count, each block a static array of its own."""
	for k, (addr, data) in enumerate(blocks):
		o.append(f"static const uint8_t _{name}_{k}[{len(data)}] __aligned(4) = {{")
		o.extend(c_words(list(data), 16, 2))
		o.append("};")
	o.append(f"/* {what} */")
	o.append(f"const first_state_bytes_t {name}[] = {{")
	for k, (addr, data) in enumerate(blocks):
		o.append(f"\t{{ 0x{addr:08X}, _{name}_{k}, {len(data)} }},")
	o.append("};")
	o.append(f"const uint32_t {name}_count = {len(blocks)};")
	o.append("")


def write_text(text, vdp2_offsets, vdp1_offsets):
	base, reg_diffs = vdp2_registers(text, vdp2_offsets)
	tables, table_diffs, greys_address, greys = vdp1_tables(text)
	check_display(tables, table_diffs)
	cram_addr, cram = color_ram(text)
	regions, vram_diffs = vdp2_vram(text)
	check_rotation(regions, vram_diffs)
	vdp1_regs = vdp1_registers(text, vdp1_offsets)
	written = [sum(1 << w for w in words) for words in written_fields(text)]
	for t in range(4):
		for w in range(VDP1_TABLE_WORDS):
			if written[t] & (1 << w) and tables[t][w] is None and not (t == END_TABLE and w > 0):
				raise SystemExit(f"gen_first_state_base: system.md gives no value for table {t} {VDP1_TABLE_FIELDS[w]}, which is written")
	for t, field, _rule in DISPLAY_FIELDS:
		if not written[t] & (1 << VDP1_TABLE_FIELDS.index(field)):
			raise SystemExit(f"gen_first_state_base: the display's rule writes table {t} {field}, which isn't written")
	for size, extra in reg_diffs.items():
		if extra and size != "704x480":
			raise SystemExit(f"gen_first_state_base: {size} changes registers first-state.h has no list for: {extra}")

	o = ["/* -*- mode: c -*- */",
		"/* Written by gen_first_state_base.py from spec/sgl/system.md (#255, #584): edit the generator, not this file.",
		" * first-state.h says what each part is. */",
		""]
	o.append("/* VDP2's registers 180000H to 18011EH for 320 by 224, one word each, in offset order. 18000CH and 1800FEH")
	o.append(" * aren't in system.md: 0100 from the judge's verdict (#259), and 0000. */")
	o.append(f"const uint16_t first_state_base_vdp2_regs[{VDP2_REG_COUNT}] = {{")
	o += c_words([base[2 * k] for k in range(VDP2_REG_COUNT)])
	o.append("};")
	o.append("")
	o.append("/* 704 by 480 against 320 by 224 (system.md, m704), TVMD aside (the TV mode's). */")
	o.append("const first_state_reg_t first_state_base_vdp2_regs_704x480[] = {")
	o += [f"\t{{ {name}, 0x{v:04X} }}," for name, v in reg_diffs["704x480"]]
	o.append("};")
	o.append(f"const uint32_t first_state_base_vdp2_regs_704x480_count = {len(reg_diffs['704x480'])};")
	o.append("")
	bytes_list(o, "first_state_base_vdp2_vram", regions,
		"The VDP2 VRAM regions system.md gives byte for byte for 320 by 224: both rotation parameter tables.")
	for size, run, _w, _h, _fields in SIZES[1:]:
		bytes_list(o, f"first_state_base_vdp2_vram_{size}", [(a, new) for a, _old, new in vram_diffs[size]],
			f"{size.replace('x', ' by ')} against 320 by 224 (system.md, {run}).")
	o.append("/* The command tables 0 to 3 at VDP1 VRAM's start for 320 by 224, CMDCTRL to CMDGRDA, and the words of each")
	o.append(" * the base state writes (system.md, \"Which of those words SGL writes\", #350, #319): bit w of a table's mask is")
	o.append(" * its word w. The others are 0 here. */")
	o.append("const uint16_t first_state_base_vdp1_cmdt_masks[FIRST_STATE_BASE_VDP1_CMDT_COUNT] = { " +
		", ".join(f"0x{m:04X}" for m in written) + " };")
	o.append(f"const uint16_t first_state_base_vdp1_cmdt[FIRST_STATE_BASE_VDP1_CMDT_COUNT][FIRST_STATE_VDP1_CMDT_WORDS] = {{")
	for t, values in enumerate(tables):
		o.append("\t{ " + ", ".join(f"0x{(v or 0) if written[t] & (1 << w) else 0:04X}" for w, v in enumerate(values)) + " },")
	o.append("};")
	o.append("")
	o.append(f"/* {len(greys) // GOURAUD_WORDS} Gouraud shading tables of {GOURAUD_WORDS} words, table k's corners k times "
		f"0x{greys[GOURAUD_WORDS]:04X}. */")
	o.append(f"const uint32_t first_state_base_vdp1_greys_address = 0x{greys_address:08X};")
	o.append(f"const uint16_t first_state_base_vdp1_greys[{len(greys)}] = {{")
	o += c_words(greys)
	o.append("};")
	o.append(f"const uint32_t first_state_base_vdp1_greys_count = {len(greys)};")
	o.append("")
	o.append(f"/* Color RAM from 0x{cram_addr:08X}: {len(cram)} words. */")
	o.append(f"static const uint16_t _first_state_base_cram_words[{len(cram)}] __aligned(4) = {{")
	o += c_words(cram)
	o.append("};")
	o.append("const first_state_bytes_t first_state_base_cram[] = {")
	o.append(f"\t{{ 0x{cram_addr:08X}, _first_state_base_cram_words, {2 * len(cram)} }},")
	o.append("};")
	o.append("const uint32_t first_state_base_cram_count = 1;")
	o.append("")
	o.append("/* VDP1's registers, in the order system.md gives them. */")
	o.append("const first_state_reg_t first_state_base_vdp1_regs[] = {")
	o += [f"\t{{ {name}, 0x{v:04X} }}," for name, v in vdp1_regs]
	o.append("};")
	o.append(f"const uint32_t first_state_base_vdp1_regs_count = {len(vdp1_regs)};")
	return "\n".join(o) + "\n"


def main():
	parser = argparse.ArgumentParser()
	parser.add_argument("--check", action="store_true")
	args = parser.parse_args()
	text = write_text(section(), map_offsets(VDP2_MAP_H), map_offsets(VDP1_MAP_H))
	old = open(OUT, encoding="utf-8", newline="").read() if os.path.exists(OUT) else None
	if args.check:
		if old != text:
			print("gen_first_state_base: first-state-base.inc is out of date", file=sys.stderr)
			return 1
		return 0
	with open(OUT, "w", encoding="utf-8", newline="\n") as f:
		f.write(text)
	print("first-state-base.inc written")
	return 0


if __name__ == "__main__":
	sys.exit(main())
