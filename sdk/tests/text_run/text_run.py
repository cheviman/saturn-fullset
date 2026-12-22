#!/usr/bin/env python3
"""
Name:         text_run.py
Description:  Checks the text run test (#929): it runs text_run, reads the command tables and the calls' results the
              disc left, and checks them against what scene.h and the VDP1 User's Manual (ST-013-R3) say.
Version:      0.1.0
Created:      21-12-2026
Modified:     21-12-2026
Author:       Sebastian Toyos

Why it is built this way: text_vdp1_draw adds a string's first glyph as any sprite, and each one after it from the
table before (draw_list-internal.h, #929). The disc draws the same strings twice, by text_vdp1_draw in one window and
with a whole draw_list_sprite_add a glyph in the next, so both windows must hold the tables this script works out from
the manual, word for word: strings with a character the font hasn't, with two lines, past the vertices' -1024..1023 on
either side and past the window's far limit, and in a list with less room than glyphs. The glyphs' dots are text.py's
to check. Each control disc breaks the short way in one place, and must fail in the first window and not in the second.

    py sdk/tests/text_run/text_run.py <build>/tests/text_run [--control character|range] [--emulator ...]
"""

import argparse
import pathlib
import sys

# framecheck and chipcheck live in sdk/tests, the parent of this script's folder.
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent.parent))

import chipcheck
import framecheck

# Janus discs reach main() around frame 855 with the US BIOS (#832).
FRAMES = 1000

# VDP1 command table field names, by word index (ST-013-R3 §6.3, p. 79).
WORD_NAMES = ("CTRL", "LINK", "PMOD", "COLR", "SRCA", "SIZE",
	"XA", "YA", "XB", "YB", "XC", "YC", "XD", "YD", "GRDA", "RESERVED")
CTRL_SYSTEM_CLIP = 0x0009
CTRL_USER_CLIP = 0x0008
CTRL_LOCAL = 0x000A
CTRL_END = 0x8000
# Colour mode 1, a lookup table (bits 5-3), and ECD (bit 7): the dot 15 is a colour (p. 79).
PMOD_TEXT = 0x0088

LINE_FEED = 10
# A vertex's range (ST-013-R3 §6.7, p. 105).
VERTEX_MIN = -1024
VERTEX_MAX = 1023

RESULT_NAMES = ("magic", "glyphs", "lookup table", "refused in the string's window", "refused in the sprites' window",
	"the full list's tables, string", "the full list's refused, string",
	"the full list's tables, sprites", "the full list's refused, sprites")
RESULT_GLYPHS = 1
RESULT_LUT = 2

# What each control's run has to say.
CONTROLS = {"character": "SRCA", "range": "refused in the string's window"}


def window_glyphs(scene):
	"""The glyphs a window holds, (depth, x, y, glyph) in the order of their tables, and the calls refused."""
	f = scene["TEXT_FIELDS"]
	rows = [scene["texts"][i:i + f] for i in range(0, len(scene["texts"]), f)]
	glyphs = []
	refused = 0
	for left, y, depth, first, count in rows:
		x = left
		for point in scene["characters"][first:first + count]:
			if point == LINE_FEED:
				x = left
				y += scene["GLYPH_HEIGHT"]
				continue
			glyph = point - scene["FIRST_POINT"]
			if 0 <= glyph < scene["GLYPH_COUNT"] and depth <= scene["FAR"]:
				if VERTEX_MIN <= x <= VERTEX_MAX and VERTEX_MIN <= y <= VERTEX_MAX:
					glyphs.append((depth, x, y, glyph))
				else:
					refused += 1
			x += scene["GLYPH_WIDTH"]
	# The deepest first, equal depths as they were added.
	glyphs.sort(key=lambda g: -g[0])
	return glyphs, refused


