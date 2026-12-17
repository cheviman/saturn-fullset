"""
Name:         sync.py
Description:  Checks setFrameSync's one field a frame (#716) on sync.c's discs: in two frames DELTA fields apart the
              rectangle and the map's bar are in the same column (the VDP2's registers change with the sprites), and
              the bar moved SPEED dots a field (one frame a field). Its controls must fail: game2d_sync_ahead draws the
              rectangle a frame ahead (the column check fails), game2d_sync_slow takes two fields a frame (the pace
              check fails).
Version:      0.1.1
Created:      12-12-2026
Modified:     16-12-2026 (0.1.1: frames counted from power on with the console drive's boot, #832),
              12-12-2026
Author:       Sebastian Toyos

The reference is sync.c's rule, not a frame of ours: the bar is wherever the map put it, and the rectangle must be
over it; the bar's pace is the map's SPEED a frame, one frame a field.

	py -3.14t sdk/tests/game2d/sync.py <build of the sdk>/tests/game2d [--out DIR] [the emulator's options]
"""

import argparse
import pathlib
import sys

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[1]))
import framecheck

MAP_WIDTH = 512  # the map's width in dots; the bar wraps around it
BAR_WIDTH = 8  # the bar's width in dots (sync.c's)
SPEED = 1  # the bar's pace in dots a field (sync.c's)

BAR_ROW = 100  # the row read for the bar (the map covers the whole screen; the rectangle is lower)
MARK_ROW = 200  # the row read for the rectangle (sync.c's MARK_Y 192, MARK_HEIGHT 16)

LIGHT = 200  # a dot is lit when its channels are at least this
DARK = 64  # the rectangle's green and blue are below this

STARTS = (1680, 1936, 2192)  # the first frames tried (the bar is on the screen 320 of every 512 frames, so one of two starts 256 apart has it at both reads)
DELTA = 60  # fields between the two reads

DISCS = ("game2d_sync", "game2d_sync_ahead", "game2d_sync_slow")


def runs(row, rgba, w, test):
	"""The list of (start, length) of the runs of consecutive dots of row `row` for which test(r, g, b) is true."""
	found = []
	start = None
	for x in range(w):
		i = (row * w + x) * 4
		if test(rgba[i], rgba[i + 1], rgba[i + 2]):
			if start is None:
				start = x
		else:
			if start is not None:
				found.append((start, x - start))
				start = None
	if start is not None:
		found.append((start, w - start))
	return found


def read_frame(path):
	"""(bar_x, mark_x), each the start x of the only run of BAR_WIDTH dots in its row, or None when the row has no
	run of exactly BAR_WIDTH dots, or more than one (the bar or the rectangle cut by the screen's edge, or off it)."""
	w, h, rgba = framecheck.read_rgba(path)

	def bar(r, g, b):
		return r >= LIGHT and g >= LIGHT and b >= LIGHT

	def mark(r, g, b):
		return r >= LIGHT and g < DARK and b < DARK

	bar_runs = [s for s, n in runs(BAR_ROW, rgba, w, bar) if n == BAR_WIDTH]
	mark_runs = [s for s, n in runs(MARK_ROW, rgba, w, mark) if n == BAR_WIDTH]
	if len(bar_runs) != 1 or len(mark_runs) != 1:
		return None
	return bar_runs[0], mark_runs[0]


def measure(run, cue, out_dir):
	"""For each start in STARTS: run the disc to `start` and to `start + DELTA` frames into out_dir/<cue stem>_<frames>
	.png; read both; if any of the four values is None, try the next start; else return (start, (bar0, mark0),
	(bar1, mark1)). If no start works return None. An emulator code != 0 raises RuntimeError with its lines and stderr."""
	out_dir.mkdir(parents=True, exist_ok=True)
	for start in STARTS:
		reads = []
		for frames in (start, start + DELTA):
			png = out_dir / f"{cue.stem}_{frames}.png"
			code, lines, stderr = framecheck.run_emulator(run, cue, frames, png)
			if code != 0:
				raise RuntimeError(f"{cue.name} at {frames} frames: emulator code {code}\n{lines}\n{stderr}")
			reads.append(read_frame(png))
		if any(read is None for read in reads):
			continue
		return start, reads[0], reads[1]
	return None


def check(result):
	"""The list of failure strings (empty = pass): the column of each of the two frames where mark != bar, and the
	pace of the bar between them."""
	start, (bar0, mark0), (bar1, mark1) = result
	failures = []
	for frames, bar, mark in ((start, bar0, mark0), (start + DELTA, bar1, mark1)):
		if mark != bar:
			failures.append(f"column: frame {frames}, bar at {bar}, rectangle at {mark}")
	moved = (bar0 - bar1) % MAP_WIDTH  # the map scrolls left: the bar's x goes down
	expected = (DELTA * SPEED) % MAP_WIDTH
	if moved != expected:
		failures.append(f"pace: the bar moved {moved} dots in {DELTA} fields, expected {expected}")
	return failures


def main(argv=None):
	parser = argparse.ArgumentParser(description=__doc__)
	parser.add_argument("build", type=pathlib.Path, help="the folder with the .cue files")
	parser.add_argument("--out", type=pathlib.Path, default=None, help="where the frames are written (default <build>/sync.check)")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args(argv)
	run = framecheck.resolve_run(args)
	out_dir = args.out if args.out is not None else args.build / "sync.check"

	failures = 0
	for name in DISCS:
		cue = args.build / (name + ".cue")
		if not cue.exists():
			print(f"FAIL {name}: no disc {cue}")
			failures += 1
			continue
		result = measure(run, cue, out_dir)
		if result is None:
			print(f"FAIL {name}: no start had the bar and the rectangle on the screen")
			failures += 1
			continue
		found = check(result)
		if name == "game2d_sync":
			for text in found:
				print(f"FAIL game2d_sync: {text}")
			if not found:
				print("ok game2d_sync: in step, one frame a field")
			else:
				failures += 1
		elif name == "game2d_sync_ahead":
			columns = [text for text in found if text.startswith("column")]
			if columns:
				print(f"ok game2d_sync_ahead: caught ({columns[0]})")
			else:
				print("FAIL game2d_sync_ahead: the control passed the column check")
				failures += 1
		else:
			pace = [text for text in found if text.startswith("pace")]
			if pace:
				print(f"ok game2d_sync_slow: caught ({pace[0]})")
			else:
				print("FAIL game2d_sync_slow: the control passed the pace check")
				failures += 1

	if failures:
		print(f"FAIL {failures} of 3")
		return 1
	print("PASS")
	return 0


if __name__ == "__main__":
	sys.exit(main())