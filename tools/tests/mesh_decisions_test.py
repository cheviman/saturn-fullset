"""
Name:         mesh_decisions_test.py
Description:  A model's decisions file (#1049, tools/asset/mesh_decide.h), by satasset's command line: each decision against
              the same change made by hand in the model's own file, byte for byte; what no longer fits, and files that are
              broken.
Version:      0.3.0
Created:      27-12-2026
Modified:     28-12-2026 (0.3.0: a decision that changes no face, with --optimize none, #1133)
              28-12-2026 (0.2.0: a face's rectangle of a picture, #1083)
Author:       Sebastian Toyos

    py tools/tests/mesh_decisions_test.py <satasset>
"""

import pathlib
import random
import struct
import subprocess
import sys
import tempfile
import zlib

FIRST = "janus-model-decisions 1\n"

# Three by three points and the faces between them, the last row leaning back.
POINTS = [(0, 0, 0), (10, 0, 0), (20, 0, 0), (0, 10, 0), (10, 10, 0), (20, 10, 0), (0, 20, 5), (10, 20, 5), (20, 20, 5)]
COLORS = {"red": (1, 0, 0), "blue": (0, 0, 1)}
FACES = [("red", (1, 2, 5)), ("red", (1, 5, 4)), ("red", (2, 3, 6, 5)), ("blue", (4, 5, 8)), ("blue", (4, 8, 7)), ("blue", (5, 6, 9, 8))]
NAMES = "".join(f"point {n} {x} {y} {z}\n" for n, (x, y, z) in enumerate(POINTS, 1))

failures = 0


def check(what, ok, more=""):
	global failures
	if not ok:
		failures += 1
		print(f"FAIL {what}{': ' + more if more else ''}")
	return ok


def replaced(items, **changes):
	"""The faces with some of them, by number, in place of what they were: a list for more than one, or none."""
	out = []
	for n, item in enumerate(items):
		out += changes.get(f"f{n}", [item])
	return out


def moved(n, to):
	return [to if i == n else p for i, p in enumerate(POINTS, 1)]


def mirrored(points, faces, axis, at):
	"""Both halves, the points on the plane shared."""
	other, more = {}, list(points)
	for n, p in enumerate(points, 1):
		other[n] = n
		if p[axis] != at:
			more.append(tuple(2 * at - c if k == axis else c for k, c in enumerate(p)))
			other[n] = len(more)
	return more, faces + [(m, tuple(other[c] for c in reversed(f))) for m, f in faces]


class Tool:
	def __init__(self, satasset, tmp):
		self.satasset = str(pathlib.Path(satasset).resolve())
		self.tmp = tmp

	def model(self, folder, points, faces, colors=None, uvs=None, name="m.obj"):
		"""The model's file in a folder of its own, under the same name in each."""
		where = self.tmp / folder
		where.mkdir(exist_ok=True)
		colors = {**COLORS, **(colors or {})}
		(where / "m.mtl").write_text("".join(f"newmtl {m}\nKd {' '.join(str(c) for c in rgb)}\n" + ("map_Kd t.png\n" if m == "photo" else "")
			for m, rgb in colors.items()))
		text = "mtllib m.mtl\n" + "".join("v %.9g %.9g %.9g\n" % tuple(p) for p in points)
		text += "".join("vt %.9g %.9g\n" % tuple(t) for t in uvs or [])
		for material, corners in faces:
			text += f"usemtl {material}\nf " + " ".join(str(c) if isinstance(c, int) else "%d/%d" % c for c in corners) + "\n"
		(where / name).write_text(text)
		return where

	def convert(self, where, decisions=None, options=(), name="m.obj"):
		"""The exit code, the messages, and the .c and .h."""
		beside = where / (name + ".decisions")
		beside.unlink(missing_ok=True)
		if decisions is not None:
			beside.write_bytes(decisions if isinstance(decisions, bytes) else decisions.encode())
		for file in ("o.c", "o.h"):
			(where / file).unlink(missing_ok=True)
		done = subprocess.run([self.satasset, "mesh", name, "o.c", "o.h", "model", *options], cwd=where, stdout=subprocess.PIPE,
			stderr=subprocess.STDOUT, text=True, errors="replace", timeout=60)
		files = tuple((where / f).read_bytes() if (where / f).exists() else None for f in ("o.c", "o.h"))
		return done.returncode, done.stdout, files


