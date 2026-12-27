#!/usr/bin/env python3
# Name:         make_model.py
# Description:  Makes the sample's model (#1047): a robot's walk, WALK_FRAMES files of one COLLADA model each,
#               walk_0.dae to walk_7.dae, as an exporter gives an animation a file a frame, and the picture of its
#               face, visor.png. Run it to make them again; walker.py checks the ones in the repository are these.
# Version:      0.1.0
# Created:      26-12-2026
# Modified:     26-12-2026
# Author:       Sebastian Toyos
#
#               The robot is boxes, each narrower at one end, hung from one another: a hip turned takes the leg, its
#               shin and its foot along. In the axes a modelling tool exports, Z up and the front toward -Y. Every
#               frame writes the same triangles in the same order, and each box's faces are flat in all of them, so
#               satasset draws two triangles with one command (OPTIMIZE).
#
#               Usage: python3 make_model.py [<folder>], this file's own when none is given.

import math
import pathlib
import struct
import sys
import zlib

WALK_FRAMES = 8
# The robot is worked out about two units tall and written UNIT times that: 176 units from the camera, where libmic3d
# draws a unit as a dot, it is some 62 dots tall. A coordinate is a whole number of GRIDs, so satasset's 16 bits hold
# every one as it is, and DECIMALS is what writes a GRID whole.
UNIT = 32
GRID = 1 / 256
DECIMALS = 8

COLORS = (("body", (0.85, 0.45, 0.10)), ("metal", (0.60, 0.65, 0.72)), ("dark", (0.22, 0.24, 0.30)),
	("sole", (0.75, 0.12, 0.12)))
PICTURE = "visor.png"
PICTURE_MATERIAL = "visor"

# A box's corners: the near end's four and then the far end's, each round from the left of the back to its right, as
# (side of x, side of y). Its faces, each round against the clock as seen from outside.
SIDES = ((-1, 1), (1, 1), (1, -1), (-1, -1))
FACES = (("top", (0, 3, 2, 1)), ("bottom", (4, 5, 6, 7)), ("back", (0, 1, 5, 4)), ("right", (1, 2, 6, 5)),
	("front", (2, 3, 7, 6)), ("left", (3, 0, 4, 7)))
# The picture's corners on the front face's: its top right, top left, bottom left and bottom right as the picture is
# seen, which is mirrored for the robot.
FRONT_COORDS = ((0, 1), (1, 1), (1, 0), (0, 0))


def matrix(place=(0.0, 0.0, 0.0), turn_x=0.0, turn_z=0.0):
	"""A place and two turns, in degrees, round x and then round z."""
	cx, sx = math.cos(math.radians(turn_x)), math.sin(math.radians(turn_x))
	cz, sz = math.cos(math.radians(turn_z)), math.sin(math.radians(turn_z))
	return ((cz, -sz * cx, sz * sx, place[0]), (sz, cz * cx, -cz * sx, place[1]), (0.0, sx, cx, place[2]))


def apply(m, p):
	return tuple(m[r][0] * p[0] + m[r][1] * p[1] + m[r][2] * p[2] + m[r][3] for r in range(3))


def join(a, b):
	columns = [[b[r][c] for r in range(3)] for c in range(4)]
	moved = [[sum(a[r][k] * column[k] for k in range(3)) + (a[r][3] if c == 3 else 0.0) for c, column in enumerate(columns)]
		for r in range(3)]
	return tuple(tuple(row) for row in moved)


class Robot:
	def __init__(self):
		self.points = []
		self.faces = []         # material, (corner, ...), coordinates or None

	def box(self, m, z0, z1, half0, half1, material, front=None):
		"""A box in m's axes from height z0 to z1, half0 and half1 its half widths in x and y at each."""
		first = len(self.points)
		for z, half in ((z0, half0), (z1, half1)):
			for side in SIDES:
				self.points.append(apply(m, (side[0] * half[0], side[1] * half[1], z)))
		for name, corners in FACES:
			picture = front if name == "front" else None
			self.faces.append((picture or material, tuple(first + c for c in corners), FRONT_COORDS if picture else None))


