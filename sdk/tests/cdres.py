#!/usr/bin/env python3
"""
Name:         cdres.py
Description:  Builds sdk/tests/cdres and runs its disc on the emulator (#420): the SMPC's INTBACK status as the program
              first reads it, then after CDOFF and after CDON. Prints OREG0, OREG8-11, OREG31 and CDRES (OREG11 b6) of
              each read.
Version:      0.1.2
Created:      04-12-2026
Modified:     16-12-2026 (0.1.2: frames counted from power on with the console drive's boot, #832),
              09-12-2026 (0.1.1: the tree's Janus, buildtree.janus_args, #622)
Author:       Sebastian Toyos

The first read is #420's question (what CDRES the console gives a program at power on) and is only printed: the
reference is the console's answer, written in #420 and checked by emu/tests/smpc/commands.cpp. The CDOFF and CDON
reads are the control, where the manual gives the answer (ST-169-R1 p.27-28, p.40): CDRES 0 after CDOFF and 1 after
CDON, each command echoed in OREG31; the run fails when they don't.

The test runs as the frame checks run (framecheck.py): the emulator and the BIOS come from sdk/tests/emulator.ini,
and --emulator, --config, --bios and --bios-dir override it.

    py sdk/tests/cdres.py <repository's build of the sdk> [--emulator native|htmlsaturn|PATH] [--config INI]
        [--bios us|eur|jp|PATH] [--bios-dir DIR] [--keep <folder>]

With --keep the disc stays in <folder>/build (cdres.cue), to copy to the console's SAROO.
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

# SDK discs start their program near frame 855, after the BIOS; the reads take a few fields.
FRAMES = 1380

# The SMPC command codes the control echoes (ST-169-R1 Table 2.2).
CMD_CDON = 0x08
CMD_CDOFF = 0x09

READ_NAMES = ("first", "CDOFF", "CDON")
BYTE_MASK = 0xFF


def main():
	parser = argparse.ArgumentParser(description="The SMPC's CDRES at power on and after CDOFF/CDON (#420).")
	parser.add_argument("build", help="the repository's build of the sdk (its CMakeCache.txt)")
	parser.add_argument("--keep", metavar="FOLDER", help="build and run in this folder and keep it")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()
	keep = Path(args.keep).resolve() if args.keep else None
	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(f"cdres: {e}")
		return 2
	print(f"emulator: {run}")

	cache = Path(args.build).resolve() / "CMakeCache.txt"
	if not cache.is_file():
		print(f"not found: {cache}")
		return 1
	entries = read_cache(cache)
	for name in ("CMAKE_HOME_DIRECTORY", "CMAKE_TOOLCHAIN_FILE", "CMAKE_GENERATOR"):
		if not entries.get(name):
			print(f"FAIL: {name} not in CMakeCache.txt")
			return 1
	sdk = Path(entries["CMAKE_HOME_DIRECTORY"])
	project = sdk / "tests" / "cdres"
	header = project / "cdres_test.h"
	if not header.is_file():
		print(f"not found: {header}")
		return 1
	try:
		h = read_header(header, prefix="CDRES_")
	except ValueError as e:
		print(f"FAIL: {e}")
		return 1

	cmake = os.environ.get("CMAKE") or entries.get("CMAKE_COMMAND") or "cmake"

	base = keep if keep else Path(tempfile.mkdtemp(prefix="janus-cdres-"))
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

		cue = base / "build" / "cdres.cue"
		if not cue.is_file():
			print(f"FAIL: {cue} was not built")
			return 1

		out = base / "run-cdres"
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
		offset = h["CDRES_RECORD_OFFSET"]
		words = h["CDRES_RECORD_WORDS"]
		raw = dump[offset:offset + words * 4]
		record = [int.from_bytes(raw[i * 4:(i + 1) * 4], "big") for i in range(words)]
		if record[h["CDRES_W_DONE"]] != h["CDRES_DONE"]:
			print(f"FAIL: done: got 0x{record[h['CDRES_W_DONE']]:08X}, expected 0x{h['CDRES_DONE']:08X}")
			return 1

		print(f"SAROO ID {record[h['CDRES_W_SAROO_ID']]:04X}")
		print("       OREG0  8  9 10 11 31 CDRES")
		cdres = []
		echo_ok = True
		for r, name in enumerate(READ_NAMES):
			a = record[h["CDRES_W_READ"] + h["CDRES_READ_WORDS"] * r]
			b = record[h["CDRES_W_READ"] + h["CDRES_READ_WORDS"] * r + 1]
			bit = 1 if a & h["CDRES_OREG11_CDRES"] else 0
			cdres.append(bit)
			echo_ok = echo_ok and (b & BYTE_MASK) == h["CDRES_INTBACK_ECHO"]
			print(f"{name:6s}    {(b >> 8) & BYTE_MASK:02X} {(a >> 24) & BYTE_MASK:02X} {(a >> 16) & BYTE_MASK:02X} "
				f"{(a >> 8) & BYTE_MASK:02X} {a & BYTE_MASK:02X} {b & BYTE_MASK:02X}   {bit}")
		echoes = record[h["CDRES_W_ECHOES"]]
		print(f"echo CDOFF {(echoes >> 8) & BYTE_MASK:02X} CDON {echoes & BYTE_MASK:02X}")

		failed = []
		if not echo_ok:
			failed.append(f"an INTBACK's OREG31 is not {h['CDRES_INTBACK_ECHO']:02X}")
		if (echoes >> 8) & BYTE_MASK != CMD_CDOFF or echoes & BYTE_MASK != CMD_CDON:
			failed.append("CDOFF/CDON not echoed")
		if cdres[h["CDRES_READ_CDOFF"]] != 0:
			failed.append("CDRES 1 after CDOFF (p.28)")
		if cdres[h["CDRES_READ_CDON"]] != 1:
			failed.append("CDRES 0 after CDON (p.27)")
		if failed:
			print("FAIL (control): " + "; ".join(failed))
			return 1
		print(f"COMPLETE: control passes; first read CDRES {cdres[h['CDRES_READ_FIRST']]} (#420: the console's answer)")
		return 0
	finally:
		if not keep:
			shutil.rmtree(base, ignore_errors=True)


if __name__ == "__main__":
	sys.exit(main())
