#!/usr/bin/env python3
"""
Name:         texture_colors.py
Description:  Runs the test disc of satasset's 3D textures in 16 and 256 colours (#704, sdk/tests/mic3d/texture_colors.c;
              the places in texture_colors.h) and checks its command list, its characters and its frame: the same model in
              RGB, in 16 colours, in 256 and mixed, a whole number of dots apart.
Version:      0.1.0
Created:      24-12-2026
Author:       Sebastian Toyos

The command list is walked in VDP1 VRAM's dump. Each model's faces must be the RGB one's moved sideways, with the colour
mode its material was converted in, and each textured face's character, read as the VDP1 reads it (ST-013-R3 p. 89: the
lookup table in VDP1 VRAM, the bank in the VDP2's colour RAM), must be the picture's rectangle dot for dot. In the frame,
the four boxes must be the same, with every colour of the picture in them. The control, mic3d_texture_colors_control, whose
faces' tables have no places, passes only when it fails.

    py sdk/tests/mic3d/texture_colors.py <mic3d_texture_colors.cue> [--control] [--frames N] [--out FOLDER] [emulator options]
    py sdk/tests/mic3d/texture_colors.py --make      # writes texture_colors.obj, .mtl and .png
"""

import argparse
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
# The program starts near frame 855 (#832), and draws 64 timed lists before the four together.
FRAMES = 1300
SIDE = 32
MODES = {5: 16, 1: 4, 4: 8}
# Each model's colour mode by material, in the order of texture_colors.c's _models.
EXPECTED = ({"wall": 5, "window": 5}, {"wall": 1, "window": 1}, {"wall": 4, "window": 4}, {"wall": 1, "window": 4})
MODEL_NAMES = ("rgb", "16", "256", "mixed")
PMOD_SPD = 0x0040
# CMDCTRL's bits below JP: the zoom point, the character's direction and the command (ST-013-R3 6.1, p. 70).
CTRL_DRAWING = 0x0FFF


