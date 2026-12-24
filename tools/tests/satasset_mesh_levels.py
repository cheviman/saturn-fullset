"""
    Name:         satasset_mesh_levels.py
    Description:  The test of satasset's --level-faces (#1015), which satasset_mesh.py runs: a model's levels of detail. It
                  reads the levels satasset wrote and checks each against the model: its faces are some of the model's, with
                  their material, picture and colours, on the model's points; a closed model stays closed; no face turns
                  over; how far it is from the model, worked out here again, and the size that gives; and that a count that
                  can't be reached is refused. Then a few hundred damaged models, which must neither crash nor hang it.
    Version:      0.1.0
    Created:      24-12-2026
    Author:       Sebastian Toyos

    What must hold is written here from what mesh_levels.c's header says is kept, never from how it does it. The controls
    move a corner, take a face out and change a colour of what satasset wrote, and must see each.
"""

import collections
import concurrent.futures
import math
import os
import random
import re
import time

import satasset_mesh
import satasset_mesh_light as light
import satasset_mesh_optimize as optimize
from satasset_mesh_optimize import cross, dot, normal_of, sub

SOUPS = 300
# A soup is of 100 faces at most, some hundredths of a second. One that never ends is stopped by the test's own limit.
SOUP_SECONDS = 30
THREADS = 8

Level = collections.namedtuple("Level", "faces points_count dots radius")
# corners: numbers of points; look: what the face is drawn with but its colours; colors: one a corner, or None with a picture.
Drawn = collections.namedtuple("Drawn", "corners look colors textured")


def read(text, symbol):
	"""The points of a C file and its levels, the model first."""
	points = [tuple(int(v) / 65536 for v in p) for p in re.findall(r"\{ (-?\d+), (-?\d+), (-?\d+) \},",
		re.search(symbol + r"_points\[.*?\};", text, re.S).group(0))]
	corners = [tuple(int(v) for v in p) for p in re.findall(r"\.p = \{ (\d+), (\d+), (\d+), (\d+) \}", text)]
	sorts = re.findall(r"\.sort_type = (\w+)", text)
	control = [int(c, 16) for c in re.findall(r"\.control = \{ \.raw = 0x(\w+)", text)]
	shaded, _ = light.read(text, symbol)
	faces = []
	for c, sort, ctrl, (_, pmod, base, table, slot) in zip(corners, sorts, control, shaded, strict=True):
		# A picture's CMDCOLR is its lookup table's place, and its light the Gouraud table alone.
		own = (0, 0, 0) if slot >= 0 else base
		colors = [tuple(b + e - 16 for b, e in zip(own, entry)) for entry in table or [(16, 16, 16)] * 4]
		faces.append(Drawn(c, (ctrl, sort, slot, pmod & ~4, base if slot >= 0 else None), colors, slot >= 0))
	first = re.search(r"\nconst mesh_t %s = \{(.*?)\n\};" % symbol, text, re.S).group(1)
	count = int(re.search(r"#define \w+_POINTS (\d+)", text).group(1)) if "#define" in text else len(points)
	meshes = [(0, None, count, int(re.search(r"\.radius = (\d+)", first).group(1)))]
	for body in re.findall(r"\n\t\{\n(.*?)\n\t\},", re.search(symbol + r"_level_meshes\[.*?\n\};", text, re.S).group(0), re.S):
		at = [int(v) for v in re.findall(symbol + r"_(?:polygons|polygon_normals|attributes)\[(\d+)\]", body)]
		if len(at) != 3 or len(set(at)) != 1:
			raise ValueError(f"a level's arrays start at {at}")
		value = lambda name: int(re.search(rf"\.{name} = (\d+)", body).group(1))
		meshes.append((at[0], value("polygons_count"), value("points_count"), value("radius")))
	dots = [int(d) for d in re.findall(r"\.mesh = &\w+(?:\[\d+\])?, \.dots = (\d+)", text)]
	meshes[0] = (0, meshes[1][0], *meshes[0][2:])
	if sum(m[1] for m in meshes) != len(faces) or len(dots) != len(meshes):
		raise ValueError(f"{len(faces)} faces for the levels' {[m[1] for m in meshes]}, {len(dots)} sizes")
	return points, [Level(faces[a:a + n], p, d, r / 65536) for (a, n, p, r), d in zip(meshes, dots)]


