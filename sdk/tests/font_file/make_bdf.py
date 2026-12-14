# Name:         make_bdf.py
# Description:  The BDF font made from a TrueType font with our own rasterizer (#751): satasset draws each character
#               of a characters file at 1 bit (stb_truetype), and this script writes what it drew as BDF 2.1, each
#               glyph's ink box placed from the pen and the baseline, its advance as DWIDTH. font_file's
#               fonts/PixelOperator-24.bdf is its output:
#                 py make_bdf.py --satasset <satasset> fonts/PixelOperator.ttf bitmap/chars.txt
#                     fonts/PixelOperator-24.bdf --size 24
# Version:      0.1.0
# Created:      14-12-2026
# Modified:     14-12-2026
# Author:       Sebastian Toyos

import argparse
import os
import re
import subprocess
import sys
import tempfile

# BDF 2.1 spec: the version string that starts every BDF file.
BDF_VERSION = "2.1"
# BDF 2.1, SIZE <points> <x-dpi> <y-dpi>: at 72 dots an inch a point is a dot, so the point size is the dots to
# the em.
BDF_RESOLUTION_DPI = 72
# BDF 2.1, SWIDTH: the advance in thousandths of the point size.
SWIDTH_SCALE = 1000
# satasset's --levels takes the levels a dot is cut to, not the bits: FONTFILE_LEVELS_1BIT (tools/asset/
# fontfile.h) is 2, the two levels of a 1-bit dot, and FONTFILE_LEVELS_4BIT is 16. satasset refuses any
# other value, so a 1-bit BDF asks for 2 here.
LEVELS_1BIT = 2
# In font.c a dot is 4 bits, so a byte holds two dots.
DOTS_PER_BYTE = 2
# In font.c the high nibble holds the leftmost (even-column) dot and the low nibble the right (odd-column).
HIGH_NIBBLE_SHIFT = 4
# The mask for a single nibble.
NIBBLE_MASK = 0x0F
# In the BDF BITMAP section a byte holds 8 dots (leftmost in bit 7).
BDF_DOTS_PER_BYTE = 8

# Characters file: import read_chars from the sibling make_sheet module.
SCRIPT_DIR = os.path.dirname(os.path.abspath(__file__))


def run_satasset(satasset, ttf, chars, tmp_dir, size):
	"""Run satasset to rasterize the font; return (header_path, source_path)."""
	header = os.path.join(tmp_dir, "font.h")
	source = os.path.join(tmp_dir, "font.c")
	cmd = [
		satasset, "font", ttf, chars, source, header, "font",
		"--size", str(size),
		"--levels", str(LEVELS_1BIT),
		"--widths",
	]
	result = subprocess.run(cmd, capture_output=True, text=True)
	if result.returncode != 0:
		sys.stderr.write(result.stderr)
		sys.exit(1)
	return header, source


def parse_defines(header_path):
	"""Read the #define lines from the header; return a dict of name -> int value."""
	pattern = re.compile(r"#define\s+FONT_(\w+)\s+(\d+)")
	defines = {}
	with open(header_path, "r") as f:
		for line in f:
			m = pattern.match(line.strip())
			if m:
				defines[m.group(1)] = int(m.group(2))
	return defines


def parse_byte_array(source_path, array_name):
	"""Read a const uint8_t array from the C source; return a list of int values."""
	decl_pattern = re.compile(
		r"const\s+uint8_t\s+" + re.escape(array_name) + r"\[.*?\]\s*(?:__attribute__\(\(.*?\)\)\s*)?=\s*\{"
	)
	values = []
	in_array = False
	with open(source_path, "r") as f:
		for line in f:
			stripped = line.strip()
			if not in_array:
				if decl_pattern.search(stripped):
					in_array = True
				continue
			if stripped == "};":
				break
			# Extract hex values like 0x1F, possibly multiple per line.
			for m in re.finditer(r"0x([0-9A-Fa-f]{2})", stripped):
				values.append(int(m.group(1), 16))
	return values


def glyph_bitmap(data, glyph_w, glyph_h):
	"""Extract a glyph's bitmap as a list of rows, each row a list of 0/1 dots.
	data is the glyph's bytes (glyph_size long), 4 bits a dot.
	Row y starts at byte y*(glyph_w//2). Dot x is in byte x//2: high nibble when x is even, low when odd."""
	row_bytes = glyph_w // DOTS_PER_BYTE
	rows = []
	for y in range(glyph_h):
		row = []
		for x in range(glyph_w):
			byte_idx = y * row_bytes + x // DOTS_PER_BYTE
			if x % DOTS_PER_BYTE == 0:
				# Even column: high nibble.
				nibble = (data[byte_idx] >> HIGH_NIBBLE_SHIFT) & NIBBLE_MASK
			else:
				# Odd column: low nibble.
				nibble = data[byte_idx] & NIBBLE_MASK
			row.append(1 if nibble else 0)
		rows.append(row)
	return rows


def trim_ink(bitmap, glyph_w, glyph_h, origin_x, baseline):
	"""Trim the bitmap to its ink bounding box. Returns (xoff, yoff, w, h, trimmed_rows) or None if empty.
	xoff is relative to the pen (origin_x); yoff is BDF-style (baseline - bottom_row - 1)."""
	min_x, max_x = glyph_w, -1
	min_y, max_y = glyph_h, -1
	for y in range(glyph_h):
		for x in range(glyph_w):
			if bitmap[y][x]:
				min_x = min(min_x, x)
				max_x = max(max_x, x)
				min_y = min(min_y, y)
				max_y = max(max_y, y)
	if max_x < 0:
		return None
	xoff = min_x - origin_x
	yoff = baseline - (max_y + 1)
	w = max_x - min_x + 1
	h = max_y - min_y + 1
	trimmed = []
	for y in range(min_y, max_y + 1):
		trimmed.append(bitmap[y][min_x:max_x + 1])
	return (xoff, yoff, w, h, trimmed)


