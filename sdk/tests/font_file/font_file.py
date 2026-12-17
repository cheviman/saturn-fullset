# Name:         font_file.py
# Description:  Checks the font file discs' frames (#695) against the font files themselves, never against
#               satasset's output. --mode bitmap: the frame must be the BDF's bitmaps, placed by make_sheet.py's own
#               reader, a whole glyph a character, dot for dot; font_file_bdf and font_file_sheet both pass it, so
#               their frames are equal, and font_file_sheet_moved fails it. --mode outline: each glyph of the string
#               must be where the advances read from the TrueType file by ttf_metrics.py put it: the expected line is
#               the frame's own glyphs alone (their shapes, which only the rasterizer knows) each moved to its pen,
#               and the line must equal it dot for dot; font_file_outline_control (one dot more a glyph) fails it.
# Version:      0.1.2
# Created:      12-12-2026
# Modified:     16-12-2026 (0.1.2: frames counted from power on with the console drive's boot, #832),
#               14-12-2026 (0.1.1: CC0 fonts, Pixel Operator and the BDF made from it, #751), 12-12-2026
# Author:       Sebastian Toyos

import argparse
import importlib.util
import json
import os
import pathlib
import sys

HERE = pathlib.Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
sys.path.insert(0, str(HERE.parent))
import chipcheck  # noqa: E402
import framecheck  # noqa: E402
import make_sheet  # noqa: E402
import ttf_metrics  # noqa: E402

# The samples' count; the BIOS boot takes most of it (sdk/tests/text/text.py).
FRAMES = 1080

# The fonts and the strings the discs are built from (CMakeLists.txt).
BDF = HERE / "fonts" / "PixelOperator-24.bdf"
TTF = HERE / "fonts" / "PixelOperator.ttf"
BITMAP_CHARS = HERE / "bitmap" / "chars.txt"
BITMAP_PO = HERE / "bitmap" / "en.po"
OUTLINE_PO = HERE / "outline" / "en.po"
# The outline fonts' sizes, in dots to the em, font i of scene.h's outline tables.
OUTLINE_SIZES = (16, 24)

# A 5-bit channel's top value: the sheet's white ink (make_sheet.INK_RGBA) as the frame shows it.
WHITE_5 = 31
# framecheck reads 8-bit channels; the VDP2 widens 5 bits with three 0 bits under them (chipcheck.WIDEN_5).
WIDEN_5 = chipcheck.WIDEN_5
RGBA = 4

# The PO reader of the text test (sdk/tests/text/text.py), loaded from its path.
_spec = importlib.util.spec_from_file_location("text_check", str(HERE.parent / "text" / "text.py"))
_text = importlib.util.module_from_spec(_spec)
_spec.loader.exec_module(_text)


def _strings(po):
	return [text for _, text in _text._read_po(str(po))]


def _background(scene):
	back = (scene["BACK_R"], scene["BACK_G"], scene["BACK_B"])
	return [[back for _ in range(scene["SCREEN_WIDTH"])] for _ in range(scene["SCREEN_HEIGHT"])]


def _expected_bitmap(scene):
	"""The bitmap discs' frame: each string's glyphs, the BDF's own dots, a whole cell a character from its pen."""
	chars = make_sheet.read_chars(str(BITMAP_CHARS))
	cell_w, cell_h, _, _, cells = make_sheet.sheet(str(BDF), chars)
	rows = _background(scene)
	white = (WHITE_5, WHITE_5, WHITE_5)
	for i, text in enumerate(_strings(BITMAP_PO)[:scene["BITMAP_LINES"]]):
		px = scene["bitmap_x"][i]
		py = scene["bitmap_y"][i]
		for ch in text:
			cell = cells[chars.index(ch)]
			for y in range(cell_h):
				for x in range(cell_w):
					if cell[y][x] and 0 <= px + x < scene["SCREEN_WIDTH"] and 0 <= py + y < scene["SCREEN_HEIGHT"]:
						rows[py + y][px + x] = white
			px += cell_w
	return rows


