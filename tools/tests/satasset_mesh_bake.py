"""
    Name:         satasset_mesh_bake.py
    Description:  The test of satasset's --bake (#699), which satasset_mesh.py runs: the characters drawn for the textured
                  faces that can't be cut from their picture. On models of its own, every dot of every face's character is
                  compared with the picture's dots the model has where the VDP1 puts it; and which triangles pair, still
                  and animated, how large a character is, and what the other options make of them.
    Version:      0.1.0
    Created:      29-12-2026
    Author:       Sebastian Toyos

    Where a dot of a character comes out is from ST-013-R3 7.6 (p. 124) and the rest from what mesh_bake.c's header states,
    never from its code. The picture has each dot of its own colour. The control reads each character as if its picture had
    been put on the face turned by a corner, or seen in a mirror, and must see it wrong.

    py tools/tests/satasset_mesh_bake.py <satasset>
"""

import math
import os
import re
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor

import satasset_mesh
import satasset_mesh_colors
import satasset_mesh_optimize as optimize
import satasset_mesh_sheet
import satasset_mesh_texture

FIX16 = 65536
SAMPLES = 2
THREADS = 8
CONTROLS = ({"turn": 1}, {"turn": 2}, {"mirror": True})
WIDTH, HEIGHT = optimize.WIDTH, optimize.HEIGHT
CHANNELS = (0, 5, 10)
# How far a channel of a dot may be, of 31: the corners are written as 16.16 and the samples' mean is rounded.
NEAR = 1
# Two triangles as near as this to a place are both right.
EVEN = 1e-6
VIEW = "distance 24\nheight 6\nturn 25\ntarget 5 4 0\n"
# The sheet's dots that may be otherwise, of a hundred: the VDP1's edges are a dot wider than the exact picture's.
APART_MOST = 30.0


def _nearest(triangle, place):
	"""The squared distance from a place to a triangle, and where in the picture its nearest point is."""
	a, b, c = triangle.corners
	n = optimize.normal_of(triangle.corners)
	flat = tuple(p - n[k] * optimize.dot(optimize.sub(place, a), n) for k, p in enumerate(place))
	if all(optimize.dot(optimize.cross(optimize.sub(q, p), optimize.sub(flat, p)), n) >= 0 for p, q in ((a, b), (b, c), (c, a))):
		found = [(flat, optimize.model_dot(triangle, flat))]
	else:
		found = []
		for i in range(3):
			p, q = triangle.corners[i], triangle.corners[(i + 1) % 3]
			u, v = triangle.dots[i], triangle.dots[(i + 1) % 3]
			line = optimize.sub(q, p)
			t = min(1.0, max(0.0, optimize.dot(optimize.sub(place, p), line) / optimize.dot(line, line)))
			found.append((tuple(x + t * y for x, y in zip(p, line)), tuple(x + t * (y - x) for x, y in zip(u, v))))
	return min((optimize.dot(optimize.sub(at, place), optimize.sub(at, place)), dot) for at, dot in found)


def _near(model, place):
	"""The dots of the picture at the triangles nearest to a place, more than one when they are as near."""
	least, near = math.inf, []
	for triangle, middle, reach in model:
		# No point of it is nearer than its middle less its farthest corner.
		if math.dist(place, middle) - reach <= math.sqrt(least) + EVEN:
			near.append(_nearest(triangle, place))
			least = min(least, near[-1][0])
	return [dot for d, dot in near if d <= least + EVEN]


def _dot_wants(model, picture, places):
	"""The words a dot may be: the mean of the picture's dots the model has at its places, by the first of the triangles
	that are as near and by the last."""
	out = []
	near = [_near(model, place) for place in places]
	for last in (False, True):
		seen = []
		for dots in near:
			x, y = dots[-1 if last else 0]
			pixel = picture[min(HEIGHT - 1, max(0, math.floor(y)))][min(WIDTH - 1, max(0, math.floor(x)))]
			if pixel[3] >= 128:
				seen.append(satasset_mesh_texture.rgb1555(*pixel))
		out.append(None if len(seen) * 2 < len(places) else [sum(w >> s & 31 for w in seen) / len(seen) for s in CHANNELS])
	return out


def read(c, name):
	"""What satasset wrote: each face's corners, A to D, and its character's rows."""
	text = satasset_mesh._get(os.path.join(c.tmp, name + ".c"))
	out = satasset_mesh_colors.read_output(text, satasset_mesh._get(os.path.join(c.tmp, name + ".h")), name)
	block = lambda what: re.search(r"%s_%s\[[^\n]*= \{\n(.*?)\n\};" % (name, what), text, re.S).group(1)
	points = [tuple(int(v) / FIX16 for v in p) for p in optimize.VECTOR.findall(block("points"))]
	polygons = re.findall(r"\.indices = \{ \.p = \{ (\d+), (\d+), (\d+), (\d+) \}", block("polygons"))
	return [([points[int(p)] for p in polygon], satasset_mesh_colors.read_character(out, face))
		for polygon, face in zip(polygons, out["attributes"], strict=True)]


