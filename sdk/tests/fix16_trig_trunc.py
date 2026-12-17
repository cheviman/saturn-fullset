#!/usr/bin/env python3
"""
Name:         fix16_trig_trunc.py
Description:  gamemath's 16-bit sine, cosine and tangent test (#576) on the native emulator: builds
              sdk/tests/fix16_trig_trunc from a reference build of the sdk, runs the disc with --sci-out, and compares
              the hashes the disc printed, every one of the 65536 angles through each function, with the hashes of
              the exact values under fix16_trig_trunc.h's rule; each control must miss.
Version:      0.2.1
Created:      08-12-2026
Modified:     16-12-2026 (0.2.1: frames counted from power on with the console drive's boot, #832),
              09-12-2026 (0.2.0: the runs stop on the program's last line, --sci-until, #621; the tree's Janus, #622)
              08-12-2026 (0.1.1: the fov sweep, math3d_view_distance_fov_calc)
              09-12-2026 (0.1.2: the tan4 sweep, fix16_tan_trunc_step4, whose control is fix16_tan_trunc, #623)
Author:       Sebastian Toyos

The reference is external: for every angle a, 0 to 65535, x = 2 pi a / 65536, the sine and cosine are worked out
here from their series at x itself (no symmetry of the turn is used, so the table's quarter wave and its mirrors
are judged, not repeated), in integers scaled by 2^256, and truncated toward zero after the 16.16 scaling; the
tangent is their quotient. The rule's exact values (sin and cos at the quarter turns, tan at the eighths, by
Niven's theorem the only rational ones) are the only ones allowed within 2^-100 of a whole step: any other would
need more bits, and the script stops. The tangent at a quarter and three quarters is FIX16_TAN_TRUNC_POLE,
0x7FFFFFFF (the header's choice). The nearest step reads the disc's table (main.c's: value k is k * 9E3779B1H)
at (a + 2^s / 2) >> s; the distance is ((320 / 2) << 32) / |t| rounded down, 7FFFFFFFH when t is 0 or past it.
fov is the distance of the field of view a in steps of 8, the nearest: the tangent of the half, 4j with
j = (a + 4) >> 3, its 16 bits (j = 8192 is half a turn, tangent 0).

sincos1 is fix16_sincos_trunc_step with a step of 2 angles: the rule's values at the even angle a & ~1. tan4 is
fix16_tan_trunc_step4: the rule's tangent at a & ~3, read from its own 16 KB table (#623).

The controls, run on the same disc: gamemath's older fix16_sin, fix16_cos, fix16_sincos and fix16_tan (the table
of 1024 steps), fix16_sincos_trunc for the step and fix16_tan_trunc for tan4 (every angle its own), the table read at the step below (a >> s), the distance rounded to the nearest, and the field of view's
half at the step below ((a >> 3) << 2). Each must miss
at least one block (one case, for the named distances), or the test could not tell them apart.

It runs on the emulator, not the PC: the functions are the SH-2's code as GCC built it. The cost lines are
information: the ticks of a pass of 4096 calls of fix16_sincos_trunc, fix16_sincos, fix16_tan_trunc, fix16_tan and
fix16_tan_trunc_step4 (with fix16_tan_trunc again as its control).

    py sdk/tests/fix16_trig_trunc.py [reference] [--discs DIR] [--keep FOLDER] [emulator options]
"""

import argparse
import os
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

# SDK discs reach their program near frame 855; the hashes take about two million calls and
# their 3.5 KB of lines about four seconds at the SCI's 9600 bit/s. With the fov sweep, 1500 frames (ODE)
# ended at the fov control's ninth block (08-12-2026): 2580 leave room.
FRAMES = 2580
# The program's last line on the SCI, its main's printf("done\n") before it loops: the runs stop at the end of
# the frame it went out in, FRAMES only the cap (#621).
LAST_LINE = "done"

