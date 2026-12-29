"""
Name:         cd_read_end.py
Description:  A background read past the end of the disc (#1179), on the native emulator: builds sdk/tests/cd_read_end
              from a reference build of the sdk, runs its two discs with --sci-out and checks that the reads that end on
              the disc's last sector end done with its bytes, that those past it are refused, and that the control, with
              no refusal, takes them and never ends them. Then that a blocking read past the end gets its timeout with
              the display on and off, in the same time (#1197), and that the control whose bound counts by TVSTAT alone
              never returns from the second.
Version:      0.2.0
Created:      29-12-2026
Modified:     29-12-2026 (0.2.0: the display off, #1197)
Author:       Sebastian Toyos

The reference for the bytes is the disc: cd_block_sectors_read() of the same sectors.

    py sdk/tests/cd_read_end.py reference [--keep FOLDER] [emulator options]
"""

import argparse
import sys
from pathlib import Path

import framecheck
import sci_project

PROJECT = "cd_read_end"
DISC = "cd_read_end"
CONTROL = "cd_read_end_old"
BLIND = "cd_read_end_blind"
# SDK discs reach their program around frame 855 with the US BIOS; each of the two blocking reads' bound is 900
# fields, and the control waits 300 for each of its two reads that don't end.
FRAMES = 4800
# The program's last line on the SCI: the runs stop at the end of the frame it went out in (#621).
LAST_LINE = "done"
# cd-block_init.c's SECTOR_FIELDS_MAX, 900 fields of 16.7 ms, and the read's seek and first sector before them; and how
# far apart the display on and off may be.
BOUND_MS = (14800, 16500)
BOUND_APART_MS = 500

# cd_read_start()'s results and cd_read_state_t
OK, RANGE = 0, -4
IDLE, DONE, CANCELLED = 0, 3, 4
# Each case's start, state and whether its bytes (or, for "queued", the read before it) are right.
CASES = {
	"last": (OK, DONE, 1),
	"tail": (OK, DONE, 1),
	"over": (RANGE, IDLE, 0),
	"past": (RANGE, IDLE, 0),
	"offset": (RANGE, IDLE, 0),
	"huge": (RANGE, IDLE, 0),
	"queued": (RANGE, IDLE, 1),
	"after": (OK, DONE, 1),
}
CONTROL_CASES = {
	"last": (OK, DONE, 1),
	"tail": (OK, DONE, 1),
	"over": (OK, CANCELLED, 0),
	"past": (OK, CANCELLED, 0),
	"after": (OK, DONE, 1),
}


def check(disc, lines, cases):
	"""(what, problem or None) for each thing checked in a disc's lines."""
	got = {f[1]: tuple(int(n) for n in f[2:]) for f in (line.split() for line in lines) if len(f) == 5 and f[0] == "case"}
	results = []
	for name, expected in cases.items():
		case = got.get(name)
		if case is None:
			results.append((f"{disc} {name}", "its line is missing"))
			continue
		says = f"start {case[0]}, state {case[1]}, right {case[2]}"
		results.append((f"{disc} {name}: {says}",
			None if case == expected else "not start {}, state {}, right {}".format(*expected)))
	reads = blocking(lines)
	for display in ("on", "off"):
		got_read = reads.get(display)
		if got_read is None:
			results.append((f"{disc} blocking read, display {display}", "its line is missing"))
			continue
		result, took = got_read
		results.append((f"{disc} blocking read past the end, display {display}: {result} after {took} ms",
			None if result != 0 and BOUND_MS[0] <= took <= BOUND_MS[1] else "not an error at its bound"))
	if len(reads) == 2:
		apart = abs(reads["on"][1] - reads["off"][1])
		results.append((f"{disc} display on and off {apart} ms apart", None if apart <= BOUND_APART_MS else "not the same time"))
	return results


def blocking(lines):
	"""{"on"|"off": (result, ms)} from a disc's lines."""
	return {f[1]: (int(f[2]), int(f[3])) for f in (line.split() for line in lines) if len(f) == 4 and f[0] == "blocking"}


def check_blind(lines):
	"""The same for the control of the display off: its read with the display on ends, the other never does."""
	reads = blocking(lines)
	return [
		(f"{BLIND}: its read with the display on ends", None if "on" in reads else "its line is missing"),
		(f"{BLIND}: its read with the display off never returns",
			None if "off" not in reads and LAST_LINE not in lines else "the control saw nothing: it returned"),
	]


def main():
	parser = argparse.ArgumentParser(description="A background read past the end of the disc (#1179).")
	parser.add_argument("reference", help="the reference build of the sdk (its CMakeCache.txt)")
	parser.add_argument("--keep", metavar="FOLDER", help="run in this folder and keep it")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()

	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(f"cd_read_end.py: {e}")
		return 2
	print(f"emulator: {run}")
	if run.kind != "native":
		print("cd_read_end.py: --sci-out is the native emulator's (chevoz_headless, #149)", file=sys.stderr)
		return 2

	base = sci_project.folder(args.keep, "janus-cd_read_end-")
	try:
		_sdk, entries = sci_project.sdk_folder(args.reference)
		sci_project.build(entries, Path(__file__).resolve().parent / PROJECT, base)

		results = []
		for disc, cases in ((DISC, CASES), (CONTROL, CONTROL_CASES)):
			lines = sci_project.run_disc(run, base, disc, FRAMES, until=LAST_LINE)
			print(f"info {disc}: " + " | ".join(line for line in lines if line))
			results += check(disc, lines, cases)
			if LAST_LINE not in lines:
				results.append((disc, "it did not reach its end"))
		lines = sci_project.run_disc(run, base, BLIND, FRAMES, until=LAST_LINE)
		print(f"info {BLIND}: " + " | ".join(line for line in lines if line))
		results += check_blind(lines)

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
