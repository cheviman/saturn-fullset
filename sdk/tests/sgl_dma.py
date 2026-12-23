#!/usr/bin/env python3
"""
Name:         sgl_dma.py
Description:  slDMACopy's and DMA_ScuMemCopy's cache test on the native emulator (#938): builds sdk/tests/sgl_dma
              against a reference build of the sdk, runs its disc with --sci-out and checks its lines
Version:      0.1.0
Created:      22-12-2026
Modified:     22-12-2026
Author:       Sebastian Toyos

What is checked, for each of the two calls with 64 bytes and with 8192: a destination the cache held before the copy
reads as the source afterwards, through the cache and in memory. A DMA writes memory and not the cache (SH7604
Hardware Manual 8.5.2, p. 227), so it is libsgl's purge that makes the first one right.

The control, --control nopurge, makes the copies with Janus's calls, which purge nothing: every case must read old
values through the cache and the source's in memory.

    py sdk/tests/sgl_dma.py <repository's build of the sdk> [--control nopurge] [--keep <folder>]
        [--emulator native|PATH] [--config INI] [--bios us|eur|jp|PATH] [--bios-dir DIR]
"""

import argparse
import re
import sys

import framecheck
import sci_project

# The program prints its five lines in half a second at 9600 bit/s once the BIOS hands over, near frame 855.
FRAMES = 1200
CASES = (("dmac", 64), ("dmac", 8192), ("scu", 64), ("scu", 8192))
LINE = re.compile(r"^(dmac|scu) bytes=(\d+) cache=(\d+) memory=(\d+)$")


def parse(lines):
	"""{(call, bytes): (longwords wrong through the cache, in memory)}, and whether the last line came."""
	got = {}
	for line in lines:
		m = LINE.match(line)
		if m is not None:
			got[(m.group(1), int(m.group(2)))] = (int(m.group(3)), int(m.group(4)))
	return got, "end" in lines


def check(got, end, control):
	"""(name, ok, detail) for each case and the last line."""
	out = []
	for case in CASES:
		name = f"{case[0]} {case[1]} bytes"
		if case not in got:
			out.append((name, False, "the line didn't come"))
			continue
		cache, memory = got[case]
		ok = (memory == 0) and ((cache > 0) if control else (cache == 0))
		out.append((name, ok, f"{cache} longwords old through the cache, {memory} in memory "
			f"({'some' if control else '0'} and 0 wanted)"))
	out.append(("end", end, "the program's last line came" if end else "the program's last line didn't come"))
	return out


def main():
	parser = argparse.ArgumentParser(description="slDMACopy's and DMA_ScuMemCopy's cache test (#938).")
	parser.add_argument("build", help="the repository's build of the sdk (its CMakeCache.txt)")
	parser.add_argument("--control", choices=("nopurge",), help="nopurge: the copies by calls that purge nothing")
	parser.add_argument("--keep", metavar="FOLDER", help="build and run in this folder and keep it")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()

	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(f"sgl_dma: {e}")
		return 2
	if run.kind != "native":
		print("sgl_dma: --sci-out is the native emulator's (chevoz_headless, #149)", file=sys.stderr)
		return 2

	base = None
	try:
		sdk, entries = sci_project.sdk_folder(args.build)
		base = sci_project.folder(args.keep, "janus-sgl-dma-")
		extra = ["-DSGL_DMA_CONTROL=ON"] if args.control else ["-DSGL_DMA_CONTROL=OFF"]
		sci_project.build(entries, sdk / "tests" / "sgl_dma", base, extra)
		lines = sci_project.run_disc(run, base, "sgl_dma", FRAMES)
	except sci_project.ProjectError as e:
		print(e)
		return 1
	finally:
		if base is not None:
			sci_project.remove(args.keep, base)

	results = check(*parse(lines), args.control is not None)
	for name, ok, detail in results:
		print(f"{'ok  ' if ok else 'FAIL'} {name}: {detail}")
	if not all(ok for _, ok, _ in results):
		return 1
	print("sgl_dma: " + ("the control reads old values, as it must" if args.control else
		"what the copies wrote is read through the cache"))
	return 0


if __name__ == "__main__":
	sys.exit(main())