def sides(points, face):
	"""A face's corners by place, each place once running."""
	places = [points[c] for c in face.corners]
	return [p for k, p in enumerate(places) if p != places[k - 1]]


def edges(points, faces):
	return collections.Counter((p, s[(k + 1) % len(s)]) for f in faces for s in [sides(points, f)] for k, p in enumerate(s))


def segment(p, a, b):
	ab, ap = sub(b, a), sub(p, a)
	t = max(0.0, min(1.0, dot(ap, ab) / dot(ab, ab))) if dot(ab, ab) else 0.0
	return math.dist(p, tuple(x + y * t for x, y in zip(a, ab)))


def triangle(p, a, b, c):
	"""How far p is from a triangle."""
	n = cross(sub(b, a), sub(c, a))
	if dot(n, n) > 0 and all(dot(cross(sub(q, o), sub(p, o)), n) >= 0 for o, q in ((a, b), (b, c), (c, a))):
		return abs(dot(sub(p, a), n)) / math.sqrt(dot(n, n))
	return min(segment(p, a, b), segment(p, b, c), segment(p, c, a))


def nearest(points, faces, p):
	out = math.inf
	for f in faces:
		q = [points[c] for c in f.corners]
		out = min(out, triangle(p, q[0], q[1], q[2]), triangle(p, q[0], q[2], q[3]))
	return out


def wrong(points, levels, closed, own):
	"""What isn't as it must be. closed: every edge of the model has another face across. own: each face of the model is
	drawn with something no other is, so a level's says which it is."""
	bad = []
	model = levels[0].faces
	looks = collections.Counter(f.look for f in model)
	twice = edges(points, model)
	for n, level in enumerate(levels[1:], 1):
		def add(what):
			bad.append(f"level {n}: {what}")
		if not 0 < len(level.faces) < len(levels[n - 1].faces):
			add(f"{len(level.faces)} faces after {len(levels[n - 1].faces)}")
		most = max(c for f in level.faces for c in f.corners)
		if most >= level.points_count or level.points_count > levels[n - 1].points_count:
			add(f"{level.points_count} points, and a corner is point {most}")
		if collections.Counter(f.look for f in level.faces if f.textured) - looks:
			add("a face with a picture is none of the model's")
		for f in level.faces:
			places = sides(points, f)
			if len(places) < 3 or (f.textured and len(places) < 4 and own):
				add(f"a face of {len(places)} corners")
			if normal_of(places) == (0.0, 0.0, 0.0):
				add("a face with no area")
			if own and f.textured:
				front = normal_of([points[c] for c in next(m for m in model if m.look == f.look).corners])
				if dot(front, normal_of(places)) <= 0:
					add(f"a face turned to a cosine of {dot(front, normal_of(places)):.3f}")
		now = edges(points, level.faces)
		if any(c > 1 and c > twice[e] for e, c in now.items()) and max(twice.values()) == 1:
			add("two faces on one side of an edge")
		if closed and any(now[b, a] != c for (a, b), c in now.items()):
			add("a closed model has a hole")
	return bad


