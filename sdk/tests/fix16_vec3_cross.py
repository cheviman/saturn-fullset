"""
Name:         fix16_vec3_cross.py
Description:  gamemath's fix16 cross product test (#338) on the native emulator: builds sdk/tests/fix16_vec3_cross
              from a reference build of the sdk, runs the disc with --sci-out, checks each component
              fix16_vec3_cross gave against the exact one worked out in integer math, checks that the control
              (libyaul's code, on the same disc) fails, and reports the cycles a call of each takes.
Version:      0.2.1
Created:      30-11-2026
Modified:     16-12-2026 (0.2.1: frames counted from power on with the console drive's boot, #832),
              09-12-2026 (0.2.0: the runs stop on the program's last line, --sci-until, #621; the tree's Janus, #622)
Author:       Sebastian Toyos

Why on the emulator and not on the PC: the function is the SH-2's own code (dmuls.l, subc, xtrct), and a PC build
would replace exactly that. The reference is external: each component of the vectors the program printed, the
exact a * d - b * c in units of 2^-32, rounded to the nearest step with half a step away from zero, and fix16's
largest or most negative value past it (the header's contract, fix16_vec3.h). Every component must be that
exactly.

The control is libyaul's code, compiled into the same disc (main.c's _control_cross): its components must be
the exact ones on the cases of whole steps (so the check can pass) and must miss at least one other, or the test
could not tell the two apart. The cost is information, not a check: the FRT ticks of each pass over the cases
(phi/8, 8 cycles a tick, from cpu_init) over the calls of a pass, with the call through a pointer and its loop.

    py sdk/tests/fix16_vec3_cross.py [reference] [--discs DIR] [--keep FOLDER] [emulator options]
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

# SDK discs reach their program near frame 855 with the US BIOS; the cases' lines, about 3.6 KB at the SCI's
# 9600 bit/s, take about four seconds more.
FRAMES = 1980
# The program's last line on the SCI, its main's printf("done\n") before it loops: the runs stop at the end of
# the frame it went out in, FRAMES only the cap (#621).
LAST_LINE = "done"

# fix16: 16 fraction bits. A product of two fix16 words is in units of 2^-32, so a component of the cross product
# in steps is that over 2^16.
FIX16_ONE = 65536
FIX16_SHIFT = 16
HALF_STEP = 1 << (FIX16_SHIFT - 1)
FIX16_MAX = 0x7FFFFFFF
FIX16_MIN = -0x80000000

# The FRT's divisor by TCR's CKS1-0: phi/8, /32, /128 (SH7604 hardware manual, TCR, p.302).
FRT_DIVISORS = {0: 8, 1: 32, 2: 128}
# One FRC wrap, FRC being 16 bits (11.2.1, p.298): a pass must take fewer ticks (main.c's TIMING_PASSES note).
FRC_WRAP_TICKS = 0x10000

# main.c's cases, in its order.
CASES = (
	"axes",
	"axes_swapped",
	"header_example",
	"zero",
	"parallel",
	"ints",
	"wrap100",
	"min_parallel",
	"odd_mid",
	"odd_mid_swapped",
	"odd_98",
	"lookat_right",
	"lookat_up",
	"near_parallel",
	"wrap_huge",
	"tenths",
	"tenths_swapped",
	"tie_half",
	"tie_half_swapped",
	"tie_one_half",
	"tie_one_half_swapped",
	"top_exact",
	"top_tie_past",
	"top_tie_in",
	"bottom_exact",
	"bottom_tie_past",
	"bottom_tie_in",
	"min_by_neg_one",
	"past_200",
	"past_200_neg",
	"past_odd",
	"min_axes",
	"min_max",
	"max_mixed",
)

# The cases whose cross product is whole steps inside fix16, where libyaul's code was right: the control must pass
# them, so a failing control is the contract's and not the check's.
CONTROL_PASSES = (
	"axes",
	"axes_swapped",
	"header_example",
	"zero",
	"parallel",
	"ints",
	"wrap100",
	"min_parallel",
)


def signed(word):
	return word - (1 << 32) if word & 0x80000000 else word


def vec3(text):
	"""Three raw fix16 words from 24 hex digits."""
	if len(text) != 24:
		raise ValueError(f"not a vector: {text!r}")
	return tuple(signed(int(text[i:i + 8], 16)) for i in range(0, 24, 8))


def rounded_component(a, d, b, c):
	"""a * d - b * c in fix16 steps, rounded to the nearest with half a step away from zero, saturated."""
	difference = a * d - b * c
	magnitude = (abs(difference) + HALF_STEP) >> FIX16_SHIFT
	steps = magnitude if difference >= 0 else -magnitude
	return max(FIX16_MIN, min(FIX16_MAX, steps))


def exact_cross(v0, v1):
	x0, y0, z0 = v0
	x1, y1, z1 = v1
	return (rounded_component(y0, z1, z0, y1),
		rounded_component(z0, x1, x0, z1),
		rounded_component(x0, y1, y0, x1))


def describe(v):
	return "(" + ", ".join(f"{c / FIX16_ONE:.6f}" for c in v) + ")"


def component_problems(got, ref):
	problems = []
	for axis, g, r in zip("xyz", got, ref):
		if g != r:
			problems.append(f"{axis} {g / FIX16_ONE:.6f} where the exact rounded is {r / FIX16_ONE:.6f} "
				f"({g - r:+d} steps)")
	return problems


def parse(text):
	"""{case: (v0, v1, sdk, control)} and the cost line's fields, or raises ValueError."""
	lines = {}
	cost = None
	for line in text.splitlines():
		fields = line.split(" ")
		if fields[0] == "cost":
			cost = fields[1:]
		elif len(fields) == 5:
			lines[fields[0]] = tuple(vec3(f) for f in fields[1:])
	return lines, cost


