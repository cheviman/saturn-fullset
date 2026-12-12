#!/usr/bin/env python3
"""
Name:         fix16_rotation_sincos.py
Description:  gamemath's entries that take the sine and cosine from the caller (#590) on the native emulator: builds
              sdk/tests/fix16_rotation_sincos from a reference build of the sdk, runs the disc with --sci-out, and
              compares the hashes the disc printed, each entry over its 4096 cases and each angle function over the
              65536 angles, with the hashes of the arithmetic fix16_mat33.h, fix16_mat43.h and fix16_quat.h state;
              each control must miss.
Version:      0.2.0
Created:      10-12-2026
Modified:     12-12-2026 (0.2.0: the rotations of a 3x3 matrix write all nine words, #685)
Author:       Sebastian Toyos

The reference is the headers' arithmetic, in Python integers: fix16_mul is dmuls.l's exact 64-bit product, of which
bits 16 to 47 are kept (the product over 65536 rounded down, its low 32 bits); a sum or a difference of products is
kept modulo 2^32; fix16_mat33_mul's dot of a row and a column is three mac.l, the exact products summed modulo 2^64
(SR's S bit clear) and bits 16 to 47 of the sum kept. Each entry's words go in as they are written in the headers,
in place or into another matrix, the words the entry doesn't write being what the result held before (since #685
the rotations of a 3x3 matrix write all nine, the axis's column being m0's). The angle
functions are their entries given fix16_sincos's sine and cosine: gamemath's table of 1024 steps a turn
(fix16_sin.inc, read from the tree), the angle's top 10 bits, the cosine a quarter turn on; the quaternions take
them of the half angle, angle_int32_to(a) >> 1.

main.c's words, the cases and the hash are repeated here: _word is murmur3's fmix32 of (k * 64 + j) xor 9E3779B9H,
taken whole or sign-extended from 18, 20 or 24 bits by k % 4; a case of odd k turns its matrix in place.

The controls, run on the same disc: an entry's is the same case with its first sine one step larger, so the test
must see one step of its input; an angle function's is its entry given fix16_sincos_trunc's values (#576's 16-bit
sine) instead of fix16_sincos's, so the test must see which sine the angle function took. Each must miss at least
one block. The rule's control is worked out here, with no disc: the headers' arithmetic with each product rounded
to the nearest instead of down must miss at least one block of each entry that multiplies (the three that create a
matrix of one axis only place the sine and cosine), or the cases could not tell the rounding.

--angles-only builds main.c's angle sweep and cost alone, ours side only: the same disc builds in a tree before
#590, so the angle functions' hashes before and after are each checked against the same arithmetic, and their
cycles compared (#590: the entry must not cost a program that turns by angle). The cost lines are information:
the ticks of COST_CALLS calls of each angle function, and of its entry with fix16_sincos before it, with the loop,
the matrix's copy and the hash. The entry's line goes through main.c's own dispatch (its arguments' struct, the
switch, a copy of the matrix even for a creation), so it is not the angle function's cost less the indirection:
that is what --angles-only's lines before and after #590 give.

    py sdk/tests/fix16_rotation_sincos.py [reference] [--discs DIR] [--keep FOLDER] [--angles-only] [--threads N]
        [emulator options]
"""

import argparse
import os
import re
import shutil
import subprocess
import sys
import tempfile
import time
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

import buildlog
import buildtree
import framecheck
import sci_project
from sci_out import parse_sci_out, read_cache

# SDK discs reach their program around frame 664 with the US BIOS; the whole disc's last line went out in frame
# 4173 and --angles-only's in 1659-1662 (10-12-2026). FRAMES is only the cap: the runs stop on the program's last
# line (#621).
FRAMES = 6000
LAST_LINE = "done"

