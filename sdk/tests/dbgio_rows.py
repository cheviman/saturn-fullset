"""
Name:         dbgio_rows.py
Description:  dbgio's flush of the changed rows on the native emulator (#952): builds sdk/tests/dbgio_rows from a
              reference build of the sdk, runs the disc with --sci-out and reads each case's line. The program reads
              the page back from VRAM: a row the flush didn't have to send keeps a sentinel, text printed between the
              flush and the V blank is on screen in it, a clear blanks what was written, and a flush with nothing
              changed sends nothing.
Version:      0.1.0
Created:      22-12-2026
Modified:     22-12-2026
Author:       Sebastian Toyos

The control is the sdk before #952, which sends the whole page at every flush: with --control, the sentinel cases must
fail and the others pass.

    py sdk/tests/dbgio_rows.py [reference] [--discs DIR] [--keep FOLDER] [--control] [emulator options]
"""

import argparse
import sys
from pathlib import Path

import framecheck
import sci_project

DISC = "dbgio_rows"
# SDK discs reach their program near frame 855 with the US BIOS; the cases take a few dozen frames more.
FRAMES = 1200
LAST_LINE = "done"
# The cases, per device, and whether the library before #952 fails them.
SENTINEL_CASES = ("sentinel between", "sentinel after", "sentinel kept by the clear")
CASES = ("first flush", "changed row", "clear", "nothing changed") + SENTINEL_CASES
ASYNC_CASES = CASES + ("late below", "sent row", "late above")
DEVICES = {"sync": CASES, "async": ASYNC_CASES}


def judge(lines, control):
	"""The problems of the disc's lines, empty when all is as it has to be."""
	results = {}
	for line in lines:
		fields = line.split(" ", 2)
		if len(fields) == 3 and fields[0] in ("ok", "FAIL"):
			results[(fields[1], fields[2])] = fields[0] == "ok"
	problems = []
	for device, cases in DEVICES.items():
		for case in cases:
			want = not (control and case in SENTINEL_CASES)
			got = results.get((device, case))
			if got is None:
				problems.append(f"{device}, {case}: the disc printed no line")
			elif got != want:
				problems.append(f"{device}, {case}: {'passed' if got else 'failed'}, expected to "
					f"{'pass' if want else 'fail'}")
	return problems


def main():
	parser = argparse.ArgumentParser(description="dbgio's flush of the changed rows (#952).")
	parser.add_argument("reference", nargs="?", help="the reference build of the sdk (its CMakeCache.txt)")
	parser.add_argument("--discs", metavar="DIR",
		help="take the disc from DIR (a kept run's <keep>/build) and build nothing")
	parser.add_argument("--keep", metavar="FOLDER", help="run in this folder and keep it")
	parser.add_argument("--control", action="store_true", help="the sdk is before #952: the sentinel cases must fail")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()

	if not args.reference and not args.discs:
		parser.print_usage(sys.stderr)
		print("dbgio_rows.py: error: one of reference or --discs is required", file=sys.stderr)
		return 2

	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(f"dbgio_rows.py: {e}")
		return 2
	print(f"emulator: {run}")
	if run.kind != "native":
		print("dbgio_rows.py: --sci-out is the native emulator's (chevoz_headless, #149)", file=sys.stderr)
		return 2

	project = Path(__file__).resolve().parent / DISC
	base = sci_project.folder(args.keep, "janus-dbgio_rows-")
	try:
		if args.discs:
			disc_base = Path(args.discs).resolve().parent
		else:
			disc_base = base
			_sdk, entries = sci_project.sdk_folder(args.reference)
			sci_project.build(entries, project, base)

		lines = sci_project.run_disc(run, disc_base, DISC, FRAMES, until=LAST_LINE)
		if LAST_LINE not in lines:
			print("FAIL the program did not reach its end\n" + "\n".join(lines))
			return 1
		print("\n".join(line for line in lines if line != LAST_LINE))

		problems = judge(lines, args.control)
		if problems:
			for p in problems:
				print(f"FAIL {p}")
			return 1
		print("ok" + (" (the control: the sentinel cases fail)" if args.control else ""))
		return 0
	except sci_project.ProjectError as e:
		print(e)
		return 1
	finally:
		sci_project.remove(args.keep, base)


if __name__ == "__main__":
	sys.exit(main())
