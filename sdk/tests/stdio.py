#!/usr/bin/env python3
"""
Name:         stdio.py
Description:  The stdout test (#48, step 3) on the native emulator: runs the discs (the test, the control and the
              one with INTEGER_PRINTF, #1031) with --sci-out and checks the characters the SCI sent: the master writes known texts with printf,
              fprintf to stderr and puts, the slave one with printf, all at 9600 bit/s. The control sends nothing.
Version:      0.4.0
Created:      24-11-2026
Modified:     28-12-2026 (0.4.0: the disc whose SCI doesn't free TDR, #1117),
              27-12-2026 (0.3.1: a character at 320 dots' divisor, #1079),
              24-12-2026 (0.3.0: the disc with INTEGER_PRINTF, and its size, #1031),
              16-12-2026 (0.2.1: frames counted from power on with the console drive's boot, #832),
              09-12-2026 (0.2.0: the runs stop on the program's last line, --sci-until, #621; the tree's Janus, #622)
Author:       Sebastian Toyos

Why it is built this way (issue #48, step 3): libjanus's stdout and stderr go out through the SCI of the CPU
that writes them. The emulator's --sci-out file is the only record of what left TxD: one line per character,
with the frame, the CPU, the cycle and the byte. The expected bytes come from main.c and the timing from the
SH7604 manual's formulas, never from the emulator: sci_out.py checked the emulator's SCI against them (#149),
so a pass here says the streams wrote what main.c printed, through each CPU's SCI, at the rate libjanus set.
The control disc runs the same program with TE cleared: TDRE stays at 1 (SH7604 manual, 13.2.6, TE) and
nothing may leave TxD, so its file must be empty.
stdio_out_stopped (stopped.c) keeps TDR taken for 0.7 s (#1117): what is printed meanwhile must be lost but for the two
characters the SCI had, and the line after it go out whole, with what the program measured of its own waits.
The first draft of this script was the local worker's, reviewed.

The discs are either built from sdk/tests/stdio (the reference build of the sdk gives the toolchain and the
settings, as sci_out.py does) or taken from --discs. The emulator is the native one (chevoz_headless),
as --sci-out is its option; htmlsaturn has no such option and stays as it is.

    py sdk/tests/stdio.py [reference] [--discs DIR] [--emulator native|htmlsaturn|PATH]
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
from sci_out import BITS_8N1, cycles_per_char, parse_sci_out, read_cache


# The program starts near frame 855 with the US BIOS, its last character at frame 671 with the ODE
# (measured 24-11-2026).
FRAMES = 1180

# These must match main.c and cpu_sci.c.
MASTER_TEXT = b"stdout -42 janus -12.375000\n" b"3.14     7|ab   |z\n" b"stderr 4000000000 beef\n" b"puts\n"
SLAVE_TEXT = b"slave 2 0.500000\n"
# The master's last line, "puts": the runs stop at the end of the frame it went out in, FRAMES only the cap (#621).
# The slave has sent its line long before: main.c notifies it first, and its 17 characters are done while the master
# still sends its 75 (the comparison with the fixed frames, #621's, checks it).
LAST_LINE = MASTER_TEXT.rstrip(b"\n").rsplit(b"\n", 1)[-1].decode()
# With INTEGER_PRINTF (#1031) picolibc prints a number with a point as this text, and all the rest is the same.
FLOAT_TEXT = b"*float*"
MASTER_INTEGER = MASTER_TEXT.replace(b"-12.375000", FLOAT_TEXT).replace(b"3.14", FLOAT_TEXT)
SLAVE_INTEGER = SLAVE_TEXT.replace(b"0.500000", FLOAT_TEXT)
# What the program is smaller by, at the least: the printf with floating point, its digits' engine and their tables.
INTEGER_SAVES_MIN = 4096
# stopped.c's: the two characters the SCI had, and the line after it sends again.
STOPPED_TEXT = b"abone wait 1, the rest none 1\n"
STOPPED_FRAMES = 1500
DISCS = ("stdio_out.cue", "stdio_out_control.cue", "stdio_out_integer.cue", "stdio_out_stopped.cue")
RATE_9600 = (0, 21)	# at 320 dots, the discs' width (cpu_sci.c, #1079)
CHAR_CYCLES = cycles_per_char(*RATE_9600, BITS_8N1)

assert CHAR_CYCLES == 28160


def check_cpu(lines, cpu, expected):
	"""The lines for a CPU: bytes, timing, and the rate. True when one failed."""
	cpu_lines = [(f, c, b) for (f, c_cpu, c, b) in lines if c_cpu == cpu]
	if not cpu_lines:
		print(f"FAIL {cpu}: no {cpu} lines")
		return True

	# 1. bytes
	got = bytes(b for (_, _, b) in cpu_lines)
	if got != expected:
		print(f"FAIL {cpu}: bytes: expected {expected!r}, got {got!r}")
		return True
	print(f"ok {cpu}: bytes")

	# 2. frames never decrease, cycles strictly increase
	for i in range(1, len(cpu_lines)):
		if cpu_lines[i][0] < cpu_lines[i - 1][0]:
			print(f"FAIL {cpu}: frame decreased at index {i}: {cpu_lines[i - 1][0]} to {cpu_lines[i][0]}")
			return True
		if cpu_lines[i][1] <= cpu_lines[i - 1][1]:
			print(f"FAIL {cpu}: cycle not increasing at index {i}: {cpu_lines[i - 1][1]} to {cpu_lines[i][1]}")
			return True
	print(f"ok {cpu}: frames and cycles")

	# 3. timing
	cycles = [c for (_, c, _) in cpu_lines]
	if len(cycles) > 1:
		gaps = [cycles[i] - cycles[i - 1] for i in range(1, len(cycles))]
		# The SCI can't send faster than its rate, so every gap must be >= CHAR_CYCLES.
		for i, gap in enumerate(gaps, 1):
			if gap < CHAR_CYCLES:
				print(f"FAIL {cpu}: char {i}: gap {gap} < {CHAR_CYCLES} (cycles {cycles[i - 1]} to {cycles[i]})")
				return True
		# Characters written back to back leave exactly one character time between them: TDR takes the next
		# while the shift register sends this one (SH7604 manual, 13.3.2, figure 13.5).
		m = min(gaps)
		if m != CHAR_CYCLES:
			print(f"FAIL {cpu}: smallest gap {m}, expected {CHAR_CYCLES} (9600 bit/s)")
			return True
	print(f"ok {cpu}: timing")

	return False


def main():
	parser = argparse.ArgumentParser(description="The stdout test (#48, step 3) on the native emulator.")
	parser.add_argument("reference", nargs="?", help="the reference build of the sdk (its CMakeCache.txt)")
	parser.add_argument("--discs", metavar="DIR", help="take the four discs (stdio_out.cue and the rest) and their .bin from DIR and build nothing")
	parser.add_argument("--keep", metavar="FOLDER", help="run in this folder and keep it")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()

	if not args.reference and not args.discs:
		parser.print_usage(sys.stderr)
		print("stdio.py: error: one of reference or --discs is required", file=sys.stderr)
		return 2

	keep = Path(args.keep).resolve() if args.keep else None
	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(f"stdio.py: {e}")
		return 2
	print(f"emulator: {run}")

	if run.kind != "native":
		print("stdio.py: --sci-out is the native emulator's (chevoz_headless, #149); htmlsaturn stays as it is", file=sys.stderr)
		return 2

	base = keep if keep else Path(tempfile.mkdtemp(prefix="janus-stdio-"))
	base.mkdir(parents=True, exist_ok=True)
	try:
		discs = {}
		if args.discs:
			dirs = Path(args.discs).resolve()
			for name in DISCS:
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
			project = Path(__file__).resolve().parent / "stdio"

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

			for name in DISCS:
				p = base / "build" / name
				if not p.is_file():
					print(f"FAIL: {p} was not built")
					return 1
				discs[name] = p

		failed = False
		for name, cue in discs.items():
			out_file = base / f"{Path(name).stem}-sci-out.txt"
			stopped = name == "stdio_out_stopped.cue"
			cmd = [str(run.path), str(cue), str(STOPPED_FRAMES if stopped else FRAMES), run.bios, "--sci-out", str(out_file),
				*sci_project.until_args(run, STOPPED_TEXT.rstrip(b"\n")[2:].decode() if stopped else LAST_LINE)]
			r = subprocess.run(cmd, capture_output=True, text=True)
			if r.returncode != 0:
				print(f"FAIL: {name}: exit {r.returncode}\n{r.stderr[-2000:]}")
				failed = True
				continue
			if not out_file.is_file():
				print(f"FAIL: {name}: {out_file} was not written")
				failed = True
				continue

			if name == "stdio_out_control.cue":
				lines = out_file.read_text(encoding="utf-8", errors="replace").splitlines()
				lines = [l for l in lines if l]
				if lines:
					print(f"FAIL control: expected no lines, got {len(lines)}")
					failed = True
				else:
					print("ok control: nothing sent with TE off")
			else:
				try:
					lines = parse_sci_out(out_file)
				except ValueError as e:
					print(f"FAIL {name}: {e}")
					failed = True
					continue
				if stopped:
					got = bytes(b for (_, cpu, _, b) in lines if cpu == "master")
					if got != STOPPED_TEXT:
						print(f"FAIL stopped: expected {STOPPED_TEXT!r}, got {got!r}")
						failed = True
					else:
						print("ok stopped: one wait, the rest lost, and the next line whole")
					continue
				integer = name == "stdio_out_integer.cue"
				if check_cpu(lines, "master", MASTER_INTEGER if integer else MASTER_TEXT):
					failed = True
				if check_cpu(lines, "slave", SLAVE_INTEGER if integer else SLAVE_TEXT):
					failed = True

		sizes = [discs[name].with_suffix(".bin").stat().st_size for name in ("stdio_out.cue", "stdio_out_integer.cue")]
		saved = sizes[0] - sizes[1]
		if saved < INTEGER_SAVES_MIN:
			print(f"FAIL INTEGER_PRINTF: {sizes[0]} bytes without it and {sizes[1]} with it, "
				f"{INTEGER_SAVES_MIN} less expected at the least")
			failed = True
		else:
			print(f"ok INTEGER_PRINTF: {sizes[1]} bytes, {saved} less than without it")

		if failed:
			return 1
		print("stdio: stdout and stderr go out through each CPU's SCI at 9600 bit/s, and nothing without TE")
		return 0
	finally:
		if not keep:
			shutil.rmtree(base, ignore_errors=True)


if __name__ == "__main__":
	sys.exit(main())
