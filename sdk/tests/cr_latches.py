#!/usr/bin/env python3
"""
Name:         cr_latches.py
Description:  Builds sdk/tests/cr_latches and runs its disc on the emulator (#234): the CD block's CR1-CR4 latches and
              address decode, as the disc asks them of the console's own CD block through SAROO's switch. Prints
              each row's values and what they say; it judges nothing.
Version:      0.1.2
Created:      29-11-2026
Modified:     16-12-2026 (0.1.2: frames counted from power on with the console drive's boot, #832),
              09-12-2026 (0.1.1: the tree's Janus, buildtree.janus_args, #622)
Author:       Sebastian Toyos

Why it judges nothing (#234): the reference is the console's CD block, and what it answers is what the disc is for.
Until the console has answered, a check here would be written against what the emulator does, and would fossilize it
(CLAUDE.md, measurement method). The run exits 0 when the disc wrote its whole record, and prints the rows:
  1  CR1 after the host wrote 0x1234 to it: "2 sets" when it reads the response from before, "1 set" when 0x1234.
  2  #232's race (Get Hardware Info's CR1-CR3, a periodic report, CR4): "answer", or "reject" when the report became
     the command.
  3  the decode: each access against the register its A5-A2 name ("=" the same, "0" zero, "?" other), and for the
     two misaligned writes whether the block took a command ("cmd": CMOK came back), with CR1-CR4, HIRQ and the
     address errors after each.
The emulator's answers per row, and the console's once Sebas has photographed them, are in #234, docs/decisions.md and
emu/tests/cd/cr_latches.cpp. The disc's control is the emulator before 1fd8da5 (one set of latches): --emulator with
that build, where rows 1 and 2 must come out the other way.

The test runs as the frame checks run (framecheck.py): the emulator and the BIOS come from sdk/tests/emulator.ini,
and --emulator, --config, --bios and --bios-dir override it.

    py sdk/tests/cr_latches.py <repository's build of the sdk> [--emulator native|htmlsaturn|PATH] [--config INI]
        [--bios us|eur|jp|PATH] [--bios-dir DIR] [--keep <folder>]

With --keep the disc stays in <folder>/build (cr_latches.cue), to copy to the console's SAROO. The sdk, the toolchain
and the other settings come from the reference's CMakeCache.txt, so the project is built as the reference was. The
cmake to run is the one that configured the reference (its CMAKE_COMMAND); CMAKE in the environment overrides it.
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
from frt_perf import read_cache
from sh2_cache import read_header


# 512 KB, the size of vdp2-vram.bin in the dump.
VDP2_VRAM_SIZE = 0x80000

# SDK discs start their program near frame 855, after the BIOS; the rows' waits are at most a few seconds on the native
# (cr_latches_test.h: CR_HIRQ_WAIT_FIELDS and CR_WRITE_WAIT_FIELDS), so 1680 leaves room for every wait to run out.
FRAMES = 1680

# The accesses of row 3, in cr_latches_test.h's order: (define, text, the register its A5-A2 name, kind).
ACCESSES = [
	("CR_ACC_W1A", "word read 0x2589001A", "CR1", "read"),
	("CR_ACC_W1E", "word read 0x2589001E", "CR2", "read"),
	("CR_ACC_W26", "word read 0x25890026", "CR4", "read"),
	("CR_ACC_L18", "longword read 0x25890018", "CR1", "long"),
	("CR_ACC_L27", "longword write 0x25890027", "CR4", "write"),
	("CR_ACC_W25", "word write 0x25890025", "CR4", "write"),
]

WORD_MASK = 0xFFFF
HALF_SHIFT = 16


def fields_text(h, value):
	"""A record's wait as text: its fields, 'timeout' or 'not run'."""
	if value == h["CR_TIMEOUT"]:
		return "timeout"
	if value == h["CR_NOT_WAITED"]:
		return "not run"
	return f"{value} fields"


def mark(value, ref):
	"""A 16-bit read against the register its A5-A2 name: '=' the same, '0' zero, '?' neither."""
	if value == ref:
		return "="
	return "0" if value == 0 else "?"


def row1_verdict(h, record):
	"""Row 1: '1 set' when CR1 read back the host's write, '2 sets' when it read the response from before."""
	after = record[h["CR_W_R1_AFTER"]]
	if after == h["CR_HOST_PATTERN"]:
		return "1 set"
	return "2 sets" if after == record[h["CR_W_R1_BEFORE"]] else "?"


def row2_verdict(h, record):
	"""Row 2: 'reject', 'report' (a periodic report in CR1) or 'answer'."""
	status = (record[h["CR_W_R2_CR"]] >> h["CR_STATUS_SHIFT"]) & h["CR_STATUS_REJECT"]
	if status == h["CR_STATUS_REJECT"]:
		return "reject"
	return "report" if status & h["CR_STATUS_PERIODIC"] else "answer"


