#!/usr/bin/env python3
"""
Name:         primitives.py
Description:  Checks the primitives sample (#46): every dot of its frame against the ones its drawScene's calls must
              draw, with the A button up and then down, and the sound the button plays.
Version:      0.2.1
Created:      30-11-2026
Modified:     16-12-2026 (0.2.1: frames counted from power on with the console drive's boot, #832),
              30-11-2026
Author:       Sebastian Toyos

The calls are read from the sample's main.c and drawn by reference.py, which is written from game2d.h, the VDP1
User's Manual, dbgio's font table and the sheet's PNG: no expectation comes from a frame. All 71,680 dots are
compared, in 5 bits a channel. A line on a slope must have exactly one dot in each step of its longer side, on one of
the two nearest the straight line, as game2d.h says; every other dot has one value.

The sound: the SCSP's keys (the native's --scsp-keys) must hold one key on after the button goes down, and none
before it nor in the run without it, which is that check's control.

    py sdk/tests/game2d/primitives.py <build of the sdk>/samples/primitives/primitives.cue
        [--expect-fail TEXT]... [--out DIR] [the emulator's options, framecheck.py's]

--expect-fail is for the control discs (CMakeLists.txt), which draw one thing otherwise: the check must fail, with a
FAIL line that has TEXT. Their frame is compared with the sample's calls, so only what they changed may differ.
"""

import argparse
import json
import os
import pathlib
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import reference
import framecheck

SAMPLES = pathlib.Path(reference.SDK) / "samples"
PROGRAM = SAMPLES / "primitives" / "main.c"
# The tiles sample's sheet and its frames' size (the sample's CMakeLists.txt).
SHEET = SAMPLES / "tiles" / "sheet.png"
FRAME_WIDTH, FRAME_HEIGHT = 12, 10
# The text test's font, 8x16 glyphs with their widths, and main.c's LETTERS_SPACING.
FONT = pathlib.Path(reference.TESTS) / "text"
GLYPH_WIDTH, GLYPH_HEIGHT, SPACING = 8, 16, 1

# The program starts near frame 855 on the native (BIOS 1.01a (U)) and draws the same frame from then on.
FRAMES = 1180
# The frame the button goes down at, with the program running, and never up again.
PRESS = 1080
# A pad in port 1 with A down: the SMPC's data byte 1 is Right, Left, Down, Up, Start, A, C, B from bit 7, 0 pressed
# (ST-169, Table 3.10).
PAD_A = 0xFF & ~0x04
PAD_NONE = 0xFF


def keys_on(path):
	"""The frames of the key ons in the native's --scsp-keys record: <frame> <sample> <kind> <slot> <words>
	(emu/src/headless/scsp_keys.h)."""
	with open(path, "r", encoding="utf-8") as f:
		fields = [line.split() for line in f]
	return [int(line[0]) for line in fields if line[2] == "on"]


def check(run, cue, out, pressed, sound):
	"""One run of the disc; its FAIL lines."""
	name = "pressed" if pressed else "still"
	png, keys, steps = out / (name + ".png"), out / (name + ".keys"), out / (name + ".json")
	# What an earlier run left goes first: a run that writes nothing can't be judged by it (#374).
	for old in (png, keys):
		old.unlink(missing_ok=True)
	steps.write_text(json.dumps([{"frame": PRESS, "set": {"peripheral1": "pad",
		"pad1a": PAD_A if pressed else PAD_NONE, "pad1b": PAD_NONE}}]))
	extra = ["--scsp-keys", keys] if sound else None
	code, lines, stderr = framecheck.run_emulator(run, cue, FRAMES, png, steps, None, extra)
	if code != 0:
		sys.stderr.write("\n".join(lines) + "\n" + stderr)
		return ["FAIL %s: the emulator ended with %d" % (name, code)]

	screen = reference.Screen(reference.read_font())
	sheet = reference.read_sheet(SHEET, FRAME_WIDTH, FRAME_HEIGHT)
	letters = reference.read_letters(FONT / "font.png", FONT / "font.txt", GLYPH_WIDTH, GLYPH_HEIGHT, SPACING)
	reference.run(PROGRAM, screen, {"_ship4": sheet, "_ship8": sheet, "_ship16": sheet, "_letters": letters},
		("BUTTON_A",) if pressed else ())
	fails = reference.compare(screen, *framecheck.read_rgba(png))
	if not fails:
		print("ok   frame, A %s (%d dots, %d steps of slanted lines)" %
			("down" if pressed else "up", reference.WIDTH * reference.HEIGHT, screen.slanted()))

	if sound:
		on = [f for f in keys_on(keys) if f >= PRESS]
		if len(on) != (1 if pressed else 0):
			fails.append("FAIL sound: %d key ons from frame %d on, expected %d" % (len(on), PRESS, 1 if pressed else 0))
		else:
			print("ok   sound, A %s: %d key ons%s" % ("down" if pressed else "up", len(on),
				(", at frame %d" % on[0]) if on else ""))
	return ["%s (A %s)" % (line, "down" if pressed else "up") for line in fails]


def main(argv):
	parser = argparse.ArgumentParser(description="Check the primitives sample's frames and sound.")
	parser.add_argument("cue", help="the disc image (.cue)")
	parser.add_argument("--out", help="output directory (default: <disc folder>/<disc>.check)")
	parser.add_argument("--expect-fail", action="append", default=[], metavar="TEXT",
		help="a control disc: the check must fail, and a FAIL line have TEXT")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args(argv)
	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		sys.stderr.write("primitives: %s\n" % e)
		return 2
	print("emulator: %s" % run)

	cue = pathlib.Path(args.cue).resolve()
	out = pathlib.Path(args.out) if args.out else cue.parent / (cue.stem + ".check")
	out.mkdir(parents=True, exist_ok=True)
	sound = run.kind == "native"
	if not sound:
		print("the sound isn't checked: --scsp-keys is the native's")
	fails = []
	for pressed in (False, True):
		fails += check(run, cue, out, pressed, sound)
	for line in fails:
		print(line)

	if args.expect_fail:
		missing = [t for t in args.expect_fail if not any(t in line for line in fails)]
		if missing:
			print("control: no FAIL line has %s" % ", ".join(missing))
			return 1
		print("control: failed as it must")
		return 0
	print("primitives: %s" % ("failed" if fails else "passed"))
	return 1 if fails else 0


if __name__ == "__main__":
	sys.exit(main(sys.argv[1:]))
