"""
    Name:         satasset_mesh_optimize.py
    Description:  The test of satasset's --optimize (#699), which satasset_mesh.py runs on OBJ models and satasset_gltf.py
                  on glTF ones: triangles paired into quads, flat quads of one plane merged, and the faces' order. It
                  reads the faces satasset wrote and checks what they draw against the model's own faces: every place of
                  every face covered once, by a face of its material, in its plane and, textured, showing the dot of the
                  picture the model puts there within the limit; and that nothing that could still pair or merge is left.
    Version:      0.1.0
    Created:      24-12-2026
    Modified:     24-12-2026
    Author:       Sebastian Toyos

    What may pair and merge is written here again from the rules and limits mesh_opt.c's header states, and where a dot of
    a character goes from ST-013-R3 7.6 (p. 124), never from satasset's code. The control takes a face out of what
    satasset wrote, or moves one corner, and must see it.
"""

import base64
import json
import math
import os
import random
import re
import struct

import satasset_mesh
import satasset_mesh_texture

BEND = TURN = 1 / 64
STRAIGHT = 1 / 4096
MERGED = 16
WARP = 0.5
FIX16 = 65536
# The places looked at in each of the model's faces.
PLACES = 12
VECTOR = re.compile(r"\{ (-?\d+), (-?\d+), (-?\d+) \}")


def sub(a, b):
	return tuple(x - y for x, y in zip(a, b))


def cross(a, b):
	return (a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0])


def dot(a, b):
	return sum(x * y for x, y in zip(a, b))


def unit(a):
	n = math.sqrt(dot(a, a))
	return tuple(x / n for x in a) if n else a


def normal_of(corners):
	total = (0.0, 0.0, 0.0)
	for i in range(1, len(corners) - 1):
		total = tuple(x + y for x, y in zip(total, cross(sub(corners[i], corners[0]), sub(corners[i + 1], corners[0]))))
	return unit(total)


def sine(a, b):
	c = cross(unit(a), unit(b))
	return math.sqrt(dot(c, c)) if dot(a, b) > 0 else 2.0


def convex(corners):
	n = normal_of(corners)
	return all(dot(cross(unit(sub(b, a)), unit(sub(c, b))), n) >= TURN * (1 + 1e-6)
		for a, b, c in ((corners[i - 1], corners[i], corners[(i + 1) % len(corners)]) for i in range(len(corners))))


class Face:
	"""A face of the model or of what satasset wrote: its corners' positions, material and, textured, each corner's place in
	the picture in dots."""

	def __init__(self, corners, material, dots=None):
		self.corners = [tuple(float(v) for v in c) for c in corners]
		self.material = material
		self.dots = dots


def read_faces(c_text, symbol, colors, picture):
	"""The faces satasset wrote. colors: the RGB word of each untextured material; picture: (its name, its rows), whose
	characters are the textured faces', or None."""
	def block(name):
		found = re.search(r"%s_%s\[[^\n]*= \{\n(.*?)\n\};" % (symbol, name), c_text, re.S)
		return found.group(1) if found else ""
	points = [tuple(int(v) / FIX16 for v in p) for p in VECTOR.findall(block("points"))]
	polygons = [tuple(int(v) for v in p) for p in re.findall(r"\.indices = \{ \.p = \{ (\d+), (\d+), (\d+), (\d+) \}", block("polygons"))]
	attributes = re.findall(r"\.control = \{ \.raw = 0x(\w+) \}, \.draw_mode = \{ \.raw = 0x\w+ \}, \.palette_data = \{ \.raw = 0x(\w+) \}, "
		r"\.texture_slot = (\d+)", block("attributes"))
	textures = [(int(a, 16), int(b, 16)) for a, b in re.findall(r"\.vram_index = 0x(\w+), \.size = 0x(\w+)", block("textures"))]
	words = [int(w, 16) for w in re.findall(r"0x([0-9A-F]{4})", block("characters"))]
	faces = []
	for polygon, (ctrl, colr, slot) in zip(polygons, attributes, strict=True):
		corners = [points[p] for p in polygon]
		count = 3 if polygon[2] == polygon[3] else 4
		if int(ctrl, 16) & 15 == 4:
			faces.append(Face(corners[:count], colors[int(colr, 16)]))
			continue
		index, size = textures[int(slot)]
		w, h = (size >> 8) * 8, size & 0xFF
		character = words[index * 4:index * 4 + w * h]
		# Where the character is in the picture: every dot of the pictures here is another.
		name, rows = picture
		at = {satasset_mesh_texture.rgb1555(*p): (x, y) for y, row in enumerate(rows) for x, p in enumerate(row)}
		x0, y0 = at[character[0]]
		if any(at[character[y * w + x]] != (x0 + x, y0 + y) for y in range(h) for x in range(w)):
			raise ValueError(f"character {slot} is no rectangle of the picture")
		flip = int(ctrl, 16) >> 4 & 3
		left, right = (x0 + w, x0) if flip & 1 else (x0, x0 + w)
		top, bottom = (y0 + h, y0) if flip & 2 else (y0, y0 + h)
		faces.append(Face(corners, name, [(left, top), (right, top), (right, bottom), (left, bottom)]))
	return faces, polygons


