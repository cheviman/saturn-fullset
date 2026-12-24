#!/usr/bin/env python3
"""
Name:         lamps.py
Description:  Runs the test disc of the baked lamps that change (#1010, sdk/tests/mic3d/lamps.c; the view in lamps.h) and
              checks the lookup tables of its two groups, what each command is drawn with and the frame.
Version:      0.1.0
Created:      24-12-2026
Author:       Sebastian Toyos

The room is baked.py's, all its faces with a picture, and its lamps are here. The disc draws it twice. On the left it is as
satasset baked it; on the right the torch is off and the cold lamp is at a part of its level, and
  - every word of its characters and tables is the left's but the two groups' tables, each of them the left's colours less
    the part the level takes, by mic3d.h's arithmetic worked out here in fractions;
  - on each corner of each command, the mean of the picture through its table, with its Gouraud entry, is the light of the
    lamps there at those levels (satasset_mesh_light.py's own rays), to CORNER_OFF of 31, in each channel;
  - in the frame, the mean of each face's dots is what its table and its Gouraud table give, to FRAME_OFF.
The disc itself switches the torch every frame and reads the room back from the frame buffer: no frame may be of two levels,
and the one whose torch it changes in the middle of the drawing must be, or that says nothing. The control,
mic3d_lamps_control, switches the torch by the cold lamp's tables.

    py sdk/tests/mic3d/lamps.py <mic3d_lamps.cue> [--control] [--frames N] [--out FOLDER] [emulator options]
    py sdk/tests/mic3d/lamps.py --make      # writes the model, its MTL, its pictures and the lamps
"""

import argparse
import math
import re
import struct
import sys
import tempfile
from fractions import Fraction
from pathlib import Path

HERE = Path(__file__).resolve().parent
REPO = HERE.parent.parent.parent
sys.path.insert(0, str(HERE.parent))
sys.path.insert(0, str(REPO / "tools" / "tests"))
sys.path.insert(0, str(HERE))

import baked
import chipcheck
import framecheck
import satasset_mesh_light
import satasset_mesh_optimize

FRAMES = 1300
AMBIENT = (0.34, 0.32, 0.36)
# Where, colour, reach, group. The torch and the still lamp pass 1 between them on the floor under them.
LAMPS = (((-22.0, 10.0, 4.0), (0.9, 0.6, 0.25), 70.0, "torch"), ((40.0, 10.0, 26.0), (0.2, 0.35, 0.8), 52.0, "cold"),
	((10.0, 70.0, 40.0), (0.5, 0.5, 0.45), 200.0, None))
GROUPS = ("torch", "cold")
# A corner takes its face's mean of its group's light, one of 8 the group's faces share: satasset says how far that is,
# 4.3 of 31 with the torch off and 5.7 with the cold lamp off (24-12-2026; here it is at 96 of 256), and there is the
# rounding of the table and of its entry.
CORNER_OFF = 6.0
FRAME_OFF = 2.0
LEVEL_MAX = 256
TABLE_WORDS = 16
# CMDPMOD's colour mode bits, and the lookup table's (ST-013-R3 p. 89).
PMOD_COLORS, PMOD_LOOKUP = 0x0038, 0x0008
PICTURE_SIDE = 16


def tile():
	"""16x16 dots: a stone tile and its joint, 5 bits a channel."""
	return [[(12, 12, 13) if x == 0 or y == 0 else (24 + (x * 5 + y * 3) % 5, 23 + (x * 5 + y * 3) % 4, 20 + (x + y * 7) % 3)
		for x in range(PICTURE_SIDE)] for y in range(PICTURE_SIDE)]


PICTURES = {"brick": baked.picture, "tile": tile}


def room():
	"""baked.py's faces, the walls of bricks and the rest of tiles."""
	return [("brick" if m in ("wall", "back") else "tile", corners) for m, corners in baked.room()]


