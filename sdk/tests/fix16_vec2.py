"""
Name:         fix16_vec2.py
Description:  gamemath's fix16 vec2 test (#302) on the native emulator: builds sdk/tests/fix16_vec2 from a reference
              build of the sdk, runs the disc with --sci-out, and checks what fix16_vec2_normalize,
              fix16_vec2_normalized, fix16_vec2_length and fix16_vec2_sqr_length gave for each case's vector against
              the same vector's direction, length and squared length in floating point.
Version:      0.2.1
Created:      29-11-2026
Modified:     16-12-2026 (0.2.1: frames counted from power on with the console drive's boot, #832),
              09-12-2026 (0.2.0: the runs stop on the program's last line, --sci-until, #621; the tree's Janus, #622)
Author:       Sebastian Toyos

Modelled on fix16_vec3.py (#136). On the emulator and not on the PC for the same reason: the functions are the
SH-2's own code (mac.l, dmuls.l and xtrct in fix16.h and fix16_vec2.h, the DIVU's registers in cpu/divu.h), and a
PC build would have to replace exactly what is under test. The native emulator runs that code as the SH-2 does
(LLE), and the reference is external: the float result of the vector the program printed.

    py sdk/tests/fix16_vec2.py [reference] [--discs DIR] [--keep FOLDER] [emulator options]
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

# SDK discs reach their program near frame 855; the cases' lines, about 2 KB at the SCI's
# 9600 bit/s, take about two seconds more.
FRAMES = 1680
# The program's last line on the SCI, its main's printf("done\n") before it loops: the runs stop at the end of
# the frame it went out in, FRAMES only the cap (#621).
LAST_LINE = "done"

# fix16: 16 fraction bits.
FIX16_ONE = 65536
FIX16_MAX = 0x7FFFFFFF

# #302's Done when: a unit vector within fix16's step of the float one, component by component.
UNIT_TOLERANCE = 1.0
# The length: one step, or, for a vector the function scales down to keep the squares in fix16, one part in
# 2^19 of it (the largest component keeps 21 bits, fix16_vec-internal.h).
LENGTH_TOLERANCE = 1.0
LENGTH_RELATIVE = 2.0 ** -19
# The squared length, while it fits fix16 (fix16_vec2.h: a length under 181): xtrct keeps the middle 32 bits of
# mac.l's exact sum, so it is the float's floor, within one step. Past fix16 it wraps, as its header says, and is
# not checked.
SQR_LENGTH_TOLERANCE = 1.0

CASES = (
	"len50",
	"len141",
	"len170",
	"len180",
	"len181_axis",
	"len181_diag",
	"len181_neg",
	"len182",
	"len1000_xy",
	"len1000_diag",
	"len1000_odd",
	"len30000_xy",
	"len30000_diag",
	"len30000_axis",
	"step",
	"steps",
	"small",
	"max_axis",
	"max_diag",
	"min_axis",
	"min_y",
	"min_max",
	"zero",
)


def signed(word):
	return word - (1 << 32) if word & 0x80000000 else word


def vec2(text):
	"""Two raw fix16 words from 16 hex digits."""
	if len(text) != 16:
		raise ValueError(f"not a vector: {text!r}")
	return tuple(signed(int(text[i:i + 8], 16)) for i in range(0, 16, 8))


def check_sqr_length(v, sqr_length):
	"""What is wrong with the squared length, where it fits fix16."""
	# In raw fix16 words: the squares of raw words carry 32 fraction bits.
	ref = sum(float(c) * c for c in v) / FIX16_ONE
	if ref > FIX16_MAX:
		return []
	err = abs(sqr_length - ref)
	if err > SQR_LENGTH_TOLERANCE:
		return [f"sqr_length {sqr_length / FIX16_ONE:.6f} where the float is {ref / FIX16_ONE:.6f} ({err:.1f} steps)"]
	return []


def check_case(v, normalize, normalized, length, sqr_length):
	"""A list of what is wrong, and the largest errors (unit steps, length steps)."""
	problems = check_sqr_length(v, sqr_length)
	ref_length = math.sqrt(sum(float(c) * c for c in v))

	if ref_length == 0.0:
		for name, got in (("normalize", normalize), ("normalized", normalized)):
			if got != (0, 0):
				problems.append(f"{name} gave {got} for the zero vector, not zero")
		if length != 0:
			problems.append(f"length {length} for the zero vector")
		return problems, 0.0, 0.0

	worst_unit = 0.0
	for name, got in (("normalize", normalize), ("normalized", normalized)):
		for axis, c, g in zip("xy", v, got):
			ref = c / ref_length * FIX16_ONE
			err = abs(g - ref)
			worst_unit = max(worst_unit, err)
			if err > UNIT_TOLERANCE:
				problems.append(f"{name} {axis} {g / FIX16_ONE:.6f} where the float is {ref / FIX16_ONE:.6f} "
					f"({err:.1f} steps)")

	if ref_length > FIX16_MAX:
		# The length does not fit fix16: the function gives its largest value.
		worst_length = 0.0
		if length != FIX16_MAX:
			problems.append(f"length {length / FIX16_ONE:.4f} where the float {ref_length / FIX16_ONE:.4f} is past "
				f"fix16's largest, which it must give")
	else:
		worst_length = abs(length - ref_length)
		allowed = max(LENGTH_TOLERANCE, ref_length * LENGTH_RELATIVE)
		if worst_length > allowed:
			problems.append(f"length {length / FIX16_ONE:.6f} where the float is {ref_length / FIX16_ONE:.6f} "
				f"({worst_length:.1f} steps, {allowed:.1f} allowed)")

	return problems, worst_unit, worst_length


def check(text):
	"""One (case, problems, worst unit error, worst length error) per case in CASES order."""
	lines = {}
	for line in text.splitlines():
		fields = line.split(" ")
		if len(fields) == 6:
			lines[fields[0]] = fields[1:]

	results = []
	for case in CASES:
		if case not in lines:
			results.append((case, ["missing from the program's output"], 0.0, 0.0))
			continue
		v_text, a_text, b_text, length_text, sqr_text = lines[case]
		try:
			v, a, b = vec2(v_text), vec2(a_text), vec2(b_text)
			length = signed(int(length_text, 16))
			sqr_length = signed(int(sqr_text, 16))
		except ValueError as e:
			results.append((case, [str(e)], 0.0, 0.0))
			continue
		problems, worst_unit, worst_length = check_case(v, a, b, length, sqr_length)
		results.append((case, problems, worst_unit, worst_length))
	return results


def main():
	parser = argparse.ArgumentParser(description="gamemath's fix16 vec2 test (#302) on the native emulator.")
	parser.add_argument("reference", nargs="?", help="the reference build of the sdk (its CMakeCache.txt)")
	parser.add_argument("--discs", metavar="DIR", help="take the disc from DIR and build nothing")
	parser.add_argument("--keep", metavar="FOLDER", help="run in this folder and keep it")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()

	if not args.reference and not args.discs:
		parser.print_usage(sys.stderr)
		print("fix16_vec2.py: error: one of reference or --discs is required", file=sys.stderr)
		return 2

	keep = Path(args.keep).resolve() if args.keep else None
	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(f"fix16_vec2.py: {e}")
		return 2
	print(f"emulator: {run}")

	if run.kind != "native":
		print("fix16_vec2.py: --sci-out is the native emulator's (chevoz_headless, #149); htmlsaturn stays as it is",
			file=sys.stderr)
		return 2

	base = keep if keep else Path(tempfile.mkdtemp(prefix="janus-fix16_vec2-"))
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
			project = Path(__file__).resolve().parent / "fix16_vec2"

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

		cue = dirs / "fix16_vec2.cue"
		if not cue.is_file():
			print(f"FAIL: {cue} not found")
			return 1

		out_file = base / "fix16_vec2-sci-out.txt"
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
		worst_unit = 0.0
		worst_length = 0.0
		for case, problems, unit_err, length_err in check(text):
			worst_unit = max(worst_unit, unit_err)
			worst_length = max(worst_length, length_err)
			if problems:
				failed += 1
				print(f"FAIL {case}: " + "; ".join(problems))
			else:
				print(f"ok   {case} (unit within {unit_err:.2f} steps, length within {length_err:.1f})")

		print(f"largest errors: unit {worst_unit:.2f} steps, length {worst_length:.1f} steps")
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
