#!/usr/bin/env python3
"""
Name:         reduce.py
Description:  Runs the test disc of the levels of detail satasset makes (#1015, sdk/tests/mic3d/reduce.c; the sizes and
              places in reduce.h) and checks what it draws: a cask of staves, hoops and two lids, whole above and by the
              level that takes its place at that size below, at the three sizes where one does. And that a build that asks
              for a level the model can't get to fails, and says how far it can.
Version:      0.1.0
Created:      24-12-2026
Author:       Sebastian Toyos

A level takes its place where it is LEVEL_ERROR dots off the model. So every dot of either picture must have its material in
the other within that many dots and what drawing in dots adds (DRAWN): the outline, the hoops and the lids are where they
were. The staves are red, the hoops blue and the lids green, so a dot says its material whatever its light. Every face of a level must be drawn with what one of the model's is, its character, flip
and colour mode, each no more times than the model has it. The level is picked half a dot over and under each size. The
control, mic3d_reduce_control, draws the last level at every size and passes only when it fails.

    py sdk/tests/mic3d/reduce.py <mic3d_reduce.cue> [--control] [--build FOLDER] [--frames N] [--out FOLDER] [emulator options]
    py sdk/tests/mic3d/reduce.py --make      # writes the model, its MTL, its lamps and its pictures
"""

import argparse
import collections
import math
import re
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

# framecheck and chipcheck are in sdk/tests, one folder up from this script.
sys.path.insert(0, str(Path(__file__).resolve().parent.parent))

import chipcheck
import framecheck

HERE = Path(__file__).resolve().parent
# The program starts near frame 855 (#832).
FRAMES = 1100
AROUND, ROWS = 24, 12
RADIUS, BULGE, HEIGHT = 9.0, 2.5, 26.0
HOOPS = (1, 5, 6, 10)
LID = (0.2, 0.9, 0.3)
SIDE = 16
LAMPS = "ambient 0.55 0.55 0.55\nlamp -30 40 30 0.8 0.8 0.8 120\n"
# The target whose count the model can't get to, and what satasset says.
UNREACHED = "mic3d_reduce_unreached"
SAYS = re.compile(r"a level of 1 faces can't be reached: (\d+) is the fewest the model can be left with")
# CMDPMOD's Gouraud shading (ST-013-R3 p. 92): which faces need a table is the light's.
PMOD_GOURAUD = 0x0004
NO_CHARACTER = 0xFFFF
# How far apart the same edge may be in the two pictures, besides the level's distance: its corners go to a whole dot, so up
# to one across and one down apart, and the VDP1 draws the dots of a face's edges too, on either side, one each way more.
DRAWN = 2 * math.sqrt(2)


def staves():
	"""16x16 dots of two staves, red over the others, 5 bits a channel."""
	return [[(12, 4, 2) if x % 8 == 0 else (22 + (x * 3 + y * 5) % 6, 12 + (x + y * 3) % 3, 6) for x in range(SIDE)] for y in range(SIDE)]


def hoop():
	"""16x16 dots of a hoop and its rivet, blue over the others."""
	return [[(18, 19, 28) if 5 <= x <= 9 and 5 <= y <= 9 else (8, 10, 20 + (y % 4)) for x in range(SIDE)] for y in range(SIDE)]


PICTURES = {"staves": staves, "hoop": hoop}


def cask():
	"""The points, and the faces: (material, the corners' numbers)."""
	points = []
	for j in range(ROWS + 1):
		up = j / ROWS
		r = RADIUS + BULGE * math.sin(math.pi * up)
		points += [(round(r * math.cos(2 * math.pi * i / AROUND), 4), round(HEIGHT * (up - 0.5), 4),
			round(-r * math.sin(2 * math.pi * i / AROUND), 4)) for i in range(AROUND)]
	at = lambda i, j: j * AROUND + i % AROUND
	faces = [("hoop" if j in HOOPS else "staves", (at(i, j), at(i + 1, j), at(i + 1, j + 1), at(i, j + 1)))
		for j in range(ROWS) for i in range(AROUND)]
	for j, turn in ((ROWS, 1), (0, -1)):
		inner = len(points)
		points += [(round(points[at(i, j)][0] / 2, 4), points[at(i, j)][1], round(points[at(i, j)][2] / 2, 4)) for i in range(AROUND)]
		points.append((0.0, points[at(0, j)][1], 0.0))
		for i in range(AROUND):
			n = (i + 1) % AROUND
			faces.append(("lid", (at(i, j), at(n, j), inner + n, inner + i)[::turn]))
			faces.append(("lid", (inner + i, inner + n, inner + AROUND)[::turn]))
	return points, faces