def inside(face, place):
	"""Whether a place of the face's plane is in it."""
	n = normal_of(face.corners)
	if abs(dot(sub(place, face.corners[0]), n)) > 0.02:
		return False
	return all(dot(cross(sub(face.corners[(i + 1) % len(face.corners)], c), sub(place, c)), n) >= -1e-4
		for i, c in enumerate(face.corners))


def bilinear(corners, s, t):
	a, b, c, d = corners
	return tuple(a[k] * (1 - s) * (1 - t) + b[k] * s * (1 - t) + c[k] * s * t + d[k] * (1 - s) * t for k in range(len(a)))


def dot_at(face, place):
	"""The dot of the picture a sprite's face shows at a place: its (s, t) by Newton's steps, from the middle."""
	s = t = 0.5
	for _ in range(30):
		p = bilinear(face.corners, s, t)
		a, b, c, d = face.corners
		ds = tuple((b[k] - a[k]) * (1 - t) + (c[k] - d[k]) * t for k in range(3))
		dt = tuple((d[k] - a[k]) * (1 - s) + (c[k] - b[k]) * s for k in range(3))
		e = sub(place, p)
		ss, st, tt = dot(ds, ds), dot(ds, dt), dot(dt, dt)
		es, et = dot(e, ds), dot(e, dt)
		det = ss * tt - st * st
		s += (es * tt - et * st) / det
		t += (et * ss - es * st) / det
	return bilinear(face.dots, s, t)


def model_dot(triangle, place):
	"""The dot the model puts at a place of a triangle: its three corners' mapping, linear."""
	a, b, c = triangle.corners
	u, v, e = sub(b, a), sub(c, a), sub(place, a)
	uu, uv, vv = dot(u, u), dot(u, v), dot(v, v)
	det = uu * vv - uv * uv
	s = (dot(e, u) * vv - dot(e, v) * uv) / det
	t = (dot(e, v) * uu - dot(e, u) * uv) / det
	return tuple(triangle.dots[0][k] + s * (triangle.dots[1][k] - triangle.dots[0][k])
		+ t * (triangle.dots[2][k] - triangle.dots[0][k]) for k in range(2))


def drawn_wrong(model, faces, warp):
	"""What the faces draw that the model doesn't: at places inside each of its faces, exactly one face of the material."""
	rng = random.Random(699)
	wrong = []
	for f, face in enumerate(model):
		for _ in range(PLACES):
			parts = [rng.uniform(0.05, 1) for _ in face.corners]
			place = tuple(sum(p * c[k] for p, c in zip(parts, face.corners)) / sum(parts) for k in range(3))
			on = [g for g in faces if inside(g, place) and sine(normal_of(g.corners), normal_of(face.corners)) < 0.05]
			if len(on) != 1 or on[0].material != face.material:
				wrong.append(f"the model's face {f} is drawn by {len(on)} faces at {place}")
				break
			if face.dots and len(face.corners) == 3:
				want, got = model_dot(face, place), dot_at(on[0], place)
				if max(abs(x - y) for x, y in zip(want, got)) > warp + 0.01:
					wrong.append(f"the model's face {f} shows the dot {got} at {place}, not {want}")
					break
	return wrong


