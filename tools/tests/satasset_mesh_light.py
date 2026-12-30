"""
    Name:         satasset_mesh_light.py
    Description:  The test of the light a model carries (#957), which satasset_mesh.py runs: a glTF's COLOR_0 and the lamps
                  of --lamps, in the Gouraud tables of its faces, entry by entry; the lookup tables of a group of lamps; the ambient
                  that --occlusion darkens; and the lookup tables of --light-tables, dot by dot against the light in floating point.
    Version:      0.4.0
    Created:      24-12-2026
    Modified:     30-12-2026 (0.4.0: --light-tables, #1245; 0.3.0: --occlusion, #1247)
    Author:       Sebastian Toyos

    The reference is the model and the lamps themselves, worked out here: what a corner's colour must be, by the VDP1's
    rule for a table's entry (ST-013-R3 5.3, p. 64), and which lamps see it, by a test of a ray and a triangle that isn't
    satasset's (Moller and Trumbore's, by its determinants).
"""

import json
import math
import os
import random
import re

import satasset_mesh
import satasset_mesh_optimize as optimize

WHITE = (1.0, 1.0, 1.0)


def words(rgb):
	"""A colour as satasset takes it to 5 bits a channel: through 8."""
	return tuple(int(math.floor(c * 255 + 0.5)) >> 3 for c in rgb)


def read(text, symbol):
	"""The faces of a C file: (its corners' places, CMDPMOD, CMDCOLR's channels, its table or None, its texture slot or -1)."""
	points = [tuple(int(v) / 65536 for v in p) for p in re.findall(r"\{ (-?\d+), (-?\d+), (-?\d+) \},",
		re.search(symbol + r"_points\[.*?\};", text, re.S).group(0))]
	polygons = re.findall(r"\.use_texture = (true|false) \}, \.indices = \{ \.p = \{ (\d+), (\d+), (\d+), (\d+) \}", text)
	attributes = re.findall(r"\.draw_mode = \{ \.raw = 0x(\w+) \}, \.palette_data = \{ \.raw = 0x(\w+) \}, \.texture_slot = (\d+), "
		r"\.shading_slot = (\d+) \}", text)
	tables = [[channels(int(e, 16)) for e in t] for t in re.findall(r"\.colors = \{ " + ", ".join([r"\{ \.raw = 0x(\w+) \}"] * 4), text)]
	faces = []
	for (textured, *corners), (pmod, colr, slot, table) in zip(polygons, attributes, strict=True):
		shaded = bool(int(pmod, 16) & 4)
		faces.append(([points[int(c)] for c in corners], int(pmod, 16), channels(int(colr, 16)),
			tables[int(table)] if shaded else None, int(slot) if textured == "true" else -1))
	return faces, tables


def channels(word):
	return (word & 31, word >> 5 & 31, word >> 10 & 31)


def wrong(faces, flat, textured, mean):
	"""What isn't as the light says: flat is the colour, 0 to 1, each place of a face with no texture has, and textured the
	light each of the others', whose picture's mean is mean. Both by place."""
	fails = []
	for n, (corners, pmod, base, table, slot) in enumerate(faces):
		for k, place in enumerate(corners):
			entry = table[k] if table else (16, 16, 16)
			if slot < 0:
				got = tuple(b + e - 16 for b, e in zip(base, entry))
				want = words(flat[place])
			else:
				got = entry
				want = tuple(max(16 + math.floor(m * (int(math.floor(c * 255 + 0.5)) / 255 - 1) + 0.5), 0) for m, c in zip(mean, textured[place]))
			if got != want:
				fails.append(f"face {n} corner {'ABCD'[k]}: {got}, want {want}")
		if table and all(e == table[0] for e in table) and slot < 0:
			fails.append(f"face {n} has a table of one colour")
	return fails


class Lights:
	def __init__(self, run, tmp):
		self.c = optimize.Cases(run, tmp)
		self.fails, self.tmp = self.c.fails, tmp
		dots = [optimize._picture()[y][x] for y in range(16) for x in range(16)]
		self.mean = [sum(d[k] >> 3 for d in dots) / len(dots) for k in range(3)]
		# And of the whole picture.
		dots = [d for row in optimize._picture() for d in row]
		self.whole = [sum(d[k] >> 3 for d in dots) / len(dots) for k in range(3)]

	def text(self, name):
		return satasset_mesh._get(os.path.join(self.tmp, name))

	def check(self, name, source, flat, textured, counts, options=()):
		"""counts: the faces and the tables."""
		if self.c.convert(name, source, options) is None:
			return
		faces, tables = read(self.text(name + ".c"), name)
		bad = wrong(faces, flat, textured, self.mean)
		if counts and (len(faces), len(tables)) != counts:
			bad.append(f"{len(faces)} faces and {len(tables)} tables, want {counts}")
		said = re.search(r"#define \w+_GOURAUDS (\d+)", self.text(name + ".h"))
		if (int(said.group(1)) if said else 0) != len(tables):
			bad.append("the header's count of tables")
		if bad:
			self.fails.append(f"{name} (mesh light) {list(options)}: {len(bad)} wrong: {bad[:3]}")
		# The control: an entry of each table one step off is seen.
		for table in tables:
			keep = table[2]
			table[2] = (keep[0], keep[1] ^ 1, keep[2])
			if not wrong(faces, flat, textured, self.mean):
				self.fails.append(f"{name} (mesh light): the control, a table's entry changed, wasn't seen")
				break
			table[2] = keep

	def put(self, name, d):
		satasset_mesh._put(os.path.join(self.tmp, name), json.dumps(d) if isinstance(d, dict) else d)
		return name


