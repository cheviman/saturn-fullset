"""
Name:         fix16_mat33_cxx.py
Description:  janus.h in a C++ program under C++20 and C++17 (#339) on the native emulator: builds
              sdk/tests/fix16_mat33_cxx from a reference build of the sdk (two discs, -std=c++20 and the SDK's
              -std=c++17, each with -Wsystem-headers), checks that neither compile warns from gamemath nor from the
              test, nor anywhere else but the known warnings below, checks that both controls (fix16_mat33_t's
              constructor as it was before #339) fail to build for the reason the issue names, and so do #353's
              and #354's, runs the discs with --sci-out and checks that the constructors, from nine values and
              from three rows (#354), put each of the nine values in its place.
Version:      0.3.1
Created:      30-11-2026
Modified:     16-12-2026 (0.3.1: frames counted from power on with the console drive's boot, #832),
              09-12-2026 (0.3.0: the runs stop on the program's last line, --sci-until, #621; the tree's Janus, #622)
              07-12-2026 (#502: the rows control is a disc)
Author:       Sebastian Toyos

The reference is external: the nine values main.cxx gives the constructor, all different, which must come back
row by row in the order they were given (row 0 is m00 m01 m02), and the language the disc was built in, which
__cplusplus says (202002 for C++20, 201703 for C++17).

Janus's headers reach a program from -isystem folders, and GCC keeps a system header's warnings to itself: the
old constructor's C++17 warning showed only with -Wsystem-headers (30-11-2026). So the discs are built with it,
each target on its own so its compile's output is read, and every warning is checked: one from gamemath or from
the test fails, and so does one elsewhere that is not in KNOWN_WARNINGS, each of which names its issue.

    py sdk/tests/fix16_mat33_cxx.py reference [--keep FOLDER] [emulator options]
"""

import argparse
import os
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

# SDK discs reach their program near frame 855; the lines take a fraction of a second more.
FRAMES = 1380
# The program's last line on the SCI, its main's printf("done\n") before it loops: the runs stop at the end of
# the frame it went out in, FRAMES only the cap (#621).
LAST_LINE = "done"

# main.cxx's TEST_M00 to TEST_M22, row by row.
ROWS = (
	(0x00010001, 0x00020002, 0x00030003),
	(0x00040004, 0x00050005, 0x00060006),
	(0x00070007, 0x00080008, 0x00090009),
)
MATRICES = ("runtime", "constant", "from_double", "rows", "rows_constant")

# The discs and the __cplusplus each must print.
DISCS = (
	("fix16_mat33_cxx20", 202002),
	("fix16_mat33_cxx17", 201703),
)

# Warnings from Janus's headers that are already issues, as (header, GCC's message): any other fails, and each entry
# names its issue. Empty since #353 put arp.h's and bios.h's __noreturn before their declarations (01-12-2026).
KNOWN_WARNINGS = {
}
# Where a warning must never come from: #339's header and its neighbours, and the test itself.
OWN_PATHS = ("gamemath/", "fix16_mat33_cxx/")
WARNING_LINE = re.compile(r"^(?P<path>[^\s].*?):(?P<line>\d+):(?P<column>\d+): warning: (?P<message>.*?)(?: \[-W[^\]]+\])?$")

# The controls and everything their build must stop on: #339's, GCC's error under C++20 (P0960 reads the
# parenthesized list as one element) and under C++17 the warning GCC gives the same form, which -Werror turns into
# an error; #353's, both warnings arp.h and bios.h gave, as errors; #354's, its link.
CONTROLS = (
	("fix16_mat33_cxx20_control", ("could not convert",)),
	("fix16_mat33_cxx17_control", ("list-initializer for non-class type must not be parenthesized",)),
	("fix16_mat33_noreturn_control", ("'noreturn' attribute does not apply to types", "attribute ignored")),
	# The constructor by name, as ld prints it (mangled, with SH's leading underscore), so that no other undefined
	# symbol passes for it (01-12-2026). The control is a disc since #502, whose stack ASSERT in janus.x stops a
	# link without the stacks' symbols before ld names the constructor (07-12-2026).
	("fix16_mat33_rows_control", ("undefined reference to `__ZN15control_mat33_tC1ERK12fix16_vec3_tS2_S2_'",)),
)