def make():
	points, faces = cask()
	lines = ["# reduce.py --make wrote this: a cask (#1015)", "mtllib reduce_cask.mtl"] + ["v %g %g %g" % p for p in points]
	lines += ["vt 0 0", "vt 1 0", "vt 1 1", "vt 0 1"]
	for n, (material, corners) in enumerate(faces):
		if n == 0 or material != faces[n - 1][0]:
			lines.append("usemtl " + material)
		lines.append("f " + " ".join(f"{c + 1}/{k + 1}" if material in PICTURES else str(c + 1) for k, c in enumerate(corners)))
	put = lambda name, text: (HERE / name).write_text(text, encoding="utf-8", newline="\n")
	put("reduce_cask.obj", "\n".join(lines) + "\n")
	put("reduce_cask.mtl", "newmtl lid\nKd %g %g %g\n" % LID + "".join(f"newmtl {n}\nmap_Kd reduce_{n}.png\n" for n in PICTURES))
	put("reduce_cask.txt", "# reduce.py --make wrote this: the cask's light (#1015)\n" + LAMPS)
	for name, dots in PICTURES.items():
		chipcheck.write_png(str(HERE / f"reduce_{name}.png"), dots())


def read_header(path):
	return {name: int(value.removesuffix("UL"), 0) for name, value in
		re.findall(r"^#define\s+(REDUCE_\w+)\s+(-?(?:0x[0-9A-Fa-f]+|\d+)(?:UL)?)\s*$", path.read_text(encoding="utf-8"), re.M)}


def material_of(dot, back):
	if dot == back:
		return None
	return ("staves", "lid", "hoop")[max(range(3), key=lambda k: dot[k])]


def lost(a, b, reach):
	"""The dots of picture a, places to materials, whose material b hasn't within reach dots, and how far the farthest is."""
	by = collections.defaultdict(set)
	for place, material in b.items():
		by[material].add(place)
	look = range(-round(3 * reach), round(3 * reach) + 1)
	ring = sorted((x * x + y * y, x, y) for x in look for y in look)
	out, farthest = [], 0.0
	for (x, y), material in a.items():
		far = next((d for d, i, j in ring if (x + i, y + j) in by[material]), math.inf)
		farthest = max(farthest, math.sqrt(far))
		if far > reach * reach:
			out.append((x, y))
	return out, farthest


