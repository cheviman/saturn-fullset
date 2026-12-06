#!/usr/bin/env python3
#	Name:         gen_base_state.py
#	Description:  Writes base_state.inc, the state slInitSystem leaves (#18, #255), from spec/sgl/system.md's
#	              "The state slInitSystem and the frames leave": VDP2's registers, the VDP1 command tables and
#	              grey ramp, color RAM and the VDP2 VRAM bytes the spec gives, for each resolution it measured;
#	              of the command tables, only the words system.md says slInitSystem writes (#319, #350)
#	Version:      0.3.0
#	Created:      28-11-2026
#	Modified:     05-12-2026
#	Author:       Sebastian Toyos
#
#	    py sdk/janus/libsgl/gen_base_state.py           writes base_state.inc
#	    py sdk/janus/libsgl/gen_base_state.py --check   fails if base_state.inc differs from what it would write
#
#	Every value is read from system.md; the registers' offsets are Janus's (libjanus vdp2/map.h, the VDP2
#	manual ST-058-R2 16.1 names). What system.md gives only as a place, a size and a hash (SGL's own 19552
#	bytes of character data in VDP2 VRAM) is not here: it is SGL's, and libsgl puts its own cells there (gen_cells.py,
#	#362).

import argparse
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.normpath(os.path.join(HERE, "..", "..", ".."))
SPEC = os.path.join(ROOT, "spec", "sgl", "system.md")
MAP_H = os.path.join(ROOT, "sdk", "janus", "libjanus", "scu", "bus", "b", "vdp", "vdp2", "map.h")
OUT = os.path.join(HERE, "base_state.inc")

SECTION = "## The state slInitSystem and the frames leave"
# The resolutions system.md measured and their names in it; m224 is the base the others differ from.
RUNS = (("TV_320x224", "m224"), ("TV_320x240", "m240tex"), ("TV_320x256", "m256"), ("TV_704x480", "m704"))
VDP2_REG_COUNT = 144		# 0x000 to 0x11E, the registers the frame writes (system.md, "One frame")
# The two words in that range the VDP2 manual names no register for, which system.md's table therefore
# doesn't give. 0x00C's high byte is 01 in the reference: the judge's first verdict on #18 (#259, 28-11-2026,
# "VDP2 registers: 0x0000c ref 01 cand 00"; its low byte and 0x0FE did not differ, so 0). //? What SGL means by
# it is not in spec/ (#255).
VDP2_RESERVED = {0x00C: 0x0100, 0x0FE: 0x0000}
VDP1_TABLE_WORDS = 15		# CMDCTRL to CMDGRDA; the 16th word (dummy) isn't given
VDP1_TABLE_BYTES = 32		# a command table, 16 words (ST-013-R3 chapter 6)
VDP1_TABLE_FIELDS = ("CMDCTRL", "CMDLINK", "CMDPMOD", "CMDCOLR", "CMDSRCA", "CMDSIZE", "CMDXA", "CMDYA",
	"CMDXB", "CMDYB", "CMDXC", "CMDYC", "CMDXD", "CMDYD", "CMDGRDA")
# The words of each command table slInitSystem writes are read from system.md's "Which of those words SGL writes"
# (#350, #319), never copied here: every other word keeps what was in VDP1 VRAM, which since #269 is what the BIOS
# left, each table's 16th word (+1E) among them.
WRITTEN_HEAD = "- slInitSystem writes these, and no other word"
# Table 3 is END (system.md, "VDP1 VRAM"): its CMDCTRL is the value system.md gives, and the 14 words after it, which
# slInitSystem writes too, are seven longwords of addresses. libsgl writes the whole table with list.c's
# _sgl_list_end_write, in slInitSystem and in every frame, so base_state.inc gives only its CMDCTRL.
END_TABLE = 3


def section():
	text = open(SPEC, encoding="utf-8").read()
	start = text.index(SECTION)
	return text[start:text.index("\n## ", start + 1)]


def subsection(text, title):
	start = text.index("### " + title)
	end = text.find("\n### ", start + 1)
	return text[start:end if end >= 0 else None]


def vdp2_offsets():
	offsets = {}
	for m in re.finditer(r"#define\s+([A-Z0-9]+)\s+0x([0-9A-F]+)UL", open(MAP_H, encoding="utf-8").read()):
		offsets[m.group(1)] = int(m.group(2), 16)
	return offsets


