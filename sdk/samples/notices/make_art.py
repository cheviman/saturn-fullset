#!/usr/bin/env python3
"""
Name:         make_art.py
Description:  Writes what the notices sample carries (#1095), beside this script: font.png and font.txt, a game's letters, 8x16
              dots in two colours; sky.png, a background of 64x64 dots that meets itself on every side; and LEVEL.BIN, the
              level: a mark, the colour of each of the display's 40x28 cells, and 0 to the end of the sector.
Version:      0.1.0
Created:      27-12-2026
Author:       Sebastian Toyos

The letters are Pixel Operator's (Jayvee Enaguas, CC0), the file sdk/tests/font_file/fonts carries, at the 16 dots it is
drawn for, each in the middle of its 8 dots and with its lower half in the second colour. It needs Pillow.

    python3 sdk/samples/notices/make_art.py
"""

import struct
import zlib
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont

HERE = Path(__file__).resolve().parent
FONT = HERE.parents[1] / "tests" / "font_file" / "fonts" / "PixelOperator.ttf"
CHARS = [chr(c) for c in range(0x20, 0x7F)] + list("áéíóúüñÉÜÑ¿¡")
ACROSS = 16
CLEAR = (0, 0, 0, 0)
INK = ((255, 255, 255, 255), (200, 184, 232, 255))
SIDE = 64


def png(path, rows):
	"""An 8-bit RGBA PNG, filter 0 on every row."""
	def chunk(kind, data):
		return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data) & 0xFFFFFFFF)
	raw = b"".join(b"\0" + bytes(v for dot in row for v in dot) for row in rows)
	head = struct.pack(">IIBBBBB", len(rows[0]), len(rows), 8, 6, 0, 0, 0)
	path.write_bytes(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", head) + chunk(b"IDAT", zlib.compress(raw, 9)) + chunk(b"IEND", b""))


def letters():
	font = ImageFont.truetype(str(FONT), 16)
	rows = [[CLEAR] * (8 * ACROSS) for _ in range(16 * -(-len(CHARS) // ACROSS))]
	for i, char in enumerate(CHARS):
		glyph = Image.new("1", (24, 16))
		draw = ImageDraw.Draw(glyph)
		draw.fontmode = "1"
		draw.text((8, 0), char, font=font, fill=1)
		box = glyph.getbbox()
		if box is None:
			continue
		left = box[0] - (8 - (box[2] - box[0])) // 2
		for y in range(16):
			for x in range(8):
				if glyph.getpixel((left + x, y)):
					rows[i // ACROSS * 16 + y][i % ACROSS * 8 + x] = INK[y // 9]
	png(HERE / "font.png", rows)
	lines = ["".join(CHARS[i:i + ACROSS]) for i in range(0, len(CHARS), ACROSS)]
	(HERE / "font.txt").write_text("\n".join(lines) + "\n", encoding="utf-8", newline="\n")


def sky():
	"""Two hills of diamonds, one of each colour, over the back screen."""
	rows = [[CLEAR] * SIDE for _ in range(SIDE)]
	for cx, cy, size, colour in ((16, 16, 11, (88, 40, 112, 255)), (48, 48, 15, (72, 32, 104, 255)), (48, 16, 4, (112, 56, 128, 255)),
			(16, 48, 6, (104, 48, 120, 255))):
		for y in range(SIDE):
			for x in range(SIDE):
				if abs(x - cx) + abs(y - cy) <= size:
					rows[y][x] = colour
	png(HERE / "sky.png", rows)


def level():
	cells = bytes(min(7, abs((x + 3 * y) % 16 - 8)) for y in range(28) for x in range(40))
	(HERE / "LEVEL.BIN").write_bytes((b"LVL1" + cells).ljust(2048, b"\0"))


letters()
sky()
level()
