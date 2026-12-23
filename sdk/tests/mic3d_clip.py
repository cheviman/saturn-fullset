#!/usr/bin/env python3
"""
Name:         mic3d_clip.py
Description:  libmic3d's cut of a face by the near plane and the guard planes with corners far from the eye (#964),
              on the PC: render.c's own text, compiled with mic3d_clip/host.c's stand-ins, against the same cut in
              Python's exact integers (and the issue's floor in floating point). It checks faces with a corner on each side of the distance the 32-bit cut holds, faces
              anywhere fix16 holds, and that the 64-bit cut gives the same corners bit for bit where the 32-bit one
              holds (so those faces' command lists are as they were). For a face drawn as pieces it checks every
              piece's corners, with corners over 32768 units apart too.
Version:      0.2.0
Created:      22-12-2026
Modified:     23-12-2026
Author:       Sebastian Toyos

    py sdk/tests/mic3d_clip.py [--cc gcc] [--keep DIR]
    py sdk/tests/mic3d_clip.py --control [--cc gcc]

--control builds the cut without the tests of a far corner, as it was before #964 and #980: the far faces must then
differ in both, or the check proves nothing.
"""

import argparse
import math
import random
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parent.parent
RENDER_C = ROOT / "sdk" / "janus" / "libmic3d" / "render.c"
HOST_C = HERE / "mic3d_clip" / "host.c"

FIX16_ONE = 65536
# render.c CLIP_GUARD: VDP1_VERTEX_MAX - 1.
CLIP_GUARD = 1022
# The tests of a far corner, taken out by --control: the cut's (#964) and the pieces' (#980).
FAR_TEST = "if (__builtin_expect(far_bits >= (limit << 1), 0)) {"
PIECES_TEST = "const bool far = ((far_bits & (PIECES_SPAN_BIAS << 1)) != 0);"

INT32_MAX = (1 << 31) - 1
# render.c CLIP_MADE_MAX: the corners a cut can make.
CLIP_MADE_MAX = 24

DEFINES = ("VDP1_VERTEX_MAX", "CLIP_GUARD", "CLIP_GUARD_X_MAX", "CLIP_GUARD_X_MIN", "CLIP_GUARD_Y_MAX",
	"CLIP_GUARD_Y_MIN", "CLIP_GUARD_NONE", "CLIP_PLANES", "CLIP_SPAN_MAX", "CLIP_LIMIT_MAX", "POLYGON_CORNERS",
	"CLIP_MADE_MAX", "CLIP_CORNERS_MAX", "ORTHO_SIZE_UNGUARDED", "OFF_MARGIN", "OFF_DISTANCE_MIN",
	"SUBDIVIDE_START", "SUBDIVIDE_END", "PIECES_SPAN_BIAS")
FUNCTIONS = ("_clip_limit_calculate", "_clip_corner_colors_lerp", "_clip_lerp_wide", "_clip_guards_past",
	"_clip_plane_cut", "_clip_plane_cut_far", "_clip_corners_cut_far", "_clip_corners_cut", "_perspective_update",
	"_orthographic_update", "_clip_corner_lerp_far", "_clip_corner_lerp", "_subdivide_row", "_subdivide_row_calculate",
	"_subdivide_row_calculate_far", "_pipeline_subdivide")
TYPES = ("clip_corner_t", "subdivide_point_t")


def extract(source):
	"""render.c's own text of what the cut takes, as two headers: its macros and types, and each function with a
	declaration of each before them."""
	lines = source.replace("\r\n", "\n").split("\n")
	out = []
	for name in DEFINES:
		found = [line for line in lines if re.match(r"#define %s\s" % name, line)]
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


def build(cc, directory, control):
	source = RENDER_C.read_text(encoding="utf-8")
	types, code = extract(source)
	(directory / "clip_types.h").write_text(types, encoding="utf-8")
	if control:
		for test, off in ((FAR_TEST, "if (false) {"), (PIECES_TEST, "const bool far = false; (void)far_bits;")):
			if code.count(test) != 1:
				sys.exit("control: %r is not in render.c's text once" % test)
			code = code.replace(test, off)
	(directory / "clip_code.h").write_text(code, encoding="utf-8")
	shutil.copy(HOST_C, directory / "host.c")
	exe = directory / "host.exe"
	cmd = [cc, "-O1", "-fwrapv", "-Wall", "-Wno-unused-function", "-I", str(directory), str(directory / "host.c"),
		"-o", str(exe)]
	r = subprocess.run(cmd, capture_output=True, text=True)
	if r.returncode != 0:
		sys.exit("host.c did not compile:\n" + r.stderr)
	return exe


def run(exe, cases):
	"""Each case is (far_direct, camera, near, distance, corners), corners four (x, y, z, r, g, b) raw fix16s.
	Returns what is left of each, a list of 6-tuples."""
	text = "".join("%d %d %d %d %s\n" % (c[0], c[1], c[2], c[3], " ".join(str(v) for k in c[4] for v in k))
		for c in cases)
	r = subprocess.run([str(exe)], input=text, capture_output=True, text=True)
	if r.returncode != 0:
		sys.exit("host.exe exit %d\n%s" % (r.returncode, r.stderr))
	out = []
	for line in r.stdout.splitlines():
		values = [int(v) for v in line.split()]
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


def model(case):
	"""The cut in Python's exact integers, as render.c states its arithmetic: each distance whole (a guard
	plane's reach (guard w) >> 16, w = -z), a corner at t = dc / (dc - dn) of its edge, both shifted right
	until the difference fits 32 bits, t toward zero in 16 bits, and each coordinate and channel
	a + ((t (b - a)) >> 16). No 32 bits to wrap in."""
	_, camera, near, distance, corners = case
	v = [tuple(k) for k in corners]
	guard = None if camera == 1 and distance <= 2 * CLIP_GUARD else (CLIP_GUARD << 32) // distance
	made = 0
	for plane in range(1 if guard is None else 5):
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
			print("control: %s" % ("OK, the old code is wrong on %d faces cut and %d in pieces" % (len(cut), len(pieces))
				if cut and pieces else "FAILED, the old code passes: the check proves nothing"))
			return 0 if cut and pieces else 1
		now = build(args.cc, base / "now", False)
		failures = check_far(now) + check_pieces(now) + check_same(old, now) + check_same_pieces(old, now)
		for f in failures[:10]:
			print("  " + f)
		print("FAILED: %d" % len(failures) if failures else "OK")
		return 1 if failures else 0
	finally:
		if not args.keep:
			shutil.rmtree(base, ignore_errors=True)


if __name__ == "__main__":
	sys.exit(main())
