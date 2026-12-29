"""
Name:         cd_read_blank.py
Description:  A background read whose window always meets the V blank (#1207), on the native emulator: builds
              sdk/tests/cd_read_blank from a reference build of the sdk, runs its two discs with --sci-out and checks
              that the read into sound RAM and the one queued behind it end with their bytes, and that the control, the
              starving rule before, stops at 0 bytes.
Version:      0.1.0
Created:      29-12-2026
Modified:     29-12-2026
Author:       Sebastian Toyos

The reference for the bytes is the disc: cd_block_sectors_read() of the same sectors.

    py sdk/tests/cd_read_blank.py reference [--keep FOLDER] [emulator options]
"""

import argparse
import sys
from pathlib import Path

import framecheck
import sci_project

PROJECT = "cd_read_blank"
DISC = "cd_read_blank"
CONTROL = "cd_read_blank_old"
# SDK discs reach their program around frame 855 with the US BIOS; the control gives up after 300 frames.
FRAMES = 2400
# The program's last line on the SCI: the runs stop at the end of the frame it went out in (#621).
LAST_LINE = "done"
# main.c's LOW_BYTES and HIGH_BYTES, and cd_read_state_t.
LOW_BYTES, HIGH_BYTES = 13032, 8192
QUEUED, READING, DONE = 1, 2, 3
# Each read's state, bytes and whether they are right.
READS = {"low": (DONE, LOW_BYTES, 1), "high": (DONE, HIGH_BYTES, 1)}
CONTROL_READS = {"low": (READING, 0, 0), "high": (QUEUED, 0, 0)}


def check(disc, lines, reads):
	"""(what, problem or None) for each thing checked in a disc's lines."""
	got = {f[1]: tuple(int(n) for n in f[2:]) for f in (line.split() for line in lines) if len(f) == 5 and f[0] == "read"}
	results = []
	for name, expected in reads.items():
		read = got.get(name)
		if read is None:
			results.append((f"{disc} {name}", "its line is missing"))
			continue
		results.append((f"{disc} {name}: state {read[0]}, {read[1]} bytes, right {read[2]}",
			None if read == expected else "not state {}, {} bytes, right {}".format(*expected)))
	return results


def main():
	parser = argparse.ArgumentParser(description="A background read whose window always meets the V blank (#1207).")
	parser.add_argument("reference", help="the reference build of the sdk (its CMakeCache.txt)")
	parser.add_argument("--keep", metavar="FOLDER", help="run in this folder and keep it")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()

	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(f"cd_read_blank.py: {e}")
		return 2
	print(f"emulator: {run}")
	if run.kind != "native":
		print("cd_read_blank.py: --sci-out is the native emulator's (chevoz_headless, #149)", file=sys.stderr)
		return 2

	base = sci_project.folder(args.keep, "janus-cd_read_blank-")
	try:
		_sdk, entries = sci_project.sdk_folder(args.reference)
		sci_project.build(entries, Path(__file__).resolve().parent / PROJECT, base)

		results = []
		for disc, reads in ((DISC, READS), (CONTROL, CONTROL_READS)):
			lines = sci_project.run_disc(run, base, disc, FRAMES, until=LAST_LINE)
			print(f"info {disc}: " + " | ".join(line for line in lines if line))
			results += check(disc, lines, reads)
			if LAST_LINE not in lines:
				results.append((disc, "it did not reach its end"))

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
