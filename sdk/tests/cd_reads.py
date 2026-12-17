#!/usr/bin/env python3
"""
Name:         cd_reads.py
Description:  Builds sdk/tests/cd_reads and runs its disc on the emulator (#821): a pattern file read through the CD
              block four ways (Janus's own read, the same play with the transfer done by the disc, #652's play again
              from the same start, codec/stream.c's read again), each sector told by its own words. Prints what each
              pass took, in what order, and where a wait ran out.
Version:      0.1.2
Created:      15-12-2026
Modified:     16-12-2026 (0.1.2: frames counted from power on with the console drive's boot, #832),
              16-12-2026 (0.1.1: run with the console's drive, the one it measures, and its later boot in FRAMES, #634),
              15-12-2026
Author:       Sebastian Toyos

Why it judges only that the disc ran (#821): the reference is the console's own CD block, which on a CD-R stopped
Janus's reads after a few sectors (music, audio_stream, compress). The emulator's run says the disc reads its pattern
and finishes; what the console's block delivers is #821's question. The disc writes its record to VDP2 VRAM, as
cd_auth's.

The test runs as the frame checks run (framecheck.py): the emulator and the BIOS come from sdk/tests/emulator.ini,
and --emulator, --config, --bios and --bios-dir override it.

    py sdk/tests/cd_reads.py <repository's build of the sdk> [--emulator native|htmlsaturn|PATH] [--config INI]
        [--bios us|eur|jp|PATH] [--bios-dir DIR] [--keep <folder>] [--build-only]

With --keep the disc stays in <folder>/build (cd_reads.cue), to burn on a CD-R.
"""

import argparse
import os
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

import buildlog
import framecheck
from frt_perf import read_cache
from sh2_cache import read_header


# 512 KB, the size of vdp2-vram.bin in the dump.
VDP2_VRAM_SIZE = 0x80000

# SDK discs start their program near frame 855 with the console's drive, the one this test runs (#634, #832);
# four passes of 32 sectors at 2x, the drive paused and waited for between them, take a few hundred fields more.
FRAMES = 2580

PASS_NAMES = ("J: Janus's cd_block_sectors_read() sequence", "C: the same play, the transfer by the disc",
	"R: #652, play again from the same start", "S: codec/stream.c's read again")


def pattern(h):
	"""PAT.BIN: word i of sector k is CR_TAG | k << CR_TAG_SECTOR_SHIFT | i, big-endian (cd_reads_test.h)."""
	data = bytearray()
	for k in range(h["CR_SECTORS"]):
		for i in range(h["CR_SECTOR_WORDS"]):
			data.extend((h["CR_TAG"] | (k << h["CR_TAG_SECTOR_SHIFT"]) | i).to_bytes(4, "big"))
	return bytes(data)


def ft(h, value):
	if value == h["CR_TIMEOUT"]:
		return "timeout"
	if value == h["CR_NOT_WAITED"]:
		return "-"
	return str(value)


