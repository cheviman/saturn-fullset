#!/usr/bin/env python3
"""
Name:         level.py
Description:  Runs libmic3d's levels of detail test discs (#705, sdk/tests/mic3d/level.c; the path and the record in
              level.h) and checks the record: the level each frame takes is the one the projection gives at its distance,
              with the margin, going away and coming back; its command list is the one that level's mesh gives drawn by
              itself, with as many commands as it has faces; and the points transformed are fewer than the finest's.
Version:      0.1.0
Created:      24-12-2026
Author:       Sebastian Toyos

What a model takes on the screen is worked out here in floating point from level.h's numbers: its sphere's diameter over
its distance, times the screen's distance in dots, (width / 2) / tan(half the field of view), or times the dots a unit
is with the orthographic camera. A frame within a thousandth of a threshold stops the check: the path must be told
apart. The control, mic3d_level_control, picks with no margin, and passes only when frames coming back take a level
the margin holds off.

    py sdk/tests/mic3d/level.py <mic3d_level.cue> [...] [--control] [--frames N] [--out FOLDER] [emulator options]
"""

import argparse
import math
import re
import struct
import sys
import tempfile
from pathlib import Path

# framecheck is in sdk/tests, one folder up from this script.
sys.path.insert(0, str(Path(__file__).resolve().parent.parent))

import framecheck

# The program starts near frame 855 with the US BIOS (#832), and each of its frames is three lists.
FRAMES = 3600
NEAR_THRESHOLD = 1e-3
# The rows of both of the discs' modes, and the width from which a dot is half as wide.
HEIGHT = 224
WIDTH_FINE = 640


def read_header(path):
	"""level.h's numbers: a whole number, or a list of them."""
	defines = {}
	for name, value in re.findall(r"^#define\s+(LEVEL_\w+)\s+((?:0x[0-9A-Fa-f]+|\d+)(?:UL)?(?:,\s*\d+)*)(?=\s|$)",
			path.read_text(encoding="utf-8"), re.M):
		numbers = [int(v.strip().removesuffix("UL"), 0) for v in value.split(",")]
		defines[name] = numbers if len(numbers) > 1 else numbers[0]
	defines["LEVEL_FRAMES"] = defines["LEVEL_PASSES"] * defines["LEVEL_STEPS"] * 2
	return defines


def dots_across(h, frame, width):
	"""How many dots the model is across at a frame, and the frame's pass and step."""
	turn, at = divmod(frame, 2 * h["LEVEL_STEPS"])
	step = at if at < h["LEVEL_STEPS"] else 2 * h["LEVEL_STEPS"] - 1 - at
	diameter = 2 * h["LEVEL_HALF"] * math.sqrt(2)
	if turn == 1:
		diameter *= h["LEVEL_SCALE"]
	if turn == 2:
		# render_orthographic_set's: at scale s a unit is W^2 / (H s) dots of 320 or 352 across, W and H the screen's
		# width and height in them, twice as many at 640 (libmic3d's display.c, ORTHO_DIVIDEND).
		units = width if width < WIDTH_FINE else width / 2
		scale = h["LEVEL_ORTHO_FIRST"] + step * h["LEVEL_ORTHO_STRIDE"]
		return diameter * (units * units / HEIGHT / scale) * (width / units)
	distance = h["LEVEL_NEAR"] + step * h["LEVEL_STRIDE"]
	return diameter * (width / 2) / math.tan(math.radians(h["LEVEL_FOV_DEGREES"]) / 2) / distance


def expected_levels(h, width):
	"""The level of every frame, and how many of them the margin alone holds."""
	level, held, levels = 0, 0, []
	for frame in range(h["LEVEL_FRAMES"]):
		size = dots_across(h, frame, width)
		for dots in h["LEVEL_DOTS"]:
			for threshold in (dots, dots * (1 + h["LEVEL_MARGIN"] / 256)):
				if abs(size / threshold - 1) < NEAR_THRESHOLD:
					raise ValueError(f"frame {frame} is {size:.4f} dots, too near the threshold {threshold}")
		plain = sum(size < dots for dots in h["LEVEL_DOTS"])
		back = sum(size < dots * (1 + h["LEVEL_MARGIN"] / 256) for dots in h["LEVEL_DOTS"])
		# Down to the level its size is of, up only past the margin.
		level = min(max(level, plain), back)
		held += level != plain
		levels.append(level)
	return levels, held


