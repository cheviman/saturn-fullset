"""
Name:         fix16_upstream_fixes.py
Description:  The four gamemath fixes Janus took from libyaul (#496) on the native emulator: builds
              sdk/tests/fix16_upstream_fixes from a reference build of the sdk, runs the disc with --sci-out and
              checks what fix16_overflow_add/_sub, fix16_lerp8, fix16_high_mul and fix16_atan2 gave on each case.
Version:      0.2.3
Created:      08-12-2026
Modified:     30-12-2026 (0.2.3: fix16_lerp8 cuts once, #1239),
              16-12-2026 (0.2.2: frames counted from power on with the console drive's boot, #832),
              13-12-2026 (0.2.0: the runs stop on the program's last line, --sci-until, #621; the tree's Janus, #622;
              0.2.1: the atan2 bound is #496's, the tight one is fix16_atan2.py's, #735)
Author:       Sebastian Toyos

The references are external, each the function's contract worked out in Python:
- fix16_overflow_add/_sub (97403f46): the overflow is whether the sum or difference of the two 32-bit signed
  values falls outside 32 bits, and with none the result is that sum or difference exactly. libyaul tested the sign
  of the output pointer instead of the result's.
- fix16_lerp8 (7f7712a4): a + (b - a) * t / 255, t / 255 the weight. Its bound: the weight in fix16 is within half a
  step of t / 255 (t * 257 + t / 128 against t * 65536 / 255), which moves the result by up to |b - a| / 131072, and
  cutting the result drops under a step more. The bound kept, |b - a| / 131072 + 2, is the one of #496, when each of
  two fix16_mul cut on its own (#1239), so that this control keeps its count; host/math.c checks the exact value.
  libyaul's weight was 0 or 1.0.
- fix16_high_mul (6f49abf9): the high 32 bits of the 64-bit product, exactly. libyaul returned them through an
  int16_t.
- fix16_atan2 (a86fc8d7): math.atan2 in angle_t units (65536 a turn), within the bound of the approximation #496
  left: it folded (x, y) into the first eighth of the circle and took atan(q) as q * pi / 4, which is out by at most
  max(atan(q) - q * pi / 4) on [0, 1] (at q = sqrt(4 / pi - 1), 0.0711 rad, 742 units), plus a unit for each
  truncation (q from the DIVU, q / 8, and the three constants it may add). libyaul's took the eighth's angle
  through fix16_high_mul, which gave 0: every angle came out a multiple of 45 degrees. The bound stays #496's, so
  this control keeps its count; since #735 the function reads atan(q) from a table and fix16_atan2.py checks it
  over the circle within its own bound, under a unit.
The cases the disc printed are checked to be the ones listed here, so the coverage cannot drift.

It runs on the emulator, not the PC: fix16_high_mul is SH-2 assembly (dmuls.l, sts mach) and fix16_atan2 divides
on the DIVU, and the native emulator runs the SH-2 as the hardware does (LLE).

The control is the sdk before #496 (165f7f9b): a reference configured from that commit's sdk/ builds this same disc
with libyaul's four functions, and the check must fail on each of them.

    py sdk/tests/fix16_upstream_fixes.py [reference] [--discs DIR] [--keep FOLDER] [emulator options]
"""

import argparse
import math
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

# SDK discs reach their program near frame 855 with the US BIOS; the lines, about 4 KB at the SCI's 9600 bit/s,
# take about four seconds more.
FRAMES = 1980
# The program's last line on the SCI, its main's printf("done\n") before it loops: the runs stop at the end of
# the frame it went out in, FRAMES only the cap (#621).
LAST_LINE = "done"

WORD = 1 << 32
WORD_MASK = WORD - 1
INT32_MIN = -(1 << 31)
INT32_MAX = (1 << 31) - 1
FIX16_ONE = 1 << 16
# main.c's UNWRITTEN: what the output word holds when the function doesn't write it.
UNWRITTEN = 0xDEADBEEF