def picture():
	"""The picture, 64x32: the wall on its left half, 14 colours, no dot see-through; the window on the right, 11 colours
	round holes. 5 bits a channel."""
	rows = []
	for y in range(SIDE):
		row = []
		for x in range(SIDE):
			row.append((31, 31, 31) if y % 8 == 0 or (x + y // 8 * 4) % 16 == 0 else (12 + (x // 4 + y // 8 * 3) % 13, 6, 4))
		for x in range(SIDE):
			edge = min(x, y, SIDE - 1 - x, SIDE - 1 - y)
			hole = 4 <= x % 16 < 13 and 4 <= y % 16 < 13
			row.append(None if hole else (4 + edge % 11, 20, 31 - 2 * (edge % 11)))
		rows.append(row)
	return rows


def make():
	"""texture_colors.obj: a box of 48 units a side, its front and right walls, its left and back windows, its top and
	bottom plain."""
	corners = [(x, y, z) for z in (24, -24) for y in (24, -24) for x in (-24, 24)]
	# Each face's upper left, upper right, lower right and lower left, seen from outside; counterclockwise from the lower
	# left, as an OBJ's faces go.
	faces = [("wall", (0, 1, 3, 2)), ("window", (1, 5, 7, 3)), ("wall", (5, 4, 6, 7)), ("window", (4, 0, 2, 6)),
		("plain", (4, 5, 1, 0)), ("plain", (2, 3, 7, 6))]
	lines = ["# texture_colors.py --make wrote this: a box with a wall and a window texture (#704)", "mtllib texture_colors.mtl"]
	lines += ["v %d %d %d" % c for c in corners]
	lines += ["vt 0 1", "vt 0.5 1", "vt 0.5 0", "vt 0 0", "vt 0.5 1", "vt 1 1", "vt 1 0", "vt 0.5 0"]
	for material, (ul, ur, lr, ll) in faces:
		t = 1 if material == "wall" else 5
		lines.append("usemtl " + material)
		if material == "plain":
			lines.append("f %d %d %d %d" % (ll + 1, lr + 1, ur + 1, ul + 1))
		else:
			lines.append("f %d/%d %d/%d %d/%d %d/%d" % (ll + 1, t + 3, lr + 1, t + 2, ur + 1, t + 1, ul + 1, t))
	(HERE / "texture_colors.obj").write_text("\n".join(lines) + "\n", encoding="utf-8", newline="\n")
	(HERE / "texture_colors.mtl").write_text("newmtl wall\nmap_Kd texture_colors.png\nnewmtl window\nmap_Kd texture_colors.png\n"
		"newmtl plain\nKd 0.9 0.7 0.2\n", encoding="utf-8", newline="\n")
	chipcheck.write_png(str(HERE / "texture_colors.png"), picture())


def read_header(path):
	return {name: int(value.removesuffix("UL"), 0) for name, value in
		re.findall(r"^#define\s+(COLORS_\w+)\s+(-?(?:0x[0-9A-Fa-f]+|\d+)(?:UL)?)\s*$", path.read_text(encoding="utf-8"), re.M)}


def word5(p):
	return 0 if p is None else 0x8000 | p[2] << 10 | p[1] << 5 | p[0]


def character(vram, cram, command):
	"""A command's character as the RGB word of each dot, 0 for one that isn't drawn."""
	mode = command["PMOD"] >> 3 & 7
	bits = MODES[mode]
	width, height = (command["SIZE"] >> 8 & 0x3F) * 8, command["SIZE"] & 0xFF
	first = command["SRCA"] * 8
	rows = []
	for y in range(height):
		row = []
		for x in range(width):
			at = (y * width + x) * bits
			word = struct.unpack_from(">H", vram, first + at // 16 * 2)[0]
			code = word >> (16 - bits - at % 16) & (1 << bits) - 1
			if code == 0 and not command["PMOD"] & PMOD_SPD:
				row.append(0)
			elif mode == 5:
				row.append(code)
			elif mode == 1:
				row.append(struct.unpack_from(">H", vram, command["COLR"] * 8 + code * 2)[0])
			else:
				row.append(0x8000 | struct.unpack_from(">H", cram, (command["COLR"] + code) * 2 & 0xFFF)[0])
		rows.append(row)
	return rows


def check(run, cue, h, frames, folder):
	dump = folder / (cue.stem + "-dump")
	dump.mkdir(parents=True, exist_ok=True)
	png = folder / (cue.stem + ".png")
	code, lines, stderr = framecheck.run_emulator(run, cue, frames, png, None, dump)
	if code != 0:
		return [f"{run.kind}: exit {code}\n" + "\n".join(lines) + stderr[-2000:]], ""
	vram = (dump / "vdp1-vram.bin").read_bytes()
	cram = (dump / "cram.bin").read_bytes()
	record = struct.unpack_from(f">{1 + h['COLORS_MODELS'] * h['COLORS_ROW_WORDS']}I",
		(dump / "vdp2-vram.bin").read_bytes(), h["COLORS_RECORD_OFFSET"])
	if record[0] != h["COLORS_DONE"]:
		return [f"not done in {frames} frames"], ""
	order, broken = chipcheck.walk_list(vram)
	if broken:
		return [broken], ""

	fails = []
	models = [[] for _ in range(h["COLORS_MODELS"])]
	left = h["COLORS_SCREEN_WIDTH"] // 2 + h["COLORS_FIRST_X"] - h["COLORS_BOX_WIDTH"] // 2
	for index, drawn in order:
		command = {f: chipcheck.table_word(vram, index, f) for f in chipcheck.CMD}
		if not drawn or command["CTRL"] & chipcheck.CTRL_COMM not in (2, 4):
			continue
		xs = [chipcheck.table_sword(vram, index, f) for f in ("XA", "XB", "XC", "XD")]
		ys = [chipcheck.table_sword(vram, index, f) for f in ("YA", "YB", "YC", "YD")]
		# The list's clear polygon is as wide as the screen; libmic3d's local coordinates start at its middle.
		if max(xs) - min(xs) > h["COLORS_BOX_WIDTH"]:
			continue
		m = (min(xs) + h["COLORS_SCREEN_WIDTH"] // 2 - left) // h["COLORS_STRIDE_X"]
		if not 0 <= m < h["COLORS_MODELS"]:
			fails.append(f"table {index} at {xs}, off the four boxes")
			continue
		command["at"] = [(x - m * h["COLORS_STRIDE_X"], y) for x, y in zip(xs, ys)]
		# The jump bits are the list's order, the last of a list having others
		command["CTRL"] &= CTRL_DRAWING
		models[m].append(command)

	rows = picture()
	halves = {"wall": [[word5(p) for p in row[:SIDE]] for row in rows], "window": [[word5(p) for p in row[SIDE:]] for row in rows]}
	for m, faces in enumerate(models):
		by_place = {tuple(c["at"]): c for c in faces}
		if len(faces) != 3 or by_place.keys() != {tuple(c["at"]) for c in models[0]}:
			fails.append(f"{MODEL_NAMES[m]}: {len(faces)} faces, not the RGB model's three moved")
			continue
		for first in models[0]:
			c = by_place[tuple(first["at"])]
			if c["CTRL"] & chipcheck.CTRL_COMM != 2:
				if (c["CTRL"], c["PMOD"], c["COLR"]) != (first["CTRL"], first["PMOD"], first["COLR"]):
					fails.append(f"{MODEL_NAMES[m]}: the plain face isn't the RGB model's")
				continue
			# Which of the two the face is, by the RGB model's character, which must be one of them
			name = next((n for n, half in halves.items() if character(vram, cram, first) == half), None)
			if name is None:
				fails.append("the RGB model's character isn't the picture's")
			elif c["PMOD"] >> 3 & 7 != EXPECTED[m][name] or c["CTRL"] != first["CTRL"] or c["SIZE"] != first["SIZE"]:
				fails.append(f"{MODEL_NAMES[m]}: the {name}'s CMDPMOD {c['PMOD']:04X}, CMDCTRL {c['CTRL']:04X}, CMDSIZE {c['SIZE']:04X}")
			elif character(vram, cram, c) != halves[name]:
				wrong = sum(a != b for ra, rb in zip(character(vram, cram, c), halves[name]) for a, b in zip(ra, rb))
				fails.append(f"{MODEL_NAMES[m]}: {wrong} of the {name}'s dots aren't the picture's")

	width, _, rgba = framecheck.read_rgba(str(png))
	boxes = []
	for m in range(h["COLORS_MODELS"]):
		x0 = left + m * h["COLORS_STRIDE_X"]
		boxes.append([bytes(rgba[(y * width + x0) * 4:(y * width + x0 + h["COLORS_BOX_WIDTH"]) * 4])
			for y in range(h["COLORS_BOX_TOP"], h["COLORS_BOX_TOP"] + h["COLORS_BOX_HEIGHT"])])
	seen = {tuple(v >> 3 for v in row[i:i + 3]) for row in boxes[0] for i in range(0, len(row), 4)}
	missing = {p for row in rows for p in row if p is not None} - seen
	if missing:
		fails.append(f"{len(missing)} of the picture's colours aren't in the RGB model's box: {sorted(missing)[:4]}")
	for m, box in enumerate(boxes[1:], 1):
		dots = sum(a[i:i + 4] != b[i:i + 4] for a, b in zip(box, boxes[0]) for i in range(0, len(a), 4))
		if dots:
			fails.append(f"{MODEL_NAMES[m]}: {dots} dots of the frame differ from the RGB model's")
	table = [record[1 + m * h["COLORS_ROW_WORDS"]:][:h["COLORS_ROW_WORDS"]] for m in range(h["COLORS_MODELS"])]
	text = "; ".join(f"{name} {size} bytes, VDP1 {least}-{most} counts" for name, (size, least, most) in zip(MODEL_NAMES, table))
	return fails, text


def main():
	parser = argparse.ArgumentParser(description="satasset's 3D textures in 16 and 256 colours, against the RGB ones.")
	parser.add_argument("cue", nargs="?", help="mic3d_texture_colors's .cue file")
	parser.add_argument("--make", action="store_true", help="write the model and its picture beside this script")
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
		print(f"texture_colors: {e}")
		return 2
	print(f"emulator: {run}")
	cue = Path(args.cue).resolve()
	if not cue.is_file():
		print(f"not found: {cue}")
		return 2
	with tempfile.TemporaryDirectory(prefix="janus-colors-") as tmp:
		folder = Path(args.out).resolve() if args.out else Path(tmp)
		folder.mkdir(parents=True, exist_ok=True)
		fails, text = check(run, cue, read_header(HERE / "texture_colors.h"), args.frames, folder)
	good = bool(fails) if args.control else not fails
	print(f"{'ok' if good else 'FAIL'} {cue.stem}{' (control, it must fail)' if args.control else ''}: {text}")
	for fail in fails:
		print(f"     {fail}")
	return 0 if good else 1


if __name__ == "__main__":
	sys.exit(main())
