#!/usr/bin/env python3
"""
Name:         point.py
Description:  Runs the test disc of the point lights (#958, sdk/tests/mic3d/point.c; the lights in point.h) and checks
              every face's Gouraud table against the light worked out here in floating point.
Version:      0.1.0
Created:      24-12-2026
Author:       Sebastian Toyos

The disc leaves the two meshes' points, corners and the tables they have without point lights, and then every table for one
light at each of its places and for all of them at once. Here each corner's entry is worked out again, by mic3d.h's sum,
from the points turned by this script's own rotation and, for the room, the normals of its faces worked out from their
corners: no channel may be more than a level off. The ball's tables without point lights must be the sun's, by the same
measure. The tables the disc says it wrote are the ones that changed, no more. With no light on, the command list must be
the plain meshes'. In the frame that stays, every command must name its face's table in VDP1 VRAM, the tables must be the
last stage's though lamp_group_set has written the lookup tables since; a face turned on the screen's edge has its entries
in a table of light_gst_set's pool. The control, mic3d_point_control, has its light a few units off, and passes only when it
fails. The mic3d_point_refused_* discs ask for a point light where none can be, and must stop on the assert that says so
(--refused).

    py sdk/tests/mic3d/point.py <mic3d_point.cue> [--control | --refused] [--frames N] [--out FOLDER] [emulator options]
    py sdk/tests/mic3d/point.py --make      # writes the ball
"""

import argparse
import math
import re
import struct
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent))

import chipcheck
import framecheck

FRAMES = 1500
FIX16 = 65536.0
ENTRY_NONE, ENTRY_MAX = 16, 31
OFF_MOST = 1.0
PMOD_GOURAUD = 0x0004
CTRL_COMMAND, CTRL_DISTORTED, CTRL_POLYGON = 0x000F, 0x0002, 0x0004
BALL_RADIUS, BALL_RINGS, BALL_SIDES = 26.0, 8, 12
SCENES = ("plain", "0 lights", "1 light", "3 lights")
# What a disc that must stop asks, by its name, and the assert's words.
REFUSED = {"palette": "_face_shaded(", "lighting": "!RENDER_FLAG_TEST(LIGHTING)", "cue": "!RENDER_FLAG_TEST(DEPTH_CUE)"}
COSTS = ("far", "still", "no point", "every point", "colour", "tables")


def ball():
	"""Points and faces, counterclockwise from outside; a pole's faces are triangles."""
	points = [(0.0, BALL_RADIUS, 0.0)]
	for r in range(1, BALL_RINGS):
		a = math.pi * r / BALL_RINGS
		points += [(BALL_RADIUS * math.sin(a) * math.cos(2 * math.pi * s / BALL_SIDES), BALL_RADIUS * math.cos(a),
			-BALL_RADIUS * math.sin(a) * math.sin(2 * math.pi * s / BALL_SIDES)) for s in range(BALL_SIDES)]
	points.append((0.0, -BALL_RADIUS, 0.0))
	at = lambda r, s: 1 + (r - 1) * BALL_SIDES + s % BALL_SIDES
	faces = [(0, at(1, s), at(1, s + 1)) for s in range(BALL_SIDES)]
	faces += [(at(r, s), at(r + 1, s), at(r + 1, s + 1), at(r, s + 1)) for r in range(1, BALL_RINGS - 1) for s in range(BALL_SIDES)]
	return points, faces + [(at(BALL_RINGS - 1, s), len(points) - 1, at(BALL_RINGS - 1, s + 1)) for s in range(BALL_SIDES)]


def make():
	points, faces = ball()
	lines = ["# point.py --make wrote this: a ball with a normal a point (#958)", "mtllib point_ball.mtl"]
	lines += ["v %.6f %.6f %.6f" % p for p in points] + ["vn %.6f %.6f %.6f" % tuple(v / BALL_RADIUS for v in p) for p in points]
	lines += ["usemtl ball"] + ["f " + " ".join(f"{i + 1}//{i + 1}" for i in face) for face in faces]
	(HERE / "point_ball.obj").write_text("\n".join(lines) + "\n", encoding="utf-8", newline="\n")
	(HERE / "point_ball.mtl").write_text("newmtl ball\nKd 0.55 0.55 0.6\n", encoding="utf-8", newline="\n")