def _colored(c):
	"""COLOR_0: a floor of six squares and a wall of two with a picture, each point its own colour."""
	rng = random.Random(957)
	points = [(float(x), float(y), 0.0) for y in range(3) for x in range(4)] + [(float(x), 5.0, float(z)) for z in (0, 1) for x in range(3)]
	squares = [(x + y * 4, x + 1 + y * 4, x + 5 + y * 4, x + 4 + y * 4) for y in range(2) for x in range(3)]
	walls = [(12, 13, 16, 15), (13, 14, 17, 16)]
	place = [(0, 1), (0.5, 1), (0.5, 0), (0, 0)]
	triangles = [(1, tuple(q[i] for i in t), None) for q in squares for t in ((0, 1, 2), (0, 2, 3))]
	triangles += [(0, tuple(q[i] for i in t), [place[i] for i in t]) for q in walls for t in ((0, 1, 2), (0, 2, 3))]
	brick = {"name": "brick", "pbrMetallicRoughness": {"baseColorTexture": {"index": 0}}}
	sand = {"name": "sand", "pbrMetallicRoughness": {"baseColorFactor": [0.9, 0.7, 0.4, 1.0]}}
	image = [{"uri": "brick.png"}]
	eighths = {(m, p): tuple(rng.randrange(256) for _ in range(3)) for m in (0, 1) for p in range(len(points))}

	def model(of=None, component=5121, kind="VEC4"):
		return optimize.gltf(points, triangles, None, [brick, sand], image, colors=of and (of, component, kind))

	def seen(of):
		flat = {points[p]: tuple(b * v / 255 for b, v in zip((0.9, 0.7, 0.4), of[1, p])) for p in range(len(points))}
		return flat, {points[p]: tuple(v / 255 for v in of[0, p]) for p in range(len(points))}

	flat, textured = seen(eighths)
	texts = set()
	alpha = {k: (*v, 77) for k, v in eighths.items()}
	for name, d in (("lbyte", model(alpha)), ("lshort", model({k: tuple(v * 257 for v in c3) for k, c3 in eighths.items()}, 5123, "VEC3")),
			("lfloat", model({k: tuple(v / 255 for v in c3) for k, c3 in eighths.items()}, 5126, "VEC3"))):
		c.check(name, c.put(name + ".gltf", d), flat, textured, (8, 8))
		texts.add(c.text(name + ".c").replace(name, "g").replace(name.upper(), "G"))
	if len(texts) != 1:
		c.fails.append("mesh light: the same colours in bytes, shorts and floats aren't the same mesh")
	c.check("lsixteen", "lbyte.gltf", flat, textured, (8, 8), ("--colors", "16"))

	# White everywhere is no light, and more than white is white: the bytes are the model's without COLOR_0.
	c.c.convert("lnone", c.put("lnone.gltf", model()), ())
	for name, value in (("lwhite", 1.0), ("lover", 1.5)):
		c.c.convert(name, c.put(name + ".gltf", model({k: (value,) * 3 for k in eighths}, 5126, "VEC3")), ())
		if c.text(name + ".c").replace(name, "lnone").replace(name.upper(), "LNONE") != c.text("lnone.c"):
			c.fails.append(f"{name} (mesh light): not the bytes of the model without colours")
	if "ouraud" in c.text("lnone.c") + c.text("lnone.h") or ".draw_mode = { .raw = 0x00C4" in c.text("lnone.c"):
		c.fails.append("lnone (mesh light): a table without light")

	# One colour everywhere: the floor is one polygon of it, with no table, and the walls have one table between the two.
	half = {k: (128, 64, 255) for k in eighths}
	c.check("lhalf", c.put("lhalf.gltf", model(half, kind="VEC3")), *seen(half), (3, 1))
	# Half the floor in the light and half in the dark: two rectangles, and what lies across the step isn't merged.
	step = {(m, p): (255,) * 3 if m == 0 or points[p][1] < 2 else (40,) * 3 for m, p in eighths}
	c.check("lstep", c.put("lstep.gltf", model(step, kind="VEC3")), *seen(step), (6, 1))

	# Refused: an edge of two colours between the triangles of a picture, 256 colours, a colour that is no colour.
	d = model(eighths, kind="VEC3")
	attributes = d["meshes"][0]["primitives"][1]["attributes"]
	c.c.refuse("ltype", c.put("ltype.gltf", model({k: v[:2] for k, v in eighths.items()}, 5121, "VEC2")), "COLOR_0 is a VEC3 or VEC4")
	c.c.refuse("llong", c.put("llong.gltf", model(eighths, 5125, "VEC3")), "COLOR_0 is a VEC3 or VEC4")
	attributes["COLOR_0"] = 99
	c.c.refuse("lindex", c.put("lindex.gltf", d), "invalid COLOR_0 accessor")
	c.c.refuse("lbank", "lbyte.gltf", "carries light: the VDP1 shades RGB words alone", ("--colors-material", "brick", "256"))
	# Points of the two walls' second triangles apart in the list, so the shared edge can have two colours.
	apart = points + [points[p] for p in range(len(points))]
	split = [(m, t if i % 2 == 0 else tuple(p + len(points) for p in t), uv) for i, (m, t, uv) in enumerate(triangles)]
	other = dict(eighths) | {(m, p + len(points)): tuple(255 - v for v in eighths[m, p]) for m, p in eighths}
	c.c.refuse("ledge", c.put("ledge.gltf", optimize.gltf(apart, split, None, [brick, sand], image, colors=(other, 5121, "VEC3"))),
		"has other colours than its neighbours on the edges they share")


def _crossed(origin, to, triangle):
	"""Whether the segment passes through the triangle, by Moller and Trumbore's determinants."""
	way = optimize.sub(to, origin)
	e1, e2 = optimize.sub(triangle[1], triangle[0]), optimize.sub(triangle[2], triangle[0])
	p = optimize.cross(way, e2)
	det = optimize.dot(e1, p)
	if abs(det) < 1e-12:
		return False
	s = optimize.sub(origin, triangle[0])
	u = optimize.dot(s, p) / det
	q = optimize.cross(s, e1)
	v = optimize.dot(way, q) / det
	t = optimize.dot(e2, q) / det
	return u >= -1e-9 and v >= -1e-9 and u + v <= 1 + 1e-9 and 1e-9 < t < 1 - 1e-9


