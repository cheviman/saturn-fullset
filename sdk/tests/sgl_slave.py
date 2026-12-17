#!/usr/bin/env python3
"""
Name:         sgl_slave.py
Description:  slSlaveFunc's test on the native emulator (#561): builds sdk/tests/sgl_slave against a reference build
              of the sdk, runs its disc with --sci-out and checks its lines against spec/sgl/system.md's slSlaveFunc
Version:      0.1.1
Created:      14-12-2026
Modified:     16-12-2026 (0.1.1: frames counted from power on with the console drive's boot, #832),
              14-12-2026
Author:       Sebastian Toyos

What is checked, each from system.md's slSlaveFunc (its sentences are checked there word for word, never copied into
the expected values but for the numbers the program uses, which main.c names):
- the function ran on the slave (BCR1's bit 15 is 1 there and 0 in main) with the argument given (1234H);
- three calls in a row ran in the order given, with 1, 2 and 3;
- a function of 200000 turns hadn't finished when the call returned, and had when the slSynch after it returned.
Which CPU is which is the SH7604's BCR1 bit 15 (docs/decisions.md: 03F1 and 83F1 for the two CPUs; Janus's
cpu/which.h, CPU_MASTER 0 and CPU_SLAVE 1).

The control, --control master, builds the disc with each function called on the master: the where and long lines
must fail, the order line pass.

    py sdk/tests/sgl_slave.py <repository's build of the sdk> [--control master] [--keep <folder>]
        [--emulator native|PATH] [--config INI] [--bios us|eur|jp|PATH] [--bios-dir DIR]
"""

import argparse
import re
import sys
from pathlib import Path

import framecheck
import sci_project

# The program prints its four lines in about a second at 9600 bit/s once the BIOS hands over, near frame 855.
FRAMES = 1680
SYSTEM_MD = Path(__file__).resolve().parent.parent.parent / "spec" / "sgl" / "system.md"
SAID = (
	"Runs the function on the slave SH-2, with the second argument as its argument, and returns without waiting for it.",
	"The functions run in the order they were given, one after another. slSynch waits until the slave has run all of them.",
	"BCR1's bit 15 (1 on the slave: docs/decisions.md has 03F1 and 83F1 for the two CPUs) was 1 in the function and 0 in main, and its argument was the one given (1234H).",
	"Three calls in a row ran three times, with 1, 2 and 3 as their arguments, in that order.",
	"A function with a loop of 200000 turns hadn't finished when the call returned, and it had when the slSynch after it returned.",
)
MASTER, SLAVE = 0, 1
ARG = 0x1234
ORDER = (1, 2, 3)

LINES = {
	"where": re.compile(r"^where master=(\d+) function=(\d+) arg=([0-9a-f]+)$"),
	"order": re.compile(r"^order count=(\d+) (\d+) (\d+) (\d+)$"),
	"long": re.compile(r"^long at_return=(\d+) after_synch=(\d+)$"),
}


def parse(lines):
	"""The program's lines by name (LINES), each its regex match; 'end' True when the last line came."""
	got = {"end": False}
	for line in lines:
		for name, pattern in LINES.items():
			m = pattern.match(line)
			if m is not None:
				got[name] = m
		if line == "end":
			got["end"] = True
	return got


def check(got):
	"""(name, ok, detail) for each line."""
	out = []
	m = got.get("where")
	if m is None:
		out.append(("where", False, "the line didn't come"))
	else:
		master, function, arg = int(m.group(1)), int(m.group(2)), int(m.group(3), 16)
		ok = (master, function, arg) == (MASTER, SLAVE, ARG)
		out.append(("where", ok, f"main on CPU {master}, the function on CPU {function} with {arg:X} "
			f"({MASTER}, {SLAVE} and {ARG:X} wanted)"))
	m = got.get("order")
	if m is None:
		out.append(("order", False, "the line didn't come"))
	else:
		count, values = int(m.group(1)), tuple(int(m.group(k)) for k in (2, 3, 4))
		ok = (count, values) == (len(ORDER), ORDER)
		out.append(("order", ok, f"{count} calls ran, with {values} ({len(ORDER)} with {ORDER} wanted)"))
	m = got.get("long")
	if m is None:
		out.append(("long", False, "the line didn't come"))
	else:
		at_return, after = int(m.group(1)), int(m.group(2))
		ok = (at_return, after) == (0, 1)
		out.append(("long", ok, f"done at the call's return {at_return}, after slSynch {after} (0 and 1 wanted)"))
	out.append(("end", got["end"], "the program's last line came" if got["end"] else "the program's last line didn't come"))
	return out


def main():
	parser = argparse.ArgumentParser(description="slSlaveFunc's test on the native emulator (#561).")
	parser.add_argument("build", help="the repository's build of the sdk (its CMakeCache.txt)")
	parser.add_argument("--control", choices=("master",), help="master: the functions called on the master")
	parser.add_argument("--keep", metavar="FOLDER", help="build and run in this folder and keep it")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()

	said = SYSTEM_MD.read_text(encoding="utf-8")
	unsaid = [s for s in SAID if s not in said]
	if unsaid:
		print(f"FAIL system.md no longer says: {unsaid[0]}")
		return 1

	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(f"sgl_slave: {e}")
		return 2
	if run.kind != "native":
		print("sgl_slave: --sci-out is the native emulator's (chevoz_headless, #149)", file=sys.stderr)
		return 2

	base = None
	try:
		sdk, entries = sci_project.sdk_folder(args.build)
		base = sci_project.folder(args.keep, "janus-sgl-slave-")
		extra = ["-DSGL_SLAVE_CONTROL=ON"] if args.control else ["-DSGL_SLAVE_CONTROL=OFF"]
		sci_project.build(entries, sdk / "tests" / "sgl_slave", base, extra)
		lines = sci_project.run_disc(run, base, "sgl_slave", FRAMES)
	except sci_project.ProjectError as e:
		print(e)
		return 1
	finally:
		if base is not None:
			sci_project.remove(args.keep, base)

	results = check(parse(lines))
	for name, ok, detail in results:
		print(f"{'ok  ' if ok else 'FAIL'} {name}: {detail}")

	if args.control:
		# The control must fail where it calls on the master and pass where that changes nothing.
		want = {"where": False, "order": True, "long": False, "end": True}
		wrong = [name for name, ok, _ in results if ok != want[name]]
		if wrong:
			print(f"FAIL the control: {', '.join(wrong)} didn't come out as the control's swap says")
			return 1
		print("control: the where and long checks fail and the others pass, as the swap says")
		return 0

	if all(ok for _, ok, _ in results):
		print("sgl_slave: slSlaveFunc runs on the slave with its argument, in order, and slSynch waits for it")
		return 0
	return 1


if __name__ == "__main__":
	sys.exit(main())
