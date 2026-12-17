"""
Name:         divu_handler.py
Description:  Who may divide with the DIVU in an interrupt (#765) on the native emulator: builds
              sdk/tests/divu_handler from a reference build of the sdk, runs the disc with --sci-out and
              checks the rule cpu/divu.h states: a handler that divides with C's division leaves the
              program's DIVU quotients right, and one that divides with the DIVU breaks them unless the
              program masks each division.
Version:      0.1.1
Created:      14-12-2026
Modified:     16-12-2026 (0.1.1: frames counted from power on with the console drive's boot, #832),
              14-12-2026
Author:       Sebastian Toyos

The references: each fix16_div quotient against the exact quotient, worked out by main.c with 64-bit integer
division before any interrupt is on (positive operands, so it is the floor of a / b times 65536); each
fix16_atan2 against the function's own answer with no interrupt on. An FRT compare match handler runs every
few hundred cycles while the program divides, in four modes: none (no handler), soft (the handler divides
with C's / and checks its own answers), divu (the handler divides with fix16_div) and mask (the handler
divides with fix16_div and the program holds the interrupt mask over each of its divisions).

The divu mode is the control: the program's quotients must come out wrong there, which shows that the test
sees a division a handler broke and why the rule is there (SH7604 Hardware Manual, 10.3.1, p.292: a write to
DVDNTL starts a division, so a handler cannot put back a quotient the program has not read). The native emulator's
read of the quotient doesn't wait yet for the division's 39 cycles (#591): the window a handler lands in is shorter
there than on the console, so the check asks only that some quotients break, not how many.

    py sdk/tests/divu_handler.py [reference] [--discs DIR] [--keep FOLDER] [emulator options]
"""

import argparse
import sys
from pathlib import Path

import framecheck
import sci_project

DISC = "divu_handler"
# SDK discs reach their program near frame 855 with the US BIOS; the few lines take a fraction of a second.
FRAMES = 1380
# The program's last line on the SCI: the runs stop at the end of the frame it went out in (#621).
LAST_LINE = "done"
# main.c's modes, in its order.
MODES = ("none", "soft", "divu", "mask")
# The handler calls a mode with a handler must reach for its result to count: far fewer than the several hundred
# main.c's FRT interval gives over its divisions.
MIN_CALLS = 100
# main.c runs the FRT at CPU_FRT_CLOCK_DIV_8: one tick is 8 CPU cycles.
FRT_CYCLES_PER_TICK = 8


def numbers(fields):
	return [int(f) for f in fields]


def time_line_read(lines):
	"""The time line's three numbers, or None."""
	for line in lines:
		fields = line.split()
		if len(fields) == 4 and fields[0] == "time":
			try:
				return numbers(fields[1:])
			except ValueError:
				return None
	return None


def check(lines):
	"""(what, problem or None) for each thing checked."""
	time_line = None
	mode_lines = {}
	for line in lines:
		fields = line.split()
		if not fields:
			continue
		try:
			if fields[0] == "time" and len(fields) == 4:
				time_line = numbers(fields[1:])
			elif fields[0] == "mode" and len(fields) == 6:
				mode_lines[fields[1]] = numbers(fields[2:])
		except ValueError:
			return [("output", f"not numbers: {line}")]

	results = []
	results.append(("the time line", None if time_line is not None else "missing from the program's output"))
	for name in MODES:
		if name not in mode_lines:
			results.append((f"{name}: mode line", "missing from the program's output"))
			continue
		calls, div, atan2, handler = mode_lines[name]
		if name == "none":
			problem = None if (calls, div, atan2, handler) == (0, 0, 0, 0) \
				else f"{calls} handler calls, {div} div wrong, {atan2} atan2 wrong, {handler} handler wrong"
			results.append(("none: no handler, every quotient right", problem))
		elif name in ("soft", "mask"):
			problem = None if calls >= MIN_CALLS else f"only {calls} handler calls, not {MIN_CALLS}"
			results.append((f"{name}: the handler ran", problem))
			problem = None if div == 0 and atan2 == 0 and handler == 0 \
				else f"{div} div wrong, {atan2} atan2 wrong, {handler} handler wrong"
			results.append((f"{name}: every quotient right", problem))
		else:
			problem = None if calls >= MIN_CALLS else f"only {calls} handler calls, not {MIN_CALLS}"
			results.append(("divu: the handler ran", problem))
			problem = None if div > 0 else f"{div} div wrong, expected some"
			results.append(("divu: the program's quotients broke (the control)", problem))
			problem = None if handler == 0 else f"{handler} handler wrong, expected 0"
			results.append(("divu: the handler's own quotients right", problem))
	return results


def main():
	parser = argparse.ArgumentParser(
		description="Who may divide with the DIVU in an interrupt (#765) on the native emulator.")
	parser.add_argument("reference", nargs="?", help="the reference build of the sdk (its CMakeCache.txt)")
	parser.add_argument("--discs", metavar="DIR", help="take the disc from DIR and build nothing")
	parser.add_argument("--keep", metavar="FOLDER", help="run in this folder and keep it")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()

	if not args.reference and not args.discs:
		parser.print_usage(sys.stderr)
		print("divu_handler.py: error: one of reference or --discs is required", file=sys.stderr)
		return 2

	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(f"divu_handler.py: {e}")
		return 2
	print(f"emulator: {run}")
	if run.kind != "native":
		print("divu_handler.py: --sci-out is the native emulator's (chevoz_headless, #149)", file=sys.stderr)
		return 2

	base = sci_project.folder(args.keep, "janus-divu_handler-")
	try:
		if args.discs:
			disc_base = Path(args.discs).resolve().parent
			if Path(args.discs).resolve() != disc_base / "build":
				print("divu_handler.py: --discs is the build folder of a kept run (<keep>/build)", file=sys.stderr)
				return 2
		else:
			disc_base = base
			_sdk, entries = sci_project.sdk_folder(args.reference)
			sci_project.build(entries, Path(__file__).resolve().parent / DISC, base)

		lines = sci_project.run_disc(run, disc_base, DISC, FRAMES, until=LAST_LINE)
		if LAST_LINE not in lines:
			print("FAIL the program did not reach its end\n" + "\n".join(lines[-10:]))
			return 1

		results = check(lines)
		time_line = time_line_read(lines)
		failed = 0
		for what, problem in results:
			if problem:
				failed += 1
				print(f"FAIL {what}: {problem}")
			else:
				print(f"ok   {what}")
		if time_line is not None:
			pairs, unmasked, masked = time_line
			c = (masked - unmasked) * FRT_CYCLES_PER_TICK / pairs
			print(f"info: the mask over each fix16_div cost {c:.1f} cycles a division on this emulator "
				f"({unmasked} and {masked} ticks for {pairs})")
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