def same(tool, what, decisions, points, faces, options=("--optimize", "none"), colors=None, base=None):
	"""The base with the decisions gives what the other model gives with none."""
	where = base or tool.model("base", POINTS, FACES)
	code, said, got = tool.convert(where, FIRST + NAMES + decisions, options)
	hand = tool.model("hand", points, faces, colors)
	code2, said2, want = tool.convert(hand, None, options)
	if decisions and (points, faces) != (POINTS, FACES):
		check(f"{what}, its control", tool.convert(where, FIRST, options)[2] != got, "the files are the ones with no decision")
	fits = check(what, code == 0 and code2 == 0 and "no longer fits" not in said and None not in got, said + said2)
	return fits and check(what, got == want, "its files aren't the ones of the model changed by hand\n" + said + said2)


def each(tool):
	green = {"green": (0, 1, 0)}
	same(tool, "nothing decided", "", POINTS, FACES)
	same(tool, "join", "join 1 2 5 4\n", POINTS, replaced(FACES, f0=[("red", (1, 2, 5, 4))], f1=[]))
	same(tool, "join, named from another corner", "join 5 4 1 2\n", POINTS, replaced(FACES, f0=[], f1=[("red", (5, 4, 1, 2))]))
	same(tool, "flip", "flip 1 2 5 4\n", POINTS, replaced(FACES, f0=[("red", (1, 2, 4))], f1=[("red", (2, 5, 4))]))
	same(tool, "flip twice", "flip 1 2 5 4\nflip 1 2 5 4\n", POINTS, FACES)
	same(tool, "split", "split 6 5 2 3\n", POINTS, replaced(FACES, f2=[("red", (6, 5, 2)), ("red", (6, 2, 3))]))
	same(tool, "split and join", "split 2 3 6 5\njoin 2 3 6 5\n", POINTS, FACES)
	same(tool, "turn", "turn 3 6 5 2\n", POINTS, replaced(FACES, f2=[("red", (3, 6, 5, 2))]))
	same(tool, "delete", "delete 8 4 5\n", POINTS, replaced(FACES, f3=[]))
	same(tool, "move", "move 5 to 11 12.5 -3\n", moved(5, (11, 12.5, -3)), FACES)
	same(tool, "weld", "weld 5 8\n", moved(8, POINTS[4]), [("red", (1, 2, 5)), ("red", (1, 5, 4)), ("red", (2, 3, 6, 5)), ("blue", (4, 5, 7)),
		("blue", (5, 6, 9))])
	same(tool, "face", 'face 1 4 5 material "blue"\n', POINTS, FACES + [("blue", (1, 4, 5))])
	same(tool, "face of a colour", "add 10 5 5 9\nface 1 2 10 color 0 255 0\n", POINTS + [(5, 5, 9)], FACES + [("green", (1, 2, 10))], colors=green)
	same(tool, "colour of a face", "color 5 6 9 8 to 0 255 0\n", POINTS, replaced(FACES, f5=[("green", (5, 6, 9, 8))]), colors=green)
	same(tool, "colour of a material", 'material "red" to 0 255 0\n', POINTS, FACES, colors={"red": (0, 1, 0)})
	same(tool, "a material as another", 'material "blue" as "red"\n', POINTS, [("red", f) for _, f in FACES])
	up = [(x, y, z - 7) for x, y, z in (POINTS[1], POINTS[2], POINTS[5], POINTS[4])]
	same(tool, "extrude", "extrude 2 3 6 5 by 0 0 -7 as 20 21 22 23\n", POINTS + up, replaced(FACES, f2=[("red", (10, 11, 12, 13))])
		+ [("red", (2, 3, 11, 10)), ("red", (3, 6, 12, 11)), ("red", (6, 5, 13, 12)), ("red", (5, 2, 10, 13))])
	same(tool, "extrude, then move one of its points", "extrude 2 3 6 5 by 0 0 -7 as 20 21 22 23\nmove 20 to 9 -1 -7\n",
		POINTS + [(9, -1, -7)] + up[1:], replaced(FACES, f2=[("red", (10, 11, 12, 13))])
		+ [("red", (2, 3, 11, 10)), ("red", (3, 6, 12, 11)), ("red", (6, 5, 13, 12)), ("red", (5, 2, 10, 13))])
	for axis, at in (("x", 0), ("y", 20), ("z", 9)):
		same(tool, f"mirror {axis}", f"mirror {axis} at {at}\n", *mirrored(POINTS, FACES, "xyz".index(axis), at))
	# A seam the file's tool left open by less than the distance.
	open_seam = POINTS + [(10.01, 10, 0)]
	base = tool.model("seam", open_seam, replaced(FACES, f2=[("red", (2, 3, 6, 10))]))
	same(tool, "weld-near", "weld-near 0.05\n", POINTS, FACES, base=base)
	check("weld-near's control", tool.convert(base, FIRST, ("--optimize", "none"))[2] != tool.convert(base, FIRST + "weld-near 0.05\n",
		("--optimize", "none"))[2])
	base = tool.model("seam", POINTS + [POINTS[4]], replaced(FACES, f2=[("red", (2, 3, 6, 10))]))
	same(tool, "weld-near of what is at one place", "weld-near 0\n", POINTS, FACES, base=base)
	# With the triangles paired: what is decided stays, and the rest is still the converter's.
	where = tool.model("base", POINTS, FACES)
	for decisions, said in (("", "4 VDP1 commands from 6 faces: 2 pairs"), ("keep 1 2 5\n", "5 VDP1 commands from 6 faces: 1 pairs"),
			("join 1 2 5 4\n", "4 VDP1 commands from 5 faces: 1 pairs")):
		got = tool.convert(where, FIRST + NAMES + decisions, ("--optimize", "pair"))[1]
		check(f"paired, with '{decisions.strip()}'", said in got, got)


