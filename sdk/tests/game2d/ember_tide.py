#!/usr/bin/env python3
"""
Name:         ember_tide.py
Description:  Plays EMBER TIDE (#664) with two scripts of buttons and measures its frame rate: every field the native
              shows during play must be a new frame (60 frames a second), its sounds and music must key on, the screen
              must be dark once from START to the stage (#920), and the stage's script must end on the game over.
Version:      0.2.0
Created:      17-12-2026
Modified:     22-12-2026 (0.2.0: one dark span across START, #920),
              17-12-2026
Author:       Sebastian Toyos

How the frame rate is measured: the native writes the hash of every field it shows (--frame-hashes). In play each
frame has another picture than the one before it, as the sea's lines move every frame (play.c: the bottom lines at
about twice the stage's dot a frame, and the sway), so a run of fields with one hash is one frame shown for that many
fields. A field per frame all through the window is 60 frames a second; a frame that took two fields shows as a run of
two. The window is PACE_FIELDS fields from PACE_FROM fields after START, inside the stage whatever happens in it: the
three lives can't all be lost in less (PLAYER_RESPAWN + PLAYER_SAFE frames between hits, and PLAYER_LAST_WAIT after
the last).

The two scripts:
  stage      START on the title, then FIRE held all along, the moth sweeping up and down the screen and a charged
             shot every CHARGE_EVERY fields, until it has lost its three lives: the end must show GAME OVER, its text
             in INK_TITLE (the program's own colour, read from ember.h).
  practice   START with Z held: the lighthouse-machine at once, FIRE held, the moth still. Its window holds the boss's
             entry, its fans of bullets and its beam (the window lines and the fog's blend).

The scene change (#920): from START to the window the screen goes dark once, its maps' placements in one span. A field
is dark when every dot of it is black, which no frame of the game is.

The control, ember_tide_control.cue, waits a field more before every frame's end: no frame of one field, and the check
must fail with "pace". Native only (--frame-hashes and --scsp-keys).

    py sdk/tests/game2d/ember_tide.py <build of the sdk>/samples/ember_tide/ember_tide.cue [--expect-fail TEXT]...
        [--out DIR] [the emulator's options, framecheck.py's]
"""

import argparse
import json
import pathlib
import re
import sys

HERE = pathlib.Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent))
import framecheck

SAMPLE = HERE.parents[1] / "samples" / "ember_tide"

# A pad's two data bytes, 0 pressed (ST-169, Table 3.10): Right, Left, Down, Up, Start, A, C, B from bit 7 down, then
# R, X, Y, Z, L.
PAD_NONE = 0xFF
DOWN, UP, START, A, B = 0x20, 0x10, 0x08, 0x04, 0x01
Z = 0x10

# The program starts near field 855 (BIOS 1.01a (U), the console drive's boot, #832) and loads its assets: the title
# is up by START_FIELD.
START_FIELD = 1100
PRESS_FIELDS = 10
# The window: from PACE_FROM fields after START (the scene's loads, each a blank of the screen, are over) for
# PACE_FIELDS fields.
PACE_FROM = 90
PACE_FIELDS = 600
# The stage: the moth sweeps SWEEP_FIELDS up, as long down; B held CHARGE_HOLD fields every CHARGE_EVERY.
SWEEP_FIELDS = 70
CHARGE_EVERY = 300
CHARGE_HOLD = 70
STAGE_FIELDS = 9000
PRACTICE_FIELDS = START_FIELD + PACE_FROM + PACE_FIELDS
# The title's music: at least this many key-ons before START.
TITLE_KEYS_MIN = 8
# GAME OVER: at least this many of its dots in INK_TITLE on its row (9 letters of the 8x8 font).
OVER_DOTS_MIN = 40
# The screen: 320x224 (game2d.h's GAME_WIDTH and GAME_HEIGHT).
SCREEN_W, SCREEN_H = 320, 224


