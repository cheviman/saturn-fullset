#!/usr/bin/env python3
"""
Name:         file.py
Description:  The disc's files test (#195) on the native emulator: runs the two discs (the test and the control)
              with --sci-out and checks the lines the program prints: 22 checks of fopen, fread, fseek, ftell,
              the errors for missing files, folders, writes, too many files and a full heap, and the heap's use,
              plus a summary. And, with nm, that a program that only names fopen() carries no sector buffer (#1220).
Version:      0.3.0
Created:      26-11-2026
Modified:     30-12-2026 (0.3.0: eight files read at once, the heap's checks and file_named, #1220),
              16-12-2026 (0.2.1: frames counted from power on with the console drive's boot, #832),
              09-12-2026 (0.2.0: the runs stop on the program's last line, --sci-until, #621; the tree's Janus, #622)
Author:       Sebastian Toyos

Why it is built this way (issue #195): the judge is main.c's own checks, the long file's reference is the
program's linked copy, the control proves a wrong byte on the disc is seen and that only the check that reads
it fails.
The first draft of this script was the local worker's, reviewed.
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


# The program printed its first 20 lines a few hundred frames after the BIOS hands over near frame 855, and 1980
# left room, measured 26-11-2026 with the ODE. #1220's checks open and read 40 times more: the cap, which a run
# that prints its last line never reaches (#621), is double that.
FRAMES = 3960

CHECKS = ["hello", "long size", "long bytes", "across a sector", "past the end", "an 8.3 name", "a leading slash",
	"case", "missing file", "missing folder", "a file as a folder", "a folder", "write", "read and write", "append",
	"files at once", "one too many", "eight read right", "after a close", "two at once", "memory back", "no memory"]

# The table of open files (libc/sys/file.c) in a program that names fopen(): its eight slots with no sector. With the
# buffers in it, as before #1220, it was 8 sectors and more, 16 KB.
FILES_TABLE_MAX = 512


def expected_lines(control):
	"""The 23 lines the program must print, as a list of bytes."""
	lines = []
	for i, name in enumerate(CHECKS, 1):
		if control and i == 3:
			lines.append(b"FAIL 3 long bytes: fread gave 5000 bytes; the first that differs from the build's is at 3000\n")
		else:
			lines.append(f"ok {i} {name}\n".encode())
	passed = len(CHECKS) - 1 if control else len(CHECKS)
	lines.append(f"file: {passed} of {len(CHECKS)}\n".encode())
	return lines


def check_disc(name, lines, control):
	"""Check one disc's lines against the expected. True when it failed."""
	want = expected_lines(control)
	got = lines
	if len(got) != len(want):
		print(f"FAIL {name}: expected {len(want)} lines, got {len(got)}")
		return True

	for i, (g, w) in enumerate(zip(got, want), 1):
		if g != w:
			print(f"FAIL {name}: line {i}: got {g!r}, want {w!r}")
			return True

	print(f"PASS {name}")
	return False


def check_named(nm, elf):
	"""Read with nm what the program that only names fopen() keeps for its files. True when it failed."""
	r = subprocess.run([str(nm), "-S", str(elf)], capture_output=True, text=True)
	if r.returncode:
		print(f"FAIL file_named: {nm}: {r.stderr[-2048:]}")
		return True

	# "address size type name"; the SH's symbols carry a leading underscore, and LTO may add a suffix.
	sizes = [int(size, 16) for size in re.findall(r"^[0-9a-f]+ ([0-9a-f]+) [bB] _+files(?:\.\S+)?$", r.stdout, re.M)]
	if len(sizes) != 1:
		print(f"FAIL file_named: {len(sizes)} symbols of the table of open files in {elf}, want 1")
		return True
	if sizes[0] > FILES_TABLE_MAX:
		print(f"FAIL file_named: the table of open files is {sizes[0]} bytes of .bss, want at most {FILES_TABLE_MAX}")
		return True

	print(f"PASS file_named: the table of open files is {sizes[0]} bytes of .bss")
	return False


