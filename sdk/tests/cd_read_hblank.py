"""
Name:         cd_read_hblank.py
Description:  What a background read's ticks hold an H-blank-in handler (#996), on the native emulator: builds
              sdk/tests/cd_read_hblank from a reference build of the sdk, runs its two discs with --sci-out and checks
              that no line's interrupt is lost during a read, whoever copies its sectors, and that none is with no read;
              and that the control, whose ticks run at VBLANK-OUT's level, loses some.
Version:      0.1.0
Created:      24-12-2026
Modified:     24-12-2026
Author:       Sebastian Toyos

The reference is the VDP2's: a line is 1,708 of the CPU's cycles, and a handler that comes a line late or more has lost
one. The native charges the A-bus nothing (cheviman/saturn-chevoz#268): the delays are longer on a console.

    py sdk/tests/cd_read_hblank.py reference [--keep FOLDER] [emulator options]
"""

import argparse
import sys
from pathlib import Path

import framecheck
import sci_project

PROJECT = "cd_read_hblank"
DISC = "cd_read_hblank"
CONTROL = "cd_read_hblank_old"
# SDK discs reach their program around frame 855 with the US BIOS; the four parts take some 420 fields.
FRAMES = 2400
# The program's last line on the SCI: the runs stop at the end of the frame it went out in (#621).
LAST_LINE = "done"
# A line of the 320 dots modes: 427 dots of 4 of the CPU's cycles.
LINE_CYCLES = 427 * 4
# main.c's READ_SECTORS
SECTORS = 200


def parts(lines):
	"""Each part's (lines, lost, worst, late, sectors)."""
	names = ("none", "dmac", "cpu")
	return {f[0]: [int(n) for n in f[1:]] for f in (line.split() for line in lines) if len(f) == 6 and f[0] in names}


def says(name, part):
	calls, lost, worst, late, sectors = part
	return (f"{name}: {calls} lines, {lost} lost, the worst {worst} cycles late, {late} past a quarter of a line; "
		f"{sectors} sectors read")


def check(lines):
	"""(what, problem or None) for each thing checked in the library disc's lines."""
	got = parts(lines)
	results = []
	for name, sectors in (("none", 0), ("dmac", SECTORS), ("cpu", SECTORS)):
		if name not in got:
			results.append((name, "its line is missing"))
			continue
		part = got[name]
		right = part[0] > 0 and part[1] == 0 and part[2] < LINE_CYCLES and part[4] == sectors
		results.append((says(name, part), None if right else f"not every line on its own, and {sectors} sectors"))
	return results


def check_control(lines):
	"""The same for the control: with no read it loses none, and during one it does."""
	got = parts(lines)
	results = []
	for name, loses in (("none", False), ("dmac", True)):
		if name not in got:
			results.append((f"control {name}", "its line is missing"))
			continue
		right = (got[name][1] > 0) == loses
		results.append((f"control {says(name, got[name])}", None if right else "the control saw nothing"
			if loses else "lines lost with no read"))
	return results


def main():
	parser = argparse.ArgumentParser(description="A background read's ticks and an H-blank-in handler (#996).")
	parser.add_argument("reference", help="the reference build of the sdk (its CMakeCache.txt)")
	parser.add_argument("--keep", metavar="FOLDER", help="run in this folder and keep it")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()

	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(f"cd_read_hblank.py: {e}")
		return 2
	print(f"emulator: {run}")
	if run.kind != "native":
		print("cd_read_hblank.py: --sci-out is the native emulator's (chevoz_headless, #149)", file=sys.stderr)
		return 2

	base = sci_project.folder(args.keep, "janus-cd_read_hblank-")
	try:
		_sdk, entries = sci_project.sdk_folder(args.reference)
		sci_project.build(entries, Path(__file__).resolve().parent / PROJECT, base)

		lines = sci_project.run_disc(run, base, DISC, FRAMES, until=LAST_LINE)
		results = check(lines)
		if LAST_LINE not in lines:
			results.append((DISC, "it did not reach its end\n" + "\n".join(lines[-10:])))
		results += check_control(sci_project.run_disc(run, base, CONTROL, FRAMES, until=LAST_LINE))

		failed = 0
		for what, problem in results:
			if problem:
				failed += 1
				print(f"FAIL {what}: {problem}")
			else:
				print(f"ok   {what}")
		if failed:
			print(f"FAIL {failed} checks")
			return 1
		print("ok")
		return 0
	except sci_project.ProjectError as e:
		print(e)
		return 1
	finally:
		sci_project.remove(args.keep, base)


if __name__ == "__main__":
	sys.exit(main())