WORD = 0xFFFFFFFF
FUNCTIONS = ("mx", "my", "mz", "cx", "cy", "cz", "cxyz", "tx", "ty", "tz", "euler", "axis")
# The entries that place the sine and cosine without a product: the rule's control can't miss them.
NO_PRODUCT = ("cx", "cy", "cz")
QUATS = ("euler", "axis")

# main.c's cases and sweeps.
CASE_COUNT = 4096
CASE_BLOCKS = 16
CASE_BITS = (32, 18, 20, 24)
TURN = 65536
ANGLE_BLOCKS = 16
ANGLE_Y_MUL, ANGLE_Y_ADD = 3, 0x1357
ANGLE_Z_MUL, ANGLE_Z_ADD = 5, 0x2468
ANGLE_CASE = 0xA5A5
ANGLE_BITS = 18
J_M0, J_FILL, J_SC, J_AXIS, J_STRIDE = 0, 12, 24, 30, 64
MIX_C1, MIX_C2, MIX_SEED = 0x85EBCA6B, 0xC2B2AE35, 0x9E3779B9
FNV_OFFSET = 0x811C9DC5
FNV_PRIME = 0x01000193
CONTROL_SIN_STEP = 1

# gamemath's sine table (fix16_sin.inc): FIX16_LUT_SIN_TABLE_COUNT words, the angle's top bits.
SIN_TABLE_COUNT = 1024
SIN_TABLE_SHIFT = 16 - 10

# The FRT's divisor by TCR's CKS1-0: phi/8, /32, /128 (SH7604 hardware manual, TCR, p.302); one FRC wrap, FRC
# being 16 bits (11.2.1, p.298).
FRT_DIVISORS = {0: 8, 1: 32, 2: 128}
FRC_WRAP_TICKS = 0x10000
COST_CALLS = 256

FIX16_SIN_INC = Path(__file__).resolve().parent.parent / "janus/libjanus/gamemath/fix16/fix16_sin.inc"


# --- the arithmetic ------------------------------------------------------------------------------------------------

def signed(w):
	return w - (1 << 32) if w & 0x80000000 else w


def mul_down(a, b):
	"""fix16_mul: dmuls.l's product, bits 16 to 47."""
	return ((signed(a) * signed(b)) >> 16) & WORD


def mul_nearest(a, b):
	"""The rule's control: the product rounded to the nearest step."""
	return ((signed(a) * signed(b) + 0x8000) >> 16) & WORD


def dot(mul, a, b):
	"""fix16_vec3_dot: three mac.l, the exact sum modulo 2^64, bits 16 to 47. The control rounds the sum."""
	total = sum(signed(x) * signed(y) for x, y in zip(a, b))
	if mul is mul_nearest:
		total += 0x8000
	return (total >> 16) & WORD


def add(a, b):
	return (a + b) & WORD


def sub(a, b):
	return (a - b) & WORD


def neg(a):
	return (-a) & WORD


# A 4x3 matrix is a list of 12 words, rows 0 to 2 at 0, 3 and 6 (x, y, z), the translation at 9; a 3x3 matrix is
# its first nine. The functions change the list they are given, as the C writes memory: in place, m0 and result are
# the same list.

def mat33_rotate(mul, axis, m0, s, c, r):
	"""fix16_mat33_<axis>_sincos_rotate: m0 times the rotation, all nine words written: two columns of each row
	turned, the axis's column m0's own (#685), as m0 held them before the call."""
	src = list(m0[0:9])
	r[0:9] = src
	if axis == "x":
		for k in range(3):
			p, q = src[3 * k + 1], src[3 * k + 2]
			r[3 * k + 1] = add(mul(p, c), mul(q, s))
			r[3 * k + 2] = add(neg(mul(p, s)), mul(q, c))
	elif axis == "y":
		for k in range(3):
			p, q = src[3 * k], src[3 * k + 2]
			r[3 * k] = sub(mul(p, c), mul(q, s))
			r[3 * k + 2] = add(mul(p, s), mul(q, c))
	else:
		for k in range(3):
			p, q = src[3 * k], src[3 * k + 1]
			r[3 * k] = add(mul(p, c), mul(q, s))
			r[3 * k + 1] = add(neg(mul(p, s)), mul(q, c))


