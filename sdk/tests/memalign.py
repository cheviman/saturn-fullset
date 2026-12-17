#!/usr/bin/env python3
"""
Name:         memalign.py
Description:  The memalign and aligned_alloc test (#334) on the native emulator: builds sdk/tests/memalign, a program
              that calls both with no declaration of its own under -Werror, runs its disc with --sci-out and checks
              each block the program printed: where it is, its alignment, that it overlaps no other and reads back.
Version:      0.2.1
Created:      29-11-2026
Modified:     16-12-2026 (0.2.1: frames counted from power on with the console drive's boot, #832),
              09-12-2026 (0.2.0: the runs stop on the program's last line, --sci-until, #621; the tree's Janus, #622)
Author:       Sebastian Toyos

Why it is built this way (#334): the build itself is the first check, since an implicit declaration stops a
-Werror build. What each case must give comes from outside the program: C11's rule that a valid alignment is a power
of two (6.2.8p4), DR 460's null pointer for one that isn't (aligned_alloc.c), and high work RAM's bounds, where
malloc's heap is. The program judges only its read back. The control, --control shift, is the same program whose
blocks are CONTROL_SHIFT bytes past their alignment (main.c): every alignment above that must fail its check and
every other check pass.

    py sdk/tests/memalign.py <repository's build of the sdk> [--control shift] [--keep <folder>]
        [--emulator native|PATH] [--config INI] [--bios us|eur|jp|PATH] [--bios-dir DIR]

The sdk, the toolchain and the other settings come from the reference's CMakeCache.txt, so the project is built as
the reference was, with the cmake that configured it (CMAKE in the environment overrides it).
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


# The program prints its 15 lines in well under a second at 9600 bit/s once the BIOS hands over, near frame 855.
FRAMES = 1980

# High work RAM, where malloc's heap is, from the program's end to the RAM's (sdk/README.md's memory zones; map.h's
# HWRAM and HWRAM_SIZE). The cases ask for about 100 KB with their alignments' gaps, which the heap holds.
HWRAM_BASE = 0x06000000
HWRAM_SIZE = 0x00100000
HWRAM_END = HWRAM_BASE + HWRAM_SIZE

FUNCTIONS = ("memalign", "aligned_alloc")

LINE = re.compile(r'^(memalign|aligned_alloc) (\d+) (\d+) (?:(NULL)|0x([0-9a-f]{8}) (ok|bad (\d+)))$')
DONE = re.compile(r'^memalign: (\d+) cases$')
# The same line as the runs' end, with memalign_test.h's count of cases: they stop at the end of the frame it went
# out in, FRAMES only the cap (#621).
LAST_LINE = "memalign: {} cases"


def read_cases(header):
	"""The MEMALIGN_CASE lines of memalign_test.h as (function, alignment, size). Raises ValueError."""
	cases = []
	for line in header.read_text(encoding="utf-8", errors="replace").splitlines():
		match = re.match(r'\s*MEMALIGN_CASE\((\w+),\s*(\d+),\s*(\d+)\)', line)
		if match:
			if match.group(1) not in FUNCTIONS:
				raise ValueError(f"{header.name}: unknown function {match.group(1)!r}")
			cases.append((match.group(1), int(match.group(2)), int(match.group(3))))
	if not cases:
		raise ValueError(f"{header.name}: no MEMALIGN_CASE")
	return cases


def read_shift(main_c):
	"""main.c's CONTROL_SHIFT. Raises ValueError."""
	match = re.search(r'#define\s+CONTROL_SHIFT\s+(\d+)', main_c.read_text(encoding="utf-8", errors="replace"))
	if not match:
		raise ValueError(f"CONTROL_SHIFT not in {main_c}")
	return int(match.group(1))


def is_power_of_two(n):
	return n != 0 and (n & (n - 1)) == 0


