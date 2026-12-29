#!/usr/bin/env python3
"""
Name:         watch.py
Description:  The watch for waits that never end (#1203): builds sdk/tests/watch from a reference build of the sdk,
              runs its discs with --sci-out and checks that each program that stands says what it waited for (a job
              on the master, a flag on the slave, a background read), that reads that are slow but come say nothing,
              that the program's own function is called again each time until watch_stop(), and that a program with no
              watch_start() has nothing of it. The controls must show nothing where the names or the count of sectors
              are left out. It prints what the watch costs.
Version:      0.1.0
Created:      29-12-2026
Modified:     29-12-2026
Author:       Sebastian Toyos

    py sdk/tests/watch.py <repository's build of the sdk> [--keep <folder>]
        [--emulator native|PATH] [--config INI] [--bios us|eur|jp|PATH] [--bios-dir DIR]
"""

import argparse
import sys
from pathlib import Path

import framecheck
import sci_project

PROJECT = "watch"
# A disc reaches its program near frame 855 with the US BIOS; then 30 fields, 180 of a program that runs and the
# watch's 120.
FRAMES = 1600
# The slow reads, and the program's function with its two more waits.
FRAMES_LONG = 3000
# An NTSC field's cycles of the SH-2 in 320 dots: 26,874,100 Hz over 59.826 fields a second
FIELD_CYCLES = 449205

FIRED = "THE PROGRAM STANDS"
JOB = "cpu_jobs: a slave or DSP job"
FLAG = "the master's flag"
READ = "cd_read_wait: a read"
SECTOR = "CD block: a sector"

# Each disc that stands: what the master and the slave must say they waited for ("-" for nothing).
STANDS = {
	"watch_master": (JOB, "-"),
	"watch_slave": (JOB, FLAG),
	"watch_read": (READ, "-"),
	# The controls: the same waits without Janus's names
	"watch_master_unnamed": ("-", "-"),
	"watch_read_unnamed": ("-", "-"),
	# The controls of the sign of life: the background read's sectors not counted, then the blocking read's
	"watch_slow_blind": ("-", "-"),
	"watch_slow_blind_sync": (SECTOR, "-"),
}


def reports(lines):
	"""(master, slave) of each report in the lines."""
	found = []
	for i, line in enumerate(lines):
		if line != FIRED:
			continue
		master = next((l[len("master: "):] for l in lines[i:] if l.startswith("master: ")), None)
		slave = next((l[len("slave:  "):] for l in lines[i:] if l.startswith("slave:  ")), None)
		found.append((master, slave))
	return found


def numbers(lines, start):
	line = next((l for l in lines if l.startswith(start)), None)
	return None if line is None else [int(w) for w in line.split() if w.isdigit()]


def main():
	parser = argparse.ArgumentParser(description="The watch for waits that never end (#1203).")
	parser.add_argument("reference", help="the reference build of the sdk (its CMakeCache.txt)")
	parser.add_argument("--keep", metavar="FOLDER", help="run in this folder and keep it")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()

	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(f"watch.py: {e}")
		return 2
	print(f"emulator: {run}")
	if run.kind != "native":
		print("watch.py: --sci-out is the native emulator's (chevoz_headless, #149)", file=sys.stderr)
		return 2

	base = sci_project.folder(args.keep, "janus-watch-")
	try:
		_sdk, entries = sci_project.sdk_folder(args.reference)
		sci_project.build(entries, Path(__file__).resolve().parent / PROJECT, base)
		results = []

		for disc, (master, slave) in STANDS.items():
			frames = FRAMES_LONG if "slow" in disc else FRAMES
			lines = sci_project.run_disc(run, base, disc, frames)
			got = reports(lines)
			ran = numbers(lines, "watch ran ")
			problem = None
			if ran is None:
				problem = "it did not run its frames with the watch on\n" + "\n".join(lines[-10:])
			elif got != [(master, slave)]:
				problem = f"its reports are {got}, not one with master '{master}' and slave '{slave}'"
			results.append((f"{disc}: master '{master}', slave '{slave}'", problem))

		lines = sci_project.run_disc(run, base, "watch_slow", FRAMES_LONG, until="watch done")
		results.append(("watch_slow: two reads longer than the watch's fields, and no report",
			None if "watch done" in lines and not reports(lines) else "\n".join(lines[-20:])))

		lines = sci_project.run_disc(run, base, "watch_program", FRAMES_LONG, until="watch done")
		told = [l for l in lines if l.startswith("watch program ")]
		counts = [l for l in lines if l.startswith("watch told ")]
		good = (len(told) == 2 and all("work mine master the program's own slave - fields 120" in l for l in told)
			and counts == ["watch told 2", "watch told 2"] and "watch done" in lines)
		results.append(("watch_program: its function called twice, and not after watch_stop()",
			None if good else "\n".join(lines[-20:])))

		lines = sci_project.run_disc(run, base, "watch_cost", FRAMES_LONG, until="watch done")
		turns = numbers(lines, "watch cost turns ")
		names = numbers(lines, "watch cost names ")
		if turns is None or names is None:
			results.append(("watch_cost", "its lines are missing\n" + "\n".join(lines[-10:])))
		else:
			off, on, fields = turns
			counted, calls, phi = names
			field = (off - on) * FIELD_CYCLES / off
			call = counted * phi / calls
			print(f"info the watch on: {field:.0f} cycles a field ({field * 100 / FIELD_CYCLES:.3f}%), "
				f"{call:.0f} cycles a wait named")
			# Far over what was measured (about 180 and 30): a look that did more than it says
			results.append(("watch_cost: under 1,000 cycles a field and 200 a name",
				None if 0 <= field < 1000 and 0 < call < 200 else f"{field:.0f} and {call:.0f}"))

		# A program with no watch_start() has nothing of it: this one has a job and no watch
		program = (base / "build" / "watch_off.elf").read_bytes()
		left = [what for what in (b"watch_start", b"THE PROGRAM STANDS", JOB.encode(), SECTOR.encode())
			if what in program]
		results.append(("watch_off: no watch, no names", f"it has {left}" if left else None))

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