def expected_tables(scene, glyph_base, lut_base):
	"""The list's tables, each with its name: the system clip, the two windows and the end."""
	def table(ctrl, **words):
		t = [0] * len(WORD_NAMES)
		t[0] = ctrl
		for name, value in words.items():
			t[WORD_NAMES.index(name)] = value & 0xFFFF
		return t

	right = scene["WIDTH"] - 1
	bottom = scene["HEIGHT"] - 1
	tables = [("system clip", table(CTRL_SYSTEM_CLIP, XC=right, YC=bottom))]
	for window in ("string", "sprites"):
		tables.append((window + ": user clip", table(CTRL_USER_CLIP, XC=right, YC=bottom)))
		tables.append((window + ": local coordinates", table(CTRL_LOCAL)))
		for i, (_, x, y, glyph) in enumerate(window_glyphs(scene)[0]):
			tables.append(("%s: glyph %d" % (window, i), table(0, PMOD=PMOD_TEXT, COLR=lut_base,
				SRCA=glyph_base + glyph * scene["GLYPH_BYTES"] // chipcheck.LINK_UNIT,
				SIZE=(scene["GLYPH_WIDTH"] // 8) << 8 | scene["GLYPH_HEIGHT"], XA=x, YA=y)))
	tables.append(("end", table(CTRL_END)))
	return tables


def check(disc, scene, vdp1, vdp2):
	"""The FAIL lines of the run's results and tables."""
	fails = []
	at = scene["RESULT_VRAM"]
	got = [int.from_bytes(vdp2[at + 2 * i:at + 2 * i + 2], "big") for i in range(len(RESULT_NAMES))]
	refused = window_glyphs(scene)[1]
	f = scene["TEXT_FIELDS"]
	length = scene["texts"][scene["ROOM_TEXT"] * f + 4]
	capacity = 1 + scene["CMDT_COUNT"]
	full = [capacity - 1, length - scene["ROOM"]]
	# Where the glyphs and the lookup table are is the allocator's choice.
	expected = [scene["RESULT_MAGIC"], got[RESULT_GLYPHS], got[RESULT_LUT], refused, refused] + full + full
	for name, g, e in zip(RESULT_NAMES, got, expected):
		if g != e:
			fails.append("FAIL %s: %s: %d, expected %d" % (disc, name, g, e))

	for i, (name, table) in enumerate(expected_tables(scene, got[RESULT_GLYPHS], got[RESULT_LUT])):
		words = [int.from_bytes(vdp1[i * chipcheck.TABLE_SIZE + 2 * w:i * chipcheck.TABLE_SIZE + 2 * w + 2], "big")
			for w in range(len(WORD_NAMES))]
		# The end's other words are whatever was there (§6.1, p. 73: nothing after CTRL is read).
		count = 1 if name == "end" else len(WORD_NAMES)
		wrong = ["%s %04X, expected %04X" % (WORD_NAMES[w], words[w], table[w])
			for w in range(count) if words[w] != table[w]]
		if wrong:
			fails.append("FAIL %s: table %d (%s): %s" % (disc, i, name, "; ".join(wrong)))
	return fails


def main(argv=None):
	parser = argparse.ArgumentParser(description="The text run test (#929).")
	parser.add_argument("build", help="the folder with the discs")
	parser.add_argument("--control", choices=sorted(CONTROLS), default=None, help="run a control's disc, which must fail")
	parser.add_argument("--out", default=None, help="output directory (default: <build>/text_run_out)")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args(argv)

	scene = chipcheck.read_scene(str(pathlib.Path(__file__).resolve().parent / "scene.h"))
	build = pathlib.Path(args.build)
	disc = "text_run" + ("_" + args.control if args.control else "")
	out_dir = pathlib.Path(args.out) if args.out else build / "text_run_out"
	out_dir.mkdir(parents=True, exist_ok=True)

	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(e, file=sys.stderr)
		return 2
	dump = out_dir / ("dump_" + disc)
	code, _, stderr = framecheck.run_emulator(run, str(build / (disc + ".cue")), FRAMES,
		str(out_dir / (disc + ".png")), dump_dir=str(dump))
	if code != 0:
		print(stderr, file=sys.stderr)
		return 2

	fails = check(disc, scene, (dump / "vdp1-vram.bin").read_bytes(), (dump / "vdp2-vram.bin").read_bytes())
	for line in fails:
		print(line)

	if args.control:
		short = [line for line in fails if CONTROLS[args.control] in line]
		if not short or any("(sprites: glyph" in line and args.control == "character" for line in fails):
			print("text_run: CONTROL: the disc must fail on %s in the string's window alone" % CONTROLS[args.control])
			return 1
		print("text_run: control failed as it must")
		return 0
	if fails:
		print("text_run: %d FAIL lines" % len(fails))
		return 1
	print("text_run: passed, %d tables" % len(expected_tables(scene, 0, 0)))
	return 0


if __name__ == "__main__":
	sys.exit(main())
