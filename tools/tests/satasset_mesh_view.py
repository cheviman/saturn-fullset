#!/usr/bin/env python3
"""
Name:         satasset_mesh_view.py
Description:  The test of satasset's models seen from a fixed side (#1048), which satasset_mesh.py runs: the walker's lists
              drawn here one face over another, from places of the view and from places between them, against the nearest face
              of each dot; the faces a box shows from a side and their light, worked out by hand; the view's files and the
              options refused.
Version:      0.1.0
Created:      26-12-2026
Author:       Sebastian Toyos

The pictures are worked out here with no line of the VDP1's: a dot is a face's when its middle is inside it, and its distance is
the plane's there. So a face's edge can be a dot from satasset's, and only a dot whose two faces are DEPTH_APART from each other
counts. The control draws the lists the other way round. By itself:
    py tools/tests/satasset_mesh_view.py <satasset>
"""

import math
import os
import re
import subprocess
import sys
import tempfile

import satasset_mesh_frames as frames

SCREEN = 176.0
# Units between two faces at a dot, under which either is right.
DEPTH_APART = 1.0
# How much of the pictures the lists may have wrong, of a hundred; satasset says 0.37 with the VDP1's dots.
WRONG_MOST = 1.0

VIEW = "distance 100\nheight 0\nturn 0\ntarget 0 0 0\n"
# Each a view's file, and the line its message names, or None for the file alone.
VIEWS_REFUSED = {
	"no distance": ("height 0\nturn 0\n", None), "no height": ("distance 9\nturn 0\n", None), "no turn": ("distance 9\nheight 0\n", None),
	"an unknown line": (VIEW + "camera 1 2 3\n", 5), "no number": ("distance\nheight 0\nturn 0\n", 1),
	"a word": ("distance far\nheight 0\nturn 0\n", 1), "nan": ("distance nan\nheight 0\nturn 0\n", 1),
	"a number past fix16": ("distance 40000\nheight 0\nturn 0\n", 1), "a distance of 0": ("distance 0\nheight 0\nturn 0\n", 1),
	"a range the other way": ("# a comment\ndistance 9\nheight 5 -5\nturn 0\n", 3), "more than a turn": ("distance 9\nheight 0\nturn 0 361\n", 3),
	"a line twice": (VIEW + "turn 5\n", 5), "three heights": ("distance 9\nheight 0 1 2\nturn 0\n", 2), "one step": (VIEW + "steps 1\n", 5),
	"half a step": (VIEW + "steps 2.5\n", 5), "an angle of 180": (VIEW + "fov 180 352\n", 5), "a fourth light": (VIEW + "light 0 -1 0 9 9 9\n" * 4, 8),
	"a light that goes nowhere": (VIEW + "light 0 0 0 9 9 9\n", 5), "a colour of 32": (VIEW + "light 0 -1 0 32 9 9\n", 5),
	"too many places": ("distance 9 10\nheight 0 1\nturn 0 9\nsteps 17\n", None),
	"seven numbers": (VIEW + "light 0 -1 0 9 9 9 9\n", 5), "a long line": (VIEW + "#" * 600 + "\n", 5),
}

# A box of 20 by 20 by 20 with a face of its own colour a side: +Z, -Z, +X, -X, +Y, -Y.
BOX_NORMALS = ((0, 0, 1), (0, 0, -1), (1, 0, 0), (-1, 0, 0), (0, 1, 0), (0, -1, 0))
BOX = """mtllib box.mtl
v -10 -10 10\nv 10 -10 10\nv 10 10 10\nv -10 10 10\nv -10 -10 -10\nv 10 -10 -10\nv 10 10 -10\nv -10 10 -10
usemtl m0\nf 1 2 3 4\nusemtl m1\nf 6 5 8 7\nusemtl m2\nf 2 6 7 3\nusemtl m3\nf 5 1 4 8\nusemtl m4\nf 4 3 7 8\nusemtl m5\nf 5 6 2 1
"""