def off(face, model, picture, turn=0, mirror=False):
	"""How far each dot of a face's character is from the model's, in its worst channel, 31 when only one of them is
	drawn, one after another; read with its picture put on turn corners on, or mirrored."""
	corners, rows = face
	corners = corners[turn:] + corners[:turn]
	if mirror:
		corners = [corners[k] for k in (1, 0, 3, 2)]
	h, w = len(rows), len(rows[0])
	middles = [tuple(sum(p) / 3 for p in zip(*t.corners)) for t in model]
	model = [(t, m, max(math.dist(m, p) for p in t.corners)) for t, m in zip(model, middles)]
	for y, row in enumerate(rows):
		for x, (_, word) in enumerate(row):
			places = [optimize.bilinear(corners, (x + (i + 0.5) / SAMPLES) / w, (y + (j + 0.5) / SAMPLES) / h)
				for j in range(SAMPLES) for i in range(SAMPLES)]
			yield min(31 if (word is None) != (want is None) else 0 if want is None
				else max(abs((word >> s & 31) - v) for s, v in zip(CHANNELS, want)) for want in _dot_wants(model, picture, places))


def _right(c, name, model, picture, mean=None):
	"""Checks every face's character, and that the control's aren't right. mean: for the modes whose colours are off by
	themselves, how far the dots may be on average, over all the faces, and the control's must pass by half as much again."""
	faces = read(c, name)
	with ThreadPoolExecutor(THREADS) as pool:
		if mean is not None:
			def average(**how):
				far = [d for part in pool.map(lambda face: list(off(face, model, picture, **how)), faces) for d in part]
				return sum(far) / len(far)
			if average() > mean:
				c.fails.append(f"{name} (mesh bake): the dots are {average():.2f} of 31 from the model's, {mean} at most expected")
			for how in CONTROLS:
				if average(**how) <= 1.5 * mean:
					c.fails.append(f"{name} (mesh bake): the control, a character put on {how}, is only {average(**how):.2f} of 31 off")
			return faces

		def wrong(face):
			far = list(off(face, model, picture))
			bad = sum(d > NEAR for d in far)
			return f"{bad} dots of {len(far)} aren't the model's, {max(far):.1f} of 31 the farthest" if bad else None
		c.fails += [f"{name} (mesh bake): face {f}: {what}" for f, what in enumerate(pool.map(wrong, faces)) if what]
		for how in CONTROLS:
			seen = list(pool.map(lambda face: any(d > NEAR for d in off(face, model, picture, **how)), faces))
			if not all(seen):
				c.fails.append(f"{name} (mesh bake): the control, a character put on {how}, was seen in {sum(seen)} faces of {len(seen)}")
	return faces


def _hill():
	"""Five by four squares that rise and fall, in triangles, on a picture that leans: no square has a rectangle of it."""
	points, quads = optimize._grid(5, 4)
	points = [(2.0 * x, 2.0 * y, 0.9 * math.sin(x * 0.9) + 0.5 * math.cos(y * 0.8)) for x, y, _ in points]
	coords = [((x + 0.35 * y) / 13.0, (0.9 * y + 0.1 * x) / 9.0) for x, y, _ in points]
	faces = [("brick", t, [coords[k] for k in t]) for q, (a, b, d, e) in enumerate(quads)
		for t in (((a, b, e), (b, d, e)) if q % 3 == 0 else ((a, b, d), (a, d, e)))]
	return points, faces


def _counts(c, name, points, faces, want, options=(), source=None):
	"""Converts and compares (VDP1 commands, pairs, characters' faces, triangles)."""
	r = c.convert(name, source or c.obj(name, points, faces), ["--bake", *options])
	if r is None:
		return False
	said = re.search(r"(\d+) VDP1 commands from \d+ faces: (\d+) pairs", r.stdout)
	drawn = re.search(r"\d+ characters drawn for (\d+) faces, (\d+) of them triangles", r.stdout)
	got = tuple(int(v) for m in (said, drawn) for v in (m.groups() if m else (0, 0)))
	if got != want:
		c.fails.append(f"{name} (mesh bake) {options}: {got} commands, pairs, faces drawn a character and triangles, not {want}")
	return True


