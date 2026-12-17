#!/usr/bin/env python3
"""
Name:         cd_probe.py
Description:  What the CD block probes' scripts share (#652, #834): the pattern file, building a probe's disc against
              the repository's build of the sdk, running it on the emulator with the console's own drive, and reading
              its record from VDP2 VRAM. cd_replay.py and cd_wait.py use it.
Version:      0.2.0
Created:      16-12-2026
Modified:     16-12-2026 (0.2.0: run_probe's fill_key, a ZFILL.BIN of zeros after PAT.BIN)
Author:       Sebastian Toyos

Taken from cd_reads.py 0.1.1 (#821), which builds and runs its disc the same way.
"""

import os
import shutil
import subprocess
import tempfile
from pathlib import Path

import buildlog
import framecheck
from frt_perf import read_cache
from sh2_cache import read_header


# 512 KB, the size of vdp2-vram.bin in the dump.
VDP2_VRAM_SIZE = 0x80000


def pattern(cp, sectors):
	"""PAT.BIN: word i of sector k is CP_TAG | k << CP_TAG_SECTOR_SHIFT | i, big-endian (cd_probe.h)."""
	data = bytearray()
	for k in range(sectors):
		for i in range(cp["CP_SECTOR_WORDS"]):
			data.extend((cp["CP_TAG"] | (k << cp["CP_TAG_SECTOR_SHIFT"]) | i).to_bytes(4, "big"))
	return bytes(data)


def ft(cp, value):
	"""A count or a time as printed: 'timeout' a wait that ran out, '-' one not run."""
	if value == cp["CP_TIMEOUT"]:
		return "timeout"
	if value == cp["CP_NOT_WAITED"]:
		return "-"
	return str(value)


def signed(value):
	"""A record word as the signed 32-bit value the disc wrote."""
	return value - (1 << 32) if value & 0x80000000 else value


def add_args(parser):
	"""The probes' arguments: the build, --keep, --build-only and the emulator's (framecheck)."""
	parser.add_argument("build", help="the repository's build of the sdk (its CMakeCache.txt)")
	parser.add_argument("--keep", metavar="FOLDER", help="build and run in this folder and keep it")
	parser.add_argument("--build-only", action="store_true", help="build the disc and stop (with --keep)")
	framecheck.add_emulator_args(parser)


# The filler a probe can put after PAT.BIN (fill_key): zeros, its sectors only room for the pickup to go far.
FILL_FILE = "ZFILL.BIN"


