# Name:         text.py
# Description:  Checks the text disc's frame (#38) against what this script draws from the sources alone (font.png,
#               font.txt, en.po, es.po and scene.h), never from satasset's output. The expected picture is always
#               drawn from font.png beside the script, so the control disc built from font_moved.png fails, and so
#               does a disc checked in the other language.
# Version:      0.1.1
# Created:      25-11-2026
# Modified:     16-12-2026 (0.1.1: frames counted from power on with the console drive's boot, #832),
#               25-11-2026
# Author:       Sebastian Toyos

import argparse
import importlib.util
import json
import os
import pathlib
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
import chipcheck

HERE = os.path.dirname(os.path.abspath(__file__))

# The samples' count; the BIOS boot takes most of it.
FRAMES = 1080

# The line main.c builds at run time (RUNTIME_FORMAT and RUNTIME_NUMBER there): change one, change the other.
RUNTIME_TEXT = "Ação: 1200"


# One PNG reader of our own for every check (sdk/samples/asset/make_expected.py), loaded from its path as the tiles
# sample's make_expected.py loads it.
_spec = importlib.util.spec_from_file_location(
	"asset_expected", os.path.join(HERE, "..", "..", "samples", "asset", "make_expected.py"))
_asset_expected = importlib.util.module_from_spec(_spec)
_spec.loader.exec_module(_asset_expected)
_read_png = _asset_expected.read_png


def _read_font_txt(path):
	"""The characters of font.txt in order: skip the BOM, decode UTF-8, drop newlines."""
	with open(path, "rb") as f:
		data = f.read()
	if data.startswith(b"\xef\xbb\xbf"):
		data = data[3:]
	text = data.decode("utf-8").replace("\r\n", "\n")
	return [ch for ch in text if ch != "\n"]


def _unquote(text):
	"""A PO string's body, between its first and last '"', escapes \n \t \" \\ resolved."""
	body = text[text.index('"') + 1:text.rindex('"')]
	out, i = [], 0
	while i < len(body):
		if body[i] == "\\" and i + 1 < len(body):
			out.append({"n": "\n", "t": "\t", '"': '"', "\\": "\\"}[body[i + 1]])
			i += 2
		else:
			out.append(body[i])
			i += 1
	return "".join(out)


def _read_po(path):
	"""The entries of a PO file in order, as (name, text): msgid and msgstr, each over its continuation lines; the
	header (msgid "") is not one."""
	entries = []
	key = text = None
	last = None
	with open(path, "r", encoding="utf-8-sig") as f:
		for line in f:
			line = line.strip()
			if not line or line.startswith("#"):
				continue
			if line.startswith("msgid "):
				if key:
					entries.append((key, text))
				key, text, last = _unquote(line), "", "key"
			elif line.startswith("msgstr "):
				text, last = _unquote(line), "text"
			elif line.startswith('"'):
				if last == "key":
					key += _unquote(line)
				else:
					text += _unquote(line)
	if key:
		entries.append((key, text))
	return entries


