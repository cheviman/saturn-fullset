#!/usr/bin/env python3
"""
Name:         ccr_way.py
Description:  Builds sdk/tests/ccr_way and runs its disc on the emulator (#422): eight probes write a tag into each
              way of one address array entry, select way 1, write way 2 to CCR's W1-W0 and read the entry after the
              case's step, cached and through the cache-through partition. This script checks the way each read saw
              against what the console gave (ccr_way_test.h's CCR_WAY_<case>_CACHED and _THROUGH).
Version:      0.2.1
Created:      04-12-2026
Modified:     09-12-2026 (0.2.1: the tree's Janus, buildtree.janus_args, #622)
Author:       Sebastian Toyos

The reference is the console, not the emulator (SAROO, 04-12-2026, #422): through the cache-through partition the read
saw the new way from the first longword fetched after the write's own, cached only from the second. A write to an
on-chip module is reported done before it lands and a read of the same module waits for it (SH7604 hardware manual
7.11.2, pp.210-211), so the read-back control gives the new way, and so does a read long after the write. The run
exits 0 when every case gave the console's way in both runs and the record is whole.

It reuses sh2_cache.py's header reader and disc run, and frt_perf's CMakeCache reader.

    py sdk/tests/ccr_way.py <repository's build of the sdk> [--emulator native|htmlsaturn|PATH] [--config INI]
        [--bios us|eur|jp|PATH] [--bios-dir DIR] [--keep <folder>]

With --keep the disc stays in <folder>/build (ccr_way.cue), to copy to the console's SAROO.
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
from sh2_cache import read_header, run_disc


# The cases, in ccr_way_test.h's order, by the names of its CCR_WAY_<case> defines.
CASES = ["NEXT_4N", "NEXT_4N2", "NOP1_4N", "NOP1_4N2", "NOP2_4N", "NOP2_4N2", "READBACK", "NOPS"]
CONTROLS = ("READBACK", "NOPS")
RUNS = ("cached", "through")


def way_of(h, entry):
	"""The way an entry's tag came from, or None when it is invalid or no probe's tag."""
	if not entry & h["CCR_WAY_VALID"]:
		return None
	tag = (entry >> h["CCR_WAY_TAG_SHIFT"]) & h["CCR_WAY_TAG_MASK"]
	base = h["CCR_WAY_TAG_BASE"] >> h["CCR_WAY_TAG_SHIFT"]
	w = tag - base - 1
	return w if 0 <= w < h["CCR_WAY_WAYS"] else None


def main():
	parser = argparse.ArgumentParser(description="The CCR way select test (#422).")
	parser.add_argument("build", help="the repository's build of the sdk (its CMakeCache.txt)")
	parser.add_argument("--keep", metavar="FOLDER", help="build and run in this folder and keep it")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()
	keep = Path(args.keep).resolve() if args.keep else None
	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(f"ccr_way: {e}")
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
	project = sdk / "tests" / "ccr_way"
	try:
		h = read_header(project / "ccr_way_test.h", "CCR_WAY_")
	except ValueError as e:
		print(f"FAIL: {e}")
		return 1

	cmake = os.environ.get("CMAKE") or entries.get("CMAKE_COMMAND") or "cmake"
	base = keep if keep else Path(tempfile.mkdtemp(prefix="janus-ccrw-"))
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

		cue = base / "build" / "ccr_way.cue"
		if not cue.is_file():
			print(f"FAIL: {cue} was not built")
			return 1
		code, lines, stderr, record = run_disc(run, cue, base, "ccr_way", h["CCR_WAY_RECORD_OFFSET"],
			h["CCR_WAY_RECORD_WORDS"])
		if code not in (0, 1):
			print(f"FAIL: {run.kind} on {cue.name} (exit {code})\n" + "\n".join(lines) + f"\n{stderr[-2000:]}")
			return 1
		if record is None:
			print("FAIL: no vdp2-vram.bin in the dump")
			return 1
		if record[h["CCR_WAY_W_DONE"]] != h["CCR_WAY_DONE"]:
			print(f"FAIL: done: got 0x{record[h['CCR_WAY_W_DONE']]:08X}, expected 0x{h['CCR_WAY_DONE']:08X}")
			return 1

		failed = []
		limit = h["CCR_WAY_ENTRY_SKIP"] * h["CCR_WAY_LINE_BYTES"]
		size = record[h["CCR_WAY_W_SIZE"]]
		if size >= limit:
			failed.append(f"SIZE {size}")
		print(f"master CCR 0x{record[h['CCR_WAY_W_CCR']] & 0xFF:02X}; longest probe {size} bytes (under {limit}); "
			f"way {h['CCR_WAY_PREV']} before, {h['CCR_WAY_NEW']} new")
		for case in CASES:
			c = h[f"CCR_WAY_{case}"]
			cells = []
			for r, run_name in enumerate(RUNS):
				entry = record[h["CCR_WAY_W_READ"] + h["CCR_WAY_RUNS"] * c + r]
				w = way_of(h, entry)
				cells.append(f"{run_name} {'-' if w is None else w} (0x{entry:08X})")
				if w != h[f"CCR_WAY_{case}_{run_name.upper()}"]:
					failed.append(f"{case} {run_name}")
			print(f"{'control' if case in CONTROLS else 'measure':8} {case:9} " + "  ".join(cells))
		if failed:
			print("FAILED: " + ", ".join(failed))
			return 1
		print("PASS (every case as the console gave it)")
		return 0
	finally:
		if not keep:
			shutil.rmtree(base, ignore_errors=True)


if __name__ == "__main__":
	sys.exit(main())
