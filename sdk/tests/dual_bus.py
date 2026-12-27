#!/usr/bin/env python3
"""
Name:         dual_bus.py
Description:  Builds sdk/tests/dual_bus (cheviman/saturn-chevoz#307, #127), runs its disc on the native emulator and
              prints its three tables. The disc is there to be asked of the console: only the figures bus_timing
              already has from it are checked here; the rest are printed as what the emulator gives.
Version:      0.1.0
Created:      27-12-2026
Modified:     27-12-2026
Author:       Sebastian Toyos

The controls are bus_timing's console figures (CONSOLE there), with its tolerances (5% for the pairs, which #307's two
misses are within: it asks 1%). The build is configured from the reference's CMakeCache.txt, as
bus_timing.py does it.

    py sdk/tests/dual_bus.py <repository's build of the sdk> [--keep FOLDER] [emulator options]
    py sdk/tests/dual_bus.py --cue <dual_bus.cue> [--keep FOLDER] [emulator options]
"""

import argparse
import os
import subprocess
import sys
import tempfile
from fractions import Fraction
from pathlib import Path

import buildlog
import buildtree
import bus_timing
import framecheck
import frt_perf

# The disc measures in well under a second; the frames are bus_timing's, which cover the boot.
FRAMES = bus_timing.FRAMES

# (table, row, column) of each control and the case or pair of bus_timing whose console figure it is, with what turns
# that figure into the table's: an iteration of the NOP kernel is 4 states and 8 times the figure.
CONTROLS = [
	("space", 0, 0, "HWRAM_RL", False),
	("space", 0, 1, "dual S_HWRAM_RL", False),
	("space", 0, 2, "dual M_HWRAM_RL_S_HWRAM_RL", False),
	("space", 0, 3, "dual S_HWRAM_RL_M_HWRAM_RL", False),
	("loop", 0, 0, "NOPS_CT", True),
	("loop", 0, 1, "dual S_NOPS_CT", True),
	("loop", 0, 2, "dual S_NOPS_CT_M_HWRAM_RL", True),
	("loop", 0, 3, "dual M_HWRAM_RL_S_NOPS_CT", False),
]


def build(reference, base):
	cache = Path(reference).resolve() / "CMakeCache.txt"
	entries = frt_perf.read_cache(cache)
	sdk = Path(entries["CMAKE_HOME_DIRECTORY"])
	cmake = os.environ.get("CMAKE") or entries.get("CMAKE_COMMAND") or "cmake"
	configure = [cmake, "-S", str(sdk / "tests" / "dual_bus"), "-B", str(base / "build"),
		"-G", entries["CMAKE_GENERATOR"], "--toolchain", entries["CMAKE_TOOLCHAIN_FILE"],
		f"-DSATURN_SDK={sdk.as_posix()}", "-DSATURN_BUILD_SAMPLES=OFF", "-DSATURN_BUILD_TESTS=OFF"]
	for name in ("CMAKE_MAKE_PROGRAM", "CMAKE_BUILD_TYPE", "SATURN_HOST_TOOLS", "SATURN_TOOLCHAIN", "LIBYAUL_IP_DIR"):
		if entries.get(name):
			configure.append(f"-D{name}={entries[name]}")
	configure += buildtree.janus_args(entries["CMAKE_CACHEFILE_DIR"], configure)
	for cmd in (configure, [cmake, "--build", str(base / "build"), "--target", "dual_bus_disc"]):
		r = subprocess.run(cmd, capture_output=True, text=True)
		if r.returncode:
			sys.exit(buildlog.command_failure(cmd, r))
	return base / "build" / "dual_bus.cue"


def main():
	parser = argparse.ArgumentParser(description="The dual bus disc (cheviman/saturn-chevoz#307, #127).")
	parser.add_argument("build", nargs="?", help="the repository's build of the sdk (its CMakeCache.txt)")
	parser.add_argument("--cue", help="a disc already built, instead of building it")
	parser.add_argument("--keep", metavar="FOLDER", help="build and run in this folder and keep it")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()
	if not args.cue and not args.build:
		parser.error("the sdk's build, or --cue")
	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(f"dual_bus: {e}")
		return 2
	print(f"emulator: {run}")

	here = Path(__file__).resolve().parent / "dual_bus"
	# The header's numbers, and bus_timing's that it takes them from.
	h, _, _ = bus_timing.read_header(here.parent / "bus_timing" / "bus_timing_test.h")
	record_words = 6 * 5 + 11 * 4 + 5 * 4 + 3 * 6 + 2
	tables = [("space", 5, 6), ("loop", 11, 4), ("both", 5, 4), ("job", 3, 6)]

	base = Path(args.keep).resolve() if args.keep else Path(tempfile.mkdtemp(prefix="janus-dualbus-"))
	base.mkdir(parents=True, exist_ok=True)
	cue = Path(args.cue).resolve() if args.cue else build(args.build, base)
	frt_perf.FRAMES = FRAMES
	code, lines, stderr, record = frt_perf.run_case(run, cue, base, "main", [], 0x5C000, record_words)
	if record is None or record[-1] != 0x44425553:
		print(f"FAIL: the disc wrote no record (exit {code})\n" + "\n".join(lines) + f"\n{stderr[-2000:]}")
		return 1

	figures = {}
	at = 0
	for name, rows, columns in tables:
		print(f"{name}:")
		figures[name] = []
		for r in range(rows):
			row = [(w - (1 << 32) if w & 0x80000000 else w) / 100 for w in record[at:at + columns]]
			figures[name].append(row)
			print("\t" + str(r) + "".join(f"{v:10.2f}" for v in row))
			at += columns
	failed = record[at] != 0
	print(f"{'FAIL' if failed else 'ok'}: pairs whose aggressor ended first: {record[at]}")

	for table, r, c, key, iteration in CONTROLS:
		v = figures[table][r][c]
		console = Fraction(bus_timing.CONSOLE[key], 100)
		if iteration:
			console = h["BT_FRAME_STATES"] + h["BT_K_ACCESSES"] * console
		tolerance = bus_timing.DUAL_TOLERANCE if key.startswith("dual") else bus_timing.TOLERANCE
		slack = console * tolerance + bus_timing.TICKS_EACH_WAY * Fraction(8, 256)
		ok = abs(Fraction(round(v * 100), 100) - console) <= slack
		failed |= not ok
		print(f"{'ok' if ok else 'FAIL'}: {key}: measured {v:.2f} console {float(console):.2f}")
	return 1 if failed else 0


if __name__ == "__main__":
	sys.exit(main())
