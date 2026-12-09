#!/usr/bin/env python3
#	Name:         gen_first_state_cells.py
#	Description:  Writes first-state-cells.bin and first-state-cells.inc, Janus's cell set (first-state.h): 9664 bytes
#	              of 8 by 8 cells in 256 colors from the font Janus's dbgio already has
#	Version:      0.2.0
#	Created:      03-12-2026
#	Modified:     09-12-2026 (0.2.0: Janus's, in kernel/sys, from libsgl's gen_cells.py; the .inc holds the rows only,
#	              which first-state-cells.c puts in first_state_cells, #584)
#	Author:       Sebastian Toyos
#
#	    py sdk/janus/libjanus/kernel/sys/gen_first_state_cells.py           writes the .bin and the .inc
#	    py sdk/janus/libjanus/kernel/sys/gen_first_state_cells.py --check   fails if either differs from what it writes
#
#	The source is libjanus's dbgio font (kernel/dbgio/font/default_font.c, libyaul's, MIT: sdk/janus/LICENSE),
#	read from that file at run time, never copied here: 256 characters of 8 by 8 pixels, one byte a row, bit 0
#	the leftmost pixel (its own 1bpp-to-4bpp conversion in font.c reads it so).
#
#	The layout (docs/decisions.md, #362): 151 cells of 256 colors, 64 bytes each, cell k the font's character k + 1,
#	so the block copied 0x40 bytes past the start of an area of cells puts character c at 0x40 x c from that start,
#	as a pattern name's character number reaches it. 256 colors: a cell of them is 64 bytes, one byte a dot
#	(ST-058-R2 4.4, Character Pattern). A lit dot is color 1, the rest 0 (color 0 of a cell is transparent).
#	151 cells: the 9664 bytes libsgl copies to the two places spec/sgl/system.md gives for SGL's own cells ("VDP2
#	VRAM": 0x25E00040-0x25E025FF and 0x25E60040-0x25E625FF), where the judge replaces the block with SGL's on the
#	spec side's machine only (#362); nothing of SGL's is here.
#
#	first-state-cells.bin is the block byte for byte (the file the judge is given, with its SHA-256);
#	first-state-cells.inc is the same bytes as the rows of a C initializer, which first-state-cells.c puts in its one
#	array, so the build needs no step of its own and no .incbin path (the assembler gcc drives doesn't get the -I
#	folders). A test that needs the block a second time includes the .inc in an array of its own.

import argparse
import hashlib
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
LIBJANUS = os.path.normpath(os.path.join(HERE, "..", ".."))
FONT = os.path.join(LIBJANUS, "kernel", "dbgio", "font", "default_font.c")
OUT_BIN = os.path.join(HERE, "first-state-cells.bin")
OUT_INC = os.path.join(HERE, "first-state-cells.inc")
HEADER = os.path.join(HERE, "first-state.h")

# The block's size, first-state.h's FIRST_STATE_CELLS_BYTES (checked against the header).
BLOCK_BYTES = 9664
# An 8 by 8 cell of 256 colors: one byte a dot (ST-058-R2 4.4).
CELL_SIDE = 8
CELL_BYTES = CELL_SIDE * CELL_SIDE
CELL_COUNT = BLOCK_BYTES // CELL_BYTES
# The first character the block holds: cell 0 of the block is character 1 and character 0 (the empty one) is left
# out, so the block starts one cell, 0x40 bytes, into its area.
FIRST_CHARACTER = 1
# The dbgio font: 256 characters, one byte a row (default_font.c: FONT_1BPP_CPD_SIZE 2048).
FONT_CHARACTERS = 256
FONT_BYTES = FONT_CHARACTERS * CELL_SIDE
# A lit dot's color, and the background's (transparent: color 0 of a 256-color cell, ST-058-R2).
LIT = 1
UNLIT = 0
INC_ROW = 16


def read_font():
	text = open(FONT, encoding="utf-8").read()
	m = re.search(r"_default_font_cg\[[^\]]*\][^=]*=\s*\{(.*?)\};", text, re.S)
	if not m:
		raise ValueError(f"no _default_font_cg in {FONT}")
	data = bytes(int(x, 16) for x in re.findall(r"0x([0-9A-Fa-f]{2})", m.group(1)))
	if len(data) != FONT_BYTES:
		raise ValueError(f"{FONT}: {len(data)} bytes of font, not {FONT_BYTES}")
	return data


def header_bytes():
	m = re.search(r"#define\s+FIRST_STATE_CELLS_BYTES\s+(\d+)", open(HEADER, encoding="utf-8").read())
	if not m:
		raise ValueError(f"no FIRST_STATE_CELLS_BYTES in {HEADER}")
	return int(m.group(1))


def make_block(font):
	assert CELL_COUNT * CELL_BYTES == BLOCK_BYTES
	assert FIRST_CHARACTER + CELL_COUNT <= FONT_CHARACTERS
	out = bytearray()
	for k in range(CELL_COUNT):
		c = FIRST_CHARACTER + k
		for row in font[c * CELL_SIDE:(c + 1) * CELL_SIDE]:
			for x in range(CELL_SIDE):
				out.append(LIT if (row >> x) & 1 else UNLIT)
	return bytes(out)


def make_inc(block):
	sha = hashlib.sha256(block).hexdigest()
	lines = [
		"/* Written by gen_first_state_cells.py from dbgio's font: do not edit (#362, #584). The rows of a C",
		" * initializer: first-state-cells.c's first_state_cells. */",
		f"/* {len(block)} bytes, SHA-256 {sha} */",
	]
	for i in range(0, len(block), INC_ROW):
		lines.append("\t" + ", ".join(f"0x{b:02X}" for b in block[i:i + INC_ROW]) + ",")
	return "\n".join(lines) + "\n"


def main():
	parser = argparse.ArgumentParser(description="Writes Janus's cell set (first-state-cells.bin, .inc) from dbgio's font.")
	parser.add_argument("--check", action="store_true", help="fail if the files differ from what would be written")
	args = parser.parse_args()

	if header_bytes() != BLOCK_BYTES:
		print(f"gen_first_state_cells.py: first-state.h's FIRST_STATE_CELLS_BYTES isn't {BLOCK_BYTES}")
		return 1

	block = make_block(read_font())
	inc = make_inc(block)

	if args.check:
		bad = []
		if not os.path.isfile(OUT_BIN) or open(OUT_BIN, "rb").read() != block:
			bad.append("first-state-cells.bin")
		if not os.path.isfile(OUT_INC) or open(OUT_INC, encoding="utf-8", newline="").read() != inc:
			bad.append("first-state-cells.inc")
		if bad:
			print(f"gen_first_state_cells.py: {' and '.join(bad)} differ from what it writes: run it")
			return 1
		return 0

	with open(OUT_BIN, "wb") as f:
		f.write(block)
	with open(OUT_INC, "w", encoding="utf-8", newline="\n") as f:
		f.write(inc)
	print(f"first-state-cells.bin: {len(block)} bytes, SHA-256 {hashlib.sha256(block).hexdigest()}")
	return 0


if __name__ == "__main__":
	sys.exit(main())