TURN = 65536
BLOCK_ANGLES = 4096
BLOCK_COUNT = TURN // BLOCK_ANGLES
ONE = 0x10000
WORD = 0xFFFFFFFF
POLE = 0x7FFFFFFF
DIST_MAX = 0x7FFFFFFF
DIST_WIDTH = 320
TABLE_SCATTER = 0x9E3779B1
FNV_OFFSET = 0x811C9DC5
FNV_PRIME = 0x01000193
FUNCTIONS = ("sin", "cos", "sincos", "sincos1", "tan", "tan4", "near3", "near8", "near16", "dist", "fov")
# math3d_view_distance_fov_calc's step in the fov sweep: 8 angles, the half 4j (main.c's FOV_STEP_SHIFT).
FOV_STEP_SHIFT = 3
NEAR_SHIFTS = {"near3": 3, "near8": 8, "near16": 16}

# main.c's named distances: (width, tangent's word).
DCASES = (
	(320, 0x00000000), (320, 0x00000001), (320, 0xFFFFFFFF), (320, 0x00010000), (320, 0xFFFF0000),
	(320, 0x7FFFFFFF), (320, 0x80000000), (320, 0x00000140), (320, 0x00000141), (320, 0x0000013F),
	(320, 0x000093CD), (321, 0x000093CD), (704, 0x000093CD), (704, 0x00008000), (352, 0x0001BB68),
)

# The FRT's divisor by TCR's CKS1-0: phi/8, /32, /128 (SH7604 hardware manual, TCR, p.302); one FRC wrap, FRC
# being 16 bits (11.2.1, p.298).
FRT_DIVISORS = {0: 8, 1: 32, 2: 128}
FRC_WRAP_TICKS = 0x10000
COST_CALLS = 4096
# main.c's cost lines: ours and the control for sincos, tan and tan4.
COST_LINES = 6

BITS = 256
SCALE = 1 << BITS
NEAR = SCALE >> 100