def again(tool):
	"""The same model exported anew, its points and faces in another order: the same decisions find their places."""
	decisions = FIRST + NAMES + "join 1 2 5 4\nmove 9 to 21 21 6\ndelete 4 5 8\n"
	order = random.Random(1049)
	shuffled = list(range(9))
	order.shuffle(shuffled)
	to = {old + 1: new + 1 for new, old in enumerate(shuffled)}
	faces = [(m, tuple(to[c] for c in f[1:] + f[:1])) for m, f in FACES]
	order.shuffle(faces)
	where = tool.model("again", [tuple(c + 0.00002 for c in POINTS[i]) for i in shuffled], faces)
	code, said, _ = tool.convert(where, decisions)
	check("another order", code == 0 and "12 decisions, 12 applied" in said, said)
	# And one whose face went, and a point that moved far.
	where = tool.model("again", moved(9, (25, 20, 5)), replaced(FACES, f3=[]))
	code, said, got = tool.convert(where, decisions)
	check("what no longer fits", code == 0 and got[0] is not None and "12 decisions, 9 applied" in said, said)
	for text in ("m.obj.decisions:10: 'point 9 20 20 5' no longer fits the model, and isn't applied: no point of the model is there",
			"m.obj.decisions:12: 'move 9 to 21 21 6' no longer fits the model, and isn't applied: point 9 isn't in the model",
			"m.obj.decisions:13: 'delete 4 5 8' no longer fits the model, and isn't applied: no face has these corners"):
		check("what no longer fits is said", text in said, f"no '{text}' in\n{said}")


