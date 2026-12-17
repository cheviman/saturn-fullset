"""
Name:         fix16_cross.py
Description:  gamemath's fix16 cross magnitude test (#303) on the native emulator: builds sdk/tests/fix16_cross
              from a reference build of the sdk, runs the disc with --sci-out, and checks what
              fix16_vec3_cross_mag gave for each case's pair of vectors against the pair's squared cross product
              worked out in exact integer math.
Version:      0.2.1
Created:      29-11-2026
Modified:     16-12-2026 (0.2.1: frames counted from power on with the console drive's boot, #832),
              09-12-2026 (0.2.0: the runs stop on the program's last line, --sci-until, #621; the tree's Janus, #622)
Author:       Sebastian Toyos

Why on the emulator and not on the PC, as fix16_vec3.py (#136): the function is the SH-2's own code (dmuls.l and
dmulu.l for the 64-bit products), and a PC build would replace exactly that. The reference is external: the
exact squared magnitude of the vectors the program printed, as a fraction, which float could not hold (its
sums reach 2^126).

    py sdk/tests/fix16_cross.py [reference] [--discs DIR] [--keep FOLDER] [emulator options]
"""

import argparse
import os
import shutil
import subprocess
import sys
import tempfile
from fractions import Fraction
from pathlib import Path

import buildlog
import buildtree
import framecheck
import sci_project
from sci_out import parse_sci_out, read_cache

# SDK discs reach their program near frame 855 with the US BIOS; the cases' lines, about 2.3 KB at the SCI's
# 9600 bit/s, take about two seconds more.
FRAMES = 1680
# The program's last line on the SCI, its main's printf("done\n") before it loops: the runs stop at the end of
# the frame it went out in, FRAMES only the cap (#621).
LAST_LINE = "done"

# fix16: 16 fraction bits. A product of two fix16 words is in units of 2^-32, so the squared magnitude of a cross
# product of them is in units of 2^-64, and in fix16 steps it is that over 2^48.
FIX16_ONE = 65536
FIX16_MAX = 0x7FFFFFFF
SQUARE_TO_STEPS = 1 << 48

# #303's Done when: right wherever the result fits fix16, which the header states as the exact squared magnitude
# rounded to the nearest step, so within half a step of it; fix16's largest value past it.
TOLERANCE = Fraction(1, 2)
SATURATED = Fraction(FIX16_MAX) + TOLERANCE

CASES = (
	"axes",
	"int12",
	"int150",
	"len181",
	"steps",
	"zero",
	"min_parallel",
	"max_parallel",
	"wrap100",
	"wrap125",
	"wrap_odd",
	"near_parallel",
	"round_up",
	"odd_mid",
	"odd_98",
	"wrap_frac",
	"wrap_huge",
	"len179",
	"scale_drop",
	"edge_top",
	"edge_in",
	"edge_past",
	"edge_step_past",
	"len182",
	"past_odd",
	"len1000",
	"component256",
	"wrap_past",
	"wrap_huge_past",
	"odd_big",
	"min_axes",
	"min_max",
)


def signed(word):
	return word - (1 << 32) if word & 0x80000000 else word


def vec3(text):
	"""Three raw fix16 words from 24 hex digits."""
	if len(text) != 24:
		raise ValueError(f"not a vector: {text!r}")
	return tuple(signed(int(text[i:i + 8], 16)) for i in range(0, 24, 8))


def exact_cross_mag(v0, v1):
	"""|v0 x v1|^2 in fix16 steps, as an exact fraction."""
	x0, y0, z0 = v0
	x1, y1, z1 = v1
	cross = (y0 * z1 - z0 * y1, z0 * x1 - x0 * z1, x0 * y1 - y0 * x1)
	return Fraction(sum(c * c for c in cross), SQUARE_TO_STEPS)


def check_case(v0, v1, got):
	"""A list of what is wrong, and the error in steps (0 for a result past fix16)."""
	ref = exact_cross_mag(v0, v1)
	if ref >= SATURATED:
		if got != FIX16_MAX:
			return [f"{got / FIX16_ONE:.6f} where the exact {float(ref) / FIX16_ONE:.6f} is past fix16's largest, "
				f"which it must give"], 0.0
		return [], 0.0
	err = abs(got - ref)
	if err > TOLERANCE:
		return [f"{got / FIX16_ONE:.6f} where the exact is {float(ref) / FIX16_ONE:.6f} ({float(err):.2f} steps)"], \
			float(err)
	return [], float(err)


def check(text):
	"""One (case, problems, error in steps) per case in CASES order."""
	lines = {}
	for line in text.splitlines():
		fields = line.split(" ")
		if len(fields) == 4:
			lines[fields[0]] = fields[1:]

	results = []
	for case in CASES:
		if case not in lines:
			results.append((case, ["missing from the program's output"], 0.0))
			continue
		v0_text, v1_text, result_text = lines[case]
		try:
			v0, v1 = vec3(v0_text), vec3(v1_text)
			got = signed(int(result_text, 16))
		except ValueError as e:
			results.append((case, [str(e)], 0.0))
			continue
		problems, err = check_case(v0, v1, got)
		results.append((case, problems, err))
	return results


def main():
	parser = argparse.ArgumentParser(description="gamemath's fix16 cross magnitude test (#303) on the native emulator.")
	parser.add_argument("reference", nargs="?", help="the reference build of the sdk (its CMakeCache.txt)")
	parser.add_argument("--discs", metavar="DIR", help="take the disc from DIR and build nothing")
	parser.add_argument("--keep", metavar="FOLDER", help="run in this folder and keep it")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()

	if not args.reference and not args.discs:
		parser.print_usage(sys.stderr)
		print("fix16_cross.py: error: one of reference or --discs is required", file=sys.stderr)
		return 2

	keep = Path(args.keep).resolve() if args.keep else None
	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(f"fix16_cross.py: {e}")
		return 2
	print(f"emulator: {run}")

	if run.kind != "native":
		print("fix16_cross.py: --sci-out is the native emulator's (chevoz_headless, #149); htmlsaturn stays as it is",
			file=sys.stderr)
		return 2

	base = keep if keep else Path(tempfile.mkdtemp(prefix="janus-fix16_cross-"))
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
			project = Path(__file__).resolve().parent / "fix16_cross"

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

		cue = dirs / "fix16_cross.cue"
		if not cue.is_file():
			print(f"FAIL: {cue} not found")
			return 1

		out_file = base / "fix16_cross-sci-out.txt"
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
		worst = 0.0
		for case, problems, err in check(text):
			worst = max(worst, err)
			if problems:
				failed += 1
				print(f"FAIL {case}: " + "; ".join(problems))
			else:
				print(f"ok   {case} (within {err:.2f} steps)")

		print(f"largest error: {worst:.2f} steps")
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
