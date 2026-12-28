"""
Name:         satmodel_test.py
Description:  The model editor's test (#1049), with no window and no display: what it exports against satasset's own files,
              byte for byte; its actions, their lines in the decisions file and what satasset makes of them; the marks it
              puts on faces whose shape is known; its pictures and its window's, drawn to files; and what it refuses. The
              pictures against the emulator's are sdk/tests/model_editor/model_editor.py's.
Version:      0.2.0
Created:      27-12-2026
Modified:     28-12-2026 (0.2.0: a face's rectangle of a picture, #1083)
Author:       Sebastian Toyos

    py tools/tests/satmodel_test.py <satmodel> <satasset>
"""

import os
import pathlib
import re
import struct
import subprocess
import sys
import tempfile
import zlib

REPO = pathlib.Path(__file__).resolve().parent.parent.parent
SAMPLES = REPO / "sdk" / "samples"
MIC3D = REPO / "sdk" / "tests" / "mic3d"
WALK = [str(SAMPLES / "walker" / "walk_0.dae")] + [a for n in range(1, 8)
	for a in ("--frame", str(SAMPLES / "walker" / f"walk_{n}.dae"))]
# Models of each kind satasset reads, with the options that change the most of what it writes.
MODELS = [
	[str(SAMPLES / "viewer" / "model.obj")],
	[str(MIC3D / "texture_colors.obj"), "--colors", "16", "--colors-material", "window", "256"],
	[str(MIC3D / "baked_lamps.obj"), "--lamps", str(MIC3D / "baked_lamps.txt")],
	[str(MIC3D / "baked_vertex.gltf")],
	[str(MIC3D / "optimize_triangles.gltf"), "--optimize", "merge"],
	[str(REPO / "sdk" / "tests" / "model" / "house_tri.glb"), "--sort", "SORT_TYPE_MAX"],
	WALK,
	WALK + ["--frame-bits", "8", "--frame-normals", "faces"],
	[str(MIC3D / "reduce_cask.obj"), "--lamps", str(MIC3D / "reduce_cask.txt"), "--level-faces", "100,66,28", "--level-error", "2"],
]

failures = 0


def check(what, ok, more=""):
	global failures
	if not ok:
		failures += 1
		print(f"FAIL {what}{': ' + more if more else ''}")
	return ok


def run(*command):
	done = subprocess.run([str(a) for a in command], stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, errors="replace")
	return done.returncode, done.stdout


def png(path):
	"""A PNG's size and its pixels as RGBA rows: the uncompressed kind satmodel writes, filter 0, 8 bits RGBA."""
	data = pathlib.Path(path).read_bytes()
	assert data[:8] == b"\x89PNG\r\n\x1a\n"
	at, body, size = 8, b"", None
	while at < len(data):
		length, kind = struct.unpack(">I4s", data[at:at + 8])
		if kind == b"IHDR":
			size = struct.unpack(">IIBBBBB", data[at + 8:at + 21])
		if kind == b"IDAT":
			body += data[at + 8:at + 8 + length]
		at += 12 + length
	assert size[2:4] == (8, 6), size
	w, h = size[:2]
	raw = zlib.decompress(body)
	rows = [raw[y * (w * 4 + 1) + 1:(y + 1) * (w * 4 + 1)] for y in range(h)]
	assert all(raw[y * (w * 4 + 1)] == 0 for y in range(h))
	return w, h, rows


def dot(picture, x, y):
	return tuple(picture[2][y][x * 4:x * 4 + 3])


def exports(satmodel, satasset, tmp):
	"""The window's Export and --export are one function: its files are the command line's."""
	for n, model in enumerate(MODELS):
		files = []
		for name, command in (("a", [satasset, "mesh", model[0], "{}/m.c", "{}/m.h", "m"] + model[1:]),
			("b", [satmodel, "--export", "{}/m.c", "{}/m.h", "m"] + model)):
			folder = tmp / f"{n}{name}"
			folder.mkdir()
			code, said = run(*[a.replace("{}", str(folder)) for a in command])
			check(f"export {pathlib.Path(model[0]).name}: {name} converts", code == 0, said)
			files.append([(folder / f).read_bytes() if (folder / f).is_file() else None for f in ("m.c", "m.h")])
		check(f"export {pathlib.Path(model[0]).name} {' '.join(model[1:3])}: satasset's bytes", files[0] == files[1] and None not in files[0])
	# The control: with another option the files aren't the same, so the comparison sees a difference.
	folder = tmp / "control"
	folder.mkdir()
	run(satmodel, "--export", folder / "m.c", folder / "m.h", "m", *MODELS[1][:1], "--colors", "256")
	check("control: another option gives other bytes", (folder / "m.c").read_bytes() != (tmp / "1a" / "m.c").read_bytes())


