#!/usr/bin/env python3
"""
Name:         screen_plane.py
Description:  gamemath's fix16_screen_plane.h against the exact arithmetic (#484, #615): the plane's depth ramp over
              the screen, each value exact and rounded to the nearest fix16, the matrix's z column turned, and the plane's
              depth with its scales and its numbers in a table (#947)
Version:      0.3.0
Created:      09-12-2026
Modified:     25-12-2026 (0.3.0: the depth, the scales and the numbers, #947)
              24-12-2026 (0.2.0: over sdk/host and gamemath's own headers and sources, #960)
              21-12-2026 (0.1.1: the rounding control follows the quotient by products, #927)
Author:       Sebastian Toyos

    py sdk/tests/screen_plane.py [--cc gcc]

The cases: the matrices of spec/sgl/records/slScrMatSet.txt (SGL's slScrMatSet on TV_320x224, #250) at 320x224, the
same matrices at every width and height SGL's resolutions have (320, 352, 640 and 704 by 224, 240, 256, 448, 480 and
512), the edges (0, 1, -1, the largest and -2^31 in x and y, and the translation's z at -1, 0 and 1), and 20000
seeded random ones, with the spans 511 and 1023. The reference is Python's exact fractions (the file header's
formulas), rounded to the nearest, a half away from zero: every value must be it. The turn's cases are checked
against the 32-bit negation of the z column. The depth's cases (#947) are the matrices of
spec/sgl/records/scroll_ktable.txt and seeded random ones whose depths fit a fix16, each against the header's
formulas in whole numbers: the depth, its least and its reach at the corners, the largest shift that keeps both
bounds, tried one by one, the numbers rounded from the exact fraction, and 512 scales between the least depth and the
largest. It builds over sdk/host and gamemath's own
headers and sources (host_gamemath.py).

The controls: copies of the header with the rounding taken out (truncation), with the side of the plane read from
the translation's z at 0 too, with the turn negating the translation's z as well, with the depth's side turned, with
the reach from the corners alone, with the numbers cut and with the scales' step cut must each fail; the copy
itself, run as a control would be, must pass. The exit code is 0 when everything passes.

It also prints how far SGL's own rule (q = S / 511 rounded down, then divided by q) is from the exact ramp on the
records' matrices: scroll.c's exception over the call.
"""

import argparse
import os
import random
import shutil
import subprocess
import sys
import tempfile
from fractions import Fraction

import host_gamemath

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.normpath(os.path.join(HERE, "..", ".."))
GAMEMATH = os.path.join(ROOT, "sdk", "janus", "libjanus", "gamemath")
HEADER = os.path.join(GAMEMATH, "gamemath", "fix16", "fix16_screen_plane.h")
DRIVER = os.path.join(HERE, "screen_plane", "screen_plane_driver.c")
RECORDS = os.path.join(ROOT, "spec", "sgl", "records", "slScrMatSet.txt")

WIDTHS = (320, 352, 640, 704)
HEIGHTS = (224, 240, 256, 448, 480, 512)
SPANS = (511, 1023)
SEED = 615
RANDOM_CASES = 20000
M32 = 0xFFFFFFFF

# (name, text in the header, broken text): each must make the check fail.
CONTROLS = [
	("the rounding taken out", "(n * a) + (s / 2) - (q * s)", "(n * a) - (q * s)"),
	("the plane's side from z at 0 too", "if (plane->translation.z > 0) {\n\t\tx = ",
	 "if (plane->translation.z >= 0) {\n\t\tx = "),
	("the translation's z turned too", "\t\tm->rotation.row[i].z = (fix16_t)((uint32_t)0 - (uint32_t)m->rotation.row[i].z);\n\t}\n",
	 "\t\tm->rotation.row[i].z = (fix16_t)((uint32_t)0 - (uint32_t)m->rotation.row[i].z);\n\t}\n"
	 "\tm->translation.z = (fix16_t)((uint32_t)0 - (uint32_t)m->translation.z);\n"),
	("the depth's side turned", "\t\tdepth->start = -start;\n", "\t\tdepth->start = start;\n"),
	("the reach from the corners alone", "depth->start + w + h, w, h, w + h };", "depth->start + w + h };"),
	("the numbers cut", " << bits) + ((uint32_t)distance / 2);", " << bits);"),
	("the scales' step cut", "if (scale->gathered >= scale->steps) {", "if (0) {"),
]
KTABLE = os.path.join(ROOT, "spec", "sgl", "records", "scroll_ktable.txt")
FIX16_MAX = 0x7FFFFFFF
FIX16_BEHIND = -0x80000000
DEPTH_CASES = 20000
SCALE_CASES = 300
TABLE_ONE = 7			# the table's number n holds 2^7 / n


