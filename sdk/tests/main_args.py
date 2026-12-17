#!/usr/bin/env python3
"""
Name:         main_args.py
Description:  The test of main's arguments (#499) on the native emulator: builds sdk/tests/main_args, runs the disc
              whose main is main(int, char *[]) with --sci-out and checks argc and argv against C17 5.1.2.2.1
Version:      0.2.1
Created:      08-12-2026
Modified:     16-12-2026 (0.2.1: frames counted from power on with the console drive's boot, #832),
              09-12-2026 (0.2.0: the runs stop on the program's last line, --sci-until, #621)
Author:       Sebastian Toyos

Why it is built this way (#499): the reference is C17 5.1.2.2.1, a host with no command line, as the Saturn is:
argc is 0 and argv[argc] a null pointer, argv points to an array the program may modify (p2), and the array is
somewhere in work RAM, where a program's data is (sdk/README.md's memory zones; map.h's HWRAM and LWRAM). The program
judges only the write it makes to argv[0]. Every disc is built with -Werror at the link, main_args_void, a main(void),
among them, so the build fails if LTO takes Janus's declaration of main for another type than either form.
The control, --control old-call, runs main_args_control, where main is called as Janus's start called it before
#499, with no arguments after the cache purge: argc and argv are whatever r4 and r5 held, and the run passes only
if the argc or the argv[0] check fails on them.

    py sdk/tests/main_args.py <repository's build of the sdk> [--control old-call] [--keep <folder>]
        [--emulator native|PATH] [--config INI] [--bios us|eur|jp|PATH] [--bios-dir DIR]
"""

import argparse
import re
import sys

import framecheck
import sci_project


# The program prints its lines in well under a second at 9600 bit/s once the BIOS hands over, near frame 855.
FRAMES = 1980

# Work RAM, where argv's array can be (map.h's HWRAM, LWRAM and their sizes).
WORK_RAM = ((0x06000000, 0x00100000), (0x00200000, 0x00100000))

# A pointer's alignment on the SH-2 (a longword).
POINTER_ALIGNMENT = 4

ARGC = re.compile(r'^argc (-?\d+)$')
ARGV = re.compile(r'^argv 0x([0-9a-f]{8})$')
ARGV0 = re.compile(r'^argv\[0\] (?:0x([0-9a-f]{8})|(unread))$')
WRITABLE = re.compile(r'^argv\[0\] writable (ok|bad)$')
VOID = "main(void) ran"
DONE = "main_args: done"
# The runs stop at the end of the frame DONE went out in, FRAMES only the cap (#621).


def in_work_ram(address):
	return any(base <= address < base + size for (base, size) in WORK_RAM)


def check(lines):
	"""The checks on main_args's lines: a list of (name, passed, detail)."""
	results = []
	argc = ARGC.match(lines[0]) if lines else None
	results.append(("argc is 0", bool(argc) and int(argc.group(1)) == 0, f"got {lines[0] if lines else None!r}"))
	argv = ARGV.match(lines[1]) if len(lines) > 1 else None
	address = int(argv.group(1), 16) if argv else None
	results.append(("argv points into work RAM", address is not None and in_work_ram(address)
		and address % POINTER_ALIGNMENT == 0, f"got {lines[1] if len(lines) > 1 else None!r}"))
	argv0 = ARGV0.match(lines[2]) if len(lines) > 2 else None
	results.append(("argv[0] is a null pointer", bool(argv0) and argv0.group(1) is not None
		and int(argv0.group(1), 16) == 0, f"got {lines[2] if len(lines) > 2 else None!r}"))
	if argv0 and argv0.group(2):
		results.append(("argv's array takes a write", False, "argv was not read through"))
		done_at = 3
	else:
		writable = WRITABLE.match(lines[3]) if len(lines) > 3 else None
		results.append(("argv's array takes a write", bool(writable) and writable.group(1) == "ok",
			f"got {lines[3] if len(lines) > 3 else None!r}"))
		done_at = 4
	results.append(("done", len(lines) > done_at and lines[done_at] == DONE,
		f"got {lines[done_at] if len(lines) > done_at else None!r}"))
	return results


def main():
	parser = argparse.ArgumentParser(description="The test of main's arguments (#499) on the native emulator.")
	parser.add_argument("build", help="the repository's build of the sdk (its CMakeCache.txt)")
	parser.add_argument("--keep", metavar="FOLDER", help="build and run in this folder and keep it")
	parser.add_argument("--control", choices=["old-call"],
		help="old-call: the control, main called with no arguments as before #499; the argc or the argv[0] check "
		"must FAIL")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()
	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(f"main_args: {e}")
		return 2
	print(f"emulator: {run}")
	if run.kind != "native":
		print("main_args: --sci-out is the native emulator's (chevoz_headless, #149)", file=sys.stderr)
		return 2

	base = None
	try:
		sdk, entries = sci_project.sdk_folder(args.build)
		base = sci_project.folder(args.keep, "janus-main-args-")
		# Every disc is built: main_args_void's build, with -Werror at its link, is the check of main(void).
		sci_project.build(entries, sdk / "tests" / "main_args", base)
		print("ok   main_args_void: built with -Werror at the link")
		void_lines = sci_project.run_disc(run, base, "main_args_void", FRAMES, until=DONE)
		void_ok = void_lines[:2] == [VOID, DONE]
		print(f"{'ok  ' if void_ok else 'FAIL'} main_args_void: main(void) ran" + ("" if void_ok else
			f": got {void_lines[:2]!r}"))
		disc = "main_args_control" if args.control else "main_args"
		lines = sci_project.run_disc(run, base, disc, FRAMES, until=DONE)
	except sci_project.ProjectError as e:
		print(e)
		return 1
	finally:
		if base is not None:
			sci_project.remove(args.keep, base)

	results = check(lines)
	for name, passed, detail in results:
		print(f"{'ok  ' if passed else 'FAIL'} {disc}: {name}" + ("" if passed else f": {detail}"))
	failed = {name for (name, passed, _) in results if not passed}
	if not void_ok:
		failed.add("main(void)")

	if args.control:
		# The old call leaves argc and argv to whatever r4 and r5 held: a control whose argc is 0 and whose argv
		# leads to a null pointer by chance changed nothing, and proves nothing.
		if not failed & {"argc is 0", "argv[0] is a null pointer"}:
			print("FAIL control: argc and argv[0] passed with main called the old way: the control proves nothing")
			return 1
		print(f"main_args: control: {len(failed)} of {len(results)} checks failed with main called the old way")
		return 0
	if failed:
		print(f"main_args: {len(failed)} checks failed")
		return 1
	print(f"main_args: {len(results) + 1} checks passed")
	return 0


if __name__ == "__main__":
	sys.exit(main())
