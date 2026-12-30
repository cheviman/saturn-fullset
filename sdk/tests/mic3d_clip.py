#!/usr/bin/env python3
"""
Name:         mic3d_clip.py
Description:  libmic3d's cut of a face by the near plane and the guard planes with corners far from the eye (#964),
              on the PC: render.c's own text, compiled with mic3d_clip/host.c's stand-ins, against the same cut in
              Python's exact integers (and the issue's floor in floating point). It checks faces with a corner on each side of the distance the 32-bit cut holds, faces
              anywhere fix16 holds, and that the 64-bit cut gives the same corners bit for bit where the 32-bit one
              holds (so those faces' command lists are as they were). For a face drawn as pieces it checks every
              piece's corners, with corners over 32768 units apart too. And it checks the cut on the screen by the
              program's limit (render_guard_set, #1124): where the limit is held, what goes whole, and of what is cut,
              its corners, colours, the side it shares with another face and the way round its character is. And it
              checks where each corner of a textured face cut by a plane is written (#1134, #1193): with each pair of
              neighbouring corners, or three corners, past the near plane and past each side of the guard, each corner of
              the character that is left stays on its own. And it checks the quads of a textured face cut with four corners or
              more left (#1227, #1230), by the near plane, a guard or both: the first keeps two opposite sides on the
              face's, the character's A to D the way round, together they cover what is left, and a face the fan drew
              right keeps its quads.
Version:      0.8.0
Created:      22-12-2026
Modified:     30-12-2026 (0.8.0: the same for a face cut by one plane alone, #1230); 30-12-2026 (0.7.0: the quads of a face cut by the near plane and a guard, #1227); 29-12-2026 (0.6.0: one corner left, each of the four, #1193); 29-12-2026 (0.5.0: a textured face's corners in their places, #1134); 29-12-2026 (0.4.1: CTRL_COMMAND_MASK from display.h, #1165); 28-12-2026 (0.4.0: the limit an axis, down to the screen's own side, and the cut against one in exact
              integers; 0.3.0: the limit the program sets, #1124); 23-12-2026
Author:       Sebastian Toyos

    py sdk/tests/mic3d_clip.py [--cc gcc] [--keep DIR]
    py sdk/tests/mic3d_clip.py --control [--cc gcc]

--control builds the cut without the tests of a far corner, as it was before #964 and #980: the far faces must then
differ in both, or the check proves nothing. It also breaks the limit's cut in the ways of LIMIT_CONTROLS, one at a
time: the check must see each. It takes out the choice of the quad by the face's sides (#1227): faces cut by the
near plane alone, by a guard alone and by both must then be wrong. And it takes out the textured corners' places (#1134, #1193): the faces with A and B
past a plane, and those with only C or only D left, must then be wrong, and no other.
"""

import argparse
import math
import random
import re
import shutil
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor
from fractions import Fraction
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parent.parent
RENDER_C = ROOT / "sdk" / "janus" / "libmic3d" / "render.c"
HOST_C = HERE / "mic3d_clip" / "host.c"
MIC3D_H = ROOT / "sdk" / "janus" / "libmic3d" / "mic3d.h"
DISPLAY_H = ROOT / "sdk" / "janus" / "libmic3d" / "display.h"

FIX16_ONE = 65536
# render.c CLIP_GUARD: VDP1_VERTEX_MAX - 1.
CLIP_GUARD = 1022
# The tests of a far corner, taken out by --control: the cut's (#964) and the pieces' (#980).
FAR_TEST = "if (__builtin_expect(far_bits >= (limit << 1), 0)) {"
PIECES_TEST = "const bool far = ((far_bits & (PIECES_SPAN_BIAS << 1)) != 0);"
# What puts a textured face's corners in their places (#1134, #1193), in both cuts, taken out by --control.
PLACE_CALL = """out_count = _clip_corners_place(out, out_count, distances[2] >= 0,
            distances[3] >= 0);"""

# The choice of a cut face's quad by its sides (#1227, #1230), taken out by --control.
CHOOSE_TEST = "if (pipeline->polygon.flags.use_texture && (count >= POLYGON_CORNERS) &&"

# The limit's cut (#1124), each way it is broken for --control: what it is, render.c's text and what replaces it.
LIMIT_CONTROLS = (
	("the program's value ignored", "const bool none = (render->guard_dots >= RENDER_GUARD_MAX);",
		"const bool none = true;"),
	("held 30 dots inside the screen", ": max((int32_t)render->guard_dots, render->clip_x);",
		": max((int32_t)render->guard_dots, render->clip_x - 30);"),
	("one limit for both axes", ": max((int32_t)render->guard_dots, render->clip_y);",
		": max((int32_t)render->guard_dots, render->clip_x);"),
	("a side cut from its end outside", "_inner_side_cross(points, after, last, after_at,\n"
		"            _inner_coord(&points[last], axis, positive),", "_inner_side_cross(points, last, after,\n"
		"            _inner_coord(&points[last], axis, positive), after_at,"),
	("the cut's corner not to the nearest dot", "((t * (to - from)) + FIX16(0.5f)) >> 16", "(t * (to - from)) >> 16"),
	("the first corner's place not kept", "if (enters && (last == 0)) {", "if (false) {"),
	("the corners after one cut not moved up", "if (to > from) {", "if (false) {"),
	("a corner turned in not told", "return ((any_left ^ any_right) < 0);", "return ((any_left | any_right) != 0);"),
	("the colour of the corner outside", "leave_color = _inner_color_lerp(colors[before], colors[first], t);",
		"leave_color = _inner_color_lerp(colors[first], colors[first], t);"),
	("a colour to the level below", "(((t * (to - from)) + half) >> 16)", "((t * (to - from)) >> 16)"),
)

INT32_MAX = (1 << 31) - 1
# render.c CLIP_MADE_MAX: the corners a cut can make.
CLIP_MADE_MAX = 24

DEFINES = ("VDP1_VERTEX_MAX", "CLIP_GUARD", "CLIP_GUARD_X_MAX", "CLIP_GUARD_X_MIN", "CLIP_GUARD_Y_MAX",
	"CLIP_GUARD_Y_MIN", "CLIP_GUARD_NONE", "CLIP_PLANES", "CLIP_SPAN_MAX", "CLIP_LIMIT_MAX", "POLYGON_CORNERS",
	"CLIP_MADE_MAX", "CLIP_CORNERS_MAX", "ORTHO_SIZE_UNGUARDED", "OFF_MARGIN", "OFF_DISTANCE_MIN",
	"SUBDIVIDE_START", "SUBDIVIDE_END", "PIECES_SPAN_BIAS", "VDP1_VERTEX_BIAS", "INNER_GUARD_NONE", "CORNER_SIDES",
	"SIDE_AB", "SIDE_BC", "SIDE_CD", "SIDE_DA")
