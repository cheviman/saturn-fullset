#!/usr/bin/env python3
"""
Name:         fix16_mat44.py
Description:  gamemath's 4x4 matrix and 4-vector (#96) on the native emulator: writes the cases with their exact results
              into a header, builds sdk/tests/fix16_mat44 from a reference build of the sdk with it, runs the disc, and
              judges what it prints.
Version:      0.1.0
Created:      24-12-2026
Modified:     24-12-2026
Author:       Sebastian Toyos

The reference is Python's integers. A product's element is the exact sum of its four products, floored by 2^16 and kept
modulo 2^32, whichever matrix the result is written over (fix16_mat44.h). A length and a unit vector are compared with
the square root worked out with 64 more bits, within what fix16_vec4.h states: one step, or one part in 2^18, for a
length, and one step for a component. The disc prints a sum of every word it got, which is worked out here again, so one
that compared nothing can't pass. Each operation has a control in main.c (the sum rounded to the nearest, a point
without its translation, a matrix that wasn't transposed), which must miss.

    py sdk/tests/fix16_mat44.py <reference> [--keep FOLDER] [emulator options]
"""

import argparse
import math
import random
import re
import sys
from pathlib import Path

import framecheck
import sci_project

FRAMES = 1680		# a cap: the run stops on the last line (#621)
LAST_LINE = "done"
SEED = 96
RANDOM_CASES = 40
SMALL_CASES = 16

WORD = 1 << 32
ONE = 1 << 16
MIN, MAX = -(1 << 31), (1 << 31) - 1
EDGES = (0, 1, -1, ONE, -ONE, MAX, MIN, 0x7FFF, 0x8000, -0x8000, 0x12345, -0x54321)
OPS = ("mul", "mul_over_m0", "mul_over_m1", "vec4_mul", "pos3_mul", "transpose", "mat43_from", "vec4")
# fix16_vec4.h's bounds: a length's in steps and as a part of it, and a unit vector's component's in steps.
LENGTH_STEPS = 1
LENGTH_PART = 1 / (1 << 18)
UNIT_STEPS = 1
ROOT_BITS = 64


def wrap(v):
	return ((v - MIN) % WORD) + MIN


def dot(a, b):
	return wrap(sum(x * y for x, y in zip(a, b)) >> 16)


def rows(m):
	return [m[i * 4:i * 4 + 4] for i in range(4)]


def exact(op, m, arg):
	"""The 16 words op gives, 0 for the ones it doesn't write."""
	if op.startswith("mul"):
		return [dot(row, column) for row in rows(m) for column in zip(*rows(arg))]
	if op == "vec4_mul":
		out = [dot(row, arg[:4]) for row in rows(m)]
	elif op == "pos3_mul":
		out = [dot(row, arg[:3] + [ONE]) for row in rows(m)]
	elif op == "transpose":
		out = [v for column in zip(*rows(m)) for v in column]
	elif op == "mat43_from":
		out = m[:12] + [0, 0, 0, ONE]
	else:
		a, b = m[:4], arg[:4]
		out = ([wrap(x + y) for x, y in zip(a, b)] + [wrap(x - y) for x, y in zip(a, b)]
			+ [wrap(x * b[0] >> 16) for x in a] + [dot(a, b)] * 2)
	return out + [0] * (16 - len(out))


def matrices(rng):
	"""(m, arg) pairs: edges in every place, the sums that wrap, the whole range, and a few units."""
	n = len(EDGES)
	yield from ([[EDGES[(k + i) % n] for i in range(16)], [EDGES[(k * 5 + i * 7) % n] for i in range(16)]] for k in range(n))
	yield [MIN] * 16, [MIN] * 16
	yield [MAX] * 16, [MAX] * 16
	for limit, count in ((MAX, RANDOM_CASES), (4 * ONE, SMALL_CASES)):
		for _ in range(count):
			yield [rng.randrange(-limit - 1, limit + 1) for _ in range(16)], [rng.randrange(-limit - 1, limit + 1) for _ in range(16)]


def vectors(rng):
	yield from ([0, 0, 0, 0], [0, 0, 0, 1], [0, -1, 0, 0], [ONE, 0, 0, 0], [ONE] * 4, [MIN] * 4, [MAX] * 4, [MIN, MAX, 1, -1],
		[1, 1, 1, 1], [0x1FFFFF] * 4, [0x200000] * 4, [0xFFFFF] * 4, [0x100000] * 4)
	for bits in range(2, 32):
		yield [rng.randrange(-(1 << bits), 1 << bits) for _ in range(4)]


def checksum(words):
	h = 0x811C9DC5
	for w in words:
		for shift in (24, 16, 8, 0):
			h = ((h ^ ((w >> shift) & 0xFF)) * 0x01000193) % WORD
	return h


