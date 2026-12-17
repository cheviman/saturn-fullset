"""
Name:         fix16_sqrt.py
Description:  gamemath's fix16_sqrt test (#301) on the native emulator: builds sdk/tests/fix16_sqrt from a reference
              build of the sdk, runs the disc with --sci-out, checks the root the SH-2 gave for each value against
              the exact integer root of the value, and reports the FRT ticks a pass of the roots took.
Version:      0.2.1
Created:      29-11-2026
Modified:     16-12-2026 (0.2.1: frames counted from power on with the console drive's boot, #832),
              09-12-2026 (0.2.0: the runs stop on the program's last line, --sci-until, #621; the tree's Janus, #622)
Author:       Sebastian Toyos

The reference is external: the root of a fix16 v is sqrt(v / 2^16) * 2^16 = sqrt(v * 2^16), and its floor to the
step is Python's math.isqrt(v << 16), with v's 32 bits read as unsigned (fix16_sqrt's contract for a negative
value, fix16.h). Every root must be that floor exactly: #301's Done when allows a step, and the loop gives the
floor, so a step off is already the loop's error. The named values the issue asks for (0, around 2^30 raw, 30000.0,
0x7FFFFFFF) are checked to be the ones the disc printed, so the coverage cannot drift.

It runs on the emulator, not the PC: fix16_sqrt is the SH-2's code as GCC built it for the console, and the native
emulator runs it as the SH-2 does (LLE). The cost is information, not a check: the ticks of each pass (at the
FRT's phi/8, 8 cycles a tick, from cpu_init) over the number of values, which includes the loop that calls it.

The control is the sdk before #301's fix: a reference configured from that commit's sdk/ builds this same disc
with libyaul's loop, and the check must fail.

    py sdk/tests/fix16_sqrt.py [reference] [--discs DIR] [--keep FOLDER] [emulator options]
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

# SDK discs reach their program near frame 855 with the US BIOS; the lines, about 2.5 KB at the SCI's 9600
# bit/s, take about three seconds more.
FRAMES = 1680
# The program's last line on the SCI, its main's printf("done\n") before it loops: the runs stop at the end of
# the frame it went out in, FRAMES only the cap (#621).
LAST_LINE = "done"

# fix16: 16 fraction bits.
FIX16_ONE = 65536
FIX16_SHIFT = 16
WORD_MASK = 0xFFFFFFFF

# The named values the disc prints, which the check holds it to (main.c's _cases).
CASES = {
	"zero": 0x00000000,
	"step1": 0x00000001,
	"step2": 0x00000002,
	"step3": 0x00000003,
	"quarter": 0x00004000,
	"one": 0x00010000,
	"two": 0x00020000,
	"nine_quarters": 0x00024000,
	"hundred": 0x00640000,
	"below_2_30": 0x3FFFFFFF,
	"at_2_30": 0x40000000,
	"past_2_30": 0x40000001,
	"past_2_30_511": 0x400001FF,
	"past_2_30_512": 0x40000200,
	"len173_sqr": 0x75300000,
	"root181": 0x7FF90000,
	"below_root181": 0x7FF8FFFF,
	"max_less": 0x7FFFFFFE,
	"max": 0x7FFFFFFF,
	"neg_one": 0xFFFF0000,
	"min": 0x80000000,
	"neg_step": 0xFFFFFFFF,
}

# main.c's sweep: SWEEP_COUNT values, one in each 2^25 from 0 to 2^31.
SWEEP_COUNT = 64
SWEEP_STRIDE = 0x02000000
SWEEP_SCATTER = 0x01234567

# The FRT's divisor by TCR's CKS1-0: phi/8, /32, /128 (SH7604 hardware manual, TCR, p.302).
FRT_DIVISORS = {0: 8, 1: 32, 2: 128}
# One FRC wrap, FRC being 16 bits (11.2.1, p.298): a pass must take fewer ticks (main.c's TIMING_PASSES note).
FRC_WRAP_TICKS = 0x10000


def sweep_value(k):
	return (k * SWEEP_STRIDE) + ((k * SWEEP_SCATTER) % SWEEP_STRIDE)


def expected_values():
	"""Every case's name and value, in the disc's order."""
	values = list(CASES.items())
	values += [(f"sweep{k:02d}", sweep_value(k)) for k in range(SWEEP_COUNT)]
	return values


def exact_root(value):
	"""The floor of the root of a fix16's 32 bits read as unsigned, as a raw fix16."""
	return math.isqrt((value & WORD_MASK) << FIX16_SHIFT)