def _draw_frame(scene, font_chars, font_rows, font_width, font_height, language_strings):
	"""Draws the expected frame: back colour, NBG0, then sprites."""
	width = scene["SCREEN_WIDTH"]
	height = scene["SCREEN_HEIGHT"]
	back = [scene["BACK_R"], scene["BACK_G"], scene["BACK_B"]]
	rows = [[back[:] for _ in range(width)] for _ in range(height)]

	# Glyph dimensions
	glyph_w = 8
	glyph_h = 16
	cells_across = font_width // glyph_w

	# Compute glyph widths and glyph_of
	glyph_widths = []
	glyph_of = {}
	question_mark_idx = None
	for i, ch in enumerate(font_chars):
		if ch == "?":
			question_mark_idx = i
		glyph_of[ch] = i
		max_x = -1
		for y in range(glyph_h):
			cy = (i // cells_across) * glyph_h + y
			cx = (i % cells_across) * glyph_w
			if cy >= font_height:
				continue
			for x in range(glyph_w):
				if cx + x >= font_width:
					break
				r, g, b, a = font_rows[cy][cx + x]
				if a >= 128:
					if x > max_x:
						max_x = x
		glyph_widths.append(max_x + 1 if max_x >= 0 else 8)

	def glyph_index(ch):
		if ch in glyph_of:
			return glyph_of[ch]
		if question_mark_idx is not None:
			return question_mark_idx
		return None

	def paint_glyph(g, px, py):
		"""Paint glyph g's opaque dots at (px + x, py + y)."""
		for y in range(glyph_h):
			sy = (g // cells_across) * glyph_h + y
			sx_base = (g % cells_across) * glyph_w
			if sy >= font_height:
				continue
			for x in range(glyph_w):
				sx = sx_base + x
				if sx >= font_width:
					continue
				r, gg, b, a = font_rows[sy][sx]
				if a >= 128:
					dx = px + x
					dy = py + y
					if 0 <= dx < width and 0 <= dy < height:
						rows[dy][dx] = [r >> 3, gg >> 3, b >> 3]

	# NBG0
	plane_string = language_strings[scene["PLANE_STRING"]]
	c = scene["PLANE_COLUMN"]
	r = scene["PLANE_ROW"]
	map_w = scene["PLANE_MAP_WIDTH"]
	map_h = scene["PLANE_MAP_HEIGHT"]
	for ch in plane_string:
		if ch == "\n":
			c = scene["PLANE_COLUMN"]
			r += 2
			continue
		g = glyph_index(ch)
		if g is not None and c < map_w and r + 2 <= map_h:
			paint_glyph(g, c * 8, r * 8)
		c += 1

	# Sprites
	for i in range(scene["LINES"]):
		text = language_strings[scene["line_string"][i]]
		px = scene["line_x"][i]
		py = scene["line_y"][i]
		for ch in text:
			if ch == "\n":
				px = scene["line_x"][i]
				py += 16
				continue
			g = glyph_index(ch)
			if g is not None:
				paint_glyph(g, px, py)
			px += (glyph_widths[g] if g is not None else 8) + scene["SPACING"]

	# Run-time line
	px = scene["RUNTIME_X"]
	py = scene["RUNTIME_Y"]
	for ch in RUNTIME_TEXT:
		g = glyph_index(ch)
		if g is not None:
			paint_glyph(g, px, py)
		px += (glyph_widths[g] if g is not None else 8) + scene["SPACING"]

	return rows


def main(argv):
	parser = argparse.ArgumentParser(description="Check the text disc's frame against the sources.")
	parser.add_argument("cue", help="the disc image (.cue)")
	parser.add_argument("--language", choices=["en", "es"], default="en",
		help="the language to draw (default: en)")
	parser.add_argument("--expect-fail", action="append", default=[], metavar="TEXT",
		help="a control disc: the run must fail and a FAIL line must name TEXT")
	parser.add_argument("--out", help="output directory (default: <disc folder>/<disc stem>.text)")
	parser.add_argument("--smem", metavar="HEX", help="the SMPC's SMEM at power-on, 8 hex digits, SMEM1 first (the native's --smem, #151): "
		"text_console takes its language from SMEM4's low nibble")
	chipcheck.add_emulator_args(parser)
	args = parser.parse_args(argv)

	here = pathlib.Path(__file__).resolve().parent
	disc = pathlib.Path(args.cue)
	out = pathlib.Path(args.out) if args.out else disc.resolve().parent / (disc.stem + ".text")
	out.mkdir(parents=True, exist_ok=True)

	scene = chipcheck.read_scene(str(here / "scene.h"))

	# The sheet is always font.png: the control disc, built from font_moved.png, must differ from it.
	font_width, font_height, font_rows = _read_png(str(here / "font.png"))

	# Load the font characters
	font_chars = _read_font_txt(str(here / "font.txt"))

	# Load the PO files
	# The strings are en.po's, in its order; a language's text for each is its own file's for that name.
	names = [k for k, _ in _read_po(str(here / "en.po"))]
	texts = dict(_read_po(str(here / (args.language + ".po"))))
	language_strings = [texts[k] for k in names]

	# Draw the expected frame
	rows = _draw_frame(scene, font_chars, font_rows, font_width, font_height, language_strings)

	# Write the expected output
	chipcheck.write_png(str(out / "expected.png"), rows)
	expected = {"frames": FRAMES, "png": "expected.png"}
	(out / "expected.json").write_text(json.dumps(expected))

	# Run the disc
	code, fail_lines, stderr = chipcheck.run_frame("text", args, str(disc), out,
		extra_args=["--smem", args.smem] if args.smem else None)
	failed = code != 0

	if args.expect_fail:
		if not failed:
			print("control: the run passed, it must fail")
			return 1
		squeeze = lambda text: "".join(text.split())
		missing = [t for t in args.expect_fail if not any(squeeze(t) in squeeze(line) for line in fail_lines)]
		if missing:
			print("control: no FAIL line names %s" % ", ".join(missing))
			return 1
		print("control: failed as it must, naming %s" % "; ".join(args.expect_fail))
		return 0

	print("text: passed" if not failed else "text: failed")
	return 1 if failed else 0


if __name__ == "__main__":
	sys.exit(main(sys.argv[1:]))
