"""
Name:         cd_read_wait.py
Description:  A background read whose struct goes away (#994), on the native emulator: builds sdk/tests/cd_read_wait
              from a reference build of the sdk, runs its two discs with --sci-out and checks that a read waited for with
              cd_read_wait(), or let go with cd_read_release(), ends as it should and that no cd_read_update() touches
              the stack it was on; and that the control, the wait programs wrote by themselves, has it called.
Version:      0.1.0
Created:      24-12-2026
Modified:     24-12-2026
Author:       Sebastian Toyos

The reference is the disc: what each read leaves is compared with cd_block_sectors_read()'s bytes of the same sectors.

    py sdk/tests/cd_read_wait.py reference [--keep FOLDER] [emulator options]
"""

import argparse
import sys
from pathlib import Path

import framecheck
import sci_project

PROJECT = "cd_read_wait"
DISC = "cd_read_wait"
CONTROL = "cd_read_wait_old"
# SDK discs reach their program around frame 855 with the US BIOS; the seven cases take some 400 fields.
FRAMES = 2400
# The program's last line on the SCI: the runs stop at the end of the frame it went out in (#621).
LAST_LINE = "done"
# main.c's LIMIT_FIELDS, and how far from it the wait may give up: a field's part before it began, and one after.
LIMIT_FIELDS = 10
LIMIT_SLACK = 1

# cd_read_state_t
DONE, CANCELLED = 3, 4
# Each case's state, whether its bytes are all there, and the times it is told by the time its function returns.
CASES = {
	"wait": (DONE, 1, 1),
	"limit": (CANCELLED, None, 1),
	"again": (DONE, 1, 2),
	"ended": (DONE, 1, 1),
	"release": (CANCELLED, None, 0),
	"told": (CANCELLED, None, 1),
	"last": (DONE, 1, 1),
}


def check(lines):
	"""(what, problem or None) for each thing checked in the library disc's lines."""
	cases = {f[1]: [int(n) for n in f[2:]] for f in (line.split() for line in lines) if len(f) == 6 and f[0] == "case"}
	results = []
	for name, (state, right, told) in CASES.items():
		got = cases.get(name)
		if got is None:
			results.append((name, "its line is missing"))
			continue
		says = f"state {got[0]}, bytes {'right' if got[1] else 'not all'}, told {got[2]}, {got[3]} calls after"
		wrong = got[0] != state or (right is not None and got[1] != right) or got[2] != told or got[3] != 0
		results.append((f"{name}: {says}", f"not state {state}, told {told}, 0 calls after" if wrong else None))
	fields = next((line.split()[1:] for line in lines if line.startswith("fields ")), None)
	if fields is None:
		results.append(("the waits' fields", "their line is missing"))
	else:
		wait, limit = (int(f) for f in fields)
		results.append((f"the wait took {wait} fields, the one with a limit of {LIMIT_FIELDS} gave up after {limit}",
			None if abs(limit - LIMIT_FIELDS) <= LIMIT_SLACK else "not at its limit"))
	return results


def check_control(lines):
	"""The same for the control: its "ended" and "release" reads must be called from the dead stack."""
	cases = {f[1]: [int(n) for n in f[2:]] for f in (line.split() for line in lines) if len(f) == 6 and f[0] == "case"}
	results = []
	# Its waits work until the first read that ends untold, so what stops the program is that one.
	works = all(name in cases for name in ("wait", "limit", "again"))
	results.append(("control: its waits work where an update tells the read", None if works else "a line is missing"))
	for name in ("ended", "release"):
		got = cases.get(name)
		called = got is None or got[3] != 0
		results.append((f"control {name}: " + ("the program stopped there" if got is None else f"{got[3]} calls after"),
			None if called else "the control saw nothing: the stack wasn't touched"))
	return results


def main():
	parser = argparse.ArgumentParser(description="A background read whose struct goes away (#994).")
	parser.add_argument("reference", help="the reference build of the sdk (its CMakeCache.txt)")
	parser.add_argument("--keep", metavar="FOLDER", help="run in this folder and keep it")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()

	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(f"cd_read_wait.py: {e}")
		return 2
	print(f"emulator: {run}")
	if run.kind != "native":
		print("cd_read_wait.py: --sci-out is the native emulator's (chevoz_headless, #149)", file=sys.stderr)
		return 2

	base = sci_project.folder(args.keep, "janus-cd_read_wait-")
	try:
		_sdk, entries = sci_project.sdk_folder(args.reference)
		sci_project.build(entries, Path(__file__).resolve().parent / PROJECT, base)

		lines = sci_project.run_disc(run, base, DISC, FRAMES, until=LAST_LINE)
		results = check(lines)
		if LAST_LINE not in lines:
			results.append((DISC, "it did not reach its end\n" + "\n".join(lines[-10:])))
		# The control may not reach its end: what it calls is what is on the stack.
		control = sci_project.run_disc(run, base, CONTROL, FRAMES, until=LAST_LINE)
		results += check_control(control)
		print("info control's lines: " + " | ".join(line for line in control if line))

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