def font_bounding_box(all_glyphs):
	"""Compute the FONTBOUNDINGBOX over all glyphs: (w, h, xoff, yoff).
	all_glyphs is a list of (xoff, yoff, w, h) tuples for glyphs that have ink."""
	if not all_glyphs:
		return (0, 0, 0, 0)
	min_x = min(g[0] for g in all_glyphs)
	max_x = max(g[0] + g[2] for g in all_glyphs)
	min_y = min(g[1] for g in all_glyphs)
	max_y = max(g[1] + g[3] for g in all_glyphs)
	w = max_x - min_x
	h = max_y - min_y
	return (w, h, min_x, min_y)


def write_bdf(out_path, ttf_name, size, baseline, glyph_h, chars, glyph_entries):
	"""Write the BDF 2.1 file."""
	fb_w, fb_h, fb_xoff, fb_yoff = font_bounding_box(
		[(e[5], e[6], e[3], e[4]) for e in glyph_entries if e[7] is not None]
	)

	with open(out_path, "w", newline="\n") as f:
		f.write("STARTFONT %s\n" % BDF_VERSION)
		f.write("COMMENT made by make_bdf.py from %s at %d dots to the em, 1 bit\n" % (ttf_name, size))
		f.write("FONT make_bdf-%s-%d\n" % (os.path.splitext(ttf_name)[0], size))
		f.write("SIZE %d %d %d\n" % (size, BDF_RESOLUTION_DPI, BDF_RESOLUTION_DPI))
		f.write("FONTBOUNDINGBOX %d %d %d %d\n" % (fb_w, fb_h, fb_xoff, fb_yoff))
		f.write("STARTPROPERTIES 2\n")
		f.write("FONT_ASCENT %d\n" % baseline)
		f.write("FONT_DESCENT %d\n" % (glyph_h - baseline))
		f.write("ENDPROPERTIES\n")
		f.write("CHARS %d\n" % len(chars))

		for ch, advance, swidth, w, h, xoff, yoff, rows in glyph_entries:
			code_point = ord(ch)
			f.write("STARTCHAR U+%04X\n" % code_point)
			f.write("ENCODING %d\n" % code_point)
			f.write("SWIDTH %d 0\n" % swidth)
			f.write("DWIDTH %d 0\n" % advance)
			if rows is not None:
				f.write("BBX %d %d %d %d\n" % (w, h, xoff, yoff))
				f.write("BITMAP\n")
				bytes_per_row = (w + BDF_DOTS_PER_BYTE - 1) // BDF_DOTS_PER_BYTE
				for row in rows:
					hex_line = []
					for byte_idx in range(bytes_per_row):
						byte_val = 0
						for bit in range(BDF_DOTS_PER_BYTE):
							col = byte_idx * BDF_DOTS_PER_BYTE + bit
							if col < w and row[col]:
								byte_val |= 0x80 >> bit
						hex_line.append("%02X" % byte_val)
					f.write("".join(hex_line) + "\n")
			else:
				f.write("BBX 0 0 0 0\n")
				f.write("BITMAP\n")
			f.write("ENDCHAR\n")

		f.write("ENDFONT\n")


def main(argv):
	parser = argparse.ArgumentParser(description="Convert a TrueType font to BDF via satasset.")
	parser.add_argument("--satasset", required=True, help="path to the satasset binary")
	parser.add_argument("--size", required=True, type=int, help="dots to the em")
	parser.add_argument("ttf", help="the TrueType font file")
	parser.add_argument("chars", help="the characters file")
	parser.add_argument("out", help="the BDF output file")
	args = parser.parse_args(argv)

	ttf_name = os.path.basename(args.ttf)

	with tempfile.TemporaryDirectory() as tmp_dir:
		header_path, source_path = run_satasset(args.satasset, args.ttf, args.chars, tmp_dir, args.size)
		defines = parse_defines(header_path)

		glyph_w = defines["GLYPH_WIDTH"]
		glyph_h = defines["GLYPH_HEIGHT"]
		num_glyphs = defines["GLYPHS"]
		glyph_size = defines["GLYPH_SIZE"]
		baseline = defines["BASELINE"]
		origin_x = defines["ORIGIN_X"]

		glyphs_data = parse_byte_array(source_path, "font")
		widths = parse_byte_array(source_path, "font_widths")

	sys.path.insert(0, SCRIPT_DIR)
	from make_sheet import read_chars
	chars = read_chars(args.chars)

	if len(chars) != num_glyphs:
		sys.stderr.write("make_bdf: characters file has %d entries, satasset produced %d glyphs\n"
						 % (len(chars), num_glyphs))
		sys.exit(1)

	glyph_entries = []
	for i, ch in enumerate(chars):
		offset = i * glyph_size
		bitmap = glyph_bitmap(glyphs_data[offset:offset + glyph_size], glyph_w, glyph_h)
		trimmed = trim_ink(bitmap, glyph_w, glyph_h, origin_x, baseline)
		advance = widths[i]
		swidth = advance * SWIDTH_SCALE // args.size
		if trimmed is None:
			glyph_entries.append((ch, advance, swidth, 0, 0, 0, 0, None))
		else:
			xoff, yoff, w, h, rows = trimmed
			glyph_entries.append((ch, advance, swidth, w, h, xoff, yoff, rows))

	write_bdf(args.out, ttf_name, args.size, baseline, glyph_h, chars, glyph_entries)
	print("make_bdf: wrote %d glyphs to %s" % (len(chars), args.out))
	return 0


if __name__ == "__main__":
	sys.exit(main(sys.argv[1:]))
