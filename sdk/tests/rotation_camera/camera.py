# Name:         camera.py
# Description:  Checks the #1108 disc: runs it at several frames and checks every dot of each picture against a ray
#               cast of this script's own, a pinhole camera looking at scene.h's level planes and walls from
#               poses.h's eye and target: nothing of the VDP2's formulas. The picture says its pose (a counter the VDP1
#               draws with the walls), so the planes, the VDP2's, are checked against the pose of the VDP1's frame.
#               A dot passes if its colour is one of those the rays within 0.6 dots of it meet, or within 2 dots
#               where one of them meets a wall (the VDP1's edges, its corners on whole dots). Dots where a screen dot
#               holds more than half a colour square of the planes aren't judged. The controls: the floor of the version before
#               (rotation_floor_set, level, 1,024 steps) and tables written at once must fail; --expect-fail says so.
# Version:      0.1.0
# Created:      28-12-2026
# Author:       Sebastian Toyos

import argparse
import ast
import concurrent.futures
import math
import os
import pathlib
import re
import sys

sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
import framecheck

# The frames checked: the program starts near frame 855; they land on different poses.
FRAMES = (1300, 1311, 1322, 1333, 1344, 1355)
BACK = (0, 0, 0)
# Plane dots of a screen dot, the coefficient's limit (rotation_plane.h: a quarter of it under 128).
K_LIMIT = 512
# A dot whose map point moves more than this from a screen dot to the next (half a colour square) isn't judged: it
# holds several squares and a sub-dot difference picks another one.
FINE_DOTS = 32
PAGE_DOTS = 512
PLANES_SIDE = 4


def parse_defines(path):
	values = {}
	for line in path.read_text().splitlines():
		m = re.match(r"#define (\w+) (.+)$", line)
		if not m:
			continue
		text = m.group(2).strip()
		if text.startswith("{"):
			value = ast.literal_eval(text.replace("{", "[").replace("}", "]"))
		else:
			value = int(text)
		values[m.group(1)] = value
	return values


def parse_poses(path):
	rows = re.findall(r"^\t\{ (.*) \},$", path.read_text(), re.M)
	return [[int(v) for v in row.split(",")] for row in rows]


def normalize(v):
	n = math.sqrt(sum(c * c for c in v))
	return tuple(c / n for c in v)


def cross(a, b):
	return (a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0])