def robot(phase):
	"""The robot at a moment of its walk, phase of a turn."""
	turn = 2.0 * math.pi * phase
	r = Robot()
	# The body is lowest when the legs are apart, twice a turn, and gives: wider as it drops.
	low = math.cos(2.0 * turn)
	drop = 0.04 * low
	give = 0.02 * low
	hips = matrix((0.0, 0.0, 0.96 - drop), turn_z=6.0 * math.sin(turn))
	r.box(hips, 0.72 - drop, 0.0, (0.34 + give, 0.20 + give), (0.24, 0.16), "body")
	neck = join(hips, matrix((0.0, -0.02, 0.76 - drop), turn_z=-6.0 * math.sin(turn)))
	# As wide at the top as below: the face's picture is a rectangle, which a quad draws without moving it.
	r.box(neck, 0.38, 0.0, (0.21, 0.18), (0.21, 0.20), "metal", PICTURE_MATERIAL)
	for side in (-1, 1):
		swing = math.sin(turn) * side
		arm = join(hips, matrix((side * (0.42 + give), 0.0, 0.66 - drop), turn_x=28.0 * swing))
		r.box(arm, 0.05, -0.34, (0.08, 0.09), (0.06, 0.07), "metal")
		fore = join(arm, matrix((0.0, 0.0, -0.36), turn_x=-24.0 - 12.0 * swing))
		r.box(fore, 0.0, -0.36, (0.06, 0.07), (0.09, 0.10), "dark")
		leg = join(hips, matrix((side * 0.14, 0.0, -0.02), turn_x=-26.0 * swing))
		r.box(leg, 0.0, -0.42, (0.10, 0.11), (0.08, 0.09), "metal")
		# The knee bends while the leg comes forward, a quarter of a turn after it was farthest back.
		bend = 46.0 * max(0.0, math.cos(turn) * -side) + 6.0
		shin = join(leg, matrix((0.0, 0.0, -0.44), turn_x=bend))
		r.box(shin, 0.0, -0.40, (0.08, 0.09), (0.10, 0.10), "dark")
		foot = join(shin, matrix((0.0, 0.0, -0.40), turn_x=26.0 * swing - bend))
		r.box(foot, 0.0, -0.10, (0.10, 0.12), (0.12, 0.24), "sole")
	return r


def normal_of(corners):
	a, b, c = corners[0], corners[1], corners[3]
	u = [b[k] - a[k] for k in range(3)]
	v = [c[k] - a[k] for k in range(3)]
	n = (u[1] * v[2] - u[2] * v[1], u[2] * v[0] - u[0] * v[2], u[0] * v[1] - u[1] * v[0])
	length = math.sqrt(sum(x * x for x in n))
	return tuple(x / length for x in n)


def words(values):
	return " ".join(word(value) for value in values)


def word(value):
	# Without the zeros after it, nor a -0, which rounding can leave and may differ from one machine to another.
	text = f"{value:.{DECIMALS}f}".rstrip("0").rstrip(".")
	return "0" if text == "-0" else text


def source(name, vectors, params):
	numbers = [x for v in vectors for x in v]
	return [f'<source id="{name}">', f'\t<float_array id="{name}-array" count="{len(numbers)}">{words(numbers)}</float_array>',
		f'\t<technique_common><accessor source="#{name}-array" count="{len(vectors)}" stride="{len(params)}">'
		+ "".join(f'<param name="{p}" type="float"/>' for p in params) + "</accessor></technique_common>", "</source>"]