def unfit(tool):
	"""Lines a model has no place for: each says why, and the files are the ones without it."""
	where = tool.model("base", POINTS, FACES)
	plain = tool.convert(where, FIRST)[2]
	for line, why in (
			("join 1 2 3 4", "no two triangles make the face"), ("join 4 5 8 2", "no two triangles make the face"),
			("delete 5 2 1", "goes round the other way"), ("delete 1 2 5 5", "are one"), ("move 77 to 0 0 0", "has no line before this one"),
			("add 3 0 0 0", "has a line already"), ("point 3 0 0 0", "has a line already"), ("face 1 2 5", "there is a face with these corners"),
			('face 1 2 6 material "gold"', "no material 'gold'"), ('material "gold" to 1 2 3', "no material 'gold'"),
			("extrude 1 2 5 by 0 0 0 as 30 31 32", "it goes nowhere"), ("extrude 1 2 5 by 0 0 1 as 30 31 30", "named twice"),
			("extrude 1 2 5 by 0 0 1 as 30 31 9", "has a line already"), ("weld-near 0.5", "no two points are that near"),
			("warp 3 for 1 2 6", "no face has these corners")):
		code, said, got = tool.convert(where, FIRST + NAMES + line + "\n")
		check(line, code == 0 and "no longer fits" in said and why in said and got == plain, said)
	# A model with nothing left is no model.
	code, said, got = tool.convert(where, FIRST + NAMES + "".join(f"delete {' '.join(map(str, f))}\n" for _, f in FACES))
	check("every face deleted", code == 1 and "leave no face" in said and got == (None, None), said)


def broken(tool):
	"""Files that aren't decisions: refused with their line, and nothing written."""
	where = tool.model("base", POINTS, FACES)
	files = [(b"", "start with the line"), (b"\n\n# only a comment\n", "start with the line"), (b"janus-model-decisions 2\n", ":1: "),
		(b"join 1 2 3 4\n", ":1: "), (b"\0\0\0\0", ":1: a line is text"), (FIRST.encode() + b"join 1 2 5 \0 4\n", ":2: a line is text")]
	for line in ("nonsense", "point", "point 1", "point 1 0 0", "point 1 0 0 0 0", "point 1 0 0 0 1 1", "point 0 0 0 0", "point -1 0 0 0",
			"point 1.5 0 0 0", "point 9999999 0 0 0", "point 99999999999999999999 0 0 0", "point 1 nan 0 0", "point 1 inf 0 0", "point 1 1e400 0 0",
			"point 1 0x 0 0", 'point "1" 0 0 0', "add 1 0 0", "move 1 0 0 0", "move 1 to 0 0", "weld 1", "weld", "weld 1 x", "weld-near", "weld-near -1",
			"join 1 2 3", "join 1 2 3 4 5", "flip 1 2 3", "keep 1 2", "split 1 2 3", "turn 1 2 3", "delete", "delete 1 2", "face 1 2",
			"face 1 2 3 material", "face 1 2 3 material red", "face 1 2 3 color 1 2", "face 1 2 3 color 1 2 256", "face 1 2 3 color 1 2 -1",
			"color 1 2 3 to 1 2", "color 1 2 3 1 2 3", 'material red to 1 2 3', 'material "red"', 'material "red" as blue', 'material "red" to 1 2 3 4',
			'material "red to 1 2 3', 'material "red"to 1 2 3', 'material"red" to 1 2 3', 'material "red\\', "extrude 1 2 3 by 0 0 1", "extrude 1 2 3 by 0 0 1 as 4 5",
			"extrude 1 2 3 by 0 0 1 as 4 5 6 7", "extrude 1 2 3 as 4 5 6", "mirror", "mirror w at 0", "mirror x", "mirror x at", "mirror x at 0 0",
			"picture", "picture 1 2 3 4", "picture 1 2 at 0 0 8 8", "picture 1 2 3 4 at 0 0 8", "picture 1 2 3 4 at 0 0 8 8 8",
			"picture 1 2 3 4 0 0 8 8", "picture 1 2 3 4 material at 0 0 8 8", "picture 1 2 3 4 material photo at 0 0 8 8",
			"picture 1 2 3 4 at 0 0 8 x", "picture 1 2 3 4 at 0 0 8 8 flipped", "picture 1 2 3 4 at 0 0 8 8 mirrored 1",
			"warp", "warp -1", "warp 1 for", "warp 1 for 1 2", "warp 1 for 1 2 3 4", "warp 1 2", "weld " + "1 " * 40, "# " + "x" * 2000):
		files.append(((FIRST + NAMES + line + "\n").encode(), ":11: "))
	for data, why in files:
		code, said, got = tool.convert(where, data)
		check(f"broken: {data[-60:]!r}", code == 1 and why in said and "m.obj.decisions" in said and got == (None, None), f"exit {code}: {said}")
	# An end of line of either kind, no last one, a byte order mark and comments are nothing wrong.
	want = tool.convert(where, FIRST + NAMES + "join 1 2 5 4\n")
	fine = (FIRST + NAMES + "\n  # the floor\n\tjoin 1  2 5 4   # one quad").replace("\n", "\r\n").encode()
	check("another way to write it", tool.convert(where, b"\xef\xbb\xbf" + fine)[2] == want[2] and want[2][0] is not None)
	# Anything else ends in one of the two ways, whatever the text is.
	good = (FIRST + NAMES + "join 1 2 5 4\nmove 9 to 21 21 6\nweld 4 7\nextrude 2 3 6 5 by 0 0 -7 as 20 21 22 23\nmirror x at 0\nflip 1 2 5 4\n"
		"split 20 21 22 23\nweld-near 8\ncolor 5 6 9 to 1 2 3\n").encode()
	order = random.Random(1049)
	came = {0: 0, 1: 0}
	for _ in range(150):
		data = bytearray(good)
		if order.random() < 0.5:
			lines = good.split(b"\n")
			body = lines[1:]
			order.shuffle(body)
			data = bytearray(b"\n".join(lines[:1] + body[:order.randrange(1, len(body))]))
		for _ in range(order.randrange(0, 4)):
			data[order.randrange(24, len(data))] = order.choice(b"0123456789 \n.-e\"#x\x00\xff") if len(data) > 25 else 32
		code, said, got = tool.convert(where, bytes(data))
		if not check(f"changed at random: {bytes(data)!r}", code in came and (got[0] is None) == (code == 1), f"exit {code}: {said}"):
			break
		came[code] += 1
	check("changed at random, both ways", min(came.values()) > 10, str(came))