def arctan_inverse(x):
	total, term, n, sign = 0, SCALE // x, 1, 1
	x2 = x * x
	while term:
		total += sign * (term // n)
		term //= x2
		n += 2
		sign = -sign
	return total


PI = 16 * arctan_inverse(5) - 4 * arctan_inverse(239)


def sin_cos(a):
	"""sin and cos of 2 pi a / 65536, scaled by SCALE, from the series at x itself."""
	x = 2 * PI * a // TURN
	s, c, term, n = 0, 0, SCALE, 0
	while term:
		if n % 4 == 0:
			c += term
		elif n % 4 == 1:
			s += term
		elif n % 4 == 2:
			c -= term
		else:
			s -= term
		n += 1
		term = term * x // (SCALE * n)
	return s, c


def truncated(scaled, exact_allowed):
	"""A value scaled by SCALE truncated toward zero; a value within 2^-100 of a whole step is that step, and only
	where the rule's value is exact."""
	nearest = (scaled + SCALE // 2) // SCALE
	if abs(scaled - nearest * SCALE) < NEAR:
		if not exact_allowed:
			raise SystemExit("fix16_trig_trunc.py: a value within 2^-100 of a whole step: more bits are needed")
		return nearest
	return scaled // SCALE if scaled >= 0 else -((-scaled) // SCALE)


def exact_tables():
	"""The rule's sine, cosine and tangent for the 65536 angles, as 32-bit words."""
	sine, cosine, tangent = [], [], []
	for a in range(TURN):
		s, c = sin_cos(a)
		sine.append(truncated(s * ONE, a % (TURN // 4) == 0) & WORD)
		cosine.append(truncated(c * ONE, a % (TURN // 4) == 0) & WORD)
		if a % (TURN // 2) == TURN // 4:
			tangent.append(POLE)
		else:
			tangent.append(truncated(_quotient(s * ONE, c), a % (TURN // 8) == 0) & WORD)
	return sine, cosine, tangent


def _quotient(numerator, denominator):
	"""numerator / denominator scaled by SCALE, rounded toward zero (the margin check makes the direction moot)."""
	q = abs(numerator) * SCALE // abs(denominator)
	return q if (numerator >= 0) == (denominator > 0) else -q


def signed(word):
	return word - (1 << 32) if word & 0x80000000 else word


def dist(width, t_word):
	size = abs(signed(t_word))
	if size == 0:
		return DIST_MAX
	return min(((width // 2) << 32) // size, DIST_MAX)


def dist_control(width, t_word):
	size = abs(signed(t_word))
	if size == 0:
		return DIST_MAX
	return min((((width // 2) << 32) + (size >> 1)) // size, DIST_MAX)


def table(k):
	return (k * TABLE_SCATTER) & WORD


def fnv(h, word):
	return ((h ^ word) * FNV_PRIME) & WORD


def expected_hashes(sine, cosine, tangent):
	"""fn -> the 16 block hashes of the rule's values, as main.c's ours side hashes them."""
	words = {
		"sin": lambda a: (sine[a],),
		"cos": lambda a: (cosine[a],),
		"sincos": lambda a: (sine[a], cosine[a]),
		"sincos1": lambda a: (sine[a & ~1], cosine[a & ~1]),
		"tan": lambda a: (tangent[a],),
		"tan4": lambda a: (tangent[a & ~3],),
		"dist": lambda a: (dist(DIST_WIDTH, tangent[a]),),
		"fov": lambda a: (dist(DIST_WIDTH, tangent[(((a + ((1 << FOV_STEP_SHIFT) >> 1)) >> FOV_STEP_SHIFT)
			<< (FOV_STEP_SHIFT - 1)) & 0xFFFF]),),
	}
	for name, s in NEAR_SHIFTS.items():
		words[name] = (lambda s: lambda a: (table((a + ((1 << s) >> 1)) >> s),))(s)
	result = {}
	for name in FUNCTIONS:
		hashes = []
		for b in range(BLOCK_COUNT):
			h = FNV_OFFSET
			for a in range(b * BLOCK_ANGLES, (b + 1) * BLOCK_ANGLES):
				for w in words[name](a):
					h = fnv(h, w)
			hashes.append(h)
		result[name] = hashes
	return result


def parse(text):
	hashes = {"ours": {}, "control": {}}
	dcases = []
	costs = []
	for line in text.splitlines():
		f = line.split(" ")
		if len(f) == 4 and f[0] in hashes and f[1] in FUNCTIONS:
			hashes[f[0]].setdefault(f[1], {})[int(f[2])] = int(f[3], 16)
		elif len(f) == 5 and f[0] == "dcase":
			dcases.append((int(f[1]), int(f[2], 16), int(f[3], 16), int(f[4], 16)))
		elif len(f) == 5 and f[0] == "cost":
			costs.append((f[1], int(f[2]), int(f[3])))
	return hashes, dcases, costs


def check(text, want):
	"""Prints each function's result and returns the number of failures."""
	hashes, dcases, costs = parse(text)
	failed = 0
	for name in FUNCTIONS:
		ours = hashes["ours"].get(name, {})
		control = hashes["control"].get(name, {})
		if sorted(ours) != list(range(BLOCK_COUNT)) or sorted(control) != list(range(BLOCK_COUNT)):
			print(f"FAIL {name}: the disc printed {len(ours)} and {len(control)} of the {BLOCK_COUNT} blocks")
			failed += 1
			continue
		ours_miss = [b for b in range(BLOCK_COUNT) if ours[b] != want[name][b]]
		control_miss = [b for b in range(BLOCK_COUNT) if control[b] != want[name][b]]
		if ours_miss:
			print(f"FAIL {name}: blocks {ours_miss} differ from the rule's values")
			failed += 1
		elif not control_miss:
			print(f"FAIL {name}: the control gives the rule's values in every block, so the test can't tell them apart")
			failed += 1
		else:
			print(f"ok   {name}: all {BLOCK_COUNT} blocks of {BLOCK_ANGLES} angles exact; the control misses "
				f"{len(control_miss)} of them")

	if [(w, t) for (w, t, _o, _c) in dcases] != list(DCASES):
		print(f"FAIL dcase: the disc printed {len(dcases)} cases, not main.c's {len(DCASES)}")
		failed += 1
	else:
		control_miss = 0
		for (w, t, ours, control) in dcases:
			ref = dist(w, t)
			if ours != ref:
				print(f"FAIL dcase {w} {t:08X}: {ours:08X} where the rule gives {ref:08X}")
				failed += 1
			else:
				print(f"ok   dcase {w} {t:08X}: {ours:08X} ({ours / ONE:.4f})")
			if control != ref:
				control_miss += 1
		if control_miss == 0:
			print("FAIL dcase: the control gives every case's value")
			failed += 1
		else:
			print(f"dcase: the control misses {control_miss} of {len(DCASES)}")

	for (name, cks, ticks) in costs:
		if cks not in FRT_DIVISORS or ticks >= FRC_WRAP_TICKS:
			print(f"FAIL cost {name}: CKS1-0 {cks}, {ticks} ticks (one FRC wrap or more, or no divisor)")
			failed += 1
			continue
		print(f"cost {name}: {ticks} ticks at phi/{FRT_DIVISORS[cks]} for {COST_CALLS} calls with the loop and the "
			f"hash, {ticks * FRT_DIVISORS[cks] / COST_CALLS:.1f} cycles a call")
	if len(costs) != COST_LINES:
		print(f"FAIL cost: {len(costs)} lines, not {COST_LINES}")
		failed += 1
	return failed


def main():
	parser = argparse.ArgumentParser(description="gamemath's 16-bit sine, cosine and tangent test (#576).")
	parser.add_argument("reference", nargs="?", help="the reference build of the sdk (its CMakeCache.txt)")
	parser.add_argument("--discs", metavar="DIR", help="take the disc from DIR and build nothing")
	parser.add_argument("--keep", metavar="FOLDER", help="run in this folder and keep it")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()

	if not args.reference and not args.discs:
		parser.print_usage(sys.stderr)
		print("fix16_trig_trunc.py: error: one of reference or --discs is required", file=sys.stderr)
		return 2

	keep = Path(args.keep).resolve() if args.keep else None
	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(f"fix16_trig_trunc.py: {e}")
		return 2
	print(f"emulator: {run}")
	if run.kind != "native":
		print("fix16_trig_trunc.py: --sci-out is the native emulator's (chevoz_headless, #149)", file=sys.stderr)
		return 2

	sine, cosine, tangent = exact_tables()
	want = expected_hashes(sine, cosine, tangent)

	base = keep if keep else Path(tempfile.mkdtemp(prefix="janus-fix16_trig_trunc-"))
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
			project = Path(__file__).resolve().parent / "fix16_trig_trunc"
			print(f"sdk: {sdk}")
			cmake = os.environ.get("CMAKE") or entries.get("CMAKE_COMMAND") or "cmake"
			configure = [cmake, "-S", str(project), "-B", str(base / "build"),
				"-G", entries["CMAKE_GENERATOR"],
				"--toolchain", entries["CMAKE_TOOLCHAIN_FILE"],
				f"-DSATURN_SDK={sdk.as_posix()}",
				"-DSATURN_BUILD_SAMPLES=OFF", "-DSATURN_BUILD_TESTS=OFF"]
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

		cue = dirs / "fix16_trig_trunc.cue"
		if not cue.is_file():
			print(f"FAIL: {cue} not found")
			return 1

		out_file = base / "fix16_trig_trunc-sci-out.txt"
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
			lines = parse_sci_out(out_file)
		except ValueError as e:
			print(f"FAIL: {e}")
			return 1

		text = bytes(byte for (_frame, cpu, _cycle, byte) in lines if cpu == "master").decode("ascii", errors="replace")
		if LAST_LINE not in text.splitlines():
			print(f"FAIL the program did not reach its end\n{text[-200:]}")
			return 1

		failed = check(text, want)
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
