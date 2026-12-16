#!/usr/bin/env python3
"""
Name:         cd_play.py
Description:  Builds sdk/tests/cd_play and runs its disc on the emulator (#833): how long a Play takes before its
              first sector by where the pickup is, from a pause after a read at several distances, forward and back,
              and while the drive plays; with two controls whose console answer is known (the Play after the spin-up,
              14-16 fields to PEND, and the Play after Auth Device, 65-66). Prints every Play; judges only that the
              disc ran and the controls' sector counts.
Version:      0.1.0
Created:      16-12-2026
Modified:     16-12-2026
Author:       Sebastian Toyos

The test runs as the frame checks run (framecheck.py): the emulator and the BIOS come from sdk/tests/emulator.ini,
and --emulator, --config, --bios and --bios-dir override it.

    py sdk/tests/cd_play.py <repository's build of the sdk> [--emulator native|htmlsaturn|PATH] [--config INI]
        [--bios us|eur|jp|PATH] [--bios-dir DIR] [--keep <folder>] [--build-only]

With --keep the disc stays in <folder>/build (cd_play.cue), to burn on a CD-R.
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

# The start (CDOFF held a second, the block's signature, the drive's spin-up) a few hundred fields, then 71 timed
# Plays of about 50 fields each (a read, CP_SETTLE_FIELDS paused, the Play) and Auth Device's ~275.
FRAMES = 6000 + framecheck.DRIVE_BOOT_FRAMES

# The cases' bases, in the order of CP_BASE_*.
BASES = ("first", "inner", "mid", "outer", "last")

# A status word: the status byte above the FAD's 24 bits (main.c's STATUS_WORD_SHIFT).
STATUS_WORD_SHIFT = 24
US_PER_MS = 1000
SIGN_BIT = 0x80000000
WORD_RANGE = 1 << 32

# FAR.BIN is written a MiB at a time, so its ~460 MB are never in memory at once.
CHUNK_BYTES = 1 << 20


def ft(h, value):
	"""A record's wait as text: its fields, 'timeout' or 'not run'."""
	if value == h["CP_TIMEOUT"]:
		return "timeout"
	if value == h["CP_NOT_WAITED"]:
		return "not run"
	return f"{value} fields"


def us(h, value):
	"""Microseconds as milliseconds, or 'timeout'."""
	if value == h["CP_TIMEOUT"]:
		return "timeout"
	return f"{value / US_PER_MS:.1f} ms"


def slot(h, record, n):
	"""Timed Play n's words, by the CP_T_* names without their prefix."""
	base = h["CP_W_SLOTS"] + n * h["CP_T_WORDS"]
	return {name: record[base + h[f"CP_T_{name}"]]
		for name in ("FROM_REQ", "TO", "FROM", "PLAY_CR1", "FIRST_US", "PEND_US", "PEND_FIELDS", "CSCT", "AFTER")}


def play_text(h, s):
	"""A timed Play on one line: where the pickup was, where the Play went, its waits, where it ended."""
	fad = s["FROM"] & h["CP_FAD_MASK"]
	st = s["FROM"] >> STATUS_WORD_SHIFT
	fad2 = s["AFTER"] & h["CP_FAD_MASK"]
	st2 = s["AFTER"] >> STATUS_WORD_SHIFT
	asked = "" if s["FROM_REQ"] == h["CP_NOT_WAITED"] else f" (asked {s['FROM_REQ']:06X})"
	return (f"from {st:02X} {fad:06X}{asked} to {s['TO']:06X} ({s['TO'] - fad:+d}): "
		f"first {us(h, s['FIRST_US'])} PEND {us(h, s['PEND_US'])} {ft(h, s['PEND_FIELDS'])} CSCT {s['CSCT']}, "
		f"after {st2:02X} {fad2:06X}")