def light_at(place, corner, normal, walls, ambient, lamps):
	"""The light on corner number corner of the face whose corners are place, which looks along normal: each channel 0 to 1,
	and how many lamps a wall stops. lamps are (where, colour, reach), walls triangles."""
	p = place[corner]
	start = [a + (sum(q[k] for q in place) / len(place) - a) / 64 for k, a in enumerate(p)]
	light, dark = list(ambient), 0
	for lamp, color, reach in lamps:
		far = math.dist(lamp, p)
		cosine = optimize.dot(optimize.sub(lamp, p), normal) / far
		if far >= reach or cosine <= 0:
			continue
		if any(_crossed(start, lamp, w) for w in walls):
			dark += 1
			continue
		light = [v + c * cosine * (1 - far ** 2 / reach ** 2) ** 2 for v, c in zip(light, color)]
	return [min(v, 1.0) for v in light], dark


def _lamps(c):
	"""--lamps: a floor of squares under two lamps with a wall standing on it, from an OBJ, so a face's corners look where
	it does."""
	points = [(float(x), 0.0, float(-z)) for z in range(7) for x in range(9)]
	squares = [(x + z * 9, x + 1 + z * 9, x + 10 + z * 9, x + 9 + z * 9) for z in range(6) for x in range(8)]
	# The wall, on the line x = 3 of the floor's squares, both sides, from z = 0 to -4 and 2 high.
	at = len(points)
	points += [(3.0, 0.0, 0.0), (3.0, 0.0, -4.0), (3.0, 2.0, -4.0), (3.0, 2.0, 0.0)]
	faces = [("green", q, None) for q in squares] + [("red", (at, at + 1, at + 2, at + 3), None), ("red", (at + 1, at, at + 3, at + 2), None)]
	ambient, lamps = (0.1, 0.1, 0.2), [((1.5, 1.5, -2.0), (1.0, 0.8, 0.5), 6.0), ((6.25, 3.0, -4.5), (0.3, 0.4, 1.5), 5.0)]
	c.put("room.txt", "# two lamps\nambient 0.1 0.1 0.2\n\nlamp 1.5 1.5 -2 1 0.8 0.5 6 # by the wall\n" + "lamp 6.25 3 -4.5 .3 .4 1.5 5\n")
	source = c.c.obj("room", points, faces)
	if c.c.convert("room", source, ("--lamps", "room.txt", "--optimize", "none", "--depfile", "room.d")) is None:
		return
	got, _ = read(c.text("room.c"), "room")
	walls = [[points[p] for p in (q[0], q[i], q[i + 1])] for _, q, _ in faces for i in (1, 2)]
	bad, dark = [], 0
	for (material, q, _), (corners, _, base, table, _) in zip(faces, got, strict=True):
		place = [points[p] for p in q]
		normal = optimize.normal_of(place)
		for k, p in enumerate(corners):
			light, stopped = light_at(place, k, normal, walls, ambient, lamps)
			dark += stopped
			want = [int(math.floor(255 * a * math.floor(v * 255 + 0.5) / 255 + 0.5)) >> 3 for v, a in zip(light, optimize.COLORS[material])]
			entry = table[k] if table else (16, 16, 16)
			if [b + e - 16 for b, e in zip(base, entry)] != want:
				bad.append((p, material, want, base, entry))
	# The control of the shadows: some corners must be in one, or the test asks nothing of them.
	if bad or dark < 10:
		c.fails.append(f"room (mesh light): {len(bad)} corners wrong, {dark} in a shadow: {bad[:2]}")
	if not c.text("room.d").rstrip().endswith("room.txt"):
		c.fails.append("room (mesh light): the lamps aren't in the depfile")
	# What a lamp's list may say.
	for name, text, says in (("lword", "light 1 2 3", ":1: neither ambient nor lamp"), ("lfew", "\nlamp 1 2 3 1 1 1", ":2: a lamp is"),
			("lnumber", "ambient 1 x 1", ":1: not a number"), ("lnan", "ambient nan 1 1", ":1: not a number"),
			("lnegative", "ambient 0 -1 0", ":1: a colour's channel"), ("ltwice", "ambient 0 0 0\nambient 0 0 0", ":2: ambient is given once"),
			("lreach", "lamp 1 2 3 1 1 1 0", ":1: a lamp's reach"), ("lempty", "# nothing", "neither a lamp nor ambient")):
		c.put(name + ".txt", text + "\n")
		c.c.refuse(name, source, name + ".txt" + ("" if says.startswith(":") else ": ") + says, ("--lamps", name + ".txt"))
	c.c.refuse("lmissing", source, "nowhere.txt", ("--lamps", "nowhere.txt"))


GROUP_LIGHTS = 8


def group_gives(place, normal, walls, ambient, lamps, group):
	"""What a group's lamps give each corner, a channel, 0 to 1: the light there, in the 8 bits satasset keeps, less the
	part the rest of the lamps make. lamps are (where, colour, reach, group)."""
	out = []
	for k in range(4):
		every = light_at(place, k, normal, walls, ambient, [l[:3] for l in lamps])[0]
		rest = light_at(place, k, normal, walls, ambient, [l[:3] for l in lamps if l[3] != group])[0]
		out.append([math.floor(a * 255 + 0.5) / 255 * (1 - b / a) if a > 0 else 0.0 for a, b in zip(every, rest)])
	return out


def read_groups(text, symbol):
	"""The groups of a C file: {name: [(its place in 8 bytes, its light's channels, its 16 words)]}."""
	groups = {}
	for name, body in re.findall(r"const lamp_table_t " + symbol + r"_lamps_(\w+)\[\d+\] = \{\n(.*?)\n\};", text, re.S):
		words = [int(w, 16) for w in re.findall(r"= 0x(\w+)", body)]
		groups[name] = [(words[i], channels(words[i + 1]), words[i + 2:i + 18]) for i in range(0, len(words), 18)]
	return groups


