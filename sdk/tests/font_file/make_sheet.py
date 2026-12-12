# Name:         make_sheet.py
# Description:  The sheet made from a BDF font (#695): a PNG of one cell a character of a characters file, in its
#               order, left to right then top to bottom, each glyph's dots placed as satasset places a font file's
#               (tools/asset/fontfile.c: a shared baseline, the pen at the cell's origin column), read by this
#               script's own BDF reader, no rasterizer between. font_file.py draws its expected frames from sheet().
#               --control moves one dot of the first glyph that has one, for the control disc.
# Version:      0.1.0
# Created:      12-12-2026
# Modified:     12-12-2026
# Author:       Sebastian Toyos

import argparse
import os
import struct
import sys
import zlib

# BDF 2.2, ENCODING: the first number of the line, -1 means unencoded.
UNENCODED = -1
# BDF 2.2, BITMAP: two hex digits a byte, eight dots a byte, the left dot in the byte's high bit.
HEX_DIGITS_PER_BYTE = 2
DOTS_PER_BYTE = 8
HIGH_BIT = 0x80
# The VDP1 character's width is a multiple of 8 dots (ST-013-R3, Figure 6.19 CMDSIZE, p. 104).
CELL_STEP = 8
# The sheet's cells a row, the last row padded with empty cells.
CELLS_ACROSS = 16
# PNG (ISO/IEC 15948, 11.2.2 IHDR): 8-bit samples, colour type 6 (truecolour with alpha), compression method 0
# (deflate), filter method 0, no interlace; and filter type 0 (None) on every scanline.
PNG_SIGNATURE = b"\x89PNG\r\n\x1a\n"
PNG_BIT_DEPTH = 8
PNG_COLOUR_TYPE = 6
PNG_COMPRESSION = 0
PNG_FILTER_METHOD = 0
PNG_INTERLACE = 0
PNG_FILTER_NONE = 0
# The sheet's ink is white, fully opaque; everything else is transparent black.
INK_RGBA = (255, 255, 255, 255)
CLEAR_RGBA = (0, 0, 0, 0)
# A font with no dot at all still has a row, as satasset's fontfile.c gives it.
MIN_CELL_H = 1
# UTF-8 byte order mark, stripped from the head of chars.txt if present.
UTF8_BOM = b"\xef\xbb\xbf"


def read_chars(path):
	"""The characters of chars.txt in order, newlines dropped."""
	with open(path, "rb") as f:
		raw = f.read()
	if raw.startswith(UTF8_BOM):
		raw = raw[len(UTF8_BOM):]
	text = raw.decode("utf-8").replace("\r\n", "\n")
	return [ch for ch in text if ch != "\n"]


def _bitmap_rows(lines, w, h):
	"""Exactly h lines of hex, the first ceil(w / 8) * 2 digits of each the row: bytes left to right, the left dot of
	a byte in its high bit."""
	digits = (w + DOTS_PER_BYTE - 1) // DOTS_PER_BYTE * HEX_DIGITS_PER_BYTE
	rows = []
	for i in range(h):
		line = lines[i].strip()
		if len(line) < digits:
			raise ValueError("a bitmap row of %d dots needs %d hex digits: %r" % (w, digits, line))
		row = []
		for x in range(w):
			at = x // DOTS_PER_BYTE * HEX_DIGITS_PER_BYTE
			byte = int(line[at:at + HEX_DIGITS_PER_BYTE], 16)
			row.append(1 if byte & (HIGH_BIT >> (x % DOTS_PER_BYTE)) else 0)
		rows.append(row)
	return rows


def read_bdf(path):
	"""(ascent, descent, glyphs) with glyphs an encoding -> (dwidth, w, h, xoff, yoff, rows)."""
	with open(path, "r", encoding="latin-1") as f:
		lines = [line.rstrip("\r\n") for line in f]

	ascent = None
	descent = None
	bb_w = bb_h = bb_x = bb_y = 0
	default_dwidth = 0
	glyphs = {}

	i = 0
	while i < len(lines):
		line = lines[i].strip()
		i += 1
		if not line:
			continue
		word = line.split()[0]
		if word == "FONT_ASCENT":
			ascent = int(line.split()[1])
		elif word == "FONT_DESCENT":
			descent = int(line.split()[1])
		elif word == "FONTBOUNDINGBOX":
			_, w, h, x, y = line.split()[:5]
			bb_w, bb_h, bb_x, bb_y = int(w), int(h), int(x), int(y)
		elif word == "DWIDTH":
			if not glyphs:
				# a DWIDTH before the first STARTCHAR is the default of every glyph
				default_dwidth = int(line.split()[1])
		elif word == "STARTCHAR":
			encoding = UNENCODED
			dwidth = default_dwidth
			w = h = xoff = yoff = 0
			rows = []
			while i < len(lines):
				inner = lines[i].strip()
				i += 1
				if not inner:
					continue
				tag = inner.split()[0]
				if tag == "ENCODING":
					encoding = int(inner.split()[1])
				elif tag == "DWIDTH":
					dwidth = int(inner.split()[1])
				elif tag == "BBX":
					_, bw, bh, bx, by = inner.split()[:5]
					w, h, xoff, yoff = int(bw), int(bh), int(bx), int(by)
				elif tag == "BITMAP":
					rows = _bitmap_rows(lines[i:i + h], w, h)
					i += h
				elif tag == "ENDCHAR":
					if encoding != UNENCODED:
						glyphs[encoding] = (dwidth, w, h, xoff, yoff, rows)
					break
	if ascent is None:
		# BDF 2.2: the bounding box is relative to the baseline, so h + y is the ascent
		ascent = bb_h + bb_y
	if descent is None:
		descent = -bb_y
	return ascent, descent, glyphs