def check(text):
	"""One (case, value, root, problem or None) per value, in the disc's order, and the cost's fields or None."""
	lines = {}
	cost = None
	for line in text.splitlines():
		fields = line.split(" ")
		if fields[0] == "cost":
			cost = fields[1:]
		elif len(fields) == 3:
			lines[fields[0]] = fields[1:]

	results = []
	for case, value in expected_values():
		if case not in lines:
			results.append((case, value, None, "missing from the program's output"))
			continue
		value_text, root_text = lines[case]
		try:
			got_value = int(value_text, 16)
			root = int(root_text, 16)
		except ValueError:
			results.append((case, value, None, f"not two words: {lines[case]}"))
			continue
		if got_value != value:
			results.append((case, value, root, f"the disc took the root of {got_value:08X}, not {value:08X}"))
			continue
		ref = exact_root(value)
		if root != ref:
			results.append((case, value, root, f"root {root:08X} ({root / FIX16_ONE:.6f}) where the exact floor is "
				f"{ref:08X} ({ref / FIX16_ONE:.6f}), {ref - root:+d} steps"))
			continue
		results.append((case, value, root, None))
	return results, cost


def report_cost(cost):
	"""Prints the cost line and returns a problem or None."""
	if cost is None or len(cost) < 3:
		return f"no cost line: {cost}"
	try:
		calls, cks = int(cost[0]), int(cost[1])
		ticks = [int(t) for t in cost[2:]]
	except ValueError:
		return f"the cost line is not numbers: {cost}"
	if cks not in FRT_DIVISORS:
		return f"the FRT counted with CKS1-0 {cks}, not phi/8, /32 or /128"
	if any(t >= FRC_WRAP_TICKS for t in ticks):
		return f"a pass took {max(ticks)} ticks, one FRC wrap or more"
	divisor = FRT_DIVISORS[cks]
	print(f"cost: {calls} roots a pass, ticks at phi/{divisor} by pass {ticks}; the last, "
		f"{ticks[-1] * divisor / calls:.1f} cycles a root with its loop")
	return None


def main():
	parser = argparse.ArgumentParser(description="gamemath's fix16_sqrt test (#301) on the native emulator.")
	parser.add_argument("reference", nargs="?", help="the reference build of the sdk (its CMakeCache.txt)")
	parser.add_argument("--discs", metavar="DIR", help="take the disc from DIR and build nothing")
	parser.add_argument("--keep", metavar="FOLDER", help="run in this folder and keep it")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()

	if not args.reference and not args.discs:
		parser.print_usage(sys.stderr)
		print("fix16_sqrt.py: error: one of reference or --discs is required", file=sys.stderr)
		return 2

	keep = Path(args.keep).resolve() if args.keep else None
	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(f"fix16_sqrt.py: {e}")
		return 2
	print(f"emulator: {run}")

	if run.kind != "native":
		print("fix16_sqrt.py: --sci-out is the native emulator's (chevoz_headless, #149); htmlsaturn stays as it is",
			file=sys.stderr)
		return 2

	base = keep if keep else Path(tempfile.mkdtemp(prefix="janus-fix16_sqrt-"))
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
			project = Path(__file__).resolve().parent / "fix16_sqrt"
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

		cue = dirs / "fix16_sqrt.cue"
		if not cue.is_file():
			print(f"FAIL: {cue} not found")
			return 1

		out_file = base / "fix16_sqrt-sci-out.txt"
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

		results, cost = check(text)
		failed = 0
		for case, value, root, problem in results:
			if problem:
				failed += 1
				print(f"FAIL {case} {value:08X}: {problem}")
			elif not case.startswith("sweep"):
				print(f"ok   {case} {value:08X}: {root:08X} ({root / FIX16_ONE:.6f})")
		sweep_failed = sum(1 for (case, _v, _r, problem) in results if problem and case.startswith("sweep"))
		print(f"sweep: {SWEEP_COUNT - sweep_failed} of {SWEEP_COUNT} exact")

		cost_problem = report_cost(cost)
		if cost_problem:
			failed += 1
			print(f"FAIL cost: {cost_problem}")

		if failed:
			print(f"FAIL {failed} of {len(results) + 1}")
			return 1
		print("ok")
		return 0
	finally:
		if not keep:
			shutil.rmtree(base, ignore_errors=True)


if __name__ == "__main__":
	sys.exit(main())