def lamps_text(ambient, lamps, groups=True):
	line = lambda v: " ".join("%g" % n for n in v)
	return "ambient " + line(ambient) + "\n" + "".join("lamp %s %s %g %s\n" % (line(at), line(color), reach, (group or "") if groups else "")
		for at, color, reach, group in lamps)


def _groups(c):
	"""Lamps with a group (#1010): a floor of squares with a picture and a wall without one, under four lamps, one of no
	group, two of torch and one of cold, and the floor again with four squares for each."""
	whole = [(0.0, 0.0), (1.0, 0.0), (1.0, 1.0), (0.0, 1.0)]
	ambient = (0.15, 0.1, 0.1)
	lamps = [((1.0, 2.0, -1.0), (0.9, 0.8, 0.5), 7.0, None), ((3.0, 1.0, -2.5), (0.9, 0.5, 0.2), 5.0, "torch"),
		((5.0, 1.5, -1.0), (0.6, 0.4, 0.1), 4.0, "torch"), ((7.5, 1.0, -3.5), (0.1, 0.3, 0.9), 4.0, "cold")]
	c.put("groups.txt", lamps_text(ambient, lamps))
	c.put("nogroups.txt", lamps_text(ambient, lamps, False))
	counted = []
	for name, fine in (("ground", 1), ("finer", 2)):
		w, h = 8 * fine, 5 * fine
		points = [(x / fine, 0.0, -z / fine) for z in range(h + 1) for x in range(w + 1)]
		faces = [("brick", (x + z * (w + 1), x + 1 + z * (w + 1), x + 1 + (z + 1) * (w + 1), x + (z + 1) * (w + 1)), whole)
			for z in range(h) for x in range(w)]
		at = len(points)
		points += [(4.0, 0.0, -4.0), (6.0, 0.0, -4.0), (6.0, 2.0, -4.0), (4.0, 2.0, -4.0)]
		faces.append(("red", (at, at + 1, at + 2, at + 3), None))
		source = c.c.obj(name, points, faces)
		said = c.c.convert(name, source, ("--lamps", "groups.txt", "--colors", "16"))
		plain = c.c.convert(name + "p", source, ("--lamps", "nogroups.txt", "--colors", "16"))
		if said is None or plain is None:
			return
		text, before = c.text(name + ".c"), c.text(name + "p.c")
		groups = read_groups(text, name)
		head = c.text(name + ".h")
		value = lambda what: int(re.search(rf"#define {name.upper()}_{what} (\d+)", head).group(1))
		characters = lambda t: [int(v, 16) for v in re.findall(r"0x(\w+)", re.search(r"_characters\[.*?\{(.*?)\};", t, re.S).group(1))]
		words, old = characters(text), characters(before)
		bad = []
		# The groups' tables come after what there was, which stays; so do the Gouraud tables and all of a face but its table.
		if words[:len(old)] != old:
			bad.append("the characters and the pictures' tables aren't the ones without groups")
		same = lambda t: re.sub(r"\.palette_data = \{ \.raw = 0x\w+ \}", "", t.split("lamp_table_t")[0].split("_characters[")[0])
		if same(text) != same(before).replace(name + "p", name).replace(name.upper() + "P", name.upper()):
			bad.append("more than the faces' tables changed")
		base = value("LOOKUP_TABLES_OFFSET") // 2
		places = {}
		for group, tables in groups.items():
			for place, light, colors in tables:
				places[place] = (group, light)
				if words[place * 4:place * 4 + 16] != colors or colors != words[base:base + 16]:
					bad.append(f"the table at {place:04X} of {group} isn't the picture's")
			many = value(f"LAMPS_{group.upper()}_WORDS")
			if many != 16 * len(tables) or many > 16 * GROUP_LIGHTS or f"lamps '{group}': {many} words a change" not in said.stdout:
				bad.append(f"{group}: {many} words for {len(tables)} tables")
		if set(groups) != {"torch", "cold"} or value("LOOKUP_TABLES") != 1 + sum(len(t) for t in groups.values()):
			bad.append(f"the groups are {set(groups)}")
		colrs = [int(v, 16) for v in re.findall(r"\.palette_data = \{ \.raw = 0x(\w+) \}", text)]
		walls = [[points[p] for p in (q[0], q[i], q[i + 1])] for _, q, _ in faces for i in (1, 2)]
		mean, worst, kept, both, clamped = c.whole, {}, {"torch": 0, "cold": 0}, 0, 0
		for (corners, *_), colr, picture in zip(read(text, name)[0], colrs, _textured(text), strict=True):
			normal = optimize.normal_of(corners)
			gives = {g: group_gives(corners, normal, walls, ambient, lamps, g) for g in groups}
			middle = {g: [sum(k[ch] for k in v) / 4 for ch in range(3)] for g, v in gives.items()}
			word = {g: tuple(math.floor(v * 31 + 0.5) for v in m) for g, m in middle.items()}
			seen = [g for g in groups if any(word[g])]
			follows = max(seen, key=lambda g: sum(middle[g])) if seen and picture else None
			for g in seen:
				kept[g] += g != follows
			both += len(seen) == 2
			got = places.get(colr, (None, None))
			if got[0] != follows:
				bad.append(f"a face at {corners[0]} follows {got[0]}, want {follows}")
			elif follows:
				far = lambda light: sum((a - b) ** 2 for a, b in zip(light, word[follows]))
				if far(got[1]) > min(far(light) for _, light, _ in groups[follows]):
					bad.append(f"the face at {corners[0]} has the light {got[1]}, and another is nearer {word[follows]}")
				off = max(abs(k[ch] - got[1][ch] / 31) * mean[ch] for k in gives[follows] for ch in range(3))
				worst[follows] = max(worst.get(follows, 0.0), off)
				# A corner the lamps light past 1 loses less than the group's own light.
				clamped += any(light_at(corners, k, normal, walls, ambient, [l[:3] for l in lamps])[0][0] == 1.0 for k in range(4))
		for g in groups:
			line = re.search(rf"lamps '{g}': .* (\d+) faces; at level 0 a corner is ([\d.]+) of 31.*?(?:; (\d+) faces keep|$)", said.stdout, re.M)
			if not line or abs(float(line.group(2)) - worst[g]) > 0.051 or int(line.group(3) or 0) != kept[g]:
				bad.append(f"{g} says {line and line.groups()}, want {worst[g]:.2f} and {kept[g]} kept")
		# The controls of the test's own cases: faces two groups light, and corners past 1, must be there.
		if not both or not clamped or not kept["torch"]:
			bad.append(f"{both} faces of two groups, {clamped} past 1, {kept} kept: the test asks nothing")
		if bad:
			c.fails.append(f"{name} (mesh light groups): {len(bad)} wrong: {bad[:4]}")
		counted.append([value("LAMPS_TORCH_WORDS"), value("LAMPS_COLD_WORDS")])
	# Four times the faces, and no more words than a table a light.
	if counted[1] != [16 * GROUP_LIGHTS] * 2:
		c.fails.append(f"mesh light groups: {counted} words for the floor and the finer one")

	# A corner two lamps light, by hand: straight over a square so small that all of it is one corner, 0.75 of no group and 0.5
	# of the group make 1, not 1.25, so the group gives 0.25 and not 0.5: 7.75 of 31.
	tiny = [(0.0, 0.0, 0.0), (0.001, 0.0, 0.0), (0.001, 0.0, -0.001), (0.0, 0.0, -0.001)]
	source = c.c.obj("two", tiny, [("brick", (0, 1, 2, 3), whole)])
	over = lambda still: f"lamp 0 1 0 {still} {still} {still} 1e6\nlamp 0 1 0 0.5 0.25 0 1e6 g\n"
	c.put("two.txt", over(0.75))
	c.c.convert("two", source, ("--lamps", "two.txt", "--colors", "16"))
	lights = [t[1] for t in read_groups(c.text("two.c"), "two")["g"]]
	if lights != [(8, 8, 0)]:
		c.fails.append(f"two (mesh light groups): a corner of two lamps gives {lights}, want 8, 8, 0")
	c.put("past.txt", over(1.2))
	c.c.refuse("past", source, "no face follows the lamps of the group 'g'", ("--lamps", "past.txt", "--colors", "16"))
	c.c.refuse("rgb", source, "no face follows the lamps of the group 'g'", ("--lamps", "two.txt"))
	for name, last, says in (("gnumber", "9x", "a group is a C name"), ("gdash", "a-b", "a group is a C name"),
			("glong", "a" * 25, "a group is a C name"), ("gmore", "a b", "a lamp is in one group at most"),
			("gcase", "Torch\nlamp 0 1 0 1 1 1 9 torch", "two groups' names differ in capitals"),
			("gmany", "a" + "".join(f"\nlamp 0 1 0 1 1 1 9 g{n}" for n in range(16)), "more groups than a list takes")):
		c.put(name + ".txt", "lamp 0 1 0 1 1 1 9 " + last + "\n")
		c.c.refuse(name, source, says, ("--lamps", name + ".txt", "--colors", "16"))


