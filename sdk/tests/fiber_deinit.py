"""
Name:         fiber_deinit.py
Description:  libfiber's deinit and header (#732, #733) on the native emulator: builds sdk/tests/fiber_deinit from a
              reference build of the sdk (header_only.c includes fiber.h alone, so the build is #733's check), runs
              the disc with --sci-out and checks that fiber_fiber_deinit hands the stack allocator's free callback
              the block fiber_fiber_init got from it, once, and nothing on a second deinit.
Version:      0.1.1
Created:      13-12-2026
Modified:     16-12-2026 (0.1.1: frames counted from power on with the console drive's boot, #832),
              13-12-2026
Author:       Sebastian Toyos

The reference is libfiber's own contract (fiber.h): fiber_fiber_init takes the fiber's stack from the allocator set
with fiber_stack_allocator_set, and fiber_fiber_deinit gives that stack back to it. So for each fiber, after the
first deinit the free callback has been called once, with the block the allocator returned for that fiber; the saved
stack pointer and the stack field are cleared; a second deinit calls it no more. One fiber runs before its deinit
(its saved stack pointer is then inside its block, not at its top) and one never runs.

The control is the sdk before the fix (emu-join, 2909b5a0): its deinit handed the callback the address of the
fiber's saved stack pointer field, and each deinit called it again, so every fiber fails; its fiber.h used ssize_t
without the header that declares it, so on a C library that doesn't declare it through fiber.h's other headers the
disc doesn't build at all.

    py sdk/tests/fiber_deinit.py [reference] [--discs DIR] [--keep FOLDER] [emulator options]
"""

import argparse
import sys
from pathlib import Path

import framecheck
import sci_project

DISC = "fiber_deinit"
# SDK discs reach their program near frame 855 with the US BIOS; the few lines take a fraction of a second.
FRAMES = 1380
# The program's last line on the SCI: the runs stop at the end of the frame it went out in (#621).
LAST_LINE = "done"

# main.c's fibers, its stack size and its deinit calls on each.
FIBER_RAN = 0
FIBER_IDLE = 1
FIBER_COUNT = 2
STACK_SIZE = 512
DEINIT_CALLS = 2
# fiber_fiber_init's alignment of the stack (fiber.c: the allocator is asked for 16-byte alignment).
STACK_ALIGN = 16


def words(fields):
	return [int(f, 16) for f in fields]


def check(lines):
	"""(what, problem or None) for each thing checked."""
	allocs = {}
	ran = None
	deinits = {i: [] for i in range(FIBER_COUNT)}
	for line in lines:
		fields = line.split()
		if not fields:
			continue
		try:
			if fields[0] == "alloc" and len(fields) == 5:
				i, align, amount, block = words(fields[1:])
				allocs[i] = (align, amount, block)
			elif fields[0] == "ran" and len(fields) == 3:
				ran = words(fields[1:])
			elif fields[0] == "deinit" and len(fields) == 7:
				i, frees, last, sp_field, sp, stack = words(fields[1:])
				deinits.setdefault(i, []).append((frees, last, sp_field, sp, stack))
			elif fields[0] == "init":
				return [("init", line)]
		except ValueError:
			return [("output", f"not hex words: {line}")]

	results = []
	results.append(("the ran fiber ran", None if ran == [FIBER_RAN, 1] else f"printed {ran}"))
	for i in range(FIBER_COUNT):
		name = "ran" if i == FIBER_RAN else "idle"
		if i not in allocs:
			results.append((f"{name}: alloc", "missing from the program's output"))
			continue
		align, amount, block = allocs[i]
		problem = None
		if (align, amount) != (STACK_ALIGN, STACK_SIZE) or block == 0:
			problem = f"asked for {amount} bytes at {align} and got {block:08X}"
		results.append((f"{name}: init took a {STACK_SIZE}-byte block at {STACK_ALIGN}", problem))

		calls = deinits.get(i, [])
		if len(calls) != DEINIT_CALLS:
			results.append((f"{name}: deinit", f"{len(calls)} deinit lines, not {DEINIT_CALLS}"))
			continue
		frees, last, sp_field, sp, stack = calls[0]
		problem = None
		if frees != 1 or last != block:
			problem = f"the free callback had {frees} calls, the last with {last:08X}, where init's block is " \
				f"{block:08X}" + (" (the saved stack pointer's address)" if last == sp_field else "")
		results.append((f"{name}: deinit freed the block {block:08X} once", problem))
		problem = None if (sp, stack) == (0, 0) else f"saved sp {sp:08X}, stack {stack:08X}"
		results.append((f"{name}: deinit cleared the saved sp and the stack", problem))
		frees2 = calls[1][0]
		results.append((f"{name}: a second deinit freed nothing",
			None if frees2 == 1 else f"the free callback had {frees2} calls after it"))
	return results


def main():
	parser = argparse.ArgumentParser(description="libfiber's deinit and header (#732, #733) on the native emulator.")
	parser.add_argument("reference", nargs="?", help="the reference build of the sdk (its CMakeCache.txt)")
	parser.add_argument("--discs", metavar="DIR", help="take the disc from DIR and build nothing")
	parser.add_argument("--keep", metavar="FOLDER", help="run in this folder and keep it")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()

	if not args.reference and not args.discs:
		parser.print_usage(sys.stderr)
		print("fiber_deinit.py: error: one of reference or --discs is required", file=sys.stderr)
		return 2

	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(f"fiber_deinit.py: {e}")
		return 2
	print(f"emulator: {run}")
	if run.kind != "native":
		print("fiber_deinit.py: --sci-out is the native emulator's (chevoz_headless, #149)", file=sys.stderr)
		return 2

	base = sci_project.folder(args.keep, "janus-fiber_deinit-")
	try:
		if args.discs:
			disc_base = Path(args.discs).resolve().parent
			if Path(args.discs).resolve() != disc_base / "build":
				print("fiber_deinit.py: --discs is the build folder of a kept run (<keep>/build)", file=sys.stderr)
				return 2
		else:
			disc_base = base
			_sdk, entries = sci_project.sdk_folder(args.reference)
			sci_project.build(entries, Path(__file__).resolve().parent / DISC, base)
			print("ok   fiber.h alone builds (header_only.c)")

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
