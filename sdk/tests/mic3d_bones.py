#!/usr/bin/env python3
"""
Name:         mic3d_bones.py
Description:  mic3d/bones.h (#1162) on the PC against this script's own arithmetic, in floating point from what the header
              says and not from a run, and on a console's program against the PC's. mic3d_bones/figure.c makes a figure of 19
              boxes and a ground, and draws them in each way there is; host.c prints them. mic3d_bones/loose.c compares a loose quad
              and sprite with a model of one face, and quads of points projected once with a model of one bone (#1190).
Version:      0.4.0
Created:      29-12-2026
Modified:     31-12-2026
Author:       Sebastian Toyos

    py sdk/tests/mic3d_bones.py [--cc gcc] [--keep DIR]
    py sdk/tests/mic3d_bones.py --controls [--cc gcc]
    py sdk/tests/mic3d_bones.py --disc BUILD_DIR [--cc gcc] [--out DIR] [framecheck's emulator options]

What is checked of each run (figure.h's RUN_):

- a point is its frame's bone (blended as bones_pose_frame_set says), the pose's scale, turn and place and the camera's, and
  then the focal distance over its depth: each corner within CORNER dots of it;
- the faces drawn are those whose side is seen, of the pose's shapes and, in a scene, not wholly past a side of the screen: a
  face within AREA of being seen edge on, or whose corners are within a dot of the side, may go either way;
- a face's colour is its shade's, from the light and its normal turned by its bone, within SHADE of the rounding;
- its words are its texture's, and its pose's mode;
- the order is by depth, within a step of it: of the four corners, or in a ground by the furthest, less what its flags take;
  the ones behind the split are first, and those past it;
- a face of the ground that crosses the near side is the polygon that is left: its corners are the commands', whose areas
  add up to its own; a texture's slices have its rows one after another, each where its rows are;
- a linked model draws what the row does, word for word.

A loose quad and sprite (#1190) must give a model's command over its places, and its control, with their place a dot
away, must not.

mic3d_bones/nearer.c checks BONES_FACE_NEARER (#1266) alone and in a scene: two faces whose order only the flag decides.

--controls breaks one rule at a time in a copy of libmic3d's sources (CONTROLS), and each must then differ.

--disc runs BUILD_DIR's mic3d_bones.cue, whose master draws each run and then the scenes with both SH-2s: each must have the
PC's number of its words (figure_hash). Its faces are bones_faces.sx's and not the PC's C. mic3d_bones_control.cue has a rule
broken and must differ, and mic3d_bones_nearer_control.cue, whose bones_faces.sx leaves the flag out, which nearer.c must
see. It prints the cycles of each run, the emulator's: a console's are still to be measured.
"""

import argparse
import math
import os
import re
import shutil
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

HERE = Path(__file__).resolve().parent
SDK = HERE.parent
MIC3D = SDK / "janus" / "libmic3d"
GAMEMATH = SDK / "janus" / "libjanus" / "gamemath"
SCU = SDK / "janus" / "libjanus" / "scu"
FIGURE = HERE / "mic3d_bones"
SOURCES = ("bones.c", "bones_scene.c")
COPIED = SOURCES + ("bones_internal.h", "mic3d/bones.h", "mic3d/mac_row.h")

RUN_NAMES = ("row", "blend", "mirrored", "wide", "shapes", "split", "linked", "linked blend", "scene", "ground", "ground turned")
ROW, BLEND, SPLIT, LINKED, LINKED_BLEND, SCENE, GROUND = 0, 1, 5, 6, 7, 8, 9
SCENE_POSES = 4
# A turn is 2.14, a place 24.8, and scale and ratio 4.12.
TURN, PLACE, ONE = 0x4000, 256, 0x1000
WIDE = 16
SHADES, TEXTURE_SHADES = 16, 2
TWO_SIDED = 1
CTRL_DISTORTED, CTRL_POLYGON = 2, 4
PMOD = {CTRL_DISTORTED: 0x80, CTRL_POLYGON: 0xC0}
DOTS_MAX = 860