def main():
	parser = argparse.ArgumentParser(description="How long a Play takes before its first sector (#833).")
	parser.add_argument("build", help="the repository's build of the sdk (its CMakeCache.txt)")
	parser.add_argument("--keep", metavar="FOLDER", help="build and run in this folder and keep it")
	parser.add_argument("--build-only", action="store_true", help="build the disc and stop (with --keep)")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()
	keep = Path(args.keep).resolve() if args.keep else None
	if args.build_only and not keep:
		print("cd_play: --build-only needs --keep")
		return 2
	run = None
	if not args.build_only:
		try:
			run = framecheck.resolve_run(args)
			# The drive is what this test measures: the console's own (#634), unless --drive asks for another.
			if run.kind == "native" and not args.drive:
				framecheck.use_drive(run, "console")
		except ValueError as e:
			print(f"cd_play: {e}")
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
	project = sdk / "tests" / "cd_play"
	header = project / "cd_play_test.h"
	try:
		h = read_header(header, prefix="CP_")
	except (OSError, ValueError) as e:
		print(f"FAIL: {e}")
		return 1
	if h["CP_RECORD_WORDS"] > h["CP_RECORD_WORDS_MAX"]:
		print("FAIL: the record is longer than its room (CP_RECORD_WORDS_MAX)")
		return 1

	cmake = os.environ.get("CMAKE") or entries.get("CMAKE_COMMAND") or "cmake"
	base = keep if keep else Path(tempfile.mkdtemp(prefix="janus-cdp-"))
	base.mkdir(parents=True, exist_ok=True)
	try:
		data = base / "data"
		data.mkdir(parents=True, exist_ok=True)
		# FAR.BIN: zeros, only there so the data track reaches far out (cd_play_test.h); what its sectors hold
		# isn't read. Written again only when its size changed: it is ~460 MB.
		total = h["CP_FAR_SECTORS"] * h["CP_SECTOR_BYTES"]
		far = data / "FAR.BIN"
		if not far.is_file() or far.stat().st_size != total:
			zeros = bytes(CHUNK_BYTES)
			with open(far, "wb") as f:
				remaining = total
				while remaining > 0:
					n = min(CHUNK_BYTES, remaining)
					f.write(zeros[:n])
					remaining -= n
		configure = [cmake, "-S", str(project), "-B", str(base / "build"),
			"-G", entries["CMAKE_GENERATOR"],
			"--toolchain", entries["CMAKE_TOOLCHAIN_FILE"],
			f"-DSATURN_SDK={sdk.as_posix()}", f"-DCD_PLAY_DATA={data.as_posix()}",
			"-DSATURN_BUILD_SAMPLES=OFF", "-DSATURN_BUILD_TESTS=OFF"]
		for name in ("CMAKE_MAKE_PROGRAM", "CMAKE_BUILD_TYPE", "SATURN_HOST_TOOLS", "SATURN_TOOLCHAIN", "LIBYAUL_IP_DIR"):
			if entries.get(name):
				configure.append(f"-D{name}={entries[name]}")
		for cmd in (configure, [cmake, "--build", str(base / "build")]):
			r = subprocess.run(cmd, capture_output=True, text=True)
			if r.returncode:
				print(buildlog.command_failure(cmd, r))
				return 1

		cue = base / "build" / "cd_play.cue"
		if not cue.is_file():
			print(f"FAIL: {cue} was not built")
			return 1
		if args.build_only:
			print(f"built: {cue}")
			return 0

		out = base / "run-cd_play"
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
		offset = h["CP_RECORD_OFFSET"]
		raw = dump[offset:offset + h["CP_RECORD_WORDS"] * 4]
		record = [int.from_bytes(raw[i * 4:(i + 1) * 4], "big") for i in range(h["CP_RECORD_WORDS"])]
		if record[h["CP_W_DONE"]] != h["CP_DONE"]:
			print(f"FAIL: done: got 0x{record[h['CP_W_DONE']]:08X}, expected 0x{h['CP_DONE']:08X}")
			return 1

		def hex_or_dash(v):
			return "-" if v == h["CP_NOT_WAITED"] else f"{v:04X}"

		path_str = "path SAROO" if record[h["CP_W_PATH"]] == h["CP_PATH_SAROO"] else "path native"
		print(f"SAROO ID {record[h['CP_W_SAROO_ID']]:04X}, SS_CTRL {hex_or_dash(record[h['CP_W_CTRL_BEFORE']])}"
			f">{hex_or_dash(record[h['CP_W_CTRL_AFTER']])}; {path_str}")

		drive_word = record[h["CP_W_DRIVE"]]
		st = drive_word >> STATUS_WORD_SHIFT
		fad = drive_word & h["CP_FAD_MASK"]
		print(f"signature {ft(h, record[h['CP_W_SIG_FIELDS']])} after CDON, drive up {ft(h, record[h['CP_W_DRIVE_FIELDS']])}, "
			f"status {st:02X} FAD {fad:06X}; TOC {ft(h, record[h['CP_W_TOC_FIELDS']])}, "
			f"lead-out FAD {record[h['CP_W_LEADOUT']]:06X}")

		spinup = slot(h, record, h["CP_SLOT_SPINUP"])
		print(f"control after the spin-up: {play_text(h, spinup)} (console: 14-16 fields to PEND)")
		auth = slot(h, record, h["CP_SLOT_AUTH"])
		print(f"EFLS {ft(h, record[h['CP_W_EFLS_FIELDS']])}; control after Auth Device: "
			f"{play_text(h, auth)} (console: 65-66 fields)")

		for c in range(h["CP_CASES"]):
			kind = "pause" if record[h["CP_W_KIND"] + c] == h["CP_KIND_PAUSE"] else "playing"
			from_base = record[h["CP_W_FROM_BASE"] + c]
			to_base = record[h["CP_W_TO_BASE"] + c]
			offset_val = record[h["CP_W_OFFSET"] + c]
			offset_signed = offset_val - WORD_RANGE if offset_val & SIGN_BIT else offset_val
			print(f"case {c:2d} {kind} {BASES[from_base]}->{BASES[to_base]} {offset_signed:+d}")
			for r in range(h["CP_REPS"]):
				s = slot(h, record, h["CP_SLOT_CASES"] + r * h["CP_CASES"] + c)
				print(f"   {play_text(h, s)}")

		if spinup["CSCT"] == 0 or spinup["PEND_US"] == h["CP_TIMEOUT"]:
			print("FAIL: the spin-up control did not read sectors or timed out")
			return 1
		if auth["CSCT"] == 0 or auth["PEND_US"] == h["CP_TIMEOUT"]:
			print("FAIL: the Auth Device control did not read sectors or timed out")
			return 1
		print("COMPLETE (the disc ran; the console's own waits are #833's question)")
		return 0
	finally:
		if not keep:
			shutil.rmtree(base, ignore_errors=True)


if __name__ == "__main__":
	sys.exit(main())