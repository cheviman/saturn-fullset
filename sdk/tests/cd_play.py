#!/usr/bin/env python3
"""
Name:         cd_play.py
Description:  Builds sdk/tests/cd_play and runs its disc on the emulator (#833): how long a Play takes before its
              first sector by where the pickup is, from a pause after a read at several distances, forward and back,
              and while the drive plays; with two controls whose console answer is known (the Play after the spin-up,
              14-16 fields to PEND, and the Play after Auth Device, 65-66). Prints every Play; judges the controls'
              sector counts and the native's first-sector times against the console's.
Version:      0.1.1
Created:      16-12-2026
Modified:     16-12-2026 (0.1.1: FRAMES from power on, DRIVE_BOOT_FRAMES gone, #832)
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

# The start (CDOFF held a second, the block's signature, the drive's spin-up) a few hundred fields, then 74 timed
# Plays of about 50-80 fields each (a read, CP_SETTLE_FIELDS paused, the Play, with the console's seeks since #833)
# and Auth Device's ~280: 0.1.2 reached Auth Device at 6180 frames.
FRAMES = 7680	# 7500 counted from the program's start, and the console drive's boot (#832) before it

# The cases' bases, in the order of CP_BASE_*.
BASES = ("first", "inner", "mid", "outer", "last", "virtua-cop")

# A status word: the status byte above the FAD's 24 bits (main.c's STATUS_WORD_SHIFT).
STATUS_WORD_SHIFT = 24
US_PER_MS = 1000
SIGN_BIT = 0x80000000
WORD_RANGE = 1 << 32

# FAR.BIN is written a MiB at a time, so its ~460 MB are never in memory at once.
CHUNK_BYTES = 1 << 20

# The three first-sector times in ms the console gave for every case, in case order: sdk/tests/cd_play 0.1.0 on a US
# Model 2, a CD-R, 16-12-2026.
CONSOLE_MS = (
	(103.8, 102.9, 239.2), (131.8, 147.6, 133.4), (88.7, 139.2, 141.7), (96.1, 96.4, 99.0), (133.3, 133.5, 136.3),
	(221.7, 204.6, 224.9), (186.0, 185.7, 189.0), (114.7, 109.4, 107.0), (195.3, 190.0, 187.5), (117.8, 129.3, 126.9),
	(153.6, 148.7, 248.0), (237.0, 232.2, 231.1), (378.4, 265.3, 371.8), (375.0, 365.7, 371.2), (369.2, 356.3, 362.9),
	(355.1, 352.8, 519.9), (138.4, 125.1, 124.6), (226.5, 230.2, 229.3), (539.8, 658.7, 757.5), (665.2, 744.4, 994.9),
	(113.3, 113.3, 113.3), (170.5, 170.5, 170.5), (323.8, 321.6, 323.3)
)

# The distances, in sectors, the probe's cases fall in.
CONSOLE_CLASSES = (0, 16, 150, 1500, 15000, 50000, 225011)

# One drive sector at 2x: the native's wait is counted in whole steps, so this is the tolerance.
STEP_MS = 1000 / 150


def console_class(distance):
	"""The member of CONSOLE_CLASSES nearest to abs(distance)."""
	return min(CONSOLE_CLASSES, key=lambda c: abs(c - abs(distance)))


def console_spread(classes_of_cases, case):
	"""(lo, hi): the min and max over every console value (all three reps) of every case whose class is case's."""
	want = classes_of_cases[case]
	values = [v for c, times in zip(classes_of_cases, CONSOLE_MS) if c == want for v in times]
	return (min(values), max(values))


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
	words = {name: record[base + h[f"CP_T_{name}"]]
		for name in ("FROM_REQ", "TO", "FROM", "PLAY_CR1", "FIRST_US", "PEND_US", "PEND_FIELDS", "CSCT", "AFTER", "SEQ")}
	words["SEQ_US"] = [record[base + h["CP_T_SEQ_US"] + i] for i in range(h["CP_SEQ_MAX"])]
	return words


def seq_text(h, s):
	"""The statuses Get CD Status gave while the Play waited, each with when it first came."""
	parts = []
	for i in range(h["CP_SEQ_MAX"]):
		st = (s["SEQ"] >> ((h["CP_SEQ_MAX"] - 1 - i) * 8)) & 0xFF
		if st == h["CP_SEQ_NONE"]:
			break
		parts.append(f"{st:02X} at {us(h, s['SEQ_US'][i])}")
	return ", ".join(parts) if parts else "none"