def row_words(text):
	if len(text) != 24:
		raise ValueError(f"not a row: {text!r}")
	return tuple(int(text[i:i + 8], 16) for i in range(0, 24, 8))


def check_warnings(target, output):
	"""Prints each warning of a compile's output and returns the number that fail."""
	failed = 0
	for line in output.splitlines():
		m = WARNING_LINE.match(line.strip())
		if not m:
			continue
		path = m.group("path").replace("\\", "/")
		name = path.rsplit("/", 1)[-1]
		where = f"{name}:{m.group('line')}"
		known = KNOWN_WARNINGS.get((name, m.group("message")))
		if any(own in path for own in OWN_PATHS):
			failed += 1
			print(f"FAIL {target}: a warning from {path}:{m.group('line')}: {m.group('message')}")
		elif known:
			print(f"     {target}: known warning, {known}: {where}: {m.group('message')}")
		else:
			failed += 1
			print(f"FAIL {target}: a warning no issue names, {path}:{m.group('line')}: {m.group('message')}")
	return failed


def check_disc(text, std):
	"""A list of what is wrong in one disc's output."""
	problems = []
	lines = {}
	for line in text.splitlines():
		fields = line.split(" ")
		if fields:
			lines[fields[0]] = fields[1:]
	if lines.get("std") != [str(std)]:
		problems.append(f"__cplusplus is {lines.get('std')}, not {std}")
	for name in MATRICES:
		if name not in lines or len(lines[name]) != len(ROWS):
			problems.append(f"{name}: missing or not three rows: {lines.get(name)}")
			continue
		try:
			got = tuple(row_words(r) for r in lines[name])
		except ValueError as e:
			problems.append(f"{name}: {e}")
			continue
		for r, (got_row, ref_row) in enumerate(zip(got, ROWS)):
			for c, (g, ref) in enumerate(zip(got_row, ref_row)):
				if g != ref:
					problems.append(f"{name}: m{r}{c} is {g:08X}, not {ref:08X}")
	return problems


