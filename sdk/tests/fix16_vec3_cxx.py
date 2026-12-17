"""
Name:         fix16_vec3_cxx.py
Description:  gamemath's C++ vec3 normalization pair test (#304) on the native emulator: builds
              sdk/tests/fix16_vec3_cxx from a reference build of the sdk, runs its two discs with --sci-out, and
              checks what fix16_vec3_t's start_normalization and end_normalization gave for each case's vector
              against the same vector's direction in floating point; the control, the pair as it was before #304,
              must fail that check around 181, 1000 and 30000.
Version:      0.2.1
Created:      29-11-2026
Modified:     16-12-2026 (0.2.1: frames counted from power on with the console drive's boot, #832),
              09-12-2026 (0.2.0: the runs stop on the program's last line, --sci-until, #621; the tree's Janus, #622)
Author:       Sebastian Toyos

On the emulator and not the PC for fix16_vec3.py's reason: the pair is the SH-2's own code (dmuls.l, mac.l, the
DIVU's registers), and a PC build would replace exactly what is under test.

    py sdk/tests/fix16_vec3_cxx.py [reference] [--discs DIR] [--keep FOLDER] [emulator options]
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
from fix16_vec3 import vec3
from sci_out import parse_sci_out, read_cache

# SDK discs reach their program near frame 855; the cases' lines, about 1.6 KB at the SCI's
# 9600 bit/s, take under two seconds more.
FRAMES = 1680
# The program's last line on the SCI, its main's printf("done\n") before it loops: the runs stop at the end of
# the frame it went out in, FRAMES only the cap (#621).
LAST_LINE = "done"

# fix16: 16 fraction bits.
FIX16_ONE = 65536

# #304's Done when: a unit vector within fix16's step of the float one, component by component.
UNIT_TOLERANCE = 1.0

# Between the halves the vector is a copy of itself scaled by a power of two with its largest component in
# [16.0, 32.0) (fix16_vec3.h, fix16_vec3_normalize_start).
BETWEEN_MIN = 16 * FIX16_ONE
BETWEEN_LIMIT = 32 * FIX16_ONE

DISC = "fix16_vec3_cxx"
CONTROL_DISC = "fix16_vec3_cxx_control"

CASES = (
	"short_target",
	"len50",
	"len173",
	"len180",
	"len181_axis",
	"len181_diag",
	"len181_xy",
	"len182",
	"scene_origin",
	"len1000_xy",
	"len1000_diag",
	"len1000_odd",
	"len30000_xy",
	"len30000_diag",
	"len30000_axis",
	"steps",
	"small",
	"max_diag",
	"min_axis",
	"min_max",
	"zero",
)

# The lengths #304 names. The pair before it divided 1.0 by the length in fix16, a reciprocal of 16 bits minus the
# length's integer bits: 362 steps for 181 (the true 362.07), 65 for 1000 (65.54), 2 for 30000 (2.18), so each of
# these comes out 5 to 5536 steps off (modelled on its code). The control must fail every one.
CONTROL_MUST_FAIL = (
	"len181_axis",
	"len181_diag",
	"len181_xy",
	"len182",
	"len1000_xy",
	"len1000_diag",
	"len1000_odd",
	"len30000_xy",
	"len30000_diag",
	"len30000_axis",
)


def check_between(v, between):
	"""What is wrong with the vector between the halves: v scaled by 2^-k, its largest component in [16, 32)."""
	if all(c == 0 for c in v):
		return [] if between == (0, 0, 0) else [f"between {between} for the zero vector, not zero"]

	largest = max(abs(c) for c in between)
	if not BETWEEN_MIN <= largest < BETWEEN_LIMIT:
		return [f"between, the largest component {largest / FIX16_ONE:.6f} is outside [16, 32)"]

	k = round(math.log2(max(abs(c) for c in v) / largest))
	problems = []
	for axis, c, b in zip("xyz", v, between):
		# Scaled down, a component may lose what is under the copy's step; scaled up, nothing.
		err = abs(b * 2.0 ** k - c)
		if (k > 0 and err >= 2.0 ** k) or (k <= 0 and err != 0):
			problems.append(f"between {axis} {b:#x} is not {c:#x} scaled by 2^{-k}")
	return problems


def check_unit(v, unit):
	"""What is wrong with the unit vector, and its largest error in steps."""
	ref_length = math.sqrt(sum(float(c) * c for c in v))
	if ref_length == 0.0:
		return ([] if unit == (0, 0, 0) else [f"unit {unit} for the zero vector, not zero"]), 0.0

	problems = []
	worst = 0.0
	for axis, c, g in zip("xyz", v, unit):
		ref = c / ref_length * FIX16_ONE
		err = abs(g - ref)
		worst = max(worst, err)
		if err > UNIT_TOLERANCE:
			problems.append(f"unit {axis} {g / FIX16_ONE:.6f} where the float is {ref / FIX16_ONE:.6f} ({err:.1f} steps)")
	return problems, worst


def check(text):
	"""One (case, between problems, unit problems, worst unit error) per case in CASES order."""
	lines = {}
	for line in text.splitlines():
		fields = line.split(" ")
		if len(fields) == 4:
			lines[fields[0]] = fields[1:]

	results = []
	for case in CASES:
		if case not in lines:
			results.append((case, ["missing from the program's output"], ["missing"], 0.0))
			continue
		try:
			v, between, unit = (vec3(t) for t in lines[case])
		except ValueError as e:
			results.append((case, [str(e)], [str(e)], 0.0))
			continue
		unit_problems, worst = check_unit(v, unit)
		results.append((case, check_between(v, between), unit_problems, worst))
	return results


def run_disc(run, dirs, base, name):
	"""The master's text, or None after printing why."""
	cue = dirs / f"{name}.cue"
	if not cue.is_file():
		print(f"FAIL: {cue} not found")
		return None

	out_file = base / f"{name}-sci-out.txt"
	cmd = [str(run.path), str(cue), str(FRAMES), run.bios, "--sci-out", str(out_file),
		*sci_project.until_args(run, LAST_LINE)]
	r = subprocess.run(cmd, capture_output=True, text=True)
	if r.returncode != 0:
		print(f"FAIL {name}: exit {r.returncode}\n{r.stderr[-2000:]}")
		return None
	if not out_file.is_file():
		print(f"FAIL {name}: {out_file} was not written")
		return None

	try:
		lines = parse_sci_out(out_file)
	except ValueError as e:
		print(f"FAIL {name}: {e}")
		return None

	text = bytes(byte for (_frame, cpu, _cycle, byte) in lines if cpu == "master").decode("ascii", errors="replace")
	if LAST_LINE not in text.splitlines():
		print(f"FAIL {name}: the program did not reach its end\n{text[-200:]}")
		return None
	return text