def s32(value):
	value &= M32
	return value - (1 << 32) if value & 0x80000000 else value


def nearest(f):
	"""A fraction rounded to the nearest whole number, a half away from zero."""
	n, d = abs(f.numerator), f.denominator
	q = (2 * n + d) // (2 * d)
	return q if f >= 0 else -q


def exact_ramp(x, y, tz, width, height, span):
	if tz > 0:
		x, y = s32(-x), s32(-y)
	w, h = (width - 1) * abs(x), (height - 1) * abs(y)
	s = w + h
	if s == 0:
		return (0, 0, 0)
	a = span << 16
	start = (w if x < 0 else 0) + (h if y < 0 else 0)
	return (s32(nearest(Fraction(start * a, s))), s32(nearest(Fraction(y * a, s))), s32(nearest(Fraction(x * a, s))))


def records():
	"""(x, y, tz) of every matrix slScrMatSet got in the records: the 12 FIXED before "->"."""
	out = []
	for line in open(RECORDS, encoding="utf-8"):
		if not (line.startswith("set ") or line.startswith("conv ")):
			continue
		words = line.split()
		arrow = words.index("->")
		m = [s32(int(v, 16)) for v in words[arrow - 12:arrow]]
		table = [int(v, 16) for v in words[arrow + 1:arrow + 25]]
		out.append((m[2], m[5], m[11], table))
	return out


def top_bit(v):
	return v.bit_length() - 1 if v else 0


