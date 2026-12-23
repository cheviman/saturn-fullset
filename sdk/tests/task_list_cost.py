#!/usr/bin/env python3
"""
Name:         task_list_cost.py
Description:  Prints what libtask's calls cost the master SH-2 (#620), from task_list_cost/cost.c's disc: the numbers
              of task_list.h. Its control, a loop whose cycles the SH7604's manual gives, must come out right.
Version:      0.1.1
Created:      22-12-2026
Modified:     23-12-2026 (0.1.1: the disc shows the rows on the screen too, for the console),
              22-12-2026
Author:       Sebastian Toyos

Each row is the least of 8 passes, less the empty call's, with the code in the cache after the first pass (game2d's
cost.py's method). They are the emulator's cycles, as good as its model of the SH-2 and the bus is: //? the console
hasn't run it. The disc is built from the reference build's sdk/ with its toolchain and options.

    py sdk/tests/task_list_cost.py <reference build of the sdk> [--keep FOLDER] [the emulator's options]
"""

import argparse
import re
import sys
from pathlib import Path

import framecheck
import sci_project

# The timer counts the SH-2's clock over 8 (CPU_FRT_CLOCK_DIV_8).
CLOCK_DIV = 8
# The boot and the rows, all run in the program's first frame.
FRAMES = 1380
LAST_LINE = "done"

CONTROL = "control"
NOTHING = "nothing"
# DT is 1 cycle and a taken BF 3, 1 not taken (SH7604 Hardware Manual); and what is around the loop, the call and the
# two accesses to the timer, in CONTROL_EXTRA at most (game2d's cost.py).
CONTROL_CYCLES = 4000 * 4 - 2
CONTROL_EXTRA = 150
RUN_1 = "task_list_run of 1 task"
RUN_17 = "task_list_run of 17 tasks"
ROWS = [CONTROL, NOTHING, "task_list_add", "task_list_add past 30 taken", "task_list_add_after", "task_close",
	"task_close holding a block", RUN_1, RUN_17, "task_block_take", "task_block_give the last taken",
	"task_block_give past 15"]


def main():
	parser = argparse.ArgumentParser(description="Print the cost of libtask's calls.")
	parser.add_argument("reference", help="the reference build of the sdk")
	parser.add_argument("--keep", metavar="FOLDER", help="run in this folder and keep it")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()
	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(f"task_list_cost.py: {e}")
		return 2
	print(f"emulator: {run}")
	if run.kind != "native":
		print("task_list_cost.py: --sci-out is the native emulator's (chevoz_headless, #149)", file=sys.stderr)
		return 2

	project = Path(__file__).resolve().parent / "task_list_cost"
	base = sci_project.folder(args.keep, "janus-task_list_cost-")
	try:
		_sdk, entries = sci_project.sdk_folder(args.reference)
		sci_project.build(entries, project, base)
		text = "\n".join(sci_project.run_disc(run, base, "task_list_cost", FRAMES, until=LAST_LINE))
		found = {int(m.group(1)): (int(m.group(2)), int(m.group(3)), m.group(4).strip())
			for m in re.finditer(r"^COST (\d+) (\d+) (\d+) (.+)$", text, re.M)}
		if sorted(found) != list(range(len(ROWS))) or [found[k][2] for k in sorted(found)] != ROWS:
			print(f"FAIL no results, or not cost.c's rows: {sorted(found)}\n{text[-1000:]}")
			return 1
		cycles = {name: found[k][0] * CLOCK_DIV / found[k][1] for k, name in enumerate(ROWS)}
		if not CONTROL_CYCLES - CLOCK_DIV <= cycles[CONTROL] <= CONTROL_CYCLES + CONTROL_EXTRA:
			print(f"FAIL {CONTROL}: {cycles[CONTROL]:.0f} cycles, expected {CONTROL_CYCLES}, and up to {CONTROL_EXTRA} "
				"around it")
			return 1
		print(f"ok   {CONTROL}: {cycles[CONTROL]:.0f} cycles, {CONTROL_CYCLES} of them the loop's")
		for name in ROWS[2:]:
			print(f"     {name:36s} {cycles[name] - cycles[NOTHING]:8.1f}")
		print(f"     {'a step of task_list_run':36s} {(cycles[RUN_17] - cycles[RUN_1]) / 16:8.1f}")
		return 0
	except sci_project.ProjectError as e:
		print(e)
		return 1
	finally:
		sci_project.remove(args.keep, base)


if __name__ == "__main__":
	sys.exit(main())
