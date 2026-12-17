#!/usr/bin/env python3
"""
Name:         cd_onoff.py
Description:  Builds sdk/tests/cd_onoff and runs its disc on the emulator (#280): the SMPC's CDOFF and CDON, as the disc
              asks them of the console's own CD block through SAROO's switch. Prints each step's values and judges
              only the disc's controls.
Version:      0.1.3
Created:      04-12-2026
Modified:     16-12-2026 (0.1.3: frames counted from power on with the console drive's boot, #832),
              16-12-2026 (0.1.2: run with the console's drive, the one it measures, and its later boot in FRAMES, #634),
              09-12-2026 (0.1.1: the tree's Janus, buildtree.janus_args, #622)
Author:       Sebastian Toyos

Why it judges only the controls (#280): the reference is the console's CD block, and what it answers is what the disc
is for. The controls are ST-169-R1's own answers: OREG31 holds the command each command ran (Table 2.2), and INTBACK's
OREG10 has its fixed bits and DOTSEL 0 at 320 dots (p.40). The run exits 0 when the disc wrote its whole record and
the controls hold, and prints the steps:
  S  INTBACK at the start; SAROO's switch (CDON), if SAROO is there
  A  the block on: Get Hardware Info, filter 0's range set and read, one sector put, Get Buffer Size, Get Sector Number
  B  CDOFF: CDRES, CR1-CR4 and HIRQ at once and a second later, CR1 after the host wrote 0x1234, a Get CD Status
  C  CDON: CDRES, CR1-CR4 and HIRQ at once, fields until the "CDBLOCK" signature, then what the block kept
  D  CDON with the block on: fields until a signature, filter 0's range
The console's answers, once Sebas has photographed them, are in #280.

The test runs as the frame checks run (framecheck.py): the emulator and the BIOS come from sdk/tests/emulator.ini,
and --emulator, --config, --bios and --bios-dir override it.

    py sdk/tests/cd_onoff.py <repository's build of the sdk> [--emulator native|htmlsaturn|PATH] [--config INI]
        [--bios us|eur|jp|PATH] [--bios-dir DIR] [--keep <folder>]

With --keep the disc stays in <folder>/build (cd_onoff.cue), to copy to the console's SAROO. The sdk, the toolchain
and the other settings come from the reference's CMakeCache.txt, as cr_latches.py takes them.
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

# SDK discs start their program near frame 855 with the console's drive, the one this test runs (#634, #832); the
# steps wait at most ~25 s when every wait runs out (cd_onoff_test.h's CO_*_WAIT_FIELDS), so 2580 frames leave room
# for the ordinary run.
FRAMES = 2580

BYTE_MASK = 0xFF


def ft(h, value):
	"""A record's wait as text: its fields, 'timeout' or 'not run'."""
	if value == h["CO_TIMEOUT"]:
		return "timeout"
	if value == h["CO_NOT_WAITED"]:
		return "not run"
	return f"{value} fields"


def crs(record, base):
	return " ".join(f"{record[base + n]:04X}" for n in range(4))


def cmd_text(h, record, w):
	return f"{ft(h, record[w + h['CO_C_FIELDS']])}, CR1-CR4 {crs(record, w + h['CO_C_CR'])}"


def snap_text(h, record, w):
	return f"CR1-CR4 {crs(record, w + h['CO_N_CR'])} HIRQ {record[w + h['CO_N_HIRQ']]:04X}"


def smpc_text(h, record, w):
	sf = record[w + h["CO_S_SF"]]
	head = "" if sf == h["CO_NOT_WAITED"] else f"SF {ft(h, sf)}, OREG31 {record[w + h['CO_S_OREG31']] & BYTE_MASK:02X}; "
	return (head + f"INTBACK SF {ft(h, record[w + h['CO_S_INTBACK_SF']])}, OREG10 "
		f"{record[w + h['CO_S_OREG10']] & BYTE_MASK:02X}, OREG11 {record[w + h['CO_S_OREG11']] & BYTE_MASK:02X} "
		f"(CDRES {1 if record[w + h['CO_S_OREG11']] & h['CO_OREG11_CDRES'] else 0})")


