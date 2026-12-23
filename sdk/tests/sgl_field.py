#!/usr/bin/env python3
"""
Name:         sgl_field.py
Description:  A field's length in the modes slInitSystem leaves (#269), on the native emulator: builds
              sdk/tests/sgl_field, runs its three discs and checks the samples and the cycles each one counts
Version:      0.2.0
Created:      23-12-2026
Modified:     23-12-2026 (0.2.0: the console's figures, 262.5 lines a field in TV_704x480)
Author:       Sebastian Toyos

What is checked is the console's answer (a US Model 2 with the SAROO, 23-12-2026, a photo of each disc), within WINDOW:
263 lines a field in TV_320x224 and 262.5 in TV_704x480, which is interlaced. The native gives 263 there too: a known
fault, cheviman/saturn-chevoz#334, told apart from any other answer. The control, 352 dots on the 320 family's clock,
must read 1820 / 1708 of the samples; it ran on the native only.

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

# The console's: 263 lines of 1708 cycles, and 262.5 of 1820
SAMPLES = 221135
CYCLES_320 = 449204
SAMPLES_INTERLACED = 220715
CYCLES_INTERLACED = 477750
# 263 lines of 1820 cycles (sdk/tests/field_length, #197)
CYCLES_352 = 478660
# 0.05 %: the timer's requests and the V-blanks are each seen within a pass of the loop
WINDOW = 0.0005

# Disc: the samples and the cycles it must read
DISCS = {
	"224": (SAMPLES, CYCLES_320),
	"704": (SAMPLES_INTERLACED, CYCLES_INTERLACED),
	"control": (SAMPLES * CYCLES_352 / CYCLES_320, CYCLES_352),
}
# Disc: what a known fault of the native reads instead, and its issue
KNOWN = {"704": ((SAMPLES, CYCLES_352), "cheviman/saturn-chevoz#334")}


def near(values, wanted):
	return all(abs(value - want) <= want * WINDOW for value, want in zip(values, wanted))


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
		known, issue = KNOWN.get(name, (None, None))
		if near(values, wanted):
			verdict = "ok   "
		elif known is not None and near(values, known):
			verdict = f"known ({issue}) "
		else:
			verdict = "FAIL "
			failed += 1
		print(f"{verdict}{name}: {values[0]} samples in 300 fields ({wanted[0]:.0f} wanted), "
			f"{values[1]} cycles a field ({wanted[1]} wanted)")
	print("sgl_field: " + (f"{failed} failed" if failed else "passed"))
	return 1 if failed else 0


if __name__ == "__main__":
	sys.exit(main())
