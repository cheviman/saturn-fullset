"""
Name:         polygon.py
Description:  Checks drawTriangle and drawQuad (#872) on polygon.c's discs. The shapes are read from polygon.c and each
              dot worked out from their geometry, not from a frame: a dot more than EDGE dots inside a shape has its
              colour, one more than EDGE outside every shape the back colour, and the dots nearer an edge than that
              aren't judged, as the manual doesn't give which of the nearest dots a slanted edge takes (ST-013-R3
              7.9, p. 130) nor where it fills beside it (1.3, p. 9). Every corner on the screen must be drawn. game2d_polygon_direct draws the same corners with
              liblayer2d's call: its frame must be the same, dot by dot. The control, game2d_polygon_control, moves a
              corner 4 dots and must fail.
Version:      0.1.0
Created:      21-12-2026
Modified:     21-12-2026
Author:       Sebastian Toyos

    py -3.14t sdk/tests/game2d/polygon.py <build of the sdk>/tests/game2d [--out DIR] [the emulator's options]
"""

import argparse
import math
import pathlib
import re
import sys

HERE = pathlib.Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent))
import framecheck

FRAMES = 1580  # SDK discs leave the BIOS near frame 855.
CHANNEL_SHIFT = 3  # the frame buffer keeps 5 bits a channel
# How far off the straight line a slanted edge's dots may be: a line's dot is up to half a dot off on the axis it doesn't
# step along, and the dot the VDP1 adds beside it, so that no hole is left (ST-013-R3 1.3, p. 9), is one more.
EDGE = 1.5
MIN_JUDGED = 200  # fewer dots inside a shape on the screen than this and it proves little
ROW = re.compile(r"\{ ([34]), \{ ([-0-9, ]+) \}, (\d+), (\d+), COLOR_RGB\((\d+), (\d+), (\d+)\) \}")


def shapes():
	"""polygon.c's shapes: the corners on the screen and the colour."""
	found = []
	for m in ROW.finditer((HERE / "polygon.c").read_text(encoding="utf-8")):
		at = [int(v) for v in m.group(2).split(",")]
		camera = int(m.group(3)), int(m.group(4))
		corners = [(at[2 * k] - camera[0], at[2 * k + 1] - camera[1]) for k in range(int(m.group(1)))]
		found.append((corners, tuple(int(v) for v in m.group(5, 6, 7))))
	return found


def distance(corners, x, y):
	"""How far (x, y) is from a convex shape's edges: positive inside, negative outside."""
	inside = True
	sign = 0
	nearest = math.inf
	for (ax, ay), (bx, by) in zip(corners, corners[1:] + corners[:1]):
		dx, dy = bx - ax, by - ay
		cross = dx * (y - ay) - dy * (x - ax)
		if cross:
			inside = inside and sign in (0, 1 if cross > 0 else -1)
			sign = 1 if cross > 0 else -1
		t = max(0.0, min(1.0, ((x - ax) * dx + (y - ay) * dy) / (dx * dx + dy * dy)))
		nearest = min(nearest, math.hypot(x - ax - t * dx, y - ay - t * dy))
	return nearest if inside else -nearest


def check(rgba, w, h, scene):
	"""The faults of a frame against the scene; the last shape drawn over the others."""
	faults = []
	judged = [0] * len(scene)
	boxes = [(min(x for x, _ in c) - 2, max(x for x, _ in c) + 2, min(y for _, y in c) - 2, max(y for _, y in c) + 2)
		for c, _ in scene]
	wrong = {}
	for y in range(h):
		for x in range(w):
			owner = None
			near = False
			for n, (corners, _) in enumerate(scene):
				left, right, top, bottom = boxes[n]
				if not (left <= x <= right and top <= y <= bottom):
					continue
				d = distance(corners, x, y)
				if d > EDGE:
					owner = n
					near = False
				elif d >= -EDGE:
					near = True
			if near:
				continue
			want = scene[owner][1] if owner is not None else (0, 0, 0)
			i = (y * w + x) * 4
			got = tuple(v >> CHANNEL_SHIFT for v in rgba[i:i + 3])
			if owner is not None:
				judged[owner] += 1
			if got != want:
				wrong.setdefault(owner, []).append((x, y, got, want))
	for owner, dots in wrong.items():
		x, y, got, want = dots[0]
		what = "the back" if owner is None else "shape %d" % owner
		faults.append("%s: %d dots differ; first at (%d, %d): %s, expected %s" % (what, len(dots), x, y, got, want))
	for n, (corners, colour) in enumerate(scene):
		on = all(0 <= x < w and 0 <= y < h for x, y in corners)
		if on and judged[n] < MIN_JUDGED:
			faults.append("shape %d: only %d dots judged" % (n, judged[n]))
		for x, y in corners if on else ():
			i = (y * w + x) * 4
			got = tuple(v >> CHANNEL_SHIFT for v in rgba[i:i + 3])
			if got != colour:
				faults.append("shape %d: its corner (%d, %d) is %s, not drawn" % (n, x, y, got))
	return faults, sum(judged)


def main(argv=None):
	parser = argparse.ArgumentParser(description=__doc__)
	parser.add_argument("build", type=pathlib.Path, help="the sdk's build of tests/game2d")
	parser.add_argument("--out", type=pathlib.Path, default=None, help="where the frames go")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args(argv)

	run = framecheck.resolve_run(args)
	out_dir = args.out if args.out is not None else args.build / "polygon.check"
	out_dir.mkdir(parents=True, exist_ok=True)
	scene = shapes()
	if len(scene) != 11:
		print("FAIL polygon.c's shapes read: %d, not 11" % len(scene))
		return 1

	failed = 0
	frames = {}
	for name in ("game2d_polygon", "game2d_polygon_direct", "game2d_polygon_control"):
		png = out_dir / (name + ".png")
		code, _lines, stderr = framecheck.run_emulator(run, args.build / (name + ".cue"), FRAMES, png)
		if code != 0:
			print("FAIL %s: the emulator ended with %d: %s" % (name, code, stderr[-300:]))
			return 1
		w, h, rgba = framecheck.read_rgba(png)
		frames[name] = bytes(rgba)
		faults, judged = check(rgba, w, h, scene)
		if name.endswith("_control"):
			caught = [fault for fault in faults if fault.startswith("shape 0")]
			print("ok %s: caught (%s)" % (name, caught[0]) if caught else "FAIL %s: the control passed" % name)
			failed += not caught
			continue
		for fault in faults:
			print("FAIL %s: %s" % (name, fault))
		failed += bool(faults)
		if not faults:
			print("ok %s: %d dots inside the shapes and every one outside" % (name, judged))
	same = frames["game2d_polygon"] == frames["game2d_polygon_direct"]
	print("%s the frame of liblayer2d's own polygons is %sthe same" % ("ok" if same else "FAIL", "" if same else "not "))
	failed += not same
	print("PASS" if not failed else "FAIL %d" % failed)
	return 1 if failed else 0


if __name__ == "__main__":
	sys.exit(main())
