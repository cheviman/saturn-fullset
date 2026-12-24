"""
Name:         notify_lost.py
Description:  A notification between the two SH-2 that is lost (#992), on the native emulator: builds
              sdk/tests/notify_lost from a reference build of the sdk, runs its two discs with --sci-out and checks
              that cpu_jobs_job_wait() returns, with the job done, when the notification's flag is cleared by hand on
              either side; and that the control, with the waits of before, stays there until the disc ends them.
Version:      0.1.0
Created:      24-12-2026
Modified:     24-12-2026
Author:       Sebastian Toyos

The reference for the probes of FTCSR is the SH7604 hardware manual, 11.2.5, p. 301: ICF is cleared by writing 0 after
reading it as 1. So a notification between a read as 0 and the write back stays (the lines "window" and "sweep": none
lost, with some of the sweep's inside the window), and one read as 1 and written 0 goes ("clear", their control). What
a second notification leaves when the flag is already 1 and read (the line "again") the manual doesn't say, and the
native's answer is only printed: //? the console's is what the disc is for.

    py sdk/tests/notify_lost.py reference [--keep FOLDER] [emulator options]
"""

import argparse
import sys
from pathlib import Path

import framecheck
import sci_project

PROJECT = "notify_lost"
DISC = "notify_lost"
CONTROL = "notify_lost_old"
# SDK discs reach their program around frame 855 with the US BIOS; the control's two rescues take 10 fields each.
FRAMES = 1800
# The program's last line on the SCI: the runs stop at the end of the frame it went out in (#621).
LAST_LINE = "done"


def read_lines(lines):
	"""The program's lines as a dict of name to numbers."""
	entries = {}
	for line in lines:
		fields = line.split()
		if len(fields) > 1 and all(f.isdigit() for f in fields[1:]):
			entries[fields[0]] = [int(f) for f in fields[1:]]
	return entries


def check(entries, control):
	"""(what, problem or None) for each thing checked in one disc's lines."""
	disc = "control" if control else "library"
	results = []
	for name, what in (("master", "the slave's notification of a job done, lost"),
			("slave", "the master's notification of a job handed, lost")):
		got = entries.get(name)
		if got is None:
			results.append((f"{disc}: {what}", "its line is missing"))
			continue
		rescued, ran = got
		says = f"the wait {'had to be ended' if rescued else 'ended by itself'}, the job {'done' if ran else 'not done'}"
		if control:
			problem = None if rescued == 1 else f"{says}: the control saw nothing lost"
		else:
			problem = None if (rescued, ran) == (0, 1) else says
		results.append((f"{disc}: {what}: {says}", problem))

	kept, of = entries.get("clear", (None, 0))
	results.append((f"{disc}: a flag read as 1 is cleared by a 0: {kept} of {of} kept", None if kept == 0 and of else "not cleared"))
	lost, of = entries.get("window", (None, 0))
	results.append((f"{disc}: a notification after a read as 0 stays: {lost} of {of} lost", None if lost == 0 and of else "lost"))
	lost, before, inside, after = entries.get("sweep", (None, 0, 0, 0))
	says = f"{lost} lost, {before} before the window, {inside} inside, {after} after"
	results.append((f"{disc}: the slave's across the window: {says}",
		None if lost == 0 and before and inside and after else "one lost, or not on every side of the window"))
	if "again" in entries:
		print(f"info {disc}: a second one with the flag at 1 and read: {entries['again'][0]} of {entries['again'][1]} lost //?")
	return results


def main():
	parser = argparse.ArgumentParser(description="A notification between the two SH-2 that is lost (#992).")
	parser.add_argument("reference", help="the reference build of the sdk (its CMakeCache.txt)")
	parser.add_argument("--keep", metavar="FOLDER", help="run in this folder and keep it")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()

	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(f"notify_lost.py: {e}")
		return 2
	print(f"emulator: {run}")
	if run.kind != "native":
		print("notify_lost.py: --sci-out is the native emulator's (chevoz_headless, #149)", file=sys.stderr)
		return 2

	base = sci_project.folder(args.keep, "janus-notify_lost-")
	try:
		_sdk, entries = sci_project.sdk_folder(args.reference)
		sci_project.build(entries, Path(__file__).resolve().parent / PROJECT, base)

		failed = 0
		for disc, control in ((DISC, False), (CONTROL, True)):
			lines = sci_project.run_disc(run, base, disc, FRAMES, until=LAST_LINE)
			if LAST_LINE not in lines:
				print(f"FAIL {disc} did not reach its end\n" + "\n".join(lines[-10:]))
				return 1
			for what, problem in check(read_lines(lines), control):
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
