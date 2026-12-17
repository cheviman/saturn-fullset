"""
Name:         lines.py
Description:  Checks setTileMapLineScroll (#717) on lines.c's discs: in each frame read, every display line's bar is
              where one and the same frame's table puts it ((line + frame) % PERIOD dots right of the map's bar), and
              the rectangle the program drew on MARK_LINE's lines is where that frame puts the bar there (the table
              changes with the sprites), in both syncs. The control, game2d_lines_control, moves the lines a line
              further than its rectangle and must fail the rectangle.
Version:      0.1.1
Created:      12-12-2026
Modified:     16-12-2026 (0.1.1: frames counted from power on with the console drive's boot, #832),
              12-12-2026
Author:       Sebastian Toyos

The reference is lines.c's rule, not a frame of ours.

	py -3.14t sdk/tests/game2d/lines.py <build of the sdk>/tests/game2d [--out DIR] [the emulator's options]
"""

import argparse
import pathlib
import sys

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[1]))
import framecheck

BAR_X = 96	# the bar's column on line 0, before any scroll
BAR_WIDTH = 8	# the bar's width in dots
PERIOD = 64	# the scroll table's period in lines
MARK_LINE = 216	# the line the program draws its rectangle on (lines.c)
MARK_HEIGHT = 8	# the rectangle's height in lines

LIGHT = 200	# a dot is the bar's when R, G and B are all >= LIGHT
DARK = 64	# a dot is the rectangle's when R >= LIGHT and G < DARK and B < DARK

MARK_ROW = MARK_LINE + MARK_HEIGHT // 2	# the row the rectangle is read on

FRAMES = (1680, 1681, 1682)	# the frames read (SDK discs leave the BIOS near frame 855)

DISCS = (
	("game2d_lines", False),
	("game2d_lines_list", False),
	("game2d_lines_control", True),
)	# name, control


def runs(row, rgba, w, test):
	"""The runs of dots of row `row` where test(r, g, b) is true, as (start, length)."""
	out = []
	base = row * w * 4
	start = None
	for x in range(w):
		i = base + x * 4
		if test(rgba[i], rgba[i + 1], rgba[i + 2]):
			if start is None:
				start = x
		elif start is not None:
			out.append((start, x - start))
			start = None
	if start is not None:
		out.append((start, w - start))
	return out


def read_frame(path):
	"""(phases, mark_x): the phase of each row above the rectangle, and the rectangle's start on MARK_ROW."""
	w, h, rgba = framecheck.read_rgba(path)
	phases = []
	for y in range(MARK_LINE):
		found = runs(y, rgba, w, lambda r, g, b: r >= LIGHT and g >= LIGHT and b >= LIGHT)
		if len(found) == 1 and found[0][1] == BAR_WIDTH:
			phases.append((found[0][0] - BAR_X - y) % PERIOD)
		else:
			phases.append(None)
	found = runs(MARK_ROW, rgba, w, lambda r, g, b: r >= LIGHT and g < DARK and b < DARK)
	mark_x = found[0][0] if len(found) == 1 and found[0][1] == BAR_WIDTH else None
	return phases, mark_x


def check_frame(phases, mark_x):
	"""(phase, failures): the frame's one phase, and what of it is not so."""
	failures = []
	missing = [y for y, p in enumerate(phases) if p is None]
	if missing:
		failures.append(f"rows: {len(missing)} rows without the bar (first y {missing[0]})")
	seen = {}
	for y, p in enumerate(phases):
		if p is not None:
			seen.setdefault(p, []).append(y)
	if len(seen) > 1:
		parts = ", ".join(f"{p} on rows {ys[0]}-{ys[-1]}" for p, ys in sorted(seen.items()))
		failures.append(f"rows: phases differ: {parts}")
	phase = max(seen, key=lambda p: len(seen[p])) if seen else None
	if phase is not None:
		expected = BAR_X + (MARK_LINE + phase) % PERIOD
		if mark_x != expected:
			failures.append(f"mark: the rectangle at {mark_x}, the frame's bar at line {MARK_LINE} at {expected}")
	return phase, failures


def main(argv=None):
	parser = argparse.ArgumentParser(description=__doc__.splitlines()[1])
	parser.add_argument("build", type=pathlib.Path, help="folder with the .cue files")
	parser.add_argument("--out", type=pathlib.Path, default=None, help="where the frames are written (default <build>/lines.check)")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args(argv)
	run = framecheck.resolve_run(args)

	build = args.build.resolve()
	out_dir = (args.out if args.out is not None else build / "lines.check").resolve()
	out_dir.mkdir(parents=True, exist_ok=True)

	failed = 0
	for name, control in DISCS:
		cue = build / (name + ".cue")
		if not cue.exists():
			print(f"FAIL {name}: no disc {cue}")
			failed += 1
			continue
		phases_read = []
		found = []
		bad = False
		for frames in FRAMES:
			png = out_dir / f"{name}_{frames}.png"
			code, lines, stderr = framecheck.run_emulator(run, cue, frames, png)
			if code != 0:
				print(f"FAIL {name}: the emulator ended with {code} at {frames}: {stderr[-300:]}")
				failed += 1
				bad = True
				break
			phases, mark_x = read_frame(png)
			phase, failures = check_frame(phases, mark_x)
			phases_read.append(phase)
			found.extend(f"frame {frames}: {text}" for text in failures)
		if bad:
			continue
		if not control:
			if not found:
				print(f"ok {name}: every line of each frame from one table, the rectangle with it (phases {' '.join(str(p) for p in phases_read)})")
			else:
				for text in found:
					print(f"FAIL {name}: {text}")
				failed += 1
		else:
			marks = [text for text in found if "mark:" in text]
			if marks:
				print(f"ok {name}: caught ({marks[0]})")
			else:
				print(f"FAIL {name}: the control passed the rectangle")
				failed += 1

	if failed:
		print(f"FAIL {failed} of 3")
		return 1
	print("PASS")
	return 0


if __name__ == "__main__":
	sys.exit(main())