def dot(a, b):
	return sum(x * y for x, y in zip(a, b))


def turned(v, about_x, about_y):
	"""A vector turned as point.c's matrix does: by y first and then by x."""
	x, y, z = v
	a = math.radians(about_y)
	x, z = x * math.cos(a) + z * math.sin(a), -x * math.sin(a) + z * math.cos(a)
	a = math.radians(about_x)
	return (x, y * math.cos(a) - z * math.sin(a), y * math.sin(a) + z * math.cos(a))


def face_normal(corners):
	(ax, ay, az), (bx, by, bz), (cx, cy, cz), (dx, dy, dz) = corners
	u, v = (cx - ax, cy - ay, cz - az), (dx - bx, dy - by, dz - bz)
	n = (u[1] * v[2] - u[2] * v[1], u[2] * v[0] - u[0] * v[2], u[0] * v[1] - u[1] * v[0])
	size = math.sqrt(dot(n, n))
	return tuple(c / size for c in n)


def weight(corner, normal, place, reach):
	way = [p - c for p, c in zip(place, corner)]
	far2 = dot(way, way)
	if far2 >= reach * reach:
		return 0.0
	return max(dot(way, normal), 0.0) / math.sqrt(far2) * (1 - far2 / (reach * reach)) ** 2


def channels(entry):
	return [entry >> s & 31 for s in (0, 5, 10)]


def entries(words):
	return [w >> s & 0xFFFF for w in words for s in (16, 0)]


class Mesh:
	def __init__(self, take, name, turn, at):
		self.name = name
		count, faces, smooth = take(3)
		signed = lambda n: [struct.unpack(">i", struct.pack(">I", v))[0] / FIX16 for v in take(3 * n)]
		numbers = signed(count)
		self.points = [turned(numbers[3 * i:3 * i + 3], *turn) for i in range(count)]
		self.points = [tuple(v + a for v, a in zip(p, at)) for p in self.points]
		numbers = signed(count) if smooth else []
		normals = [turned(numbers[3 * i:3 * i + 3], *turn) for i in range(count if smooth else 0)]
		self.corners, self.normals, self.base, self.shaded = [], [], [], []
		for _ in range(faces):
			words = take(5)
			corners = entries(words[:2])
			self.corners.append([self.points[c] for c in corners])
			self.normals.append([normals[c] for c in corners] if smooth else [face_normal(self.corners[-1])] * 4)
			self.shaded.append(smooth or bool(words[2] >> 16 & PMOD_GOURAUD))
			self.base.append([channels(e) for e in entries(words[3:])] if self.shaded[-1] else [[ENTRY_NONE] * 3] * 4)