def check(run, cue, h, frames, folder, control):
	dump = folder / (cue.stem + "-dump")
	dump.mkdir(parents=True, exist_ok=True)
	code, lines, stderr = framecheck.run_emulator(run, cue, frames, folder / (cue.stem + ".png"), None, dump)
	if code not in (0, 1):
		return [f"{run.kind}: exit {code}\n" + "\n".join(lines) + stderr[-2000:]], ""
	vram = (dump / "vdp2-vram.bin").read_bytes()
	words = h["LEVEL_W_ROWS"] + h["LEVEL_FRAMES"] * h["LEVEL_ROW_WORDS"]
	w = struct.unpack_from(f">{words}I", vram, h["LEVEL_RECORD_OFFSET"])
	if w[h["LEVEL_W_DONE"]] != h["LEVEL_DONE"]:
		return [f"not done in {frames} frames: {w[h['LEVEL_W_FRAMES']]} frames of {h['LEVEL_FRAMES']}"], ""

	width = w[h["LEVEL_W_WIDTH"]]
	levels, held = expected_levels(h, width)
	rows = [w[h["LEVEL_W_ROWS"] + f * h["LEVEL_ROW_WORDS"]:][:h["LEVEL_ROW_WORDS"]] for f in range(h["LEVEL_FRAMES"])]
	faces = [sides * sides for sides in h["LEVEL_SIDES"]] + [0]
	wrong = [f for f, row in enumerate(rows) if row[0] != levels[f]]
	lists = [f for f, row in enumerate(rows) if row[2] != row[3]]
	# The doubled model passes the screen's sides near the camera, so its faces aren't all there.
	counts = [f for f, row in enumerate(rows) if f // (2 * h["LEVEL_STEPS"]) != 1 and row[1] != faces[min(row[0], h["LEVEL_COUNT"])]]
	changes = sum(a[0] != b[0] for a, b in zip(rows, rows[1:]))
	text = (f"{len(rows)} frames, {width} dots across; {changes} changes of level, {held} frames held by the margin; points "
		f"{w[h['LEVEL_W_POINTS']]}, the finest alone {w[h['LEVEL_W_POINTS_FINEST']]}; wrong levels {len(wrong)}, lists that "
		f"aren't their level's {len(lists)}")
	fails = []
	if set(levels) != set(range(h["LEVEL_COUNT"] + 1)) or held == 0:
		fails.append(f"level.h's path doesn't pass every level and margin: {sorted(set(levels))}, {held} held")
	if lists:
		fails.append(f"lists that aren't their level's mesh's: frames {lists[:8]}")
	if counts:
		fails.append(f"lists without a command a face: frames {counts[:8]}")
	if w[h["LEVEL_W_POINTS"]] >= w[h["LEVEL_W_POINTS_FINEST"]]:
		fails.append("no fewer points")
	if control:
		if len(wrong) != held:
			fails.append(f"the control's wrong levels are {len(wrong)}, not the {held} the margin holds")
	elif wrong:
		f = wrong[0]
		fails.append(f"{len(wrong)} wrong levels: frame {f}, {dots_across(h, f, width):.2f} dots, took {rows[f][0]}, not {levels[f]}")
	return fails, text


def main():
	parser = argparse.ArgumentParser(description="libmic3d's levels of detail against the projection.")
	parser.add_argument("cues", nargs="+", help="the mic3d_level discs' .cue files")
	parser.add_argument("--control", action="store_true", help="the discs are controls: its levels must have no margin")
	parser.add_argument("--frames", type=int, default=FRAMES)
	parser.add_argument("--out", metavar="FOLDER", help="run in this folder and keep it")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()
	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(f"level: {e}")
		return 2
	print(f"emulator: {run}")
	h = read_header(Path(__file__).resolve().parent / "level.h")

	failed = False
	with tempfile.TemporaryDirectory(prefix="janus-level-") as tmp:
		folder = Path(args.out).resolve() if args.out else Path(tmp)
		folder.mkdir(parents=True, exist_ok=True)
		for name in args.cues:
			cue = Path(name).resolve()
			if not cue.is_file():
				print(f"not found: {cue}")
				return 2
			fails, text = check(run, cue, h, args.frames, folder, args.control)
			print(f"{'FAIL' if fails else 'ok'} {cue.stem}{' (control)' if args.control else ''}: {text}")
			for fail in fails:
				print(f"     {fail}")
			failed = failed or bool(fails)
	return 1 if failed else 0


if __name__ == "__main__":
	sys.exit(main())