# angle_t: a turn is 65536 (gamemath/angle.h's RAD2ANGLE).
ANGLE_TURN = 1 << 16
# fix16_lerp8's weight is t / 255.
LERP8_STEPS = 255
# fix16_atan2's bound: the most atan(q) and q * pi / 4 differ on [0, 1], at q = sqrt(4 / pi - 1), in angle units,
# and a unit for each of its five truncations.
ATAN2_Q_WORST = math.sqrt(4 / math.pi - 1)
ATAN2_APPROX_UNITS = (math.atan(ATAN2_Q_WORST) - ATAN2_Q_WORST * math.pi / 4) * ANGLE_TURN / (2 * math.pi)
ATAN2_TRUNCATIONS = 5
ATAN2_BOUND = math.ceil(ATAN2_APPROX_UNITS) + ATAN2_TRUNCATIONS

# main.c's cases, in its order.
ADDS = [(0x00000001, 0x00000002), (0x00018000, 0xFFFDC000), (0xFFFFFFFF, 0xFFFFFFFE), (0xC0000000, 0xC0000000),
	(0x7FFFFFFF, 0x00000001), (0x40000000, 0x40000000), (0x7FFF0000, 0x00010000), (0x80000000, 0xFFFFFFFF)]
SUBS = [(0x00000001, 0x00000002), (0x00030000, 0x00050000), (0xFFFFFFFF, 0x00000001), (0xFFFFFFFF, 0x7FFFFFFF),
	(0x7FFFFFFF, 0xFFFFFFFF), (0x80000000, 0x00000001), (0x00000000, 0x80000000)]
LERPS = [(0x00000000, 0x00010000), (0xFFF60000, 0x000A0000), (0x00648000, 0xFFFCC000), (0x03E80000, 0x03E80000)]
WEIGHTS = [0, 1, 64, 127, 128, 129, 200, 254, 255]
HMULS = [(0x00010000, 0x00010000), (0x40000000, 0x00040000), (0x7FFFFFFF, 0x7FFFFFFF), (0x80000000, 0x7FFFFFFF),
	(0x80000000, 0x80000000), (0xFFFFFFFF, 0x00000001), (0x12345678, 0x9ABCDEF0), (0x00123456, 0x00ABCDEF)]
ATAN_ANGLES = [(10, d) for d in (0, 10, 22.5, 30, 45, 60, 80, 100, 135, 170, 180, -170, -135, -90, -60, -10)] + \
	[(1000, 0.17), (0.02, 27.5), (800, 112.5)]


def signed(word):
	word &= WORD_MASK
	return word - WORD if word & (1 << 31) else word


def atan_cases():
	"""(y, x) of each angle, r sin and r cos rounded to fix16, as main.c's table holds them."""
	out = []
	for r, deg in ATAN_ANGLES:
		y = round(r * math.sin(math.radians(deg)) * FIX16_ONE) & WORD_MASK
		x = round(r * math.cos(math.radians(deg)) * FIX16_ONE) & WORD_MASK
		out.append((y, x))
	return out


def expected_lines():
	"""(name, arguments) of each line the disc must print, in its order."""
	out = [("add", a) for a in ADDS] + [("sub", a) for a in SUBS]
	out += [("lerp8", (a, b, t)) for (a, b) in LERPS for t in WEIGHTS]
	out += [("hmul", a) for a in HMULS] + [("atan2", a) for a in atan_cases()]
	return out


