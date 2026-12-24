#!/usr/bin/env python3
"""
Name:         baked.py
Description:  Runs the test disc of the light a model carries (#957, sdk/tests/mic3d/baked.c; the view in baked.h) and
              checks its command list, the Gouraud tables each command names and its frame.
Version:      0.1.0
Created:      24-12-2026
Author:       Sebastian Toyos

The room is here: its faces, its lamps and, worked out by the satasset test's reference (tools/tests/satasset_mesh_light.py,
its own test of a ray and a wall), the light on every corner. The disc draws it twice: from a glTF whose COLOR_0 is that
light, and from an OBJ that satasset lights with the same lamps. Each command is known by where its corners are, and each
of its corners must have the colour the light gives there: CMDCOLR and the table's entry for a face with no picture, the
entry for one with it. In the frame, the dot in the middle of each face that no later one covers must be the mean of its
corners', and the two rooms the same. The master's and the slave's ticks with the light and without are printed, and must
be the same but for a share of TICKS_SLACK. The control, mic3d_baked_control, changes every table's colours in VDP1 VRAM.

    py sdk/tests/mic3d/baked.py <mic3d_baked.cue> [--control] [--frames N] [--out FOLDER] [emulator options]
    py sdk/tests/mic3d/baked.py --make      # writes the two models, their MTL, their picture and the lamps
"""

import argparse
import base64
import json
import math
import re
import struct
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
REPO = HERE.parent.parent.parent
sys.path.insert(0, str(HERE.parent))
sys.path.insert(0, str(REPO / "tools" / "tests"))

import chipcheck
import framecheck
import satasset_mesh_light
import satasset_mesh_optimize

# The program starts near frame 855 (#832), and draws 64 timed lists before the two rooms together.
FRAMES = 1300
NAMES = ("vertex", "lamps")
# The ticks with the light and without it: the same instructions, whose memory the VDP1 and the DMA may hold up.
TICKS_SLACK = 0.02
# A corner's dot against where it is worked out to be: libmic3d keeps whole dots, of an angle in 65536ths of a turn.
CORNER_NEAR = 1.5
SQUARE = 16
COLORS = {"floor": (0.8, 0.75, 0.6), "back": (0.55, 0.65, 0.8), "top": (0.9, 0.5, 0.3), "front": (0.9, 0.5, 0.3),
	"right": (0.9, 0.5, 0.3), "left": (0.9, 0.5, 0.3), "behind": (0.9, 0.5, 0.3)}
AMBIENT = (0.18, 0.18, 0.25)
# Where, colour, reach: one warm over the floor by the wall, one blue by the open corner, low, so the box casts far.
LAMPS = (((-24.0, 34.0, 4.0), (1.0, 0.85, 0.55), 90.0), ((46.0, 22.0, 26.0), (0.25, 0.4, 0.9), 85.0))
PMOD_GOURAUD = 0x0004
CTRL_COMMAND = 0x000F
CTRL_DISTORTED, CTRL_POLYGON = 0x0002, 0x0004