def check(lines):
	"""(sdk failures, control failures, problems) over CASES."""
	sdk_failed = []
	control_failed = []
	problems = []
	for case in CASES:
		if case not in lines:
			problems.append(f"{case}: missing from the program's output")
			continue
		v0, v1, sdk, control = lines[case]
		ref = exact_cross(v0, v1)
		sdk_problems = component_problems(sdk, ref)
		if sdk_problems:
			sdk_failed.append(case)
			print(f"FAIL {case} {describe(v0)} x {describe(v1)}: " + "; ".join(sdk_problems))
		else:
			print(f"ok   {case}: {describe(sdk)}")
		control_problems = component_problems(control, ref)
		if control_problems:
			control_failed.append(case)
			print(f"     control misses {case}: " + "; ".join(control_problems))
		# v1 x v0 = -(v0 x v1) to the step, the rounding's other promise, wherever the negation fits.
		if case.endswith("_swapped"):
			original = case[:-len("_swapped")]
			if original in lines:
				first = lines[original][2]
				expected = tuple(-c if -c <= FIX16_MAX else FIX16_MAX for c in first)
				if sdk != expected:
					problems.append(f"{case}: {describe(sdk)} is not -{describe(first)}")
	return sdk_failed, control_failed, problems


def report_cost(cost):
	"""Prints the cost of each function and returns a problem or None."""
	if cost is None or len(cost) < 4:
		return f"no cost line: {cost}"
	try:
		calls, cks = int(cost[0]), int(cost[1])
		passes = [(field[0], int(field[1:])) for field in cost[2:]]
	except (ValueError, IndexError):
		return f"the cost line is not numbers: {cost}"
	if cks not in FRT_DIVISORS:
		return f"the FRT counted with CKS1-0 {cks}, not phi/8, /32 or /128"
	if any(kind not in "sce" for kind, _ in passes):
		return f"a pass is neither the SDK's (s), the control's (c) nor the baseline's (e): {cost}"
	if any(t >= FRC_WRAP_TICKS for _, t in passes):
		return f"a pass took {max(t for _, t in passes)} ticks, one FRC wrap or more"
	divisor = FRT_DIVISORS[cks]
	sdk = [t for kind, t in passes if kind == "s"]
	control = [t for kind, t in passes if kind == "c"]
	empty = [t for kind, t in passes if kind == "e"]
	if not sdk or not control or not empty:
		return f"the cost line lacks the SDK's, the control's or the baseline's passes: {cost}"

	def cycles(ticks):
		return ticks * divisor / calls

	print(f"cost: {calls} calls a pass, ticks at phi/{divisor} in pass order {' '.join(cost[2:])}")
	print(f"  fix16_vec3_cross: {cycles(sdk[-1]):.1f} cycles a call with the call and loop, "
		f"{cycles(sdk[-1] - empty[-1]):.1f} without (last passes)")
	print(f"  control (libyaul's): {cycles(control[-1]):.1f} cycles a call with the call and loop, "
		f"{cycles(control[-1] - empty[-1]):.1f} without")
	print(f"  baseline (an empty call): {cycles(empty[-1]):.1f} cycles a call")
	signs = ["+" if s > c else ("-" if s < c else "0") for s, c in zip(sdk, control)]
	print(f"  SDK minus control, pass by pass: {' '.join(signs)}")
	return None