def expects_block(alignment, size):
	"""True when the case must give a block: its alignment is a power of two (C11 6.2.8p4) and some multiple of it
	in high work RAM has size bytes after it; otherwise NULL (DR 460)."""
	if not is_power_of_two(alignment):
		return False
	first = -(-HWRAM_BASE // alignment) * alignment
	return first + size <= HWRAM_END


def master_lines(path):
	"""The text the master sent, split into lines."""
	text = bytes(b for (_, cpu, _, b) in parse_sci_out(path) if cpu == "master")
	return text.decode("ascii", errors="replace").split("\n")


def check(lines, cases):
	"""The checks on the program's lines: a list of (case index or None, check name, passed, detail)."""
	results = []
	if len(lines) < len(cases) + 1:
		results.append((None, "lines", False, f"{len(lines)} lines, want {len(cases) + 1}"))
		return results

	blocks = []
	for i, (function, alignment, size) in enumerate(cases):
		line = lines[i]
		match = LINE.match(line)
		if not match or (match.group(1), int(match.group(2)), int(match.group(3))) != (function, alignment, size):
			results.append((i, "line", False, f"got {line!r}, want {function} {alignment} {size} ..."))
			continue

		if not expects_block(alignment, size):
			results.append((i, "NULL", match.group(4) == "NULL", f"got {line!r}"))
			continue

		if match.group(4) == "NULL":
			results.append((i, "block", False, "got NULL"))
			continue
		address = int(match.group(5), 16)
		results.append((i, "block", True, ""))
		results.append((i, "aligned", address % alignment == 0, f"0x{address:08x} is {address % alignment} past a "
			f"multiple of {alignment}"))
		results.append((i, "in high work RAM", HWRAM_BASE <= address and address + size <= HWRAM_END,
			f"0x{address:08x}-0x{address + size:08x}"))
		results.append((i, "reads back", match.group(6) == "ok", match.group(6)))
		blocks.append((i, address, size))

	for i, address, size in blocks:
		others = [j for (j, a, n) in blocks if j != i and address < a + n and a < address + size]
		results.append((i, "overlaps none", not others, f"overlaps case {others}"))

	done = DONE.match(lines[len(cases)])
	results.append((None, "done", bool(done) and int(done.group(1)) == len(cases), f"got {lines[len(cases)]!r}"))
	return results


def main():
	parser = argparse.ArgumentParser(description="The memalign and aligned_alloc test (#334) on the native emulator.")
	parser.add_argument("build", help="the repository's build of the sdk (its CMakeCache.txt)")
	parser.add_argument("--keep", metavar="FOLDER", help="build and run in this folder and keep it")
	parser.add_argument("--control", choices=["shift"],
		help="shift: the control, whose blocks are CONTROL_SHIFT bytes past their alignment; every alignment check "
		"above that must FAIL and every other check pass")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()
	keep = Path(args.keep).resolve() if args.keep else None
	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(f"memalign: {e}")
		return 2
	print(f"emulator: {run}")
	if run.kind != "native":
		print("memalign: --sci-out is the native emulator's (chevoz_headless, #149)", file=sys.stderr)
		return 2

	cache = Path(args.build).resolve() / "CMakeCache.txt"
	if not cache.is_file():
		print(f"not found: {cache}")
		return 1
	entries = read_cache(cache)
	for name in ("CMAKE_HOME_DIRECTORY", "CMAKE_TOOLCHAIN_FILE", "CMAKE_GENERATOR"):
		if not entries.get(name):
			print(f"FAIL: {name} not in CMakeCache.txt")
			return 1
	# The sdk folder comes from the build's own cache, never from this file's location.
	sdk = Path(entries["CMAKE_HOME_DIRECTORY"])
	project = sdk / "tests" / "memalign"
	try:
		cases = read_cases(project / "memalign_test.h")
		shift = read_shift(project / "main.c")
	except (OSError, ValueError) as e:
		print(f"FAIL: {e}")
		return 1
	# memalign takes only powers of two (malloc.h): a case of another alignment is the table's error.
	for function, alignment, size in cases:
		if function == "memalign" and not is_power_of_two(alignment):
			print(f"FAIL: memalign_test.h: memalign {alignment} {size}: memalign takes only powers of two")
			return 1

	cmake = os.environ.get("CMAKE") or entries.get("CMAKE_COMMAND") or "cmake"
	base = keep if keep else Path(tempfile.mkdtemp(prefix="janus-memalign-"))
	base.mkdir(parents=True, exist_ok=True)
	try:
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

		disc = "memalign_control" if args.control else "memalign"
		cue = base / "build" / f"{disc}.cue"
		if not cue.is_file():
			print(f"FAIL: {cue} was not built")
			return 1
		out_file = base / f"{disc}-sci-out.txt"
		cmd = [str(run.path), str(cue), str(FRAMES), run.bios, "--sci-out", str(out_file),
			*sci_project.until_args(run, LAST_LINE.format(len(cases)))]
		r = subprocess.run(cmd, capture_output=True, text=True)
		if r.returncode != 0:
			print(f"FAIL {disc}: exit {r.returncode}\n{r.stderr[-4096:]}")
			return 1
		if not out_file.is_file():
			print(f"FAIL {disc}: {out_file} was not written")
			return 1
		try:
			lines = master_lines(out_file)
		except ValueError as e:
			print(f"FAIL {disc}: {e}")
			return 1

		results = check(lines, cases)
		for i, name, passed, detail in results:
			label = f"{cases[i][0]} {cases[i][1]} {cases[i][2]}" if i is not None else disc
			print(f"{'ok  ' if passed else 'FAIL'} {label}: {name}" + ("" if passed else f": {detail}"))

		failed = {(i, name) for (i, name, passed, _) in results if not passed}
		if args.control:
			# The control's blocks are shift bytes past a multiple of their alignment, so exactly the alignment
			# checks above shift fail.
			want = {(i, "aligned") for (i, name, _, _) in results if name == "aligned" and cases[i][1] > shift}
			if not want:
				print(f"FAIL: no case has an alignment above the control's shift, {shift}: the control proves nothing")
				return 1
			if failed != want:
				print(f"FAIL control: {len(failed)} checks failed, want the {len(want)} alignment checks above {shift}")
				return 1
			print(f"memalign: control: the {len(want)} alignment checks above {shift} failed and the other "
				f"{len(results) - len(want)} passed")
			return 0
		if failed:
			print(f"memalign: {len(failed)} of {len(results)} checks failed")
			return 1
		print(f"memalign: {len(results)} checks passed")
		return 0
	finally:
		if not keep:
			shutil.rmtree(base, ignore_errors=True)


if __name__ == "__main__":
	sys.exit(main())