class Levels:
	def __init__(self, run, tmp):
		self.c = optimize.Cases(run, tmp)
		self.fails, self.tmp = self.c.fails, tmp

	def text(self, name):
		return satasset_mesh._get(os.path.join(self.tmp, name))

	def fail(self, name, what):
		self.fails.append(f"{name} (mesh levels): {what}")

	def make(self, name, source, asked, options=(), closed=False, own=False, error=1.0):
		"""Converts, and checks what every level must be. Returns the points and the levels, and how far each is."""
		counts = ",".join(str(a) for a in asked)
		r = self.c.convert(name, source, ("--level-faces", counts, *options))
		if r is None:
			return None
		points, levels = read(self.text(name + ".c"), name)
		bad = wrong(points, levels, closed, own)
		header = self.text(name + ".h")
		macros = [int(re.search(rf"#define \w+?_{m} (\d+)", header).group(1)) for m in ("POINTS", "POLYGONS", "LEVELS", "LEVELS_POLYGONS")]
		if macros != [levels[0].points_count, len(levels[0].faces), len(asked) + 1, sum(len(l.faces) for l in levels)]:
			bad.append(f"the header's counts, {macros}")
		if any(len(l.faces) > a for l, a in zip(levels[1:], asked)):
			bad.append(f"{[len(l.faces) for l in levels[1:]]} faces, asked {asked}")
		said = [(int(f), int(p), float(o), int(d)) for f, p, o, d in
			re.findall(r"level \d+: (\d+) faces, (\d+) points, (\S+) off the model, under (\d+) dots across", r.stdout)]
		if [s[:2] for s in said] != [(len(l.faces), l.points_count) for l in levels[1:]] or [s[3] for s in said] != [l.dots for l in levels[:-1]]:
			bad.append(f"it says {said}")
		# The sizes: the model's sphere is 2 r dots across at a dot a unit, and what is off by o is error dots at error / o.
		offs = [s[2] for s in said]
		dots = [l.dots for l in levels]
		for n, off in enumerate(offs):
			want = min(2 * levels[0].radius * error / off if off else math.inf, 65535)
			# satasset says six digits of it.
			if dots[n] < 65535 - n and dots[n] > len(offs) - n and abs(dots[n] - math.floor(want)) > 1 + want * 1e-5:
				bad.append(f"level {n + 1} is {off} off, so under {want:.2f} dots, not {dots[n]}")
		if dots[-1] != 0 or any(a <= b for a, b in zip(dots, dots[1:])):
			bad.append(f"sizes {dots}")
		if bad:
			self.fail(name, f"{len(bad)} wrong: {bad[:4]}")
		self.controls(name, points, levels, closed, own)
		return points, levels, offs

	def controls(self, name, points, levels, closed, own):
		"""What wrong() must see."""
		faces = levels[1].faces
		if closed and not wrong(points, [levels[0], levels[1]._replace(faces=faces[1:])], closed, own):
			self.fail(name, "the control, a face taken out of a closed model, wasn't seen")
		f = faces[0]
		moved = f._replace(corners=(f.corners[1], *f.corners[1:]))
		if own and not wrong(points, [levels[0], levels[1]._replace(faces=[moved, *faces[1:]])], closed, own):
			self.fail(name, "the control, a corner on the next one, wasn't seen")
		over = f._replace(corners=tuple(reversed(f.corners)))
		if own and not wrong(points, [levels[0], levels[1]._replace(faces=[over, *faces[1:]])], False, own):
			self.fail(name, "the control, a face turned over, wasn't seen")

	def refuse(self, name, source, says, options, code=1):
		r = self.c.convert(name, source, options, code)
		if r is not None and says not in r.stderr:
			self.fail(name, f"refused saying {r.stderr.strip()!r}, not {says!r}")


def globe(rows, columns, radius):
	points = [(0.0, radius, 0.0)]
	for i in range(1, rows):
		t = math.pi * i / rows
		points += [(radius * math.sin(t) * math.cos(a), radius * math.cos(t), -radius * math.sin(t) * math.sin(a))
			for a in (2 * math.pi * j / columns for j in range(columns))]
	points.append((0.0, -radius, 0.0))
	at = lambda i, j: 1 + (i - 1) * columns + j % columns
	faces = [(0, at(1, j), at(1, j + 1)) for j in range(columns)]
	faces += [(at(i, j), at(i + 1, j), at(i + 1, j + 1), at(i, j + 1)) for i in range(1, rows - 1) for j in range(columns)]
	faces += [(at(rows - 1, j + 1), at(rows - 1, j), len(points) - 1) for j in range(columns)]
	return points, faces


def ring(around, across, radius, thick):
	points = []
	for i in range(around):
		for j in range(across):
			a, b = 2 * math.pi * i / around, 2 * math.pi * j / across
			out = radius + thick * math.cos(b)
			points.append((out * math.cos(a), thick * math.sin(b), -out * math.sin(a)))
	at = lambda i, j: i % around * across + j % across
	return points, [(at(i, j), at(i + 1, j), at(i + 1, j + 1), at(i, j + 1)) for i in range(around) for j in range(across)]


def pictures(count):
	"""As many rectangles of the picture, all different, as the corners of a face: a character of its own for each."""
	out = []
	for h in range(1, 17):
		for y in range(0, 17 - h):
			for x in range(0, 32, 8):
				u, v = (x / 32, (x + 8) / 32), (1 - (y + h) / 16, 1 - y / 16)
				out.append([(u[0], v[0]), (u[1], v[0]), (u[1], v[1]), (u[0], v[1])])
	return out[:count]