def judge(name, args, result):
	"""A problem with one line, or None."""
	if name in ("add", "sub"):
		a, b = signed(args[0]), signed(args[1])
		flag, value = result
		exact = a + b if name == "add" else a - b
		overflow = not (INT32_MIN <= exact <= INT32_MAX)
		if flag not in (0, 1):
			return f"the overflow flag is {flag:08X}"
		if bool(flag) != overflow:
			return f"overflow {bool(flag)} where {a} {'+' if name == 'add' else '-'} {b} = {exact} {'does' if overflow else 'does not'} overflow"
		if not overflow and value != exact & WORD_MASK:
			return f"{value:08X} where the exact value is {exact & WORD_MASK:08X}"
		if overflow and value != UNWRITTEN:
			return f"the output was written ({value:08X}) on an overflow"
		return None
	if name == "lerp8":
		a, b, t = signed(args[0]), signed(args[1]), args[2]
		got = signed(result[0])
		exact = a + (b - a) * t / LERP8_STEPS
		bound = abs(b - a) / (2 * FIX16_ONE) + 2
		if abs(got - exact) > bound:
			return f"{got / FIX16_ONE:.6f} where a + (b - a) * {t} / 255 is {exact / FIX16_ONE:.6f} ({got - exact:+.1f} steps, bound {bound:.1f})"
		return None
	if name == "hmul":
		exact = (signed(args[0]) * signed(args[1])) >> 32
		if result[0] != exact & WORD_MASK:
			return f"{result[0]:08X} where the product's high word is {exact & WORD_MASK:08X}"
		return None
	if name == "atan2":
		y, x = signed(args[0]), signed(args[1])
		exact = math.atan2(y, x) * ANGLE_TURN / (2 * math.pi)
		got = result[0]
		off = (got - exact + ANGLE_TURN / 2) % ANGLE_TURN - ANGLE_TURN / 2
		if abs(off) > ATAN2_BOUND:
			deg = 360 / ANGLE_TURN
			return f"{got:04X} ({(got * deg) % 360:.2f} deg) where atan2 is {(exact * deg) % 360:.2f} deg, {off:+.0f} units (bound {ATAN2_BOUND})"
		return None
	return f"unknown line {name}"


def check(text):
	"""(what, problem or None) for each expected line."""
	printed = []
	for line in text.splitlines():
		fields = line.split(" ")
		if fields and fields[0] in ("add", "sub", "lerp8", "hmul", "atan2"):
			printed.append(fields)

	results = []
	for i, (name, args) in enumerate(expected_lines()):
		what = f"{name} " + " ".join(f"{v:08X}" for v in args)
		if i >= len(printed):
			results.append((what, "missing from the program's output"))
			continue
		fields = printed[i]
		try:
			words = [int(f, 16) for f in fields[1:]]
		except ValueError:
			results.append((what, f"not hex words: {fields}"))
			continue
		if fields[0] != name or tuple(words[:len(args)]) != tuple(args):
			results.append((what, f"the disc printed {' '.join(fields)}"))
			continue
		results.append((what, judge(name, args, words[len(args):])))
	if len(printed) > len(expected_lines()):
		results.append(("no more lines", f"{len(printed) - len(expected_lines())} more than expected"))
	return results


def main():
	parser = argparse.ArgumentParser(description="The four gamemath fixes from libyaul (#496) on the native emulator.")
	parser.add_argument("reference", nargs="?", help="the reference build of the sdk (its CMakeCache.txt)")
	parser.add_argument("--discs", metavar="DIR", help="take the disc from DIR and build nothing")
	parser.add_argument("--keep", metavar="FOLDER", help="run in this folder and keep it")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()

	if not args.reference and not args.discs:
		parser.print_usage(sys.stderr)
		print("fix16_upstream_fixes.py: error: one of reference or --discs is required", file=sys.stderr)
		return 2

	keep = Path(args.keep).resolve() if args.keep else None
	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(f"fix16_upstream_fixes.py: {e}")
		return 2
	print(f"emulator: {run}")

	if run.kind != "native":
		print("fix16_upstream_fixes.py: --sci-out is the native emulator's (chevoz_headless, #149); htmlsaturn stays as it is",
			file=sys.stderr)
		return 2

	base = keep if keep else Path(tempfile.mkdtemp(prefix="janus-fix16_upstream_fixes-"))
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
			project = Path(__file__).resolve().parent / "fix16_upstream_fixes"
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

		cue = dirs / "fix16_upstream_fixes.cue"
		if not cue.is_file():
			print(f"FAIL: {cue} not found")
			return 1

		out_file = base / "fix16_upstream_fixes-sci-out.txt"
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

		failed = 0
		for what, problem in check(text):
			if problem:
				failed += 1
				print(f"FAIL {what}: {problem}")
			else:
				print(f"ok   {what}")
		if failed:
			print(f"FAIL {failed} cases")
			return 1
		print("ok")
		return 0
	finally:
		if not keep:
			shutil.rmtree(base, ignore_errors=True)


if __name__ == "__main__":
	sys.exit(main())
