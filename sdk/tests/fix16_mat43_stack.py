#!/usr/bin/env python3
"""
Name:         fix16_mat43_stack.py
Description:  gamemath's matrix stack and in-place transforms test (#569) on the native emulator: writes the cases and
              their exact results (Python's integers, floored as fix16_mat43_stack.h states) into a header, builds
              sdk/tests/fix16_mat43_stack from a reference build of the sdk with it, runs the disc with --sci-out,
              and checks what the disc compared: every result of gamemath's exact, and the control (each sum rounded
              to the nearest step instead) missing.
Version:      0.4.0
Created:      08-12-2026
Modified:     21-12-2026 (0.4.0: the matrix products with the result over an operand, #927),
              21-12-2026 (0.3.0: the inverse in place, #941),
              16-12-2026 (0.2.1: frames counted from power on with the console drive's boot, #832),
              09-12-2026 (0.2.0: the runs stop on the program's last line, --sci-until, #621; the tree's Janus, #622)
Author:       Sebastian Toyos

Why on the emulator and not on the PC: the products are the SH-2's own code (mac.l, dmuls.l, xtrct), and a PC build
would replace exactly that. The reference is external: each element is the exact sum of its products in Python's
integers, floored by 2^16 and kept modulo 2^32, a rotation's negated sine the sine negated as a 32-bit word (the
header's contract); the inverse in place is the rotation transposed and the translation's three sums negated as
words, all three of the translation it was given (fix16_mat43.h, #941); and a product with the result over an operand
is the product of the operands as they came (#927): over the left matrix, over the right one with and without a
translation, over the one matrix given as both, and over the vector. The disc compares each element with it, and
prints per transform the cases, the misses of gamemath's function, the misses of the control, the control's misses on
the cases of whole steps, and a sum of every word gamemath's function gave, which this script works out again from
the exact results: a disc that compared nothing, or the wrong words, can't print it.

The cases: edge matrices (components 0, one step, -32768.0 and 32767.99998, 1.0 and its negative, half a step's
neighbours), the named overflows (sum_past_2_63: three products of -32768.0 by -32768.0, whose 64-bit sum wraps;
result_past_fix16: a floored sum past 32767.99998; translation_wraps: the translation's 32-bit add; min_sine: a
sine of -32768.0, whose negation is itself), cases of whole steps where rounding to the nearest changes nothing (the
control must pass those), and random ones over the whole 32-bit range and over small values. The random cases come
from a fixed seed, so every run builds the same disc.

The control is each sum rounded to the nearest step (2^15 added before the floor), in main.c: it must miss at least
one case of every transform and none of the whole steps', or the test could not tell the two apart.

    py sdk/tests/fix16_mat43_stack.py [reference] [--discs DIR] [--keep FOLDER] [emulator options]
"""

import argparse
import os
import random
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

import buildlog
import buildtree
import framecheck
import sci_project
from sci_out import parse_sci_out, read_cache

# SDK discs reach their program near frame 855 with the US BIOS; the program's few lines follow at once.
FRAMES = 1680
# The program's last line on the SCI, its main's printf("done\n") before it loops: the runs stop at the end of
# the frame it went out in, FRAMES only the cap (#621).
LAST_LINE = "done"

SEED = 569
RANDOM_CASES = 48
SMALL_CASES = 16

WORD = 1 << 32
ONE = 1 << 16
MIN = -(1 << 31)
MAX = (1 << 31) - 1

# main.c's transforms, in its order, and what each takes after the matrix: a matrix, a vector, a sine and cosine, or
# nothing. The last ones are the products with the result over an operand (#927).
OPS = (("mul", "matrix"), ("translate", "vector"), ("scale", "vector"), ("x_rotate", "sincos"),
	("y_rotate", "sincos"), ("z_rotate", "sincos"), ("invert", "none"),
	("mat43_mul_over_m0", "matrix"), ("mat43_mul_over_m1", "matrix"), ("mat43_mul_over_unmoved_m1", "matrix"),
	("mat33_mul_over_m0", "matrix"), ("mat33_mul_over_m1", "matrix"),
	("mat43_pos3_mul_over_v", "vector"), ("mat33_vec3_mul_over_v", "vector"),
	("mat43_mul_over_both", "none"), ("mat33_mul_over_both", "none"))
# The transforms whose argument, a matrix, has no translation.
UNMOVED = ("mat43_mul_over_unmoved_m1",)
ARG_WORDS = {"matrix": 12, "vector": 3, "sincos": 2, "none": 0}

# The stack's sequence, main.c's TEST_STACK_STEPS on a stack of three levels: what each call must return.
STACK_RETURNS = (1, 1, 0, 0, 1, 1, 0, 1)