def _shapes(c):
	"""Closed models, by their triangles and quads and by their pictures, and how far each level is from the model."""
	for name, (points, faces), asked in (("lglobe", globe(8, 14, 8.0), (60, 30, 12)), ("lring", ring(12, 8, 9.0, 3.0), (60, 40, 20)),
			("ltri", ring(9, 6, 9.0, 3.0), (80, 50, 30)), ("ltile", ring(12, 8, 9.0, 3.0), (60, 40, 20))):
		if name == "ltri":
			faces = [t for a, b, cc, d in faces for t in ((a, b, cc), (a, cc, d))]
		whole = [(0.0, 0.0), (1.0, 0.0), (1.0, 1.0), (0.0, 1.0)]
		source = c.c.obj(name, points, [("brick", f, whole) if name == "ltile" else ("red", f, None) for f in faces])
		made = c.make(name, source, asked, ("--optimize", "none"), closed=True)
		if not made:
			continue
		at, levels, offs = made
		# Every point of the model against the level's faces: all draw the same.
		used = {at[k] for f in levels[0].faces for k in f.corners}
		worst = 0.0
		for level, off in zip(levels[1:], offs):
			worst = max(worst, max(nearest(at, level.faces, p) for p in used))
			if abs(worst - off) > 1e-3:
				c.fail(name, f"a level of {len(level.faces)} faces is {worst:.5f} off, and it says {off}")

	points, faces = ring(14, 10, 9.0, 4.0)
	own = pictures(len(faces))
	source = c.c.obj("lpicture", points, [("brick", f, p) for f, p in zip(faces, own)])
	made = c.make("lpicture", source, (100, 60, 30), closed=True, own=True, options=("--level-error", "2.5"), error=2.5)
	if made:
		# Every face has a picture of its own, so a level is no nearer than its faces are.
		at, levels, offs = made
		for level, off in zip(levels[1:], offs):
			far = max(nearest(at, level.faces, at[k]) for f in levels[0].faces for k in f.corners)
			if far > off + 1e-3:
				c.fail("lpicture", f"a level is {far:.4f} off, and it says {off}")


def _flat(c):
	"""A floor goes to one face, and one of two colours to two, each its half: nothing of them is off."""
	points, quads = optimize._grid(8, 6)
	for name, paint, want in (("lfloor", lambda x: "red", 1), ("lhalves", lambda x: "red" if x < 3 else "green", 2)):
		source = c.c.obj(name, points, [(paint(q[0] % 9), q, None) for q in quads])
		made = c.make(name, source, (20, want), ("--optimize", "none"))
		if not made:
			continue
		at, levels, offs = made
		got = sorted(sorted(at[k][:2] for k in f.corners) for f in levels[2].faces)
		edge = [0.0, 8.0] if want == 1 else [0.0, 3.0, 8.0]
		if got != sorted(sorted((x, y) for x in pair for y in (0.0, 6.0)) for pair in zip(edge, edge[1:])) or any(offs):
			c.fail(name, f"the last level is {got}, {offs} off")
	# With a picture, a face stays a whole one: its corners A to D are where the model's were, seen from the floor's.
	whole = [(0.0, 0.0), (1.0, 0.0), (1.0, 1.0), (0.0, 1.0)]
	source = c.c.obj("lwall", points, [("brick", q, whole) for q in quads])
	made = c.make("lwall", source, (24, 1), own=False)
	if made:
		at, levels, _ = made
		first = lambda level: [[at[k][:2] for k in f.corners] for f in level.faces][0]
		size = lambda q: [sub(q[(k + 1) % 4], q[k]) for k in range(4)]
		sign = lambda q: [tuple((v > 0) - (v < 0) for v in s) for s in size(q)]
		if sorted(first(levels[2])) != [(0.0, 0.0), (0.0, 6.0), (8.0, 0.0), (8.0, 6.0)] or sign(first(levels[0])) != sign(first(levels[2])):
			c.fail("lwall", f"the last level is {first(levels[2])}, of {first(levels[0])}")


