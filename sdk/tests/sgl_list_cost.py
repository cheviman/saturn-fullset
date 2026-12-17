#!/usr/bin/env python3
"""
Name:         sgl_list_cost.py
Description:  Prints what libsgl's list costs the master SH-2 (#579), from sgl_list_cost/cost.c's disc: the calls that
              put a command in the list, and slSynch's close and send of it. Its control, a loop whose cycles the
              SH7604's manual gives, must come out right.
Version:      0.2.1
Created:      08-12-2026
Modified:     16-12-2026 (0.2.1: frames counted from power on with the console drive's boot, #832),
              09-12-2026 (0.2.0: the runs stop on the program's last line, --sci-until, #621; the tree's Janus, #622)
Author:       Sebastian Toyos

Each row is the least of 8 passes, less the empty call's, with the code in the cache after the first pass (game2d's
cost.py's method). They are the emulator's cycles, as good as its model of the SH-2 and the bus is: //? the console
hasn't run it. The disc is built from this tree's sdk/ with the reference build's toolchain and options, as
sgl_list.py builds its own.

    py sdk/tests/sgl_list_cost.py <reference build of the sdk> [--keep FOLDER] [the emulator's options]
"""

import argparse
import os
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
PROJECT = HERE / "sgl_list_cost"

# The timer counts the SH-2's clock over 8 (CPU_FRT_CLOCK_DIV_8).
CLOCK_DIV = 8
# The boot, slInitSystem's warm-up, and 9 rows of 8 passes of a frame or two each.
FRAMES = 1980
# cost.c's last line, before it loops: the run stops at the end of the frame it went out in, FRAMES only the cap
# (#621).
LAST_LINE = "done"

CONTROL = "control"
NOTHING = "nothing"
# DT is 1 cycle and a taken BF 3, 1 not taken (SH7604 Hardware Manual); and what is around the loop, the call and the
# two accesses to the timer, in CONTROL_EXTRA at most (game2d's cost.py).
CONTROL_CYCLES = 4000 * 4 - 2
CONTROL_EXTRA = 150
ROWS = [CONTROL, NOTHING, "slSetSprite", "slDispSprite4P", "slDispSpriteHV angle 0", "slPutPolygon a cube",
	"close 32 sprites and a cube", "close 256 sprites and a cube", "send 32 sprites and a cube"]


def main():
	sys.path.insert(0, str(HERE))
	import buildlog
	import buildtree
	import framecheck
	import sci_project
	from sci_out import parse_sci_out, read_cache

	parser = argparse.ArgumentParser(description="Print the cost of libsgl's list.")
	parser.add_argument("reference", help="the reference build of the sdk")
	parser.add_argument("--keep", help="work in this folder and keep it")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()
	run = framecheck.resolve_run(args)
	print(f"emulator: {run}")
	if run.kind != "native":
		print("sgl_list_cost.py: --sci-out is the native emulator's (chevoz_headless, #149)")
		return 1

	folder = Path(args.keep).resolve() if args.keep else Path(tempfile.mkdtemp(prefix="sgl-list-cost-"))
	folder.mkdir(parents=True, exist_ok=True)
	try:
		entries = read_cache(Path(args.reference).resolve() / "CMakeCache.txt")
		cmake = os.environ.get("CMAKE") or entries.get("CMAKE_COMMAND") or "cmake"
		configure = [cmake, "-S", str(PROJECT), "-B", str(folder / "build"), "-G", entries["CMAKE_GENERATOR"],
			"--toolchain", entries["CMAKE_TOOLCHAIN_FILE"],
			f"-DSATURN_SDK={Path(entries['CMAKE_HOME_DIRECTORY']).as_posix()}",
			"-DSATURN_BUILD_SAMPLES=OFF", "-DSATURN_BUILD_TESTS=OFF"]
		for name in ("CMAKE_MAKE_PROGRAM", "CMAKE_BUILD_TYPE", "SATURN_HOST_TOOLS", "SATURN_TOOLCHAIN", "LIBYAUL_IP_DIR"):
			if entries.get(name):
				configure.append(f"-D{name}={entries[name]}")
		# The reference tree's Janus, built once per tree, unless these options change it (#622).
		configure += buildtree.janus_args(entries["CMAKE_CACHEFILE_DIR"], configure)
		for cmd in (configure, [cmake, "--build", str(folder / "build")]):
			r = subprocess.run(cmd, capture_output=True, text=True)
			if r.returncode:
				print(buildlog.command_failure(cmd, r))
				return 1

		out = folder / "sci-cost.txt"
		r = subprocess.run([str(run.path), str(folder / "build" / "sgl_list_cost.cue"), str(FRAMES), run.bios,
			"--sci-out", str(out), *sci_project.until_args(run, LAST_LINE)], capture_output=True, text=True)
		if r.returncode or not out.is_file():
			print(f"FAIL the emulator ended with code {r.returncode}\n{r.stderr[-1000:]}")
			return 1
		text = bytes(byte for (_f, cpu, _c, byte) in parse_sci_out(out) if cpu == "master").decode("ascii", "replace")
		found = {int(m.group(1)): (int(m.group(2)), int(m.group(3)), m.group(4))
			for m in re.finditer(r"^COST (\d+) (\d+) (\d+) (.+)$", text, re.M)}
		if sorted(found) != list(range(len(ROWS))) or [found[k][2] for k in sorted(found)] != ROWS:
			print(f"FAIL no results, or not cost.c's rows: {sorted(found)}\n{text[-1000:]}")
			return 1
		cycles = {name: found[k][0] * CLOCK_DIV / found[k][1] for k, name in enumerate(ROWS)}
		if not CONTROL_CYCLES - CLOCK_DIV <= cycles[CONTROL] <= CONTROL_CYCLES + CONTROL_EXTRA:
			print(f"FAIL {CONTROL}: {cycles[CONTROL]:.0f} cycles, expected {CONTROL_CYCLES}, and up to {CONTROL_EXTRA} "
				"around it")
			return 1
		print(f"ok   {CONTROL}: {cycles[CONTROL]:.0f} cycles, {CONTROL_CYCLES} of them the loop's")
		for name in ROWS[2:]:
			print(f"     {name:36s} {cycles[name] - cycles[NOTHING]:8.0f}")
		return 0
	finally:
		if not args.keep:
			shutil.rmtree(folder, ignore_errors=True)


if __name__ == "__main__":
	sys.exit(main())