def mat33_create(axis, s, c, r):
	"""fix16_mat33_<axis>_rotation_sincos_create: all nine words."""
	one, zero = 0x10000, 0
	if axis == "x":
		words = (one, zero, zero, zero, c, s, zero, neg(s), c)
	elif axis == "y":
		words = (c, zero, neg(s), zero, one, zero, s, zero, c)
	else:
		words = (c, s, zero, neg(s), c, zero, zero, zero, one)
	r[0:9] = words


def mat33_mul(mul, a, b):
	"""fix16_mat33_mul: each word the dot of a's row and b's column."""
	return [dot(mul, a[3 * i:3 * i + 3], (b[j], b[3 + j], b[6 + j])) for i in range(3) for j in range(3)]


def mat33_create_xyz(mul, sc, r):
	"""fix16_mat33_rotation_sincos_create: (X Y) Z, each a matrix of one axis."""
	x, y, z = [0] * 9, [0] * 9, [0] * 9
	mat33_create("x", sc[0], sc[1], x)
	mat33_create("y", sc[2], sc[3], y)
	mat33_create("z", sc[4], sc[5], z)
	r[0:9] = mat33_mul(mul, mat33_mul(mul, x, y), z)


def mat43_rotate(mul, axis, m0, s, c, r):
	"""fix16_mat43_<axis>_sincos_rotate: the rotation as fix16_mat33_<axis>_sincos_rotate gives it into result, then
	result's translation is fix16_mat43_pos3_mul(result, m0's translation) written over itself: each word the dot of
	result's row and m0's translation as memory holds it then (x, y, z in order), then each added to itself."""
	mat33_rotate(mul, axis, m0, s, c, r)
	for k in range(3):
		r[9 + k] = dot(mul, r[3 * k:3 * k + 3], m0[9:12])
	for k in range(3):
		r[9 + k] = add(r[9 + k], r[9 + k])


def quat_euler(mul, sc):
	"""fix16_quat_euler_sincos, of the half angles: x, y, z, w."""
	s3, c3, s1, c1, s2, c2 = sc
	s1s2, s1c2, c1c2, c1s2 = mul(s1, s2), mul(s1, c2), mul(c1, c2), mul(c1, s2)
	w = sub(mul(c1c2, c3), mul(s1s2, s3))
	x = add(mul(s1s2, c3), mul(c1c2, s3))
	y = add(mul(s1c2, c3), mul(c1s2, s3))
	z = sub(mul(c1s2, c3), mul(s1c2, s3))
	return [x, y, z, w]


def quat_axis(mul, axis, s, c):
	"""fix16_quat_axis_sincos, of the half angle: the axis scaled by the sine, then the cosine."""
	return [mul(s, axis[0]), mul(s, axis[1]), mul(s, axis[2]), c]


def entry(fn, mul, m0, fill, sc, axis, in_place):
	"""The words main.c hashes for one call of the entry."""
	r = list(m0) if in_place else list(fill)
	src = r if in_place else m0
	if fn in ("mx", "my", "mz"):
		mat33_rotate(mul, fn[1], src, sc[0], sc[1], r)
		return r[0:9]
	if fn in ("cx", "cy", "cz"):
		mat33_create(fn[1], sc[0], sc[1], r)
		return r[0:9]
	if fn == "cxyz":
		mat33_create_xyz(mul, sc, r)
		return r[0:9]
	if fn in ("tx", "ty", "tz"):
		mat43_rotate(mul, fn[1], src, sc[0], sc[1], r)
		return r
	if fn == "euler":
		return quat_euler(mul, sc)
	return quat_axis(mul, axis, sc[0], sc[1])


# --- main.c's words and hashes -------------------------------------------------------------------------------------