def _joined(a, i, b, j):
	"""The outline of two faces across a's edge i and b's edge j, less the corners on a straight line at the edge's ends."""
	n, m = len(a), len(b)
	outline = [a[(i + 1 + k) % n] for k in range(n)] + [b[(j + k) % m] for k in range(2, m)]
	for end in (a[(i + 1) % n], a[i]):
		k = outline.index(end)
		before, after = outline[k - 1], outline[(k + 1) % len(outline)]
		line = sub(after, before)
		off = cross(sub(end, before), line)
		if len(outline) > 3 and math.sqrt(dot(off, off)) <= STRAIGHT * dot(line, line) * (1 - 1e-6):
			outline.remove(end)
	return outline


def left_over(faces, merges):
	"""The faces that could go together: triangles in a pair and, with merges, flat faces of the same normal, unless they
	would be more than the limit, counted as the squares of 1 the floors here are of."""
	left = []
	for f, a in enumerate(faces):
		for g, b in enumerate(faces):
			if f >= g or a.material != b.material or a.dots or b.dots:
				continue
			for i in range(len(a.corners)):
				for j in range(len(b.corners)):
					if a.corners[i] != b.corners[(j + 1) % len(b.corners)] or a.corners[(i + 1) % len(a.corners)] != b.corners[j]:
						continue
					if sine(normal_of(a.corners), normal_of(b.corners)) > BEND / 4:
						continue
					triangles = len(a.corners) == 3 and len(b.corners) == 3
					outline = _joined(a.corners, i, b.corners, j)
					if triangles:
						outline = [a.corners[(i + 1 + k) % 3] for k in range(3)] + [b.corners[(j + 2) % 3]]
					fits = triangles or (merges and _area(a) + _area(b) < MERGED + 0.999)
					if fits and len(outline) <= 4 and convex(outline):
						left.append((f, g))
	return left


def order_wrong(model, polygons, faces):
	"""The materials in the order the model has them first, and each point numbered when a face first uses it."""
	wrong = []
	if list(dict.fromkeys(f.material for f in model)) != list(dict.fromkeys(f.material for f in faces)):
		wrong.append("the materials aren't in the model's order")
	seen = []
	for polygon in polygons:
		seen += [p for k, p in enumerate(polygon) if p not in seen and p not in polygon[:k]]
	if seen != sorted(seen):
		wrong.append("the points aren't numbered in the order the faces use them")
	return wrong


def _rgb(color):
	return satasset_mesh._color(*color)


def _obj(points, faces, normals=None):
	"""An OBJ of quads and triangles given as (material, its corners' numbers from 0, their texture coordinates or None)."""
	lines = ["mtllib m.mtl"] + ["v %.9g %.9g %.9g" % p for p in points]
	lines += ["vn %g %g %g" % n for n in normals or ()]
	vt = 0
	for material, corners, coords in faces:
		lines += ["vt %.9g %.9g" % c for c in coords or ()]
		lines.append("usemtl " + material)
		parts = []
		for k, c in enumerate(corners):
			text = str(c + 1)
			if coords:
				text += "/%d" % (vt + k + 1)
			if normals:
				text += ("/" if coords else "//") + str(c + 1)
			parts.append(text)
		vt += len(coords or ())
		lines.append("f " + " ".join(parts))
	return "\n".join(lines) + "\n"


COLORS = {"red": (1.0, 0.0, 0.0), "green": (0.0, 1.0, 0.0), "blue": (0.0, 0.0, 1.0)}
WIDTH, HEIGHT = 32, 16


def _picture():
	"""32x16 dots, each of its own colour, so a character says where in it it was cut from."""
	return [[((x & 31) * 8, (y & 31) * 8, 128, 255) for x in range(WIDTH)] for y in range(HEIGHT)]


def _grid(w, h, z=0.0):
	"""A floor of w by h squares: its points and its squares' corners, a row at a time."""
	points = [(float(x), float(y), z) for y in range(h + 1) for x in range(w + 1)]
	at = lambda x, y: y * (w + 1) + x
	return points, [(at(x, y), at(x + 1, y), at(x + 1, y + 1), at(x, y + 1)) for y in range(h) for x in range(w)]


def _model_faces(points, faces):
	return [Face([points[c] for c in corners], material if coords is None else "brick",
		None if coords is None else [(u * WIDTH, (1 - v) * HEIGHT) for u, v in coords]) for material, corners, coords in faces]