def ink(glyph):
	"""(x0, y0, iw, ih, dots) of the trimmed ink, or None when no dot is set.
	dots are (x, y) over the ink's own box, y counted down from its top row."""
	_, w, h, xoff, yoff, rows = glyph
	dots = [(x, y) for y in range(h) for x in range(w) if rows[y][x]]
	if not dots:
		return None
	left = min(x for x, _ in dots)
	right = max(x for x, _ in dots)
	top = min(y for _, y in dots)
	bottom = max(y for _, y in dots)
	# rows below the baseline; negative is above
	x0 = xoff + left
	y0 = -(yoff + h) + top
	iw = right - left + 1
	ih = bottom - top + 1
	trimmed = [(x - left, y - top) for x, y in dots]
	return (x0, y0, iw, ih, trimmed)


def place(inks, ascent, descent):
	"""(cell_w, cell_h, baseline, origin) over every glyph that has ink."""
	placed = [i for i in inks if i is not None]
	if not placed:
		return (CELL_STEP, MIN_CELL_H, 0, 0)
	origin = max(0, max(-x0 for x0, _, _, _, _ in placed))
	baseline = max(ascent if ascent > 0 else 0, max(-y0 for x0, y0, _, _, _ in placed))
	below = max(descent if descent > 0 else 0, max(y0 + ih for x0, y0, _, ih, _ in placed))
	widest = max(origin + x0 + iw for x0, y0, iw, _, _ in placed)
	cell_w = ((widest + CELL_STEP - 1) // CELL_STEP) * CELL_STEP
	cell_h = baseline + below
	if cell_h == 0:
		cell_h = MIN_CELL_H
	return (cell_w, cell_h, baseline, origin)


def sheet(bdf_path, chars):
	"""(cell_w, cell_h, baseline, origin, cells): one cell per character, cell_h rows of 0/1."""
	ascent, descent, glyphs = read_bdf(bdf_path)
	inks = []
	for ch in chars:
		glyph = glyphs.get(ord(ch))
		if glyph is None:
			sys.stderr.write("make_sheet: U+%04X has no glyph\n" % ord(ch))
			sys.exit(1)
		inks.append(ink(glyph))
	cell_w, cell_h, baseline, origin = place(inks, ascent, descent)
	cells = []
	for entry in inks:
		cell = [[0] * cell_w for _ in range(cell_h)]
		if entry is not None:
			x0, y0, _, _, dots = entry
			for x, y in dots:
				cell[baseline + y0 + y][origin + x0 + x] = 1
		cells.append(cell)
	return (cell_w, cell_h, baseline, origin, cells)


def write_png(path, rows):
	"""rows is a list of rows of (r, g, b, a); 8-bit RGBA, one zlib-compressed IDAT."""
	height = len(rows)
	width = len(rows[0]) if rows else 0
	raw = bytearray()
	for row in rows:
		raw.append(PNG_FILTER_NONE)
		for r, g, b, a in row:
			raw += bytes((r, g, b, a))
	idat = zlib.compress(bytes(raw))

	def chunk(tag, data):
		body = tag + data
		return (struct.pack(">I", len(data)) + body +
				struct.pack(">I", zlib.crc32(body) & 0xFFFFFFFF))

	ihdr = struct.pack(">IIBBBBB", width, height, PNG_BIT_DEPTH, PNG_COLOUR_TYPE, PNG_COMPRESSION,
		PNG_FILTER_METHOD, PNG_INTERLACE)
	with open(path, "wb") as f:
		f.write(PNG_SIGNATURE)
		f.write(chunk(b"IHDR", ihdr))
		f.write(chunk(b"IDAT", idat))
		f.write(chunk(b"IEND", b""))


def _move_first_dot(cell):
	"""Moves the cell's first dot, rows top to bottom and dots left to right, one dot right, or left when the dot
	right of it is on or past the cell: either way onto a dot that is off, so the control changes two dots."""
	for y, row in enumerate(cell):
		for x, dot in enumerate(row):
			if dot:
				to = x + 1 if x + 1 < len(row) and not row[x + 1] else x - 1
				if to < 0 or row[to]:
					raise ValueError("the first dot (%d, %d) has no free dot beside it" % (x, y))
				row[x] = 0
				row[to] = 1
				return


def main(argv):
	parser = argparse.ArgumentParser(description="Write a PNG sheet of BDF glyph cells.")
	parser.add_argument("bdf", help="the BDF bitmap font")
	parser.add_argument("chars", help="the characters to draw, one sheet order")
	parser.add_argument("out", help="the PNG to write")
	parser.add_argument("--control", action="store_true",
		help="the control sheet: the first dot (top row, leftmost) of the first glyph that has one moved one dot "
		"right (or left), onto a dot that is off")
	args = parser.parse_args(argv)

	cell_w, cell_h, baseline, origin, cells = sheet(args.bdf, read_chars(args.chars))
	if args.control:
		_move_first_dot(next(cell for cell in cells if any(any(row) for row in cell)))

	rows = (len(cells) + CELLS_ACROSS - 1) // CELLS_ACROSS
	pixels = [[CLEAR_RGBA] * (CELLS_ACROSS * cell_w) for _ in range(rows * cell_h)]
	for n, cell in enumerate(cells):
		col0 = (n % CELLS_ACROSS) * cell_w
		row0 = (n // CELLS_ACROSS) * cell_h
		for y in range(cell_h):
			for x in range(cell_w):
				if cell[y][x]:
					pixels[row0 + y][col0 + x] = INK_RGBA

	write_png(args.out, pixels)
	print("make_sheet: %d glyphs of %dx%d, baseline %d, origin %d" %
		  (len(cells), cell_w, cell_h, baseline, origin))
	return 0


if __name__ == "__main__":
	sys.exit(main(sys.argv[1:]))