def write_header(path):
	"""cases.h; returns {op: (cases, sum)} and the unit vectors' inputs."""
	rng = random.Random(SEED)
	braces = lambda words: "{ " + ", ".join(f"(fix16_t)0x{w % WORD:08X}" for w in words) + " }"
	lines = ["/* Written by fix16_mat44.py: the cases and their exact results (#96). */"]
	expected = {}
	for op in OPS:
		cases = [(m, arg, exact(op, m, arg)) for m, arg in matrices(rng)]
		lines.append(f"static const test_case_t _cases_{op}[] = {{")
		lines += ["\t{ " + ", ".join(braces(words) for words in case) + " }," for case in cases]
		lines.append("};")
		expected[op] = len(cases), checksum(w for case in cases for w in case[2])
	units = list(vectors(rng))
	lines += ["static const fix16_vec4_t _units[] = {", *(f"\t{braces(v)}," for v in units), "};"]
	path.write_text("\n".join(lines) + "\n", encoding="utf-8", newline="\n")
	return expected, units


def check_units(units, got):
	"""The problems of the lengths and unit vectors, and the largest errors found."""
	problems, worst_length, worst_unit = [], 0.0, 0.0
	for i, v in enumerate(units):
		if i not in got:
			problems.append(f"unit {i}: not printed")
			continue
		length, *unit = got[i]
		# The length in steps, with ROOT_BITS bits below the step.
		root = math.isqrt(sum(c * c for c in v) << (2 * ROOT_BITS))
		true = root / (1 << ROOT_BITS)
		off = abs(length - min(true, MAX))
		if off > max(LENGTH_STEPS, true * LENGTH_PART):
			problems.append(f"unit {i} {v}: length {length} steps, {true:.2f} exact")
		worst_length = max(worst_length, off if true < 32 * ONE else 0)
		for c, u in zip(v, unit):
			off = abs(u - ((c << (16 + ROOT_BITS)) / root if root else 0))
			worst_unit = max(worst_unit, off)
			if off > UNIT_STEPS:
				problems.append(f"unit {i} {v}: component {u} is {off:.2f} steps off")
	return problems, worst_length, worst_unit


def judge(lines, expected, units):
	problems = []
	ops = {m[1]: (int(m[2]), int(m[3]), int(m[4]), int(m[5], 16)) for line in lines
		if (m := re.fullmatch(r"op (\w+) (\d+) (\d+) (\d+) ([0-9A-F]{8})", line))}
	for op, (cases, total) in expected.items():
		count, misses, control, got = ops.get(op, (0, 0, 0, 0))
		good = count == cases and misses == 0 and control > 0 and got == total
		print(f"{'ok  ' if good else 'FAIL'} {op}: {count} of {cases} cases, {misses} missed, the control missed {control}, "
			f"sum {got:08X} for {total:08X}")
		if not good:
			problems.append(op)
	got = {int(m[1]): [wrap(int(w, 16)) for w in m[2].split()] for line in lines
		if (m := re.fullmatch(r"unit (\d+)((?: [0-9A-F]{8}){5})", line))}
	bad, worst_length, worst_unit = check_units(units, got)
	print(f"{'FAIL' if bad else 'ok  '} length and unit vector: {len(got)} of {len(units)} vectors, a component {worst_unit:.3f} "
		f"steps off at most, a length under 32.0 {worst_length:.3f}")
	# The judge's own control: a unit vector two steps off.
	moved = {**got, 4: [got[4][0], got[4][1] + 2, *got[4][2:]]} if 4 in got else {}
	if len(check_units(units, moved)[0]) != len(bad) + 1:
		bad.append("control: a component two steps off was not found")
	return problems + bad


def main():
	parser = argparse.ArgumentParser(description="gamemath's 4x4 matrix and 4-vector (#96) on the native emulator.")
	parser.add_argument("reference", help="the reference build of the sdk (its CMakeCache.txt)")
	parser.add_argument("--keep", metavar="FOLDER", help="build and run in this folder and keep it")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()
	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(f"fix16_mat44.py: {e}")
		return 2
	base = sci_project.folder(args.keep, "janus-fix16_mat44-")
	try:
		(base / "generated").mkdir(exist_ok=True)
		expected, units = write_header(base / "generated/cases.h")
		_, entries = sci_project.sdk_folder(args.reference)
		sci_project.build(entries, Path(__file__).resolve().parent / "fix16_mat44", base,
			[f"-DTEST_CASES_DIR={(base / 'generated').as_posix()}"])
		lines = sci_project.run_disc(run, base, "fix16_mat44", FRAMES, until=LAST_LINE)
	except sci_project.ProjectError as e:
		print(e)
		return 1
	finally:
		sci_project.remove(args.keep, base)
	if LAST_LINE not in lines:
		print("FAIL: the program did not reach its end")
		return 1
	problems = judge(lines, expected, units)
	for problem in problems:
		print(f"FAIL {problem}")
	print(f"fix16_mat44: {'FAIL' if problems else 'PASS'}")
	return 1 if problems else 0


if __name__ == "__main__":
	sys.exit(main())