# A face of each kind, apart from each other, facing the camera, and a small one inside a closed box.
KINDS = """v -40 0 0
v -20 0 0
v -20 20 0
v -40 20 0
v -10 0 0
v 10 0 0
v 0 5 0
v 0 20 0
v 20 0 0
v 40 0 0
v 40 20 12
v 20 20 0
v -10 -30 0
v 10 -30 0
v 0 -10 0
v -30 -30 -30
v -18 -30 -30
v -18 -18 -30
v -30 -18 -30
v -30 -30 -18
v -18 -30 -18
v -18 -18 -18
v -30 -18 -18
v -26 -26 -24
v -22 -26 -24
v -22 -22 -24
v -26 -22 -24
f 1 2 3 4
f 5 6 7 8
f 9 10 11 12
f 13 14 15
f 20 21 22 23
f 17 16 19 18
f 16 20 23 19
f 21 17 18 22
f 23 22 18 19
f 16 17 21 20
f 24 25 26 27
"""
KINDS_MARKS = {0: "", 1: "concave", 2: "twisted", 3: "a triangle alone", 10: "never seen"}


def costs(satmodel, satasset, tmp):
	"""--costs says what satasset does of the same model, with the decisions there are and before they are in a file."""
	folder = tmp / "costs"
	folder.mkdir()
	path, view = folder / "grid.obj", folder / "grid.view"
	path.write_text(GRID)
	(folder / "grid.mtl").write_text("newmtl red\nKd 1 0 0\nnewmtl blue\nKd 0 0 1\n")
	view.write_text("distance 60\nheight 0\nturn 0\nfov 90 352\n")
	ours, theirs = folder / "ours.json", folder / "theirs.json"
	seen = {}
	for name, options, actions in (("no view", [], []), ("a view", ["--view", view], []), ("a view and fixed", ["--view", view, "--fixed"], []),
		("a face less", ["--view", view], ["delete 0"])):
		code, said = run(satmodel, "--costs", ours, *do(actions), path, *options)
		check(f"costs: {name}", code == 0, said)
		saved = []
		if actions:
			decisions = folder / "saved.txt"
			decisions.write_text(FIRST + lines((0, 1, 4), "delete 1 2 3"))
			saved = ["--decisions", decisions]
		code, said = run(satasset, "mesh", path, folder / "m.c", folder / "m.h", "m", *options, *saved, "--costs", theirs)
		check(f"costs: {name}: satasset", code == 0, said)
		seen[name] = ours.read_bytes()
		check(f"costs: {name}: satasset's bytes", seen[name] == theirs.read_bytes(), seen[name].decode() + theirs.read_text())
	check("costs control: each of the four is another", len(set(seen.values())) == 4)


def kinds(satmodel, tmp):
	path = tmp / "kinds.obj"
	path.write_text(KINDS)
	code, said = run(satmodel, "--list", path, "--optimize", "none")
	check("kinds: listed", code == 0, said)
	faces = {int(n): text for n, text in re.findall(r"^face (\d+): (.*)$", said, re.M)}
	check("kinds: every face", sorted(faces) == list(range(11)), said)
	for face, mark in KINDS_MARKS.items():
		text = faces.get(face, "")
		others = [m for m in ("concave", "twisted", "alone", "never seen") if m in text and m not in mark]
		check(f"kinds: face {face} is {mark or 'plain'}", mark in text and not others, text)
	# The control: with the box's front gone the face inside is seen.
	open_box = tmp / "open.obj"
	open_box.write_text(KINDS.replace("f 20 21 22 23\n", ""))
	said = run(satmodel, "--list", open_box, "--optimize", "none")[1]
	check("kinds control: seen with the box open", "never seen" not in said, said)


# A square of 40 units 88 in front of the eye, which FOV 90 draws two dots a unit: 80 dots, its middle the screen's.
SQUARE = """mtllib square.mtl
v -20 -20 0
v 20 -20 0
v 20 20 0
v -20 20 0
usemtl red
f 1 2 3 4
"""
SQUARE_VIEW = ["--camera", 0, 0, 0, 0, 88]
BACK, RED = (40, 56, 88), (248, 0, 0)