def _textured(text):
	"""Whether each face has a picture."""
	return [t == "true" for t in re.findall(r"\.use_texture = (true|false)", text)]


def _corners(c, name, points, faces, options, lamps, normals=None):
	"""Converts faces lit by lamps, one face a face, and returns each one's corners' places and colour words."""
	c.put(name + ".txt", lamps)
	source = c.c.obj(name, points, faces, normals)
	if c.c.convert(name, source, ("--lamps", name + ".txt", "--optimize", "none", *options)) is None:
		return None
	got, _ = read(c.text(name + ".c"), name)
	return [(corners, [tuple(b + e - 16 for b, e in zip(base, table[k] if table else (16, 16, 16))) for k in range(4)])
		for corners, _, base, table, _ in got]


# The ambient and the distance of the occlusion's cases: the corners' rays reach the walls within 4 units of them, and
# nothing else of the models is within 6 of a corner it isn't beside.
OCCLUDED_AMBIENT = 0.8
OCCLUDED_DISTANCE = 6


def _occlusion(c):
	"""--occlusion (#1247): the ambient of a corner is times the part of the half sphere over it that is open, which the
	walls round it give by their shape: all of it on a floor alone and on a corner with nothing within reach, half beside
	one wall that goes past it, a quarter where two walls meet a floor."""
	lit = "ambient {0} {0} {0}\n".format(OCCLUDED_AMBIENT)
	option = ("--occlusion", str(OCCLUDED_DISTANCE))
	word = lambda open_: tuple(int(math.floor(255 * v * math.floor(OCCLUDED_AMBIENT * open_ * 255 + 0.5) / 255 + 0.5)) >> 3
		for v in optimize.COLORS["green"])
	quad = lambda *p: ("green", p, None)

	def check(name, points, faces, open_of):
		got = _corners(c, name, points, faces, option, lit)
		plain = _corners(c, name + "p", points, faces, (), lit)
		if got is None or plain is None:
			return
		bad = []
		for n, ((corners, colors), (_, before)) in enumerate(zip(got, plain, strict=True)):
			for k, place in enumerate(corners):
				open_ = open_of[n][points.index(place)]
				if colors[k] != word(open_):
					bad.append(f"face {n} at {place}: {colors[k]}, want {word(open_)} ({open_} open)")
				if before[k] != word(1):
					bad.append(f"face {n} at {place} without --occlusion: {before[k]}")
		if bad:
			c.fails.append(f"{name} (mesh occlusion): {len(bad)} wrong: {bad[:3]}")

	# An open floor of four squares: nothing is over any corner, and the bytes are those without the option.
	points = [(float(x), 0.0, float(z)) for z in (0, 4, 8) for x in (0, 4, 8)]
	faces = [quad(a, a + 3, a + 4, a + 1) for a in (0, 1, 3, 4)]
	check("oflat", points, faces, [{p: 1 for p in range(9)}] * 4)
	if c.text("oflat.c").replace("oflat", "oflatp").replace("OFLAT", "OFLATP") != c.text("oflatp.c"):
		c.fails.append("oflat (mesh occlusion): an open floor's bytes aren't those without the option")

	# A corner of two walls: a floor of two squares against one wall of two that goes past them both ways.
	points = [(0.0, 0.0, -8.0), (0.0, 0.0, 0.0), (0.0, 0.0, 8.0), (8.0, 0.0, -8.0), (8.0, 0.0, 0.0), (8.0, 0.0, 8.0),
		(0.0, 0.0, -16.0), (0.0, 0.0, 16.0), (0.0, 8.0, -16.0), (0.0, 8.0, 0.0), (0.0, 8.0, 16.0)]
	faces = [quad(0, 1, 4, 3), quad(1, 2, 5, 4), quad(6, 8, 9, 1), quad(1, 9, 10, 7)]
	floor = {0: .5, 1: .5, 2: .5, 3: 1, 4: 1, 5: 1}
	wall = {1: .5, 6: 1, 7: 1, 8: 1, 9: 1, 10: 1}
	check("otwo", points, faces, [floor, floor, wall, wall])

	# A corner of three: a floor in the corner of two walls, each wider or taller than what it meets.
	points = [(0.0, 0.0, 0.0), (0.0, 0.0, 8.0), (8.0, 0.0, 8.0), (8.0, 0.0, 0.0), (0.0, 8.0, 0.0), (0.0, 8.0, 16.0),
		(0.0, 0.0, 16.0), (16.0, 0.0, 0.0), (16.0, 16.0, 0.0), (0.0, 16.0, 0.0)]
	faces = [quad(0, 1, 2, 3), quad(0, 4, 5, 6), quad(0, 7, 8, 9)]
	check("othree", points, faces, [{0: .25, 1: .5, 2: 1, 3: .5}, {0: .25, 4: .5, 5: 1, 6: 1}, {0: .25, 7: 1, 8: 1, 9: 1}])
	# The control: the walls' corner taken for open is seen.
	got = _corners(c, "othree", points, faces, option, lit)
	if got and got[0][1][0] == word(.5):
		c.fails.append("othree (mesh occlusion): the control, half for a quarter, wasn't seen")
	# Nothing within a distance this short: the bytes without the option.
	_corners(c, "onear", points, faces, ("--occlusion", "0.001"), lit)
	_corners(c, "onearp", points, faces, (), lit)
	if c.text("onear.c").replace("onear", "onearp").replace("ONEAR", "ONEARP") != c.text("onearp.c"):
		c.fails.append("onear (mesh occlusion): a distance that reaches nothing changes the bytes")

	# A cube seen from outside, its normals out through each corner, which lean off every face they are on: nothing
	# stands round a convex body, so its bytes are those without the option.
	points = [(float(x), float(y), float(z)) for x in (0, 4) for y in (0, 4) for z in (0, 4)]
	normals = [tuple((v - 2) / 2 / math.sqrt(3) for v in p) for p in points]
	faces = [quad(*q) for q in ((0, 1, 3, 2), (4, 6, 7, 5), (0, 4, 5, 1), (2, 3, 7, 6), (0, 2, 6, 4), (1, 5, 7, 3))]
	_corners(c, "ocube", points, faces, option, lit, normals)
	_corners(c, "ocubep", points, faces, (), lit, normals)
	if c.text("ocube.c").replace("ocube", "ocubep").replace("OCUBE", "OCUBEP") != c.text("ocubep.c"):
		c.fails.append("ocube (mesh occlusion): a convex body with smooth normals is darkened")

	source = c.c.obj("orefused", points, faces)
	c.put("black.txt", "lamp 0 8 0 1 1 1 9\n")
	c.c.refuse("oblack", source, "gives none", ("--lamps", "black.txt", "--occlusion", "4"))
	for name, options, says in (("onolamps", ("--occlusion", "4"), "darkens the ambient of --lamps' list"),
			("ozero", ("--lamps", "black.txt", "--occlusion", "0"), "takes a distance"),
			("otwice", ("--lamps", "black.txt", "--occlusion", "1", "--occlusion", "2"), "is given once")):
		r = c.c.convert(name, source, options, 2)
		if r is not None and says not in r.stderr:
			c.fails.append(f"{name} (mesh occlusion): refused saying {r.stderr.strip()!r}, not {says!r}")