def filter_text(h, record, w):
	cr = w + h["CO_C_CR"]
	fad = ((record[cr] & BYTE_MASK) << 16) | record[cr + 1]
	rng = ((record[cr + 2] & BYTE_MASK) << 16) | record[cr + 3]
	return fad, rng, f"FAD {fad:06X} range {rng:06X} ({ft(h, record[w + h['CO_C_FIELDS']])})"


def controls(h, record):
	"""The controls' failures, as text: OREG31 per command and INTBACK's OREG10 (cd_onoff_test.h)."""
	failures = []
	slots = [("start", "CO_W_SMPC_START", None), ("switch CDON", "CO_W_SMPC_SWITCH", "CO_SMPC_CDON"),
		("CDOFF", "CO_W_SMPC_OFF", "CO_SMPC_CDOFF"), ("CDON", "CO_W_SMPC_ON", "CO_SMPC_CDON"),
		("second CDON", "CO_W_SMPC_ON2", "CO_SMPC_CDON")]
	for name, slot, command in slots:
		w = h[slot]
		if slot == "CO_W_SMPC_SWITCH" and record[h["CO_W_PATH"]] != h["CO_PATH_SAROO"]:
			continue
		if record[w + h["CO_S_INTBACK_SF"]] == h["CO_TIMEOUT"]:
			failures.append(f"{name}: INTBACK timed out")
		oreg10 = record[w + h["CO_S_OREG10"]]
		if (oreg10 & h["CO_OREG10_FIXED_MASK"]) != h["CO_OREG10_FIXED"] or oreg10 & h["CO_OREG10_DOTSEL"]:
			failures.append(f"{name}: OREG10 {oreg10 & BYTE_MASK:02X}")
		if command and (record[w + h["CO_S_OREG31"]] & BYTE_MASK) != h[command]:
			failures.append(f"{name}: OREG31 {record[w + h['CO_S_OREG31']] & BYTE_MASK:02X}, expected {h[command]:02X}")
	return failures


def print_steps(h, record):
	if record[h["CO_W_PATH"]] == h["CO_PATH_SAROO"]:
		print(f"S: SAROO (ID {record[h['CO_W_SAROO_ID']]:04X}), SS_CTRL {record[h['CO_W_CTRL_BEFORE']]:04X} -> "
			f"{record[h['CO_W_CTRL_AFTER']]:04X}; drive status in {ft(h, record[h['CO_W_ON_FIELDS']])}, CR1 "
			f"{record[h['CO_W_ON_CR1']]:04X}")
		print(f"   start: {smpc_text(h, record, h['CO_W_SMPC_START'])}")
		print(f"   CDON: {smpc_text(h, record, h['CO_W_SMPC_SWITCH'])}")
	else:
		print(f"S: no SAROO (ID {record[h['CO_W_SAROO_ID']]:04X}), the block as it is")
		print(f"   start: {smpc_text(h, record, h['CO_W_SMPC_START'])}")
	print(f"A: Get Hardware Info {cmd_text(h, record, h['CO_W_A_HW'])}")
	print(f"   Set Filter Range {cmd_text(h, record, h['CO_W_A_FSET'])}; Get Filter Range "
		f"{filter_text(h, record, h['CO_W_A_FGET'])[2]}")
	print(f"   Set Sector Length {ft(h, record[h['CO_W_A_LEN']])}; Put Sector Data DRDY "
		f"{ft(h, record[h['CO_W_A_PUT']])}; End Data Transfer {cmd_text(h, record, h['CO_W_A_END'])}")
	print(f"   free blocks {record[h['CO_W_A_BUF'] + h['CO_C_CR'] + 1]:04X}, partition 0 sectors "
		f"{record[h['CO_W_A_SECN'] + h['CO_C_CR'] + 3]:04X}")
	print(f"B: CDOFF: {smpc_text(h, record, h['CO_W_SMPC_OFF'])}")
	print(f"   at once {snap_text(h, record, h['CO_W_B_NOW'])}; a second later {snap_text(h, record, h['CO_W_B_LATER'])}")
	print(f"   wrote {h['CO_HOST_PATTERN']:04X} to CR1, read {record[h['CO_W_B_WROTE']]:04X}; Get CD Status "
		f"{cmd_text(h, record, h['CO_W_B_STATUS'])}")
	print(f"C: CDON: {smpc_text(h, record, h['CO_W_SMPC_ON'])}")
	print(f"   at once {snap_text(h, record, h['CO_W_C_NOW'])}")
	print(f"   signature in {ft(h, record[h['CO_W_C_SIG_FIELDS']])}: {snap_text(h, record, h['CO_W_C_SIG'])}")
	print(f"   Get Hardware Info {cmd_text(h, record, h['CO_W_C_HW'])}")
	fad, rng, text = filter_text(h, record, h["CO_W_C_FGET"])
	kept = fad == h["CO_FILTER_FAD"] and rng == h["CO_FILTER_RANGE"]
	print(f"   Get Filter Range {text}: {'kept' if kept else 'reset'}")
	sectors = record[h["CO_W_C_SECN"] + h["CO_C_CR"] + 3]
	print(f"   free blocks {record[h['CO_W_C_BUF'] + h['CO_C_CR'] + 1]:04X}, partition 0 sectors {sectors:04X}: "
		f"{'kept' if sectors == h['CO_PUT_SECTORS'] else 'dropped'}")
	print(f"D: Set Filter Range {cmd_text(h, record, h['CO_W_D_FSET'])}")
	print(f"   CDON: {smpc_text(h, record, h['CO_W_SMPC_ON2'])}; signature in {ft(h, record[h['CO_W_D_SIG_FIELDS']])}")
	fad, rng, text = filter_text(h, record, h["CO_W_D_FGET"])
	print(f"   Get Filter Range {text}: {'kept' if fad == h['CO_FILTER_FAD_2'] else 'reset'}")


