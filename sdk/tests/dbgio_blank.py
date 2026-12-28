#!/usr/bin/env python3
"""
Name:         dbgio_blank.py
Description:  Runs sdk/tests/dbgio_blank's discs on the native emulator: dbgio started and nothing printed must show
              nothing, with a plane's data at VRAM-B1's start (#1110), on both VDP2 devices. Before, the plane's dots
              showed all over the screen until the first flush. On 448 lines (the tall discs) the
              rows below the page's 32nd showed them after a flush too. The controls print a word, whose dots must show: dbgio's
              screen is on, and the frame would have the others'.
Version:      0.1.0
Created:      28-12-2026
Modified:     28-12-2026
Author:       Sebastian Toyos

    py sdk/tests/dbgio_blank.py <build>/tests/dbgio_blank [emulator options]
"""

import argparse
import collections
import pathlib
import sys
import tempfile

import framecheck

# SDK discs leave the BIOS near frame 855.
FRAMES = 1300
# main.c's back screen, RGB1555(1, 0, 0, 16): only its blue isn't 0.
BLUE = 2
# A disc and whether it prints.
DISCS = {"dbgio_blank": False, "dbgio_blank_async": False, "dbgio_blank_text": True, "dbgio_blank_async_text": True,
	"dbgio_blank_tall": False, "dbgio_blank_async_tall": False}


def judge(png, prints):
	"""What is wrong with a disc's frame, or None, and what it shows."""
	_, _, rgba = framecheck.read_rgba(png)
	dots = collections.Counter(bytes(rgba[i:i + 3]) for i in range(0, len(rgba), 4))
	back = next((dot for dot in dots if not dot[0] and not dot[1] and dot[BLUE]), None)
	others = sum(dots.values()) - dots[back]
	says = f"{others} of {sum(dots.values())} dots aren't the back screen's"
	if prints:
		return (None if others else "the word doesn't show"), says
	return (says if others else None), says


def main():
	parser = argparse.ArgumentParser(description="dbgio started, with nothing printed.")
	parser.add_argument("build", type=pathlib.Path)
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()
	run = framecheck.resolve_run(args)
	print(f"emulator: {run.path}")
	failed = 0
	with tempfile.TemporaryDirectory() as tmp:
		for disc, prints in DISCS.items():
			png = pathlib.Path(tmp) / f"{disc}.png"
			framecheck.run_emulator(run, str(args.build / f"{disc}.cue"), FRAMES, str(png))
			if not png.is_file():
				sys.exit(f"FAIL {disc}: the emulator wrote no frame")
			problem, says = judge(str(png), prints)
			failed += problem is not None
			print(f"{'ok  ' if problem is None else 'FAIL'} {disc}{' (control)' if prints else ''}: {problem or says}")
	print("dbgio_blank: " + ("FAIL" if failed else "nothing printed, nothing shown"))
	return 1 if failed else 0


if __name__ == "__main__":
	sys.exit(main())