class Cases:
	def __init__(self, run, tmp):
		self.run, self.tmp, self.fails = run, tmp, []
		self.picture = _picture()
		mtl = "".join("newmtl %s\nKd %g %g %g\n" % (n, *c) for n, c in COLORS.items()) + "newmtl brick\nmap_Kd brick.png\n"
		satasset_mesh._put_extra(tmp, {"m.mtl": mtl, "brick.png": self.picture})

	def convert(self, name, source, options, code=0):
		r = self.run("mesh", source, name + ".c", name + ".h", name, *options)
		if r.returncode != code:
			self.fails.append(f"{name} (mesh optimize) {options}: exit {r.returncode}, want {code}: {r.stderr.strip()}")
			return None
		return r

	def check(self, name, source, points, faces, counts, options=(), warp=WARP):
		"""Converts source and checks what comes out against the model's faces: counts is (faces, pairs, merged away)."""
		r = self.convert(name, source, options)
		if r is None:
			return None
		model = _model_faces(points, faces)
		got, polygons = read_faces(satasset_mesh._get(os.path.join(self.tmp, name + ".c")), name,
			{_rgb(c): n for n, c in COLORS.items()}, ("brick", self.picture))
		wrong = drawn_wrong(model, got, warp) + order_wrong(model, polygons, got)
		merges = "pair" not in options
		if counts[0] is not None and (len(got), counts[1], counts[2]) != counts:
			wrong.append(f"{len(got)} faces")
		said = re.search(r"(\d+) VDP1 commands from (\d+) faces: (\d+) pairs of triangles, (\d+) faces merged", r.stdout)
		if not said or [int(v) for v in said.groups()] != [len(got), len(faces), counts[1], counts[2]]:
			wrong.append(f"it says {r.stdout.strip()!r}, want {counts}")
		left = left_over(got, merges)
		if left:
			wrong.append(f"faces that could go together: {left[:3]}")
		if wrong:
			self.fails.append(f"{name} (mesh optimize) {options}: {wrong[:4]}")
		# The control: a face less, or a corner moved, is seen.
		if not drawn_wrong(model, got[1:], warp):
			self.fails.append(f"{name} (mesh optimize) {options}: the control, a face taken out, wasn't seen")
		return got

	def refuse(self, name, source, says, options=()):
		r = self.convert(name, source, options, 1)
		if r is not None and says not in r.stderr:
			self.fails.append(f"{name} (mesh optimize): refused saying {r.stderr.strip()!r}, not {says!r}")

	def obj(self, name, points, faces, normals=None):
		satasset_mesh._put(os.path.join(self.tmp, name + ".obj"), _obj(points, faces, normals))
		return name + ".obj"


def _split(quads, material, other=()):
	"""Each square in two triangles; the ones in other by the other diagonal."""
	faces = []
	for q, (a, b, c, d) in enumerate(quads):
		for t in (((a, b, d), (b, c, d)) if q in other else ((a, b, c), (a, c, d))):
			faces.append((material, t, None))
	return faces