def main():
	parser = argparse.ArgumentParser(description="The SMPC's CDOFF and CDON (#280): the disc's steps.")
	parser.add_argument("build", help="the repository's build of the sdk (its CMakeCache.txt)")
	parser.add_argument("--keep", metavar="FOLDER", help="build and run in this folder and keep it")
	parser.add_argument("--build-only", action="store_true", help="build the disc and stop (with --keep)")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()
	keep = Path(args.keep).resolve() if args.keep else None
	if args.build_only and not keep:
		print("cd_onoff: --build-only needs --keep")
		return 2
	run = None
	if not args.build_only:
		try:
			run = framecheck.resolve_run(args)
			# The drive is what this test measures: the console's own (#634), unless --drive asks for another.
			if run.kind == "native" and not args.drive:
				framecheck.use_drive(run, "console")
		except ValueError as e:
			print(f"cd_onoff: {e}")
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
	project = sdk / "tests" / "cd_onoff"
	header = project / "cd_onoff_test.h"
	if not header.is_file():
		print(f"not found: {header}")
		return 1
	try:
		h = read_header(header, prefix="CO_")
	except ValueError as e:
		print(f"FAIL: {e}")
		return 1

	cmake = os.environ.get("CMAKE") or entries.get("CMAKE_COMMAND") or "cmake"

	base = keep if keep else Path(tempfile.mkdtemp(prefix="janus-cdo-"))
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

		cue = base / "build" / "cd_onoff.cue"
		if not cue.is_file():
			print(f"FAIL: {cue} was not built")
			return 1
		if args.build_only:
			print(f"built: {cue}")
			return 0

		out = base / "run-cd_onoff"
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
		offset = h["CO_RECORD_OFFSET"]
		words = h["CO_RECORD_WORDS"]
		raw = dump[offset:offset + words * 4]
		record = [int.from_bytes(raw[i * 4:(i + 1) * 4], "big") for i in range(words)]
		if record[h["CO_W_DONE"]] != h["CO_DONE"]:
			print(f"FAIL: done: got 0x{record[h['CO_W_DONE']]:08X}, expected 0x{h['CO_DONE']:08X}")
			return 1

		print_steps(h, record)
		failures = controls(h, record)
		for failure in failures:
			print(f"FAIL control: {failure}")
		if failures:
			return 1
		print("COMPLETE (controls hold; the block's answers are the console's to give, #280)")
		return 0
	finally:
		if not keep:
			shutil.rmtree(base, ignore_errors=True)


if __name__ == "__main__":
	sys.exit(main())