def dae(r):
	"""The model as a COLLADA file."""
	points = [tuple(round(x * UNIT / GRID) * GRID for x in p) for p in r.points]
	normals = [normal_of([points[c] for c in corners]) for _, corners, _ in r.faces]
	names = [name for name, _ in COLORS] + [PICTURE_MATERIAL]
	out = ['<?xml version="1.0" encoding="utf-8"?>',
		'<COLLADA xmlns="http://www.collada.org/2005/11/COLLADASchema" version="1.4.1">',
		'<asset><contributor><authoring_tool>make_model.py</authoring_tool></contributor><unit name="meter" meter="1"/>'
		'<up_axis>Z_UP</up_axis></asset>',
		f'<library_images><image id="{PICTURE_MATERIAL}-image"><init_from>{PICTURE}</init_from></image></library_images>',
		"<library_effects>"]
	for name, color in COLORS:
		out.append(f'<effect id="{name}-effect"><profile_COMMON><technique sid="common"><lambert><diffuse><color>'
			f'{words(color + (1.0,))}</color></diffuse></lambert></technique></profile_COMMON></effect>')
	out += [f'<effect id="{PICTURE_MATERIAL}-effect"><profile_COMMON>',
		f'\t<newparam sid="surface"><surface type="2D"><init_from>{PICTURE_MATERIAL}-image</init_from></surface></newparam>',
		'\t<newparam sid="sampler"><sampler2D><source>surface</source></sampler2D></newparam>',
		'\t<technique sid="common"><lambert><diffuse><texture texture="sampler" texcoord="UV"/></diffuse></lambert></technique>',
		"</profile_COMMON></effect>", "</library_effects>", "<library_materials>"]
	out += [f'<material id="{n}-material" name="{n}"><instance_effect url="#{n}-effect"/></material>' for n in names]
	out += ["</library_materials>", '<library_geometries><geometry id="robot" name="robot"><mesh>']
	out += source("robot-points", points, "XYZ")
	out += source("robot-normals", normals, "XYZ")
	out += source("robot-coords", FRONT_COORDS, "ST")
	out.append('<vertices id="robot-vertices"><input semantic="POSITION" source="#robot-points"/></vertices>')
	for name in names:
		indices = []
		for f, (material, corners, coords) in enumerate(r.faces):
			if material == name:
				for k in (0, 1, 2, 0, 2, 3):
					indices += [corners[k], f, k if coords else 0]
		out += [f'<triangles material="{name}" count="{len(indices) // 9}">',
			'\t<input semantic="VERTEX" source="#robot-vertices" offset="0"/>',
			'\t<input semantic="NORMAL" source="#robot-normals" offset="1"/>',
			'\t<input semantic="TEXCOORD" source="#robot-coords" offset="2" set="0"/>',
			f"\t<p>{' '.join(map(str, indices))}</p>", "</triangles>"]
	out += ["</mesh></geometry></library_geometries>", '<library_visual_scenes><visual_scene id="scene"><node id="robot-node">',
		'<instance_geometry url="#robot"><bind_material><technique_common>']
	out += [f'<instance_material symbol="{n}" target="#{n}-material"/>' for n in names]
	out += ["</technique_common></bind_material></instance_geometry>", "</node></visual_scene></library_visual_scenes>",
		'<scene><instance_visual_scene url="#scene"/></scene>', "</COLLADA>", ""]
	return "\n".join(out)


def picture():
	"""The face, 16 by 16: a dark glass with a frame, two eyes and a line of light, as an RGB PNG."""
	art = ("FFFFFFFFFFFFFFFF", "FggggggggggggggF", "FgddddddddddddgF", "FgdddddddddddDgF", "FgddeeddddeeddgF",
		"FgdeEEeddeEEedgF", "FgdeEEeddeEEedgF", "FgddeeddddeeddgF", "FgddddddddddddgF", "FgddddddddddddgF",
		"FgdDllllllllddgF", "FgddddddddddddgF", "FgddddddddddddgF", "FggggggggggggggF", "FFFFFFFFFFFFFFFF", "FFFFFFFFFFFFFFFF")
	colors = {"F": (150, 162, 180), "g": (70, 78, 92), "d": (18, 26, 40), "D": (40, 60, 84), "e": (30, 140, 190),
		"E": (150, 240, 255), "l": (40, 200, 150)}
	rows = b"".join(b"\0" + b"".join(bytes(colors[c]) for c in row) for row in art)

	def chunk(kind, data):
		return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data))
	# Stored, not compressed: the same bytes whatever zlib the machine has.
	return (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", len(art[0]), len(art), 8, 2, 0, 0, 0))
		+ chunk(b"IDAT", zlib.compress(rows, 0)) + chunk(b"IEND", b""))


def files():
	"""Every file the script makes, its name and its bytes."""
	made = {f"walk_{f}.dae": dae(robot(f / WALK_FRAMES)).encode("ascii") for f in range(WALK_FRAMES)}
	made[PICTURE] = picture()
	return made


def main():
	folder = pathlib.Path(sys.argv[1]) if len(sys.argv) > 1 else pathlib.Path(__file__).resolve().parent
	folder.mkdir(parents=True, exist_ok=True)
	for name, data in files().items():
		(folder / name).write_bytes(data)
	print(f"{len(files())} files in {folder}")


if __name__ == "__main__":
	main()