def indices(h, record, base):
	got = min(record[base + h["CR_P_GOT"]], h["CR_INDEX_SLOTS"])
	out = []
	for n in range(got):
		word = record[base + h["CR_P_INDEX"] + n // 4]
		index = (word >> ((3 - n % 4) * 8)) & 0xFF
		out.append("bad" if index == h["CR_INDEX_BAD"] else str(index))
	return out


def print_pass(h, record, p):
	base = h["CR_W_PASS"] + p * h["CR_PASS_WORDS"]
	r = lambda name: record[base + h[name]]
	print(PASS_NAMES[p])
	errors = r("CR_P_ERRORS")
	last = r("CR_P_ERROR_LAST")
	last = last - (1 << 32) if last & 0x80000000 else last
	print(f"   took {r('CR_P_GOT')} sectors, {r('CR_P_BAD')} not whole, {r('CR_P_TIMEOUTS')} waits ran out, "
		f"{errors} Janus errors" + (f" (last {last})" if errors else ""))
	print(f"   most FRT ticks to DRDY {ft(h, r('CR_P_DRDY_MAX'))}, HIRQ before the first "
		+ ("-" if r("CR_P_HIRQ_FIRST") == h["CR_NOT_WAITED"] else f"{r('CR_P_HIRQ_FIRST'):04X}")
		+ (f", held before playing again {r('CR_P_HELD')}" if r("CR_P_HELD") != h["CR_NOT_WAITED"] else ""))
	failed = base + h["CR_P_FAILED"]
	if record[failed + h["CR_C_FIELDS"]] != h["CR_NOT_WAITED"]:
		crs = " ".join(f"{record[failed + h['CR_C_CR'] + n]:04X}" for n in range(4))
		print(f"   last command timed out or refused: {ft(h, record[failed + h['CR_C_FIELDS']])} fields, CR1-CR4 {crs}")
	print(f"   order: {' '.join(indices(h, record, base)) or '(none)'}")


def main():
	parser = argparse.ArgumentParser(description="A pattern file read four ways through the CD block (#821).")
	parser.add_argument("build", help="the repository's build of the sdk (its CMakeCache.txt)")
	parser.add_argument("--keep", metavar="FOLDER", help="build and run in this folder and keep it")
	parser.add_argument("--build-only", action="store_true", help="build the disc and stop (with --keep)")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()
	keep = Path(args.keep).resolve() if args.keep else None
	if args.build_only and not keep:
		print("cd_reads: --build-only needs --keep")
		return 2
	run = None
	if not args.build_only:
		try:
			run = framecheck.resolve_run(args)
			# The drive is what this test measures: the console's own (#634), unless --drive asks for another.
			if run.kind == "native" and not args.drive:
				framecheck.use_drive(run, "console")
		except ValueError as e:
			print(f"cd_reads: {e}")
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
	project = sdk / "tests" / "cd_reads"
	header = project / "cd_reads_test.h"
	try:
		h = read_header(header, prefix="CR_")
	except (OSError, ValueError) as e:
		print(f"FAIL: {e}")
		return 1
	if h["CR_RECORD_WORDS"] > h["CR_RECORD_WORDS_MAX"]:
		print("FAIL: the record is longer than its room (CR_RECORD_WORDS_MAX)")
		return 1

	cmake = os.environ.get("CMAKE") or entries.get("CMAKE_COMMAND") or "cmake"
	base = keep if keep else Path(tempfile.mkdtemp(prefix="janus-cdr-"))
	base.mkdir(parents=True, exist_ok=True)
	try:
		data = base / "data"
		data.mkdir(parents=True, exist_ok=True)
		expected = pattern(h)
		(data / "PAT.BIN").write_bytes(expected)
		configure = [cmake, "-S", str(project), "-B", str(base / "build"),
			"-G", entries["CMAKE_GENERATOR"],
			"--toolchain", entries["CMAKE_TOOLCHAIN_FILE"],
			f"-DSATURN_SDK={sdk.as_posix()}", f"-DCD_READS_DATA={data.as_posix()}",
			"-DSATURN_BUILD_SAMPLES=OFF", "-DSATURN_BUILD_TESTS=OFF"]
		for name in ("CMAKE_MAKE_PROGRAM", "CMAKE_BUILD_TYPE", "SATURN_HOST_TOOLS", "SATURN_TOOLCHAIN", "LIBYAUL_IP_DIR"):
			if entries.get(name):
				configure.append(f"-D{name}={entries[name]}")
		for cmd in (configure, [cmake, "--build", str(base / "build")]):
			r = subprocess.run(cmd, capture_output=True, text=True)
			if r.returncode:
				print(buildlog.command_failure(cmd, r))
				return 1

		cue = base / "build" / "cd_reads.cue"
		if not cue.is_file():
			print(f"FAIL: {cue} was not built")
			return 1
		if args.build_only:
			print(f"built: {cue}")
			return 0

		out = base / "run-cd_reads"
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
		raw = dump[offset:offset + h["CR_RECORD_WORDS"] * 4]
		record = [int.from_bytes(raw[i * 4:(i + 1) * 4], "big") for i in range(h["CR_RECORD_WORDS"])]
		if record[h["CR_W_DONE"]] != h["CR_DONE"]:
			print(f"FAIL: done: got 0x{record[h['CR_W_DONE']]:08X}, expected 0x{h['CR_DONE']:08X}")
			return 1

		init = record[h["CR_W_INIT"]]
		print(f"SAROO ID {record[h['CR_W_SAROO_ID']]:04X}, SS_CTRL {record[h['CR_W_SAROO_CTRL']]:04X}; "
			f"cd_block_init() {init - (1 << 32) if init & 0x80000000 else init}")
		print(f"PAT.BIN at FAD {record[h['CR_W_FAD']]:06X}, {record[h['CR_W_SIZE']]} bytes")
		if record[h["CR_W_FAD"]] == 0 or record[h["CR_W_SIZE"]] != len(expected):
			print(f"FAIL: the root's PAT.BIN: expected {len(expected)} bytes")
			return 1
		for p in range(h["CR_PASSES"]):
			print_pass(h, record, p)
		print("COMPLETE (the disc ran; what the console's own block delivers is #821's question)")
		return 0
	finally:
		if not keep:
			shutil.rmtree(base, ignore_errors=True)


if __name__ == "__main__":
	sys.exit(main())