def build(reference, base):
	"""The build folder, or None after printing why."""
	cache = reference / "CMakeCache.txt"
	if not cache.is_file():
		print(f"not found: {cache}")
		return None
	entries = read_cache(cache)

	for name in ("CMAKE_HOME_DIRECTORY", "CMAKE_TOOLCHAIN_FILE", "CMAKE_GENERATOR"):
		if not entries.get(name):
			print(f"FAIL: {name} not in CMakeCache.txt")
			return None
	sdk = Path(entries["CMAKE_HOME_DIRECTORY"])
	project = Path(__file__).resolve().parent / "fix16_vec3_cxx"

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
			return None
	return base / "build"


def main():
	parser = argparse.ArgumentParser(description="gamemath's C++ vec3 normalization pair test (#304) on the native "
		"emulator.")
	parser.add_argument("reference", nargs="?", help="the reference build of the sdk (its CMakeCache.txt)")
	parser.add_argument("--discs", metavar="DIR", help="take both discs from DIR and build nothing")
	parser.add_argument("--keep", metavar="FOLDER", help="run in this folder and keep it")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()

	if not args.reference and not args.discs:
		parser.print_usage(sys.stderr)
		print("fix16_vec3_cxx.py: error: one of reference or --discs is required", file=sys.stderr)
		return 2

	keep = Path(args.keep).resolve() if args.keep else None
	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(f"fix16_vec3_cxx.py: {e}")
		return 2
	print(f"emulator: {run}")

	if run.kind != "native":
		print("fix16_vec3_cxx.py: --sci-out is the native emulator's (chevoz_headless, #149); htmlsaturn stays as it is",
			file=sys.stderr)
		return 2

	base = keep if keep else Path(tempfile.mkdtemp(prefix="janus-fix16_vec3_cxx-"))
	base.mkdir(parents=True, exist_ok=True)
	try:
		dirs = Path(args.discs).resolve() if args.discs else build(Path(args.reference).resolve(), base)
		if dirs is None:
			return 1

		text = run_disc(run, dirs, base, DISC)
		if text is None:
			return 1

		failed = 0
		worst_unit = 0.0
		for case, between_problems, unit_problems, unit_err in check(text):
			worst_unit = max(worst_unit, unit_err)
			problems = between_problems + unit_problems
			if problems:
				failed += 1
				print(f"FAIL {case}: " + "; ".join(problems))
			else:
				print(f"ok   {case} (unit within {unit_err:.2f} steps)")
		print(f"largest unit error: {worst_unit:.2f} steps")

		control_text = run_disc(run, dirs, base, CONTROL_DISC)
		if control_text is None:
			return 1

		control_failed = []
		control_worst = {}
		for case, _between_problems, unit_problems, unit_err in check(control_text):
			control_worst[case] = unit_err
			if unit_problems:
				control_failed.append(case)
		passed = [case for case in CONTROL_MUST_FAIL if case not in control_failed]
		print(f"control: the unit check fails {len(control_failed)} of {len(CASES)}; around 181, 1000 and 30000 the "
			f"largest errors are " + ", ".join(f"{case} {control_worst[case]:.1f}" for case in CONTROL_MUST_FAIL))
		if passed:
			print("FAIL control: the pair before #304 passes the unit check on " + ", ".join(passed))
			return 1

		if failed:
			print(f"FAIL {failed} of {len(CASES)}")
			return 1
		print("ok")
		return 0
	finally:
		if not keep:
			shutil.rmtree(base, ignore_errors=True)


if __name__ == "__main__":
	sys.exit(main())