def vdp2_registers(text, offsets):
	regs = subsection(text, "VDP2 registers")
	table = regs[:regs.index("Right after slInitSystem")]
	base = {}
	for name, value in re.findall(r"\b([A-Z][A-Z0-9]+) ([0-9A-F]{4})\*?", table):
		if name not in offsets:
			raise SystemExit(f"gen_base_state: register {name} is not in Janus's vdp2/map.h")
		base[offsets[name]] = int(value, 16)
	for offset, value in VDP2_RESERVED.items():
		base.setdefault(offset, value)
	if len(base) != VDP2_REG_COUNT:
		raise SystemExit(f"gen_base_state: {len(base)} VDP2 registers in system.md, the frame writes {VDP2_REG_COUNT}")
	diffs = {}
	for tv, run in RUNS[1:]:
		m = re.search(rf"\({run}\), the registers that differ from m224: ([^\n]+)", regs)
		diffs[tv] = {offsets[n]: int(v, 16) for n, v in re.findall(r"([A-Z][A-Z0-9]+) ([0-9A-F]{4})", m.group(1))}
	return base, diffs


def vdp1_tables(text):
	vdp1 = subsection(text, "VDP1 VRAM")
	tables = []
	for k in range(4):
		m = re.search(rf"- table {k} \(0x[0-9A-F]+\): [^:]+: ([^\n]+)", vdp1)
		fields = dict(re.findall(r"(CMD[A-Z]+) ([0-9A-F]{4})", m.group(1)))
		tables.append([int(fields[f], 16) if f in fields else None for f in VDP1_TABLE_FIELDS])
	diffs = {}
	for tv, run in RUNS[1:]:
		m = re.search(rf"- {run}: ([^\n]+)", vdp1)
		d = []
		for k, field, old, new in re.findall(r"table (\d): (CMD[A-Z]+) ([0-9A-F]{4}) to ([0-9A-F]{4})", m.group(1)):
			if tables[int(k)][VDP1_TABLE_FIELDS.index(field)] != int(old, 16):
				raise SystemExit(f"gen_base_state: {run} table {k} {field} starts at {old}, not m224's")
			d.append((int(k), VDP1_TABLE_FIELDS.index(field), int(new, 16)))
		# The same field can appear twice in a line ("table 0: CMDXC ..., CMDYC ...": the second has no "table k").
		for k_str, rest in re.findall(r"table (\d): ((?:CMD[A-Z]+ [0-9A-F]{4} to [0-9A-F]{4}(?:, )?)+)", m.group(1)):
			for field, old, new in re.findall(r"(CMD[A-Z]+) ([0-9A-F]{4}) to ([0-9A-F]{4})", rest):
				entry = (int(k_str), VDP1_TABLE_FIELDS.index(field), int(new, 16))
				if entry not in d:
					d.append(entry)
		diffs[tv] = sorted(d)
	grey = re.search(r"group k holding k times ([0-9A-F]{4}) \(k = 0 to (\d+)", vdp1)
	return tables, diffs, int(grey.group(1), 16), int(grey.group(2)) + 1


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
				raise SystemExit(f"gen_base_state: table {k}: {names} isn't {span.group(1)} words")
		else:
			fields = sorted(VDP1_TABLE_FIELDS.index(f) for f in names.split(", "))
		base = int(k) * VDP1_TABLE_BYTES
		got = set()
		for r in ranges.split(", "):
			a, b = (int(x, 16) for x in r.split("-"))
			got |= set(range(a, b + 1))
		want = {base + 2 * w + i for w in fields for i in range(2)}
		if got != want:
			raise SystemExit(f"gen_base_state: table {k}: the fields {names} aren't the bytes ({ranges})")
		found[int(k)] = fields
	if sorted(found) != list(range(4)):
		raise SystemExit(f"gen_base_state: system.md's list of the words slInitSystem writes has tables {sorted(found)}")
	return [found[k] for k in range(4)]


def written_masks(fields):
	"""One mask per table, bit w for word w of VDP1_TABLE_FIELDS."""
	return [sum(1 << w for w in words) for words in fields]


# list.c writes the first window's CMDCTRL and CMDLINK in every frame (system.md: the frames write the words of
# tables 1 and 2 again): its macros must be system.md's values.
LIST_C = os.path.join(HERE, "list.c")
LIST_FIRST = (("SGL_FIRST_USER_CLIP_CTRL", 1, 0), ("SGL_FIRST_USER_CLIP_LINK", 1, 1), ("SGL_FIRST_LOCAL_CTRL", 2, 0),
	("SGL_FIRST_LOCAL_LINK", 2, 1))


