#!/usr/bin/env python3
"""
Name:         satasset_mesh_sheet.py
Description:  The test of satasset's sheet of pictures of a model (#1051), which satasset_mesh.py runs: a box's front, its place,
              size and colour as the file has it and as it is converted; the walker's columns, which must be the same robot,
              against another frame's, which must not; and the options refused.
Version:      0.2.0
Created:      27-12-2026
Modified:     27-12-2026 (0.2.0: the sheet of a model with a decision, #1049)
Author:       Sebastian Toyos

By itself:
    py tools/tests/satasset_mesh_sheet.py <satasset>
"""

import os
import re
import struct
import subprocess
import sys
import tempfile
import zlib

import satasset_mesh_frames as frames
import satasset_mesh_view as view

# mesh_sheet.c's: each dot is SCALE by SCALE, and GAP dots go between two pictures and round them.
SCALE, GAP = 2, 4
BEHIND = (58, 66, 84)
# The box's front, for a decision
FRONT_POINTS = ((-10, -10, 10), (10, -10, 10), (10, 10, 10), (-10, 10, 10))
FRONT = "distance 110\nheight 0\nturn 0\ntarget 0 0 0\n"
# How much of the robot the converted may have otherwise than the file, its edges above all, of a hundred. Another frame's
# must have more.
APART_MOST = 25.0