def picture():
	"""16x16 dots: bricks, 5 bits a channel."""
	return [[(26, 26, 24) if y % 8 == 0 or (x + y // 8 * 8) % 16 == 0 else (18 + (x * 7 + y * 3) % 4, 9, 7) for x in range(16)]
		for y in range(16)]


def room():
	"""The faces: (material, corners counterclockwise from the lower left). The wall at the left has the picture."""
	faces = []

	def panel(material, at, columns, rows, size=SQUARE):
		for j in range(rows):
			for i in range(columns):
				faces.append((material, [at(i * size, j * size), at((i + 1) * size, j * size), at((i + 1) * size, (j + 1) * size),
					at(i * size, (j + 1) * size)]))

	panel("floor", lambda u, v: (u - 48, -24, 32 - v), 6, 4)
	panel("back", lambda u, v: (u - 48, v - 24, -32), 6, 3)
	panel("wall", lambda u, v: (-48, v - 24, 32 - u), 4, 3)
	x, y, z, s = 0, -24, -8, 24
	panel("front", lambda u, v: (x + u, y + v, z + s), 1, 1, s)
	panel("right", lambda u, v: (x + s, y + v, z + s - u), 1, 1, s)
	panel("behind", lambda u, v: (x + s - u, y + v, z), 1, 1, s)
	panel("left", lambda u, v: (x, y + v, z + u), 1, 1, s)
	panel("top", lambda u, v: (x + u, y + s, z + s - v), 1, 1, s)
	return faces


def lights():
	"""The light on each corner of each face, in 8 bits a channel, and how many lamps don't reach one for a wall."""
	faces = room()
	walls = [[c[0], c[i], c[i + 1]] for _, c in faces for i in (1, 2)]
	out, dark = [], 0
	for _, corners in faces:
		normal = satasset_mesh_optimize.normal_of(corners)
		mine = []
		for k in range(4):
			light, stopped = satasset_mesh_light.light_at(corners, k, normal, walls, AMBIENT, LAMPS)
			dark += stopped
			mine.append(tuple(int(math.floor(v * 255 + 0.5)) for v in light))
		out.append(mine)
	return out, dark


def make():
	faces = room()
	points = list(dict.fromkeys(p for _, corners in faces for p in corners))
	lines = ["# baked.py --make wrote this: a room (#957)", "mtllib baked.mtl"] + ["v %g %g %g" % p for p in points]
	lines += ["vt 0 0", "vt 1 0", "vt 1 1", "vt 0 1"]
	for n, (material, corners) in enumerate(faces):
		if n == 0 or material != faces[n - 1][0]:
			lines.append("usemtl " + material)
		lines.append("f " + " ".join(f"{points.index(p) + 1}" + (f"/{k + 1}" if material == "wall" else "") for k, p in enumerate(corners)))
	put = lambda name, text: (HERE / name).write_text(text, encoding="utf-8", newline="\n")
	put("baked_lamps.obj", "\n".join(lines) + "\n")
	put("baked.mtl", "".join("newmtl %s\nKd %g %g %g\n" % (n, *c) for n, c in COLORS.items()) + "newmtl wall\nmap_Kd baked.png\n")
	chipcheck.write_png(str(HERE / "baked.png"), picture())
	put("baked_lamps.txt", "# baked.py --make wrote this: the room's lamps (#957; tools/asset/lamps.c says the format)\n"
		+ "ambient %g %g %g\n" % AMBIENT + "".join("lamp %g %g %g  %g %g %g  %g\n" % (*at, *color, reach) for at, color, reach in LAMPS))

	# The glTF: the same faces in triangles, a primitive a material, each corner a vertex with its light.
	light, _ = lights()
	names = list(dict.fromkeys(m for m, _ in faces))
	data, views, accessors, primitives = b"", [], [], []

	def accessor(piece, component, kind, count, **more):
		nonlocal data
		views.append({"buffer": 0, "byteOffset": len(data), "byteLength": len(piece)})
		accessors.append({"bufferView": len(views) - 1, "componentType": component, "count": count, "type": kind, **more})
		data += piece
		return len(accessors) - 1

	for m, name in enumerate(names):
		corners = [(p, light[n][k], k) for n, (material, quad) in enumerate(faces) if material == name for k, p in enumerate(quad)]
		numbers = [q + i for q in range(0, len(corners), 4) for i in (0, 1, 2, 0, 2, 3)]
		place = [v for p, _, _ in corners for v in p]
		attributes = {"POSITION": accessor(struct.pack("<%df" % len(place), *place), 5126, "VEC3", len(corners),
			min=[min(place[k::3]) for k in range(3)], max=[max(place[k::3]) for k in range(3)])}
		attributes["COLOR_0"] = accessor(b"".join(bytes((*c, 255)) for _, c, _ in corners), 5121, "VEC4", len(corners), normalized=True)
		if name == "wall":
			uv = [v for _, _, k in corners for v in ((0, 1), (1, 1), (1, 0), (0, 0))[k]]
			attributes["TEXCOORD_0"] = accessor(struct.pack("<%df" % len(uv), *uv), 5126, "VEC2", len(corners))
		short = struct.pack("<%dH" % len(numbers), *numbers)
		primitives.append({"attributes": attributes, "indices": accessor(short + b"\0" * (-len(short) % 4), 5123, "SCALAR", len(numbers)),
			"material": m})
	materials = [{"name": n, "pbrMetallicRoughness": {"baseColorTexture": {"index": 0}} if n == "wall" else {"baseColorFactor": [*COLORS[n], 1.0]}}
		for n in names]
	gltf = {"asset": {"version": "2.0", "generator": "sdk/tests/mic3d/baked.py --make (#957)"}, "scene": 0,
		"scenes": [{"nodes": [0]}], "nodes": [{"mesh": 0, "name": "room"}], "meshes": [{"primitives": primitives}],
		"materials": materials, "textures": [{"source": 0}], "images": [{"uri": "baked.png"}], "accessors": accessors,
		"bufferViews": views, "buffers": [{"byteLength": len(data),
			"uri": "data:application/octet-stream;base64," + base64.b64encode(data).decode("ascii")}]}
	put("baked_vertex.gltf", json.dumps(gltf, indent="\t") + "\n")


def read_header(path):
	return {name: int(value.removesuffix("UL"), 0) for name, value in
		re.findall(r"^#define\s+(BAKED_\w+)\s+(-?(?:0x[0-9A-Fa-f]+|\d+)(?:UL)?)\s*$", path.read_text(encoding="utf-8"), re.M)}


def channels(word):
	return (word & 31, word >> 5 & 31, word >> 10 & 31)


def expected():
	"""For each face with a side to the camera: its material, its corners and, on each, the colour the VDP1 must have there,
	or the table's entry when it has the picture."""
	dots = [d for row in picture() for d in row]
	mean = [sum(d[k] for d in dots) / len(dots) for k in range(3)]
	light, _ = lights()
	out = []
	for (material, corners), mine in zip(room(), light):
		if material == "wall":
			want = [tuple(max(16 + math.floor(m * (c / 255 - 1) + 0.5), 0) for m, c in zip(mean, l)) for l in mine]
		else:
			want = [satasset_mesh_light.words([a * c / 255 for a, c in zip(COLORS[material], l)]) for l in mine]
		out.append((material, corners, want))
	return out


def seen(p, h, m):
	"""Where a point of the room is on the screen, from its centre, as baked.c turns it."""
	a, b = math.radians(h["BAKED_TURN_X"]), math.radians(h["BAKED_TURN_Y"])
	x, z = p[0] * math.cos(b) + p[2] * math.sin(b), -p[0] * math.sin(b) + p[2] * math.cos(b)
	return (x + (h["BAKED_X"] if m else -h["BAKED_X"]), -(p[1] * math.cos(a) - z * math.sin(a)) + h["BAKED_Y"])


def inside(corners, x, y, room_for):
	"""Whether a dot is in a convex quad, or as near as room_for dots of it."""
	signs = []
	for k in range(4):
		(ax, ay), (bx, by) = corners[k], corners[(k + 1) % 4]
		signs.append(((bx - ax) * (y - ay) - (by - ay) * (x - ax)) / max(math.hypot(bx - ax, by - ay), 1e-9))
	return all(s >= -room_for for s in signs) or all(s <= room_for for s in signs)


def check(run, cue, h, frames, folder):
	dump = folder / (cue.stem + "-dump")
	dump.mkdir(parents=True, exist_ok=True)
	png = folder / (cue.stem + ".png")
	code, lines, stderr = framecheck.run_emulator(run, cue, frames, png, None, dump)
	if code != 0:
		return [f"{run.kind}: exit {code}\n" + "\n".join(lines) + stderr[-2000:]], ""
	record = struct.unpack_from(f">{1 + h['BAKED_MODELS'] * h['BAKED_ROW_WORDS']}I", (dump / "vdp2-vram.bin").read_bytes(),
		h["BAKED_RECORD_OFFSET"])
	if record[0] != h["BAKED_DONE"]:
		return [f"not done in {frames} frames"], ""
	vram = (dump / "vdp1-vram.bin").read_bytes()
	order, broken = chipcheck.walk_list(vram)
	if broken:
		return [broken], ""

	fails, faces, drawn = [], expected(), []
	screens = [[[seen(p, h, m) for p in corners] for _, corners, _ in faces] for m in range(h["BAKED_MODELS"])]
	corners_seen = [set() for _ in screens]
	for table, on in order:
		word = lambda name: chipcheck.table_word(vram, table, name)
		# Without an RGB colour a polygon isn't of the rooms: Janus's, which clears a part of the frame (vdp1_env_set).
		if not on or word("CTRL") & CTRL_COMMAND not in (CTRL_DISTORTED, CTRL_POLYGON) or not word("COLR") | word("SRCA"):
			continue
		sprite = word("CTRL") & CTRL_COMMAND == CTRL_DISTORTED
		vertices = [(chipcheck.table_sword(vram, table, "X" + k), chipcheck.table_sword(vram, table, "Y" + k)) for k in "ABCD"]
		m = int(sum(x for x, _ in vertices) > 0)
		if word("PMOD") & PMOD_GOURAUD:
			at = word("GRDA") * 8
			base = h["BAKED_VRAM"] + m * h["BAKED_VRAM_STRIDE"] + h["BAKED_VRAM_GOURAUDS"]
			if not base <= at < base + 8 * record[1 + m * h["BAKED_ROW_WORDS"] + 1]:
				fails.append(f"table {table}: CMDGRDA is at {at:05X}, out of its model's tables")
				continue
			entries = [channels(struct.unpack_from(">H", vram, at + 2 * k)[0]) for k in range(4)]
		else:
			entries = [(16, 16, 16)] * 4
		color = (16, 16, 16) if sprite else channels(word("COLR"))
		got = [tuple(c + e - 16 for c, e in zip(color, entry)) for entry in entries]
		# The faces of one material are in one plane: every corner of the command is some corner of theirs.
		best = None
		for material in dict.fromkeys(f[0] for f in faces):
			if (material == "wall") != sprite:
				continue
			wrong = []
			for k, (x, y) in enumerate(vertices):
				here = [(n, j) for n, f in enumerate(faces) if f[0] == material for j in range(4)
					if abs(screens[m][n][j][0] - x) <= CORNER_NEAR and abs(screens[m][n][j][1] - y) <= CORNER_NEAR]
				if not here:
					break
				if not any(faces[n][2][j] == got[k] for n, j in here):
					wrong.append(f"{'ABCD'[k]} is {got[k]}, the light gives {faces[here[0][0]][2][here[0][1]]}")
				else:
					corners_seen[m] |= {(material, faces[n][1][j]) for n, j in here if faces[n][2][j] == got[k]}
			else:
				if best is None or len(wrong) < len(best[1]):
					best = (material, wrong)
		if best is None:
			fails.append(f"table {table}: {vertices} are no face's corners")
		elif best[1]:
			fails.append(f"table {table}, {best[0]} of the {NAMES[m]} room: {best[1][0]}")
		drawn.append((m, sprite, vertices, got))

	count = [sum(d[0] == m for d in drawn) for m in range(2)]
	rows = [record[1 + m * h["BAKED_ROW_WORDS"]:][:h["BAKED_ROW_WORDS"]] for m in range(2)]
	# Lights in the list that aren't there would pass by their absence: every corner a side to the camera has must be seen,
	# but for the ones a merge took off, where the light doesn't change.
	for m in range(2):
		if len(corners_seen[m]) < 60:
			fails.append(f"{NAMES[m]}: only {len(corners_seen[m])} of the room's corners in the list")

	# The frame.
	width, height, rgba = framecheck.read_rgba(str(png))
	at = lambda x, y: tuple(v >> 3 for v in rgba[((y + height // 2) * width + x + width // 2) * 4:][:3])
	middles = 0
	for n, (m, sprite, vertices, got) in enumerate(drawn):
		x, y = (round(sum(v[k] for v in vertices) / 4) for k in range(2))
		if sprite or not inside(vertices, x, y, -2) or any(inside(v, x, y, 2) for _, _, v, _ in drawn[n + 1:]):
			continue
		middles += 1
		want = [sum(c[k] for c in got) / 4 for k in range(3)]
		if any(abs(a - b) > 1.5 for a, b in zip(at(x, y), want)):
			fails.append(f"the frame at {x}, {y} is {at(x, y)}, the middle of a face of {want}")
	if middles < 60:
		fails.append(f"only {middles} faces' middles are in sight")
	apart = lit = 0
	# From under the disc's text, eight rows of eight dots.
	for y in range(64 - height // 2, 100):
		for x in range(-h["BAKED_X"] - 70, -h["BAKED_X"] + 70):
			a, b = at(x, y), at(x + 2 * h["BAKED_X"], y)
			lit += a != (0, 0, 0)
			apart += any(abs(p - q) > 1 for p, q in zip(a, b))
	if apart or lit < 7000:
		fails.append(f"{apart} of {lit} dots of the two rooms are apart")

	text = []
	for name, row, commands in zip(NAMES, rows, count):
		_, tables, *t = row
		text.append(f"{name}: {commands} commands, {tables} tables, ticks lit and plain master {t[0]} {t[1]}, slave {t[2]} {t[3]}, VDP1 {t[4]} {t[5]}")
		for who, a, b in (("master", *t[0:2]), ("slave", *t[2:4])):
			if min(a, b) == 0 or abs(a - b) > TICKS_SLACK * b:
				fails.append(f"{name}: the {who} takes {a} ticks with the light and {b} without")
	return fails, "; ".join(text) + f"; {middles} middles"


def main():
	parser = argparse.ArgumentParser(description="A model that carries its light, in its list, its tables and its frame.")
	parser.add_argument("cue", nargs="?", help="mic3d_baked's .cue file")
	parser.add_argument("--make", action="store_true", help="write the models, their picture and the lamps beside this script")
	parser.add_argument("--control", action="store_true", help="the disc is the control: it must fail")
	parser.add_argument("--frames", type=int, default=FRAMES)
	parser.add_argument("--out", metavar="FOLDER", help="run in this folder and keep it")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()
	if args.make:
		make()
		return 0
	if not args.cue:
		parser.error("the disc's .cue file")
	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(f"baked: {e}")
		return 2
	print(f"emulator: {run}")
	cue = Path(args.cue).resolve()
	if not cue.is_file():
		print(f"not found: {cue}")
		return 2
	with tempfile.TemporaryDirectory(prefix="janus-baked-") as tmp:
		folder = Path(args.out).resolve() if args.out else Path(tmp)
		folder.mkdir(parents=True, exist_ok=True)
		fails, text = check(run, cue, read_header(HERE / "baked.h"), args.frames, folder)
	# The control must fail for its colours, not for a list that isn't there.
	good = any("the light gives" in f for f in fails) if args.control else not fails
	print(f"{'ok' if good else 'FAIL'} {cue.stem}{' (control, it must fail)' if args.control else ''}: {text}")
	for fail in fails[:12]:
		print(f"     {fail}")
	if len(fails) > 12:
		print(f"     and {len(fails) - 12} more")
	return 0 if good else 1


if __name__ == "__main__":
	sys.exit(main())