def _light(c):
	"""A corner that moved has the light of where it went: no level has a colour the model hasn't there."""
	satasset_mesh._put(os.path.join(c.tmp, "llight.txt"), "ambient 0.2 0.2 0.2\nlamp 9 9 -9 1 1 1 40\nlamp -9 9 5 0.9 0.4 0.2 30 torch\n")
	points, faces = globe(8, 12, 6.0)
	mixed = [("red" if points[f[0]][1] > 0 else "green", f, None) for f in faces]
	satasset_mesh._put(os.path.join(c.tmp, "lstill.txt"), "ambient 0.2 0.2 0.2\nlamp 9 9 -9 1 1 1 40\nlamp -9 2 5 0.9 0.4 0.2 30\n")
	_lit(c, "llight", points, mixed, "lstill.txt")
	# With pictures, and a lamp that changes: a level's face has the lookup table its own has in the model (wrong() asks it).
	points, faces = ring(10, 8, 9.0, 3.0)
	whole = [(0.0, 0.0), (1.0, 0.0), (1.0, 1.0), (0.0, 1.0)]
	_lit(c, "lgroup", points, [("brick", f, whole) for f in faces], "llight.txt", ("--colors", "16"))


def _lit(c, name, points, faces, lamps, options=()):
	source = c.c.obj(name, points, faces)
	made = c.make(name, source, (50, 20), ("--optimize", "none", "--lamps", lamps, *options), closed=True)
	if not made:
		return
	at, levels, _ = made
	if options and len({f.look[4] for f in levels[2].faces}) < 2:
		c.fail(name, "the last level's faces have one lookup table: the test asks nothing")

	def strange(level):
		# With no normals a corner's light is its face's, so the model has several at a point.
		has = {(at[k], color) for f in levels[0].faces for k, color in zip(f.corners, f.colors)}
		return [(at[k], color) for f in level.faces for k, color in zip(f.corners, f.colors) if (at[k], color) not in has]
	if any(strange(level) for level in levels[1:]):
		c.fail(name, f"colours the model has nowhere there: {strange(levels[1])[:3]}")
	f = levels[1].faces[0]
	if not strange(levels[1]._replace(faces=[f._replace(colors=[(k[0] ^ 1, k[1], k[2]) for k in f.colors])])):
		c.fail(name, "the control, a colour a step off, wasn't seen")


def _refused(c):
	points, faces = globe(6, 8, 5.0)
	source = c.c.obj("lsmall", points, [("red", f, None) for f in faces])
	kept = [("red", (0, 1, 2, 3), None)] + [("green", (0, 1, 2, 3), None)]
	ask = lambda counts, *more: ("--level-faces", counts, "--optimize", "none", *more)
	c.refuse("lmore", source, f"a level of {len(faces)} faces of a model that has {len(faces)}", ask(str(len(faces))))
	r = c.c.convert("lfew", source, ask("20,1"), 1)
	said = r and re.search(r"a level of 1 faces can't be reached: (\d+) is the fewest", r.stderr)
	if not said:
		c.fail("lfew", f"a count that can't be reached: {r and r.stderr.strip()!r}")
	else:
		# And that many can.
		c.make("lfewest", source, (20, int(said.group(1))), ("--optimize", "none"), closed=True)
	line = [(0.0, 0.0, 0.0), (1.0, 0.0, 0.0), (2.0, 0.0, 0.0), (3.0, 0.0, 0.0)]
	c.refuse("lline", c.c.obj("lline", line, kept), "can't be reached: 0 is the fewest", ask("1"))
	many, quads = optimize._grid(65, 64)
	c.refuse("lmany", c.c.obj("lmany", many, [("red", q, None) for q in quads]), "levels are made of 4096 at most", ask("9"))
	far = [(x * 3000.0, y * 3000.0, z) for x, y, z in many[:9 * 66]]
	c.refuse("lfar", c.c.obj("lfar", far, [("red", q, None) for q in quads[:8 * 65]]), "outside what fix16 holds", ask("9"))
	for counts in ("", "0", "9,", ",9", "9,9", "8,9", "9 8", "x", "-3", "99999999999", "1.5"):
		c.refuse("lbad", source, "is a list of counts of faces", ("--level-faces", counts), 2)
	c.refuse("lbad", source, "more levels than", ("--level-faces", ",".join(str(n) for n in range(900, 600, -1))), 2)
	for error in ("0", "-1", "x"):
		c.refuse("lbad", source, "is a number of dots, more than 0", ask("20", "--level-error", error), 2)
	c.refuse("lbad", source, "is for the levels --level-faces makes", ("--level-error", "2"), 2)
	for option in ("--level-faces", "--level-error"):
		c.refuse("lbad", source, "lacks its arguments", (option,), 2)
		c.refuse("lbad", source, "is given once", (option, "9", option, "8"), 2)