def play_text(h, s):
	"""A timed Play on one line: where the pickup was, where the Play went, its waits, where it ended."""
	fad = s["FROM"] & h["CP_FAD_MASK"]
	st = s["FROM"] >> STATUS_WORD_SHIFT
	fad2 = s["AFTER"] & h["CP_FAD_MASK"]
	st2 = s["AFTER"] >> STATUS_WORD_SHIFT
	asked = "" if s["FROM_REQ"] == h["CP_NOT_WAITED"] else f" (asked {s['FROM_REQ']:06X})"
	return (f"from {st:02X} {fad:06X}{asked} to {s['TO']:06X} ({s['TO'] - fad:+d}): "
		f"first {us(h, s['FIRST_US'])} PEND {us(h, s['PEND_US'])} {ft(h, s['PEND_FIELDS'])} CSCT {s['CSCT']}, "
		f"after {st2:02X} {fad2:06X}; status while waiting {seq_text(h, s)}")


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
			f"lead-out FAD {record[h['CP_W_LEADOUT']]:06X}, the cases' end {record[h['CP_W_DATA_END']]:06X}")

		spinup = slot(h, record, h["CP_SLOT_SPINUP"])
		print(f"control after the spin-up: {play_text(h, spinup)} (console: 14-16 fields to PEND)")
		auth = slot(h, record, h["CP_SLOT_AUTH"])
		print(f"EFLS {ft(h, record[h['CP_W_EFLS_FIELDS']])}; control after Auth Device: "
			f"{play_text(h, auth)} (console: 65-66 fields)")

		classes_of_cases = []
		for c in range(h["CP_CASES"]):
			kind = "pause" if record[h["CP_W_KIND"] + c] == h["CP_KIND_PAUSE"] else "playing"
			from_base = record[h["CP_W_FROM_BASE"] + c]
			to_base = record[h["CP_W_TO_BASE"] + c]
			offset_val = record[h["CP_W_OFFSET"] + c]
			offset_signed = offset_val - WORD_RANGE if offset_val & SIGN_BIT else offset_val
			print(f"case {c:2d} {kind} {BASES[from_base]}->{BASES[to_base]} {offset_signed:+d}")
			first = slot(h, record, h["CP_SLOT_CASES"] + c)
			# Signed: a Play back from the pickup falls in the same class as one forward.
			distance = first["TO"] - (first["FROM"] & h["CP_FAD_MASK"])
			classes_of_cases.append(console_class(distance))
			for r in range(h["CP_REPS"]):
				s = slot(h, record, h["CP_SLOT_CASES"] + r * h["CP_CASES"] + c)
				print(f"   {play_text(h, s)}")

		out_of_range = []
		for c in range(h["CP_CASES"]):
			native = [slot(h, record, h["CP_SLOT_CASES"] + r * h["CP_CASES"] + c)["FIRST_US"]
				for r in range(h["CP_REPS"])]
			times = "/".join(us(h, v) for v in native)
			if c >= len(CONSOLE_MS):
				print(f"case {c:2d} class {classes_of_cases[c]}: native {times}, no console figure yet")
				continue
			lo, hi = console_spread(classes_of_cases, c)
			console = "/".join(f"{v:.1f} ms" for v in CONSOLE_MS[c])
			bad = [v for v in native if v == h["CP_TIMEOUT"] or v / US_PER_MS < lo - STEP_MS
				or v / US_PER_MS > hi + STEP_MS]
			print(f"case {c:2d} class {classes_of_cases[c]}: native {times}, console {console}, "
				f"console spread for {classes_of_cases[c]}: {lo:.1f}-{hi:.1f} ms "
				f"{'OUT' if bad else 'OK'}")
			if bad:
				out_of_range.append(c)

		if spinup["CSCT"] == 0 or spinup["PEND_US"] == h["CP_TIMEOUT"]:
			print("FAIL: the spin-up control did not read sectors or timed out")
			return 1
		if auth["CSCT"] == 0 or auth["PEND_US"] == h["CP_TIMEOUT"]:
			print("FAIL: the Auth Device control did not read sectors or timed out")
			return 1
		if out_of_range:
			print(f"FAIL: {len(out_of_range)} case(s) outside the console's spread: "
				+ ", ".join(str(c) for c in out_of_range))
			return 1
		print("COMPLETE (the disc ran; the console's own waits are #833's question)")
		return 0
	finally:
		if not keep:
			shutil.rmtree(base, ignore_errors=True)


if __name__ == "__main__":
	sys.exit(main())
