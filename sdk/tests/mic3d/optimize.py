#!/usr/bin/env python3
"""
Name:         optimize.py
Description:  Runs the test disc of satasset's --optimize (#699, sdk/tests/mic3d/optimize.c; the poses and places in
              optimize.h) and checks its frame: one model from its quads, a command each, above the same one from its
              triangles in a textured glTF, paired and merged, in four poses.
Version:      0.1.0
Created:      24-12-2026
Author:       Sebastian Toyos

The two rows must be the same picture. An edge that a merge made one, of what were several, goes from end to end and not
through each corner rounded to its dot, which may move it one dot; and on the edge two sides share, which both draw, the
one drawn last is seen, one dot more. So every dot must have its side's material in the other picture within two dots, both
ways, and the background within one, so a hole is a fault. Where both show the textured sides, which aren't merged, a dot
that isn't the same must be one of the edge between two squares: its colour is beside it in the other picture. The commands
must be fewer. The control, mic3d_optimize_control, lacks one face of the second
model and passes only when it fails.

    py sdk/tests/mic3d/optimize.py <mic3d_optimize.cue> [--control] [--frames N] [--out FOLDER] [emulator options]
    py sdk/tests/mic3d/optimize.py --make      # writes the two models, their MTL and picture
"""

import argparse
import base64
import json
import re
import struct
import sys
import tempfile
from pathlib import Path

# framecheck and chipcheck are in sdk/tests, one folder up from this script.
sys.path.insert(0, str(Path(__file__).resolve().parent.parent))

import chipcheck
import framecheck

HERE = Path(__file__).resolve().parent
# The program starts near frame 855 (#832), and draws 32 timed lists before the two rows together.
FRAMES = 1300
NAMES = ("quads", "optimized")
SIDE = 20
COLORS = {"front": (0.9, 0.3, 0.2), "back": (0.2, 0.7, 0.3), "top": (0.9, 0.8, 0.2), "bottom": (0.5, 0.3, 0.8)}
WIDTH, HEIGHT = 32, 16