def soup(rng):
	"""A damaged model: its points on each other or on few places, its faces with no area, folded, twice, or many round one
	edge."""
	kind = rng.randrange(6)
	if kind == 0:
		points, faces = globe(rng.randrange(3, 7), rng.randrange(3, 9), 5.0)
	elif kind == 1:
		points, faces = ring(rng.randrange(3, 8), rng.randrange(3, 7), 6.0, 2.0)
	elif kind == 2:
		points, faces = optimize._grid(rng.randrange(1, 8), rng.randrange(1, 8))
	else:
		most = rng.choice((1, 2, 9))
		points = [tuple(float(rng.randrange(-most, most + 1)) for _ in range(3)) for _ in range(rng.randrange(4, 24))]
		faces = [tuple(rng.randrange(len(points)) for _ in range(rng.choice((3, 4)))) for _ in range(rng.randrange(1, 60))]
	points = [list(p) for p in points]
	for _ in range(rng.choice((0, 0, 3, 12))):
		do = rng.randrange(5)
		f = rng.randrange(len(faces))
		if do == 0:
			points[rng.randrange(len(points))] = list(rng.choice(points))
		elif do == 1:
			points[rng.randrange(len(points))][rng.randrange(3)] = rng.choice((0.0, 30000.0, -30000.0, 0.00002, 5.0))
		elif do == 2:
			faces.append(tuple(reversed(faces[f])))
		elif do == 3:
			faces.append(faces[f])
		else:
			faces[f] = tuple(rng.choice(faces[f]) for _ in faces[f])
	picture = rng.random() < 0.4
	whole = [(0.0, 0.0), (1.0, 0.0), (1.0, 1.0), (0.0, 1.0)]
	out = []
	for f in faces:
		if picture and rng.random() < 0.8:
			out.append(("brick", tuple(f) if len(f) == 4 else (*f, f[2]), whole))
		else:
			out.append((rng.choice(("red", "red", "green")), tuple(f), None))
	return [tuple(p) for p in points], out


def _soups(c):
	"""The damaged models: made or refused, soon, and twice the same."""
	def one(n):
		rng = random.Random(1015000 + n)
		points, faces = soup(rng)
		name = f"soup{n}"
		c.c.obj(name, points, faces)
		asked = sorted({rng.randrange(1, max(len(faces), 2)) for _ in range(rng.randrange(1, 4))}, reverse=True)
		options = ("--level-faces", ",".join(str(a) for a in asked), "--optimize", rng.choice(("none", "none", "merge")))
		texts = []
		for _ in range(2):
			start = time.monotonic()
			r = c.c.run("mesh", name + ".obj", name + ".c", name + ".h", name, *options)
			if time.monotonic() - start > SOUP_SECONDS:
				return 0, "too long"
			if r.returncode not in (0, 1) or (r.returncode == 1 and "satasset: " not in r.stderr):
				return 0, f"exit {r.returncode}: {r.stderr[-200:]}"
			texts.append((r.returncode, r.stdout, r.stderr, r.returncode or c.text(name + ".c")))
		if texts[0] != texts[1]:
			return 0, "twice, and not the same"
		if texts[0][0]:
			return 0, None
		bad = wrong(*read(c.text(name + ".c"), name), False, False)
		return 1, f"{bad[:3]}" if bad else None
	with concurrent.futures.ThreadPoolExecutor(THREADS) as pool:
		running = [pool.submit(one, n) for n in range(SOUPS)]
		made = 0
		for n, job in enumerate(running):
			good, bad = job.result()
			made += good
			if bad:
				c.fail(f"soup{n}", bad)
	if made < SOUPS // 4:
		c.fail("soup", f"only {made} of {SOUPS} made levels: the test asks little")


def check(run, tmp):
	"""satasset_mesh.py's hook, as satasset_mesh_optimize.check. A mesh for the disc is sdk/tests/asset_disc's."""
	c = Levels(run, tmp)
	_shapes(c)
	_flat(c)
	_light(c)
	_refused(c)
	_soups(c)
	return c.fails
