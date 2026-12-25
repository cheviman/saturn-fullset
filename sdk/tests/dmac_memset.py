#!/usr/bin/env python3
"""
Name:         dmac_memset.py
Description:  cpu_dmac_memset writes the count of bytes it is given, whatever it is (#1054)
Version:      0.1.0
Created:      25-12-2026
Modified:     25-12-2026
Author:       Sebastian Toyos

    py sdk/tests/dmac_memset.py <build> [--keep FOLDER] [--emulator native|PATH] [--config INI] [--bios us|eur|jp|PATH]
        [--bios-dir DIR]

<build> is the sdk's build tree: its toolchain and host tools build sdk/tests/dmac_memset, a project outside sdk/, in a
temporary folder (or --keep's). Its disc sets every count from 0 to 100 to work RAM, on a 32-byte boundary and 4 bytes
after one, and every even one to color RAM, over memory filled with another value, and prints how many bytes changed: the
count itself, each byte the value's. The control is the same disc without the last bytes: the counts that aren't a
multiple of 4, and only those, must fail. (The code before #1054 doesn't get past a count of 0: it is the DMAC's longest
transfer, over all of memory.)
"""

import argparse
import sys
from pathlib import Path

import framecheck
import sci_project

# The program starts near frame 855 and prints 800 bytes at 9600 bit/s.
FRAMES = 1300
COUNT_MAX = 100
# The parts, and the step of their counts.
PARTS = {"wram": 1, "wram+4": 1, "cram": 2}


def check(lines):
	"""{part: the counts that wrote something else, or None without its line}."""
	out = {}
	for part, step in PARTS.items():
		line = next((line for line in lines if line.startswith(part + ":")), None)
		wrote = [int(n) for n in line.split(":")[1].split()] if line else []
		want = list(range(0, COUNT_MAX + 1, step))
		out[part] = None if len(wrote) != len(want) else [(w, g) for w, g in zip(want, wrote) if w != g]
	return out


def main():
	parser = argparse.ArgumentParser(description="cpu_dmac_memset's count (#1054).")
	parser.add_argument("build", help="the sdk's build tree")
	parser.add_argument("--keep", metavar="FOLDER", help="build and run there and leave it")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()
	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(f"dmac_memset: {e}")
		return 2
	if run.kind != "native":
		print("dmac_memset: --sci-out is the native emulator's (chevoz_headless)")
		return 2

	base = None
	try:
		_sdk, entries = sci_project.sdk_folder(args.build)
		base = sci_project.folder(args.keep, "janus-dmac-memset-")
		sci_project.build(entries, Path(__file__).resolve().parent / "dmac_memset", base)
		printed = [sci_project.run_disc(run, base, f"dmac_memset{name}", FRAMES, until="end") for name in ("", "_control")]
	except sci_project.ProjectError as e:
		print(e)
		return 1
	finally:
		if base is not None:
			sci_project.remove(args.keep, base)

	failed = 0
	for part, wrong in check(printed[0]).items():
		failed += wrong is None or bool(wrong)
		said = "no line" if wrong is None else f"{len(wrong)} counts wrong {wrong[:4]}" if wrong else "every count exact"
		print(f"{'FAIL' if wrong is None or wrong else 'ok  '} {part}: {said}")
	for part, wrong in check(printed[1]).items():
		rest = [n for n in range(0, COUNT_MAX + 1, PARTS[part]) if n % 4]
		right = wrong is not None and [n for n, _g in wrong] == rest
		failed += not right
		print(f"{'ok  ' if right else 'FAIL'} control, {part}: " +
			(f"the {len(rest)} counts that aren't a multiple of 4 fail" if right else f"{wrong}"))
	print("PASS" if failed == 0 else f"FAIL {failed}")
	return 1 if failed else 0


if __name__ == "__main__":
	sys.exit(main())