def check(run, cue, h, places, frames, folder):
	dump = folder / (cue.stem + "-dump")
	dump.mkdir(parents=True, exist_ok=True)
	png = folder / (cue.stem + ".png")
	code, lines, stderr = framecheck.run_emulator(run, cue, frames, png, None, dump)
	if code != 0:
		return [f"{run.kind}: exit {code}\n" + "\n".join(lines) + stderr[-2000:]], []
	raw = (dump / "vdp2-vram.bin").read_bytes()
	record = struct.unpack_from(f">{len(raw) // 8}I", raw, h["POINT_RECORD_OFFSET"])
	if record[0] != h["POINT_DONE"]:
		return [f"not done in {frames} frames"], []
	fails, text = [], []
	at = 1

	def take(n):
		nonlocal at
		at += n
		return record[at - n:at]

	times = take(3 * h["POINT_SCENES"] * h["POINT_CPUS"])
	for s, name in enumerate(SCENES):
		alone, split = times[3 * s:3 * s + 3], times[3 * (s + len(SCENES)):][:3]
		text.append(f"{name:8}: master {alone[0]} counts, of the lights {alone[1]}; split, master {split[0]}, slave {split[2]}")
	costs = [take(len(COSTS)) for _ in range(h["POINT_MESHES"])]
	plain, unlit, relit = take(3)
	if not relit:
		fails.append("lamp_group_set changed no lookup table: the last stage's tables beside it prove nothing")
	if plain != unlit:
		fails.append(f"with no light on the command list is {unlit:08X}, the plain meshes' {plain:08X}")
	meshes = [Mesh(take, n.lower(), (h[f"POINT_{n}_TURN_X"], h[f"POINT_{n}_TURN_Y"]), tuple(h[f"POINT_{n}_{k}"] for k in "XYZ"))
		for n in ("ROOM", "BALL")]
	for mesh, cost in zip(meshes, costs):
		text.append(f"{mesh.name}, {len(mesh.points)} points and {len(mesh.corners)} faces, a light's counts: "
			+ ", ".join(f"{n} {c}" for n, c in zip(COSTS, cost)))

	# The sun, under the ball's point lights: libmic3d keeps the whole part of the light.
	sun = [h["POINT_SUN_" + k] / 256 for k in "XYZ"]
	off = max(abs(c - max(-dot(sun, n), 0) * h["POINT_SUN_COLOR"]) for f, normals in enumerate(meshes[1].normals)
		for k, n in enumerate(normals) for c in meshes[1].base[f][k])
	if off > OFF_MOST:
		fails.append(f"the ball's sun is {off:.2f} of a level off")

	last = [[None] * len(m.corners) for m in meshes]
	for stage in range(h["POINT_STAGES"]):
		lights = [places[stage]] if stage < h["POINT_PLACES"] else places[:h["POINT_LIGHTS"]]
		for m, mesh in enumerate(meshes):
			written, tables = take(1)[0], take(2 * len(mesh.corners))
			worst, lit, changed = 0.0, 0, 0
			for f, corners in enumerate(mesh.corners):
				weights = [[weight(c, n, l[:3], l[3]) for l in lights] for c, n in zip(corners, mesh.normals[f])]
				got = [channels(e) for e in entries(tables[2 * f:2 * f + 2])]
				if last[m][f] is not None and last[m][f] != got:
					changed += 1
				# A face with no table and no light keeps what was in its place, which nothing reads.
				if not mesh.shaded[f] and max(map(max, weights)) < 1 / 255:
					last[m][f] = None
					continue
				last[m][f] = got
				lit += max(map(max, weights)) > 0
				for k in range(4):
					for c in range(3):
						want = min(mesh.base[f][k][c] + sum(w * l[4 + c] for w, l in zip(weights[k], lights)), ENTRY_MAX)
						worst = max(worst, abs(got[k][c] - want))
						if abs(got[k][c] - want) > OFF_MOST:
							fails.append(f"stage {stage}, {mesh.name}'s face {f}, corner {k}, channel {c}: {got[k][c]}, the light gives {want:.2f}")
			text.append(f"stage {stage}, {len(lights)} light{'s'[:len(lights) > 1]}: {mesh.name}, {lit} faces lit, "
				f"{written} tables written, {worst:.2f} of a level off at worst")
			if written < changed or (lit == 0 and written > len(mesh.corners)):
				fails.append(f"stage {stage}, {mesh.name}: {written} tables written, {changed} changed")
			if stage == h["POINT_PLACES"] and lit < 10:
				fails.append(f"the lights reach {lit} faces of the {mesh.name}: the disc asks nothing")

	# The frame that stays.
	vram = (dump / "vdp1-vram.bin").read_bytes()
	order, broken = chipcheck.walk_list(vram)
	if broken:
		return fails + [broken], text
	drawn, turned_faces = [0, 0], 0
	pool = range(h["POINT_VRAM_POOL"], h["POINT_VRAM_POOL"] + 8 * h["POINT_POOL_TABLES"])
	for table, on in order:
		word = lambda name: chipcheck.table_word(vram, table, name)
		command = word("CTRL") & CTRL_COMMAND
		if not on or command not in (CTRL_DISTORTED, CTRL_POLYGON) or word("GRDA") == 0:
			continue
		m = int(command == CTRL_POLYGON)
		got = [channels(e) for e in struct.unpack_from(">4H", vram, word("GRDA") * 8)]
		if word("GRDA") * 8 in pool:
			turned_faces += 1
			if m == 0 or sorted(got) not in [sorted(t) for t in last[m] if t is not None]:
				fails.append(f"table {table}: the turned face's Gouraud table is no face's of the ball")
			continue
		face, rest = divmod(word("GRDA") * 8 - h["POINT_VRAM_TABLES"] - m * h["POINT_VRAM_TABLES_STRIDE"], 8)
		if rest or not 0 <= face < len(meshes[m].corners):
			fails.append(f"table {table}: CMDGRDA {word('GRDA'):04X} is no face's of the {meshes[m].name}")
			continue
		drawn[m] += 1
		if last[m][face] is not None and not word("PMOD") & PMOD_GOURAUD:
			fails.append(f"table {table}: face {face} of the {meshes[m].name} has light and isn't shaded")
		if last[m][face] is not None and got != last[m][face]:
			fails.append(f"table {table}: its Gouraud table isn't the last stage's")
	text.append(f"the frame: {drawn[0]} faces of the room and {drawn[1]} of the ball, {turned_faces} more turned")
	if min(drawn) < 20 or not turned_faces:
		fails.append(f"only {drawn} faces are drawn, and {turned_faces} turned")
	return fails, text