def main():
	parser = argparse.ArgumentParser(description="janus.h under C++20 and C++17 (#339) on the native emulator.")
	parser.add_argument("reference", help="the reference build of the sdk (its CMakeCache.txt)")
	parser.add_argument("--keep", metavar="FOLDER", help="run in this folder and keep it")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()

	keep = Path(args.keep).resolve() if args.keep else None
	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(f"fix16_mat33_cxx.py: {e}")
		return 2
	print(f"emulator: {run}")

	if run.kind != "native":
		print("fix16_mat33_cxx.py: --sci-out is the native emulator's (chevoz_headless, #149); htmlsaturn stays as "
			"it is", file=sys.stderr)
		return 2

	base = keep if keep else Path(tempfile.mkdtemp(prefix="janus-fix16_mat33_cxx-"))
	base.mkdir(parents=True, exist_ok=True)
	try:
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
		project = Path(__file__).resolve().parent / "fix16_mat33_cxx"
		print(f"sdk: {sdk}")

		cmake = os.environ.get("CMAKE") or entries.get("CMAKE_COMMAND") or "cmake"
		out = base / "build"

		# The project builds only its discs: not the sdk's samples nor its tests.
		configure = [cmake, "-S", str(project), "-B", str(out),
			"-G", entries["CMAKE_GENERATOR"],
			"--toolchain", entries["CMAKE_TOOLCHAIN_FILE"],
			f"-DSATURN_SDK={sdk.as_posix()}",
			"-DSATURN_BUILD_SAMPLES=OFF",
			"-DSATURN_BUILD_TESTS=OFF"]
		for name in ("CMAKE_MAKE_PROGRAM", "CMAKE_BUILD_TYPE", "SATURN_HOST_TOOLS", "SATURN_TOOLCHAIN", "LIBYAUL_IP_DIR"):
			if entries.get(name):
				configure.append(f"-D{name}={entries[name]}")
		# The reference tree's Janus, built once per tree, unless these options change it (#622).
		janus = buildtree.janus_args(entries["CMAKE_CACHEFILE_DIR"], configure)
		configure += janus

		r = subprocess.run(configure, capture_output=True, text=True)
		if r.returncode:
			print(buildlog.command_failure(configure, r))
			return 1

		# The library first (its own sources and flags, not what a program sees), then each program on its own, so
		# its compile's warnings are in its own output, then the discs. With the tree's Janus (#622) the library is
		# the tree's, built by janus_args, and this project has no janus_stage.
		if not janus:
			cmd = [cmake, "--build", str(out), "--target", "janus_stage"]
			r = subprocess.run(cmd, capture_output=True, text=True)
			if r.returncode:
				print(buildlog.command_failure(cmd, r))
				return 1
		# A disc that does not build is a failure, and the other is still built and checked.
		failed = 0
		built = []
		for disc, _std in DISCS:
			cmd = [cmake, "--build", str(out), "--target", disc]
			r = subprocess.run(cmd, capture_output=True, text=True)
			disc_failed = check_warnings(disc, r.stdout + r.stderr)
			if r.returncode:
				print(f"FAIL {disc} does not build:")
				print(buildlog.command_failure(cmd, r))
				failed += 1
				continue
			if not disc_failed:
				print(f"ok   {disc} built with -Wsystem-headers: no warning from gamemath, the test or an unnamed place")
			failed += disc_failed
			cmd = [cmake, "--build", str(out), "--target", f"{disc}_disc"]
			r = subprocess.run(cmd, capture_output=True, text=True)
			if r.returncode:
				print(buildlog.command_failure(cmd, r))
				return 1
			built.append(disc)

		for target, expected in CONTROLS:
			cmd = [cmake, "--build", str(out), "--target", target]
			r = subprocess.run(cmd, capture_output=True, text=True)
			output = r.stdout + r.stderr
			missing = [e for e in expected if e not in output]
			if r.returncode == 0:
				failed += 1
				print(f"FAIL control {target} built: the test can't tell the old code from the new one")
			elif missing:
				failed += 1
				print(f"FAIL control {target} failed, but not on {missing!r}:\n{output[-2000:]}")
			else:
				print(f"ok   control {target} fails to build, on {list(expected)!r} (as it must)")

		for disc, std in DISCS:
			if disc not in built:
				continue
			cue = out / f"{disc}.cue"
			if not cue.is_file():
				print(f"FAIL: {cue} not found")
				return 1
			out_file = base / f"{disc}-sci-out.txt"
			cmd = [str(run.path), str(cue), str(FRAMES), run.bios, "--sci-out", str(out_file),
				*sci_project.until_args(run, LAST_LINE)]
			r = subprocess.run(cmd, capture_output=True, text=True)
			if r.returncode != 0:
				print(f"FAIL {disc}: exit {r.returncode}\n{r.stderr[-2000:]}")
				failed += 1
				continue
			try:
				sci = parse_sci_out(out_file)
			except (ValueError, OSError) as e:
				print(f"FAIL {disc}: {e}")
				failed += 1
				continue
			text = bytes(b for (_frame, cpu, _cycle, b) in sci if cpu == "master").decode("ascii", errors="replace")
			if LAST_LINE not in text.splitlines():
				print(f"FAIL {disc}: the program did not reach its end\n{text[-200:]}")
				failed += 1
				continue
			problems = check_disc(text, std)
			if problems:
				failed += 1
				for problem in problems:
					print(f"FAIL {disc}: {problem}")
			else:
				print(f"ok   {disc}: __cplusplus {std}, the nine values in their places in "
					f"{', '.join(MATRICES)}")

		if failed:
			print(f"FAIL {failed} checks")
			return 1
		print("ok")
		return 0
	finally:
		if not keep:
			shutil.rmtree(base, ignore_errors=True)


if __name__ == "__main__":
	sys.exit(main())