# What render.c takes from another header: the name and the file (#1165).
HEADER_DEFINES = (("RENDER_GUARD_MAX", MIC3D_H), ("CTRL_COMMAND_MASK", DISPLAY_H))
FUNCTIONS = ("_clip_limit_calculate", "_clip_corner_colors_lerp", "_clip_lerp_wide", "_clip_guards_past",
	"_clip_plane_cut", "_clip_plane_cut_far", "_clip_corners_cut_far", "_clip_corners_cut", "_perspective_update",
	"_orthographic_update", "_clip_corner_lerp_far", "_clip_corner_lerp", "_subdivide_row", "_subdivide_row_calculate",
	"_subdivide_row_calculate_far", "_pipeline_subdivide", "_guard_update", "_inner_point_past", "_inner_points_past",
	"_inner_quad_test", "_inner_coord", "_inner_color_lerp", "_inner_side_cross", "_inner_corner_set",
	"_inner_corner_move", "_inner_side_cut", "_inner_corners_cut", "_clip_corners_place", "_clip_quad_choose",
	"_clip_quad_emit", "_clip_fan_emit")
TYPES = ("clip_corner_t", "subdivide_point_t")


def extract(source):
	"""render.c's own text of what the cut takes, as two headers: its macros and types, and each function with a
	declaration of each before them."""
	lines = source.replace("\r\n", "\n").split("\n")
	out = []
	for name, path in HEADER_DEFINES:
		found = re.findall(r"^#define %s\s.*$" % name, path.read_text(encoding="utf-8").replace("\r", ""), re.M)
		if len(found) != 1:
			sys.exit("%s: %d #define %s" % (path.name, len(found), name))
		out.append(found[0])
	for name in DEFINES:
		found = [line for line in lines if re.match(r"#define %s[\s(]" % name, line)]
		if len(found) != 1:
			sys.exit("render.c: %d #define %s" % (len(found), name))
		out.append(found[0])
	body = "\n".join(lines)
	for name in TYPES:
		found = re.search(r"typedef struct \{\n(?:(?!typedef).)*?\} %s;" % name, body, re.S)
		if found is None:
			sys.exit("render.c: no %s" % name)
		out.append(found.group(0))
	types, out = "\n\n".join(out) + "\n", []
	texts = []
	for name in FUNCTIONS:
		starts = [i for i, line in enumerate(lines) if line.startswith(name + "(")]
		if len(starts) != 1:
			sys.exit("render.c: %d definitions of %s" % (len(starts), name))
		first = starts[0] - 1
		last = starts[0]
		while lines[last] != "}":
			last += 1
		texts.append("\n".join(lines[first:last + 1]))
	for text in texts:
		head = text[:text.index("\n{")]
		out.append(head + ";")
	return types, "\n\n".join(out + texts) + "\n"


def build(cc, directory, control, broken=None, unplaced=False, unchosen=False):
	source = RENDER_C.read_text(encoding="utf-8")
	types, code = extract(source)
	(directory / "clip_types.h").write_text(types, encoding="utf-8")
	if control:
		for test, off in ((FAR_TEST, "if (false) {"), (PIECES_TEST, "const bool far = false; (void)far_bits;")):
			if code.count(test) != 1:
				sys.exit("control: %r is not in render.c's text once" % test)
			code = code.replace(test, off)
	if unplaced:
		if code.count(PLACE_CALL) != 2:
			sys.exit("control: %r is not in render.c's text twice" % PLACE_CALL)
		code = code.replace(PLACE_CALL, ";")
	if unchosen:
		if code.count(CHOOSE_TEST) != 1:
			sys.exit("control: %r is not in render.c's text once" % CHOOSE_TEST)
		code = code.replace(CHOOSE_TEST, "if (false &&")
	if broken:
		_, text, off = broken
		if code.count(text) != 1:
			sys.exit("control: %r is not in render.c's text once" % text)
		code = code.replace(text, off)
	(directory / "clip_code.h").write_text(code, encoding="utf-8")
	shutil.copy(HOST_C, directory / "host.c")
	exe = directory / "host.exe"
	cmd = [cc, "-O1", "-fwrapv", "-Wall", "-Wno-unused-function", "-I", str(directory), str(directory / "host.c"),
		"-o", str(exe)]
	r = subprocess.run(cmd, capture_output=True, text=True)
	if r.returncode != 0:
		sys.exit("host.c did not compile:\n" + r.stderr)
	return exe


def run(exe, cases, numbers=False, values=False, textured=False):
	"""Each case is (far_direct, camera, near, distance, corners), corners four (x, y, z, r, g, b) raw fix16s.
	Returns what is left of each, a list of 6-tuples, or the line's number when it is negative or numbers is asked, or
	all the line's numbers when values is."""
	text = "".join("%d %d %d %d %s\n" % (c[0], c[1], c[2], c[3], " ".join(str(v) for k in c[4] for v in k))
		for c in cases)
	r = subprocess.run([str(exe)] + (["textured"] if textured else []), input=text, capture_output=True, text=True)
	if r.returncode != 0:
		sys.exit("host.exe exit %d\n%s" % (r.returncode, r.stderr))
	out, values_asked = [], values
	for line in r.stdout.splitlines():
		values = [int(v) for v in line.split()]
		if values_asked:
			out.append(values)
			continue
		if numbers or values[0] < 0:
			out.append(values[0])
			continue
		out.append([tuple(values[1 + i * 6:7 + i * 6]) for i in range(values[0])])
	if len(out) != len(cases):
		sys.exit("host.exe answered %d of %d faces" % (len(out), len(cases)))
	return out


def guard_of(camera, distance):
	"""The guard planes' slope (perspective) or distance from the axis (orthographic), as render.c's updates take it
	from the distance or size, in units. None: no guard planes."""
	if camera == 1 and distance <= 2 * CLIP_GUARD:
		return None
	return int(CLIP_GUARD * FIX16_ONE * FIX16_ONE / distance) / FIX16_ONE


def planes_of(camera, near, distance):
	near_u = near / FIX16_ONE
	planes = [lambda p: -p[2] - near_u]
	g = guard_of(camera, distance)
	if g is None:
		return planes
	reach = (lambda p: g) if camera == 1 else (lambda p: -g * p[2])
	planes += [lambda p: reach(p) - p[0], lambda p: reach(p) + p[0], lambda p: reach(p) - p[1],
		lambda p: reach(p) + p[1]]
	return planes


def model(case, planes=5):
	"""The cut in Python's exact integers, as render.c states its arithmetic: each distance whole (a guard
	plane's reach (guard w) >> 16, w = -z), a corner at t = dc / (dc - dn) of its edge, both shifted right
	until the difference fits 32 bits, t toward zero in 16 bits, and each coordinate and channel
	a + ((t (b - a)) >> 16). No 32 bits to wrap in."""
	_, camera, near, distance, corners = case
	v = [tuple(k) for k in corners]
	guard = None if camera == 1 and distance <= 2 * CLIP_GUARD else (CLIP_GUARD << 32) // distance
	made = 0
	for plane in range(1 if guard is None else planes):
		d = []
		for p in v:
			if plane == 0:
				d.append(-p[2] - near)
				continue
			reach = guard if camera == 1 else (guard * -p[2]) >> 16
			coord = p[0] if plane <= 2 else p[1]
			d.append(reach - coord if plane & 1 else reach + coord)
		out = []
		for i in range(len(v)):
			j = (i + 1) % len(v)
			if d[i] >= 0:
				out.append(v[i])
			if (d[i] >= 0) != (d[j] >= 0):
				if made == CLIP_MADE_MAX:
					return []
				made += 1
				at, span = d[i], d[i] - d[j]
				while abs(span) > INT32_MAX:
					at, span = at >> 1, span >> 1
				t = (at << 16) // span
				out.append(tuple(a + ((t * (b - a)) >> 16) for a, b in zip(v[i], v[j])))
		v = out
		if not v:
			break
	return v


