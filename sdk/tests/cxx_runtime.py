#!/usr/bin/env python3
"""
Name:         cxx_runtime.py
Description:  The C++ runtime test (#48, step 4) on the native emulator: runs the test disc and its control with
              --sci-out and compares what each CPU wrote with what main.cxx must write; and the same program
              linked with a script of its own that takes Janus's fragments, and that script without
              janus-exit.x, whose exit runs no atexit function (#206).
Version:      0.3.0
Created:      24-11-2026
Modified:     21-12-2026 (0.3.0: a disc's run stops on each CPU's last line, cheviman/saturn-chevoz#257),
              16-12-2026 (0.2.3: frames counted from power on with the console drive's boot, #832),
              09-12-2026 (0.2.2: the tree's Janus, buildtree.janus_args, #622)
Author:       Sebastian Toyos

Why it is built this way (issue #48, step 4): the expected text comes from the standard and GCC's manual as
main.cxx's comments say, never from the emulator. The control proves the checks of the constructors fail when
the constructors don't run: the -1 in .ctors.00000 stops crtend's walk before the default-priority constructors,
so the first three checks must fail and ~Global prints 0.
The first draft of this script was the local worker's, reviewed.

The discs are either built from sdk/tests/cxx_runtime (the reference build of the sdk gives the toolchain and the
settings, as stdio.py does) or taken from --discs. The emulator is the native one (chevoz_headless),
as --sci-out is its option; htmlsaturn has no such option and stays as it is.

    py sdk/tests/cxx_runtime.py [reference] [--discs DIR] [--emulator native|htmlsaturn|PATH]
        [--config INI] [--bios us|eur|jp|PATH] [--bios-dir DIR] [--keep <folder>]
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


# SDK discs reach the program near frame 855 with the US BIOS, so 1000 leaves little room; the output ends a few
# frames after.
FRAMES = 1380

# These must match main.cxx.
MASTER = (
	b"ok ctor priority\n"
	b"ok static object\n"
	b"ok constructor attribute\n"
	b"ok local static\n"
	b"ok new delete\n"
	b"ok sized array delete\n"
	b"ok aligned new\n"
	b"ok nothrow new\n"
	b"ok vector\n"
	b"ok string\n"
	b"main returns\n"
	b"~Global 42\n"
	b"destructor\n"
)

MASTER_CONTROL = (
	b"FAIL ctor priority: 1 of 3 ran, first 1\n"
	b"FAIL static object: value 0\n"
	b"FAIL constructor attribute\n"
	b"ok local static\n"
	b"ok new delete\n"
	b"ok sized array delete\n"
	b"ok aligned new\n"
	b"ok nothrow new\n"
	b"ok vector\n"
	b"ok string\n"
	b"main returns\n"
	b"~Global 0\n"
	b"destructor\n"
)

SLAVE = b"pure virtual: calling\nterminate\n"

# #206: cxx_runtime_noexit's script has Janus's fragments but janus-exit.x: exit runs no atexit function, so _fini,
# which __sys_init registers with one, never runs, and neither do ~Global and the destructor it would call.
MASTER_NOEXIT_TAIL = b"~Global 42\ndestructor\n"
assert MASTER.endswith(MASTER_NOEXIT_TAIL)
MASTER_NOEXIT = MASTER[:-len(MASTER_NOEXIT_TAIL)]

EXPECTED = {
	"cxx_runtime.cue": (MASTER, SLAVE),
	"cxx_runtime_control.cue": (MASTER_CONTROL, SLAVE),
	# A script of its own with Janus's fragments writes what janus.x's program writes (#206).
	"cxx_runtime_own.cue": (MASTER, SLAVE),
	"cxx_runtime_noexit.cue": (MASTER_NOEXIT, SLAVE),
}


def last_line(expected):
	"""The last line of a CPU's expected text, without its newline."""
	return expected.decode("ascii").rstrip("\n").split("\n")[-1]


