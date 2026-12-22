"""
Name:         mosaic.py
Description:  Checks setTileMapMosaic (#717) on mosaic.c's discs: with the map at scroll (0, 0) every dot of the
              frame is the map's dot at the top-left of its SIZE x SIZE block (ST-058-R2 p. 117), the map's colours
              worked out by make_lines_maps.py's rule, not read from a frame. The control, game2d_mosaic_control,
              draws blocks of 3 and must fail the blocks of 4. game2d_mosaic_first and _second shrink a mosaic over two
              maps by calls on the first alone and show one of them (#859): with libgame2d from before it they stop on
              an assert.
Version:      0.2.0
Created:      12-12-2026
Modified:     21-12-2026 (0.2.0: a mosaic of two maps, #859),
              16-12-2026 (0.1.1: frames counted from power on with the console drive's boot, #832),
              12-12-2026
Author:       Sebastian Toyos

    py -3.14t sdk/tests/game2d/mosaic.py <build of the sdk>/tests/game2d [--out DIR] [the emulator's options]
"""

import argparse
import pathlib
import sys

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[1]))
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
import framecheck
import make_lines_maps

SIZE = 4  # mosaic.c's blocks.
FRAMES = 1580  # SDK discs leave the BIOS near frame 855.
CHANNEL_SHIFT = 3  # channels compared on their top 5 bits (the VDP2 keeps 5).
DISCS = (("game2d_mosaic", False), ("game2d_mosaic_first", False), ("game2d_mosaic_second", False),
	("game2d_mosaic_control", True))


def expected(x, y):
	"""The map's dot at the top-left of the (x, y) dot's SIZE x SIZE block, 5 bits per channel."""
	r, g, b, a = make_lines_maps.mosaic_colour(make_lines_maps.mosaic_number(x - x % SIZE, y - y % SIZE))
	return r >> CHANNEL_SHIFT, g >> CHANNEL_SHIFT, b >> CHANNEL_SHIFT


def check_frame(path):
	"""[] when every dot of the frame is its block's top-left map dot, else one failure naming the first dot that isn't."""
	w, h, rgba = framecheck.read_rgba(path)
	bad = 0
	first = None
	for y in range(h):
		for x in range(w):
			i = (y * w + x) * 4
			got = rgba[i] >> CHANNEL_SHIFT, rgba[i + 1] >> CHANNEL_SHIFT, rgba[i + 2] >> CHANNEL_SHIFT
			if got != expected(x, y):
				bad += 1
				if first is None:
					first = (x, y, got)
	if bad == 0:
		return []
	x, y, got = first
	return ["blocks: %d of %d dots differ; first at (%d, %d): frame (%d, %d, %d), expected (%d, %d, %d)"
			% (bad, w * h, x, y, got[0], got[1], got[2], *expected(x, y))]


def main(argv=None):
	parser = argparse.ArgumentParser(description=__doc__)
	parser.add_argument("build", type=pathlib.Path, help="the sdk's build of tests/game2d")
	parser.add_argument("--out", type=pathlib.Path, default=None, help="where the frames go")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args(argv)

	run = framecheck.resolve_run(args)
	out_dir = args.out if args.out is not None else args.build / "mosaic.check"
	out_dir.mkdir(parents=True, exist_ok=True)

	failed = 0
	for name, control in DISCS:
		cue = args.build / (name + ".cue")
		if not cue.exists():
			print("FAIL %s: no disc %s" % (name, cue))
			failed += 1
			continue
		png = out_dir / (name + ".png")
		code, lines, stderr = framecheck.run_emulator(run, cue, FRAMES, png)
		if code != 0:
			print("FAIL %s: the emulator ended with %d: %s" % (name, code, stderr[-300:]))
			failed += 1
			continue
		failures = check_frame(png)
		if not control:
			if not failures:
				print("ok %s: every dot its block's top-left dot of the map" % name)
			else:
				for text in failures:
					print("FAIL %s: %s" % (name, text))
				failed += 1
		else:
			if failures:
				print("ok %s: caught (%s)" % (name, failures[0]))
			else:
				print("FAIL %s: the control passed the blocks" % name)
				failed += 1

	if failed:
		print("FAIL %d of %d" % (failed, len(DISCS)))
		return 1
	print("PASS")
	return 0


if __name__ == "__main__":
	sys.exit(main())