def exact_depth(x, y, z, tz, cx, cy, view, width, height, largest):
	"""What "d" prints for the case, from the header's formulas in whole numbers."""
	side = 1 if tz > 0 else -1
	start, line, dot = side * (cx * x + cy * y + ((view * z) >> 16)), side * -y, side * -x
	distance = min(abs(tz), FIX16_MAX)
	w, h = (width - 1) * dot, (height - 1) * line
	corners = (start, start + w, start + h, start + w + h)
	reach = max(abs(v) for v in corners + (w, h, w + h))
	one = min((1 << (TABLE_ONE + 32)) // distance, FIX16_MAX) if distance else FIX16_MAX
	shift = 0
	if reach or largest:
		shift = next(e for e in range(31, -64, -1)
			if (not reach or top_bit(one) + top_bit(reach) + 2 + e <= 44) and (not largest or top_bit(largest) + 1 + e <= 18))

	def number(v):
		size = min(nearest(Fraction(abs(v) << (TABLE_ONE + 16 + shift), distance)), FIX16_MAX) if distance else FIX16_MAX
		return -size if v < 0 else size
	return (start, line, dot, distance, min(corners), reach, shift, number(start), number(line), number(dot))


def exact_scales(distance, least, span, steps):
	out = []
	for j in range(steps + 1):
		depth = least + span * j // steps
		out.append(FIX16_BEHIND if depth < 0 else min((distance << 16) // depth, FIX16_MAX) if depth else FIX16_MAX)
	return tuple(out)


def depth_cases():
	"""The depth's cases and the scales' ones."""
	matrices = []
	for line in open(KTABLE, encoding="utf-8"):
		words = line.split()
		if "->" in words and words.index("->") == 13:
			m = [s32(int(v, 16)) for v in words[1:13]]
			matrices.append((m[2], m[5], m[8], m[11], max(abs(m[k]) for k in (0, 1, 3, 4, 6, 7))))
	depths = [(x, y, z, tz, w // 2, h // 2, (w // 2) << 16, w, h, a) for x, y, z, tz, a in matrices
		for w, h in ((320, 224), (704, 480))]
	rng = random.Random(SEED)
	while len(depths) < DEPTH_CASES:
		bits = rng.choice((1, 4, 8, 16, 17, 20))
		x, y, z = (rng.randrange(-(1 << bits), (1 << bits) + 1) for _ in range(3))
		w, h = rng.choice(WIDTHS), rng.choice(HEIGHTS)
		tz = rng.choice((0, 1, -1, 0x10000, -FIX16_MAX - 1, FIX16_MAX, rng.randrange(-(1 << 31), 1 << 31),
			rng.randrange(-(1 << 24), 1 << 24)))
		depths.append((x, y, z, tz, w // 2, h // 2, rng.randrange(1, 1024 << 16), w, h, rng.choice((0, rng.randrange(1 << 20)))))
	depths = [case for case in depths if exact_depth(*case)[5] < 1 << 31]
	scales = []
	for case in rng.sample(depths, SCALE_CASES):
		start, line, dot, distance, least, _reach, *_ = exact_depth(*case)
		span = (case[7] - 1) * abs(dot) + (case[8] - 1) * abs(line)
		if least + span <= FIX16_MAX:
			scales.append((distance, least, span, 511))
	return depths, scales


def cases(recs):
	ramps = []
	for x, y, tz, _table in recs:
		ramps.append((x, y, tz, 320, 224, 511))
		for width in WIDTHS:
			for height in HEIGHTS:
				ramps.append((x, y, tz, width, height, 511))
	edges = (0, 1, -1, 0x7FFFFFFF, -0x80000000, 0x10000, -0x10000)
	for x in edges:
		for y in edges:
			for tz in (-1, 0, 1):
				for span in SPANS:
					ramps.append((x, y, tz, 704, 512, span))
					ramps.append((x, y, tz, 2, 2, span))
	rng = random.Random(SEED)
	for _ in range(RANDOM_CASES):
		bits = rng.choice((8, 16, 17, 24, 31))
		x = rng.randrange(-(1 << bits), 1 << bits)
		y = rng.randrange(-(1 << bits), 1 << bits)
		ramps.append((s32(x), s32(y), rng.choice((-0x10000, -1, 0, 1, 0x50000)), rng.choice(WIDTHS + (2, 2048)),
			rng.choice(HEIGHTS + (2, 2048)), rng.choice(SPANS)))
	turns = [(rng.randrange(-(1 << 31), 1 << 31), rng.randrange(-(1 << 31), 1 << 31), rng.randrange(-(1 << 31), 1 << 31),
		rng.randrange(-(1 << 31), 1 << 31), rng.randrange(-(1 << 31), 1 << 31), rng.randrange(-(1 << 31), 1 << 31))
		for _ in range(1000)]
	turns.append((-0x80000000, 0, 0x7FFFFFFF, -0x80000000, 1, -1))
	return ramps, turns


def check(cc, header_dir, objects, folder, ramps, turns, depths, scales):
	"""The problems the header in header_dir gives: [] when every value is the exact one."""
	exe = os.path.join(folder, "screen_plane_driver.exe")
	build = subprocess.run([cc, "-std=c11", "-O2", "-Wall", "-Wextra", "-Werror", "-I", str(header_dir),
		*host_gamemath.flags(), DRIVER, *objects, "-o", exe, *host_gamemath.libraries()], capture_output=True, text=True)
	if build.returncode != 0:
		return [f"the driver didn't build: {(build.stdout + build.stderr)[-1500:]}"]
	lines = [f"r {x} {y} {tz} {w} {h} {span}" for x, y, tz, w, h, span in ramps] + \
		["m " + " ".join(str(v) for v in t) for t in turns] + \
		["d " + " ".join(str(v) for v in d) for d in depths] + ["s " + " ".join(str(v) for v in s) for s in scales]
	run = subprocess.run([exe], input="\n".join(lines) + "\n", capture_output=True, text=True)
	got = run.stdout.split("\n")
	if run.returncode != 0 or len(got) < len(lines):
		return [f"the driver stopped (exit {run.returncode}) after {len(got)} of {len(lines)} lines"]
	problems = []
	for case, out in zip(ramps, got):
		want = exact_ramp(*case)
		if tuple(int(v) for v in out.split()) != want:
			problems.append(f"ramp {case}: {out} where the exact one is {want}")
	for case, out in zip(turns, got[len(ramps):]):
		want = (s32(-case[0]), s32(-case[1]), s32(-case[2]), case[3], case[4], case[5])
		if tuple(int(v) for v in out.split()) != want:
			problems.append(f"turn {case}: {out} where {want}")
	got = got[len(ramps) + len(turns):]
	for what, rule, some in (("depth", exact_depth, depths), ("scales", exact_scales, scales)):
		for case, out in zip(some, got):
			want = rule(*case)
			values = tuple(int(v) for v in out.split())
			if values != want:
				k = next((k for k, pair in enumerate(zip(values, want)) if pair[0] != pair[1]), -1)
				problems.append(f"{what} {case}: value {k} is {values[k]} where the exact one is {want[k]}")
		got = got[len(some):]
	return problems


def sgl_distance(recs):
	"""How far SGL's rule (scroll.c's exception) is from the exact ramp on the records' matrices at 320x224."""
	worst = [Fraction(0)] * 3
	same = checked = 0
	for x, y, tz, table in recs:
		if 319 * abs(x) + 223 * abs(y) >= 1 << 31:
			continue
		e = exact_ramp(x, y, tz, 320, 224, 511)
		got = (table[21], s32(table[22]), s32(table[23]))
		checked += 1
		same += got == (e[0] & M32, e[1], e[2])
		xx, yy = (s32(-x), s32(-y)) if tz > 0 else (x, y)
		s = 319 * abs(xx) + 223 * abs(yy)
		if s == 0 or got == (0x7FFFFFFF, 0x7FFFFFFF, 0x7FFFFFFF):
			continue
		a = 511 << 16
		start = (319 * abs(xx) if xx < 0 else 0) + (223 * abs(yy) if yy < 0 else 0)
		for k, (value, exact) in enumerate(zip(got, (Fraction(start * a, s), Fraction(yy * a, s), Fraction(xx * a, s)))):
			worst[k] = max(worst[k], abs(Fraction(value) - exact))
	return checked, same, worst


def main():
	parser = argparse.ArgumentParser(description="gamemath's fix16_screen_plane.h against the exact arithmetic")
	parser.add_argument("--cc", default=os.environ.get("CC", "cc"))
	args = parser.parse_args()
	recs = records()
	ramps, turns = cases(recs)
	depths, scales = depth_cases()
	folder = tempfile.mkdtemp(prefix="screen-plane-")
	bad = 0
	try:
		objects, log = host_gamemath.objects(args.cc, folder)
		if objects is None:
			print(f"FAIL gamemath doesn't build on the PC:\n{log}")
			return 1
		problems = check(args.cc, GAMEMATH, objects, folder, ramps, turns, depths, scales)
		print(f"{'FAIL' if problems else 'ok  '} {len(ramps)} ramps, {len(turns)} turns, {len(depths)} depths and "
			f"{len(scales)} tables of scales against the exact values"
			+ (": " + "; ".join(problems[:5]) if problems else ""))
		bad += bool(problems)
		text = open(HEADER, encoding="utf-8").read()
		for name, old, new in CONTROLS:
			copy = os.path.join(folder, name.replace(" ", "_").replace("'", ""))
			os.makedirs(os.path.join(copy, "gamemath", "fix16"))
			if text.count(old) != 1:
				print(f"FAIL control {name}: the header has {text.count(old)} of its text")
				bad += 1
				continue
			open(os.path.join(copy, "gamemath", "fix16", "fix16_screen_plane.h"), "w", encoding="utf-8",
				newline="\n").write(text.replace(old, new))
			got = check(args.cc, copy, objects, folder, ramps, turns, depths, scales)
			built = got and not got[0].startswith("the driver didn't build")
			print(f"{'ok  ' if built else 'FAIL'} control {name}: "
				+ (f"{len(got)} cases fail, as they must" if built else (got[0] if got else "nothing fails")))
			bad += not built
	finally:
		shutil.rmtree(folder, ignore_errors=True)
	checked, same, worst = sgl_distance(recs)
	print(f"SGL's rule on the records' {checked} matrices (scroll.c's exception): the exact ramp is {same} of them; "
		f"SGL's KAst, dKAst and dKAx are off it by up to {float(worst[0]):.1f}, {float(worst[1]):.1f} and "
		f"{float(worst[2]):.1f} units of 1/65536")
	print("ok" if bad == 0 else f"FAIL {bad}")
	return 1 if bad else 0


if __name__ == "__main__":
	sys.exit(main())