# What the fixed point may be off by: a corner in dots, a face's twice area in dots, a shade, a depth in dots.
CORNER = 1.6
AREA = 90.0
SHADE = 0.06
DEPTH = 1.0
# A model alone's step of depth with figure.c's depth_shift, 1, and a scene's near and far ones (BONES_SCENE_STEPS).
STEP_ALONE, STEP_NEAR, STEP_FAR, FAR_FROM = 2.0, 2.0, 16.0, 1024.0

# A rule broken in a copy: (what it is, the file, the text, what it becomes).
CONTROLS = [
	("the blend's ratio", "bones.c", "* pose->ratio) >> BLEND_SHIFT", "* pose->ratio) >> (BLEND_SHIFT + 1)"),
	("the bones' order", "bones.c", "b->turn[(r + 1) % 3]", "b->turn[r]"),
	("a wide mesh's place", "bones.c", "(from_model >> (TURN_SHIFT - 2 + FINER - BONES_WIDE_SHIFT))",
		"(from_model >> (TURN_SHIFT - 2 + FINER))"),
	("the light's other side", "bones.c", "pose->mirror_light ? -pose->light[1]", "pose->mirror_light ? pose->light[1]"),
	("the side seen of a mirrored one", "bones.c", "pose->mirrored ? -twice : twice", "pose->mirrored ? twice : twice"),
	("what is nearer by its flags", "bones.c", "(mean - middle - nearer) >> shift", "(mean - middle) >> shift"),
	("the split", "bones.c", "(mean > split) ? chains_behind", "(mean < split) ? chains_behind"),
	("the links between depths", "bones.c", "lasts[depth] = count;", "lasts[depth] = count + 1;"),
	("a two-sided face from behind", "bones_internal.h", "from_behind ? -lit : lit", "from_behind ? lit : lit"),
	("a texture's palettes", "bones_internal.h", "/ BONES_TEXTURE_SHADES)) * 16", "/ BONES_TEXTURE_SHADES)) * 8"),
	("a corner's place", "bones_scene.c", "pairs[4] = PAIR((b->x >> DOT_SHIFT) + camera->centre_x",
		"pairs[4] = PAIR((b->x >> DOT_SHIFT) + camera->centre_x + 4"),
	("a ground's furthest corner", "bones_scene.c", "ground ? (_furthest_get(a, b, c, d) * 4) : (a->z + b->z + c->z + d->z)",
		"ground ? (a->z * 2) : (a->z + b->z + c->z + d->z)"),
	("the fifth corner of a cut", "bones_scene.c", "alone = done[i] ? i : alone;", "alone = CORNERS;"),
	("the slices' rows", "bones_scene.c", "((down ? done : (high - row)) * wide) / 2", "((down ? done : (high - row)) * wide) / 4"),
	("the link of the scene's last", "bones_scene.c", "*link = (places[from] + taken) << LINK_SHIFT;",
		"*link = (places[from] + (taken ^ 1)) << LINK_SHIFT;"),
	("what is nearer in a scene", "bones_scene.c", "(a->z + b->z + c->z + d->z)) - _nearer_get(f);",
		"(a->z + b->z + c->z + d->z));"),
	("the limit of what is nearer", "bones_scene.c", "(depth < 0) ? 0 : depth);", "depth);"),
	("what is nearer of a cut face", "bones_scene.c", "(ground ? (furthest * 4) : depth) - _nearer_get(f));\n\t}\n}",
		"(ground ? (furthest * 4) : depth));\n\t}\n}"),
	("what is nearer of a slice", "bones_scene.c", "(ground ? (furthest * 4) : depth) - _nearer_get(f));\n\t\t}",
		"(ground ? (furthest * 4) : depth));\n\t\t}"),
	("a face past a side", "bones_internal.h", "< 0;\n}\n\nstatic inline bool\n_is_face_out", "> 0;\n}\n\nstatic inline bool\n_is_face_out"),
]