def dot(a, b):
	return sum(x * y for x, y in zip(a, b))


def camera(distance, height, turn, target):
	"""The eye and its right, up and ahead."""
	a = math.radians(turn)
	eye = (math.sin(a) * distance, height, math.cos(a) * distance)
	ahead = [t - e for t, e in zip(target, eye)]
	length = math.sqrt(dot(ahead, ahead))
	ahead = [x / length for x in ahead]
	flat = math.hypot(ahead[0], ahead[2])
	right = (-ahead[2] / flat, 0.0, ahead[0] / flat)
	up = (right[1] * ahead[2] - right[2] * ahead[1], right[2] * ahead[0] - right[0] * ahead[2],
		right[0] * ahead[1] - right[1] * ahead[0])
	return eye, right, up, ahead


def face_dots(corners):
	"""Each dot of a face, corners of x, y and distance on the screen: (x, y) and the distance there."""
	x0, x1 = math.floor(min(c[0] for c in corners)), math.ceil(max(c[0] for c in corners))
	y0, y1 = math.floor(min(c[1] for c in corners)), math.ceil(max(c[1] for c in corners))
	# One over the distance is a plane on the screen: through the corners A, B and C, or A, C and D when those are on a line
	for a, b, c in ((corners[0], corners[1], corners[2]), (corners[0], corners[2], corners[3])):
		area = (b[0] - a[0]) * (c[1] - a[1]) - (c[0] - a[0]) * (b[1] - a[1])
		if abs(area) > 1e-9:
			break
	else:
		return
	qa, qb, qc = (1.0 / p[2] for p in (a, b, c))
	dx = ((qb - qa) * (c[1] - a[1]) - (qc - qa) * (b[1] - a[1])) / area
	dy = ((qc - qa) * (b[0] - a[0]) - (qb - qa) * (c[0] - a[0])) / area
	edges = list(zip(corners, corners[1:] + corners[:1]))
	for y in range(y0, y1):
		py = y + 0.5
		cross = sorted(p[0] + (py - p[1]) * (q[0] - p[0]) / (q[1] - p[1]) for p, q in edges if (p[1] > py) != (q[1] > py))
		for left, right in zip(cross[::2], cross[1::2]):
			for x in range(max(x0, math.ceil(left - 0.5)), min(x1, math.ceil(right - 0.5))):
				yield (x, y), 1.0 / (qa + (x + 0.5 - a[0]) * dx + (py - a[1]) * dy)


def pictures(points, faces, order, place):
	"""The dots of the exact picture, and how many the faces drawn in this order have wrong."""
	eye, right, up, ahead = place
	seen = []
	for p in points:
		v = [x / 65536 - e for x, e in zip(p, eye)]
		depth = dot(v, ahead)
		seen.append((dot(v, right) * SCREEN / depth, -dot(v, up) * SCREEN / depth, depth))
	dots = [dict(face_dots([seen[c] for c in face])) for face in faces]
	nearest = {}
	for f, face in enumerate(faces):
		a = [seen[c] for c in face]
		# Against the clock with y up is towards the camera, by both of its halves together
		if sum(p[0] * q[1] - q[0] * p[1] for p, q in zip(a, a[1:] + a[:1])) >= 0.0:
			continue
		for at, depth in dots[f].items():
			if at not in nearest or depth < nearest[at]:
				nearest[at] = depth
	drawn = {}
	for f in order:
		drawn.update(dots[f])
	wrong = sum(1 for at, depth in nearest.items() if abs(drawn.get(at, 1e9) - depth) > DEPTH_APART)
	return len(nearest), wrong


def lists_of(c, symbol):
	return [[(int(f), int(color, 16)) for f, color in re.findall(r"\{ (\d+), 0x([0-9A-F]{4}) \}", body)]
		for body in re.findall(rf"mesh_fixed_face_t {symbol}_fixed_\d+\[\d+\] = \{{(.*?)\n\}};", c, re.S)]


