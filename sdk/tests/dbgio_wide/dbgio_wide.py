#!/usr/bin/env python3
# Name:         dbgio_wide.py
# Description:  dbgio's text on a screen wider than its page (#444): runs each dbgio_wide disc and checks every dot
#               of the frame, where each text must show once, NBG3's planes in MPABN3 and MPCDN3, and the 2000H
#               bytes of VRAM-B1 under dbgio's 4000H: the program's at 352 dots, a blank page at 640 and 704. All of
#               it is worked out from scene.h, the manual (ST-058-R2) and dbgio's font. The control, with the four
#               planes on the text's page, must fail on the frame.
# Version:      0.1.1
# Created:      03-12-2026
# Modified:     16-12-2026 (0.1.1: frames counted from power on with the console drive's boot, #832),
#               03-12-2026
# Author:       Sebastian Toyos
#
#     py sdk/tests/dbgio_wide/dbgio_wide.py <build>/tests/dbgio_wide [--disc NAME | --control]

import argparse
import json
import os
import pathlib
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
LINES = 224
# A disc's dots (TVMD HRESO, ST-058-R2 p. 16).
DISCS = {"352": 352, "640": 640, "704": 704, "switch_640": 640, "switch_704": 704}
CONTROL = ("control", 704)
# A page of 64 cells of 8 dots, and dbgio's: a wider screen shows planes B and D (p. 84, Figure 4.15).
PAGE_DOTS = 512
# MPABN3 and MPCDN3 (18004CH, 18004EH): a plane's number a byte, its address over 2000H for one-word names, 1x1
# characters and a 1x1 plane (p. 83). Planes A and C are in the low bytes.
MPABN3 = 0x4C
MPCDN3 = 0x4E
PLANE_BYTES = 0x2000
TEXT_PAGE = chipcheck.DBGIO_PAGE
# VRAM-B1's start in VDP2 VRAM.
BANK_B1 = 0x60000


def text_runs(scene, width):
	"""(row, column, characters) of each text main.c prints on a screen of width dots."""
	return [(scene[name + "_ROW"], scene[name + "_COL"],
		"".join(chr(scene[name + "_CHAR"] + i) for i in range(scene[name + "_COUNT"])))
		for name in (("FIRST", "EDGE") if width > PAGE_DOTS else ("FIRST",))]


def frame(scene, width):
	"""The frame in 5 bits a channel: each text once, from its column, over the back screen."""
	glyphs = dbgio_planes.font()
	back = (scene["BACK_R"], scene["BACK_G"], scene["BACK_B"])
	rows = [[back] * width for _ in range(LINES)]
	for row, col, text in text_runs(scene, width):
		for i, char in enumerate(text):
			for y in range(CELL):
				for x in range(CELL):
					if glyphs[ord(char)][y] >> x & 1:
						rows[row * CELL + y][(col + i) * CELL + x] = dbgio_planes.TEXT_COLOUR
	return rows


def word(data, at):
	return int.from_bytes(data[at:at + 2], "big")


def register_faults(scene, width, dump):
	"""NBG3's planes and the bytes under dbgio's: (name, faults)."""
	vram, regs = dump["vdp2-vram"], dump["vdp2-regs"]
	wide = width > PAGE_DOTS
	below = BANK_B1 + scene["BELOW_OFFSET"]
	text_number = TEXT_PAGE // PLANE_BYTES
	other = below // PLANE_BYTES if wide else text_number
	want = (other << 8) | text_number
	out = []
	got = (word(regs, MPABN3), word(regs, MPCDN3))
	out.append(("NBG3's planes %04X %04X" % got, [] if got == (want, want) else ["expected %04X %04X" % (want, want)]))
	# The page's cell (0, 0) has nothing written: dbgio's blank pattern name.
	expected = word(vram, TEXT_PAGE) if wide else scene["BELOW_WORD"]
	differ = [at for at in range(below, below + scene["BELOW_BYTES"], 2) if word(vram, at) != expected]
	out.append(("the bytes under dbgio's 4000H", ["%d words are not %04X, the first at %05X: %04X" % (
		len(differ), expected, differ[0], word(vram, differ[0]))] if differ else []))
	return out


def run(args, scene, name, width, out):
	"""One disc: its FAIL lines."""
	out.mkdir(parents=True, exist_ok=True)
	(out / "expected.json").write_text(json.dumps({"frames": FRAMES, "png": "expected.png"}))
	chipcheck.write_png(out / "expected.png", frame(scene, width))
	code, fail_lines, stderr = chipcheck.run_frame("dbgio_wide", args,
		str(pathlib.Path(args.build) / ("dbgio_wide_%s.cue" % name)), out)
	dump = chipcheck.read_dump("dbgio_wide", out, stderr)
	if code == 1 and not fail_lines:
		fail_lines = ["FAIL the frame"]
	for what, faults in register_faults(scene, width, dump):
		fail_lines += dbgio_planes.verdict(what, faults)
	return fail_lines


def main(argv):
	parser = argparse.ArgumentParser(description="dbgio's text on a wide screen (#444).")
	parser.add_argument("build", help="the folder with the discs (<build>/tests/dbgio_wide)")
	parser.add_argument("--disc", action="append", choices=sorted(DISCS), default=None)
	parser.add_argument("--control", action="store_true", help="the control disc, which must fail on the frame")
	parser.add_argument("--out", default=None)
	chipcheck.add_emulator_args(parser)
	args = parser.parse_args(argv)

	scene = chipcheck.read_scene(os.path.join(HERE, "scene.h"))
	out = pathlib.Path(args.out) if args.out else pathlib.Path(args.build) / "dbgio_wide_out"
	if args.control:
		name, width = CONTROL
		lines = run(args, scene, name, width, out / name)
		if not any("frame" in line for line in lines):
			print("FAIL control: the frame passed")
			return 1
		print("ok   control: failed on the frame")
		return 0
	failed = []
	for name in args.disc or list(DISCS):
		lines = run(args, scene, name, DISCS[name], out / name)
		print("%s %s" % ("FAIL" if lines else "ok  ", name))
		if lines:
			failed.append(name)
	print("dbgio_wide: %s" % ("failed: %s" % ", ".join(failed) if failed else "passed"))
	return 1 if failed else 0


if __name__ == "__main__":
	sys.exit(main(sys.argv[1:]))