# ---- The PC's program

def build(cc, folder, mic3d, name="figure", sources=("host.c", "figure.c")):
	"""(the program, the compiler's errors)"""
	exe = Path(folder) / (name + (".exe" if os.name == "nt" else ""))
	host = SDK / "host"
	flags = ["-std=gnu11", "-O1", "-Wall", "-Wextra", "-U_FORTIFY_SOURCE", "-I", str(FIGURE / "host"), "-I", str(mic3d), "-I",
		str(host / "include"), "-I", str(GAMEMATH), "-idirafter", str(SCU)]
	if os.name == "nt":
		flags += ["-I", str(host / "include-windows")]
	r = subprocess.run([cc, *flags, "-o", str(exe), *[str(FIGURE / s) for s in sources],
		*[str(Path(mic3d) / s) for s in SOURCES], str(host / "gamemath_host.c"), *([] if os.name == "nt" else ["-lm"])],
		capture_output=True, text=True)
	return (exe, "") if r.returncode == 0 else (None, (r.stdout + r.stderr)[-3000:])


class Mesh:
	def __init__(self):
		self.faces = []

	def bone_of(self):
		return [bone for bone, span in enumerate(self.spans) for _ in range(span)]


def read(text):
	"""host.c's text: (the meshes, the camera, the loose commands, the scene's poses, the runs)"""
	meshes, scene, runs = {}, [], []
	mesh = pose = camera = loose = None
	for line in text.splitlines():
		word, *rest = line.split()
		if word == "mesh":
			mesh = meshes[rest[0]] = Mesh()
		elif word in ("points", "spans", "bones"):
			setattr(mesh, word, [int(v) for v in rest])
		elif word == "face":
			v = [int(x) for x in rest]
			mesh.faces.append(dict(points=v[0:4], color=v[4], bone=v[5], flags=v[6], texture=v[7], normal=v[8:11], place=v[11],
				size=v[12]))
		elif word == "camera":
			camera = dict(zip(("cx", "cy", "focal", "near", "hw", "hh"), map(int, rest)))
		elif word == "loose":
			loose = [int(v) for v in rest]
		elif word == "pose":
			v = [int(x) for x in rest[3:]]
			pose = dict(mesh=rest[2], at=v[0:3], turn=v[3:12], scale=v[12:15], frame=v[15], start=v[16], ratio=v[17], shapes=v[18],
				mirror_light=v[19], code=v[20], bank=v[21], darkest=v[22], character=v[23], mode=v[24], split=v[25],
				wide=v[26], mirrored=v[27])
			(scene if rest[0] == "scene" else runs).append(pose)
		elif word == "light":
			pose["light"] = [int(v) for v in rest]
		elif word == "drawn":
			pose.update(count=int(rest[1]), behind=int(rest[2]), hash=rest[3], cmdts=[])
		else:
			pose["cmdts"].append([int(word)] + [int(v) for v in rest])
	return meshes, camera, loose, scene, runs


# ---- What the header says