def check(run, tmp):
	"""satasset_mesh.py's hook: run(*args) runs satasset in tmp; returns the failures, empty when all pass."""
	c = Cases(run, tmp)

	# A square of two triangles; the same with each first corner; two colours, which don't pair.
	square = [(0.0, 0.0, 0.0), (4.0, 0.0, 0.0), (4.0, 3.0, 0.0), (0.0, 3.0, 0.0)]
	for i in range(3):
		faces = [("red", ((0, 1, 2) * 2)[i:i + 3], None), ("red", (0, 2, 3), None)]
		c.check(f"osq{i}", c.obj(f"osq{i}", square, faces), square, faces, (1, 1, 0))
	faces = [("red", (0, 1, 2), None), ("green", (0, 2, 3), None)]
	c.check("otwo", c.obj("otwo", square, faces), square, faces, (2, 0, 0))
	# The planes' limit, from both sides: the fourth corner raised so that the sine is 0.9 and 1.1 of 1/64.
	for name, part, pairs in (("obend", 0.9, 1), ("obent", 1.1, 0)):
		angle = math.asin(part / 64)
		bent = square[:3] + [(0.0 + (1 - math.cos(angle)) * 2.4 * 0.6, 3.0 - (1 - math.cos(angle)) * 2.4 * 0.8, 2.4 * math.sin(angle))]
		faces = [("red", (0, 1, 2), None), ("red", (0, 2, 3), None)]
		c.check(name, c.obj(name, bent, faces), bent, faces, (2 - pairs, pairs, 0))
	# A concave outline, an arrow head, and one of a folded sheet seen from the other side.
	arrow = [(0.0, 0.0, 0.0), (4.0, 0.0, 0.0), (1.0, 1.0, 0.0), (0.0, 4.0, 0.0)]
	faces = [("red", (0, 1, 2), None), ("red", (0, 2, 3), None)]
	c.check("oarrow", c.obj("oarrow", arrow, faces), arrow, faces, (2, 0, 0))
	faces = [("red", (0, 1, 2), None), ("red", (0, 3, 2), None)]
	c.convert("ofold", c.obj("ofold", square, faces), [])
	if len(read_faces(satasset_mesh._get(os.path.join(tmp, "ofold.c")), "ofold", {_rgb(COLORS["red"]): "red"}, None)[0]) != 2:
		c.fails.append("mesh optimize: two faces with opposite fronts went together")

	# A floor of squares in triangles, the diagonals mixed: every square back, and then the squares merged, 16 at most.
	points, quads = _grid(4, 4)
	faces = _split(quads, "red", {1, 4, 6, 11, 15})
	c.check("ofloor", c.obj("ofloor", points, faces), points, faces, (1, 16, 15))
	c.check("opair", "ofloor.obj", points, faces, (16, 16, 0), ["--optimize", "pair"])
	points, quads = _grid(6, 6)
	faces = [("red", q, None) for q in quads]
	got = c.check("olimit", c.obj("olimit", points, faces), points, faces, (None, 0, 36 - _faces_of(c, "olimit")))
	if got is not None and max(_area(f) for f in got) > MERGED + 0.001:
		c.fails.append("mesh optimize: a merge of more than 16 squares")
	# Floors with holes, squares pushed out of shape, steps, two colours, and quads among the triangles, in any order.
	for seed in range(6):
		_any_floor(c, seed)
	# Colours in the floor stay where they are; an L is two faces at least, a cross three.
	points, quads = _grid(4, 2)
	faces = [("red" if q % 4 < 2 else "green", corners, None) for q, corners in enumerate(quads)]
	c.check("ocolors", c.obj("ocolors", points, faces), points, faces, (2, 0, 6))
	points, quads = _grid(2, 2)
	faces = [("red", q, None) for q in quads[:3]]
	c.check("oell", c.obj("oell", points, faces), points, faces, (2, 0, 1))
	# --optimize-material: red merged, green as paired.
	points, quads = _grid(4, 2)
	faces = [f for q, corners in enumerate(quads) for f in _split([corners], "red" if q % 4 < 2 else "green")]
	r = c.convert("omat", c.obj("omat", points, faces), ["--optimize-material", "green", "pair"])
	got = read_faces(satasset_mesh._get(os.path.join(tmp, "omat.c")), "omat", {_rgb(v): n for n, v in COLORS.items()}, None)[0]
	if r is None or sorted(f.material for f in got) != ["green"] * 4 + ["red"]:
		c.fails.append(f"mesh optimize: --optimize-material green pair gives {[f.material for f in got]}")
	# Normals that differ past the limit on what would be one face: the light between them would go.
	points, quads = _grid(2, 1)
	faces = [("red", q, None) for q in quads]
	flat = [(0.0, 0.0, 1.0)] * 6
	c.check("onorm", c.obj("onorm", points, faces, flat), points, faces, (1, 0, 1))
	curved = [(0.0, 0.0, 1.0) if p[0] != 1 else (0.1, 0.0, 1.0) for p in points]
	r = c.convert("ocurve", c.obj("ocurve", points, faces, curved), [])
	if r is not None and "2 VDP1 commands" not in r.stdout:
		c.fails.append(f"mesh optimize: two faces lit apart: {r.stdout.strip()!r}")

	# Textured: two triangles whose coordinates are a rectangle's, over each diagonal, and a floor of them.
	whole = [(0.0, 0.0), (1.0, 0.0), (1.0, 1.0), (0.0, 1.0)]
	for name, triangles in (("otex0", ((0, 1, 2), (0, 2, 3))), ("otex1", ((1, 2, 3), (1, 3, 0)))):
		faces = [("brick", t, [whole[k] for k in t]) for t in triangles]
		c.check(name, c.obj(name, square, faces), square, faces, (1, 1, 0))
	points, quads = _grid(3, 3)
	faces = [("brick", t, [whole[k] for k in where]) for a, b, d, e in quads
		for t, where in (((a, b, d), (0, 1, 2)), ((a, d, e), (0, 2, 3)))]
	c.check("otexf", c.obj("otexf", points, faces), points, faces, (9, 9, 0))
	# The picture's limit, from both sides: a corner out by so much that the middle moves 0.45 and 0.55 dots across the
	# 32 of the picture's width, 4 long: the displacement is a quarter of the corner's.
	for name, dots, fine in (("owarp", 0.45, True), ("owarped", 0.55, False)):
		out = dots / WIDTH * 4.0 * 4
		skew = square[:2] + [(4.0 + out, 3.0, 0.0), square[3]]
		faces = [("brick", t, [whole[k] for k in t]) for t in ((0, 1, 3), (1, 2, 3))]
		source = c.obj(name, skew, faces)
		if fine:
			c.check(name, source, skew, faces, (1, 1, 0))
		else:
			c.refuse(name, source, "%s.obj:%d: a triangle of the textured material 'brick' makes a quad that would move its picture by 0.55" % (name, 10))
			c.check(name, source, skew, faces, (1, 1, 0), ["--warp", "0.6"], 0.6)
			c.refuse(name, source, "squashes the character", ["--optimize", "none"])
	# A triangle with no other, one whose neighbour is another material's, one whose coordinates are no rectangle's.
	alone = [("brick", (0, 1, 2), [whole[k] for k in (0, 1, 2)])]
	c.refuse("oalone", c.obj("oalone", square, alone), "shares no edge with another of its material")
	c.refuse("omixed", c.obj("omixed", square, alone + [("red", (0, 2, 3), None)]), "shares no edge with another of its material")
	seam = [("brick", (0, 1, 2), [whole[k] for k in (0, 1, 2)]), ("brick", (0, 2, 3), [(0.5, 0.0), (1.0, 1.0), (0.5, 1.0)])]
	c.refuse("oseam", c.obj("oseam", square, seam), "texture coordinates are a rectangle")

	# Faces centred on the same point keep the file's order, the second drawn over the first.
	over = square + [(1.0, 1.0, 0.0), (3.0, 1.0, 0.0), (3.0, 2.0, 0.0), (1.0, 2.0, 0.0)] + [(5.0, 0.0, 0.0), (6.0, 0.0, 0.0), (6.0, 3.0, 0.0), (5.0, 3.0, 0.0)]
	faces = [("red", (0, 1, 2, 3), None), ("red", (8, 9, 10, 11), None), ("red", (4, 5, 6, 7), None)]
	c.convert("oover", c.obj("oover", over, faces), [])
	got = read_faces(satasset_mesh._get(os.path.join(tmp, "oover.c")), "oover", {_rgb(COLORS["red"]): "red"}, None)[0]
	middles = [tuple(sum(p[k] for p in (f.corners[0], f.corners[2])) for k in range(3)) for f in got]
	big = [_area(f) for f, m in zip(got, middles) if m == (4.0, 3.0, 0.0)]
	if big != [12.0, 2.0]:
		c.fails.append(f"mesh optimize: two faces with one centre came out in the order of the areas {big}")

	satasset_mesh._put(os.path.join(tmp, "ouse.obj"), "v 0 0 0\nv 1 0 0\nv 0 1 0\nf 1 2 3\n")
	for what, options, code in (("a level that isn't one", ["--optimize", "some"], 2), ("--optimize twice", ["--optimize", "pair"] * 2, 2),
			("--warp of a word", ["--warp", "x"], 2), ("--warp under 0", ["--warp", "-1"], 2),
			("--optimize-material without its level", ["--optimize-material", "red"], 2),
			("--optimize-material of a material the model hasn't", ["--optimize-material", "iron", "none"], 1)):
		c.convert("ouse", "ouse.obj", options, code)
	return c.fails