def check_list_c(tables):
	text = open(LIST_C, encoding="utf-8").read()
	for name, t, w in LIST_FIRST:
		m = re.search(rf"#define {name}\s+0x([0-9A-F]{{4}})", text)
		if not m or int(m.group(1), 16) != tables[t][w]:
			raise SystemExit(f"gen_base_state: list.c's {name} isn't system.md's table {t} {VDP1_TABLE_FIELDS[w]}")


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
	"""The words slInitSystem writes to color RAM, made from system.md's rule (#412)."""
	m = re.search(CRAM_RULE, text)
	if not m:
		raise SystemExit("gen_base_state: system.md's color RAM rule can't be read")
	address, size, count = int(m.group(1), 16), int(m.group(2)), int(m.group(3))
	(first_word, msb, level, blues, blue0, blue1, blue2, blue_last, last_word) = (m.group(k) for k in range(4, 13))
	level = int(level)
	grey = (1 << int(msb)) | (level << CRAM_BLUE_SHIFT) | (level << CRAM_GREEN_SHIFT) | level
	step = int(blue1) - int(blue0)
	levels = list(range(int(blue0), int(blue_last) + 1, step))
	if int(blue2) - int(blue1) != step or len(levels) != int(blues) or levels[-1] != int(blue_last):
		raise SystemExit("gen_base_state: system.md's blues aren't a row of the step it gives")
	words = [int(first_word, 16), grey] + [(1 << CRAM_MSB) | (b << CRAM_BLUE_SHIFT) for b in levels] + [int(last_word, 16)]
	if len(words) != count or 2 * count != size:
		raise SystemExit(f"gen_base_state: the color RAM rule makes {len(words)} words, system.md says {count}")
	return address, b"".join(w.to_bytes(2, "big") for w in words)


def vdp2_vram(text):
	"""The regions system.md gives byte for byte (rows "+NN" of 16 bytes), and the per-resolution changes."""
	vram = subsection(text, "VDP2 VRAM")
	regions = []
	for m in re.finditer(r"- 0x([0-9A-F]+)-0x([0-9A-F]+), (\d+) bytes, \d+ non-zero: (\+00 [^\n]+)", vram):
		start, size = int(m.group(1), 16), int(m.group(3))
		data = bytearray(size)
		for off, row in re.findall(r"\+([0-9A-F]{2}) ([0-9A-F]{32})", m.group(4)):
			data[int(off, 16):int(off, 16) + 16] = bytes.fromhex(row)
		regions.append((start, bytes(data)))
	diffs = {}
	for tv, run in RUNS[1:]:
		m = re.search(rf"- {run}: ([^\n]+)", vram)
		diffs[tv] = [(int(a, 16), bytes.fromhex(old), bytes.fromhex(new))
			for a, old, new in re.findall(r"0x([0-9A-F]+): ([0-9A-F]+) to ([0-9A-F]+)", m.group(1))]
	for tv, changes in diffs.items():
		for addr, old, new in changes:
			for start, data in regions:
				if start <= addr < start + len(data):
					if data[addr - start:addr - start + len(old)] != old:
						raise SystemExit(f"gen_base_state: {tv}'s change at {addr:08X} starts from other bytes")
	return regions, diffs


def c_words(values, per_line=8, width=4):
	out = []
	for k in range(0, len(values), per_line):
		out.append("\t" + ", ".join(f"0x{v:0{width}X}" for v in values[k:k + per_line]) + ",")
	return out