class Sheet:
	def __init__(self, path, columns, rows):
		data = open(path, "rb").read()
		self.wide, tall = struct.unpack(">II", data[16:24])
		at, packed = 8, b""
		while at < len(data):
			size, kind = struct.unpack(">I4s", data[at:at + 8])
			packed += data[at + 8:at + 8 + size] if kind == b"IDAT" else b""
			at += size + 12
		self.raw = zlib.decompress(packed)
		self.w = (self.wide // SCALE - GAP) // columns - GAP
		self.h = (tall // SCALE - GAP) // rows - GAP

	def picture(self, column, row):
		"""The dots of a picture, a line after another."""
		out = []
		for y in range(self.h):
			line = (GAP + row * (self.h + GAP) + y) * SCALE * (self.wide * 4 + 1) + 1
			for x in range(self.w):
				at = line + (GAP + column * (self.w + GAP) + x) * SCALE * 4
				out.append(tuple(self.raw[at:at + 3]))
		return out


def _apart(one, other):
	"""How many dots differ, of a hundred of the ones either draws."""
	drawn = [(a, b) for a, b in zip(one, other) if a != BEHIND or b != BEHIND]
	return 100.0 * sum(a != b for a, b in drawn) / max(1, len(drawn))


def _box_checks(run, tmp, fails):
	frames._put(tmp, "box.obj", view.BOX)
	frames._put(tmp, "box.mtl", "".join(f"newmtl m{i}\nKd {(20 + i) / 31} {(10 + i) / 31} {(5 + i) / 31}\n" for i in range(6)))
	frames._put(tmp, "front.view", FRONT)
	r = run("mesh", "box.obj", "box.c", "box.h", "box", "--view", "front.view", "--sheet", "box.png")
	if r.returncode:
		fails.append(f"a box's sheet: exit {r.returncode}: {r.stderr.strip()}")
		return
	sheet = Sheet(os.path.join(tmp, "box.png"), 2, 1)
	color = tuple(c * 255 // 31 for c in (20, 10, 5))
	for column, name in enumerate(("as its file has it", "converted")):
		dots = sheet.picture(column, 0)
		own = [i for i, dot in enumerate(dots) if dot == color]
		others = {dot for dot in dots} - {color, BEHIND}
		# A side of 20 units 100 away is 35.2 dots, and the VDP1 draws both its ends
		if others or not 35 ** 2 <= len(own) <= 37 ** 2 or len(own) != (max(i % sheet.w for i in own) - min(i % sheet.w for i in own) + 1) \
				* (own[-1] // sheet.w - own[0] // sheet.w + 1):
			fails.append(f"a box's front {name}: {len(own)} dots of {color} and {others}, a square of 35 to 37 expected")
	# A decision (#1049) is in both pictures: the front in another colour, and nothing of its own
	frames._put(tmp, "box.obj.decisions", "janus-model-decisions 1\n" + "".join(f"point {i + 1} {x} {y} {z}\n" for i, (x, y, z) in
		enumerate(FRONT_POINTS)) + "color 1 2 3 4 to 0 255 0\n")
	r = run("mesh", "box.obj", "box.c", "box.h", "box", "--view", "front.view", "--sheet", "box.png")
	if r.returncode or "as its file has it with its decisions" not in r.stdout:
		fails.append(f"a decided box's sheet: exit {r.returncode}: {r.stdout.strip()} {r.stderr.strip()}")
	else:
		sheet = Sheet(os.path.join(tmp, "box.png"), 2, 1)
		for column in range(2):
			seen = set(sheet.picture(column, 0)) - {BEHIND}
			if seen != {(0, 255, 0)}:
				fails.append(f"a decided box's sheet, column {column}: {seen}, the decision's green expected")
	os.remove(os.path.join(tmp, "box.obj.decisions"))
	for args, says in ((("--sheet", "a.png"), "--sheet"), (("--view", "front.view", "--sheet"), "--sheet"),
			(("--view", "front.view", "--sheet", "a.png", "--sheet", "a.png"), "--sheet")):
		r = run("mesh", "box.obj", "bad.c", "bad.h", "bad", *args)
		if r.returncode != 2 or f"'{says}'" not in r.stderr:
			fails.append(f"mesh {' '.join(args)}: exit {r.returncode}, {r.stderr.strip()!r}, 2 and {says} expected")
	r = run("mesh", "box.obj", "bad.c", "bad.h", "bad", "--view", "front.view", "--sheet", "none/a.png")
	if r.returncode != 1 or "none/a.png" not in r.stderr:
		fails.append(f"a sheet in no folder: exit {r.returncode}, {r.stderr.strip()!r}")


def _walker_checks(run, tmp, fails):
	files = [os.path.join(frames.WALKER, f"walk_{i}.dae") for i in range(frames.WALK_FRAMES)]
	args = [a for f in files[1:] for a in ("--frame", f)] + ["--view", os.path.join(frames.WALKER, "walk.view"), "--fixed"]
	r = run("mesh", files[0], "walk.c", "walk.h", "walk", *args, "--sheet", "walk.png")
	rows = re.findall(r" (\d+) \((\d+) dots of the list's", r.stdout)
	if r.returncode or len(rows) != 4:
		fails.append(f"the walker's sheet: exit {r.returncode}, frames {rows}: {r.stderr.strip()}")
		return
	sheet = Sheet(os.path.join(tmp, "walk.png"), 3, len(rows))
	for row, (frame, told) in enumerate(rows):
		read, usual, listed = (sheet.picture(column, row) for column in range(3))
		if sum(a != b for a, b in zip(usual, listed)) != int(told):
			fails.append(f"the walker's sheet, frame {frame}: the list's dots that aren't the usual way's aren't the {told} it says")
		if _apart(read, usual) > APART_MOST:
			fails.append(f"the walker's sheet, frame {frame}: {_apart(read, usual):.1f} % of the converted robot isn't the file's")
		other = sheet.picture(1, (row + 1) % len(rows))
		if _apart(read, other) <= APART_MOST:
			fails.append(f"the walker's sheet, frame {frame}: the control, another frame's, wasn't seen: {_apart(read, other):.1f} %")


def check(run, tmp):
	"""satasset_mesh.py's hook: run(*args) runs satasset in tmp; returns the failures, empty when all pass."""
	fails = []
	_box_checks(run, tmp, fails)
	_walker_checks(run, tmp, fails)
	return fails


def main():
	satasset = os.path.abspath(sys.argv[1])
	with tempfile.TemporaryDirectory(prefix="satasset-sheet-") as tmp:
		fails = check(lambda *args: subprocess.run([satasset, *args], cwd=tmp, capture_output=True, text=True), tmp)
	print("\n".join(f"FAIL {f}" for f in fails) or "satasset_mesh_sheet: all checks pass")
	return bool(fails)


if __name__ == "__main__":
	sys.exit(main())