def _walker_checks(run, tmp, fails):
	view = "distance 120\nheight 40 72\nturn 0 60\ntarget 0 30 0\n"
	frames._put(tmp, "walk.view", view)
	files = [os.path.join(frames.WALKER, f"walk_{i}.dae") for i in range(frames.WALK_FRAMES)]
	args = [a for f in files[1:] for a in ("--frame", f)]
	r = run("mesh", files[0], "walkv.c", "walkv.h", "walkv", *args, "--view", "walk.view", "--fixed")
	if r.returncode:
		fails.append(f"the walker from its side: exit {r.returncode}: {r.stderr.strip()}")
		return
	c, h = frames._text(tmp, "walkv.c"), frames._text(tmp, "walkv.h")
	walk = frames.Animated(c, h, "walkv")
	faces = frames._polygons(c, "walkv")
	lists = lists_of(c, "walkv")
	if len(lists) != walk.count or any(len({f for f, _ in faces_of}) != len(faces_of) for faces_of in lists):
		fails.append(f"the walker from its side: {len(lists)} lists, or one with a face twice")
		return
	all_dots = all_wrong = all_control = 0
	# Two of the places the converter looked at, 5 a range, and two between
	for distance, height, turn in ((120, 40, 0), (120, 72, 60), (120, 52, 22), (120, 60, 37)):
		place = camera(distance, height, turn, (0, 30, 0))
		for f in range(0, walk.count, 3):
			order = [face for face, _ in lists[f]]
			dots, wrong = pictures(walk.points[f], faces, order, place)
			all_dots, all_wrong = all_dots + dots, all_wrong + wrong
			all_control += pictures(walk.points[f], faces, order[::-1], place)[1]
	if all_wrong * 100 > WRONG_MOST * all_dots:
		fails.append(f"the walker's lists: {all_wrong} dots of {all_dots} aren't the nearest face's")
	if all_control * 100 < 20 * all_dots:
		fails.append(f"the walker's lists: the control, back to front, has {all_control} dots wrong of {all_dots} and wasn't seen")
	# In a file for the disc: the same faces and colours, two halves each, somewhere in it
	r = run("--disc", "mesh", files[0], "walkv.bin", "walkvd.h", "walkv", *args, "--view", "walk.view", "--fixed")
	data = b"".join(b"".join(n.to_bytes(2, "big") for n in pair) for faces_of in lists for pair in faces_of)
	if r.returncode or data not in open(os.path.join(tmp, "walkv.bin"), "rb").read():
		fails.append(f"--disc of the walker from its side: exit {r.returncode}, or its lists aren't the C file's")


def _box_checks(run, tmp, fails):
	frames._put(tmp, "box.obj", BOX)
	frames._put(tmp, "box.mtl", "".join(f"newmtl m{i}\nKd {(20 + i) / 31} {(10 + i) / 31} {(5 + i) / 31}\n" for i in range(6)))
	# Which faces show: from the front one; from its quarter two; all round, the four sides; from above too, the top
	for name, lines, want in (("front", "distance 100\nheight 0\nturn 0\n", {0}), ("corner", "distance 100\nheight 0\nturn 45\n", {0, 2}),
			("round", "distance 100\nheight 0\nturn 0 360\n", {0, 1, 2, 3}), ("above", "distance 100\nheight 60\nturn 30\n", {0, 2, 4}),
			("quarter", "distance 100\nheight 0 60\nturn 0 45\n", {0, 2, 4})):
		frames._put(tmp, "box.view", lines + "target 0 0 0\n")
		r = run("mesh", "box.obj", "box.c", "box.h", "box", "--view", "box.view", "--fixed")
		got = {f for f, _ in lists_of(frames._text(tmp, "box.c"), "box")[0]} if r.returncode == 0 else r.stderr.strip()
		if got != want:
			fails.append(f"a box from its {name}: faces {got}, {want} expected")
	# One light, down and away from the camera: a face takes its colour by the cosine, to a level
	light, color = (0.6, -0.8, 0.0), (31, 20, 10)
	frames._put(tmp, "box.view", "distance 100\nheight 60\nturn 30\ntarget 0 0 0\nlight 0.6 -0.8 0 31 20 10\n")
	r = run("mesh", "box.obj", "box.c", "box.h", "box", "--view", "box.view", "--fixed")
	for f, word in lists_of(frames._text(tmp, "box.c"), "box")[0] if r.returncode == 0 else [(0, 0)]:
		cosine = max(0.0, -dot(BOX_NORMALS[f], light))
		for k in range(3):
			# A Gouraud entry of 0 to 31 is added to the face's colour less 16 (VDP1 User's Manual ST-013-R3, Table 5.3)
			want = min(31, max(0, (20, 10, 5)[k] + f + math.floor(color[k] * cosine) - 16))
			if abs((word >> (5 * k) & 31) - want) > 1:
				fails.append(f"a lit box's face {f}: 0x{word:04X}, channel {k} {want} expected")