def _any_floor(c, seed):
	rng = random.Random(seed)
	points, quads = _grid(rng.randint(3, 7), rng.randint(3, 6))
	push = lambda: rng.choice((0, 0, 0, 0.2, -0.2))
	steps = [rng.choice((0.0, 0.0, 0.0, 1.0)) for _ in range(8)]
	points = [(x + push(), y + push(), 0.0) if seed % 2 else (x, y, steps[int(x)]) for x, y, _ in points]
	faces = []
	for q in quads:
		material = rng.choice(("red", "red", "red", "green"))
		if rng.random() < 0.65:
			faces += _split([q], material, {0} if rng.random() < 0.5 else ())
		elif rng.random() < 0.8:
			faces.append((material, q, None))
	if rng.random() < 0.5:
		rng.shuffle(faces)
	name = f"oany{seed}"
	source = c.obj(name, points, faces)
	r = c.run("mesh", source, name + ".c", name + ".h", name)
	# What is right about the numbers is what check() finds in the faces: here only that they add up.
	pairs, merged = [int(v) for v in re.findall(r"(\d+) (?:pairs|faces merged)", r.stdout)] or (0, 0)
	c.check(name, source, points, faces, (len(faces) - pairs - merged, pairs, merged))


def _area(face):
	total = (0.0, 0.0, 0.0)
	for i in range(1, len(face.corners) - 1):
		total = tuple(x + y for x, y in zip(total, cross(sub(face.corners[i], face.corners[0]), sub(face.corners[i + 1], face.corners[0]))))
	return math.sqrt(dot(total, total)) / 2