def png(path, w, h):
	rows = b"".join(b"\0" + b"".join(bytes((x * 255 // w, y * 255 // h, 128)) for x in range(w)) for y in range(h))
	chunk = lambda kind, data: struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data))
	path.write_bytes(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0)) + chunk(b"IDAT", zlib.compress(rows))
		+ chunk(b"IEND", b""))


def textured(tool):
	"""Two triangles with a picture: they join, and what would lose their coordinates is refused."""
	uvs = [(0, 0), (1, 0), (1, 1), (0, 1), (0.5, 1)]
	photo = {"photo": (1, 1, 1)}
	points = [(0, 0, 0), (16, 0, 0), (16, 16, 0), (0, 16, 0)]
	names = "".join(f"point {n} {x} {y} {z}\n" for n, (x, y, z) in enumerate(points, 1))
	halves = [("photo", ((1, 1), (2, 2), (3, 3))), ("photo", ((1, 1), (3, 3), (4, 4)))]
	quad = [("photo", ((1, 1), (2, 2), (3, 3), (4, 4)))]
	where, hand = tool.model("photo", points, halves, photo, uvs), tool.model("hand", points, quad, photo, uvs)
	for folder in (where, hand):
		png(folder / "t.png", 16, 16)
	code, said, got = tool.convert(where, FIRST + names + "join 1 2 3 4\n", ("--optimize", "none"))
	want = tool.convert(hand, None, ("--optimize", "none"))[2]
	check("join with a picture", code == 0 and got == want and got[0] is not None, said)
	for line, why in (("split 1 2 3 4", "squashes onto a triangle"), ("turn 2 3 4 1", "has a picture"), ('material "photo" to 1 2 3', "drawn with its picture"),
			('material "red" as "photo"', "no texture coordinates")):
		code, said, got = tool.convert(where, FIRST + names + "join 1 2 3 4\n" + line + "\n", ("--optimize", "none"))
		check(line, code == 0 and why in said and got == want, said)
	where = tool.model("photo", points, [halves[0], ("photo", ((1, 1), (3, 5), (4, 4)))], photo, uvs)
	code, said, _ = tool.convert(where, FIRST + names + "join 1 2 3 4\n", ("--optimize", "none"))
	check("other coordinates on the edge", "other texture coordinates" in said, said)


