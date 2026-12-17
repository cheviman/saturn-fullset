#!/usr/bin/env python3
# Name:         dbgio_background.py
# Description:  dbgio's opaque background (#445): runs each dbgio_background disc and checks every dot of the frame.
#               With the background on, every cell the text wrote, spaces too, is the font's yellow on the colour
#               asked; off, the picture shows between the glyphs' dots; every other cell, an erased one too, is the
#               picture. All of it is worked out from scene.h and dbgio's font. The control judges the disc with the
#               background off as the one with it on, and must fail on the frame.
# Version:      0.1.1
# Created:      03-12-2026
# Modified:     16-12-2026 (0.1.1: frames counted from power on with the console drive's boot, #832),
#               03-12-2026
# Author:       Sebastian Toyos
#
#     py sdk/tests/dbgio_background/dbgio_background.py <build>/tests/dbgio_background [--disc NAME | --control]

import argparse
import json
import os
import pathlib
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.dirname(HERE))
sys.path.insert(0, os.path.join(os.path.dirname(HERE), "dbgio_planes"))
sys.path.insert(0, os.path.join(os.path.dirname(HERE), "layer2d"))
import chipcheck
import dbgio_planes

# SDK discs leave the BIOS near frame 855, and the text is printed at once and held.
FRAMES = 1380
CELL = 8
WIDTH, LINES = 320, 224
# A disc: whether its background is on, and whether its picture is NBG0's stripes or the light back screen.
DISCS = {"on": (True, True), "off": (False, True), "cleared": (False, True), "mode2": (True, False)}


def text():
	"""main.c's line of text."""
	source = pathlib.Path(HERE, "main.c").read_text(encoding="utf-8")
	return re.search(r'^#define TEXT\s+"([^"]*)"', source, re.M).group(1)


def frame(scene, on, plane):
	"""The frame in 5 bits a channel."""
	glyphs = dbgio_planes.font()
	colour = lambda name: (scene[name + "_R"], scene[name + "_G"], scene[name + "_B"])

	def picture(x):
		if not plane:
			return colour("LIGHT")
		return colour("A") if (x % CELL) < scene["STRIPE"] else colour("B")

	rows = [[picture(x) for x in range(WIDTH)] for _ in range(LINES)]
	line = text()
	kept = scene["ERASED_COL"] - scene["COL"]
	for row, chars in ((scene["ROW"], line), (scene["ERASED_ROW"], line[:kept])):
		for i, char in enumerate(chars):
			for y in range(CELL):
				for x in range(CELL):
					at = (scene["COL"] + i) * CELL + x
					if glyphs[ord(char)][y] >> x & 1:
						rows[row * CELL + y][at] = dbgio_planes.TEXT_COLOUR
					elif on:
						rows[row * CELL + y][at] = colour("BG")
	return rows


def run(args, scene, name, expect, out):
	"""The disc name, judged as expect: its FAIL lines."""
	out.mkdir(parents=True, exist_ok=True)
	(out / "expected.json").write_text(json.dumps({"frames": FRAMES, "png": "expected.png"}))
	chipcheck.write_png(out / "expected.png", frame(scene, *DISCS[expect]))
	code, fail_lines, stderr = chipcheck.run_frame("dbgio_background", args,
		str(pathlib.Path(args.build) / ("dbgio_background_%s.cue" % name)), out)
	if code == 1 and not fail_lines:
		fail_lines = ["FAIL the frame"]
	return fail_lines


def main(argv):
	parser = argparse.ArgumentParser(description="dbgio's opaque background (#445).")
	parser.add_argument("build", help="the folder with the discs (<build>/tests/dbgio_background)")
	parser.add_argument("--disc", action="append", choices=sorted(DISCS), default=None)
	parser.add_argument("--control", action="store_true",
		help="the disc with the background off, judged as the one with it on: it must fail on the frame")
	parser.add_argument("--out", default=None)
	chipcheck.add_emulator_args(parser)
	args = parser.parse_args(argv)

	scene = chipcheck.read_scene(os.path.join(HERE, "scene.h"))
	out = pathlib.Path(args.out) if args.out else pathlib.Path(args.build) / "dbgio_background_out"
	if args.control:
		lines = run(args, scene, "off", "on", out / "control")
		if not any("frame" in line for line in lines):
			print("FAIL control: the frame passed")
			return 1
		print("ok   control: with the background off the picture shows through, and the frame fails")
		return 0
	failed = []
	for name in args.disc or list(DISCS):
		lines = run(args, scene, name, name, out / name)
		print("%s %s" % ("FAIL" if lines else "ok  ", name))
		if lines:
			failed.append(name)
	print("dbgio_background: %s" % ("failed: %s" % ", ".join(failed) if failed else "passed"))
	return 1 if failed else 0


if __name__ == "__main__":
	sys.exit(main(sys.argv[1:]))
