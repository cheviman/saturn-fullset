#!/usr/bin/env python3
"""
Name:         sgl_field.py
Description:  A field's length in the modes slInitSystem leaves (#269), on the native emulator: builds
              sdk/tests/sgl_field, runs its three discs and checks the samples and the cycles each one counts
Version:      0.1.0
Created:      23-12-2026
Modified:     23-12-2026
Author:       Sebastian Toyos

The discs are for the console, which shows the same figures. What is checked here: the 224 and 704 discs count the
samples of 300 fields sgl_system.py takes from the native's --audio (221,141), within WINDOW, and the cycles a field
that sdk/tests/field_length measured on the console for each family (#197). The control, 352 dots on the 320 family's
clock, must read 1820 / 1708 of the samples.

    py sdk/tests/sgl_field.py <repository's build of the sdk> [--keep <folder>] [the emulator's options]
"""

import argparse
import concurrent.futures
import re
import sys

import framecheck
import sci_project

# The program starts near frame 855 and measures 600 fields; the run stops on its line
FRAMES = 1800
LINE_START = "sgl_field "
LINE = re.compile(r"^sgl_field (\w+) samples=(\d+) cycles=(\d+) requests=(\d+)$")

SAMPLES = 221141
CYCLES_320 = 449204
CYCLES_352 = 478660
# 0.05 %: the timer's requests and the V-blanks are each seen within a pass of the loop
WINDOW = 0.0005

# Disc: the samples and the cycles it must read
DISCS = {
	"224": (SAMPLES, CYCLES_320),
	"704": (SAMPLES, CYCLES_352),
	"control": (SAMPLES * CYCLES_352 / CYCLES_320, CYCLES_352),
}


def main():
	parser = argparse.ArgumentParser(description="A field's length in slInitSystem's modes (#269).")
	parser.add_argument("build", help="the repository's build of the sdk (its CMakeCache.txt)")
	parser.add_argument("--keep", metavar="FOLDER", help="build and run in this folder and keep it")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()

	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(f"sgl_field: {e}")
		return 2
	if run.kind != "native":
		print("sgl_field: --sci-out is the native emulator's", file=sys.stderr)
		return 2

	def disc_run(name):
		return sci_project.run_disc(run, base, f"sgl_field_{name}", FRAMES, until=sci_project.Prefix(LINE_START))

	base = None
	try:
		sdk, entries = sci_project.sdk_folder(args.build)
		base = sci_project.folder(args.keep, "janus-sgl-field-")
		sci_project.build(entries, sdk / "tests" / "sgl_field", base)
		with concurrent.futures.ThreadPoolExecutor(len(DISCS)) as pool:
			runs = dict(zip(DISCS, pool.map(disc_run, DISCS)))
	except sci_project.ProjectError as e:
		print(e)
		return 1
	finally:
		if base is not None:
			sci_project.remove(args.keep, base)

	failed = 0
	for name, wanted in DISCS.items():
		got = [m for m in map(LINE.match, runs[name]) if m is not None and m.group(1) == name]
		if len(got) != 1:
			print(f"FAIL {name}: {len(got)} lines, one wanted")
			failed += 1
			continue
		values = (int(got[0].group(2)), int(got[0].group(3)))
		ok = all(abs(value - want) <= want * WINDOW for value, want in zip(values, wanted))
		failed += not ok
		print(f"{'ok  ' if ok else 'FAIL'} {name}: {values[0]} samples in 300 fields ({wanted[0]:.0f} wanted), "
			f"{values[1]} cycles a field ({wanted[1]} wanted)")
	print("sgl_field: " + (f"{failed} failed" if failed else "passed"))
	return 1 if failed else 0


if __name__ == "__main__":
	sys.exit(main())