def check(run, cue, h, frames, folder):
	dump = folder / (cue.stem + "-dump")
	dump.mkdir(parents=True, exist_ok=True)
	png = folder / (cue.stem + ".png")
	code, lines, stderr = framecheck.run_emulator(run, cue, frames, png, None, dump)
	if code != 0:
		return [f"{run.kind}: exit {code}\n" + "\n".join(lines) + stderr[-2000:]], ""
	levels, words = h["REDUCE_LEVELS"], h["REDUCE_ROW_WORDS"]
	vram = (dump / "vdp2-vram.bin").read_bytes()
	record = lambda first, count: struct.unpack_from(f">{count}I", vram, h["REDUCE_RECORD_OFFSET"] + first * 4)
	done, radius = record(0, h["REDUCE_RECORD_WORDS"])
	if done != h["REDUCE_DONE"]:
		return [f"not done in {frames} frames"], ""
	rows = [record(h["REDUCE_RECORD_WORDS"] + l * words, words) for l in range(levels)]
	fails = []

	points, faces = cask()
	if radius / 65536 < max(math.dist(p, (0, 0, 0)) for p in points) - 0.01:
		fails.append(f"the model's radius is {radius / 65536}")
	for l, (_, _, _, over, under, _, _) in enumerate(rows):
		if (over, under) != ((l - 1, l) if l else (levels, levels)):
			fails.append(f"level {l}: {over} half a dot over its size and {under} half a dot under")

	# Each level's attributes, a face each, against the model's.
	first = h["REDUCE_RECORD_WORDS"] + levels * words
	looks = []
	for row in rows:
		pairs = record(first, row[1] * 2)
		first += row[1] * 2
		looks.append(collections.Counter((a >> 16, a & 0xFFFF & ~PMOD_GOURAUD, b >> 16 if b & 0xFFFF != NO_CHARACTER else None, b & 0xFFFF)
			for a, b in zip(pairs[::2], pairs[1::2])))
	for l, look in enumerate(looks[1:], 1):
		if look - looks[0]:
			fails.append(f"level {l}: faces drawn as none of the model's: {list((look - looks[0]).items())[:3]}")

	width, _, rgba = framecheck.read_rgba(str(png))
	back = tuple(rgba[-4:])
	pairs = []
	for p in range(levels - 1):
		boxes = []
		for row in range(2):
			x0 = h["REDUCE_SCREEN_WIDTH"] // 2 + h["REDUCE_FIRST_X"] + p * h["REDUCE_STRIDE_X"] - h["REDUCE_BOX"] // 2
			y0 = h["REDUCE_SCREEN_HEIGHT"] // 2 + h["REDUCE_FIRST_Y"] + row * h["REDUCE_STRIDE_Y"] - h["REDUCE_BOX"] // 2
			dots = {(x, y): material_of(tuple(rgba[((y0 + y) * width + x0 + x) * 4:][:4]), back)
				for y in range(h["REDUCE_BOX"]) for x in range(h["REDUCE_BOX"])}
			boxes.append({place: material for place, material in dots.items() if material})
		size = rows[p][0]
		# The cask fills more than a third of the square round its sphere.
		if len(boxes[0]) < size * size / 3 or len(set(boxes[0].values())) != 3:
			fails.append(f"the whole model at {size} dots shows {len(boxes[0])} dots of {sorted(set(boxes[0].values()))}")
			continue
		far = []
		for a, b, name in ((*boxes, "the whole model's"), (*boxes[::-1], "the level's")):
			gone, farthest = lost(a, b, h["REDUCE_ERROR"] + DRAWN)
			far.append(farthest)
			if gone:
				fails.append(f"level {p + 1}: {len(gone)} dots of {name} aren't in the other within {h['REDUCE_ERROR'] + DRAWN:.1f}, the first at {gone[0]}")
		pairs.append(max(far))
	text = "; ".join(f"level {l}: {row[1]} faces, {row[2]} points, {row[5]} commands, {row[6]} counts" + (f", under {rows[l - 1][0]} dots" if l else "")
		for l, row in enumerate(rows))
	return fails, text + "; farthest dots " + ", ".join(f"{p:.1f}" for p in pairs)


def unreached(folder):
	"""The build that asks for one face must fail, saying the fewest."""
	entries = dict(re.findall(r"^(\w+):\w+=(.*)$", (folder / "CMakeCache.txt").read_text(encoding="utf-8"), re.M))
	r = subprocess.run([entries["CMAKE_COMMAND"], "--build", str(folder), "--target", UNREACHED], capture_output=True, text=True)
	said = SAYS.search(r.stdout + r.stderr)
	if r.returncode == 0 or not said:
		return f"the build of {UNREACHED}: exit {r.returncode}, and it doesn't say the fewest: {(r.stdout + r.stderr)[-600:]}", ""
	return None, f"{UNREACHED} fails: {said.group(1)} faces is the fewest"


def main():
	parser = argparse.ArgumentParser(description="The levels of detail satasset makes, at the sizes they change at.")
	parser.add_argument("cue", nargs="?", help="mic3d_reduce's .cue file")
	parser.add_argument("--make", action="store_true", help="write the model and what it uses beside this script")
	parser.add_argument("--control", action="store_true", help="the disc is the control: it must fail")
	parser.add_argument("--build", metavar="FOLDER", help="the SDK's build, to ask it for a level that can't be made too")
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
		print(f"reduce: {e}")
		return 2
	print(f"emulator: {run}")
	cue = Path(args.cue).resolve()
	if not cue.is_file():
		print(f"not found: {cue}")
		return 2
	with tempfile.TemporaryDirectory(prefix="janus-reduce-") as tmp:
		folder = Path(args.out).resolve() if args.out else Path(tmp)
		folder.mkdir(parents=True, exist_ok=True)
		fails, text = check(run, cue, read_header(HERE / "reduce.h"), args.frames, folder)
	good = bool(fails) if args.control else not fails
	print(f"{'ok' if good else 'FAIL'} {cue.stem}{' (control, it must fail)' if args.control else ''}: {text}")
	for fail in fails:
		print(f"     {fail}")
	if args.build:
		fail, text = unreached(Path(args.build).resolve())
		print(f"FAIL {fail}" if fail else f"ok {text}")
		good = good and not fail
	return 0 if good else 1


if __name__ == "__main__":
	sys.exit(main())
