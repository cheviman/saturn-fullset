#!/usr/bin/env python3
"""
Name:         scsp_410.py
Description:  Builds sdk/tests/scsp_410 (cheviman/saturn-chevoz#202), runs it in the native emulator and checks that
              every step ran. --build-only leaves the disc for the console.
Version:      0.1.0
Created:      26-12-2026
Modified:     26-12-2026
Author:       Sebastian Toyos

The native doesn't stop at any step and reads 0 back: its figures, not expected values. The console stopped at a 68000
write of FFFF, so what this disc asks is which step stops it. Its control is $40A, $40C and $40E, which that run
wrote with FFFF and went on.

    py sdk/tests/scsp_410.py <repository's build of the sdk> [--build-only] --keep <folder>
"""

import argparse
import sys

import framecheck
import sci_project

# 124 steps, those of $410 20 fields each, after the BIOS and the program's start.
RUN_FRAMES = 2600
# Four registers of 31 steps.
STEPS = 4 * 31


def main():
	parser = argparse.ArgumentParser(description="The $410 disc (cheviman/saturn-chevoz#202).")
	parser.add_argument("build", help="the repository's build of the sdk (its CMakeCache.txt)")
	parser.add_argument("--build-only", action="store_true", help="build the disc and stop, for the console")
	parser.add_argument("--keep", metavar="FOLDER", help="build and run in this folder and keep it")
	parser.add_argument("--frames", type=int, default=RUN_FRAMES)
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()

	base = sci_project.folder(args.keep, "janus-scsp-410-")
	try:
		sdk, entries = sci_project.sdk_folder(args.build)
		sci_project.build(entries, sdk / "tests" / "scsp_410", base)
		if args.build_only:
			print(base / "build" / "scsp_410.cue")
			return 0
		run = framecheck.resolve_run(args)
		print(f"emulator: {run}")
		lines = sci_project.run_disc(run, base, "scsp_410", args.frames, until=sci_project.Prefix("s410: end"))
	except (sci_project.ProjectError, ValueError) as e:
		print(e)
		return 1
	finally:
		sci_project.remove(args.keep, base)
	reads = [line.split() for line in lines if line.startswith("s410: ") and " read " in line and "after" not in line]
	for line in lines:
		if line.startswith(("s410: stop", "s410: end")):
			print(line)
	other = [f"{r[1]} {r[2]} read {r[4]}" for r in reads if r[4] != "0000"]
	print(f"{len(reads)} of {STEPS} steps; read other than 0: {', '.join(other) or 'none'}")
	ok = len(reads) == STEPS and any(line.startswith("s410: end") for line in lines)
	print("scsp_410: " + ("OK, every step ran" if ok else "FAIL"))
	return 0 if ok else 1


if __name__ == "__main__":
	sys.exit(main())
