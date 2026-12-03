#!/usr/bin/env python3
#	Name:         gen_cells.py
#	Description:  Writes cells.bin and cells.inc, libsgl's own 9664 bytes of 8 by 8 cells that slInitSystem
#	              copies to VDP2 VRAM's two cell regions (#362), from the font Janus's dbgio already has
#	Version:      0.1.0
#	Created:      03-12-2026
#	Modified:     03-12-2026
#	Author:       Sebastian Toyos
#
#	    py sdk/janus/libsgl/gen_cells.py           writes cells.bin and cells.inc
#	    py sdk/janus/libsgl/gen_cells.py --check   fails if either differs from what it would write
#
#	The source is libjanus's dbgio font (kernel/dbgio/font/default_font.c, libyaul's, MIT: sdk/janus/LICENSE),
#	read from that file at run time, never copied here: 256 characters of 8 by 8 pixels, one byte a row, bit 0
#	the leftmost pixel (its own 1bpp-to-4bpp conversion in font.c reads it so). Nothing of SGL's is here:
#	spec/sgl/system.md gives the regions' place, size and hash, not their bytes, and the judge replaces this
#	block with SGL's on the spec side's machine only (#362).
#
#	The layout, a decision (docs/decisions.md, #362): 151 cells of 256 colors, 64 bytes each, cell k the
#	font's character k + 1, so character c sits at 0x40 x c from VRAM's start, as a pattern name's character
#	number reaches it. Why 256 colors: the CHCTLA system.md gives (1010) sets NBG0's and NBG1's character
#	color count to 256 colors (ST-058-R2 CHCTLA, N0CHCN and N1CHCN), and slPrint's pattern names step by 2
#	per character (spec/sgl/print.md: "AB" gave 0082 0084), one 64-byte cell each. A lit pixel is color 1,
#	which slInitSystem leaves white (system.md, "Color RAM": its first word written is FFFF), the rest 0.
#	//? What SGL uses its cells for, and which color it draws them in, is not measured (#362): no program
#	depends on these bytes.
#
#	cells.bin is the block byte for byte (the file the judge is given, with its SHA-256); cells.inc is the
#	same bytes as a C array, which system.c includes, so the build needs no step of its own and no .incbin
#	path (the assembler gcc drives doesn't get the -I folders).

import argparse
import hashlib
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.normpath(os.path.join(HERE, "..", "..", ".."))
FONT = os.path.join(ROOT, "sdk", "janus", "libjanus", "kernel", "dbgio", "font", "default_font.c")
OUT_BIN = os.path.join(HERE, "cells.bin")
OUT_INC = os.path.join(HERE, "cells.inc")

# The two regions' size (spec/sgl/system.md, "VDP2 VRAM": 0x25E00040-0x25E025FF and 0x25E60040-0x25E625FF).
BLOCK_BYTES = 9664
# An 8 by 8 cell of 256 colors: one byte a pixel (ST-058-R2, character patterns).
CELL_SIDE = 8
CELL_BYTES = CELL_SIDE * CELL_SIDE
CELL_COUNT = BLOCK_BYTES // CELL_BYTES
# The first character the block holds: the regions start 0x40 bytes into VRAM, one 64-byte cell, so cell 0 of
# the block is character 1 and character 0 (the empty one) is left out.
FIRST_CHARACTER = 1
# The dbgio font: 256 characters, one byte a row (default_font.c: FONT_1BPP_CPD_SIZE 2048).
FONT_CHARACTERS = 256
FONT_BYTES = FONT_CHARACTERS * CELL_SIDE
# A lit pixel's color, and the background's (transparent: color 0 of a 256-color cell, ST-058-R2).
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
		"/* Written by gen_cells.py from cells.bin's bytes: do not edit (#362). */",
		f"/* {len(block)} bytes, SHA-256 {sha} */",
		"",
		f"#define SGL_CELLS_BYTES\t\t{len(block)}",
		"",
		"static const uint8_t _sgl_cells[SGL_CELLS_BYTES] __aligned(4) = {",
	]
	for i in range(0, len(block), INC_ROW):
		lines.append("\t" + ", ".join(f"0x{b:02X}" for b in block[i:i + INC_ROW]) + ",")
	lines.append("};")
	return "\n".join(lines) + "\n"


def main():
	parser = argparse.ArgumentParser(description="Writes libsgl's cells (cells.bin, cells.inc) from dbgio's font.")
	parser.add_argument("--check", action="store_true", help="fail if the files differ from what would be written")
	args = parser.parse_args()

	block = make_block(read_font())
	inc = make_inc(block)

	if args.check:
		bad = []
		if not os.path.isfile(OUT_BIN) or open(OUT_BIN, "rb").read() != block:
			bad.append("cells.bin")
		if not os.path.isfile(OUT_INC) or open(OUT_INC, encoding="utf-8", newline="").read() != inc:
			bad.append("cells.inc")
		if bad:
			print(f"gen_cells.py: {' and '.join(bad)} differ from what gen_cells.py writes: run it")
			return 1
		return 0

	with open(OUT_BIN, "wb") as f:
		f.write(block)
	with open(OUT_INC, "w", encoding="utf-8", newline="\n") as f:
		f.write(inc)
	print(f"cells.bin: {len(block)} bytes, SHA-256 {hashlib.sha256(block).hexdigest()}")
	return 0


if __name__ == "__main__":
	sys.exit(main())