def constants():
	"""The #defines with a number, and the COLOR_RGB ones as (r, g, b), from the sample's sources."""
	numbers, colours = {}, {}
	for name in ("ember.h", "main.c", "play.c"):
		text = (SAMPLE / name).read_text(encoding="utf-8")
		for m in re.finditer(r"^#define\s+(\w+)\s+(\d+)\s*$", text, re.M):
			numbers[m.group(1)] = int(m.group(2))
		for m in re.finditer(r"^#define\s+(\w+)\s+COLOR_RGB\((\d+), (\d+), (\d+)\)\s*$", text, re.M):
			colours[m.group(1)] = tuple(int(m.group(i)) for i in (2, 3, 4))
	return numbers, colours


def step(field, a=0, b=0):
	"""An input step: the buttons pressed in each byte."""
	return {"frame": field, "set": {"peripheral1": "pad", "peripheral2": "none", "pad1a": PAD_NONE & ~a,
		"pad1b": PAD_NONE & ~b}}


def stage_steps():
	steps = [step(START_FIELD - 1), step(START_FIELD, START), step(START_FIELD + PRESS_FIELDS)]
	# A step every PRESS_FIELDS: up for SWEEP_FIELDS, down as long, B held in the first CHARGE_HOLD of every
	# CHARGE_EVERY.
	for field in range(START_FIELD + 2 * PRESS_FIELDS, STAGE_FIELDS, PRESS_FIELDS):
		since = field - START_FIELD
		buttons = A | (UP if (since // SWEEP_FIELDS) % 2 == 0 else DOWN)
		if (since % CHARGE_EVERY) < CHARGE_HOLD:
			buttons |= B
		steps.append(step(field, buttons))
	return steps


def practice_steps():
	return [step(START_FIELD - PRESS_FIELDS, 0, Z), step(START_FIELD, START, Z),
		step(START_FIELD + PRESS_FIELDS, A)]


def pace(hashes, first, count):
	"""The fields each frame took in [first, first + count): a histogram {fields: frames}."""
	window = [h for f, h in hashes if first <= f < first + count]
	runs = {}
	length = 1
	for i in range(1, len(window)):
		if window[i] == window[i - 1]:
			length += 1
			continue
		runs[length] = runs.get(length, 0) + 1
		length = 1
	if window:
		runs[length] = runs.get(length, 0) + 1
	return runs, len(window)


def key_ons(path):
	"""The field of every key on (scsp_keys.h's lines: <frame> <sample> <on|off|set|end> <slot> ...)."""
	ons = []
	for line in path.read_text().splitlines():
		parts = line.split()
		if len(parts) > 2 and parts[2] == "on":
			ons.append(int(parts[0]))
	return ons


def run_script(run, cue, out, name, steps, fields):
	"""Runs the disc with the steps; returns (hashes, key-on fields, frame png) or None with the error printed."""
	steps_path, hashes_path, keys_path, png = (out / (name + s) for s in (".input.json", ".hashes", ".keys", ".png"))
	for old in (hashes_path, keys_path):
		old.unlink(missing_ok=True)
	steps_path.write_text(json.dumps(steps))
	code, lines, stderr = framecheck.run_emulator(run, cue, fields, png, steps_path, None,
		["--frame-hashes", hashes_path, "--scsp-keys", keys_path])
	if code != 0:
		sys.stderr.write("\n".join(lines) + "\n" + stderr)
		return None
	hashes = [(int(l.split()[0]), l.split()[1]) for l in hashes_path.read_text().splitlines()]
	return hashes, key_ons(keys_path), png


def check_pace(name, hashes, fails):
	runs, fields = pace(hashes, START_FIELD + PACE_FROM, PACE_FIELDS)
	frames = sum(runs.values())
	print("%s: pace %d frames in %d fields, fields a frame %s" % (name, frames, fields,
		", ".join("%d: %d" % (k, v) for k, v in sorted(runs.items()))))
	if fields != PACE_FIELDS:
		fails.append("FAIL %s pace: %d fields hashed in the window, expected %d" % (name, fields, PACE_FIELDS))
	elif set(runs) != {1}:
		fails.append("FAIL %s pace: %d of %d frames took more than one field" % (name, frames - runs.get(1, 0), frames))


def fnv1a(data):
	h = 2166136261
	for b in data:
		h = ((h ^ b) * 16777619) & 0xFFFFFFFF
	return h


def check_dark(name, hashes, fails):
	black = "%08x" % fnv1a(b"\x00\x00\x00\xff" * (SCREEN_W * SCREEN_H))
	dark = [f for f, h in hashes if START_FIELD <= f < START_FIELD + PACE_FROM and h.lower() == black]
	spans = sum(1 for i, f in enumerate(dark) if i == 0 or f != dark[i - 1] + 1)
	print("%s: %d dark spans from START, %d dark fields" % (name, spans, len(dark)))
	if spans != 1:
		fails.append("FAIL %s dark: %d dark spans from START, expected 1" % (name, spans))


def check_keys(name, ons, interval, fails):
	title = len([f for f in ons if f < START_FIELD])
	window = len([f for f in ons if START_FIELD + PACE_FROM <= f < START_FIELD + PACE_FROM + PACE_FIELDS])
	# FIRE held: a bolt sound every SHOT_INTERVAL frames, besides the music's notes.
	least = PACE_FIELDS // interval
	print("%s: key-ons %d on the title, %d in the window (at least %d)" % (name, title, window, least))
	if title < TITLE_KEYS_MIN:
		fails.append("FAIL %s keys: %d key-ons on the title, its music needs %d" % (name, title, TITLE_KEYS_MIN))
	if window < least:
		fails.append("FAIL %s keys: %d key-ons in the window, fewer than the bolts' %d" % (name, window, least))


def check_over(png, numbers, colours, fails):
	w, h, rgba = framecheck.read_rgba(str(png))
	ink = colours["INK_TITLE"]
	top = numbers["OVER_TITLE_Y"]
	dots = 0
	for y in range(top, top + numbers["TEXT_HEIGHT"]):
		for x in range(w):
			i = (y * w + x) * 4
			if tuple(v >> 3 for v in rgba[i:i + 3]) == ink:
				dots += 1
	print("stage: GAME OVER's row has %d dots of INK_TITLE %s (at least %d)" % (dots, ink, OVER_DOTS_MIN))
	if dots < OVER_DOTS_MIN:
		fails.append("FAIL stage over: the last frame isn't the game over (%d dots of INK_TITLE on its row)" % dots)


def main(argv):
	parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
	parser.add_argument("cue", help="ember_tide.cue, or ember_tide_control.cue")
	parser.add_argument("--out", help="where the runs' files go (default: <disc>.check beside the disc)")
	parser.add_argument("--expect-fail", action="append", metavar="TEXT",
		help="a control disc: the check must fail, and a FAIL line have TEXT")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args(argv)
	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		sys.stderr.write("ember_tide: %s\n" % e)
		return 2
	print("emulator: %s" % run)
	if run.kind != "native":
		sys.stderr.write("ember_tide: --frame-hashes and --scsp-keys are the native's\n")
		return 2

	cue = pathlib.Path(args.cue).resolve()
	out = pathlib.Path(args.out) if args.out else cue.parent / (cue.stem + ".check")
	out.mkdir(parents=True, exist_ok=True)
	numbers, colours = constants()
	fails = []

	stage = run_script(run, cue, out, "stage", stage_steps(), STAGE_FIELDS)
	if stage is None:
		return 2
	check_pace("stage", stage[0], fails)
	check_dark("stage", stage[0], fails)
	check_keys("stage", stage[1], numbers["SHOT_INTERVAL"], fails)
	check_over(stage[2], numbers, colours, fails)

	practice = run_script(run, cue, out, "practice", practice_steps(), PRACTICE_FIELDS)
	if practice is None:
		return 2
	check_pace("practice", practice[0], fails)
	check_dark("practice", practice[0], fails)
	check_keys("practice", practice[1], numbers["SHOT_INTERVAL"], fails)

	for line in fails:
		print(line)
	if args.expect_fail:
		missing = [t for t in args.expect_fail if not any(t in line for line in fails)]
		if missing:
			print("control: no FAIL line has %s" % ", ".join(missing))
			return 1
		print("control: failed as it must")
		return 0
	print("ember_tide: %s" % ("failed" if fails else "passed"))
	return 1 if fails else 0


if __name__ == "__main__":
	sys.exit(main(sys.argv[1:]))
