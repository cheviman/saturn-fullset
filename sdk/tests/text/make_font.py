# Name:         make_font.py
# Description:  Writes the text test's font (#38): font.png, a sheet of 8x16 glyphs, 16 across, and font.txt, its
#               characters in the sheet's order; and font_moved.png, the same sheet with one dot of 'A' moved one
#               column right, the control that the frame sees one dot. The glyphs are dbgio's default font
#               (code page 437, libjanus kernel/dbgio/font/default_font.c, MIT) with each row drawn twice; Á, Í, Ó
#               and Ú, which code page 437 lacks, are the capital moved down a row under É's acute, in a second
#               colour so the font's bank has two.
# Version:      0.1.0
# Created:      25-11-2026
# Modified:     25-11-2026
# Author:       Sebastian Toyos
#
#     py sdk/tests/text/make_font.py [--out <folder>]   (default: beside this script)

import argparse
import os
import re
import struct
import zlib

HERE = os.path.dirname(os.path.abspath(__file__))
DEFAULT_FONT = os.path.join(HERE, "..", "..", "janus", "libjanus", "kernel", "dbgio", "font", "default_font.c")

# The default font: 256 glyphs of 8 rows, one byte a row; dot x of a row is bit x, the least significant the
# leftmost, as font.c's _1bpp_4bpp_convert reads them (bit 0 into the first byte's high nibble).
SOURCE_ROWS = 8
SOURCE_WIDTH = 8
# The sheet: glyphs 8 dots wide and twice the source's rows high (satasset font --glyph 8x16), 16 across.
GLYPH_WIDTH = 8
GLYPH_HEIGHT = 2 * SOURCE_ROWS
ACROSS = 16
# The characters: printable ASCII, then what Spanish needs.
ASCII_FIRST = 0x20
ASCII_LAST = 0x7E
SPANISH = "áéíóúüñÁÉÍÓÚÜÑ¿¡"
# Where code page 437 has the Spanish ones (Unicode's VENDORS/MICSFT/PC/CP437.TXT); Á, Í, Ó and Ú it lacks.
CP437 = {"á": 0xA0, "é": 0x82, "í": 0xA1, "ó": 0xA2, "ú": 0xA3, "ü": 0x81, "ñ": 0xA4, "É": 0x90, "Ü": 0x9A,
	"Ñ": 0xA5, "¿": 0xA8, "¡": 0xAD}
SYNTHESIZED = {"Á": "A", "Í": "I", "Ó": "O", "Ú": "U"}
ACUTE_FROM = "É"
INK = (255, 255, 255, 255)
ACCENT = (255, 255, 0, 255)
CLEAR = (0, 0, 0, 0)
# The control's dot: the rightmost dot of 'A''s first sheet row moves one column right.
MOVED_CHAR = "A"


def source_font():
	text = open(DEFAULT_FONT, encoding="utf-8").read()
	start = text.index("_default_font_cg")
	body = text[text.index("{", start):text.index("};", start)]
	return [int(v, 16) for v in re.findall(r"0x([0-9A-Fa-f]{2})", body)]


def source_glyph(font, code):
	"""The glyph's rows, each a list of SOURCE_WIDTH booleans (ink or not)."""
	return [[bool(font[code * SOURCE_ROWS + y] >> x & 1) for x in range(SOURCE_WIDTH)] for y in range(SOURCE_ROWS)]


def glyph_of(font, ch):
	"""The 8x16 glyph of a character: rows of GLYPH_WIDTH colours."""
	if ch in SYNTHESIZED:
		base = source_glyph(font, ord(SYNTHESIZED[ch]))
		acute = source_glyph(font, CP437[ACUTE_FROM])[0]
		rows = [[ACCENT if d else CLEAR for d in acute]] + [[INK if d else CLEAR for d in r] for r in base[:-1]]
	else:
		code = CP437[ch] if ch in CP437 else ord(ch)
		rows = [[INK if d else CLEAR for d in r] for r in source_glyph(font, code)]
	return [row for row in rows for _ in range(GLYPH_HEIGHT // SOURCE_ROWS)]


def write_png(path, rows):
	"""An 8-bit RGBA PNG, filter 0 on every row."""
	def chunk(kind, data):
		return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data) & 0xFFFFFFFF)
	raw = b"".join(b"\x00" + bytes(v for px in row for v in px) for row in rows)
	header = struct.pack(">IIBBBBB", len(rows[0]), len(rows), 8, 6, 0, 0, 0)
	with open(path, "wb") as f:
		f.write(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", header) + chunk(b"IDAT", zlib.compress(raw, 9)) + chunk(b"IEND", b""))


def main():
	parser = argparse.ArgumentParser(description="Write the text test's font sheet, its characters and its control.")
	parser.add_argument("--out", default=HERE, help="the folder to write into (default: beside this script)")
	args = parser.parse_args()

	font = source_font()
	chars = [chr(c) for c in range(ASCII_FIRST, ASCII_LAST + 1)] + list(SPANISH)
	down = -(-len(chars) // ACROSS)
	sheet = [[CLEAR] * (ACROSS * GLYPH_WIDTH) for _ in range(down * GLYPH_HEIGHT)]
	for i, ch in enumerate(chars):
		x0, y0 = i % ACROSS * GLYPH_WIDTH, i // ACROSS * GLYPH_HEIGHT
		for y, row in enumerate(glyph_of(font, ch)):
			sheet[y0 + y][x0:x0 + GLYPH_WIDTH] = row
	write_png(os.path.join(args.out, "font.png"), sheet)
	with open(os.path.join(args.out, "font.txt"), "w", encoding="utf-8", newline="\n") as f:
		f.write("".join(ch + ("\n" if i % ACROSS == ACROSS - 1 else "") for i, ch in enumerate(chars)) + "\n")

	i = chars.index(MOVED_CHAR)
	x0, y0 = i % ACROSS * GLYPH_WIDTH, i // ACROSS * GLYPH_HEIGHT
	first = next(y for y in range(GLYPH_HEIGHT) if any(p != CLEAR for p in sheet[y0 + y][x0:x0 + GLYPH_WIDTH]))
	row = sheet[y0 + first]
	x = max(x for x in range(x0, x0 + GLYPH_WIDTH) if row[x] != CLEAR)
	assert x + 1 < x0 + GLYPH_WIDTH and row[x + 1] == CLEAR, "the moved dot must land on a clear dot of the glyph"
	moved = [list(r) for r in sheet]
	moved[y0 + first][x + 1] = moved[y0 + first][x]
	moved[y0 + first][x] = CLEAR
	write_png(os.path.join(args.out, "font_moved.png"), moved)
	print("font.png: %d glyphs of %dx%d; font_moved.png: %r's dot (%d, %d) moved right" % (
		len(chars), GLYPH_WIDTH, GLYPH_HEIGHT, MOVED_CHAR, x - x0, first))


if __name__ == "__main__":
	main()
