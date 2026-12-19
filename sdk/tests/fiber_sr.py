"""
Name:         fiber_sr.py
Description:  libfiber's fiber_fiber_init and the SR a fiber starts with (#767) on the native emulator: builds
              sdk/tests/fiber_sr from a reference build of the sdk, runs the disc with --sci-out and checks that
              a fiber starts at the interrupt level of the code that made it, whatever its fiber_t held.
Version:      0.1.1
Created:      14-12-2026
Modified:     16-12-2026 (0.1.1: frames counted from power on with the console drive's boot, #832),
              14-12-2026
Author:       Sebastian Toyos

The reference is the SH-2's status register (SH7604 Hardware Manual, 2.1.2, figure 2.2, p.16) and libfiber's
contract (fiber.h): a fiber's entry starts with the interrupt mask I3-I0 and the S bit of the code that called
fiber_fiber_init, T, Q and M clear, and R0 to R14 at 0. Two fibers: case 0 has its fiber_t on the program's stack
filled with 0xFF before fiber_fiber_init, made at the program's own level; case 1 has a zero-filled fiber_t, made
while the program holds its mask at the FRT's priority. An FRT compare match interrupt ticks while each fiber runs:
case 0 must see it, case 1 must not.

The control is the sdk before the fix (main ae7b17d9): fiber_fiber_init left SR and R0 to R14 as the fiber_t held,
so case 0 started with SR H'3F3 (every interrupt masked, T, Q, M and S set), saw no tick and kept its 0xFF
registers, and case 1 started unmasked at a level under the program's and saw ticks: 7 of the 11 checks fail
(measured 14-12-2026).

    py sdk/tests/fiber_sr.py [reference] [--discs DIR] [--keep FOLDER] [emulator options]
"""

import argparse
import sys
from pathlib import Path

import framecheck
import sci_project

DISC = "fiber_sr"
# SDK discs reach their program near frame 855 with the US BIOS; the few lines take a fraction of a second.
FRAMES = 1380
# The program's last line on the SCI: the runs stop at the end of the frame it went out in (#621).
LAST_LINE = "done"

# main.c's cases.
CASE_STACK = 0
CASE_MASKED = 1
CASE_COUNT = 2
# SH7604 Hardware Manual, 2.1.2, figure 2.2, p.16: I3-I0, S and T, Q and M.
SR_I_BITS = 0x000000F0
SR_S_BIT = 0x00000002
SR_FLAG_BITS = 0x00000301
# The ticks main.c's fiber waits for before it yields back.
TICKS_WANTED = 2


def words(fields):
	return [int(f, 16) for f in fields]


def check(lines):
	"""(what, problem or None) for each thing checked."""
	frt = None
	cases = {i: None for i in range(CASE_COUNT)}
	for line in lines:
		fields = line.split()
		if not fields:
			continue
		try:
			if fields[0] == "frt" and len(fields) == 2:
				frt = words(fields[1:])[0]
			elif fields[0] == "fiber" and len(fields) == 6:
				c, program_sr, fiber_sr, ticks, nonzero = words(fields[1:])
				cases[c] = (program_sr, fiber_sr, ticks, nonzero)
			elif fields[0] == "init":
				return [("init", line)]
		except ValueError:
			return [("output", f"not hex words: {line}")]

	results = []
	problem = None if frt is not None and frt >= TICKS_WANTED else \
		f"the program saw {frt if frt is not None else 0} ticks, not {TICKS_WANTED}"
	results.append(("the FRT ticks at the program's level", problem))
	for i in range(CASE_COUNT):
		name = "stack, 0xFF-filled" if i == CASE_STACK else "masked, zero-filled"
		entry = cases.get(i)
		if entry is None:
			results.append((f"{name}: fiber line", "missing from the program's output"))
			continue
		program_sr, fiber_sr, ticks, nonzero = entry
		problem = None if (fiber_sr & SR_I_BITS) == (program_sr & SR_I_BITS) else \
			f"the fiber's mask is H'{(fiber_sr & SR_I_BITS) >> 4:X}, the program's H'{(program_sr & SR_I_BITS) >> 4:X}"
		results.append((f"{name}: the fiber's interrupt mask is the program's", problem))
		problem = None if (fiber_sr & SR_FLAG_BITS) == 0 else f"the fiber's SR is {fiber_sr:08X}"
		results.append((f"{name}: T, Q and M clear", problem))
		problem = None if (fiber_sr & SR_S_BIT) == (program_sr & SR_S_BIT) else \
			f"the fiber's S is {fiber_sr & SR_S_BIT}, the program's {program_sr & SR_S_BIT}"
		results.append((f"{name}: S is the program's", problem))
		if i == CASE_STACK:
			problem = None if ticks >= TICKS_WANTED else f"the fiber saw {ticks} ticks, not {TICKS_WANTED}"
			results.append((f"{name}: the fiber saw the FRT tick", problem))
		else:
			problem = None if ticks == 0 else f"the fiber saw {ticks} ticks"
			results.append((f"{name}: the fiber saw no tick", problem))
		problem = None if nonzero == 0 else f"{nonzero} of R0 to R14 were not 0"
		results.append((f"{name}: R0 to R14 start at 0", problem))
	return results


def main():
	parser = argparse.ArgumentParser(
		description="libfiber's fiber_fiber_init and the SR a fiber starts with (#767) on the native emulator.")
	parser.add_argument("reference", nargs="?", help="the reference build of the sdk (its CMakeCache.txt)")
	parser.add_argument("--discs", metavar="DIR", help="take the disc from DIR and build nothing")
	parser.add_argument("--keep", metavar="FOLDER", help="run in this folder and keep it")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()

	if not args.reference and not args.discs:
		parser.print_usage(sys.stderr)
		print("fiber_sr.py: error: one of reference or --discs is required", file=sys.stderr)
		return 2

	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(f"fiber_sr.py: {e}")
		return 2
	print(f"emulator: {run}")
	if run.kind != "native":
		print("fiber_sr.py: --sci-out is the native emulator's (chevoz_headless, #149)", file=sys.stderr)
		return 2

	base = sci_project.folder(args.keep, "janus-fiber_sr-")
	try:
		if args.discs:
			disc_base = Path(args.discs).resolve().parent
			if Path(args.discs).resolve() != disc_base / "build":
				print("fiber_sr.py: --discs is the build folder of a kept run (<keep>/build)", file=sys.stderr)
				return 2
		else:
			disc_base = base
			_sdk, entries = sci_project.sdk_folder(args.reference)
			sci_project.build(entries, Path(__file__).resolve().parent / DISC, base)

		lines = sci_project.run_disc(run, disc_base, DISC, FRAMES, until=LAST_LINE)
		if LAST_LINE not in lines:
			print("FAIL the program did not reach its end\n" + "\n".join(lines[-10:]))
			return 1

		failed = 0
		for what, problem in check(lines):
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