def make():
	faces = room()
	points = list(dict.fromkeys(p for _, corners in faces for p in corners))
	lines = ["# lamps.py --make wrote this: a room (#1010)", "mtllib lamps_room.mtl"] + ["v %g %g %g" % p for p in points]
	lines += ["vt 0 0", "vt 1 0", "vt 1 1", "vt 0 1"]
	for n, (material, corners) in enumerate(faces):
		if n == 0 or material != faces[n - 1][0]:
			lines.append("usemtl " + material)
		lines.append("f " + " ".join(f"{points.index(p) + 1}/{k + 1}" for k, p in enumerate(corners)))
	put = lambda name, text: (HERE / name).write_text(text, encoding="utf-8", newline="\n")
	put("lamps_room.obj", "\n".join(lines) + "\n")
	put("lamps_room.mtl", "".join(f"newmtl {n}\nmap_Kd lamps_{n}.png\n" for n in PICTURES))
	for name, dots in PICTURES.items():
		chipcheck.write_png(str(HERE / f"lamps_{name}.png"), dots())
	put("lamps_room.txt", "# lamps.py --make wrote this: the room's lamps, two of them in groups (#1010)\n"
		+ satasset_mesh_light.lamps_text(AMBIENT, LAMPS))


def expected(group, level):
	"""The light on each corner of each face, 0 to 1 a channel, with a group at a level and the rest lit: a level goes straight
	from the light without its group to the light with it, as mic3d.h says."""
	faces = room()
	walls = [[c[0], c[i], c[i + 1]] for _, c in faces for i in (1, 2)]
	out = []
	for _, corners in faces:
		normal = satasset_mesh_optimize.normal_of(corners)
		light = [satasset_mesh_light.light_at(corners, k, normal, walls, AMBIENT, [l[:3] for l in LAMPS])[0] for k in range(4)]
		gives = satasset_mesh_light.group_gives(corners, normal, walls, AMBIENT, LAMPS, group)
		light = [[v - g * (1 - level / LEVEL_MAX) for v, g in zip(l, give)] for l, give in zip(light, gives)]
		out.append(light)
	return out


def at_level(word, light, level):
	"""A table's word at a level, mic3d.h's arithmetic."""
	if not word & 0x8000:
		return word
	out = 0x8000
	for k, (c, g) in enumerate(zip(baked.channels(word), baked.channels(light))):
		out |= math.floor(c * (1 - Fraction(g, 31) * (1 - Fraction(level, LEVEL_MAX))) + Fraction(1, 2)) << (5 * k)
	return out