def word(k, j):
	h = ((k * J_STRIDE + j) ^ MIX_SEED) & WORD
	h ^= h >> 16
	h = (h * MIX_C1) & WORD
	h ^= h >> 13
	h = (h * MIX_C2) & WORD
	h ^= h >> 16
	return h


def sext(w, bits):
	sign = 1 << (bits - 1)
	low = w if bits == 32 else w & ((sign << 1) - 1)
	return ((low ^ sign) - sign) & WORD


def fnv(h, w):
	return ((h ^ w) * FNV_PRIME) & WORD


def case_args(k):
	bits = CASE_BITS[k % len(CASE_BITS)]
	m0 = [sext(word(k, J_M0 + i), bits) for i in range(12)]
	fill = [sext(word(k, J_FILL + i), bits) for i in range(12)]
	sc = [sext(word(k, J_SC + i), bits) for i in range(6)]
	axis = [sext(word(k, J_AXIS + i), bits) for i in range(3)]
	return m0, fill, sc, axis, (k & 1) == 1


def entry_hashes(fn, mul):
	block = CASE_COUNT // CASE_BLOCKS
	hashes = []
	for b in range(CASE_BLOCKS):
		h = FNV_OFFSET
		for k in range(b * block, (b + 1) * block):
			m0, fill, sc, axis, in_place = case_args(k)
			for w in entry(fn, mul, m0, fill, sc, axis, in_place):
				h = fnv(h, w)
		hashes.append(h)
	return hashes


def read_sine_table():
	text = FIX16_SIN_INC.read_text(encoding="utf-8")
	body = text[text.index("{") + 1:text.index("}")]
	body = re.sub(r"/\*.*?\*/", "", body, flags=re.S)
	table = [int(v, 16) for v in re.findall(r"0x[0-9A-Fa-f]{8}", body)]
	if len(table) != SIN_TABLE_COUNT:
		raise SystemExit(f"fix16_rotation_sincos.py: {len(table)} words in {FIX16_SIN_INC}, not {SIN_TABLE_COUNT}")
	return table