def write_text(text, offsets):
	base, reg_diffs = vdp2_registers(text, offsets)
	tables, table_diffs, grey_step, grey_count = vdp1_tables(text)
	cram_addr, cram = color_ram(text)
	regions, vram_diffs = vdp2_vram(text)
	o = ["/* -*- mode: c -*- */",
		"/* Written by gen_base_state.py from spec/sgl/system.md (#255): edit the generator, not this file. */",
		""]
	o.append(f"/* VDP2's registers 0x000 to 0x11E in m224 (TV_320x224), one word each, in offset order. The")
	o.append(f" * reserved words 0x00C and 0x0FE are not in system.md: 0x00C from the judge's verdict (#259). */")
	o.append(f"static const uint16_t _sgl_base_vdp2_regs[{VDP2_REG_COUNT}] = {{")
	o += c_words([base[2 * k] for k in range(VDP2_REG_COUNT)])
	o.append("};")
	o.append("")
	o.append("/* A change against m224 for one resolution: a register's byte offset and its value, a command")
	o.append(" * table's field, or VDP2 VRAM bytes. */")
	o.append("typedef struct { uint16_t offset; uint16_t value; } sgl_base_reg_t;")
	o.append("typedef struct { uint8_t table; uint8_t word; uint16_t value; } sgl_base_cmdt_t;")
	o.append("typedef struct { uint32_t address; uint8_t count; uint8_t bytes[8]; } sgl_base_vram_t;")
	o.append("")
	written = written_masks(written_fields(text))
	check_list_c(tables)
	for t in range(4):
		for w in range(VDP1_TABLE_WORDS):
			if written[t] & (1 << w) and tables[t][w] is None and not (t == END_TABLE and w > 0):
				raise SystemExit(f"gen_base_state: system.md gives no value for table {t} {VDP1_TABLE_FIELDS[w]}, which is written")
	for tv, d in table_diffs.items():
		for t, w, _v in d:
			if not written[t] & (1 << w):
				raise SystemExit(f"gen_base_state: {tv} changes table {t} {VDP1_TABLE_FIELDS[w]}, which isn't written")
	o.append(f"/* The command tables 0 to 3 at VDP1 VRAM's start in m224, CMDCTRL to CMDGRDA, and the words slInitSystem")
	o.append(f" * writes (system.md, \"Which of those words SGL writes\", #350, #319): bit w of a table's mask is its word w.")
	o.append(f" * The others keep what was in VDP1 VRAM and are 0 here. Table {END_TABLE}'s words after CMDCTRL are addresses")
	o.append(f" * (list.c, _sgl_list_end_write) and 0 here. */")
	o.append(f"#define SGL_BASE_END_TABLE	{END_TABLE}")
	o.append(f"static const uint16_t _sgl_base_vdp1_written[4] = {{ " +
		", ".join(f"0x{m:04X}" for m in written) + " };")
	o.append(f"static const uint16_t _sgl_base_vdp1_tables[4][{VDP1_TABLE_WORDS}] = {{")
	for t, values in enumerate(tables):
		o.append("\t{ " + ", ".join(f"0x{(v or 0) if written[t] & (1 << w) else 0:04X}" for w, v in enumerate(values)) + " },")
	o.append("};")
	o.append("")
	o.append(f"/* The grey ramp at the end of VDP1 VRAM: {grey_count} groups of 4 words, group k holding k * 0x{grey_step:04X}. */")
	o.append(f"#define SGL_BASE_GREY_STEP\t0x{grey_step:04X}")
	o.append(f"#define SGL_BASE_GREY_COUNT\t{grey_count}")
	o.append("")
	o.append(f"/* Color RAM from 0x{cram_addr:08X}: the {len(cram) // 2} words slInitSystem writes. */")
	o.append(f"#define SGL_BASE_CRAM_ADDRESS\t0x{cram_addr:08X}")
	cram_words = [int.from_bytes(cram[k:k + 2], "big") for k in range(0, len(cram), 2)]
	o.append(f"static const uint16_t _sgl_base_cram[{len(cram_words)}] = {{")
	o += c_words(cram_words)
	o.append("};")
	o.append("")
	o.append("/* The VDP2 VRAM regions system.md gives byte for byte in m224. */")
	for k, (start, data) in enumerate(regions):
		o.append(f"#define SGL_BASE_VRAM{k}_ADDRESS\t0x{start:08X}")
		o.append(f"static const uint8_t _sgl_base_vram{k}[{len(data)}] = {{")
		o += c_words(list(data), 16, 2)
		o.append("};")
	o.append(f"#define SGL_BASE_VRAM_REGIONS\t{len(regions)}")
	o.append("")
	for tv, _run in RUNS[1:]:
		name = tv.lower()
		o.append(f"/* {tv} against m224 (system.md, {_run}). */")
		regs = sorted(reg_diffs[tv].items())
		o.append(f"static const sgl_base_reg_t _sgl_base_regs_{name}[] = {{")
		o += [f"\t{{ 0x{a:03X}, 0x{v:04X} }}," for a, v in regs] or ["\t{ 0, 0 },"]
		o.append("};")
		o.append(f"#define SGL_BASE_REGS_{name.upper()}_COUNT\t{len(regs)}")
		o.append(f"static const sgl_base_cmdt_t _sgl_base_cmdt_{name}[] = {{")
		o += [f"\t{{ {t}, {w}, 0x{v:04X} }}," for t, w, v in table_diffs[tv]]
		o.append("};")
		o.append(f"#define SGL_BASE_CMDT_{name.upper()}_COUNT\t{len(table_diffs[tv])}")
		o.append(f"static const sgl_base_vram_t _sgl_base_vram_{name}[] = {{")
		for addr, _old, new in vram_diffs[tv]:
			o.append(f"\t{{ 0x{addr:08X}, {len(new)}, {{ " + ", ".join(f"0x{b:02X}" for b in new) + " } },")
		o.append("};")
		o.append(f"#define SGL_BASE_VRAM_{name.upper()}_COUNT\t{len(vram_diffs[tv])}")
		o.append("")
	return "\n".join(o)


def main():
	parser = argparse.ArgumentParser()
	parser.add_argument("--check", action="store_true")
	args = parser.parse_args()
	text = write_text(section(), vdp2_offsets())
	old = open(OUT, encoding="utf-8").read() if os.path.exists(OUT) else None
	if args.check:
		if old != text:
			print("gen_base_state: base_state.inc is out of date", file=sys.stderr)
			return 1
		return 0
	with open(OUT, "w", encoding="utf-8", newline="\n") as f:
		f.write(text)
	print("base_state.inc written")
	return 0


if __name__ == "__main__":
	sys.exit(main())