def wrap(v):
	"""v modulo 2^32, as a signed 32-bit word."""
	return ((v - MIN) % WORD) + MIN


def floor16(v):
	"""The exact sum floored by 2^16, its low 32 bits (fix16_mat43_stack.h)."""
	return wrap(v >> 16)


def dot(a, b):
	return floor16(sum(x * y for x, y in zip(a, b)))


def rows(m):
	return [m[0:3], m[3:6], m[6:9]]


def translation(m):
	return m[9:12]


def exact(op, m, arg):
	"""The 12 words of op applied in place to m (rotation rows then translation), exactly."""
	r = rows(m)
	t = translation(m)
	if op.endswith("_mul_over_both"):
		arg = m
	if op.startswith("mat43_mul_over"):
		return exact("mul", m, arg)
	if op.startswith("mat33_mul_over"):
		return exact("mul", m, arg)[0:9] + t
	if op == "mat43_pos3_mul_over_v":
		return exact("translate", m, arg)
	if op == "mat33_vec3_mul_over_v":
		return m[0:9] + [dot(r[i], arg) for i in range(3)]
	if op == "mul":
		r1 = rows(arg)
		columns = [[r1[k][j] for k in range(3)] for j in range(3)]
		rot = [dot(r[i], columns[j]) for i in range(3) for j in range(3)]
		trans = [wrap(dot(r[i], translation(arg)) + t[i]) for i in range(3)]
		return rot + trans
	if op == "translate":
		return m[0:9] + [wrap(dot(r[i], arg) + t[i]) for i in range(3)]
	if op == "scale":
		return [floor16(r[i][k] * arg[k]) for i in range(3) for k in range(3)] + t
	if op == "invert":
		return [r[k][i] for i in range(3) for k in range(3)] + [wrap(-dot(r[i], t)) for i in range(3)]
	s, c = arg
	ns = wrap(-s)
	columns = {
		"x_rotate": {1: (0, c, s), 2: (0, ns, c)},
		"y_rotate": {0: (c, 0, ns), 2: (s, 0, c)},
		"z_rotate": {0: (c, s, 0), 1: (ns, c, 0)},
	}[op]
	out = []
	for i in range(3):
		row = list(r[i])
		for k, column in columns.items():
			row[k] = dot(r[i], column)
		out += row
	return out + t


def edge_values():
	return [0, 1, -1, ONE, -ONE, MAX, MIN, 0x7FFF, 0x8000, -0x8000, 0x12345, -0x54321]


def cases_for(op, kind, rng):
	"""(name, whole, matrix words, argument words) of one transform."""
	unit = [ONE, 0, 0, 0, ONE, 0, 0, 0, ONE, 0, 0, 0]
	edges = edge_values()

	def arg_of(value_list):
		return [value_list[i % len(value_list)] for i in range(ARG_WORDS[kind])]

	out = []
	# Whole steps: integer matrices and arguments whose products are whole steps, small enough not to wrap.
	for n in range(4):
		m = [(rng.randrange(-8, 9)) * ONE for _ in range(12)]
		arg = [(rng.randrange(-8, 9)) * ONE for _ in range(ARG_WORDS[kind])]
		out.append((f"whole_{n}", True, m, arg))
	out.append(("unit", True, unit, arg_of([ONE, 0, 0, 0, ONE, 0, 0, 0, ONE, 0, 0, 0] if kind == "matrix"
		else [ONE, 0, ONE] if kind == "vector" else [0, ONE])))
	# Edges: every edge value in every place, rotated, against an argument of edges.
	for n in range(len(edges)):
		m = [edges[(n + i) % len(edges)] for i in range(12)]
		arg = [edges[(n * 5 + i) % len(edges)] for i in range(ARG_WORDS[kind])]
		out.append((f"edge_{n}", False, m, arg))
	# The named overflows.
	mins = [MIN] * 12
	out.append(("sum_past_2_63", False, mins, [MIN] * ARG_WORDS[kind]))
	out.append(("result_past_fix16", False, [MAX] * 12, [MAX] * ARG_WORDS[kind]))
	tw = unit[:9] + [MAX, MIN, MAX]
	out.append(("translation_wraps", False, tw, arg_of([MAX, MIN, ONE] if kind != "matrix" else
		[ONE, 0, 0, 0, ONE, 0, 0, 0, ONE, ONE, -ONE, ONE])))
	if kind == "sincos":
		out.append(("min_sine", False, [0x00018000 * (1 - 2 * (i & 1)) for i in range(12)], [MIN, 0x0000B504]))
	# Random over the whole range, and over small values (a few units with every fraction).
	for n in range(RANDOM_CASES):
		m = [rng.randrange(MIN, MAX + 1) for _ in range(12)]
		arg = [rng.randrange(MIN, MAX + 1) for _ in range(ARG_WORDS[kind])]
		out.append((f"random_{n}", False, m, arg))
	for n in range(SMALL_CASES):
		m = [rng.randrange(-4 * ONE, 4 * ONE) for _ in range(12)]
		arg = [rng.randrange(-4 * ONE, 4 * ONE) for _ in range(ARG_WORDS[kind])]
		out.append((f"small_{n}", False, m, arg))
	if op in UNMOVED:
		out = [(name, whole, m, arg[0:9] + [0, 0, 0]) for name, whole, m, arg in out]
	return out