def float_cut(case):
	"""The same cut in floating point, so the integer one is held to the geometry and not only to itself."""
	_, camera, near, distance, corners = case
	v = [tuple(c / FIX16_ONE for c in k[:3]) for k in corners]
	g = CLIP_GUARD * FIX16_ONE / distance
	planes = [lambda p: -p[2] - near / FIX16_ONE]
	planes += [lambda p: -g * p[2] - p[0], lambda p: -g * p[2] + p[0], lambda p: -g * p[2] - p[1],
		lambda p: -g * p[2] + p[1]] if camera == 0 else []
	for plane in planes:
		if not v:
			break
		d = [plane(p) for p in v]
		out = []
		for i in range(len(v)):
			j = (i + 1) % len(v)
			if d[i] >= 0:
				out.append(v[i])
			if (d[i] >= 0) != (d[j] >= 0):
				t = d[i] / (d[i] - d[j])
				out.append(tuple(a + t * (b - a) for a, b in zip(v[i], v[j])))
		v = out
	return v


def differs(left, want):
	if len(left) != len(want):
		return "%d corners, %d in exact integers" % (len(left), len(want))
	for i, (got, exact) in enumerate(zip(left, want)):
		if tuple(got) != tuple(exact):
			return "corner %d is %r, %r in exact integers" % (i, got, exact)
	return None


def raw(units):
	return max(-(1 << 31), min((1 << 31) - 1, int(round(units * FIX16_ONE))))


def floor_case(w, camera=0, distance=160):
	"""#964's floor: 200 units wide, 10 under the eye, from 2 behind it to w in front."""
	color = (raw(31), raw(0), raw(15))
	corners = [(raw(-100), raw(-10), raw(2)) + color, (raw(100), raw(-10), raw(2)) + color,
		(raw(100), raw(-10), raw(-w)) + color, (raw(-100), raw(-10), raw(-w)) + color]
	return (0, camera, raw(distance / 4 if camera == 0 else 10), raw(distance), corners)


def random_face(rng, bits, camera, distance, near):
	"""A face with corners anywhere within 2^bits units, the near plane's distance."""
	def coord():
		return raw(rng.choice((-1.0, 1.0)) * 2.0 ** rng.uniform(-2.0, bits) + rng.random())
	return (0, camera, raw(near), raw(distance),
		[(coord(), coord(), coord(), raw(rng.uniform(0, 31)), raw(rng.uniform(0, 31)), raw(rng.uniform(0, 31)))
			for _ in range(4)])


def cameras():
	# Perspective: 40 to 2000 dots to the screen, the orthographic camera's size in dots a unit (#145).
	yield 0, 160, 40
	yield 0, 40, 10
	yield 0, 351, 88
	yield 0, 2000, 500
	yield 1, 1, 10
	yield 1, 4, 10


def check_far(exe):
	"""The floor at w on each side of where the reach passes fix16's 32 bits (and of the 32-bit cut's limit), and
	random faces anywhere fix16 holds, against the exact integers. The floor is also held to floating point."""
	failures = []
	floors = [floor_case(w) for w in (2000, 2100, 5100, 5150, 8000, 20000, 32000)]
	rng = random.Random(964)
	cases = list(floors)
	for camera, distance, near in cameras():
		cases += [random_face(rng, 15, camera, distance, near) for _ in range(1500)]
	results = run(exe, cases)
	for i, (case, left) in enumerate(zip(cases, results)):
		why = differs(left, model(case))
		if why:
			failures.append("face %d (camera %d, distance %g, near %g): %s" % (i, case[1], case[3] / FIX16_ONE,
				case[2] / FIX16_ONE, why))
	for case, left in zip(floors, results):
		w = -case[4][2][2] / FIX16_ONE
		want = float_cut(case)
		# A cut's t has 16 bits: the floor's edges are w long.
		tolerance = 4 * w / FIX16_ONE + 8 / FIX16_ONE
		if len(left) != len(want) or any(abs(got[n] / FIX16_ONE - exact[n]) > tolerance
				for got, exact in zip(left, want) for n in range(3)):
			failures.append("floor at w %g: %r, in floating point %r" % (w,
				[tuple(round(c / FIX16_ONE, 2) for c in k[:3]) for k in left],
				[tuple(round(c, 2) for c in k) for k in want]))
	print("far: %d faces (%d with something left), %d wrong" % (len(cases), sum(map(bool, results)), len(failures)))
	return failures


def check_same_pieces(exe_old, exe):
	"""Where 32 bits hold the pieces' corners (every coordinate within -2^30..2^30 - 1 raw), the pieces as they were
	before #980 and now are the same bit for bit. The faces reach that bound on both sides."""
	rng = random.Random(9800)
	edge = (1 << 30) - 1
	cases = []
	for columns, rows in PIECES:
		for _ in range(200):
			face = random_face(rng, 14, 0, 160, 40)[4]
			face = [tuple(max(-edge - 1, min(edge, v)) for v in p[:3]) + p[3:] for p in face]
			cases.append((2, columns, rows, 0, face))
		for x in (-edge - 1, edge):
			face = axis_face(0, 100.0)
			face[0] = (x,) + face[0][1:]
			face[2] = (-x - 1,) + face[2][1:]
			cases.append((2, columns, rows, 0, face))
	failures = []
	for i, (a, b) in enumerate(zip(run(exe_old, cases), run(exe, cases))):
		if a != b:
			failures.append("pieces %d (%r): before %r, now %r" % (i, cases[i], a, b))
	print("same pieces: %d faces, %d differ" % (len(cases), len(failures)))
	return failures


def check_same(exe_old, exe):
	"""Where the 32-bit cut holds every distance, the cut as it was before #964 (the control's text), the cut now and
	the 64-bit one give the same corners bit for bit, so the command list is the same."""
	rng = random.Random(9640)
	cases = []
	for camera, distance, near in cameras():
		guard = 0 if camera == 1 and raw(distance) <= 2 * CLIP_GUARD else (CLIP_GUARD << 32) // raw(distance)
		# Under this the old cut's distances and spans fit 32 bits: 2^30 over (slope + 2), in units.
		bound = 16384.0 / (guard / FIX16_ONE + 2.0) if camera == 0 else 16384.0 - guard / FIX16_ONE
		if bound <= 4:
			sys.exit("same: camera %d at %g holds nothing in 32 bits" % (camera, distance))
		cases += [random_face(rng, math.log2(bound), camera, distance, near) for _ in range(1500)]
	old = run(exe_old, cases)
	new = run(exe, cases)
	far = run(exe, [(1,) + c[1:] for c in cases])
	failures = []
	for i, (a, b, c) in enumerate(zip(old, new, far)):
		if not (a == b == c):
			failures.append("face %d (%r): before %r, now %r, 64-bit %r" % (i, cases[i], a, b, c))
	print("same: %d faces (%d with something left), %d differ" % (len(cases), sum(map(bool, new)), len(failures)))
	return failures