def run_probe(name, args, sectors_key, frames, prefix, fill_key=None):
	"""Builds tests/<name> against the build given, with a PAT.BIN of h[sectors_key] sectors (and a ZFILL.BIN of
	h[fill_key] sectors of zeros after it, when fill_key is given), runs it for frames and reads its record: (code, the
	test header's defines, cd_probe.h's, the record or None). Code 0 with no record is a --build-only."""
	keep = Path(args.keep).resolve() if args.keep else None
	if args.build_only and not keep:
		print(f"{name}: --build-only needs --keep")
		return 2, None, None, None
	run = None
	if not args.build_only:
		try:
			run = framecheck.resolve_run(args)
			# The drive is what this test measures: the console's own (#634), unless --drive asks for another.
			if run.kind == "native" and not args.drive:
				framecheck.use_drive(run, "console")
		except ValueError as e:
			print(f"{name}: {e}")
			return 2, None, None, None
		print(f"emulator: {run}")

	cache = Path(args.build).resolve() / "CMakeCache.txt"
	if not cache.is_file():
		print(f"not found: {cache}")
		return 1, None, None, None
	entries = read_cache(cache)
	for entry in ("CMAKE_HOME_DIRECTORY", "CMAKE_TOOLCHAIN_FILE", "CMAKE_GENERATOR"):
		if not entries.get(entry):
			print(f"FAIL: {entry} not in CMakeCache.txt")
			return 1, None, None, None
	sdk = Path(entries["CMAKE_HOME_DIRECTORY"])
	project = sdk / "tests" / name
	header = project / f"{name}_test.h"
	try:
		h = read_header(header, prefix=prefix)
		cp = read_header(sdk / "tests" / "cd_probe" / "cd_probe.h", prefix="CP_")
	except (OSError, ValueError) as e:
		print(f"FAIL: {e}")
		return 1, None, None, None
	if h[prefix + "RECORD_WORDS"] > cp["CP_RECORD_WORDS_MAX"]:
		print("FAIL: the record is longer than its room (CP_RECORD_WORDS_MAX)")
		return 1, None, None, None

	cmake = os.environ.get("CMAKE") or entries.get("CMAKE_COMMAND") or "cmake"
	base = keep if keep else Path(tempfile.mkdtemp(prefix=f"janus-{name}-"))
	base.mkdir(parents=True, exist_ok=True)
	try:
		data = base / "data"
		data.mkdir(parents=True, exist_ok=True)
		expected = pattern(cp, h[sectors_key])
		(data / "PAT.BIN").write_bytes(expected)
		if fill_key:
			(data / FILL_FILE).write_bytes(bytes(h[fill_key] * cp["CP_SECTOR_BYTES"]))
		configure = [cmake, "-S", str(project), "-B", str(base / "build"),
			"-G", entries["CMAKE_GENERATOR"],
			"--toolchain", entries["CMAKE_TOOLCHAIN_FILE"],
			f"-DSATURN_SDK={sdk.as_posix()}", f"-DCD_PROBE_DATA={data.as_posix()}",
			"-DSATURN_BUILD_SAMPLES=OFF", "-DSATURN_BUILD_TESTS=OFF"]
		for entry in ("CMAKE_MAKE_PROGRAM", "CMAKE_BUILD_TYPE", "SATURN_HOST_TOOLS", "SATURN_TOOLCHAIN", "LIBYAUL_IP_DIR"):
			if entries.get(entry):
				configure.append(f"-D{entry}={entries[entry]}")
		for cmd in (configure, [cmake, "--build", str(base / "build")]):
			r = subprocess.run(cmd, capture_output=True, text=True)
			if r.returncode:
				print(buildlog.command_failure(cmd, r))
				return 1, h, cp, None

		cue = base / "build" / f"{name}.cue"
		if not cue.is_file():
			print(f"FAIL: {cue} was not built")
			return 1, h, cp, None
		if args.build_only:
			print(f"built: {cue}")
			return 0, h, cp, None

		out = base / f"run-{name}"
		out.mkdir(parents=True, exist_ok=True)
		code, lines, stderr = framecheck.run_emulator(run, cue, frames, out / "frame.png", None, out / "dump")
		if code not in (0, 1):
			print(f"FAIL: {run.kind} on {cue.name}, {frames} frames (exit {code})\n" + "\n".join(lines)
				+ f"\n{stderr[-2000:]}")
			return 1, h, cp, None
		dump_path = out / "dump" / "vdp2-vram.bin"
		dump = dump_path.read_bytes() if dump_path.is_file() else b""
		if len(dump) != VDP2_VRAM_SIZE:
			print(f"FAIL: no vdp2-vram.bin of {VDP2_VRAM_SIZE} bytes in the dump")
			return 1, h, cp, None
		offset = cp["CP_RECORD_OFFSET"]
		raw = dump[offset:offset + h[prefix + "RECORD_WORDS"] * 4]
		record = [int.from_bytes(raw[i * 4:(i + 1) * 4], "big") for i in range(h[prefix + "RECORD_WORDS"])]
		if record[h[prefix + "W_DONE"]] != cp["CP_DONE"]:
			print(f"FAIL: done: got 0x{record[h[prefix + 'W_DONE']]:08X}, expected 0x{cp['CP_DONE']:08X}")
			return 1, h, cp, None

		init = record[cp["CP_W_INIT"]]
		print(f"SAROO ID {record[cp['CP_W_SAROO_ID']]:04X}, SS_CTRL {record[cp['CP_W_SAROO_CTRL']]:04X}; "
			f"cd_block_init() {signed(init)}")
		print(f"PAT.BIN at FAD {record[cp['CP_W_FAD']]:06X}, {record[cp['CP_W_SIZE']]} bytes")
		if record[cp["CP_W_FAD"]] == 0 or record[cp["CP_W_SIZE"]] != len(expected):
			print(f"FAIL: the root's PAT.BIN: expected {len(expected)} bytes")
			return 1, h, cp, None
		return 0, h, cp, record
	finally:
		if not keep:
			shutil.rmtree(base, ignore_errors=True)