def checksum(words):
	"""main.c's _sum: FNV-1a over the words' bytes, high byte first."""
	h = 0x811C9DC5
	for w in words:
		for shift in (24, 16, 8, 0):
			h ^= (w >> shift) & 0xFF
			h = (h * 0x01000193) % WORD
	return h


def write_header(path):
	"""Writes cases.h; returns {op: (cases, whole cases, checksum of the exact words)}."""
	rng = random.Random(SEED)
	lines = ["/* Written by fix16_mat43_stack.py: the cases and their exact results (#569). */", ""]
	expected = {}
	for op, kind in OPS:
		cases = cases_for(op, kind, rng)
		results = []
		lines.append(f"static const test_case_t _cases_{op}[] = {{")
		for name, whole, m, arg in cases:
			want = exact(op, m, arg)
			results += want
			argw = (arg + [0] * 12)[:12]
			lines.append(f"\t{{ \"{name}\", {1 if whole else 0}, {{ " + ", ".join(f"0x{w % WORD:08X}" for w in m)
				+ " }, { " + ", ".join(f"0x{w % WORD:08X}" for w in argw)
				+ " }, { " + ", ".join(f"0x{w % WORD:08X}" for w in want) + " } },")
		lines += ["};", ""]
		expected[op] = (len(cases), sum(1 for c in cases if c[1]), checksum(results))
	Path(path).write_text("\n".join(lines) + "\n", encoding="utf-8", newline="\n")
	return expected


def check(text, expected):
	"""Problems in the disc's lines."""
	problems = []
	seen = {}
	for line in text.splitlines():
		m = re.match(r"^op (\w+) (\d+) (\d+) (\d+) (\d+) ([0-9A-F]{8})$", line)
		if m:
			seen[m.group(1)] = (int(m.group(2)), int(m.group(3)), int(m.group(4)), int(m.group(5)),
				int(m.group(6), 16))
		elif line.startswith("miss "):
			print(f"     {line}")
	for op, _kind in OPS:
		if op not in seen:
			problems.append(f"{op}: missing from the disc's lines")
			continue
		count, sdk_miss, control_miss, control_whole_miss, total = seen[op]
		cases, whole, sum_ = expected[op]
		verdict = "ok  " if (sdk_miss == 0 and count == cases and total == sum_) else "FAIL"
		print(f"{verdict} {op}: {count} cases, gamemath misses {sdk_miss}; control misses {control_miss} "
			f"({control_whole_miss} of the {whole} whole-step cases); sum {total:08X} where the exact is {sum_:08X}")
		if count != cases:
			problems.append(f"{op}: the disc ran {count} cases, the header has {cases}")
		if sdk_miss:
			problems.append(f"{op}: gamemath's function misses {sdk_miss} of {count}")
		if total != sum_:
			problems.append(f"{op}: the disc's sum of gamemath's words isn't the exact results' sum")
		if control_miss == 0:
			problems.append(f"{op}: the control (rounded to the nearest) missed nothing: the test can't tell them apart")
		if control_whole_miss:
			problems.append(f"{op}: the control missed {control_whole_miss} whole-step cases, which it must pass")
	stack = re.search(r"^stack ((?:\d )*\d) (\d)$", text, re.M)
	if not stack:
		problems.append("no stack line")
	else:
		returns = tuple(int(v) for v in stack.group(1).split())
		tops = int(stack.group(2))
		print(f"{'ok  ' if returns == STACK_RETURNS and tops == 1 else 'FAIL'} stack: returns {returns}, "
			f"the tops {'as expected' if tops == 1 else 'not as expected'}")
		if returns != STACK_RETURNS:
			problems.append(f"the stack's returns are {returns}, not {STACK_RETURNS}")
		if tops != 1:
			problems.append("the stack's current matrix isn't what the sequence leaves")
	return problems


