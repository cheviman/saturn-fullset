"""
Name:         cd_lid.py
Description:  The lid opened or the disc taken out (#1205), on the native emulator: builds
              sdk/tests/cd_lid from a reference build of the sdk and runs its discs. The disc is taken out of a program
              that isn't reading and of one that is, and both see it within a second; the disc that stays never does;
              and the control without the report's test takes a command's answer for a report.
Version:      0.1.0
Created:      29-12-2026
Modified:     29-12-2026
Author:       Sebastian Toyos

The lid is opened by the program, with the CD block's Open Tray (05H), which chevoz carries out as one opened by hand.

    py sdk/tests/cd_lid.py reference [--keep FOLDER] [emulator options]
"""

import argparse
import sys
from pathlib import Path

import framecheck
import sci_project

PROJECT = "cd_lid"
# SDK discs reach their program around frame 855 with the US BIOS; STAY watches 1,320 fields after it.
FRAMES = 2600
# The programs' last line on the SCI: the runs stop at the end of the frame it went out in (#621).
LAST_LINE = "done"
# A second at 60 Hz, and CD_STATUS_OPEN and CD_STATUS_NO_DISC.
SEEN_FIELDS = 60
GONE = (6, 7)
# CD_STATUS_PAUSE and CD_READ_STATE_READING.
PAUSE, READING = 1, 2
# main.c's ANSWERS.
ANSWERS = 5


def fields(lines, word):
	"""The numbers of each line that starts with word."""
	return [tuple(int(n) for n in line.split()[1:]) for line in lines
		if line.startswith(word + " ") and line.split()[1].isdigit()]


def check_looks(disc, lines, count):
	"""The looks before the tray opens: none says the lid is open or there is no disc."""
	got = fields(lines, "looks")
	if len(got) != count:
		return [(f"{disc}: looks lines", f"{len(got)}, not {count}")]
	lost = sum(look[2] for look in got)
	return [(f"{disc}: looks {got}, lost {lost}", None if lost == 0 else "a disc that stays was seen gone")]


def check_taken(disc, lines, reading):
	results = []
	answer, report = fields(lines, "answer"), fields(lines, "report")
	results.append((f"{disc}: answers told apart {answer}", None if answer == [(ANSWERS, ANSWERS)] else "not all"))
	results.append((f"{disc}: report {report}", None if report == [(PAUSE, 0)] else "not a paused drive's report"))
	results += check_looks(disc, lines, 1)
	opened = fields(lines, "open")
	if reading:
		ok = len(opened) == 1 and opened[0][0] > 0 and opened[0][1] == READING
		results.append((f"{disc}: at the opening, bytes and state {opened}", None if ok else "not a read under way"))
	seen = fields(lines, "seen")
	ok = len(seen) == 1 and seen[0][0] <= SEEN_FIELDS and seen[0][1] in GONE
	results.append((f"{disc}: seen, fields and status {seen}", None if ok else f"not within {SEEN_FIELDS} fields"))
	return results


def check_stay(lines):
	results = check_looks("cd_lid_stay", lines, 3)
	reads = fields(lines, "reads")
	ok = len(reads) == 1 and reads[0][0] > 0 and reads[0][1] == 0
	results.append((f"cd_lid_stay: reads done and failed {reads}", None if ok else "the reads didn't go on"))
	return results


def check_naive(lines):
	answer = fields(lines, "answer")
	ok = answer == [(0, ANSWERS)]
	return [(f"cd_lid_naive (control): answers told apart {answer}", None if ok else "the control tells them too")]


def main():
	parser = argparse.ArgumentParser(description="The lid opened or the disc taken out (#1205).")
	parser.add_argument("reference", help="the reference build of the sdk (its CMakeCache.txt)")
	parser.add_argument("--keep", metavar="FOLDER", help="run in this folder and keep it")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()

	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(f"cd_lid.py: {e}")
		return 2
	print(f"emulator: {run}")
	if run.kind != "native":
		print("cd_lid.py: --sci-out is the native emulator's (chevoz_headless, #149)", file=sys.stderr)
		return 2

	base = sci_project.folder(args.keep, "janus-cd_lid-")
	try:
		_sdk, entries = sci_project.sdk_folder(args.reference)
		sci_project.build(entries, Path(__file__).resolve().parent / PROJECT, base)

		results = []
		for disc in ("cd_lid_idle", "cd_lid_read", "cd_lid_stay", "cd_lid_naive"):
			lines = sci_project.run_disc(run, base, disc, FRAMES, until=LAST_LINE)
			print(f"info {disc}: " + " | ".join(line for line in lines if line))
			if LAST_LINE not in lines:
				results.append((disc, "it did not reach its end"))
			if disc == "cd_lid_stay":
				results += check_stay(lines)
			elif disc == "cd_lid_naive":
				results += check_naive(lines)
			else:
				results += check_taken(disc, lines, disc == "cd_lid_read")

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