class Scene:
	def __init__(self, s, pose):
		self.s = s
		eye = tuple(v / 65536 for v in pose[0:3])
		target = tuple(v / 65536 for v in pose[3:6])
		forward = normalize(tuple(t - e for t, e in zip(target, eye)))
		right = normalize(cross(forward, (0.0, 1.0, 0.0)))
		down = cross(forward, right)
		self.eye = eye
		self.right = right
		self.down = down
		self.forward = forward

	def plane(self, direction, name):
		"""(distance, colour) where the ray meets the level plane, None past the coefficient's reach or behind."""
		s = self.s
		dy = direction[1]
		if dy == 0:
			return None
		t = (s[name + "_Y"] - self.eye[1]) / dy
		if t <= 0 or t * s["DOTS"] >= K_LIMIT:
			return None
		u = (self.eye[0] + t * direction[0] - s[name + "_ORIGIN_X"]) * s["DOTS"]
		v = (self.eye[2] + t * direction[2] - s[name + "_ORIGIN_Z"]) * s["DOTS"]
		if s[name + "_FLIP_Z"]:
			v = -v
		# The display area is the 4 x 4 planes; plane (i, j) shows map plane (i mod across, j mod down).
		side = s[name + "_PAGES"] * PAGE_DOTS
		wide = PAGE_DOTS * (2 if s[name + "_PLANE_PAGES"] >= 2 else 1)
		tall = PAGE_DOTS * (2 if s[name + "_PLANE_PAGES"] == 4 else 1)
		u = (u % (PLANES_SIDE * wide)) % side
		v = (v % (PLANES_SIDE * tall)) % side
		square = 16 * s["SQUARE_TILES"]
		colour = (3 * int(u // square) + 5 * int(v // square)) % s["COLOURS"]
		return t, tuple(s[name + "_COLOURS"][colour])

	def fine(self, h, v):
		"""True where the surface the dot at (h, v) shows moves over FINE_DOTS map dots a screen dot."""
		s = self.s
		a = h - s["CENTRE_X"]
		b = v - s["CENTRE_Y"]
		for name in ("FLOOR", "CEILING"):
			points = []
			for x, y in ((0, 0), (1, 0), (0, 1)):
				d = tuple((a + x) * self.right[i] + (b + y) * self.down[i] + s["FOCAL"] * self.forward[i] for i in range(3))
				t = (s[name + "_Y"] - self.eye[1]) / d[1] if d[1] else 0
				if t <= 0:
					# The next dot is past the horizon: as fine as it gets.
					if points:
						return True
					break
				points.append(((self.eye[0] + t * d[0]) * s["DOTS"], (self.eye[2] + t * d[2]) * s["DOTS"]))
			if len(points) == 3:
				return max(math.dist(points[0], points[1]), math.dist(points[0], points[2])) > FINE_DOTS
		return False

	def cast(self, h, v, walls=True):
		"""The colour of the ray through screen point (h, v), and whether it met a wall (walls: as if there)."""
		s = self.s
		a = h - s["CENTRE_X"]
		b = v - s["CENTRE_Y"]
		f = s["FOCAL"]
		d = (a * self.right[0] + b * self.down[0] + f * self.forward[0],
		     a * self.right[1] + b * self.down[1] + f * self.forward[1],
		     a * self.right[2] + b * self.down[2] + f * self.forward[2])
		best = None
		colour = BACK
		wall = False
		for name in ("FLOOR", "CEILING"):
			hit = self.plane(d, name)
			if hit and (best is None or hit[0] < best):
				best, colour = hit
		ex, ey, ez = self.eye
		for k, (x0, z0, x1, z1, y0, y1) in enumerate(s["WALLS"] if walls else ()):
			det = d[0] * -(z1 - z0) + d[2] * (x1 - x0)
			if det == 0:
				continue
			t = ((x0 - ex) * -(z1 - z0) + (z0 - ez) * (x1 - x0)) / det
			along = (d[0] * (z0 - ez) - d[2] * (x0 - ex)) / det
			if t <= 0 or not 0 <= along <= 1 or not y0 <= ey + t * d[1] <= y1:
				continue
			if best is None or t < best:
				best, colour, wall = t, tuple(s["WALL_COLOURS"][k]), True
		return colour, wall


def counter_pose(s, rows):
	pose = 0
	for b in range(s["COUNTER_BITS"]):
		x = s["COUNTER_X"] + b * s["COUNTER_STEP"] + s["COUNTER_DOTS"] // 2
		colour = rows[s["COUNTER_Y"] + s["COUNTER_DOTS"] // 2][x]
		if colour == (31, 31, 31):
			pose |= 1 << b
		elif colour != (8, 8, 8):
			raise ValueError("no counter at dot %d: %s" % (x, colour))
	return pose


def in_counter(s, h, v):
	return (s["COUNTER_X"] - 1 <= h <= s["COUNTER_X"] + s["COUNTER_BITS"] * s["COUNTER_STEP"]
		and s["COUNTER_Y"] - 1 <= v <= s["COUNTER_Y"] + s["COUNTER_DOTS"])


def check(s, scene, rows):
	"""(mismatched dots by surface the centre ray meets, dots checked by surface, the first mismatches)."""
	wrong = {"floor": 0, "ceiling": 0, "wall": 0, "back": 0}
	seen = dict(wrong, fine=0)
	first = []
	floor_colours = {tuple(c) for c in s["FLOOR_COLOURS"]}
	ceiling_colours = {tuple(c) for c in s["CEILING_COLOURS"]}
	near = [(x, y) for y in (-0.6, 0, 0.6) for x in (-0.6, 0, 0.6) if x or y]
	far = [(x, y) for y in (-2, -1, 0, 1, 2) for x in (-2, -1, 0, 1, 2) if x or y]
	for v in range(s["SCREEN_H"]):
		for h in range(s["SCREEN_W"]):
			if in_counter(s, h, v):
				continue
			actual = rows[v][h]
			colour, wall = scene.cast(h, v)
			if not wall and scene.fine(h, v):
				seen["fine"] += 1
				continue
			kind = ("wall" if wall else "floor" if colour in floor_colours else
				"ceiling" if colour in ceiling_colours else "back")
			seen[kind] += 1
			if actual == colour:
				continue
			if any(scene.cast(h + x, v + y)[0] == actual for x, y in near):
				continue
			edge = [scene.cast(h + x, v + y) for x, y in far]
			if (wall or any(w for _, w in edge)) and any(c == actual for c, _ in edge):
				continue
			# A wall's edge the VDP1 leaves a dot short: the plane behind shows through it.
			if (wall and not all(w for _, w in edge)
					and any(scene.cast(h + x, v + y, False)[0] == actual for x, y in near + [(0, 0)])):
				continue
			wrong[kind] += 1
			if len(first) < 5:
				first.append("dot (%d, %d): %s, expected %s (%s)" % (h, v, actual, colour, kind))
	return wrong, seen, first


def run_one(s, poses, run, cue, out, frames):
	png = out / ("frame_%d.png" % frames)
	code, lines, stderr = framecheck.run_emulator(run, cue, frames, str(png))
	if code != 0:
		sys.stderr.write(stderr)
		sys.exit(2)
	w, h, rgba = framecheck.read_rgba(str(png))
	if (w, h) != (s["SCREEN_W"], s["SCREEN_H"]):
		raise ValueError("a picture of %d x %d" % (w, h))
	rows = [[(rgba[(y * w + x) * 4] >> 3, rgba[(y * w + x) * 4 + 1] >> 3, rgba[(y * w + x) * 4 + 2] >> 3)
		for x in range(w)] for y in range(h)]
	pose = counter_pose(s, rows)
	wrong, seen, first = check(s, Scene(s, poses[pose]), rows)
	return frames, pose, wrong, seen, first


def main(argv):
	parser = argparse.ArgumentParser(description="The camera planes test (#1108).")
	parser.add_argument("build", help="the folder with the discs (build/<sdk>/tests/rotation_camera)")
	parser.add_argument("--control", choices=["old_floor", "at_once"], default=None, help="run that control disc")
	parser.add_argument("--wide", action="store_true", help="run the disc with planes of 2 x 1 pages")
	parser.add_argument("--expect-fail", action="store_true", help="the run must fail")
	parser.add_argument("--frame", type=int, action="append", default=None, help="only these frames")
	parser.add_argument("--out", default=None, help="output folder (default: <build>/camera_out)")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args(argv)

	here = pathlib.Path(__file__).resolve().parent
	s = parse_defines(here / "scene.h")
	poses = parse_poses(here / "poses.h")
	build = pathlib.Path(args.build)
	name = "rotation_camera" + ("_control_" + args.control if args.control else "")
	if args.wide:
		name = "rotation_camera_wide"
		s.update(FLOOR_PAGES=s["WIDE_PAGES"], FLOOR_PLANE_PAGES=s["WIDE_PLANE_PAGES"],
			CEILING_PLANE_PAGES=s["WIDE_PLANE_PAGES"])
	out = pathlib.Path(args.out) if args.out else build / "camera_out" / name
	out.mkdir(parents=True, exist_ok=True)
	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		sys.stderr.write("camera: %s\n" % e)
		return 2
	print("emulator: %s" % run)

	failed = False
	shown = set()
	with concurrent.futures.ThreadPoolExecutor(max_workers=4) as pool:
		jobs = [pool.submit(run_one, s, poses, run, str(build / (name + ".cue")), out, f)
			for f in (args.frame or FRAMES)]
		for job in jobs:
			frames, pose, wrong, seen, first = job.result()
			shown.add(pose)
			bad = sum(wrong.values())
			print("%s frame %d pose %2d: wrong %s of %s" % ("ok  " if not bad else "FAIL", frames, pose,
				" ".join("%s %d" % kv for kv in wrong.items()), " ".join("%s %d" % kv for kv in seen.items())))
			for line in first:
				print("     " + line)
			failed = failed or bad != 0
	if not args.control and len(shown) < 3:
		print("FAIL the frames show only %d poses: the program doesn't move" % len(shown))
		failed = True

	if args.expect_fail:
		print("control: failed as it must" if failed else "control: the run passed, it must fail")
		return 0 if failed else 1
	print("camera: passed" if not failed else "camera: failed")
	return 1 if failed else 0


if __name__ == "__main__":
	sys.exit(main(sys.argv[1:]))