# The light tables' picture (#1245): 16x16 dots of 12 colours, from 2 to 31 of 31, so the table holds it as it is.
TABLE_COLORS = tuple((r, g, b) for r, g, b in ((31, 31, 31), (24, 20, 16), (16, 12, 8), (8, 8, 8), (4, 3, 2), (2, 2, 2),
	(31, 8, 4), (6, 24, 8), (8, 10, 28), (20, 20, 4), (12, 4, 20), (28, 28, 24)))
# The corner of a face its character's dots go to with no flip: the picture's upper left at A, as OBJ's v goes up.
TABLE_PLACE = [(0.0, 1.0), (1.0, 1.0), (1.0, 0.0), (0.0, 0.0)]


def _table_picture():
	return [[TABLE_COLORS[(x // 2 + y * 5 + x * y) % len(TABLE_COLORS)] for x in range(16)] for y in range(16)]


def _half_up(v):
	return int(math.floor(v + 0.5))


def _bilinear(corners, u, v):
	"""A value at (u, v) of a face whose corners have these: A (0, 0), B (1, 0), C (1, 1), D (0, 1)."""
	a, b, c, d = corners
	return a * (1 - u) * (1 - v) + b * u * (1 - v) + c * u * v + d * (1 - u) * v


def _drawn(c, name, entries_wanted):
	"""What satasset wrote for a mesh of one whole picture: each face's lookup table (16 words) and Gouraud entries."""
	text = c.text(name + ".c")
	words = [int(v, 16) for v in re.findall(r"0x(\w+)", re.search(r"_characters\[.*?\{(.*?)\};", text, re.S).group(1))]
	dots = [words[i // 4] >> (12 - 4 * (i % 4)) & 15 for i in range(256)]
	colrs = [int(v, 16) for v in re.findall(r"\.palette_data = \{ \.raw = 0x(\w+) \}", text)]
	faces, _ = read(text, name)
	out = []
	for (corners, pmod, _, table, _), colr in zip(faces, colrs, strict=True):
		out.append((corners, words[colr * 4:colr * 4 + 16], table or [(16, 16, 16)] * 4))
	return dots, out


def _errors(drawn, light_of_corner, level_table=None):
	"""Each dot drawn, against the picture's colour times the light at it, worked out in floating point: the mean and the
	largest of |drawn - wanted|, in 31sts of a channel. light_of_corner(face, k) is a corner's light, 0 to 1 a channel."""
	dots, faces = drawn
	picture = [d for row in _table_picture() for d in row]
	total, largest, many = 0.0, 0.0, 0
	for n, (_, table, entries) in enumerate(faces):
		light = [light_of_corner(n, k) for k in range(4)]
		if level_table:
			table = level_table(n, table)
		for y in range(16):
			for x in range(16):
				u, v = (x + 0.5) / 16, (y + 0.5) / 16
				word = table[dots[y * 16 + x]]
				for ch in range(3):
					got = min(max((word >> 5 * ch & 31) + _bilinear([e[ch] for e in entries], u, v) - 16, 0), 31)
					off = abs(got - picture[y * 16 + x][ch] * _bilinear([l[ch] for l in light], u, v))
					total += off
					largest = max(largest, off)
					many += 1
	return total / many, largest


def _seams(drawn, quads, value):
	"""What a dot of value in the picture differs by between two faces where they meet, at the corners they share: the mean
	and the largest, of 31. Nothing with a picture's own table, whose Gouraud entries the two faces share."""
	dots, faces = drawn
	dot = next(dots[y * 16 + x] for y, row in enumerate(_table_picture()) for x, d in enumerate(row) if d == value)
	at = {}
	for q, (_, table, entries) in zip(quads, faces, strict=True):
		for k, p in enumerate(q):
			at.setdefault(p, []).append((q, [min(max((table[dot] >> 5 * ch & 31) + entries[k][ch] - 16, 0), 31) for ch in range(3)]))
	steps = [abs(a[ch] - b[ch]) for shared in at.values() for n, (q, a) in enumerate(shared) for r, b in shared[n + 1:]
		if len(set(q) & set(r)) == 2 and _in_one_plane(q, r) for ch in range(3)]
	return sum(steps) / len(steps), max(steps)


def _in_one_plane(q, r):
	"""Faces of the tables' scene: the floor's 16 first, then each wall's 4. Those of one of them lie in one plane."""
	part = lambda f: 0 if min(f) < 25 and max(f) < 25 else 1 if max(f) < 35 else 2
	return part(q) == part(r)


def _tables(c):
	"""--light-tables (#1245): a floor of squares and two walls, all of one picture, under lamps and in their shadows."""
	picture = _table_picture()
	satasset_mesh._put_extra(c.tmp, {"l.mtl": "newmtl few\nmap_Kd few.png\n",
		"few.png": [[(r * 255 // 31, g * 255 // 31, b * 255 // 31, 255) for r, g, b in row] for row in picture]})
	points = [(float(x), 0.0, float(z)) for z in range(5) for x in range(5)]
	quads = [(x + z * 5, x + (z + 1) * 5, x + 1 + (z + 1) * 5, x + 1 + z * 5) for z in range(4) for x in range(4)]
	at = len(points)
	# A wall at x = 0 looking along +x, and one at z = 0 looking along +z, each of four squares along the floor's edge.
	points += [(0.0, float(y), float(z)) for y in (0, 2) for z in range(5)]
	quads += [(at + z, at + 5 + z, at + 5 + z + 1, at + z + 1) for z in range(4)]
	at = len(points)
	points += [(float(x), float(y), 0.0) for y in (0, 2) for x in range(5)]
	quads += [(at + x, at + x + 1, at + 5 + x + 1, at + 5 + x) for x in range(4)]
	lines = ["mtllib l.mtl"] + ["v %g %g %g" % p for p in points] + ["vt %g %g" % t for t in TABLE_PLACE] + ["usemtl few"]
	lines += ["f %d/1 %d/2 %d/3 %d/4" % tuple(i + 1 for i in q) for q in quads]
	satasset_mesh._put(os.path.join(c.tmp, "tables.obj"), "\n".join(lines) + "\n")
	ambient, lamps = (0.1, 0.08, 0.14), [((1.0, 1.0, 1.0), (1.0, 0.8, 0.5), 6.0), ((3.5, 2.5, 3.0), (0.2, 0.35, 0.9), 4.0)]
	c.put("tables.txt", lamps_text(ambient, [(*l, None) for l in lamps]))
	places = [[points[p] for p in q] for q in quads]
	walls = [[points[p] for p in (q[0], q[i], q[i + 1])] for q in quads for i in (1, 2)]
	lights = [[light_at(place, k, optimize.normal_of(place), walls, ambient, lamps)[0] for k in range(4)] for place in places]
	options = ("--lamps", "tables.txt", "--colors", "16", "--optimize", "none")
	made = {}
	for name, limit in (("today", None), ("lit", 256), ("few", 4)):
		said = c.c.convert(name, "tables.obj", options + (("--light-tables", str(limit)) if limit else ()))
		if said is None:
			return
		made[name] = (said.stdout, _drawn(c, name, None))
		header = c.text(name + ".h")
		tables = int(re.search(rf"#define {name.upper()}_LOOKUP_TABLES (\d+)", header).group(1))
		if limit:
			count = re.search(r"(\d+) lookup tables with their faces' light, for (\d+) of (\d+) faces.*?: (\d+) bytes .*?\((\d+) tables at most\)", said.stdout)
			if not count or int(count.group(1)) != tables - 1 or tables - 1 > limit or int(count.group(4)) != 32 * (tables - 1) or int(count.group(5)) != limit:
				c.fails.append(f"{name} (mesh light tables): {tables} tables, limit {limit}, it says {count and count.groups()}")
	errors = {name: _errors(drawn, lambda n, k: lights[n][k]) for name, (_, drawn) in made.items()}
	# Today's way's bytes are the same as before the option existed: satasset_mesh_light's cases above are of them. With
	# tables the light's error is lower, in the mean and at worst, and lower still with more of them.
	if not (errors["lit"][0] < errors["few"][0] < errors["today"][0] and errors["lit"][1] < errors["today"][1]):
		c.fails.append(f"mesh light tables: (mean, largest) of 31: {errors}")
	print("satasset_mesh_light: a dot's error of 31, (mean, largest): today's %.2f %.1f, --light-tables 4 %.2f %.1f, 256 %.2f %.1f" % (
		*errors["today"], *errors["few"], *errors["lit"]))
	# The price: two faces of other tables meet with a step, by the dot's distance from the mean times the lights'.
	for value in (TABLE_COLORS[0], TABLE_COLORS[5]):
		steps = {name: _seams(drawn, quads, value) for name, (_, drawn) in made.items()}
		print("satasset_mesh_light: a dot of %s between two faces of a wall or the floor, (mean, largest) step of 31: %s" % (
			value, ", ".join("%s %.2f %d" % (name, *v) for name, v in steps.items())))
		if steps["today"][1] > 1:
			c.fails.append(f"mesh light tables: today's faces meet with a step of {steps['today']}: the measure is wrong")
	# Entry by entry, by satasset's arithmetic worked out here: a face's light is its corners' mean in 31sts; its table is
	# the picture's times it, rounded; its entry is 16 + T l - L.
	dots, lit = made["lit"][1]
	_, unlit = made["today"][1]
	bad = []
	for n, ((_, table, entries), (_, plain, _)) in enumerate(zip(lit, unlit, strict=True)):
		corner = [[_half_up(v * 255) / 255 for v in lights[n][k]] for k in range(4)]
		given = [_half_up(sum(l[ch] for l in corner) / 4 * 31) for ch in range(3)]
		if given == [31, 31, 31]:
			continue
		want = [w and 0x8000 | sum((2 * (w >> 5 * ch & 31) * given[ch] + 31) // 62 << 5 * ch for ch in range(3)) for w in plain]
		if table != want:
			bad.append(f"face {n}'s table")
		for ch in range(3):
			mean = lambda t: sum(t[d] >> 5 * ch & 31 for d in dots) / len(dots)
			for k in range(4):
				entry = max(16 + _half_up(mean(plain) * corner[k][ch] - mean(table)), 0)
				if entries[k][ch] != entry:
					bad.append(f"face {n} corner {k} channel {ch}: {entries[k][ch]}, want {entry}")
	if bad:
		c.fails.append(f"mesh light tables: {len(bad)} wrong: {bad[:4]}")
	# The control: a table of one dot's colour a step off is seen.
	moved = [(p, [w ^ 1 for w in t], e) for p, t, e in lit]
	if _errors((dots, moved), lambda n, k: lights[n][k]) == errors["lit"]:
		c.fails.append("mesh light tables: the control, the tables changed, wasn't seen")

	# With a group that changes (#1010): at level 0 a face's table is the group's, darkened by it, and both ways are compared
	# with the light without the group's lamps.
	c.put("tgroup.txt", lamps_text(ambient, [(*lamps[0], "torch"), (*lamps[1], None)]))
	without = [[light_at(place, k, optimize.normal_of(place), walls, ambient, lamps[1:])[0] for k in range(4)] for place in places]
	both = {}
	for name, extra in (("gtoday", ()), ("glit", ("--light-tables", "256"))):
		if c.c.convert(name, "tables.obj", ("--lamps", "tgroup.txt", "--colors", "16", "--optimize", "none") + extra) is None:
			return
		text = c.text(name + ".c")
		colrs = [int(v, 16) for v in re.findall(r"\.palette_data = \{ \.raw = 0x(\w+) \}", text)]
		follows = {place: light for place, light, _ in read_groups(text, name)["torch"]}
		dark = lambda n, table: table if colrs[n] not in follows else [w and 0x8000 | sum(_half_up((w >> 5 * ch & 31)
			* (1 - follows[colrs[n]][ch] / 31)) << 5 * ch for ch in range(3)) for w in table]
		both[name] = _errors(_drawn(c, name, None), lambda n, k: without[n][k], dark)
	print("satasset_mesh_light: with a group's lamps off: today's %.2f %.1f, --light-tables %.2f %.1f" % (*both["gtoday"], *both["glit"]))
	if not both["glit"][0] < both["gtoday"][0]:
		c.fails.append(f"mesh light tables: with a group off (mean, largest): {both}")

	source = "tables.obj"
	for name, extra, says in (("tzero", ("--light-tables", "0"), "a whole number"), ("thalf", ("--light-tables", "1.5"), "a whole number"),
			("ttwice", ("--light-tables", "4", "--light-tables", "4"), "is given once")):
		r = c.c.convert(name, source, options + extra, 2)
		if r is not None and says not in r.stderr:
			c.fails.append(f"{name} (mesh light tables): refused saying {r.stderr.strip()!r}, not {says!r}")
	# No face of 16 colours: nothing but the message differs.
	for name, extra in (("trgb", ()), ("trgbl", ("--light-tables", "8"))):
		c.c.convert(name, source, ("--lamps", "tables.txt", "--optimize", "none") + extra)
	if c.text("trgb.c").replace("trgb", "trgbl").replace("TRGB", "TRGBL") != c.text("trgbl.c"):
		c.fails.append("mesh light tables: a model of RGB characters changes with --light-tables")


def check(run, tmp):
	"""satasset_mesh.py's hook, as satasset_mesh_optimize.check. The mesh for the disc is sdk/tests/asset_disc's."""
	c = Lights(run, tmp)
	_colored(c)
	_lamps(c)
	_groups(c)
	_occlusion(c)
	_tables(c)
	return c.fails