def _refused_checks(run, tmp, fails):
	frames._put(tmp, "good.view", VIEW)
	for name, (text, line) in VIEWS_REFUSED.items():
		frames._put(tmp, "bad.view", text)
		r = run("mesh", "box.obj", "bad.c", "bad.h", "bad", "--view", "bad.view", "--fixed")
		says = "bad.view: " if line is None else f"bad.view:{line}: "
		if r.returncode != 1 or says not in r.stderr:
			fails.append(f"a view with {name}: exit {r.returncode}, {r.stderr.strip()!r}, 1 and {says!r} expected")
	# A camera inside the model has a corner behind it, which no list can draw
	frames._put(tmp, "bad.view", "distance 5\nheight 0\nturn 0\n")
	r = run("mesh", "box.obj", "bad.c", "bad.h", "bad", "--view", "bad.view", "--fixed")
	if r.returncode != 1 or "bad.view" not in r.stderr:
		fails.append(f"a camera inside the model: exit {r.returncode}, {r.stderr.strip()!r}, 1 and the view's file expected")
	r = run("mesh", "box.obj", "bad.c", "bad.h", "bad", "--view", "none.view", "--fixed")
	if r.returncode != 1 or "none.view" not in r.stderr:
		fails.append(f"a view that isn't there: exit {r.returncode}, {r.stderr.strip()!r}")
	for args, says in ((("--fixed",), "--fixed"), (("--view",), "--view"), (("--view", "good.view", "--view", "good.view"), "--view"),
			(("--view", "good.view", "--fixed", "--fixed"), "--fixed"), (("--view", "good.view", "--fixed", "--level-faces", "4"), "--fixed")):
		r = run("mesh", "box.obj", "bad.c", "bad.h", "bad", *args)
		if r.returncode != 2 or f"'{says}'" not in r.stderr:
			fails.append(f"mesh {' '.join(args)}: exit {r.returncode}, {r.stderr.strip()!r}, 2 and {says} expected")


def check(run, tmp):
	"""satasset_mesh.py's hook: run(*args) runs satasset in tmp; returns the failures, empty when all pass."""
	fails = []
	_walker_checks(run, tmp, fails)
	_box_checks(run, tmp, fails)
	_refused_checks(run, tmp, fails)
	return fails


def main():
	satasset = os.path.abspath(sys.argv[1])
	with tempfile.TemporaryDirectory(prefix="satasset-view-") as tmp:
		fails = check(lambda *args: subprocess.run([satasset, *args], cwd=tmp, capture_output=True, text=True), tmp)
	print("\n".join(f"FAIL {f}" for f in fails) or "satasset_mesh_view: all checks pass")
	return bool(fails)


if __name__ == "__main__":
	sys.exit(main())