def pictures(satmodel, tmp):
	path = tmp / "square.obj"
	path.write_text(SQUARE)
	(tmp / "square.mtl").write_text("newmtl red\nKd 1 0 0\n")
	code, said = run(satmodel, "--draw", tmp / "s.png", "--original", tmp / "o.png", *SQUARE_VIEW, path)
	if not check("picture: drawn", code == 0, said):
		return
	saturn, original = png(tmp / "s.png"), png(tmp / "o.png")
	check("picture: the Saturn's size", saturn[:2] == (352, 224) and original[:2] == (352, 224), f"{saturn[:2]} {original[:2]}")
	# The VDP1 draws a quad's last dots too: from 176-40 to 176+40, 81 of them.
	for name, picture, right in (("Saturn's", saturn, 216), ("original", original, 215)):
		red = [x for x in range(352) if dot(picture, x, 112) != BACK]
		check(f"picture: the {name} row", red == list(range(136, right + 1)), f"{red[:1]} to {red[-1:]}")
	check("picture: the Saturn's red", dot(saturn, 176, 112) == RED, str(dot(saturn, 176, 112)))
	check("picture: the file's red", dot(original, 176, 112) == (255, 0, 0), str(dot(original, 176, 112)))
	run(satmodel, "--draw", tmp / "s3.png", "--enlarge", 3, *SQUARE_VIEW, path)
	large = png(tmp / "s3.png")
	check("picture: enlarged", large[:2] == (1056, 672) and all(dot(large, x * 3 + 1, 112 * 3 + 2) == dot(saturn, x, 112) for x in range(352)))
	# From behind there is nothing: the VDP1's list leaves out a face turned away.
	run(satmodel, "--draw", tmp / "b.png", "--camera", 0x8000, 0, 0, 0, 88, path)
	behind = png(tmp / "b.png")
	check("picture control: nothing from behind", all(dot(behind, x, 112) == BACK for x in range(352)))
	code, said = run(satmodel, "--draw", tmp / "w.png", "--frames", "0,5", *WALK)
	check("picture: a file for each frame", code == 0 and (tmp / "w_0.png").read_bytes() != (tmp / "w_5.png").read_bytes(), said)