def rectangles(tool):
	"""A quad's rectangle of a picture, against an OBJ whose texture coordinates were written by hand."""
	points = [(0, 0, 0), (16, 0, 0), (16, 16, 0), (0, 16, 0)]
	names = "".join(f"point {n} {x} {y} {z}\n" for n, (x, y, z) in enumerate(points, 1))
	photo = {"photo": (1, 1, 1)}
	W, H = 64, 32

	def quad(material, x, y, w, h, first=4, mirrored=False):
		"""The OBJ's face with the rectangle's upper left at the point first (upper right, mirrored), as the decision says it."""
		left, right, top, bottom = x / W, (x + w) / W, 1 - y / H, 1 - (y + h) / H
		corners = [(left, top), (left, bottom), (right, bottom), (right, top)]
		if mirrored:
			corners = [(right, top), (right, bottom), (left, bottom), (left, top)]
		uvs = [None] * 4
		for k in range(4):
			uvs[(first - 1 + k) % 4] = corners[k]
		return [(material, tuple((n, n) for n in (1, 2, 3, 4)))], uvs

	def model(folder, faces, uvs, colors=photo):
		where = tool.model(folder, points, faces, colors, uvs)
		png(where / "t.png", W, H)
		return where

	whole = quad("photo", 0, 0, W, H)
	base = model("picture", *whole)
	options = ("--optimize", "none")

	# The default options, as the build's: --optimize none has a case of its own below.
	def alike(what, decisions, hand, start=base, more=()):
		code, said, got = tool.convert(start, FIRST + names + decisions, more)
		code2, said2, want = tool.convert(model("picture_hand", *hand), None, more)
		check(what, code == 0 and code2 == 0 and "no longer fits" not in said and None not in got and got == want, said + said2)
		return got

	got = alike("picture", "picture 4 1 2 3 at 8 4 16 8\n", quad("photo", 8, 4, 16, 8))
	check("picture, its control: another rectangle", tool.convert(model("picture_hand", *quad("photo", 16, 4, 16, 8)), None)[2] != got)
	check("picture, its control: the model alone", got != tool.convert(base, FIRST)[2])
	alike("picture, with no pairing", "picture 4 1 2 3 at 8 4 16 8\n", quad("photo", 8, 4, 16, 8), more=options)
	alike("picture from another point", "picture 1 2 3 4 at 8 4 16 8\n", quad("photo", 8, 4, 16, 8, first=1))
	alike("picture mirrored", "picture 4 1 2 3 at 8 4 16 8 mirrored\n", quad("photo", 8, 4, 16, 8, mirrored=True))
	alike("picture at any dot", "picture 4 1 2 3 at 3 5 56 27\n", quad("photo", 3, 5, 56, 27))
	alike("picture given twice", "picture 4 1 2 3 at 0 0 8 8\npicture 4 1 2 3 at 8 4 16 8\n", quad("photo", 8, 4, 16, 8))
	# A decision that changes no face leaves the model's bytes (#1133), with a picture that is turned: --optimize none keeps
	# the file's order of points, still or animated.
	turned = quad("photo", 0, 0, W, H, first=1)
	start = model("picture_turned", *turned)
	tool.model("picture_turned", points, turned[0], photo, turned[1], name="n.obj")
	for what, more in (("still", options), ("animated", ("--frame", "n.obj", *options))):
		want = tool.convert(start, None, more)[2]
		for line in ("add 9 1 1 1", "warp 9"):
			code, said, got = tool.convert(start, FIRST + names + line + "\n", more)
			check(f"'{line}' changes no face, {what}", code == 0 and "no longer fits" not in said and None not in got and got == want, said)
	# A face made here, or in a plain colour, takes the picture of the material it names, or has the name of.
	faces = [("red", (1, 2, 3, 4))]
	empty = model("picture_red", faces, whole[1], {"red": (1, 0, 0), **photo})
	alike("picture named for a face of another material", 'picture 4 1 2 3 material "photo" at 8 4 16 8\n', quad("photo", 8, 4, 16, 8),
		empty)
	for what, before in (("a face made here", 'delete 1 2 3 4\nface 1 2 3 4 material "photo"\n'), ("a face coloured", "color 1 2 3 4 to 9 9 9\n")):
		for named in ("", ' material "photo"'):
			code, said, got = tool.convert(base, FIRST + names + before + f"picture 4 1 2 3{named} at 8 4 16 8\n")
			want = tool.convert(model("picture_hand", *quad("photo", 8, 4, 16, 8)), None)[2]
			check(f"picture of {what}{named}", code == 0 and "no longer fits" not in said and got == want, said)

	# What the VDP1 can't draw, or the model hasn't, is refused by its name, and the files are the ones without the line.
	halves = [("photo", ((1, 1), (2, 2), (3, 3))), ("photo", ((1, 1), (3, 3), (4, 4)))]
	for what, start, line, why in (
			("outside at the right", base, "picture 4 1 2 3 at 56 0 16 8", "leaves the 64x32 picture of 'photo'"),
			("outside at the bottom", base, "picture 4 1 2 3 at 0 25 8 8", "leaves the 64x32 picture of 'photo'"),
			("outside at the left", base, "picture 4 1 2 3 at -1 0 8 8", "leaves the 64x32 picture of 'photo'"),
			("outside above", base, "picture 4 1 2 3 at 0 -1 8 8", "leaves the 64x32 picture of 'photo'"),
			("a width of 12", base, "picture 4 1 2 3 at 0 0 12 8", "a 12x8 rectangle: the VDP1 takes a width that is a multiple of 8"),
			("a width of 512", base, "picture 4 1 2 3 at 0 0 512 8", "a 512x8 rectangle"),
			("a height of 256", base, "picture 4 1 2 3 at 0 0 8 256", "a 8x256 rectangle"),
			("no height", base, "picture 4 1 2 3 at 0 0 8 0", "a 8x0 rectangle"),
			("no width", base, "picture 4 1 2 3 at 0 0 0 8", "a 0x8 rectangle"),
			("half a dot", base, "picture 4 1 2 3 at 0.5 0 8 8", "of whole dots"),
			("a face with no picture", empty, "picture 4 1 2 3 at 0 0 8 8", "the face has no picture"),
			("no such material", base, 'picture 4 1 2 3 material "gold" at 0 0 8 8', "no material 'gold'"),
			("a plain material", empty, 'picture 4 1 2 3 material "red" at 0 0 8 8', "the material 'red' has no picture"),
			("no such face", base, "picture 1 3 2 4 at 0 0 8 8", "no face has these corners"),
			("the other way round", base, "picture 3 2 1 4 at 0 0 8 8", "goes round the other way")):
		without = tool.convert(start, FIRST, options)[2]
		code, said, got = tool.convert(start, FIRST + names + line + "\n", options)
		check(f"picture refused: {what}", code == 0 and "no longer fits" in said and why in said and got == without and got[0] is not None, said)
	split = model("picture_split", halves, whole[1])
	code, said, _ = tool.convert(split, FIRST + names + "picture 1 2 3 at 0 0 8 8\n", ("--optimize", "pair"))
	check("picture refused: a triangle", "the face is a triangle" in said, said)
	code, said, got = tool.convert(split, FIRST + names + "join 1 2 3 4\npicture 4 1 2 3 at 8 4 16 8\n")
	want = tool.convert(model("picture_hand", *quad("photo", 8, 4, 16, 8)), None)[2]
	check("picture of two triangles joined", code == 0 and "no longer fits" not in said and got == want, said)