def main():
	parser = argparse.ArgumentParser(description="gamemath's matrix stack test (#569) on the native emulator.")
	parser.add_argument("reference", nargs="?", help="the reference build of the sdk (its CMakeCache.txt)")
	parser.add_argument("--discs", metavar="DIR", help="take the disc from DIR and build nothing")
	parser.add_argument("--keep", metavar="FOLDER", help="run in this folder and keep it")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()

	if not args.reference and not args.discs:
		parser.print_usage(sys.stderr)
		print("fix16_mat43_stack.py: error: one of reference or --discs is required", file=sys.stderr)
		return 2

	keep = Path(args.keep).resolve() if args.keep else None
	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(f"fix16_mat43_stack.py: {e}")
		return 2
	print(f"emulator: {run}")
	if run.kind != "native":
		print("fix16_mat43_stack.py: --sci-out is the native emulator's (chevoz_headless, #149)", file=sys.stderr)
		return 2

	base = keep if keep else Path(tempfile.mkdtemp(prefix="janus-fix16_mat43_stack-"))
	base.mkdir(parents=True, exist_ok=True)
	try:
		generated = base / "generated"
		generated.mkdir(parents=True, exist_ok=True)
		# The header is written either way: with --discs it gives the expected sums of the disc built with it.
		expected = write_header(generated / "cases.h")
		if args.discs:
			dirs = Path(args.discs).resolve()
		else:
			build = Path(args.reference).resolve()
			cache = build / "CMakeCache.txt"
			if not cache.is_file():
				print(f"not found: {cache}")
				return 1
			entries = read_cache(cache)
			for name in ("CMAKE_HOME_DIRECTORY", "CMAKE_TOOLCHAIN_FILE", "CMAKE_GENERATOR"):
				if not entries.get(name):
					print(f"FAIL: {name} not in CMakeCache.txt")
					return 1
			sdk = Path(entries["CMAKE_HOME_DIRECTORY"])
			project = Path(__file__).resolve().parent / "fix16_mat43_stack"
			print(f"sdk: {sdk}")
			cmake = os.environ.get("CMAKE") or entries.get("CMAKE_COMMAND") or "cmake"
			configure = [cmake, "-S", str(project), "-B", str(base / "build"),
				"-G", entries["CMAKE_GENERATOR"],
				"--toolchain", entries["CMAKE_TOOLCHAIN_FILE"],
				f"-DSATURN_SDK={sdk.as_posix()}",
				f"-DTEST_CASES_DIR={generated.as_posix()}",
				"-DSATURN_BUILD_SAMPLES=OFF",
				"-DSATURN_BUILD_TESTS=OFF"]
			for name in ("CMAKE_MAKE_PROGRAM", "CMAKE_BUILD_TYPE", "SATURN_HOST_TOOLS", "SATURN_TOOLCHAIN", "LIBYAUL_IP_DIR"):
				if entries.get(name):
					configure.append(f"-D{name}={entries[name]}")
			# The reference tree's Janus, built once per tree, unless these options change it (#622).
			configure += buildtree.janus_args(entries["CMAKE_CACHEFILE_DIR"], configure)
			for cmd in (configure, [cmake, "--build", str(base / "build")]):
				r = subprocess.run(cmd, capture_output=True, text=True)
				if r.returncode:
					print(buildlog.command_failure(cmd, r))
					return 1
			dirs = base / "build"

		cue = dirs / "fix16_mat43_stack.cue"
		if not cue.is_file():
			print(f"FAIL: {cue} not found")
			return 1
		out_file = base / "fix16_mat43_stack-sci-out.txt"
		cmd = [str(run.path), str(cue), str(FRAMES), run.bios, "--sci-out", str(out_file),
			*sci_project.until_args(run, LAST_LINE)]
		r = subprocess.run(cmd, capture_output=True, text=True)
		if r.returncode != 0:
			print(f"FAIL: exit {r.returncode}\n{r.stderr[-2000:]}")
			return 1
		if not out_file.is_file():
			print(f"FAIL: {out_file} was not written")
			return 1
		try:
			sci = parse_sci_out(out_file)
		except ValueError as e:
			print(f"FAIL: {e}")
			return 1
		text = bytes(byte for (_frame, cpu, _cycle, byte) in sci if cpu == "master").decode("ascii", errors="replace")
		if LAST_LINE not in text.splitlines():
			print(f"FAIL the program did not reach its end\n{text[-200:]}")
			return 1

		problems = check(text, expected)
		for problem in problems:
			print(f"FAIL {problem}")
		if problems:
			return 1
		print(f"ok: {sum(e[0] for e in expected.values())} cases exact over {len(OPS)} transforms, the stack's "
			f"sequence as expected, the control missing")
		return 0
	finally:
		if not keep:
			shutil.rmtree(base, ignore_errors=True)


if __name__ == "__main__":
	sys.exit(main())
