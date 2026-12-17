#!/usr/bin/env python3
"""
Name:         smem_intback.py
Description:  Builds sdk/tests/smem and runs its disc on the native emulator with and without --smem and --smem-file
              (issue #151): the program reads the SMPC's SMEM through INTBACK, writes its own bytes with SETSMEM and
              reads them back, and this script checks the bytes it read against the ones the emulator was given.
Version:      0.1.3
Created:      22-11-2026
Modified:     16-12-2026 (0.1.3: frames counted from power on with the console drive's boot, #832),
              09-12-2026 (0.1.2: the tree's Janus, buildtree.janus_args, #622)
Author:       Sebastian Toyos

Why it is built this way (issue #151): one disc, run with different SMEM at power-on. The program leaves in VDP2 VRAM
the SMEM its first INTBACK read, the OREG31 echoes of its three commands, the SMEM a second INTBACK read after its
SETSMEM, and a done marker last; the emulator's --dump writes VDP2 VRAM, so the bytes the program read are checked
against the bytes the emulator was given (--smem, --smem-file, or nothing: 0, the control). The marker is checked
first: a record without it is a program that never got there, and nothing else in it is read. The --smem-file cases
run in order, so the second one reads at power-on what the first one's SETSMEM left in the file. The usage errors
must stop the emulator with exit 2: a run that silently started with a cold SMEM would pass for the bytes asked for.

The test runs as the frame checks run (framecheck.py): the emulator and the BIOS come from sdk/tests/emulator.ini, and
--emulator, --config, --bios and --bios-dir override it. htmlsaturn has neither option (it stays fixed as the
reference since 22-11-2026), so against it only the control runs.

    py sdk/tests/smem_intback.py <repository's build of the sdk> [--emulator native|htmlsaturn|PATH] [--config INI]
        [--bios us|eur|jp|PATH] [--bios-dir DIR] [--keep <folder>]

The sdk, the toolchain and the other settings come from the reference's CMakeCache.txt, so the project is built as the
reference was. The cmake to run is the one that configured the reference (its CMAKE_COMMAND): the first cmake on PATH
may be another one, such as an MSYS2 cmake that can't read Windows paths. CMAKE in the environment overrides it.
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


# 512 KB, the size of vdp2-vram.bin in the dump.
VDP2_VRAM_SIZE = 0x80000

# 16 bytes: the record the program writes in VDP2 VRAM (smem_test.h).
RECORD_SIZE = 16

# The program has run by then: Janus discs reach main() near frame 855 with the US BIOS, and its three commands
# take three frames more (each waits for VBLANK-OUT).
FRAMES = 1080

ECHO_INTBACK = 0x10   # OREG31 after INTBACK: its command code (ST-169-R1 Table 2.2)
ECHO_SETSMEM = 0x17   # OREG31 after SETSMEM (ST-169-R1 Table 2.2, p.44)
ZERO = bytes(4)       # SMEM after a cold reset, a console with no battery (ST-169-R1 p.44)


def read_cache(cache):
	"""The entries of a CMakeCache.txt as a dict, skipping comment lines."""
	entries = {}
	for line in cache.read_text(encoding="utf-8", errors="replace").splitlines():
		if line.startswith("#") or line.startswith("//"):
			continue
		if "=" not in line or ":" not in line.split("=", 1)[0]:
			continue
		name, value = line.split("=", 1)
		entries[name.split(":", 1)[0]] = value
	return entries


def read_header(header):
	"""The record's offset, its done marker and the bytes the program writes with SETSMEM, from smem_test.h: the one
	source the program and this script share. Raises ValueError naming what is missing."""
	text = header.read_text(encoding="utf-8", errors="replace")

	def define(name):
		match = re.search(r"#define\s+%s\s+(0x[0-9A-Fa-f]+)" % name, text)
		if not match:
			raise ValueError(f"{name} not in {header}")
		return int(match.group(1), 16)

	return (define("SMEM_TEST_RECORD_OFFSET"), define("SMEM_TEST_DONE"),
		bytes(define(f"SMEM_TEST_SET{i}") for i in range(4)))


def run_case(run, cue, base, name, extra_args, offset):
	"""Runs the disc once: (code, stdout lines, stderr, the record, or None when the dump has no VDP2 VRAM)."""
	out = base / f"run-{name}"
	out.mkdir(parents=True, exist_ok=True)
	code, lines, stderr = framecheck.run_emulator(run, cue, FRAMES, out / "frame.png", None, out / "dump",
		extra_args=extra_args)
	dump_path = out / "dump" / "vdp2-vram.bin"
	if not dump_path.is_file():
		return code, lines, stderr, None
	dump = dump_path.read_bytes()
	if len(dump) != VDP2_VRAM_SIZE:
		return code, lines, stderr, None
	return code, lines, stderr, dump[offset:offset + RECORD_SIZE]


def check_record(name, record, expect_before, set_bytes, done_marker):
	"""The record against what the run was given: (the FAIL lines, the line that shows what was read or None)."""
	before, echo_first, echo_set = record[0:4], record[4], record[5]
	after, echo_second = record[6:10], record[10]
	done = int.from_bytes(record[12:16], "big")
	if done != done_marker:
		return [f"FAIL: {name}: the program never wrote its record (marker 0x{done:08X})"], None
	fails = []
	for what, got, want in (("the first INTBACK", echo_first, ECHO_INTBACK), ("SETSMEM", echo_set, ECHO_SETSMEM),
			("the second INTBACK", echo_second, ECHO_INTBACK)):
		if got != want:
			fails.append(f"FAIL: {name}: OREG31 after {what} is 0x{got:02X}, not 0x{want:02X}")
	if before != expect_before:
		fails.append(f"FAIL: {name}: INTBACK read SMEM {before.hex()}, not {expect_before.hex()}")
	if after != set_bytes:
		fails.append(f"FAIL: {name}: after SETSMEM INTBACK read {after.hex()}, not {set_bytes.hex()}")
	return fails, f"{name}: before={before.hex()} after={after.hex()}"


def main():
	parser = argparse.ArgumentParser(description="The SMEM test (issue #151): INTBACK reads what the emulator was given.")
	parser.add_argument("build", help="the repository's build of the sdk (its CMakeCache.txt)")
	parser.add_argument("--keep", metavar="FOLDER", help="build and run in this folder and keep it")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()
	keep = Path(args.keep).resolve() if args.keep else None
	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(f"smem_intback: {e}")
		return 2
	print(f"emulator: {run}")

	cache = Path(args.build).resolve() / "CMakeCache.txt"
	if not cache.is_file():
		print(f"not found: {cache}")
		return 1
	entries = read_cache(cache)

	# The sdk folder comes from the build's own cache, never from this file's location.
	for name in ("CMAKE_HOME_DIRECTORY", "CMAKE_TOOLCHAIN_FILE", "CMAKE_GENERATOR"):
		if not entries.get(name):
			print(f"FAIL: {name} not in CMakeCache.txt")
			return 1
	sdk = Path(entries["CMAKE_HOME_DIRECTORY"])
	project = sdk / "tests" / "smem"
	header = project / "smem_test.h"
	if not header.is_file():
		print(f"not found: {header}")
		return 1
	try:
		offset, done_marker, set_bytes = read_header(header)
	except ValueError as e:
		print(f"FAIL: {e}")
		return 1

	cmake = os.environ.get("CMAKE") or entries.get("CMAKE_COMMAND") or "cmake"

	base = keep if keep else Path(tempfile.mkdtemp(prefix="janus-smem-"))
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

		cue = base / "build" / "smem_intback.cue"
		if not cue.is_file():
			print(f"FAIL: {cue} was not built")
			return 1

		native = run.kind == "native"
		if not native:
			print(f"{run.kind}: --smem and --smem-file are the native emulator's (#151); only the control runs")

		# Each case: its name, the options, the SMEM the first INTBACK must read, and the --smem-file before the run
		# (None: removed; KEEP: as the case before left it; bytes: written first).
		KEEP = "keep"
		smem_file = base / "smem.bin"
		cases = [("control", [], ZERO, None)]
		if native:
			cases += [
				("smem", ["--smem", "1234abcd"], bytes.fromhex("1234abcd"), None),
				("file-new", ["--smem-file", smem_file], ZERO, None),
				("file-kept", ["--smem-file", smem_file], set_bytes, KEEP),
				# --smem wins over the file at power-on, and the file still gets what SETSMEM wrote.
				("file-and-smem", ["--smem-file", smem_file, "--smem", "a5a5a5a5"], bytes.fromhex("a5a5a5a5"),
					bytes.fromhex("01020304")),
			]

		failed = False
		for name, extra, expect_before, file_before in cases:
			uses_file = smem_file in extra
			if uses_file and file_before is None and smem_file.exists():
				smem_file.unlink()
			elif uses_file and isinstance(file_before, bytes):
				smem_file.write_bytes(file_before)
			code, lines, stderr, record = run_case(run, cue, base, name, extra, offset)
			if code not in (0, 1):
				print(f"FAIL: {name}: {run.kind} on {cue.name}, {FRAMES} frames (exit {code})\n" + "\n".join(lines)
					+ f"\n{stderr[-2000:]}")
				failed = True
				continue
			if record is None:
				print(f"FAIL: {name}: no vdp2-vram.bin of {VDP2_VRAM_SIZE} bytes in the dump")
				failed = True
				continue
			fails, shown = check_record(name, record, expect_before, set_bytes, done_marker)
			if uses_file and shown:
				kept = smem_file.read_bytes() if smem_file.is_file() else None
				if kept != set_bytes:
					fails.append(f"FAIL: {name}: {smem_file.name} holds {kept.hex() if kept is not None else 'nothing'}, "
						f"not the {set_bytes.hex()} SETSMEM wrote")
				else:
					shown += f" file={kept.hex()}"
			for line in fails:
				print(line)
			if shown:
				print(shown)
			failed = failed or bool(fails)

		# Usage errors stop the emulator before the first frame with exit 2.
		if native:
			bad_file = base / "smem-3.bin"
			bad_file.write_bytes(b"\x01\x02\x03")
			out = base / "run-usage"
			out.mkdir(parents=True, exist_ok=True)
			for extra in (["--smem", "12345"], ["--smem", "zz000000"], ["--smem-file", bad_file], ["--smem"]):
				code, _, _ = framecheck.run_emulator(run, cue, FRAMES, out / "frame.png", None, out / "dump",
					extra_args=extra)
				shown = " ".join(str(a) for a in extra)
				if code != 2:
					print(f"FAIL: {shown}: exit {code}, not 2")
					failed = True
				else:
					print(f"usage: {shown}: exit 2")

		if failed:
			return 1
		if native:
			print("smem_intback: INTBACK reads the SMEM the emulator was given, 0 without it, and --smem-file keeps "
				"what SETSMEM wrote")
		else:
			print("smem_intback: INTBACK reads 0 without --smem")
		return 0
	finally:
		if not keep:
			shutil.rmtree(base, ignore_errors=True)


if __name__ == "__main__":
	sys.exit(main())