def check(run, cue, h, frames, folder):
	dump = folder / (cue.stem + "-dump")
	dump.mkdir(parents=True, exist_ok=True)
	png = folder / (cue.stem + ".png")
	code, lines, stderr = framecheck.run_emulator(run, cue, frames, png, None, dump)
	if code != 0:
		return [f"{run.kind}: exit {code}\n" + "\n".join(lines) + stderr[-2000:]], ""
	record = struct.unpack_from(f">{h['LAMPS_RECORD_WORDS'] + h['LAMPS_TABLES_MAX'] + 2}I", (dump / "vdp2-vram.bin").read_bytes(),
		h["LAMPS_RECORD_OFFSET"])
	if record[0] != h["LAMPS_DONE"]:
		return [f"not done in {frames} frames"], ""
	vram = (dump / "vdp1-vram.bin").read_bytes()
	order, broken = chipcheck.walk_list(vram)
	if broken:
		return [broken], ""
	fails = []
	levels = {"torch": h["LAMPS_LEVEL_TORCH"], "cold": h["LAMPS_LEVEL_COLD"]}

	# The tables.
	tables, rest = {}, list(record[h["LAMPS_RECORD_WORDS"]:])
	for group, words in zip(GROUPS, record[1:3]):
		end = rest.index(0)
		tables[group] = {(v >> 16) * 8: v & 0xFFFF for v in rest[:end]}
		rest = rest[end + 1:]
		if words != TABLE_WORDS * end:
			fails.append(f"{group}: {words} words for {end} tables")
	left, right = (struct.unpack_from(">%dH" % (h["LAMPS_VRAM_STRIDE"] // 2), vram, h["LAMPS_VRAM"] + m * h["LAMPS_VRAM_STRIDE"])
		for m in range(2))
	want = list(left)
	for group in GROUPS:
		for at, light in tables[group].items():
			for i in range(at // 2, at // 2 + TABLE_WORDS):
				want[i] = at_level(left[i], light, levels[group])
	wrong = [i for i, (a, b) in enumerate(zip(want, right)) if a != b]
	owner = lambda i: next((g for g in GROUPS for at in tables[g] if at <= i * 2 < at + 2 * TABLE_WORDS), None)
	for group in (*GROUPS, None):
		mine = [i for i in wrong if owner(i) == group]
		if mine:
			i = mine[0]
			fails.append(f"{len(mine)} words of {'the tables of ' + group if group else 'no group'} aren't their level's: at {i * 2:05X} "
				f"{right[i]:04X}, want {want[i]:04X}")

	# The commands: the light on each corner.
	view = {k.replace("LAMPS_", "BAKED_"): v for k, v in h.items()}
	faces = room()
	drawn, seen, worst = [], [set(), set()], [0.0, 0.0]
	lights = {None: expected("torch", LEVEL_MAX)} | {g: expected(g, levels[g]) for g in GROUPS}
	places = [[[baked.seen(p, view, m) for p in corners] for _, corners in faces] for m in range(2)]
	for table, on in order:
		word = lambda name: chipcheck.table_word(vram, table, name)
		if not on or word("CTRL") & baked.CTRL_COMMAND != baked.CTRL_DISTORTED:
			continue
		vertices = [(chipcheck.table_sword(vram, table, "X" + k), chipcheck.table_sword(vram, table, "Y" + k)) for k in "ABCD"]
		m = int(sum(x for x, _ in vertices) > 0)
		face = next((n for n in range(len(faces)) if n not in seen[m] and all(any(max(abs(a - x), abs(b - y)) <= baked.CORNER_NEAR
			for x, y in vertices) for a, b in places[m][n])), None)
		if face is None or word("PMOD") & PMOD_COLORS != PMOD_LOOKUP:
			fails.append(f"table {table}: {vertices} are no face's corners, or not of 16 colours")
			continue
		seen[m].add(face)
		words = struct.unpack_from(">16H", vram, word("COLR") * 8)
		# The group it follows, by its table; the other's light stays.
		follows = owner(word("COLR") * 4 - (h["LAMPS_VRAM"] + m * h["LAMPS_VRAM_STRIDE"]) // 2)
		light = lights[follows if m else None][face]
		dots = [d >> s & 15 for d in struct.unpack_from(">%dB" % (PICTURE_SIDE ** 2 // 2), vram, word("SRCA") * 8) for s in (4, 0)]
		colors = [baked.channels(words[d]) for d in dots]
		mean = [sum(c[k] for c in colors) / len(colors) for k in range(3)]
		entries = [baked.channels(v) for v in struct.unpack_from(">4H", vram, word("GRDA") * 8)] if word("PMOD") & baked.PMOD_GOURAUD \
			else [(16, 16, 16)] * 4
		picture = [d for row in PICTURES[faces[face][0]]() for d in row]
		whole = [sum(d[k] for d in picture) / len(picture) for k in range(3)]
		for (x, y), entry in zip(vertices, entries):
			corner = min(range(4), key=lambda k: max(abs(places[m][face][k][0] - x), abs(places[m][face][k][1] - y)))
			for k in range(3):
				off = abs(mean[k] + entry[k] - 16 - whole[k] * light[corner][k])
				worst[m] = max(worst[m], off)
				# As it was baked there is only the rounding of the table and of its entry.
				if off > (CORNER_OFF if m else 1.0):
					fails.append(f"table {table}, {'the lamps changed' if m else 'as baked'}: at {x}, {y} channel {k} is "
						f"{mean[k] + entry[k] - 16:.1f}, the light gives {whole[k] * light[corner][k]:.1f}")
		# The joints are on the pictures' first row and column, on the edges of the faces, which the frame's part leaves out.
		inner = [c for i, c in enumerate(colors) if 0 < i % PICTURE_SIDE < PICTURE_SIDE - 1 and 0 < i // PICTURE_SIDE < PICTURE_SIDE - 1]
		drawn.append((m, vertices, inner, [sum(e[k] for e in entries) / 4 - 16 for k in range(3)]))
	if len(seen[0]) < 55 or seen[0] != seen[1]:
		fails.append(f"{len(seen[0])} and {len(seen[1])} of the rooms' faces are in the list")

	# The frame.
	width, height, rgba = framecheck.read_rgba(str(png))
	compared, changed = 0, 0
	means = {}
	for n, (m, vertices, colors, shade) in enumerate(drawn):
		xs, ys = [x for x, _ in vertices], [y for _, y in vertices]
		over = [v for _, v, _, _ in drawn[n + 1:] if max(x for x, _ in v) >= min(xs) and min(x for x, _ in v) <= max(xs)]
		dots = [rgba[((y + height // 2) * width + x + width // 2) * 4:][:3] for y in range(min(ys), max(ys) + 1) for x in range(min(xs), max(xs) + 1)
			if baked.inside(vertices, x, y, -1) and not any(baked.inside(v, x, y, 1) for v in over)]
		if len(dots) < 40:
			continue
		compared += 1
		got = [sum(d[k] >> 3 for d in dots) / len(dots) for k in range(3)]
		want = [sum(min(max(c[k] + shade[k], 0), 31) for c in colors) / len(colors) for k in range(3)]
		means[m, tuple((x - (h["LAMPS_X"] if m else -h["LAMPS_X"]), y) for x, y in vertices)] = got
		if any(abs(a - b) > FRAME_OFF for a, b in zip(got, want)):
			fails.append(f"the frame's face at {vertices[0]} is {[round(v, 1) for v in got]}, its tables give {[round(v, 1) for v in want]}")
	changed = sum(means.get((1, where)) is not None and v[0] - means[1, where][0] > 3 for (m, where), v in means.items() if m == 0)
	if compared < 60 or changed < 10:
		fails.append(f"{compared} faces are compared in the frame, and {changed} lose the torch's light")

	# The switches.
	_, torch, cold, torch_ticks, cold_ticks, mixed, lit, unlit, late = record[:h["LAMPS_RECORD_WORDS"]]
	if mixed or lit == unlit:
		fails.append(f"{mixed} of the switched frames aren't their level's, lit {lit:08X} and unlit {unlit:08X}")
	if late in (lit, unlit):
		fails.append("the torch changed in the middle of the drawing gives a whole frame: the switches prove nothing")
	return fails, (f"torch {torch} words, {torch_ticks} ticks; cold {cold} words, {cold_ticks} ticks; a corner off {worst[0]:.1f} as baked "
		f"and {worst[1]:.1f} changed; {compared} faces in the frame, {changed} lose the torch's light; {h['LAMPS_SWITCHES']} switches, {mixed} mixed")


def main():
	parser = argparse.ArgumentParser(description="The baked lamps that change, in their tables, their list and the frame.")
	parser.add_argument("cue", nargs="?", help="mic3d_lamps's .cue file")
	parser.add_argument("--make", action="store_true", help="write the model, its pictures and the lamps beside this script")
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
		print(f"lamps: {e}")
		return 2
	print(f"emulator: {run}")
	cue = Path(args.cue).resolve()
	if not cue.is_file():
		print(f"not found: {cue}")
		return 2
	header = {name: int(value.removesuffix("UL"), 0) for name, value in re.findall(
		r"^#define\s+(LAMPS_\w+)\s+(-?(?:0x[0-9A-Fa-f]+|\d+)(?:UL)?)\s*$", (HERE / "lamps.h").read_text(encoding="utf-8"), re.M)}
	with tempfile.TemporaryDirectory(prefix="janus-lamps-") as tmp:
		folder = Path(args.out).resolve() if args.out else Path(tmp)
		folder.mkdir(parents=True, exist_ok=True)
		fails, text = check(run, cue, header, args.frames, folder)
	# The control must fail for both groups' tables: the torch's not switched, the cold lamp's switched for it.
	good = all(any(f"the tables of {g}" in f for f in fails) for g in GROUPS) if args.control else not fails
	print(f"{'ok' if good else 'FAIL'} {cue.stem}{' (control, it must fail)' if args.control else ''}: {text}")
	for fail in fails[:12]:
		print(f"     {fail}")
	if len(fails) > 12:
		print(f"     and {len(fails) - 12} more")
	return 0 if good else 1


if __name__ == "__main__":
	sys.exit(main())