def window(satmodel, tmp):
	"""The window drawn to a file on a machine with no display: the pictures are in it."""
	env = {k: v for k, v in os.environ.items() if k not in ("DISPLAY", "WAYLAND_DISPLAY")}
	shot = tmp / "shot.png"
	done = subprocess.run([satmodel, "--shot", str(shot), "--frames", "3", "--show", "wireframe,triangles,quads,unseen"] + WALK,
		stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, env=env)
	if not check("window: drawn", done.returncode == 0 and shot.is_file(), done.stdout):
		return
	picture = png(shot)
	run(satmodel, "--draw", tmp / "small.png", "--frames", "3", *WALK)
	small = png(tmp / "small.png")
	# The side panel has the Saturn's picture dot for dot: its rows are the window's, somewhere.
	first = bytes(small[2][100])
	places = [(x // 4, y) for y in range(picture[1]) for x in [picture[2][y].find(first)] if x >= 0 and x % 4 == 0]
	ok = any(all(picture[2][y - 100 + r][x * 4:(x + 352) * 4] == small[2][r] for r in range(224)) for x, y in places if y >= 100)
	check("window: the picture at the Saturn's size is in it", ok, str(places[:3]))


# Three by three points, the last row leaning back, and the faces between them; --parts numbers both from 0.
GRID = """mtllib grid.mtl
v 0 0 0
v 10 0 0
v 20 0 0
v 0 10 0
v 10 10 0
v 20 10 0
v 0 20 5
v 10 20 5
v 20 20 5
usemtl red
f 1 2 5
f 1 5 4
f 2 3 6 5
usemtl blue
f 4 5 8
f 4 8 7
f 5 6 9 8
"""
P = {0: "0 0 0", 1: "10 0 0", 2: "20 0 0", 3: "0 10 0", 4: "10 10 0", 5: "20 10 0", 6: "0 20 5", 7: "10 20 5", 8: "20 20 5"}


def lines(points, *decisions):
	return "".join(f"point {n} {P[v]}\n" for n, v in enumerate(points, 1)) + "".join(d + "\n" for d in decisions)


# Each action, and the lines it gives a model with no decisions.
ACTIONS = [
	("join 0 1", lines((0, 1, 4, 3), "join 1 2 3 4")),
	("join 1 0", lines((0, 1, 4, 3), "join 1 2 3 4")),
	("flip 3 4", lines((3, 4, 7, 6), "flip 1 2 3 4")),
	("apart 2 0", lines((1, 2, 5, 4, 0), "split 1 2 3 4", "keep 5 1 4")),
	("keep 2", lines((1, 2, 5, 4), "keep 1 2 3 4")),
	("turn 2", lines((2, 5, 4, 1), "turn 1 2 3 4")),
	("delete 5 0", lines((4, 5, 8, 7, 0, 1), "delete 1 2 3 4", "delete 5 6 1")),
	("color 0 to 1 2 255", lines((0, 1, 4), "color 1 2 3 to 1 2 255")),
	("extrude 2 by 0 0 -7", lines((1, 2, 5, 4), "extrude 1 2 3 4 by 0 0 -7 as 5 6 7 8")),
	("extrude 2 out 1.5", lines((1, 2, 5, 4), "extrude 1 2 3 4 by 0 0 1.5 as 5 6 7 8")),
	("extrude 0 1 by 0 0 1", lines((0, 1, 4, 3), "extrude 1 2 3 by 0 0 1 as 5 6 7", "extrude 1 3 4 by 0 0 1 as 8 9 10")),
	("move 4 7 by 1 0.5 -0.125", lines((4, 7), "move 1 to 11 10.5 -0.125", "move 2 to 11 20.5 4.875")),
	("weld 4 7 8", lines((4, 7, 8), "weld 1 2", "weld 1 3")),
	("weld-near 11", "weld-near 11\n"),
	("add 1 2 3", "add 1 1 2 3\n"),
	("face 8 7 6", lines((8, 7, 6), "face 1 2 3")),
	('face 0 3 4 1 material "blue"', lines((0, 3, 4, 1), 'face 1 2 3 4 material "blue"')),
	("face 0 3 4 color 9 8 7", lines((0, 3, 4), "face 1 2 3 color 9 8 7")),
	('material "red" to 5 6 7', 'material "red" to 5 6 7\n'),
	('material "red" as "blue"', 'material "red" as "blue"\n'),
	("mirror x at 0", "mirror x at 0\n"),
	("warp 2", "warp 2\n"),
	("warp 2 for 0", lines((0, 1, 4), "warp 2 for 1 2 3")),
]
FIRST = "janus-model-decisions 1\n"


def do(actions):
	return [a for action in actions for a in ("--do", action)]


def edits(satmodel, satasset, tmp):
	"""Each action's lines, and what is saved converted by satasset: the bytes the editor exports."""
	folder = tmp / "edits"
	folder.mkdir()
	path, decisions = folder / "grid.obj", folder / "grid.obj.decisions"
	path.write_text(GRID)
	(folder / "grid.mtl").write_text("newmtl red\nKd 1 0 0\nnewmtl blue\nKd 0 0 1\n")

	def both(what, model, actions, options=(), file=decisions):
		"""The editor's export after the actions, before they are saved and after, and satasset's of what was saved."""
		file.unlink(missing_ok=True)
		files = []
		for name, save in (("a", []), ("b", ["save"])):
			code, said = run(satmodel, *do(actions + save), "--export", folder / "m.c", folder / "m.h", "m", model, *options)
			if not check(f"{what}: done", code == 0 and file.exists() == bool(save), said):
				return None, None
			files.append([(folder / f).read_bytes() for f in ("m.c", "m.h")])
		code, said = run(satasset, "mesh", model, folder / "m.c", folder / "m.h", "m", *options)
		files.append([(folder / f).read_bytes() for f in ("m.c", "m.h")])
		check(f"{what}: satasset's bytes", code == 0 and files[0] == files[1] == files[2], said)
		return files[2], file.read_text()

	run(satasset, "mesh", path, folder / "m.c", folder / "m.h", "m", "--optimize", "none")
	plain = [(folder / f).read_bytes() for f in ("m.c", "m.h")]
	for action, want in ACTIONS:
		files, text = both(action, path, [action], ("--optimize", "none"))
		check(f"{action}: its lines", text == FIRST + want, str(text))
		# The control: the bytes aren't a model's with nothing decided.
		if not action.startswith(("keep", "warp", "add")):
			check(f"{action}: changes the model", files != plain)

	# Points keep their numbers from one step to the next, and each step is one to undo.
	steps = ["join 0 1", "move 4 by 0 0 2", "extrude 0 out 3", "color 4 to 0 255 0", "mirror y at 0"]
	files, text = both("steps", path, steps)
	check("steps: a point has one line", text is not None and text.count("point ") == len(set(re.findall(r"^point \d+ (.*)$", text, re.M))) == 7, str(text))
	undone, back = both("undone", path, steps + ["undo"] * 3 + ["redo"])
	want, same = both("fewer steps", path, steps[:3])
	check("undo and redo", undone == want and back == same)
	# A file that is there is kept as it was written, and what is new goes after it.
	mine = FIRST + "# mine\r\npoint 7 0 0 0   # a corner\r\nmove 7 to 0 0 1"
	decisions.write_bytes(mine.encode())
	run(satmodel, *do(["delete 0", "save"]), path)
	check("a file that was there", decisions.read_bytes().decode() == mine + "\npoint 8 10 0 0\npoint 9 10 10 0\ndelete 7 8 9\n", decisions.read_bytes().decode())
	run(satmodel, *do(["delete 0", "undo", "save"]), path)
	check("undone, nothing is written", decisions.read_bytes().decode().count("delete") == 1)
	code, said = run(satmodel, *do(["forget 4", "save"]), path)
	check("a line forgotten, with one that needs it", code == 0 and "move 7" not in decisions.read_text() and "delete 7 8 9" in decisions.read_text(), said)
	decisions.write_text(FIRST + "point 1 99 0 0\ndelete 1 2 3\npoint 4 0 0 0\n")
	run(satmodel, *do(["forget-unfit", "save"]), path)
	check("what doesn't fit forgotten", decisions.read_text() == FIRST + "point 4 0 0 0\n", decisions.read_text())

	# What can't be done says why, and leaves the file alone.
	decisions.unlink()
	for action, why in (("join 0 2", "side between them"), ("join 0 5", "side between them"), ("join 0", "it takes 2 faces"), ("flip 0 0", "side between them"),
			("delete 6", "there is no face 6"), ("delete -1", "isn't an action"), ("move 9 by 0 0 1", "there is no point 9"), ("weld 1", "2 or more points"),
			("face 0 1", "3 or more points"), ("face 0 1 2 3 4", "three or four"), ("face 0 1 4", "there is a face with these corners"), ("turn 0", "no other corner"),
			("weld-near 1", "no two points are that near"), ("delete 0 1 2 3 4 5", "leave no face"), ("extrude 0 by 0 0 0", "it goes nowhere"), ("undo", "nothing to undo"),
			("redo", "nothing to redo"), ('material "gold" to 1 2 3', "no material 'gold'"), ("color 0 to 1 2 256", "isn't an action"), ("dance", "isn't an action"),
			('face 0 1 5 material "blue', "isn't an action"), ("forget 9", "no such line"), ("forget-unfit", "every decision fits"), ("", "isn't an action")):
		code, said = run(satmodel, "--do", action, "--do", "save", path)
		check(f"can't be done: {action}", code == 1 and why in said and not decisions.exists(), f"{code}: {said}")
	code, said = run(satmodel, "--do", "delete 0", path, "--no-decisions")
	check("with --no-decisions", code == 1 and "leaves the model's decisions out" in said, said)
	other = folder / "other.txt"
	both("another file", path, ["delete 0"], ("--decisions", other), other)

	# An animated model, whose file is its first frame's.
	walk = folder / "walk_0.dae"
	for file in (SAMPLES / "walker").iterdir():
		if file.suffix in (".dae", ".png"):
			(folder / file.name).write_bytes(file.read_bytes())
	frames = [a for n in range(1, 8) for a in ("--frame", folder / f"walk_{n}.dae")]
	files, text = both("animated", walk, ["delete 0", "move 5 9 by 0.5 0 0", "extrude 3 out 0.25", "apart 7", "color 1 2 to 10 200 30"], frames, folder / "walk_0.dae.decisions")
	run(satasset, "mesh", walk, folder / "m.c", folder / "m.h", "m", *frames, "--no-decisions")
	check("animated: control", files != [(folder / f).read_bytes() for f in ("m.c", "m.h")])


GRID_VIEW = ["--camera", 0, 0, 10, 10, 60]


def placed(shot, x0, y0, distance, lower=False):
	"""Where a point of the model is in the upper picture, or the lower one, of a window drawn to a file, as --input takes it, seen from
	straight in front: FOV 90 draws 176 dots for the distance's units, the picture's middle the camera's."""
	w, h, rows = png(shot)
	# The panel at the right has a small picture of its own.
	rows = [row[:(w - 420) * 4] for row in rows]
	back = bytes(BACK) + b"\xff"
	inside = [y for y in range(h // 2) if back * 100 in rows[y]]
	# The model may fill some rows between, and the other picture is in the window's lower half.
	first, last = inside[0], inside[-1]
	left = rows[first].index(back * 100) // 4
	times = (last - first + 1) / 224
	if lower: first = next(y for y in range(last + 1, h) if back * 100 in rows[y])
	return lambda x, y, z=0: (f"{left + (176 + (x - x0) * 176 / (distance - z)) * times:.3f}"
		f" {first + (112 - (y - y0) * 176 / (distance - z)) * times:.3f}")


def hand(satmodel, tmp):
	"""The window with a mouse and keys: what they change is what its file then has."""
	folder = tmp / "hand"
	folder.mkdir()
	path, decisions, shot = folder / "grid.obj", folder / "grid.obj.decisions", folder / "shot.png"
	path.write_text(GRID)
	(folder / "grid.mtl").write_text("newmtl red\nKd 1 0 0\nnewmtl blue\nKd 0 0 1\n")

	def window(*inputs, more=()):
		decisions.unlink(missing_ok=True)
		code, said = run(satmodel, *GRID_VIEW, "--shot", shot, "--show", "edit", *more, *[a for i in inputs for a in ("--input", i)], path)
		check(f"window: {inputs}", code == 0, said)
		return decisions.read_text() if decisions.exists() else None

	window()
	at = placed(shot, 10, 10, 60)
	x, y = (float(v) for v in at(20, 0).split())
	times = (float(at(10 + 60 / 176, 10).split()[0]) - float(at(10, 10).split()[0]))

	check("window: join by clicks", window("click " + at(7, 3), "ctrl+click " + at(3, 7), "J", "Ctrl+S") == FIRST + lines((0, 1, 4, 3), "join 1 2 3 4"),
		str(decisions.exists() and decisions.read_text()))
	check("window: undone", window("click " + at(7, 3), "Delete", "Ctrl+Z", "Ctrl+S") is None)
	check("window: a click on nothing", window("click " + at(7, 3), "click " + at(-5, -5), "Delete", "Ctrl+S") is None)
	away = " ".join((at(20, 20, 5), at(24, 24, 5)))
	text = window("click " + at(-5, -5), "drag " + away, "Ctrl+S", more=("--points", "0,2"))
	check("window: a click on nothing leaves no point selected", text is not None and text.count("move") == 1, str(text))
	text = window("drag " + away, "Ctrl+S", more=("--points", "0,8"))
	check("window control: a drag moves the points selected", text is not None and text.count("move") == 2, str(text))
	# Ten dots of the picture to the right and five down.
	text = window(f"drag {x} {y} {x + 10 * times:.1f} {y + 5 * times:.1f}", "Ctrl+S", more=("--points", "0"))
	found = re.fullmatch(re.escape(FIRST) + r"point 1 20 0 0\nmove 1 to (\S+) (\S+) (\S+)\n", text or "")
	ok = found and all(abs(float(a) - b) < 0.05 for a, b in zip(found.groups(), (20 + 10 * 60 / 176, -5 * 60 / 176, 0)))
	check("window: a point dragged", bool(ok), str(text))
	text = window(f"drag {x + 60} {y + 60} {x + 90} {y + 60}", "Ctrl+S", more=("--points", "0"))
	check("window control: a drag from no point turns the model", text is None, str(text))


def picture(path, w, h):
	"""A PNG of one colour a column."""
	def chunk(kind, data):
		return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data))
	row = b"\0" + b"".join(bytes((x % 256, 90, 160)) for x in range(w))
	path.write_bytes(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0))
		+ chunk(b"IDAT", zlib.compress(row * h)) + chunk(b"IEND", b""))