def check_refused(run, cue, frames, folder):
	dump = folder / (cue.stem + "-dump")
	dump.mkdir(parents=True, exist_ok=True)
	code, lines, stderr = framecheck.run_emulator(run, cue, frames, folder / (cue.stem + ".png"), None, dump)
	if code != 0:
		return [f"{run.kind}: exit {code}\n" + "\n".join(lines) + stderr[-2000:]], []
	screen = "".join("".join(line.split()) for line in chipcheck.dbgio_text((dump / "vdp2-vram.bin").read_bytes()))
	want = REFUSED[cue.stem.rsplit("_", 1)[1]]
	return ([] if want in screen else [f"no assert with {want}: {screen[:300]}"]), [f"stopped on {want}"]


def main():
	parser = argparse.ArgumentParser(description="The point lights' tables against the light in floating point.")
	parser.add_argument("cue", nargs="?", help="mic3d_point's .cue file")
	parser.add_argument("--make", action="store_true", help="write the ball beside this script")
	parser.add_argument("--control", action="store_true", help="the disc is the control: it must fail")
	parser.add_argument("--refused", action="store_true", help="the disc must stop on its assert")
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
		print(f"point: {e}")
		return 2
	print(f"emulator: {run}")
	cue = Path(args.cue).resolve()
	if not cue.is_file():
		print(f"not found: {cue}")
		return 2
	source = (HERE / "point.h").read_text(encoding="utf-8")
	header = {name: int(value.removesuffix("UL"), 0) for name, value in re.findall(
		r"^#define\s+(POINT_\w+)\s+(-?(?:0x[0-9A-Fa-f]+|\d+)(?:UL)?)\s*$", source, re.M)}
	header["POINT_STAGES"] = header["POINT_PLACES"] + 1
	places = [[int(v) for v in row.split(",")] for row in re.findall(r"\{([-\d, ]+)\}", source[source.index("POINT_PLACE_LIST"):])]
	with tempfile.TemporaryDirectory(prefix="janus-point-") as tmp:
		folder = Path(args.out).resolve() if args.out else Path(tmp)
		folder.mkdir(parents=True, exist_ok=True)
		if args.refused:
			fails, text = check_refused(run, cue, args.frames, folder)
		else:
			fails, text = check(run, cue, header, places, args.frames, folder)
	# The control must fail by its light, on both meshes.
	good = all(any(f"{m}'s face" in f for f in fails) for m in ("room", "ball")) if args.control else not fails
	print(f"{'ok' if good else 'FAIL'} {cue.stem}{' (control, it must fail)' if args.control else ''}")
	for line in text:
		print(f"   {line}")
	for fail in fails[:12]:
		print(f"     {fail}")
	if len(fails) > 12:
		print(f"     and {len(fails) - 12} more")
	return 0 if good else 1


if __name__ == "__main__":
	sys.exit(main())