def check(run, tmp):
	"""satasset_mesh.py's hook: run(*args) runs satasset in tmp; returns the failures, empty when all pass."""
	c = optimize.Cases(run, tmp)
	square = [(0.0, 0.0, 0.0), (4.0, 0.0, 0.0), (4.0, 3.0, 0.0), (0.0, 3.0, 0.0)]
	lean = [(0.1, 0.1), (0.7, 0.2), (0.9, 0.9), (0.2, 0.7)]
	halves = [("brick", t, [lean[k] for k in t]) for t in ((0, 1, 2), (0, 2, 3))]

	# A curved model whose pictures are no rectangles: refused as it was, and with --bake every dot is the model's.
	points, faces = _hill()
	source = c.obj("bhill", points, faces)
	c.refuse("bhill", source, "makes no quad whose texture coordinates are a rectangle")
	hill = optimize._model_faces(points, faces)
	if _counts(c, "bhill", points, faces, (20, 20, 20, 0)):
		_right(c, "bhill", hill, c.picture)
	# Each triangle alone: --optimize none, and a quad of the file whose coordinates are no rectangle's.
	if _counts(c, "bnone", points, faces[:6], (6, 0, 6, 6), ["--optimize", "none"]):
		_right(c, "bnone", hill[:6], c.picture)
	quad = [("brick", (0, 1, 2, 3), lean)]
	flat = optimize._model_faces(square, halves)
	if _counts(c, "bquad", square, quad, (1, 0, 1, 0), ["--optimize", "none"]):
		_right(c, "bquad", flat, c.picture)
	# A seam: the two triangles' coordinates differ on the edge they share.
	seam = [halves[0], ("brick", (0, 2, 3), [(0.9, 0.1), (0.5, 0.5), (0.9, 0.6)])]
	if _counts(c, "bseam", square, seam, (1, 1, 1, 0)):
		_right(c, "bseam", optimize._model_faces(square, seam), c.picture)
	# A picture with parts that aren't drawn.
	holes = [[(r, g, b, 0 if (x // 4 + y // 4) % 2 else 255) for x, (r, g, b, _) in enumerate(row)] for y, row in enumerate(c.picture)]
	satasset_mesh._put_extra(tmp, {"brick.png": holes})
	if _counts(c, "bhole", square, halves, (1, 1, 1, 0)):
		_right(c, "bhole", flat, holes)
	satasset_mesh._put_extra(tmp, {"brick.png": c.picture})

	# The fold's limit, from both sides, 20 degrees and --bake-bend's: still, and in the second frame of two.
	def folded(degrees):
		# The fourth corner turned about the diagonal, 2.4 from it.
		angle = math.radians(degrees)
		return square[:3] + [(1.44 * (1 - math.cos(angle)), 3.0 - 1.92 * (1 - math.cos(angle)), 2.4 * math.sin(angle))]
	for name, degrees, options, pairs in (("bfold", 19.9, (), 1), ("bfolds", 20.1, (), 0), ("bbend", 34.9, ("--bake-bend", "35"), 1),
			("bbends", 35.1, ("--bake-bend", "35"), 0), ("bflat", 2.0, ("--bake-bend", "0"), 0), ("bflats", 0.3, ("--bake-bend", "0"), 1)):
		want = (2 - pairs, pairs, 2 - pairs, 2 - 2 * pairs)
		bent = folded(degrees)
		if _counts(c, name, bent, halves, want, options):
			_right(c, name, optimize._model_faces(bent, halves), c.picture)
		moved = c.obj(name + "1", bent, halves)
		_counts(c, name + "a", square, halves, want, [*options, "--frame", moved])

	# What can be cut from the picture is, with --bake too, and the same bytes.
	points, quads = optimize._grid(3, 3)
	whole = [(0.0, 0.0), (1.0, 0.0), (1.0, 1.0), (0.0, 1.0)]
	cut = [("brick", t, [whole[k] for k in where]) for a, b, d, e in quads
		for t, where in (((a, b, d), (0, 1, 2)), ((a, d, e), (0, 2, 3)))]
	source = c.obj("bcut", points, cut)
	texts = []
	for options in ([], ["--bake"]):
		c.convert("bcut", source, options)
		texts.append([satasset_mesh._get(os.path.join(tmp, "bcut" + e)) for e in (".c", ".h")])
	if texts[0] != texts[1]:
		c.fails.append("mesh bake: a model whose pictures are all cut isn't the same with --bake")
	# One triangle of them gone: its pair's other half is drawn a character, and the others are still cut.
	_counts(c, "bpart", points, cut[1:], (9, 8, 1, 1), source=c.obj("bpart", points, cut[1:]))

	# A character's size: the picture's dots along each side, or the density's, the width up to a multiple of 8, and of a
	# triangle's three ways the one with the fewest dots.
	def fewest(sides):
		"""AB across and the longer of BC and CA down, turned three ways."""
		return min((math.ceil(sides[i] / 8) * 8 * math.ceil(max(sides[i - 2], sides[i - 1])) for i in range(3)))
	lone = [halves[0]]
	dots = optimize._model_faces(square, lone)[0].dots
	native = [math.dist(dots[i], dots[(i + 1) % 3]) for i in range(3)]
	for name, options, sides in (("bsize", (), native), ("bdense", ("--bake-density", "2.5"), [min(a, b * 2.5) for a, b in zip(native, (4, 3, 5))]),
			("bmuch", ("--bake-density", "1000"), native)):
		if _counts(c, name, square, lone, (1, 0, 1, 1), options):
			rows = read(c, name)[0][1]
			if len(rows) * len(rows[0]) != fewest(sides):
				c.fails.append(f"{name} (mesh bake): a character of {len(rows[0])}x{len(rows)}, not of {fewest(sides)} dots")
			_right(c, name, optimize._model_faces(square, lone), c.picture)

	# The other colour modes: the characters' colours in 255, or in tables of 15.
	points, faces = _hill()
	for mode, mean in (("256", 1.0), ("16", 1.0)):
		if _counts(c, "bmode" + mode, points, faces, (20, 20, 20, 0), ["--colors", mode]):
			_right(c, "bmode" + mode, hill, c.picture, mean)
	# Lamps, levels of detail, a fixed side and its list; and the sheet, whose converted model is the file's.
	satasset_mesh._put(os.path.join(tmp, "b.lamps"), "ambient 0.2 0.2 0.2\nlamp 5 4 6 1 0.9 0.8 12\n")
	satasset_mesh._put(os.path.join(tmp, "b.view"), VIEW)
	source = c.obj("bwith", points, faces)
	plain = c.convert("bwith", source, ["--bake", "--view", "b.view", "--sheet", "bake.png"])
	if plain is not None:
		sheet = satasset_mesh_sheet.Sheet(os.path.join(tmp, "bake.png"), 2, 1)
		first, second = sheet.picture(0, 0), sheet.picture(1, 0)
		apart = satasset_mesh_sheet._apart
		# The picture's own dots, over the ones that are a dot or two off.
		near = lambda one, other: [(a, a if max(abs(x - y) for x, y in zip(a, b)) <= 40 else b) for a, b in zip(one, other)]
		if apart(*zip(*near(first, second))) > APART_MOST:
			c.fails.append(f"mesh bake: the sheet: {apart(*zip(*near(first, second))):.1f} % of the converted model isn't the file's")
		if apart(*zip(*near(first, second[::-1]))) <= APART_MOST:
			c.fails.append("mesh bake: the sheet: the control, the model upside down, wasn't seen")
	for name, options, says in (("blamps", ["--lamps", "b.lamps"], "GOURAUD"), ("blevels", ["--level-faces", "12,6"], "LEVEL"),
			("bfixed", ["--view", "b.view", "--fixed"], "")):
		if c.convert(name, source, ["--bake", *options]) is not None and says not in satasset_mesh._get(os.path.join(tmp, name + ".h")).upper():
			c.fails.append(f"{name} (mesh bake): {options} left nothing in the header")
	# A level's faces are the model's, their characters whole: no more of them than faces.
	r = c.convert("blone", c.obj("blone", points, faces), ["--bake", "--optimize", "none", "--level-faces", "20"])
	if r is not None and "level 1: " not in r.stdout:
		c.fails.append(f"mesh bake: a level of triangles with pictures: {r.stdout.strip()!r}")

	out = [("brick", (0, 1, 2), [(0.1, 0.1), (1.5, 0.2), (0.9, 0.9)])]
	c.refuse("bout", c.obj("bout", square, out), "--bake doesn't repeat a picture", ["--bake"])
	for options in (["--bake", "--bake"], ["--bake-bend", "20"], ["--bake-density", "1"], ["--bake", "--bake-bend", "90"], ["--bake", "--bake-bend", "-1"],
			["--bake", "--bake-bend", "x"], ["--bake", "--bake-bend"], ["--bake", "--bake-density", "0"], ["--bake", "--bake-density", "1", "--bake-density", "1"]):
		c.convert("bwith", source, options, 2)
	return c.fails


def main():
	satasset = os.path.abspath(sys.argv[1])
	with tempfile.TemporaryDirectory(prefix="satasset-bake-") as tmp:
		fails = check(lambda *args: subprocess.run([satasset, *args], cwd=tmp, capture_output=True, text=True), tmp)
	print("\n".join(f"FAIL {f}" for f in fails) or "satasset_mesh_bake: all checks pass")
	return bool(fails)


if __name__ == "__main__":
	sys.exit(main())