def fix16_sincos(table, a):
	i = (a & 0xFFFF) >> SIN_TABLE_SHIFT
	return table[i], table[(i + SIN_TABLE_COUNT // 4) % SIN_TABLE_COUNT]


def half(a):
	"""angle_int32_to(a) >> 1, as an angle: -32768 is taken as 32768."""
	a &= 0xFFFF
	v = a if a == 0x8000 else (a - 0x10000 if a & 0x8000 else a)
	return (v >> 1) & 0xFFFF


def angle_hashes(fn, table):
	m0 = [sext(word(ANGLE_CASE, J_M0 + i), ANGLE_BITS) for i in range(12)]
	axis = [sext(word(ANGLE_CASE, J_AXIS + i), ANGLE_BITS) for i in range(3)]
	block = TURN // ANGLE_BLOCKS
	quat = fn in QUATS
	hashes = []
	for b in range(ANGLE_BLOCKS):
		h = FNV_OFFSET
		for a in range(b * block, (b + 1) * block):
			angles = (a, (a * ANGLE_Y_MUL + ANGLE_Y_ADD) & 0xFFFF, (a * ANGLE_Z_MUL + ANGLE_Z_ADD) & 0xFFFF)
			sc = []
			for x in angles:
				sc.extend(fix16_sincos(table, half(x) if quat else x))
			for w in entry(fn, mul_down, m0, m0, sc, axis, True):
				h = fnv(h, w)
		hashes.append(h)
	return hashes


# --- the run -------------------------------------------------------------------------------------------------------

def expected(angles_only, threads):
	"""(sweep, fn) -> the rule's block hashes, and fn -> the rule's control's entry hashes."""
	table = read_sine_table()
	jobs = []
	for fn in FUNCTIONS:
		jobs.append((("angle", fn), lambda fn=fn: angle_hashes(fn, table)))
		if not angles_only:
			jobs.append((("entry", fn), lambda fn=fn: entry_hashes(fn, mul_down)))
			if fn not in NO_PRODUCT:
				jobs.append((("rule_control", fn), lambda fn=fn: entry_hashes(fn, mul_nearest)))
	with ThreadPoolExecutor(max_workers=threads) as pool:
		results = list(pool.map(lambda job: job[1](), jobs))
	return {key: r for (key, _), r in zip(jobs, results)}


def parse(text):
	hashes = {}
	costs = []
	for line in text.splitlines():
		f = line.split(" ")
		if len(f) == 5 and f[0] in ("entry", "angle") and f[1] in ("ours", "control") and f[2] in FUNCTIONS:
			hashes.setdefault((f[0], f[1], f[2]), {})[int(f[3])] = int(f[4], 16)
		elif len(f) == 5 and f[0] == "cost":
			costs.append((f[1], int(f[2]), int(f[3])))
	return hashes, costs


def check(text, want, angles_only):
	"""Prints each function's result and returns the number of failures."""
	hashes, costs = parse(text)
	failed = 0
	sweeps = ("angle",) if angles_only else ("entry", "angle")
	sides = ("ours",) if angles_only else ("ours", "control")
	for sweep in sweeps:
		blocks = CASE_BLOCKS if sweep == "entry" else ANGLE_BLOCKS
		for fn in FUNCTIONS:
			got = {side: hashes.get((sweep, side, fn), {}) for side in sides}
			if any(sorted(g) != list(range(blocks)) for g in got.values()):
				print(f"FAIL {sweep} {fn}: the disc printed {[len(g) for g in got.values()]} of the {blocks} blocks")
				failed += 1
				continue
			rule = want[(sweep, fn)]
			miss = [b for b in range(blocks) if got["ours"][b] != rule[b]]
			if miss:
				print(f"FAIL {sweep} {fn}: blocks {miss} differ from the headers' arithmetic")
				failed += 1
				continue
			note = ""
			if not angles_only:
				control_miss = [b for b in range(blocks) if got["control"][b] != rule[b]]
				if not control_miss:
					print(f"FAIL {sweep} {fn}: the control gives the rule's hashes in every block, so the test "
						"can't tell them apart")
					failed += 1
					continue
				note = f"; the control misses {len(control_miss)} of them"
				if sweep == "entry" and fn not in NO_PRODUCT:
					rc = want[("rule_control", fn)]
					rc_miss = [b for b in range(blocks) if rc[b] != rule[b]]
					if not rc_miss:
						print(f"FAIL entry {fn}: the products rounded to the nearest give the same hashes, so the "
							"cases can't tell the rounding")
						failed += 1
						continue
					note += f", the rounding to the nearest {len(rc_miss)}"
			print(f"ok   {sweep} {fn}: all {blocks} blocks exact{note}")

	want_costs = len(FUNCTIONS) * (1 if angles_only else 2)
	for (name, cks, ticks) in costs:
		if cks not in FRT_DIVISORS or ticks >= FRC_WRAP_TICKS:
			print(f"FAIL cost {name}: CKS1-0 {cks}, {ticks} ticks (one FRC wrap or more, or no divisor)")
			failed += 1
			continue
		print(f"cost {name}: {ticks} ticks at phi/{FRT_DIVISORS[cks]} for {COST_CALLS} calls, "
			f"{ticks * FRT_DIVISORS[cks] / COST_CALLS:.1f} cycles a call")
	if len(costs) != want_costs:
		print(f"FAIL cost: {len(costs)} lines, not {want_costs}")
		failed += 1
	return failed


def main():
	parser = argparse.ArgumentParser(description="gamemath's entries that take the sine and cosine (#590).")
	parser.add_argument("reference", nargs="?", help="the reference build of the sdk (its CMakeCache.txt)")
	parser.add_argument("--discs", metavar="DIR", help="take the disc from DIR and build nothing")
	parser.add_argument("--keep", metavar="FOLDER", help="run in this folder and keep it")
	parser.add_argument("--angles-only", action="store_true",
		help="the angle functions alone, ours side: builds in a tree before #590")
	parser.add_argument("--threads", type=int, default=12, help="threads for the rule's hashes (default 12)")
	parser.add_argument("--rule-only", action="store_true", help="print the rule's hashes and run nothing")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()

	t0 = time.time()
	want = expected(args.angles_only, max(1, min(args.threads, 16)))
	print(f"rule: {time.time() - t0:.1f} s")
	if args.rule_only:
		for key in sorted(want):
			print(key[0], key[1], " ".join(f"{h:08X}" for h in want[key]))
		return 0

	if not args.reference and not args.discs:
		parser.print_usage(sys.stderr)
		print("fix16_rotation_sincos.py: error: one of reference or --discs is required", file=sys.stderr)
		return 2

	keep = Path(args.keep).resolve() if args.keep else None
	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(f"fix16_rotation_sincos.py: {e}")
		return 2
	print(f"emulator: {run}")
	if run.kind != "native":
		print("fix16_rotation_sincos.py: --sci-out is the native emulator's (chevoz_headless, #149)", file=sys.stderr)
		return 2

	base = keep if keep else Path(tempfile.mkdtemp(prefix="janus-fix16_rotation_sincos-"))
	base.mkdir(parents=True, exist_ok=True)
	try:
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
			project = Path(__file__).resolve().parent / "fix16_rotation_sincos"
			print(f"sdk: {sdk}")
			cmake = os.environ.get("CMAKE") or entries.get("CMAKE_COMMAND") or "cmake"
			configure = [cmake, "-S", str(project), "-B", str(base / "build"),
				"-G", entries["CMAKE_GENERATOR"],
				"--toolchain", entries["CMAKE_TOOLCHAIN_FILE"],
				f"-DSATURN_SDK={sdk.as_posix()}",
				"-DSATURN_BUILD_SAMPLES=OFF", "-DSATURN_BUILD_TESTS=OFF",
				f"-DFIX16_ROTATION_SINCOS_ANGLES_ONLY={'ON' if args.angles_only else 'OFF'}"]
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
			print(f"build: {time.time() - t0:.1f} s")

		cue = dirs / "fix16_rotation_sincos.cue"
		if not cue.is_file():
			print(f"FAIL: {cue} not found")
			return 1

		out_file = base / "fix16_rotation_sincos-sci-out.txt"
		cmd = [str(run.path), str(cue), str(FRAMES), run.bios, "--sci-out", str(out_file),
			*sci_project.until_args(run, LAST_LINE)]
		r = subprocess.run(cmd, capture_output=True, text=True)
		print(f"run: {time.time() - t0:.1f} s")
		if r.returncode != 0:
			print(f"FAIL: exit {r.returncode}\n{r.stderr[-2000:]}")
			return 1
		if not out_file.is_file():
			print(f"FAIL: {out_file} was not written")
			return 1
		try:
			lines = parse_sci_out(out_file)
		except ValueError as e:
			print(f"FAIL: {e}")
			return 1

		text = bytes(byte for (_frame, cpu, _cycle, byte) in lines if cpu == "master").decode("ascii", errors="replace")
		if LAST_LINE not in text.splitlines():
			print(f"FAIL the program did not reach its end\n{text[-200:]}")
			return 1
		last_frame = max((frame for (frame, cpu, _c, _b) in lines if cpu == "master"), default=0)
		print(f"the program's last line went out in frame {last_frame}")

		failed = check(text, want, args.angles_only)
		if failed:
			print(f"FAIL {failed}")
			return 1
		print("ok")
		return 0
	finally:
		if not keep:
			shutil.rmtree(base, ignore_errors=True)


if __name__ == "__main__":
	sys.exit(main())