def _faces_of(c, name):
	r = c.run("mesh", name + ".obj", name + ".c", name + ".h", name)
	found = re.match(r".*: (\d+) VDP1", r.stdout)
	return int(found.group(1)) if found else 0


def gltf(points, triangles, coords, materials, images, view=None, short=False, colors=None):
	"""A glTF of one primitive a material: triangles are (material, three point numbers, their coordinates or None), v
	counting down from the picture's top. view: the picture's bytes go in a buffer. short: the coordinates as uint16. colors:
	the COLOR_0 of a (material, point), as (numbers, componentType, type) of each."""
	d = {"asset": {"version": "2.0"}, "scene": 0, "scenes": [{"nodes": [0]}], "nodes": [{"mesh": 0}], "meshes": [{"primitives": []}],
		"accessors": [], "bufferViews": [], "materials": materials, "textures": [{"source": 0}], "images": images}
	data = b""

	def view_of(piece):
		nonlocal data
		data += b"\0" * (-len(data) % 4)
		d["bufferViews"].append({"buffer": 0, "byteOffset": len(data), "byteLength": len(piece)})
		data += piece
		return len(d["bufferViews"]) - 1

	def accessor(piece, kind, component, count, **more):
		d["accessors"].append({"bufferView": view_of(piece), "componentType": component, "count": count, "type": kind, **more})
		return len(d["accessors"]) - 1

	for m in dict.fromkeys(t[0] for t in triangles):
		mine = [t for t in triangles if t[0] == m]
		position = [points[p] for t in mine for p in t[1]]
		attributes = {"POSITION": accessor(struct.pack("<%df" % (3 * len(position)), *(v for p in position for v in p)), "VEC3", 5126, len(position))}
		if mine[0][2]:
			uv = [v for t in mine for pair in t[2] for v in pair]
			attributes["TEXCOORD_0"] = accessor(struct.pack("<%dH" % len(uv), *(round(v * 65535) for v in uv)), "VEC2", 5123,
				len(uv) // 2, normalized=True) if short else accessor(struct.pack("<%df" % len(uv), *uv), "VEC2", 5126, len(uv) // 2)
		if colors:
			of, component, kind = colors
			values = [v for t in mine for p in t[1] for v in of[m, p]]
			pack = {5126: "f", 5123: "H", 5121: "B", 5125: "I"}[component]
			attributes["COLOR_0"] = accessor(struct.pack("<%d%s" % (len(values), pack), *values), kind, component, len(position),
				normalized=component != 5126)
		d["meshes"][0]["primitives"].append({"attributes": attributes, "material": m})
	if view is not None:
		d["images"] = [{"mimeType": "image/png", "bufferView": view_of(view)}]
	d["buffers"] = [{"byteLength": len(data), "uri": "data:application/octet-stream;base64," + base64.b64encode(data).decode("ascii")}]
	return d


def check_gltf(run, tmp):
	"""satasset_gltf.py's hook: a textured glTF is its OBJ's quads, whatever its picture and coordinates come in."""
	c = Cases(run, tmp)
	with open(os.path.join(tmp, "brick.png"), "rb") as f:
		png = f.read()
	# A box: four textured sides, a rectangle of the picture each, and a flat top of two triangles.
	points = [(x * 4.0, y * 3.0, z * 2.0) for z in (0, 1) for y in (0, 1) for x in (0, 1)]
	sides = [((4, 5, 7, 6), (0, 0, 16, 16)), ((5, 1, 3, 7), (16, 0, 16, 16)), ((1, 0, 2, 3), (0, 0, 32, 16)), ((0, 4, 6, 2), (8, 0, 8, 8))]
	triangles, faces = [], []
	for corners, (x, y, w, h) in sides:
		place = [(x / WIDTH, (y + h) / HEIGHT), ((x + w) / WIDTH, (y + h) / HEIGHT), ((x + w) / WIDTH, y / HEIGHT), (x / WIDTH, y / HEIGHT)]
		for t in ((0, 1, 2), (0, 2, 3)):
			triangles.append((0, [corners[k] for k in t], [place[k] for k in t]))
			faces.append(("brick", [corners[k] for k in t], [(place[k][0], 1 - place[k][1]) for k in t]))
	for t in ((6, 7, 3), (6, 3, 2)):
		triangles.append((1, t, None))
		faces.append(("red", t, None))
	pbr = lambda **more: {"name": "brick", "pbrMetallicRoughness": {"baseColorTexture": {"index": 0, **more}}}
	red = {"name": "red", "pbrMetallicRoughness": {"baseColorFactor": [1.0, 0.0, 0.0, 1.0]}}
	texts = set()

	def put(name, d):
		satasset_mesh._put(os.path.join(tmp, name + ".gltf"), json.dumps(d))
		return name + ".gltf"

	beside = [{"uri": "brick.png"}]
	for name, d in (("gfile", gltf(points, triangles, None, [pbr(), red], beside)),
			("gdata", gltf(points, triangles, None, [pbr(), red], [{"uri": "data:image/png;base64," + base64.b64encode(png).decode("ascii")}])),
			("gview", gltf(points, triangles, None, [pbr(), red], None, view=png)),
			("gshort", gltf(points, triangles, None, [pbr(), red], beside, short=True))):
		c.check(name, put(name, d), points, faces, (5, 5, 0))
		text = satasset_mesh._get(os.path.join(tmp, name + ".c"))
		texts.add(text.replace(name, "g").replace(name.upper(), "G"))
	if len(texts) != 1:
		c.fails.append("mesh optimize: the same glTF with its picture in a file, a data URI and a buffer isn't the same mesh")
	r = c.convert("gfile", "gfile.gltf", ["--depfile", "gfile.d"])
	if r is not None and not satasset_mesh._get(os.path.join(tmp, "gfile.d")).rstrip().endswith("brick.png"):
		c.fails.append("mesh optimize: a glTF's picture isn't in the depfile")

	# Refused: none of it pairs, a tinted picture, a texture turned by an extension, no such image, coordinates missing.
	c.refuse("gfile", "gfile.gltf", "has a baseColorTexture", ["--optimize", "none"])
	c.refuse("galone", put("galone", gltf(points, triangles[1:], None, [pbr(), red], beside)),
		"triangle 0 of the scene, of the textured material 'brick', is in no plane")
	tinted = pbr()
	tinted["pbrMetallicRoughness"]["baseColorFactor"] = [1.0, 0.5, 1.0, 1.0]
	c.refuse("gtint", put("gtint", gltf(points, triangles, None, [tinted, red], beside)), "the factor must be white")
	c.refuse("gmove", put("gmove", gltf(points, triangles, None, [pbr(extensions={"KHR_texture_transform": {"scale": [2, 2]}}), red], beside)),
		"KHR_texture_transform")
	c.refuse("gnone", put("gnone", gltf(points, triangles, None, [pbr(), red], [])), "names no image")
	c.refuse("glost", put("glost", gltf(points, triangles, None, [pbr(), red], [{"uri": "lost.png"}])), "lost.png")
	c.refuse("gcoord", put("gcoord", gltf(points, triangles, None, [pbr(texCoord=1), red], beside)), "TEXCOORD_1")

	# A node's rotation, a quarter turn about Y and one about X: the OBJ with the turned points is the same mesh.
	half = math.sqrt(0.5)
	for name, turn, at in (("gturny", [0.0, half, 0.0, half], lambda p: (p[2], p[1], -p[0])),
			("gturnx", [half, 0.0, 0.0, half], lambda p: (p[0], -p[2], p[1]))):
		d = gltf(points, triangles, None, [pbr(), red], beside)
		d["nodes"][0]["rotation"] = turn
		c.check(name, put(name, d), [at(p) for p in points], faces, (5, 5, 0))
	return c.fails