def main():
	parser = argparse.ArgumentParser(description="gamemath's fix16 cross product test (#338) on the native emulator.")
	parser.add_argument("reference", nargs="?", help="the reference build of the sdk (its CMakeCache.txt)")
	parser.add_argument("--discs", metavar="DIR", help="take the disc from DIR and build nothing")
	parser.add_argument("--keep", metavar="FOLDER", help="run in this folder and keep it")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()

	if not args.reference and not args.discs:
		parser.print_usage(sys.stderr)
		print("fix16_vec3_cross.py: error: one of reference or --discs is required", file=sys.stderr)
		return 2

	keep = Path(args.keep).resolve() if args.keep else None
	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(f"fix16_vec3_cross.py: {e}")
		return 2
	print(f"emulator: {run}")

	if run.kind != "native":
		print("fix16_vec3_cross.py: --sci-out is the native emulator's (chevoz_headless, #149); htmlsaturn stays as "
			"it is", file=sys.stderr)
		return 2

	base = keep if keep else Path(tempfile.mkdtemp(prefix="janus-fix16_vec3_cross-"))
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
			project = Path(__file__).resolve().parent / "fix16_vec3_cross"
			print(f"sdk: {sdk}")

			cmake = os.environ.get("CMAKE") or entries.get("CMAKE_COMMAND") or "cmake"

			# The project builds only its disc: not the sdk's samples nor its tests.
			configure = [cmake, "-S", str(project), "-B", str(base / "build"),
				"-G", entries["CMAKE_GENERATOR"],
				"--toolchain", entries["CMAKE_TOOLCHAIN_FILE"],
				f"-DSATURN_SDK={sdk.as_posix()}",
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

		cue = dirs / "fix16_vec3_cross.cue"
		if not cue.is_file():
			print(f"FAIL: {cue} not found")
			return 1

		out_file = base / "fix16_vec3_cross-sci-out.txt"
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

		try:
			lines, cost = parse(text)
		except ValueError as e:
			print(f"FAIL: {e}")
			return 1

		sdk_failed, control_failed, problems = check(lines)
		for problem in problems:
			print(f"FAIL {problem}")

		control_wrong_pass = [case for case in CONTROL_PASSES if case in control_failed]
		if control_wrong_pass:
			problems.append(f"the control missed cases of whole steps it must pass: {control_wrong_pass}")
			print(f"FAIL {problems[-1]}")
		if not control_failed:
			problems.append("the control passed every case: the test cannot tell it from the SDK's")
			print(f"FAIL {problems[-1]}")
		else:
			print(f"control: misses {len(control_failed)} of {len(CASES)} (as it must): {', '.join(control_failed)}")

		cost_problem = report_cost(cost)
		if cost_problem:
			problems.append(cost_problem)
			print(f"FAIL {cost_problem}")

		if sdk_failed or problems:
			print(f"FAIL fix16_vec3_cross misses {len(sdk_failed)} of {len(CASES)}; {len(problems)} other problems")
			return 1
		print(f"ok: {len(CASES)} of {len(CASES)} exact")
		return 0
	finally:
		if not keep:
			shutil.rmtree(base, ignore_errors=True)


if __name__ == "__main__":
	sys.exit(main())