def check_cpu(lines, disc, cpu, expected):
	"""The lines for a CPU in a disc: the bytes must match expected. True when it failed."""
	cpu_lines = [(f, c, b) for (f, c_cpu, c, b) in lines if c_cpu == cpu]
	if not cpu_lines:
		print(f"FAIL {disc} {cpu}: no {cpu} lines")
		return True

	got = bytes(b for (_, _, b) in cpu_lines)
	if got != expected:
		print(f"FAIL {disc} {cpu}")
		exp_lines = expected.decode("latin-1").split("\n")
		got_lines = got.decode("latin-1").split("\n")
		for n in range(max(len(exp_lines), len(got_lines))):
			e = exp_lines[n] if n < len(exp_lines) else None
			g = got_lines[n] if n < len(got_lines) else None
			if e != g:
				print(f"  line {n + 1}: expected {e!r}, got {g!r}")
		return True

	print(f"ok {disc} {cpu}")
	return False


def main():
	parser = argparse.ArgumentParser(description="The C++ runtime test (#48, step 4) on the native emulator.")
	parser.add_argument("reference", nargs="?", help="the reference build of the sdk (its CMakeCache.txt)")
	parser.add_argument("--discs", metavar="DIR", help="take the four discs EXPECTED names from DIR and build nothing")
	parser.add_argument("--keep", metavar="FOLDER", help="run in this folder and keep it")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()

	if not args.reference and not args.discs:
		parser.print_usage(sys.stderr)
		print("cxx_runtime.py: error: one of reference or --discs is required", file=sys.stderr)
		return 2

	keep = Path(args.keep).resolve() if args.keep else None
	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(f"cxx_runtime.py: {e}")
		return 2
	print(f"emulator: {run}")

	if run.kind != "native":
		print("cxx_runtime.py: --sci-out is the native emulator's (chevoz_headless, #149); htmlsaturn stays as it is", file=sys.stderr)
		return 2

	base = keep if keep else Path(tempfile.mkdtemp(prefix="janus-cxx_runtime-"))
	base.mkdir(parents=True, exist_ok=True)
	try:
		discs = {}
		if args.discs:
			dirs = Path(args.discs).resolve()
			for name in EXPECTED:
				p = dirs / name
				if not p.is_file():
					print(f"FAIL: {p} not found")
					return 1
				discs[name] = p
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
			project = Path(__file__).resolve().parent / "cxx_runtime"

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

			for name in EXPECTED:
				p = base / "build" / name
				if not p.is_file():
					print(f"FAIL: {p} was not built")
					return 1
				discs[name] = p

		failed = False
		for name, cue in discs.items():
			out_file = base / f"{Path(name).stem}-sci-out.txt"
			master_exp, slave_exp = EXPECTED[name]
			# The master and the slave race to their ends, so either's last line may come last: the run stops at the
			# end of the frame in which both have come (cheviman/saturn-chevoz#257), at frame 876 or 878 of FRAMES
			# (21-12-2026).
			cmd = [str(run.path), str(cue), str(FRAMES), run.bios, "--sci-out", str(out_file),
				*sci_project.until_args(run, last_line(master_exp), last_line(slave_exp))]
			r = subprocess.run(cmd, capture_output=True, text=True)
			if r.returncode != 0:
				print(f"FAIL: {name}: exit {r.returncode}\n{r.stderr[-2000:]}")
				failed = True
				continue
			if not out_file.is_file():
				print(f"FAIL: {name}: {out_file} was not written")
				failed = True
				continue

			try:
				lines = parse_sci_out(out_file)
			except ValueError as e:
				print(f"FAIL {name}: {e}")
				failed = True
				continue

			disc = Path(name).stem
			if check_cpu(lines, disc, "master", master_exp):
				failed = True
			if check_cpu(lines, disc, "slave", slave_exp):
				failed = True

		if failed:
			return 1
		print("cxx_runtime: the constructors, new and delete, <vector>, <string>, the destructors and terminate behave as the standard says, and the control's constructors don't run; a script of its own with Janus's fragments writes the same, and without janus-exit.x exit runs no atexit function (#206)")
		return 0
	finally:
		if not keep:
			shutil.rmtree(base, ignore_errors=True)


if __name__ == "__main__":
	sys.exit(main())