def _outline_layout(scene, i, text):
	"""Font i's line (its top and height) and each character's slot (its top-left), as main.c draws them."""
	line_y = scene["outline_y"][i]
	lone_y = scene["outline_lone_y"][i]
	step = scene["outline_lone_step"][i]
	height = min(lone_y - line_y, step)
	across = scene["OUTLINE_SLOTS_ACROSS"]
	slots = [(scene["OUTLINE_X"] + (k % across) * scene["OUTLINE_SLOT"], lone_y + (k // across) * step)
		for k in range(len(text))]
	return line_y, height, slots


def _expected_outline(scene, text):
	"""The outline discs' frame where it is known before the run: the back screen everywhere but each font's line
	and its slots, which the run decides (None)."""
	rows = _background(scene)
	for i in range(scene["OUTLINE_FONTS"]):
		line_y, height, slots = _outline_layout(scene, i, text)
		for y in range(line_y, line_y + height):
			rows[y] = [None] * scene["SCREEN_WIDTH"]
		for sx, sy in slots:
			for y in range(sy, sy + height):
				for x in range(sx, sx + scene["OUTLINE_SLOT"]):
					rows[y][x] = None
	return rows


def _frame(out):
	"""The run's frame as 5-bit (r, g, b) rows."""
	w, h, rgba = framecheck.read_rgba(str(out / "frame.png"))
	return [[tuple(rgba[(y * w + x) * RGBA + c] >> WIDEN_5 for c in range(3)) for x in range(w)] for y in range(h)]


def _check_outline(scene, text, frame):
	"""Each font's line against its glyphs alone, each moved to the pen the file's advances give: FAIL lines."""
	fails = []
	back = (scene["BACK_R"], scene["BACK_G"], scene["BACK_B"])
	width = scene["SCREEN_WIDTH"]
	font = ttf_metrics.Font(str(TTF))
	for i, size in enumerate(OUTLINE_SIZES):
		line_y, height, slots = _outline_layout(scene, i, text)
		pens = []
		px = scene["OUTLINE_X"]
		for ch in text:
			pens.append(px)
			px += font.advance(ord(ch), size)
		print("font %d (%d dots to the em): advances %s" % (i, size,
			" ".join("%s=%d" % (ch, font.advance(ord(ch), size)) for ch in text)))
		# A character with dots that drew none alone: the shapes would be empty and the line trivially equal.
		for k, ch in enumerate(text):
			sx, sy = slots[k]
			inked = any(frame[sy + y][sx + x] != back for y in range(height) for x in range(scene["OUTLINE_SLOT"]))
			if not inked and not ch.isspace():
				fails.append("FAIL glyphs alone: font %d's %r drew no dot in its slot" % (i, ch))
		want = [[back] * width for _ in range(height)]
		for k in range(len(text)):
			sx, sy = slots[k]
			for y in range(height):
				for x in range(scene["OUTLINE_SLOT"]):
					dot = frame[sy + y][sx + x]
					if dot != back and 0 <= pens[k] + x < width:
						want[y][pens[k] + x] = dot
		differ, first = 0, None
		for y in range(height):
			for x in range(width):
				got = frame[line_y + y][x]
				if got != want[y][x]:
					differ += 1
					if first is None:
						first = (x, line_y + y, got, want[y][x])
		if differ:
			fails.append("FAIL advances: font %d (%d dots to the em): %d of %d dots differ, the first (%d, %d) %s, "
				"expected %s" % ((i, size, differ, width * height) + first))
		else:
			print("ok   advances: font %d (%d dots to the em), %d glyphs where the file puts them" % (i, size, len(text)))
	for line in fails:
		print(line)
	return fails


def main(argv):
	parser = argparse.ArgumentParser(description="Check a font file disc's frame against the font files.")
	parser.add_argument("cue", help="the disc image (.cue)")
	parser.add_argument("--mode", choices=["bitmap", "outline"], required=True,
		help="bitmap: font_file_bdf, _sheet, _sheet_moved; outline: font_file_outline, _outline_control")
	parser.add_argument("--expect-fail", action="append", default=[], metavar="TEXT",
		help="a control disc: the run must fail and a FAIL line must name TEXT")
	parser.add_argument("--out", help="output directory (default: <disc folder>/<disc stem>.font_file)")
	chipcheck.add_emulator_args(parser)
	args = parser.parse_args(argv)

	disc = pathlib.Path(args.cue)
	out = pathlib.Path(args.out) if args.out else disc.resolve().parent / (disc.stem + ".font_file")
	out.mkdir(parents=True, exist_ok=True)
	scene = chipcheck.read_scene(str(HERE / "scene.h"))

	text = _strings(OUTLINE_PO)[scene["OUTLINE_STRING"]]
	rows = _expected_bitmap(scene) if args.mode == "bitmap" else _expected_outline(scene, text)
	chipcheck.write_png(str(out / "expected.png"), rows)
	(out / "expected.json").write_text(json.dumps({"frames": FRAMES, "png": "expected.png"}))

	code, fail_lines, _ = chipcheck.run_frame("font_file", args, str(disc), out)
	if args.mode == "outline" and (out / "frame.png").exists():
		fail_lines = fail_lines + _check_outline(scene, text, _frame(out))
	failed = code != 0 or bool(fail_lines)

	if args.expect_fail:
		if not failed:
			print("control: the run passed, it must fail")
			return 1
		squeeze = lambda t: "".join(t.split())
		missing = [t for t in args.expect_fail if not any(squeeze(t) in squeeze(line) for line in fail_lines)]
		if missing:
			print("control: no FAIL line names %s" % ", ".join(missing))
			return 1
		print("control: failed as it must, naming %s" % "; ".join(args.expect_fail))
		return 0

	print("font_file: passed" if not failed else "font_file: failed")
	return 1 if failed else 0


if __name__ == "__main__":
	sys.exit(main(sys.argv[1:]))