def model(meshes, camera, pose, ground=False):
	"""The faces of a posed mesh by what tells their commands: (textured, colour's number) to its expectation."""
	mesh = meshes[pose["mesh"]]
	words = 12
	count = len(mesh.spans)
	kept = mesh.bones[pose["frame"] * count * words:][:count * words]
	if pose["ratio"] < ONE:
		start = mesh.bones[pose["start"] * count * words:][:count * words]
		kept = [a + ((b - a) * pose["ratio"] / ONE) for a, b in zip(start, kept)]
	bigger = WIDE if pose["wide"] else 1
	turn = [[pose["turn"][r * 3 + c] / TURN for c in range(3)] for r in range(3)]
	light = [v / PLACE for v in pose["light"]]
	if pose["mirror_light"]:
		light[1] = -light[1]
	eyes, normals = [], []
	for i in range(count):
		b = kept[i * words:][:words]
		normals.append([[sum(turn[r][k] * b[k * 4 + c] / TURN for k in range(3)) for c in range(3)] for r in range(3)])
	for i, bone in enumerate(mesh.bone_of()):
		p = [v / PLACE for v in mesh.points[i * 3:][:3]]
		b = kept[bone * words:][:words]
		q = [(sum(b[r * 4 + c] * p[c] for c in range(3)) * bigger / TURN + b[r * 4 + 3] * bigger / PLACE) * pose["scale"][r] / ONE
			for r in range(3)]
		eyes.append([sum(turn[r][c] * q[c] for c in range(3)) + pose["at"][r] / PLACE for r in range(3)])
	faces = {}
	for f in mesh.faces:
		if not (pose["shapes"] >> (f["flags"] >> 8)) & 1:
			continue
		e = [eyes[p] for p in f["points"]]
		n = [sum(normals[f["bone"]][r][c] * f["normal"][c] / 128 for c in range(3)) for r in range(3)]
		faces[f["texture"] != 0, f["color"]] = dict(face=f, eye=e, lit=sum(light[k + 1] * n[k] for k in range(3)), base=light[0],
			near=min(p[2] for p in e) < camera["near"], pose=pose, ground=ground, done=False)
	return faces


def project(camera, p):
	return (camera["cx"] + camera["focal"] * p[0] / p[2], camera["cy"] + camera["focal"] * p[1] / p[2])


def twice_area(s):
	return (s[2][0] - s[0][0]) * (s[3][1] - s[1][1]) - (s[2][1] - s[0][1]) * (s[3][0] - s[1][0])


def corners(c):
	return [(c[5 + 2 * k], c[6 + 2 * k]) for k in range(4)]


def apart(a, b):
	return max(abs(a[0] - b[0]), abs(a[1] - b[1]))


def clip(points, near):
	out = []
	for i, p in enumerate(points):
		q = points[(i + 1) % len(points)]
		if p[2] >= near:
			out.append(p)
		if (p[2] >= near) != (q[2] >= near):
			t = (near - p[2]) / (q[2] - p[2])
			out.append([p[k] + (q[k] - p[k]) * t for k in range(3)])
	return out


def polygon_area(points):
	return abs(sum(p[0] * q[1] - q[0] * p[1] for p, q in zip(points, points[1:] + points[:1]))) / 2


def past_side(camera, s, by):
	"""All of a face's corners past one side of the screen, by that many dots at the least."""
	w, h = camera["hw"] + by, camera["hh"] + by
	xs, ys = [p[0] - camera["cx"] for p in s], [p[1] - camera["cy"] for p in s]
	return min(xs) > w or max(xs) < -w or min(ys) > h or max(ys) < -h


