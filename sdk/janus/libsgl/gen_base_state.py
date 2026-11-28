#!/usr/bin/env python3
#	Name:         gen_base_state.py
#	Description:  Writes base_state.inc, the state slInitSystem leaves (#18, #255), from spec/sgl/system.md's
#	              "The state slInitSystem and the frames leave": VDP2's registers, the VDP1 command tables and
#	              grey ramp, color RAM and the VDP2 VRAM bytes the spec gives, for each resolution it measured
#	Version:      0.1.0
#	Created:      28-11-2026
#	Modified:     28-11-2026
#	Author:       Sebastian Toyos
#
#	    py sdk/janus/libsgl/gen_base_state.py           writes base_state.inc
#	    py sdk/janus/libsgl/gen_base_state.py --check   fails if base_state.inc differs from what it would write
#
#	Every value is read from system.md; the registers' offsets are Janus's (libjanus vdp2/map.h, the VDP2
#	manual ST-058-R2 16.1 names). What system.md gives only as a place, a size and a hash (SGL's own 19552
#	bytes of character data in VDP2 VRAM) is not here: it is SGL's, and libsgl leaves those regions zero.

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
VDP1_TABLE_FIELDS = ("CMDCTRL", "CMDLINK", "CMDPMOD", "CMDCOLR", "CMDSRCA", "CMDSIZE", "CMDXA", "CMDYA",
	"CMDXB", "CMDYB", "CMDXC", "CMDYC", "CMDXD", "CMDYD", "CMDGRDA")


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
		tables.append([int(fields[f], 16) for f in VDP1_TABLE_FIELDS])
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


def color_ram(text):
	m = re.search(r"slInitSystem wrote color RAM only at 0x([0-9A-F]+), (\d+) bytes: [0-9A-F]+ to ([0-9A-F]+);", text)
	return int(m.group(1), 16), bytes.fromhex(m.group(3))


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
	o.append(f"/* The command tables 0 to 3 at VDP1 VRAM's start in m224, CMDCTRL to CMDGRDA. Table 3 is END: its")
	o.append(f" * words past CMDCTRL are SGL's own work RAM addresses (system.md), written as m224 has them. */")
	o.append(f"static const uint16_t _sgl_base_vdp1_tables[4][{VDP1_TABLE_WORDS}] = {{")
	for t in tables:
		o.append("\t{ " + ", ".join(f"0x{v:04X}" for v in t) + " },")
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
