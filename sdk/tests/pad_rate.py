#!/usr/bin/env python3
"""
Name:         pad_rate.py
Description:  The pads' readings at one field a frame (#423), on the native emulator: builds sdk/tests/pad_rate and
              runs its disc, which must have a new reading every field, and its control, which can't
Version:      0.1.0
Created:      23-12-2026
Modified:     23-12-2026
Author:       Sebastian Toyos

The disc is for the console, which shows the same figures. Before #423 every other field had one. The control waits a
field more each frame: half the readings.

    py sdk/tests/pad_rate.py <repository's build of the sdk> [--keep <folder>] [the emulator's options]
"""

import argparse
import concurrent.futures
import re
import sys

import framecheck
import sci_project

# The program starts near frame 855 and measures 600 fields after 60; the run stops on its line
FRAMES = 2200
LINE_START = "pad_rate "
LINE = re.compile(r"^pad_rate fields=(\d+) frames=(\d+) readings=(\d+)$")
FIELDS = 600
# What a run may lack at its two ends (main.c's ENDS)
ENDS = 1
# Disc: the fields each of its frames takes
DISCS = {"pad_rate": 1, "pad_rate_control": 2}


def main():
	parser = argparse.ArgumentParser(description="The pads' readings at one field a frame (#423).")
	parser.add_argument("build", help="the repository's build of the sdk (its CMakeCache.txt)")
	parser.add_argument("--keep", metavar="FOLDER", help="build and run in this folder and keep it")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()

	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(f"pad_rate: {e}")
		return 2
	if run.kind != "native":
		print("pad_rate: --sci-out is the native emulator's", file=sys.stderr)
		return 2

	def disc_run(name):
		return sci_project.run_disc(run, base, name, FRAMES, until=sci_project.Prefix(LINE_START))

	base = None
	try:
		sdk, entries = sci_project.sdk_folder(args.build)
		base = sci_project.folder(args.keep, "janus-pad-rate-")
		sci_project.build(entries, sdk / "tests" / "pad_rate", base)
		with concurrent.futures.ThreadPoolExecutor(len(DISCS)) as pool:
			runs = dict(zip(DISCS, pool.map(disc_run, DISCS)))
	except sci_project.ProjectError as e:
		print(e)
		return 1
	finally:
		if base is not None:
			sci_project.remove(args.keep, base)

	failed = 0
	for name, step in DISCS.items():
		got = [m for m in map(LINE.match, runs[name]) if m is not None]
		if len(got) != 1:
			print(f"FAIL {name}: {len(got)} lines, one wanted")
			failed += 1
			continue
		fields, frames, readings = (int(value) for value in got[0].groups())
		ok = fields >= FIELDS and all(abs(value * step - fields) <= ENDS * step for value in (frames, readings))
		failed += not ok
		print(f"{'ok  ' if ok else 'FAIL'} {name}: {fields} fields, {frames} frames, {readings} readings "
			f"(one every {step} wanted)")
	print("pad_rate: " + (f"{failed} failed" if failed else "passed"))
	return 1 if failed else 0


if __name__ == "__main__":
	sys.exit(main())