def warped(tool):
	"""A picture on a trapezium: the triangles pair only as far as a decision lets the picture move."""
	uvs = [(0, 0), (1, 0), (1, 1), (0, 1)]
	points = [(0, 0, 0), (16, 0, 0), (12, 16, 0), (4, 16, 0)]
	names = "".join(f"point {n} {x} {y} {z}\n" for n, (x, y, z) in enumerate(points, 1))
	where = tool.model("warp", points, [("photo", ((1, 1), (2, 2), (3, 3))), ("photo", ((1, 1), (3, 3), (4, 4)))], {"photo": (1, 1, 1)}, uvs)
	png(where / "t.png", 16, 16)
	for decisions, more, pairs in (("", ("--warp", "9"), 1), ("", (), 0), ("warp 9\n", (), 1), ("warp 9 for 2 3 1\n", (), 1), ("warp 0.1 for 1 2 3\n", (), 0),
			("warp 9\n", ("--warp", "0.1"), 0), ("warp 0.1\n", ("--warp", "9"), 1)):
		code, said, _ = tool.convert(where, FIRST + names + decisions, more)
		done = code == 0 and f"{pairs} pairs of triangles" in said if pairs else code == 1
		check(f"'{decisions.strip()}' with {' '.join(more) or 'nothing'}", done, said)