def pieces_model(case):
	"""The corners of each piece of a face drawn as columns x rows (#980) in Python's exact integers: the side A-B
	to D-C at v = row / rows, then along it at u = column / columns, u and v in 16 bits with the last one a whole 1,
	each coordinate and channel a + ((t (b - a)) >> 16). A, B, C and D are the face's corners."""
	_, columns, rows, _, corners = case

	def lerp(a, b, t):
		return tuple(x + ((t * (y - x)) >> 16) for x, y in zip(a, b))

	def side(n, i):
		return FIX16_ONE if i == n else i * (FIX16_ONE // n)

	def row_of(i):
		v = 0 if i == 0 else side(rows, i)
		left, right = lerp(corners[0], corners[3], v), lerp(corners[1], corners[2], v)
		return [lerp(left, right, side(columns, k)) for k in range(columns + 1)]

	out = []
	for row in range(rows):
		upper, lower = row_of(row), row_of(row + 1)
		for c in range(columns):
			out += [upper[c], upper[c + 1], lower[c + 1], lower[c]]
	return out


def pieces_float(case):
	"""The same corners in floating point, in units, so the integer model is held to the geometry."""
	_, columns, rows, _, corners = case
	a, b, c, d = [[v / FIX16_ONE for v in k[:3]] for k in corners]
	out = []
	for row in range(rows):
		for col in range(columns):
			for u, v in ((col, row), (col + 1, row), (col + 1, row + 1), (col, row + 1)):
				u, v = u / columns, v / rows
				out.append([(a[n] + v * (d[n] - a[n])) * (1 - u) + (b[n] + v * (c[n] - b[n])) * u for n in range(3)])
	return out


def axis_face(axis, half, z=-200.0):
	"""A face whose corners A and D are at -half and B and C at half along one axis (0 x, 1 y, 2 z)."""
	out = []
	for k, sign in enumerate((-1, 1, 1, -1)):
		point = [(-10.0, 10.0, 10.0, -10.0)[k], (-10.0, -10.0, 10.0, 10.0)[k], z]
		point[axis] = sign * half
		out.append(tuple(raw(v) for v in point) + (raw(31), raw(k * 10), raw(15)))
	return out


# The pieces of the faces the check cuts: columns x rows.
PIECES = ((1, 1), (2, 2), (3, 4), (8, 8), (5, 7))


def check_pieces(exe):
	"""The pieces of faces with corners more than 32768 units apart in x, y and z, and of random faces anywhere
	fix16 holds, against the exact integers (#980)."""
	rng = random.Random(980)
	cases = []
	for half in (16500.0, 20000.0, 32000.0):
		for axis in (0, 1, 2):
			cases += [(2, columns, rows, 0, axis_face(axis, half)) for columns, rows in PIECES]
	axis_cases = len(cases)
	for columns, rows in PIECES:
		cases += [(2, columns, rows, 0, random_face(rng, 15, 0, 160, 40)[4]) for _ in range(200)]
	results = run(exe, cases)
	failures = []
	for i, (case, got) in enumerate(zip(cases, results)):
		why = differs(got, pieces_model(case))
		if why:
			failures.append("pieces %d (%d x %d): %s" % (i, case[1], case[2], why))
	for case, got in zip(cases[:axis_cases], results):
		span = max(abs(a - b) for p in case[4] for q in case[4] for a, b in zip(p[:3], q[:3])) / FIX16_ONE
		# u and v are floored to 16 bits, a column or row of step each, and two lerps floor on top.
		tolerance = span * (case[1] + case[2] + 4) / FIX16_ONE + 0.01
		want = pieces_float(case)
		if len(got) != len(want) or any(abs(g[n] / FIX16_ONE - w[n]) > tolerance
				for g, w in zip(got, want) for n in range(3)):
			failures.append("pieces %d x %d of a face %g units wide: off the floating point's corners" % (case[1],
				case[2], span))
	print("pieces: %d faces, %d wrong" % (len(cases), len(failures)))
	return failures


def turns_one_way(quad):
	"""True for a quad with an area and every corner turned the same way, or not turned: what a cut covers as the
	whole does."""
	turns = []
	for k in range(4):
		a, b, c = quad[k], quad[(k + 1) & 3], quad[(k + 2) & 3]
		turns.append((b[0] - a[0]) * (c[1] - b[1]) - (b[1] - a[1]) * (c[0] - b[0]))
	return any(turns) and (min(turns) >= 0 or max(turns) <= 0)


def depth_in(polygon, p):
	"""How far p is inside a polygon whose corners turn one way, in dots, negative outside it."""
	pairs = list(zip(polygon, polygon[1:] + polygon[:1]))
	area = sum(a[0] * b[1] - b[0] * a[1] for a, b in pairs)
	least = math.inf
	for a, b in pairs:
		ex, ey = b[0] - a[0], b[1] - a[1]
		length = math.hypot(ex, ey)
		if length:
			least = min(least, math.copysign(1, area) * (ex * (p[1] - a[1]) - ey * (p[0] - a[0])) / length)
	return least


def off_side(a, b, p):
	"""How far p is from the line of a side a to b, in dots; infinite for a side with no length."""
	length = math.hypot(b[0] - a[0], b[1] - a[1])
	if not length:
		return math.inf
	return abs((b[0] - a[0]) * (p[1] - a[1]) - (b[1] - a[1]) * (p[0] - a[0])) / length


def limit_case(limit, quad, colours=None, control=4, mode=0):
	"""A quad on the screen for the limit's cut: the limit on x and on y, CMDCTRL with CMDPMOD over it, and each corner
	with its Gouraud table's entry, three channels 0 to 31."""
	colours = colours or [(0, 0, 0)] * 4
	return (3, limit[0], limit[1], control | (mode << 16), [(x, y, 0) + tuple(c) for (x, y), c in zip(quad, colours)])


def sides_past(limit, point):
	"""The sides of the limit a dot is past, in the order they are cut in."""
	return {2 * a + (point[a] < 0) for a in range(2) if abs(point[a]) > limit[a]}


def past_limit(limit, point):
	return bool(sides_past(limit, point))


def limit_quads(rng, limit, count):
	"""Quads as the lists have them, corners -1024..1023, with one past the limit: any four dots, long ones across
	the screen, and triangles."""
	out = []
	while len(out) < count:
		kind = rng.randrange(3)
		if kind == 0:
			quad = [(rng.randint(-1024, 1023), rng.randint(-1024, 1023)) for _ in range(4)]
		else:
			# A road's or a wall's: its near end wide and off the screen, its far one on it
			far = (rng.randint(-150, 150), rng.randint(-100, 100))
			near = (rng.randint(-1024, 1023), rng.randint(-1024, 1023))
			wide, thin = rng.randint(1, 400), rng.randint(1, 30)
			quad = [(far[0] - thin, far[1]), (far[0] + thin, far[1] + rng.randint(-3, 3)),
				(near[0] + wide, near[1]), (near[0], near[1] + rng.randint(-40, 40))]
			turn = rng.randrange(4)
			quad = quad[turn:] + quad[:turn]
			if kind == 2:
				quad[3] = quad[2]
			quad = [(max(-1024, min(1023, x)), max(-1024, min(1023, y))) for x, y in quad]
		if any(past_limit(limit, p) for p in quad):
			out.append(quad)
	return out


def limit_model(limit, quad, colours):
	"""The limit's cut as the issue has it, Sutherland-Hodgman a side at a time in exact integers, with none of
	render.c's own way of doing it: a side is cut from its end inside, at the nearest dot, each channel of the colour
	to the nearest level, and the first corner left is the one in the place of the first there was. Returns the
	corners left, each (x, y, r, g, b), and for each the place and colour before they are whole numbers, as fractions,
	when the corner is of a side of the quad itself (None for a corner the quad had, or one made of a side already
	cut)."""
	corners = [((x, y) + tuple(c), None) for (x, y), c in zip(quad, colours)]
	first = set(quad)
	for side in range(4):
		axis, positive = side >> 1, not side & 1
		if not any((p[axis] if positive else -p[axis]) > limit[axis] for p in quad):
			continue
		inside = [limit[axis] - (c[axis] if positive else -c[axis]) for c, _ in corners]
		left = []
		for i, (corner, exact) in enumerate(corners):
			j = (i + 1) % len(corners)
			if inside[i] >= 0:
				left.append((corner, exact))
			if (inside[i] > 0 and inside[j] < 0) or (inside[i] < 0 and inside[j] > 0):
				(a, da), (b, db) = sorted(((corner, inside[i]), (corners[j][0], inside[j])), key=lambda e: -e[1])
				t = (da << 16) // (da - db)
				made = [a[k] + ((t * (b[k] - a[k]) + 32768) >> 16) for k in range(5)]
				made[axis] = limit[axis] if positive else -limit[axis]
				exact = None
				if a[:2] in first and b[:2] in first and corners[i][1] is None and corners[j][1] is None:
					exact = [a[k] + Fraction(da * (b[k] - a[k]), da - db) for k in range(5)]
				left.append((tuple(made), exact))
		if inside[0] < 0 and inside[1] <= 0 and left:
			left = left[-1:] + left[:-1]
		corners = left
		if len(corners) < 3:
			return [], []
	return [c for c, _ in corners], [e for _, e in corners]


def check_limit(exe, room):
	"""render_guard_set's cut (#1124). room is the corners render.c gives a cut room to leave."""
	failures = []

	def wrong(limit, quad, why):
		failures.append("limit %dx%d, %r: %s" % (limit[0], limit[1], quad, why))

	# Where the limit is held, on each axis: 1022 or more is the command's own, less than half the display's side is
	# that side
	for clip_x, clip_y in ((160, 112), (176, 120), (320, 224), (352, 256)):
		asked = (0, 1, 111, 112, 113, 160, 161, 162, 255, 353, 354, 511, 1021, 1022, 1023, 100000, INT32_MAX)
		held = run(exe, [(4, a, clip_x, clip_y, []) for a in asked], values=True)
		for a, got in zip(asked, held):
			want = [1024, 1024] if a >= CLIP_GUARD else [max(a, clip_x), max(a, clip_y)]
			if got != want:
				failures.append("limit: %d asked at %dx%d is held at %r, not %r" % (a, 2 * clip_x, 2 * clip_y, got, want))

	# No limit but the command's: nothing it takes is past it
	field = [(x, y) for x in (-1024, 0, 1023) for y in (-1024, 0, 1023)]
	for quad, got in zip(field, run(exe, [limit_case((1024, 1024), [p] * 4) for p in field])):
		if got != -2:
			wrong((1024, 1024), quad, "past the limit of none")

	rng = random.Random(1124)
	cut = whole = exacts = 0
	for limit in ((160, 112), (161, 161), (255, 255), (511, 511), (1021, 1021), (320, 224), (300, 120), (176, 600)):
		quads = limit_quads(rng, limit, 2000)
		colours = [[tuple(rng.randrange(32) for _ in range(3)) for _ in range(4)] for _ in quads]
		results = run(exe, [limit_case(limit, q, c) for q, c in zip(quads, colours)])
		# The same side in another face goes the other way along
		turned = run(exe, [limit_case(limit, q[::-1], c[::-1]) for q, c in zip(quads, colours)])
		for quad, colour, got, back in zip(quads, colours, results, turned):
			if turns_one_way(quad) != (got != -1):
				wrong(limit, quad, "cut" if got != -1 else "whole")
				continue
			if got == -1:
				whole += 1
				continue
			cut += 1
			points = [g[:2] for g in got]
			if any(past_limit(limit, p) for p in points):
				wrong(limit, quad, "a corner past it, %r" % points)
			if {g[:2] + g[3:] for g in got} != {g[:2] + g[3:] for g in back}:
				wrong(limit, quad, "cut at other dots, or with other colours, from the other side, %r and %r" % (got, back))
			if len(points) > room:
				wrong(limit, quad, "%d corners left, with room for %d" % (len(points), room))
			# The corners, their order and their colours, by the cut in exact integers
			model, exact = limit_model(limit, quad, colour)
			if [g[:2] + g[3:] for g in got] != model:
				wrong(limit, quad, "left as %r, not %r" % (got, model))
				continue
			if any(g[2] for g in got):
				wrong(limit, quad, "a colour without its top bit, %r" % got)
			# A side of the quad cut once: at the dot nearest where it crosses the limit, with the nearest levels.
			# The division's quotient has 16 bits after the point, and is multiplied by 2047 dots or 31 levels at most
			for corner, at in zip(model, exact):
				if at is None:
					continue
				exacts += 1
				if max(abs(corner[k] - at[k]) for k in range(2)) > 0.5 + 2047 / 65536:
					wrong(limit, quad, "corner %r is not the nearest dot to (%.3f, %.3f)" % (corner[:2], at[0], at[1]))
				if max(abs(corner[k] - at[k]) for k in range(2, 5)) > 0.5 + 31 / 65536:
					wrong(limit, quad, "corner %r has the colour %r, not (%.3f, %.3f, %.3f)" % (corner[:2], corner[2:],
						at[2], at[3], at[4]))
			# A corner the quad had keeps its colour
			for corner in model:
				if corner[:2] in quad and corner[2:] not in [c for p, c in zip(quad, colour) if p == corner[:2]]:
					wrong(limit, quad, "corner %r has another colour, %r" % (corner[:2], corner[2:]))
			# What the whole covers within the limit is covered, and nothing else is, but for a dot at its edge
			for _ in range(12):
				p = (rng.randint(-limit[0], limit[0]), rng.randint(-limit[1], limit[1]))
				before = depth_in(quad, p)
				after = depth_in(points, p) if len(points) >= 3 else -math.inf
				if before > 1.5 and after < 0:
					wrong(limit, quad, "%r is lost" % (p,))
				if after > 1.5 and before < 0:
					wrong(limit, quad, "%r is new" % (p,))
			# A quad cut across by one side of the limit, two corners next to each other past that side alone and
			# the other two inside it: four corners left, the two inside where they were, so each corner of the
			# character is on the side its own corner was on
			sides = [sides_past(limit, p) for p in quad]
			gone = [k for k in range(4) if sides[k]]
			if (len(gone) == 2 and (gone[1] - gone[0]) in (1, 3) and sides[gone[0]] == sides[gone[1]]
					and len(sides[gone[0]]) == 1 and all(abs(quad[k][a]) < limit[a] for k in range(4) if not sides[k]
					for a in range(2))):
				if len(points) != 4 or any(points[k] != quad[k] for k in range(4) if not sides[k]):
					wrong(limit, quad, "its character is turned, %r" % points)

	# What goes whole whatever its shape: only a distorted sprite (2) and a polygon (4) that don't read the frame buffer
	square = [(-400, -10), (0, -10), (0, 50), (-400, 50)]
	kinds = [(c, m) for c in (0, 1, 2, 4, 5, 6) for m in range(8)]
	for (command, mode), got in zip(kinds, run(exe, [limit_case((255, 255), square, None, 0x1000 | command, mode)
			for command, mode in kinds])):
		if (got != -1) != (command in (2, 4) and not mode & 1):
			failures.append("limit: command %d, colour calculation %d is %s" % (command, mode, "whole" if got == -1 else
				"cut"))

	r = subprocess.run([str(exe), "grid"], capture_output=True, text=True)
	left, quads, past = (int(v) for v in r.stdout.split())
	if left > room or past:
		failures.append("limit: the grid's cuts leave %d corners, with room for %d, and %d are past it or not written"
			% (left, room, past))
	print("limit: %d quads cut (%d corners of a side cut once) and %d whole, %d of the grid (%d corners left at most), "
		"%d wrong" % (cut, exacts, whole, quads, left, len(failures)))
	return failures


# The corners of a face by name, and each pair of neighbours.
NAMES = "ABCD"
PAIRS = ((0, 1), (1, 2), (2, 3), (3, 0))
PLANES = ("near", "+x", "-x", "+y", "-y")


def placed_face(plane, past, camera, distance=160):
	"""A case whose corners in past are beyond one plane alone, and the others inside every plane: a face 20 units
	wide at z -200 and the near plane at 10, but for the corners past it, each pushed beyond the plane."""
	g = guard_of(camera, raw(distance))
	side = g if camera == 1 else 200 * g
	corners = []
	for k, (x, y) in enumerate(((-10, 10), (10, 10), (10, -10), (-10, -10))):
		p = [x, y, -200.0]
		if k in past:
			if plane == 0:
				p[2] = 100.0
			else:
				axis = (plane - 1) // 2
				p[axis] = (1 if plane & 1 else -1) * 1.5 * side
		corners.append(tuple(raw(v) for v in p) + (raw(k * 8), raw(31 - k * 8), raw(k)))
	return (0, camera, raw(10), raw(distance), corners)


def on_edge(point, a, b):
	"""Whether point lies on the side a to b, to what 16 bits of t leave, and is neither end."""
	ab = [b[n] - a[n] for n in range(3)]
	ap = [point[n] - a[n] for n in range(3)]
	t = sum(x * y for x, y in zip(ab, ap)) / sum(x * x for x in ab)
	tolerance = max(map(abs, ab)) / FIX16_ONE * 4 + 8
	return 0 < t < 1 and all(abs(ap[n] - t * ab[n]) <= tolerance for n in range(3))


def one_left_wrong(kept, got, corners):
	"""Whether the triangle left of a textured face with one corner inside is written with a corner out of its
	place (#1193): as the fan sends it, the last of three twice, that corner on its own vertex, on each neighbour's
	vertex the one made on the side to it, and on the vertex across, the one of the same side A-B or C-D."""
	if len(got) not in (3, 4):
		return True
	sent = [tuple(k) for k in got] + [tuple(got[-1])] * (4 - len(got))
	across = (kept + 2) & 3
	return (sent[kept] != tuple(corners[kept]) or sent[across] != sent[across ^ 1]
		or not all(on_edge(sent[n], corners[n], corners[kept]) for n in ((kept + 1) & 3, (kept + 3) & 3)))


def check_places(exe):
	"""#1134: a textured face's corner k stays the k-th written when a plane passes two neighbouring corners, both
	cuts, both cameras: the corner itself when it is inside, and when it is past the plane the one made on its side
	to the neighbour that is inside. And #1193: with three corners past it, one_left_wrong. Returns the failures, one a
	face, each with the pair's name, or the corner left and "left", first."""
	failures = []
	faces = 0
	for camera, distance in ((0, 160), (1, 4)):
		for plane, name in enumerate(PLANES):
			for pair in PAIRS:
				case = placed_face(plane, pair, camera, distance)
				results = run(exe, [case, (1,) + case[1:]], textured=True)
				corners = case[4]
				faces += 2
				for cut, got in zip(("32-bit", "64-bit"), results):
					wrong = len(got) != 4
					for k in range(4 if not wrong else 0):
						if k not in pair:
							wrong |= tuple(got[k]) != tuple(corners[k])
							continue
						other = [n for n in ((k + 1) & 3, (k + 3) & 3) if n not in pair][0]
						wrong |= not on_edge(got[k], corners[k], corners[other])
					if wrong:
						failures.append("%s%s past %s, camera %d, %s cut: %r" % (NAMES[pair[0]], NAMES[pair[1]], name,
							camera, cut, [tuple(v // FIX16_ONE for v in c[:3]) for c in got]))
			for kept in range(4):
				case = placed_face(plane, tuple(k for k in range(4) if k != kept), camera, distance)
				results = run(exe, [case, (1,) + case[1:]], textured=True)
				faces += 2
				for cut, got in zip(("32-bit", "64-bit"), results):
					if one_left_wrong(kept, got, case[4]):
						failures.append("%s left past %s, camera %d, %s cut: %r" % (NAMES[kept], name, camera, cut,
							[tuple(v // FIX16_ONE for v in c[:3]) for c in got]))
	print("places: %d textured faces, %d wrong" % (faces, len(failures)))
	return failures


def round_of(corners):
	"""The corners with no one twice in a row, the last and the first too."""
	return [c for i, c in enumerate(corners) if len(corners) == 1 or c != corners[i - 1]]


def check_others(exe_unplaced, exe):
	"""The faces #1134 and #1193 don't move are as they were: untextured ones, any; textured ones with one corner
	past one plane, or B and C, C and D or D and A, or with A or B left; and any other textured face has the same
	corners, turned round, one of them maybe twice."""
	rng = random.Random(1134)
	cases = []
	for camera, distance, near in cameras():
		cases += [random_face(rng, 8, camera, distance, near) for _ in range(1500)]
	alone = []
	for camera, distance in ((0, 160), (1, 4)):
		for plane in range(len(PLANES)):
			for past in [(k,) for k in range(4)] + [tuple(p) for p in PAIRS[1:]] + [
					tuple(k for k in range(4) if k != kept) for kept in (0, 1)]:
				alone.append(placed_face(plane, past, camera, distance))
	failures = []
	for textured, chosen in ((False, cases + alone), (True, alone)):
		for case, a, b in zip(chosen, run(exe_unplaced, chosen, textured=textured), run(exe, chosen,
				textured=textured)):
			if a != b:
				failures.append("others (textured %d): %r was %r, now %r" % (textured, case, a, b))
	turned = 0
	for case, a, b in zip(cases, run(exe_unplaced, cases, textured=True), run(exe, cases, textured=True)):
		if a == b:
			continue
		turned += 1
		was, now = round_of(a), round_of(b)
		if not any(now == was[k:] + was[:k] for k in range(len(was))):
			failures.append("others: %r was %r, now %r" % (case, a, b))
	print("others: %d untextured and %d textured faces as they were, %d random textured ones turned, %d wrong" % (
		len(cases) + len(alone), len(alone), turned, len(failures)))
	return failures


# The corridor of mic3d_room (#959, sdk/tests/mic3d/room.c) as its camera sees it at step 4: its first ceiling square,
# where #1227 was seen. View space, in units, w = -z: the camera is turned, so the face is a little off square.
ROOM_CEILING = ((5.33, 4.57, 2.22), (-2.6, 4.6, 3.21), (-3.6, 4.36, -4.73), (4.34, 4.32, -5.72))


def both_faces(rng, count):
	"""Textured faces cut by the near plane and a guard: the room's ceiling, and random rectangles in a plane over,
	under or beside the eye with two corners or one behind it, each with its corners in the four places."""
	faces = []
	shapes = [ROOM_CEILING]
	for _ in range(count):
		height = rng.choice((-1, 1)) * rng.uniform(2.0, 30.0)
		half = rng.uniform(1.0, 20.0)
		off = rng.uniform(-half, half)
		yaw = rng.uniform(-0.7, 0.7)
		front, back = rng.uniform(2.0, 60.0), rng.uniform(-20.0, 1.0)
		flat = []
		for x, w in ((off + half, back), (off - half, back), (off - half, front), (off + half, front)):
			flat.append((x * math.cos(yaw) - w * math.sin(yaw), x * math.sin(yaw) + w * math.cos(yaw)))
		beside = rng.random() < 0.5
		shapes.append(tuple((height, x, -w) if beside else (x, height, -w) for x, w in flat))
	for shape in shapes:
		for turn in range(4):
			corners = [tuple(raw(v) for v in shape[(k + turn) & 3]) + (raw(k), raw(31 - k), raw(k * 8))
				for k in range(4)]
			faces.append((5, 0, raw(160 / 256), raw(160), corners))
	return faces


def turned_faces(rng, count):
	"""Textured rectangles turned any way, near the eye and across the guard, so the near plane alone, a guard alone
	and both cut them, at one corner or more (#1230). Each with its corners in the four places."""
	def unit(v):
		length = math.sqrt(dot(v, v))
		return [c / length for c in v]

	faces = []
	for _ in range(count):
		near_eye = rng.random() < 0.5
		w = rng.uniform(0.4, 3.0) if near_eye else rng.uniform(2.0, 30.0)
		reach = w * 160 / 256 * 10
		centre = [rng.uniform(-reach, reach) * 0.7, rng.uniform(-reach, reach) * 0.7, -w]
		if near_eye:
			centre = [c * 0.2 for c in centre[:2]] + [centre[2]]
		u = unit([rng.gauss(0, 1) for _ in range(3)])
		v = [rng.gauss(0, 1) for _ in range(3)]
		v = unit([a - dot(u, v) * b for a, b in zip(v, u)])
		size = 2.0 ** rng.uniform(-1.0, 2.0) if near_eye else 2.0 ** rng.uniform(1.0, 7.0)
		a, b = size * rng.uniform(0.4, 1.0), size * rng.uniform(0.4, 1.0)
		shape = [[c + s * a * p + q * b * r for c, p, r in zip(centre, u, v)]
			for s, q in ((-1, -1), (1, -1), (1, 1), (-1, 1))]
		for turn in range(4):
			corners = [tuple(raw(x) for x in shape[(k + turn) & 3]) + (raw(k), raw(31 - k), raw(k * 8))
				for k in range(4)]
			faces.append((5, 0, raw(160 / 256), raw(160), corners))
	return faces


def vector(a, b):
	return [(b[n] - a[n]) / FIX16_ONE for n in range(3)]


def cross(a, b):
	return [a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]]


def dot(a, b):
	return sum(x * y for x, y in zip(a, b))


def area_of(polygon, normal):
	"""Twice the area of a polygon in a face's plane, signed by the way round it goes against the face's normal."""
	total = 0.0
	for i in range(1, len(polygon) - 1):
		total += dot(cross(vector(polygon[0], polygon[i]), vector(polygon[0], polygon[i + 1])), normal)
	return total


def on_line(p, a, b):
	side = vector(a, b)
	off = cross(side, vector(a, p))
	return math.sqrt(dot(off, off) / dot(side, side)) <= math.sqrt(dot(side, side)) * 8 / FIX16_ONE + 64 / FIX16_ONE


def along(p, a, b):
	side = vector(a, b)
	return dot(vector(a, p), side) / dot(side, side)


def quads_wrong(corners, left, quads):
	"""Why the quads of a textured face cut by both planes are wrong, None when they are not. left is what the cut
	leaves in exact integers, corners the face's own."""
	normal = cross(vector(corners[0], corners[1]), vector(corners[0], corners[3]))
	length = math.sqrt(dot(normal, normal))
	normal = [v / length for v in normal]
	whole = area_of(left, normal)
	# A side of the face is left when two corners of what is left are on its line
	sides = [any(on_line(left[i], corners[s], corners[(s + 1) & 3]) and on_line(left[(i + 1) % len(left)], corners[s],
		corners[(s + 1) & 3]) and math.dist(left[i][:3], left[(i + 1) % len(left)][:3]) > 0.05 * FIX16_ONE
		for i in range(len(left))) for s in range(4)]
	# The cover: every quad turns the face's way or not at all, and their areas add up to what is left's
	areas = [area_of(q, normal) for q in quads]
	slack = abs(whole) * 0.002 + 0.05
	if any(a * whole < 0 and abs(a) > slack for a in areas):
		return "a quad turned the other way"
	if abs(sum(areas) - whole) > slack:
		return "the quads cover %.2f of %.2f" % (sum(areas) / 2, whole / 2)
	if not (sides[1] and sides[3]) and not (sides[0] and sides[2]):
		return None
	# A quad on a shorter part of a side than sides counts is on it too, so both pairs are asked
	a, b, c, d = quads[0]
	columns = (on_line(a, corners[3], corners[0]) and on_line(d, corners[3], corners[0])
		and on_line(b, corners[1], corners[2]) and on_line(c, corners[1], corners[2])
		and along(a, corners[3], corners[0]) > along(d, corners[3], corners[0])
		and along(b, corners[1], corners[2]) < along(c, corners[1], corners[2]))
	rows = (on_line(a, corners[0], corners[1]) and on_line(b, corners[0], corners[1])
		and on_line(c, corners[2], corners[3]) and on_line(d, corners[2], corners[3])
		and along(a, corners[0], corners[1]) < along(b, corners[0], corners[1])
		and along(d, corners[2], corners[3]) > along(c, corners[2], corners[3]))
	if not columns and not rows:
		return "no two sides of the first quad are on the face's: %r" % [tuple(round(v / FIX16_ONE, 2) for v in p[:3])
			for p in quads[0]]
	return None


def quads_of(line):
	"""The quads of a line of mode 5: each four corners of six numbers."""
	return [[tuple(line[q * 24 + k * 6:q * 24 + k * 6 + 6]) for k in range(4)] for q in range(len(line) // 24)]


def check_quads(exe, exe_unchosen, count=600):
	"""#1227, #1230: see quads_wrong. A textured face cut with four corners or more left is judged, whichever planes cut
	it. One left with fewer, one not cut and one the fan drew right are drawn with the same quads as without the
	choice."""
	rng = random.Random(1227)
	planar = both_faces(rng, count) + turned_faces(random.Random(1230), count * 4)
	faces = list(planar)
	# And faces anywhere, not in a plane: only what they are not to change
	for camera, distance, near in cameras():
		faces += [(5,) + random_face(rng, 8, camera, distance, near)[1:] for _ in range(500)]
	new = run(exe, faces, textured=True, values=True)
	old = run(exe_unchosen, faces, textured=True, values=True)
	failures, others = [], []
	judged = {name: [0, 0] for name in ("near alone", "guard alone", "both")}
	for i, (face, got, was) in enumerate(zip(faces, new, old)):
		left = model(face)
		by_near = any(-p[2] < face[2] for p in face[4])
		by_guard = left != model(face, 1)
		# Faces out of a plane, and ones the exact cut and the 32-bit one leave nothing of
		if len(left) < 4 or not (by_near or by_guard) or i >= len(planar) or not quads_of(got):
			if (len(left) < 4 or not (by_near or by_guard)) and got != was:
				others.append("face %d (%r), of %d corners: was %r, now %r" % (i, face, len(left), was, got))
			continue
		quads = quads_of(got)
		# A first quad with a side of no length, two corners a plane's cut left together, can't be told right from wrong
		first = quads_of(was)[0]
		if (got != was and all(math.dist(first[k][:3], first[k - 1][:3]) > 0.05 * FIX16_ONE for k in range(4))
				and quads_wrong(face[4], left, quads_of(was)) is None):
			others.append("face %d (%r), right before: was %r, now %r" % (i, face, was, got))
		name = "both" if by_near and by_guard else "near alone" if by_near else "guard alone"
		judged[name][0] += 1
		why = quads_wrong(face[4], left, quads)
		if why:
			judged[name][1] += 1
			failures.append("face %d, cut by %s: %s" % (i, name, why))
	print("quads: %d faces; cut with four corners or more left, %s; %d drawn otherwise for nothing" % (len(faces),
		", ".join("%s %d judged %d wrong" % (name, n, bad) for name, (n, bad) in judged.items()), len(others)))
	return failures + others, judged


def limit_room():
	"""The corners render.c gives the limit's cut room to leave."""
	source = RENDER_C.read_text(encoding="utf-8")
	sides = int(re.search(r"#define INNER_SIDES\s+(\d+)", source).group(1))
	if not re.search(r"#define INNER_CORNERS_MAX\s+\(POLYGON_CORNERS \+ INNER_SIDES\)", source):
		sys.exit("render.c: INNER_CORNERS_MAX isn't what this reads")
	return 4 + sides


def main():
	parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
	parser.add_argument("--cc", default="gcc", help="host C compiler (default gcc)")
	parser.add_argument("--keep", metavar="DIR", help="build there and keep it")
	parser.add_argument("--control", action="store_true", help="the cut without the far test must fail")
	args = parser.parse_args()
	base = Path(args.keep) if args.keep else Path(tempfile.mkdtemp(prefix="mic3d_clip_"))
	base.mkdir(parents=True, exist_ok=True)
	try:
		(base / "old").mkdir(exist_ok=True)
		(base / "now").mkdir(exist_ok=True)
		old = build(args.cc, base / "old", True)
		if args.control:
			cut, pieces = check_far(old), check_pieces(old)
			for f in cut[:3] + pieces[:3]:
				print("  " + f)

			def broken(k):
				(base / ("limit%d" % k)).mkdir(exist_ok=True)
				return check_limit(build(args.cc, base / ("limit%d" % k), False, LIMIT_CONTROLS[k]), limit_room())
			with ThreadPoolExecutor(len(LIMIT_CONTROLS)) as pool:
				seen = list(pool.map(broken, range(len(LIMIT_CONTROLS))))
			for (what, _, _), found in zip(LIMIT_CONTROLS, seen):
				print("control: %s: %s" % (what, "%d wrong, %s" % (len(found), found[0]) if found else
					"FAILED, the check passes"))
			if not all(seen):
				return 1
			(base / "unchosen").mkdir(exist_ok=True)
			unchosen = build(args.cc, base / "unchosen", False, unchosen=True)
			unfixed, judged = check_quads(unchosen, unchosen)
			seen = all(bad > 0 for _, bad in judged.values())
			print("control: the quad by the face's sides taken out: %s" % ("%d faces wrong, %s" % (len(unfixed), unfixed[0])
				if seen else "FAILED, the check passes for some planes: %r" % judged))
			if not seen:
				return 1
			(base / "unplaced").mkdir(exist_ok=True)
			moved = check_places(build(args.cc, base / "unplaced", False, unplaced=True))
			# The pair A and B, C alone and D alone, past each plane, with each camera and each cut
			counts = [sum(f.startswith(k) for f in moved) for k in ("AB ", "C left ", "D left ")]
			only = counts == [2 * 2 * len(PLANES)] * 3 and len(moved) == sum(counts)
			print("control: the textured corners' places taken out: %s" % ("%d wrong: A and B's %d, C left %d, D left %d"
				% (len(moved), *counts) if only else "FAILED, %d wrong: %r" % (len(moved), moved[:3])))
			if not only:
				return 1
			print("control: %s" % ("OK, the old code is wrong on %d faces cut and %d in pieces" % (len(cut), len(pieces))
				if cut and pieces else "FAILED, the old code passes: the check proves nothing"))
			return 0 if cut and pieces else 1
		now = build(args.cc, base / "now", False)
		(base / "unplaced").mkdir(exist_ok=True)
		unplaced = build(args.cc, base / "unplaced", False, unplaced=True)
		(base / "unchosen").mkdir(exist_ok=True)
		unchosen = build(args.cc, base / "unchosen", False, unchosen=True)
		failures = (check_quads(now, unchosen)[0] + check_far(now) + check_pieces(now) + check_same(old, now) + check_same_pieces(old, now)
			+ check_limit(now, limit_room()) + check_places(now) + check_others(unplaced, now))
		for f in failures[:10]:
			print("  " + f)
		print("FAILED: %d" % len(failures) if failures else "OK")
		return 1 if failures else 0
	finally:
		if not args.keep:
			shutil.rmtree(base, ignore_errors=True)


if __name__ == "__main__":
	sys.exit(main())