def picture():
	"""32x16 dots: bricks on the left half, a target on the right, 5 bits a channel."""
	rows = []
	for y in range(HEIGHT):
		left = [(28, 28, 28) if y % 4 == 0 or (x + y // 4 * 4) % 8 == 0 else (20, 8 + x % 5, 4) for x in range(16)]
		right = [(4, 6 + 2 * min(x, y, 15 - x, 15 - y), 28 - 2 * min(x, y, 15 - x, 15 - y)) for x in range(16)]
		rows.append(left + right)
	return rows


def model():
	"""The box's quads: (material, its corners from the lower left counterclockwise, the picture's rectangle or None). Its
	front is 4 by 4 squares, its back 2 by 3, its top 3 by 2, its bottom one, and its sides 2 by 2
	squares of the picture: the edges between them have other corners on each side."""
	s = SIDE
	quads = []

	def panel(material, at, columns, rows, rectangles=None):
		lerp = lambda i, n: -s + 2 * s * i / n
		for j in range(rows):
			for i in range(columns):
				x0, x1, y0, y1 = lerp(i, columns), lerp(i + 1, columns), lerp(j, rows), lerp(j + 1, rows)
				quads.append((material, [at(x0, y0), at(x1, y0), at(x1, y1), at(x0, y1)],
					rectangles[(i + j) % len(rectangles)] if rectangles else None))

	panel("front", lambda x, y: (x, y, s), 4, 4)
	panel("back", lambda x, y: (-x, y, -s), 2, 3)
	panel("top", lambda x, y: (x, s, -y), 3, 2)
	panel("wall", lambda x, y: (s, y, -x), 2, 2, [(0, 0, 16, 16), (16, 0, 16, 16)])
	panel("wall", lambda x, y: (-s, y, x), 2, 2, [(16, 0, 16, 16), (0, 0, 16, 16)])
	quads.append(("bottom", [(-s, -s, -s), (s, -s, -s), (s, -s, s), (-s, -s, s)], None))
	return quads


def make():
	quads = model()
	lines = ["# optimize.py --make wrote this: a box in squares (#699)", "mtllib optimize.mtl"]
	points = list(dict.fromkeys(p for _, corners, _ in quads for p in corners))
	lines += ["v %.9g %.9g %.9g" % p for p in points]
	places = []
	for _, _, rectangle in quads:
		if rectangle:
			x, y, w, h = rectangle
			places.append([(x / WIDTH, 1 - (y + h) / HEIGHT), ((x + w) / WIDTH, 1 - (y + h) / HEIGHT),
				((x + w) / WIDTH, 1 - y / HEIGHT), (x / WIDTH, 1 - y / HEIGHT)])
	lines += ["vt %.9g %.9g" % t for place in places for t in place]
	textured = 0
	for k, (material, corners, rectangle) in enumerate(quads):
		if k == 0 or material != quads[k - 1][0]:
			lines.append("usemtl " + material)
		numbers = [points.index(p) + 1 for p in corners]
		if rectangle:
			lines.append("f " + " ".join("%d/%d" % (n, textured * 4 + i + 1) for i, n in enumerate(numbers)))
			textured += 1
		else:
			lines.append("f " + " ".join(map(str, numbers)))
	(HERE / "optimize_quads.obj").write_text("\n".join(lines) + "\n", encoding="utf-8", newline="\n")
	mtl = "".join("newmtl %s\nKd %g %g %g\n" % (name, *rgb) for name, rgb in COLORS.items())
	(HERE / "optimize.mtl").write_text(mtl + "newmtl wall\nmap_Kd optimize.png\n", encoding="utf-8", newline="\n")
	chipcheck.write_png(str(HERE / "optimize.png"), picture())

	# The same in triangles, each square by one diagonal or the other, a primitive a material.
	names = [*COLORS, "wall"]
	data = b""
	views, accessors, primitives = [], [], []

	def accessor(values, size, kind):
		nonlocal data
		views.append({"buffer": 0, "byteOffset": len(data), "byteLength": 4 * len(values)})
		more = {"min": [min(values[k::3]) for k in range(3)], "max": [max(values[k::3]) for k in range(3)]} if size == 3 else {}
		accessors.append({"bufferView": len(views) - 1, "componentType": 5126, "count": len(values) // size, "type": kind, **more})
		data += struct.pack("<%df" % len(values), *values)
		return len(accessors) - 1

	for m, name in enumerate(names):
		position, coords = [], []
		for k, (material, corners, rectangle) in enumerate(quads):
			if material != name:
				continue
			for triangle in ((0, 1, 2), (0, 2, 3)) if k % 3 else ((0, 1, 3), (1, 2, 3)):
				for i in triangle:
					position += [float(v) for v in corners[i]]
					if rectangle:
						x, y, w, h = rectangle
						coords += [(x + w * (i in (1, 2))) / WIDTH, (y + h * (i in (0, 1))) / HEIGHT]
		attributes = {"POSITION": accessor(position, 3, "VEC3")}
		if coords:
			attributes["TEXCOORD_0"] = accessor(coords, 2, "VEC2")
		primitives.append({"attributes": attributes, "material": m})
	materials = [{"name": name, "pbrMetallicRoughness": {"baseColorFactor": [*rgb, 1.0]}} for name, rgb in COLORS.items()]
	materials.append({"name": "wall", "pbrMetallicRoughness": {"baseColorTexture": {"index": 0}}})
	gltf = {"asset": {"version": "2.0", "generator": "sdk/tests/mic3d/optimize.py --make (#699)"}, "scene": 0,
		"scenes": [{"nodes": [0]}], "nodes": [{"mesh": 0, "name": "box"}], "meshes": [{"primitives": primitives}],
		"materials": materials, "textures": [{"source": 0}], "images": [{"uri": "optimize.png"}], "accessors": accessors,
		"bufferViews": views, "buffers": [{"byteLength": len(data),
			"uri": "data:application/octet-stream;base64," + base64.b64encode(data).decode("ascii")}]}
	(HERE / "optimize_triangles.gltf").write_text(json.dumps(gltf, indent="\t") + "\n", encoding="utf-8", newline="\n")


def read_header(path):
	return {name: int(value.removesuffix("UL"), 0) for name, value in
		re.findall(r"^#define\s+(OPTIMIZE_\w+)\s+(-?(?:0x[0-9A-Fa-f]+|\d+)(?:UL)?)\s*$", path.read_text(encoding="utf-8"), re.M)}


def material_of(dot, back):
	"""What a dot of the frame, 8 bits a channel, shows, with its colour."""
	if dot == back:
		return ("back", dot)
	flat = {tuple(int(c * 255 + 0.5) >> 3 for c in rgb): name for name, rgb in COLORS.items()}
	return (flat.get(tuple(v >> 3 for v in dot[:3]), "wall"), dot)


def near(picture, x, y, reach, value, k):
	"""Whether the picture has a dot whose part k is value within reach dots of a place."""
	return any(d[k] == value for row in picture[max(y - reach, 0):y + reach + 1] for d in row[max(x - reach, 0):x + reach + 1])


def moved(a, b, width, height):
	"""The dots of picture a that aren't in b where they may be, and how many aren't at their place."""
	lost, off = [], 0
	for y in range(height):
		for x in range(width):
			(material, colour), there = a[y][x], b[y][x]
			if there == a[y][x]:
				continue
			off += 1
			if there[0] == material:
				found = near(b, x, y, 1, colour, 1)
			else:
				found = near(b, x, y, 1 if "back" in (material, there[0]) else 2, material, 0)
			if not found:
				lost.append((x, y))
	return lost, off


def check(run, cue, h, frames, folder):
	dump = folder / (cue.stem + "-dump")
	dump.mkdir(parents=True, exist_ok=True)
	png = folder / (cue.stem + ".png")
	code, lines, stderr = framecheck.run_emulator(run, cue, frames, png, None, dump)
	if code != 0:
		return [f"{run.kind}: exit {code}\n" + "\n".join(lines) + stderr[-2000:]], ""
	words = h["OPTIMIZE_ROW_WORDS"]
	record = struct.unpack_from(f">{1 + h['OPTIMIZE_MODELS'] * words}I", (dump / "vdp2-vram.bin").read_bytes(),
		h["OPTIMIZE_RECORD_OFFSET"])
	if record[0] != h["OPTIMIZE_DONE"]:
		return [f"not done in {frames} frames"], ""
	order, broken = chipcheck.walk_list((dump / "vdp1-vram.bin").read_bytes())
	if broken:
		return [broken], ""
	rows = [record[1 + m * words:][:words] for m in range(h["OPTIMIZE_MODELS"])]
	fails = []

	width, _, rgba = framecheck.read_rgba(str(png))
	back = tuple(rgba[-4:])
	total = 0
	for p in range(h["OPTIMIZE_POSES"]):
		boxes = []
		for m in range(h["OPTIMIZE_MODELS"]):
			x0 = h["OPTIMIZE_SCREEN_WIDTH"] // 2 + h["OPTIMIZE_FIRST_X"] + p * h["OPTIMIZE_STRIDE_X"] - h["OPTIMIZE_BOX_WIDTH"] // 2
			y0 = h["OPTIMIZE_SCREEN_HEIGHT"] // 2 + h["OPTIMIZE_FIRST_Y"] + m * h["OPTIMIZE_STRIDE_Y"] - h["OPTIMIZE_BOX_HEIGHT"] // 2
			boxes.append([[material_of(tuple(rgba[(y * width + x) * 4:(y * width + x) * 4 + 4]), back) for x in range(x0, x0 + h["OPTIMIZE_BOX_WIDTH"])]
				for y in range(y0, y0 + h["OPTIMIZE_BOX_HEIGHT"])])
		drawn = sum(dot[0] != "back" for row in boxes[0] for dot in row)
		if drawn < 1500:
			fails.append(f"pose {p}: the quads' picture has {drawn} dots")
		size = h["OPTIMIZE_BOX_WIDTH"], h["OPTIMIZE_BOX_HEIGHT"]
		for a, b, name in ((boxes[0], boxes[1], "the quads'"), (boxes[1], boxes[0], "the optimized model's")):
			lost, off = moved(a, b, *size)
			total += off
			if lost:
				fails.append(f"pose {p}: {len(lost)} dots of {name} picture aren't in the other where they may be, the first at {lost[0]}")
	if not rows[1][0] < rows[0][0]:
		fails.append(f"{rows[1][0]} commands, not fewer than {rows[0][0]}")
	text = "; ".join(f"{name}: {row[0]} commands, master {row[1]} counts, VDP1 {row[2]}" for name, row in zip(NAMES, rows))
	return fails, f"{text}; {total // 2} dots of an edge moved, {len(order)} tables"


def main():
	parser = argparse.ArgumentParser(description="satasset's --optimize: the same picture in fewer commands.")
	parser.add_argument("cue", nargs="?", help="mic3d_optimize's .cue file")
	parser.add_argument("--make", action="store_true", help="write the models and their picture beside this script")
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
		print(f"optimize: {e}")
		return 2
	print(f"emulator: {run}")
	cue = Path(args.cue).resolve()
	if not cue.is_file():
		print(f"not found: {cue}")
		return 2
	with tempfile.TemporaryDirectory(prefix="janus-optimize-") as tmp:
		folder = Path(args.out).resolve() if args.out else Path(tmp)
		folder.mkdir(parents=True, exist_ok=True)
		fails, text = check(run, cue, read_header(HERE / "optimize.h"), args.frames, folder)
	good = bool(fails) if args.control else not fails
	print(f"{'ok' if good else 'FAIL'} {cue.stem}{' (control, it must fail)' if args.control else ''}: {text}")
	for fail in fails:
		print(f"     {fail}")
	return 0 if good else 1


if __name__ == "__main__":
	sys.exit(main())