def print_rows(h, record):
	"""The record as the disc's screen shows it, one row per line."""
	def crs(base):
		return " ".join(f"{record[base + n]:04X}" for n in range(4))

	if record[h["CR_W_PATH"]] == h["CR_PATH_SAROO"]:
		print(f"path: SAROO (ID {record[h['CR_W_SAROO_ID']]:04X}), SS_CTRL {record[h['CR_W_CTRL_BEFORE']]:04X} -> "
			f"{record[h['CR_W_CTRL_AFTER']]:04X}, CDON, drive status in "
			f"{fields_text(h, record[h['CR_W_ON_FIELDS']])}, CR1 {record[h['CR_W_ON_CR1']]:04X}")
	else:
		print(f"path: no SAROO (ID {record[h['CR_W_SAROO_ID']]:04X}), the CD block as it was")

	print(f"row 1: CR1-CR4 before {crs(h['CR_W_R1_BEFORE'])}; wrote {h['CR_HOST_PATTERN']:04X} to CR1, read "
		f"{record[h['CR_W_R1_AFTER']]:04X}: {row1_verdict(h, record)}")
	print(f"row 2: ready {fields_text(h, record[h['CR_W_R2_READY']])}, SCDQ "
		f"{fields_text(h, record[h['CR_W_R2_SCDQ']])}, CMOK {fields_text(h, record[h['CR_W_R2_CMOK']])}; "
		f"CR1-CR4 {crs(h['CR_W_R2_CR'])}: {row2_verdict(h, record)}")
	print(f"row 3: fresh Get Hardware Info, CMOK {fields_text(h, record[h['CR_W_R3_FRESH']])}")
	for define, text, ref_name, kind in ACCESSES:
		base = h["CR_W_ACC"] + h["CR_ACCESS_WORDS"] * h[define]
		value = record[base + h["CR_A_VALUE"]]
		ref = record[base + h["CR_A_REF"]]
		after = (f"CR1-CR4 {crs(base + h['CR_A_CR'])} HIRQ {record[base + h['CR_A_HIRQ']]:04X} "
			f"address errors {record[base + h['CR_A_ERRORS']]}")
		if kind == "write":
			took = "cmd" if record[base + h["CR_A_HIRQ"]] & h["CR_HIRQ_CMOK"] else "none"
			print(f"  {text} {value:08X}: CMOK {fields_text(h, ref)} ({took}); {after}")
		elif kind == "long":
			print(f"  {text} {value:08X}: {ref_name} {ref:04X} "
				f"({mark(value >> HALF_SHIFT, ref)}{mark(value & WORD_MASK, ref)}), "
				f"{record[base + h['CR_A_TRIES']]} tries; {after}")
		else:
			print(f"  {text} {value:04X}: {ref_name} {ref:04X} ({mark(value, ref)}), "
				f"{record[base + h['CR_A_TRIES']]} tries; {after}")


def main():
	parser = argparse.ArgumentParser(description="The CD block's CR1-CR4 latches and decode (#234): the disc's rows.")
	parser.add_argument("build", help="the repository's build of the sdk (its CMakeCache.txt)")
	parser.add_argument("--keep", metavar="FOLDER", help="build and run in this folder and keep it")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()
	keep = Path(args.keep).resolve() if args.keep else None
	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(f"cr_latches: {e}")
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
	project = sdk / "tests" / "cr_latches"
	header = project / "cr_latches_test.h"
	if not header.is_file():
		print(f"not found: {header}")
		return 1
	try:
		h = read_header(header, prefix="CR_")
	except ValueError as e:
		print(f"FAIL: {e}")
		return 1

	cmake = os.environ.get("CMAKE") or entries.get("CMAKE_COMMAND") or "cmake"

	base = keep if keep else Path(tempfile.mkdtemp(prefix="janus-crl-"))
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

		cue = base / "build" / "cr_latches.cue"
		if not cue.is_file():
			print(f"FAIL: {cue} was not built")
			return 1

		out = base / "run-cr_latches"
		out.mkdir(parents=True, exist_ok=True)
		code, lines, stderr = framecheck.run_emulator(run, cue, FRAMES, out / "frame.png", None, out / "dump")
		if code not in (0, 1):
			print(f"FAIL: {run.kind} on {cue.name}, {FRAMES} frames (exit {code})\n" + "\n".join(lines)
				+ f"\n{stderr[-2000:]}")
			return 1
		dump_path = out / "dump" / "vdp2-vram.bin"
		dump = dump_path.read_bytes() if dump_path.is_file() else b""
		if len(dump) != VDP2_VRAM_SIZE:
			print(f"FAIL: no vdp2-vram.bin of {VDP2_VRAM_SIZE} bytes in the dump")
			return 1
		offset = h["CR_RECORD_OFFSET"]
		words = h["CR_RECORD_WORDS"]
		raw = dump[offset:offset + words * 4]
		record = [int.from_bytes(raw[i * 4:(i + 1) * 4], "big") for i in range(words)]
		if record[h["CR_W_DONE"]] != h["CR_DONE"]:
			print(f"FAIL: done: got 0x{record[h['CR_W_DONE']]:08X}, expected 0x{h['CR_DONE']:08X}")
			return 1

		print_rows(h, record)
		print("COMPLETE (the disc judges nothing: the console's answers are #234's)")
		return 0
	finally:
		if not keep:
			shutil.rmtree(base, ignore_errors=True)


if __name__ == "__main__":
	sys.exit(main())