def animated(tool):
	"""A model of two frames: a decision holds in both, by the point's place in the first."""
	def frames(folder, points, faces, second):
		where = tool.model(folder, points, faces)
		tool.model(folder, second, faces, name="n.obj")
		return where
	def swung(points):
		return [(x, y + z, z + 4) for x, y, z in points]
	options = ("--frame", "n.obj", "--optimize", "none")
	base = frames("move", POINTS, FACES, swung(POINTS))
	code, said, got = tool.convert(base, FIRST + NAMES + "join 1 2 5 4\nmove 9 to 23 20 5\n", options)
	second = swung(POINTS)
	second[8] = (second[8][0] + 3, second[8][1], second[8][2])
	hand = frames("moved", moved(9, (23, 20, 5)), replaced(FACES, f0=[("red", (1, 2, 5, 4))], f1=[]), second)
	code2, said2, want = tool.convert(hand, None, options)
	check("animated", code == 0 and code2 == 0 and got == want and got[0] is not None, said + said2)
	# Two points at one place in the first frame that part in the second: the line has to say which.
	points = POINTS + [POINTS[4]]
	faces = replaced(FACES, f2=[("red", (2, 3, 6, 10))])
	second = swung(points)
	second[9] = (12, 9, 1)
	base = frames("parts", points, faces, second)
	code, said, _ = tool.convert(base, FIRST + NAMES + "delete 2 3 6 5\n", options)
	check("a point that is two", "2 points are there in the first frame and part in others" in said and "9 applied" not in said, said)
	for which, applied in ((1, 10), (2, 11)):
		code, said, _ = tool.convert(base, FIRST + NAMES + f"point 10 10 10 0 {which}\ndelete 2 3 6 10\n", options)
		check(f"which of the two: {which}", f"11 decisions, {applied - 1} applied" in said, said)


def options(tool):
	where = tool.model("base", POINTS, FACES)
	plain = tool.convert(where)
	text = FIRST + NAMES + "join 1 2 5 4\n"
	decided = tool.convert(where, text, ("--optimize", "none"))
	check("a file with no decisions changes nothing", tool.convert(where, FIRST)[2] == plain[2] and plain[2][0] is not None)
	check("--no-decisions", tool.convert(where, text, ("--no-decisions", "--optimize", "none"))[2] == tool.convert(where, None, ("--optimize", "none"))[2] != decided[2])
	(where / "other.txt").write_text(text)
	check("--decisions", tool.convert(where, None, ("--decisions", "other.txt", "--optimize", "none"))[2] == decided[2])
	code, said, _ = tool.convert(where, None, ("--decisions", "none.txt"))
	check("--decisions with no file", code == 1 and "none.txt: can't be opened" in said, said)
	for more in (("--decisions", "other.txt", "--no-decisions"), ("--decisions",), ("--no-decisions", "--no-decisions")):
		check(" ".join(more), tool.convert(where, None, more)[0] != 0)
	tool.convert(where, text, ("--depfile", "o.d"))
	check("the depfile", "m.obj.decisions" in (where / "o.d").read_text())


def main():
	with tempfile.TemporaryDirectory() as folder:
		tool = Tool(sys.argv[1], pathlib.Path(folder))
		for part in (each, again, unfit, broken, textured, rectangles, warped, animated, options):
			part(tool)
	print("mesh_decisions_test: " + (f"{failures} failed" if failures else "all checks pass"))
	return 1 if failures else 0


if __name__ == "__main__":
	sys.exit(main())