def main():
	parser = argparse.ArgumentParser(description="The disc's files test (#195) on the native emulator.")
	parser.add_argument("reference", nargs="?", help="the reference build of the sdk (its CMakeCache.txt)")
	parser.add_argument("--discs", metavar="DIR", help="take file_read.cue and file_read_control.cue from DIR and build nothing")
	parser.add_argument("--nm", help="the toolchain's nm, for file_named.elf; the reference build's without this")
	parser.add_argument("--keep", metavar="FOLDER", help="run in this folder and keep it")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()

	if not args.reference and not args.discs:
		parser.print_usage(sys.stderr)
		print("file.py: error: one of reference or --discs is required", file=sys.stderr)
		return 2

	keep = Path(args.keep).resolve() if args.keep else None
	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(f"file.py: {e}")
		return 2
	print(f"emulator: {run}")

	if run.kind != "native":
		print("file.py: --sci-out is the native emulator's (chevoz_headless, #149); htmlsaturn stays as it is", file=sys.stderr)
		return 2

	base = keep if keep else Path(tempfile.mkdtemp(prefix="janus-file-"))
	base.mkdir(parents=True, exist_ok=True)
	try:
		discs = {}
		nm = args.nm
		if args.discs:
			dirs = Path(args.discs).resolve()
			for name in ("file_read.cue", "file_read_control.cue"):
				p = dirs / name
				if not p.is_file():
					print(f"FAIL: {p} not found")
					return 1
				discs[name] = p
			built = dirs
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
			project = Path(__file__).resolve().parent / "file"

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

			for name in ("file_read.cue", "file_read_control.cue"):
				p = base / "build" / name
				if not p.is_file():
					print(f"FAIL: {p} was not built")
					return 1
				discs[name] = p
			built = base / "build"
			nm = nm or entries.get("CMAKE_NM")

		failed = False
		if not nm or not (built / "file_named.elf").is_file():
			print(f"FAIL file_named: no nm (--nm) or no {built / 'file_named.elf'}")
			failed = True
		elif check_named(nm, built / "file_named.elf"):
			failed = True

		for name, cue in discs.items():
			control = name == "file_read_control.cue"
			out_file = base / f"{Path(name).stem}-sci-out.txt"
			# The run stops at the end of the frame of the disc's last expected line, the count of its checks, FRAMES
			# only the cap (#621): main loops after it. A disc that ends otherwise runs to the cap and fails as before.
			last = expected_lines(control)[-1].rstrip(b"\n").decode()
			cmd = [str(run.path), str(cue), str(FRAMES), run.bios, "--sci-out", str(out_file),
				*sci_project.until_args(run, last)]
			r = subprocess.run(cmd, capture_output=True, text=True)
			if r.returncode != 0:
				print(f"FAIL {name}: exit {r.returncode}\n{r.stderr[-4096:]}")
				failed = True
				continue
			if not out_file.is_file():
				print(f"FAIL {name}: {out_file} was not written")
				failed = True
				continue

			try:
				lines = parse_sci_out(out_file)
			except ValueError as e:
				print(f"FAIL {name}: {e}")
				failed = True
				continue

			# The master's text is the bytes of the --sci-out lines whose CPU is master, in order.
			master_lines = [(f, c, b) for (f, c_cpu, c, b) in lines if c_cpu == "master"]
			text = bytes(b for (_, _, b) in master_lines)
			# Split into lines, keeping the newlines.
			text_lines = text.split(b"\n")
			if text_lines and text_lines[-1] == b"":
				text_lines = [l + b"\n" for l in text_lines[:-1]]
			else:
				text_lines = [l + b"\n" for l in text_lines]

			if check_disc(name, text_lines, control):
				failed = True

		if failed:
			return 1
		print("file: the disc's files read back as the build's, and the control's wrong byte is seen")
		return 0
	finally:
		if not keep:
			shutil.rmtree(base, ignore_errors=True)


if __name__ == "__main__":
	sys.exit(main())