def key(pose, c):
	"""Which face a command is of, and its shade or palette over the darkest."""
	textured = (c[0] & 0xF) == CTRL_DISTORTED
	if textured:
		each = (SHADES - pose["darkest"]) // TEXTURE_SHADES
		n = (c[2] - pose["bank"]) // 16
	else:
		each = SHADES - pose["darkest"]
		n = c[2] - pose["code"]
	return (textured, n // each * (each if textured else 1)), n % each


def command_check(camera, f, c, over, fail, whole=True):
	pose, face = f["pose"], f["face"]
	kind = c[0] & 0xF
	if c[1] != PMOD[kind] | pose["mode"]:
		fail("CMDPMOD %04X" % c[1])
	s = [project(camera, p) for p in f["eye"]] if not f["near"] else None
	area = 0 if s is None else twice_area(s) * (-1 if pose["mirrored"] else 1)
	# Seen edge on, either side; a face that crosses the near side is lit on its front (the header's scene)
	sides = (1,) if s is None or area < -AREA else (-1,) if area > AREA else (1, -1)
	shades = {min(SHADES - 1, max(pose["darkest"], math.floor(f["base"] + side * f["lit"] + d))) - pose["darkest"]
		for side in sides for d in (-SHADE, SHADE)}
	if kind == CTRL_DISTORTED:
		shades = {v // TEXTURE_SHADES for v in shades}
		if whole and (c[3] != pose["character"] + face["place"] or c[4] != face["size"]):
			fail("character %04X %04X" % (c[3], c[4]))
	if over not in shades:
		fail("shade %d over the darkest, not %s" % (over, sorted(shades)))
	if s is not None:
		for k, (got, want) in enumerate(zip(corners(c), s)):
			if apart(got, want) > CORNER:
				fail("corner %d at %s, not %.1f %.1f" % (k, got, *want))


def cut_check(camera, f, cmdts, fail):
	"""A face that crosses the near side, by all its commands."""
	near, focal = camera["near"], camera["focal"]
	left = [project(camera, p) for p in clip(f["eye"], near)]
	if not f["face"]["texture"]:
		if any(abs(v - o) > DOTS_MAX - 2 for p in left for v, o in zip(p, (camera["cx"], camera["cy"]))):
			return "clamped"
		got = [p for c in cmdts for p in corners(c)]
		if not cmdts:
			if len(left) >= 3 and polygon_area(left) > AREA and not past_side(camera, left, 1):
				fail("left out, and it is seen")
			return "left out"
		off = [p for p in got if min(apart(p, q) for q in left) > 2 * CORNER]
		if off:
			fail("cut's corners %s aren't of %s" % (off, [(round(x), round(y)) for x, y in left]))
		area, want = sum(polygon_area(corners(c)) for c in cmdts), polygon_area(left)
		for i, p in enumerate(left):
			# A corner no command has: the piece with it may be left out past a side
			if min(apart(p, q) for q in got) > 2 * CORNER:
				piece = [left[i - 1], p, left[(i + 1) % len(left)]]
				if past_side(camera, piece, -1):
					want -= polygon_area(piece)
				else:
					fail("nothing goes to its corner %.0f %.0f" % p)
		if abs(area - want) > 0.02 * want + AREA:
			fail("cut covers %.0f dots, not %.0f" % (area, want))
		return "cut"
	if not cmdts:
		return "left out"
	high, wide = f["face"]["size"] & 0xFF, f["face"]["size"] >> 8
	a, b, c, d = f["eye"]
	at = None
	for m in sorted(cmdts, key=lambda m: m[3]):
		first = (m[3] - f["pose"]["character"] - f["face"]["place"]) * 2 // wide
		rows = m[4] & 0xFF
		if at is not None and first != at:
			fail("a slice from row %d, not %d" % (first, at))
		at = first + rows
		if at > high or (m[4] >> 8) != wide:
			fail("a slice of %d rows from %d" % (rows, first))
		for k, (p, q, row) in enumerate(((a, d, first), (b, c, first), (b, c, at), (a, d, at))):
			e = [p[i] + (q[i] - p[i]) * row / high for i in range(3)]
			s = project(camera, e)
			# Nearer, a dot of a place is more of them on the screen
			if max(abs(s[0] - camera["cx"]), abs(s[1] - camera["cy"])) < DOTS_MAX - 8 and \
				apart(corners(m)[k], s) > CORNER + 0.02 * apart(s, (camera["cx"], camera["cy"])):
				fail("a slice's corner %d at %s, not %.1f %.1f" % (k, corners(m)[k], *s))
	return "sliced"


def run_check(meshes, camera, loose, poses, run, number):
	"""A run's differences, and how many of its faces took each path."""
	found, counts = [], dict(drawn=0, backs=0, sides=0, cut=0, sliced=0, clamped=0)
	scene = number >= SCENE
	models = [model(meshes, camera, p, scene and p["mesh"] == "ground") for p in poses]
	groups, order = {}, []
	for i, c in enumerate(run["cmdts"]):
		if (c[0] & 0xF) == CTRL_POLYGON and c[2] >= loose[0]:
			order.append((loose[1 + c[2] - loose[0]] / 16, "loose"))
			continue
		for m, faces in enumerate(models):
			which, over = key(poses[m], c)
			if which in faces:
				break
		else:
			found.append("command %d is of no face: %s" % (i, c))
			continue
		f = faces[which]
		fail = lambda text, w=which, i=i, m=m: found.append("command %d, face %s of model %d: %s" % (i, w, m, text))
		groups.setdefault((m, which), []).append(c)
		command_check(camera, f, c, over, fail, not f["near"])
		zs = [p[2] for p in f["eye"]]
		if f["ground"]:
			depth = max(zs)
			if f["near"] and which[0]:
				depth = None
		else:
			depth = sum(zs) / 4
		if depth is not None:
			depth = max(0, depth - ((f["face"]["flags"] & 0xFE) >> 1))
			order.append((depth, i))
		if number == SPLIT and (sum(zs) / 4 > run["split"]) != (i < run["behind"]) and abs(sum(zs) / 4 - run["split"]) > DEPTH:
			fail("on the other side of the split")
	for m, faces in enumerate(models):
		for which, f in faces.items():
			mine = groups.get((m, which), [])
			fail = lambda text, w=which, m=m: found.append("face %s of model %d: %s" % (w, m, text))
			if f["near"]:
				if max(p[2] for p in f["eye"]) >= camera["near"] / 4 + 1:
					counts[cut_check(camera, f, mine, fail).replace("left out", "sides")] += 1
				elif mine:
					fail("drawn, and it is behind the eye")
				continue
			s = [project(camera, p) for p in f["eye"]]
			area = twice_area(s) * (-1 if f["pose"]["mirrored"] else 1)
			seen = area < 0 or f["face"]["flags"] & TWO_SIDED
			edge = abs(area) < AREA and not f["face"]["flags"] & TWO_SIDED
			counts["drawn" if mine else "backs" if not seen else "sides"] += 1
			if len(mine) > 1:
				fail("drawn %d times" % len(mine))
			if mine and not seen and not edge:
				fail("its back is drawn")
			if mine and scene and past_side(camera, s, 2):
				fail("drawn past a side")
			if not mine and seen and not edge and not (scene and past_side(camera, s, -2)):
				fail("left out")
	if number == SPLIT:
		parts = (order[:run["behind"]], order[run["behind"]:])
	else:
		parts = (order,)
	for part in parts:
		least = math.inf
		for depth, what in part:
			step = STEP_ALONE if not scene else STEP_NEAR if depth < FAR_FROM else STEP_FAR
			if depth > least + step + DEPTH:
				found.append("command %s at %.1f is drawn after what is at %.1f" % (what, depth, least))
			least = min(least, depth)
	return found, counts


def check(text, quiet=False):
	meshes, camera, loose, scene, runs = read(text)
	found = []
	for number, run in enumerate(runs):
		poses = [run] if number < SCENE else \
			scene[1:SCENE_POSES] + scene[:1] if number == SCENE else [scene[SCENE_POSES + number - GROUND]]
		if len(run["cmdts"]) != run["count"] or not run["count"]:
			found.append((number, "no commands"))
		mine, counts = run_check(meshes, camera, loose, poses, run, number)
		if number in (LINKED, LINKED_BLEND):
			row = runs[ROW if number == LINKED else BLEND]
			drawn = [[c[0] & 0xF] + c[1:3] + (c[3:5] if (c[0] & 0xF) == CTRL_DISTORTED else []) + c[5:] for c in run["cmdts"]]
			rows = [[c[0] & 0xF] + c[1:3] + (c[3:5] if (c[0] & 0xF) == CTRL_DISTORTED else []) + c[5:] for c in row["cmdts"]]
			if drawn != rows:
				mine.append("it doesn't draw what the row does")
		found += [(number, m) for m in mine]
		if not quiet:
			print("%-13s %4d commands, %d differences; %s" % (RUN_NAMES[number], run["count"], len(mine),
				", ".join("%s %d" % kv for kv in counts.items() if kv[1])))
	if not quiet:
		for number, m in found[:20]:
			print("  %s: %s" % (RUN_NAMES[number], m))
	return found


def controls(cc, folder, text):
	def one(item):
		i, (name, file, old, new) = item
		copy = Path(folder) / ("control%d" % i)
		(copy / "mic3d").mkdir(parents=True, exist_ok=True)
		for f in COPIED:
			shutil.copy2(MIC3D / f, copy / f)
		source = (copy / file).read_text(encoding="utf-8")
		if old not in source:
			return "FAIL control %s: its text isn't in %s" % (name, file)
		(copy / file).write_text(source.replace(old, new), encoding="utf-8", newline="\n")
		exe, log = build(cc, copy, copy)
		if exe is None:
			return "FAIL control %s: doesn't build\n%s" % (name, log)
		r = subprocess.run([str(exe)], capture_output=True, text=True)
		if r.returncode:
			return "FAIL control %s: exit %d" % (name, r.returncode)
		found = check(r.stdout, quiet=True)
		exe, log = build(cc, copy, copy, "nearer", ("nearer.c",))
		if exe is None:
			return "FAIL control %s: nearer.c doesn't build\n%s" % (name, log)
		if subprocess.run([str(exe)], capture_output=True).returncode != 0:
			found.append((SCENE, "nearer.c"))
		if not found:
			return "FAIL control %s: no difference%s" % (name, ", and it draws the same" if r.stdout == text else "")
		return "ok control %s: %d differences, in %s" % (name, len(found), ", ".join(RUN_NAMES[n] for n in sorted({f[0] for f in found})))
	with ThreadPoolExecutor(8) as pool:
		lines = list(pool.map(one, enumerate(CONTROLS)))
	print("\n".join(lines))
	return sum(line.startswith("FAIL") for line in lines)


# ---- BONES_FACE_NEARER, alone and in a scene (#1266)

def nearer(cc, folder):
	"""nearer.c's run: 1 if it failed."""
	exe, log = build(cc, folder, MIC3D, "nearer", ("nearer.c",))
	if exe is None:
		print(log)
		print("FAIL nearer: doesn't build")
		return 1
	r = subprocess.run([str(exe)], capture_output=True, text=True)
	print("%s %s" % ("ok" if r.returncode == 0 else "FAIL", "; ".join(r.stdout.splitlines()) or r.returncode))
	return int(r.returncode != 0)


# ---- A loose quad and sprite

def loose(cc, folder):
	"""loose.c's run and its control's: how many of the two failed."""
	exe, log = build(cc, folder, MIC3D, "loose", ("loose.c",))
	if exe is None:
		print(log)
		print("FAIL loose: doesn't build")
		return 1
	failed = 0
	for control in (False, True):
		r = subprocess.run([str(exe), *(["control"] if control else [])], capture_output=True, text=True)
		ok = r.returncode == (1 if control else 0)
		lines = r.stdout.splitlines()
		print("%s %s: %s" % ("ok" if ok else "FAIL", "loose control" if control else "loose",
			"; ".join(l for l in lines if l.startswith(("loose:", "points:"))) or r.returncode))
		if not ok and not control:
			print(r.stdout)
		failed += not ok
	return failed


# ---- The disc

# The program starts about frame 855 from power on (#832).
FRAMES = 1500
RUN = re.compile(r"^run (\d+) cpus (\d) cycles (\d+) faces (\d+) commands (\d+) hash ([0-9A-F]{8})$")


def disc(args, runs):
	sys.path.insert(0, str(HERE))
	import framecheck
	emulator = framecheck.resolve_run(args)
	out = args.out or Path(tempfile.mkdtemp(prefix="mic3d_bones_"))
	failures = []
	for name in ("mic3d_bones", "mic3d_bones_control", "mic3d_bones_nearer_control"):
		(out / name).mkdir(parents=True, exist_ok=True)
		sci = out / name / "sci.txt"
		code, lines, err = framecheck.run_emulator(emulator, args.disc / (name + ".cue"), FRAMES, out / name / "frame.png",
			extra_args=["--sci-out", str(sci), "--sci-until", "done"])
		if code != 0:
			sys.exit("%s: exit %d\n%s\n%s" % (name, code, "\n".join(lines[-5:]), err[-2000:]))
		text = bytes(int(l.split()[3], 16) for l in sci.read_text().splitlines() if l).decode("ascii", "replace")
		got = [RUN.match(l) for l in text.splitlines()]
		got = [m for m in got if m]
		if "done" not in text or len(got) != len(RUN_NAMES) + len(RUN_NAMES) - SCENE:
			sys.exit("%s: not all its runs in %d frames:\n%s" % (name, FRAMES, text[-1000:]))
		differ = []
		for m in got:
			number, cpus, cycles, faces = (int(m[k]) for k in range(1, 5))
			same = m[6] == runs[number]["hash"]
			if not same:
				differ.append(RUN_NAMES[number])
			print("%s %-13s %d CPU%s %7d cycles, %5.1f a face; %4s commands %s %s" % (name, RUN_NAMES[number], cpus,
				"s" if cpus == 2 else " ", cycles, cycles / faces, m[5], m[6], "the PC's" if same else "DIFFERENT"))
		right = re.search(r"^nearer (\d+) of (\d+)$", text, re.M)
		print("%s %s" % (name, right[0] if right else "no nearer line"))
		wrong = not right or right[1] != right[2]
		if name == "mic3d_bones" and wrong:
			failures.append("mic3d_bones: BONES_FACE_NEARER isn't what nearer.c says")
		if name == "mic3d_bones_nearer_control":
			if not wrong:
				failures.append("%s: the check can't see that the flag is left out" % name)
			continue
		if name == "mic3d_bones" and differ:
			failures.append("%s: not what the PC draws: %s" % (name, ", ".join(differ)))
		if name == "mic3d_bones_control" and not differ:
			failures.append("%s: the control draws what the PC does: the check can't see the change" % name)
	for f in failures:
		print("FAIL " + f)
	return len(failures)


def main():
	parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
	parser.add_argument("--cc", default=os.environ.get("CC", "cc"))
	parser.add_argument("--keep", help="work in this folder and keep it")
	parser.add_argument("--controls", action="store_true", help="break each rule in a copy: each must differ")
	parser.add_argument("--disc", type=Path, help="the folder with the discs, to run them")
	parser.add_argument("--out", type=Path, help="where the discs' frames go (default: a new temporary folder)")
	sys.path.insert(0, str(HERE))
	import framecheck
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()
	folder = os.path.abspath(args.keep or tempfile.mkdtemp(prefix="mic3d_bones_"))
	os.makedirs(folder, exist_ok=True)
	try:
		exe, log = build(args.cc, folder, MIC3D)
		if exe is None:
			print(log)
			print("FAIL mic3d_bones: doesn't build")
			return 2
		text = subprocess.run([str(exe)], capture_output=True, text=True, check=True).stdout
		failed = len(check(text)) + loose(args.cc, folder) + nearer(args.cc, folder)
		if args.controls:
			failed += controls(args.cc, folder, text)
		if args.disc:
			failed += disc(args, read(text)[4])
		print("FAIL mic3d_bones" if failed else "ok mic3d_bones")
		return 1 if failed else 0
	finally:
		if not args.keep:
			shutil.rmtree(folder, ignore_errors=True)


if __name__ == "__main__":
	sys.exit(main())