# A quad with a whole picture of 64x32, four flat colours that no dot of the Saturn's picture has: 201 and 57 lose their low
# bits there.
PICTURE_QUAD = """mtllib pic.mtl
v 0 0 0
v 16 0 0
v 16 16 0
v 0 16 0
vt 0 0
vt 1 0
vt 1 1
vt 0 1
usemtl photo
f 1/1 2/2 3/3 4/4
"""
QUARTERS = ((201, 57, 57), (57, 201, 57), (57, 57, 201), (201, 201, 57))


def quarters(path, w, h):
	def chunk(kind, data):
		return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data))
	rows = b"".join(b"\0" + b"".join(bytes(QUARTERS[(x >= w // 2) + 2 * (y >= h // 2)]) for x in range(w)) for y in range(h))
	path.write_bytes(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0))
		+ chunk(b"IDAT", zlib.compress(rows)) + chunk(b"IEND", b""))


def on_picture(shot):
	"""Where a dot of the 64x32 picture is in a window drawn to a file, as --input takes it: the picture is found by its
	colours, its scale by their width and its place by where one colour ends and the next begins."""
	w, h, rows = png(shot)
	first, second, third = (bytes(c) + b"\xff" for c in QUARTERS[:3])
	found = [(x, y) for y in range(h) for x in range(w - 420) if rows[y][x * 4:x * 4 + 4] in (first, second, third)]
	scale = round((max(x for x, _ in found) - min(x for x, _ in found) + 1) / 64)
	row = min(y for _, y in found) + 6 * scale
	middle_x = min(x for x, y in found if y == row and rows[y][x * 4:x * 4 + 4] == second)
	column = min(x for x, _ in found) + 6 * scale
	middle_y = min(y for x, y in found if x == column and rows[y][x * 4:x * 4 + 4] == third)
	return lambda x, y: f"{middle_x + (x - 32) * scale} {middle_y + (y - 16) * scale}"


def pictured(satmodel, satasset, tmp):
	"""A quad's rectangle of its picture, by --do and by a drag on the picture in the window."""
	folder = tmp / "pictured"
	folder.mkdir()
	path, decisions, shot = folder / "pic.obj", folder / "pic.obj.decisions", folder / "shot.png"
	path.write_text(PICTURE_QUAD)
	(folder / "pic.mtl").write_text("newmtl photo\nmap_Kd t.png\nnewmtl red\nKd 1 0 0\n")
	quarters(folder / "t.png", 64, 32)
	points = {4: "0 16 0", 1: "0 0 0", 2: "16 0 0", 3: "16 16 0"}

	def said_lines(corners, tail):
		return ("".join(f"point {n} {points[c]}\n" for n, c in enumerate(corners, 1)) + f'picture 1 2 3 4{tail}\n')

	def files(command):
		code, said = run(*command)
		check(f"picture: {command[1:3]}", code == 0, said)
		return [(folder / f).read_bytes() for f in ("m.c", "m.h")]

	plain = files([satasset, "mesh", path, folder / "m.c", folder / "m.h", "m"])
	for action, want in (
			("picture 0 8 4 16 8", said_lines((1, 2, 3, 4), " at 8 4 16 8")),
			('picture 0 8 4 16 8 material "photo" from 3 mirrored', said_lines((4, 1, 2, 3), ' material "photo" at 8 4 16 8 mirrored'))):
		decisions.unlink(missing_ok=True)
		ours = files([satmodel, "--do", action, "--do", "save", "--export", folder / "m.c", folder / "m.h", "m", path])
		check(f"{action}: its lines", decisions.read_text() == FIRST + want, decisions.read_text())
		check(f"{action}: satasset's bytes", ours == files([satasset, "mesh", path, folder / "m.c", folder / "m.h", "m"]))
		check(f"{action}: changes the model", ours != plain)
	decisions.unlink()
	for action, why in (("picture 0 60 0 8 8", "leaves the 64x32 picture"), ("picture 0 0 0 12 8", "multiple of 8"),
			('picture 0 0 0 8 8 material "red"', "the material 'red' has no picture"), ("picture 1 0 0 8 8", "there is no face 1"),
			("picture 0 0 0 8 8 from 4", "there is no corner 4"), ("picture 0 0 0 8", "isn't an action")):
		code, said = run(satmodel, "--do", action, "--do", "save", path)
		check(f"can't be done: {action}", code == 1 and why in said and not decisions.exists(), f"{code}: {said}")

	def window(*inputs, show="edit,picture"):
		decisions.unlink(missing_ok=True)
		code, said = run(satmodel, "--shot", shot, "--show", show, "--select", "0", *[a for i in inputs for a in ("--input", i)], path)
		check(f"window: {inputs}", code == 0, said)
		return decisions.read_text() if decisions.exists() else None

	window()
	at = on_picture(shot)

	def drag(a, b):
		return f"drag {at(*a)} {at(*b)}"

	# The face's corners are kept as they are on the picture, its upper left the point at 0 16.
	for what, a, b, rect in (("a rectangle", (8, 4), (24, 12), "8 4 16 8"), ("21 dots wide, rounded to 24", (8, 4), (29, 12), "8 4 24 8"),
			("from its lower right", (40, 20), (19, 6), "16 6 24 14"), ("past the picture", (48, 24), (90, 60), "48 24 16 8")):
		text = window(drag(a, b), "Ctrl+S")
		check(f"window: {what}", text == FIRST + said_lines((4, 1, 2, 3), f' material "photo" at {rect}'), str(text))
	check("window: the rectangle undone", window(drag((8, 4), (24, 12)), "Ctrl+Z", "Ctrl+S") is None)
	check("window: a click takes no rectangle", window(f"click {at(20, 10)}", "Ctrl+S") is None)
	check("window control: with no picture shown the drag changes nothing", window(drag((8, 4), (24, 12)), "Ctrl+S", show="edit") is None)


def outlived(satmodel, tmp):
	"""What the window keeps while the model changes under it. A read past the end may go unseen: a build with
	SATURN_MODEL_EDITOR_ASAN stops at it, and is what this is for."""
	folder = tmp / "outlived"
	folder.mkdir()
	(folder / "grid.mtl").write_text("newmtl red\nKd 1 0 0\nnewmtl blue\nKd 0 0 1\n")
	grid, small, large, folded = (folder / f"{n}.obj" for n in ("grid", "small", "large", "folded"))
	grid.write_text(GRID)
	small.write_text("mtllib grid.mtl\nusemtl red\nv 0 0 0\nv 20 0 0\nv 0 20 0\nv 20 20 9\nf 1 2 3\nusemtl blue\nf 2 4 3\n")
	# Two characters of 504x255 are what VDP1 VRAM has, and with the command list before them more: satasset takes the
	# model, and there is no picture of it. Its points are far more than the grid's.
	picture(folder / "large.png", 504, 255)
	picture(folder / "other.png", 504, 255)
	(folder / "large.mtl").write_text("newmtl a\nmap_Kd large.png\nnewmtl b\nmap_Kd other.png\nnewmtl c\nKd 1 1 0\n")
	text = "mtllib large.mtl\nvt 0 0\nvt 1 0\nvt 1 1\nvt 0 1\n"
	for n in range(400):
		x, y = n % 20, n // 20
		text += "".join(f"v {x + a} {y + b} {n % 7}\n" for a, b in ((0, 0), (0.9, 0), (0.9, 0.9), (0, 0.9)))
		corners = [f"{n * 4 + k + 1}/{k + 1}" if n < 2 else str(n * 4 + k + 1) for k in range(4)]
		text += f"usemtl {'ab'[n] if n < 2 else 'c'}\nf {' '.join(corners)}\n"
	large.write_text(text)
	# Squares in a row, seen from their edge, each folded with a corner up: with those corners pulled down the two triangles
	# of each go in one command, while the list on the screen has the ones before.
	text = "mtllib grid.mtl\nusemtl red\n"
	for n in range(6):
		text += f"v {n * 4} 0 0\nv {n * 4 + 3} 0 0\nv {n * 4 + 3} 0 -3\nv {n * 4} 1.5 -3\n"
		text += "f {0} {1} {3}\nf {1} {2} {3}\n".format(*(n * 4 + k for k in range(1, 5)))
	folded.write_text(text)
	shot = folder / "shot.png"

	def drive(what, path, camera, options, *inputs):
		code, said = run(satmodel, "--camera", *camera, "--shot", shot, "--show", "edit", *options, *[a for i in inputs for a in ("--input", i)], path)
		where = [line.strip() for line in said.splitlines() if "ERROR: AddressSanitizer" in line or re.match(r"\s*#[0-3] .*satmodel", line)]
		check(f"window outlived: {what}", code == 0, " | ".join(where) or said[-600:])
		return said

	code, said = run(satmodel, "--draw", shot, large)
	check("window outlived: the large model is converted and not drawn", code == 1 and "VDP1 VRAM" in said and "800 dots" not in said, said[-300:])
	middle = (0, 0, 10, 10, 60)
	run(satmodel, "--camera", *middle, "--shot", shot, "--show", "edit", grid)
	at = placed(shot, 10, 10, 60)
	drive("a held point, and a smaller model", grid, middle, ("--points", "8"), "press " + at(20, 20, 5), "open " + str(small), "release", "click " + at(0, 0))
	drive("a dragged point, and a smaller model", grid, middle, ("--points", "8"), "press " + at(20, 20, 5), "move " + at(15, 15), "open " + str(small),
		"move " + at(12, 12), "release", "click " + at(0, 0))
	# What the release does to the new model: nothing, in either picture. A press and a release that are the new model's own
	# are the control.
	left = folder / "small.obj.decisions"
	for name, there in (("upper", at), ("lower", placed(shot, 10, 10, 60, lower=True))):
		press, over = "press " + there(3, 14), there(5, 5)
		drive(f"a drag of the {name} picture, and another model", grid, middle, (), press, "move " + over, "open " + str(small), "release", "Delete", "Ctrl+S")
		check(f"window outlived: its release does nothing in the {name} picture", not left.exists())
		drive(f"the {name} picture's control", grid, middle, (), press, "release", "open " + str(small), "click " + over, "Delete", "Ctrl+S")
		check(f"window outlived control: a click in the {name} picture does", left.exists())
		left.unlink(missing_ok=True)
	drive("a model with no picture after one that has it", grid, middle, ("--points", "4"), "open " + str(large), "click " + at(3, 3), "press " + at(5, 5),
		"move " + at(9, 9), "release")
	drive("selected faces, and a model with no picture", grid, middle, ("--select", "0"), "open " + str(large), "click " + at(3, 3), "Delete", "Ctrl+Z")
	drive("the same faces, and a smaller model", large, middle, ("--select", "399"), "open " + str(small), "click " + at(3, 3), "Delete", "Ctrl+Z")
	front = (0, 0, 11.5, 0, 16)
	tops = ",".join(str(n * 4 + 3) for n in range(6))
	run(satmodel, "--camera", *front, "--shot", shot, "--show", "edit", folded)
	at = placed(shot, 11.5, 0, 16)
	said = drive("an edit while its list is on the screen", folded, front, ("--points", tops), "drag " + at(8, 1.5, -3) + " " + at(8, 0, -3), "Ctrl+S")
	# The control: the drag did take faces away.
	before, after = (int(re.search(r"(\d+) VDP1 commands", run(satmodel, "--list", folded, *more)[1]).group(1)) for more in (["--no-decisions"], []))
	check("window outlived: the edit leaves fewer faces", after < before, f"{before} and {after}: {said[-300:]}")


def refusals(satmodel, tmp):
	path = str(SAMPLES / "viewer" / "model.obj")
	for what, command, code, words in (
		("no such model", ["--list", str(tmp / "none.obj")], 1, "none.obj"),
		("a frame there isn't", ["--draw", str(tmp / "x.png"), "--frames", "1", path], 1, "no frame 1"),
		("a wrong option", ["--sideways", path], 2, "'--sideways'"),
		("a wrong option of satasset", ["--list", path, "--sideways"], 1, "'--sideways'"),
		("a view of four numbers", ["--draw", "x.png", "--camera", "0", "0", "0", "0", path], 2, "--camera"),
		("lists that aren't a power of two", ["--draw", "x.png", "--lists", "100", path], 2, "--lists"),
		("no model", ["--list"], 2, "no model"),
		("a mark there isn't", ["--shot", "x.png", "--show", "bones", path], 2, "--show"),
		("a folder that isn't there", ["--draw", str(tmp / "no" / "x.png"), path], 1, "cannot write")):
		got, said = run(satmodel, *command)
		check(f"refused: {what}", got == code and words in said, f"{got}: {said}")


def main():
	if len(sys.argv) != 3:
		print(__doc__)
		return 2
	satmodel, satasset = (str(pathlib.Path(a).resolve()) for a in sys.argv[1:])
	with tempfile.TemporaryDirectory() as folder:
		tmp = pathlib.Path(folder)
		exports(satmodel, satasset, tmp)
		costs(satmodel, satasset, tmp)
		kinds(satmodel, tmp)
		pictures(satmodel, tmp)
		window(satmodel, tmp)
		edits(satmodel, satasset, tmp)
		hand(satmodel, tmp)
		pictured(satmodel, satasset, tmp)
		outlived(satmodel, tmp)
		refusals(satmodel, tmp)
	print("satmodel_test: " + ("all checks pass" if failures == 0 else f"{failures} checks fail"))
	return 1 if failures else 0


if __name__ == "__main__":
	sys.exit(main())
