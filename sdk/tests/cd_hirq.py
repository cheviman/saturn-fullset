#!/usr/bin/env python3
"""
Name:         cd_hirq.py
Description:  Whether the CD block's calls lose a flag of HIRQ that goes up while they clear theirs (#956), on the
              native emulator: builds sdk/tests/cd_hirq, runs its disc and compares the times it saw SCDQ go up with
              nothing done, while the library clears flags, and while they are cleared the library's old way, which must
              lose some.
Version:      0.1.0
Created:      21-12-2026
Modified:     21-12-2026
Author:       Sebastian Toyos

The reference is the drive's own pace, counted in the same run with nothing done. The windows are the same fields long
and start anywhere between two flags, so two that lose nothing may differ by 1.

    py sdk/tests/cd_hirq.py <repository's build of the sdk> [--keep <folder>]
        [--emulator native|PATH] [--config INI] [--bios us|eur|jp|PATH] [--bios-dir DIR]
"""

import argparse
import sys
from pathlib import Path

import framecheck
import sci_project

# The program's 720 fields and its text, from its start near frame 855.
FRAMES = 2000
LAST_LINE = "cd_hirq: end"
# What two windows of the same length may differ by.
EDGE = 1
# The fewest flags a window has to have, for a lost one to show: the native gives one a field with the drive paused.
WINDOW_MIN = 150


def numbers(lines, name):
	"""The numbers of the line that starts with name. Raises ValueError."""
	for line in lines:
		words = line.split()
		if words and words[0] == name:
			return [int(w) for w in words[1:]]
	raise ValueError(f"no line {name!r}")


def main():
	parser = argparse.ArgumentParser(description="HIRQ's flags under the CD block's commands (#956).")
	parser.add_argument("build", help="the repository's build of the sdk (its CMakeCache.txt)")
	parser.add_argument("--keep", metavar="FOLDER", help="build and run in this folder and keep it")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()
	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(f"cd_hirq: {e}")
		return 2
	print(f"emulator: {run}")
	if run.kind != "native":
		print("cd_hirq: --sci-out is the native emulator's (chevoz_headless, #149)", file=sys.stderr)
		return 2

	base = sci_project.folder(args.keep, "janus-cd-hirq-")
	try:
		sdk, entries = sci_project.sdk_folder(args.build)
		sci_project.build(entries, sdk / "tests" / "cd_hirq", base)
		lines = sci_project.run_disc(run, base, "cd_hirq", FRAMES, until=LAST_LINE)
		(none,) = numbers(lines, "none")
		library, calls, sent = numbers(lines, "library")
		(control,) = numbers(lines, "control")
	except (sci_project.ProjectError, ValueError) as e:
		print(e)
		return 1
	finally:
		sci_project.remove(args.keep, base)

	print(f"SCDQ seen: {none} with nothing done, {library} while the library cleared its flags {calls} times")
	print(f"control: {control} while they were cleared by a read and a write")
	failed = []
	if none < WINDOW_MIN:
		failed.append(f"SCDQ came {none} times, under {WINDOW_MIN}: nothing to lose")
	if calls == 0 or sent != 0:
		failed.append(f"{sent} of the library's {calls} Plays were sent, and all had to be refused")
	if abs(none - library) > EDGE:
		failed.append(f"the library lost {none - library} flags")
	if none - control <= EDGE:
		failed.append("the control lost none: the test can't see a lost flag")
	for line in failed:
		print(f"FAIL: {line}")
	print("cd_hirq: " + ("failed" if failed else "passed"))
	return 1 if failed else 0


if __name__ == "__main__":
	sys.exit(main())
