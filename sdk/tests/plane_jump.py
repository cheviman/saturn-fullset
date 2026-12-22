#!/usr/bin/env python3
"""
Name:         plane_jump.py
Description:  plane_scroll_set's jumps (#861) on the native: builds sdk/tests/plane_jump from a reference build of the
              sdk, runs its disc and reads, for each jump, how many pattern names the call wrote and how many of the
              page's words aren't those of a plane that walked to the same place. The counts are worked out here from
              scroll_plane.h: map tile (x, y) is at page tile (x mod 64, y mod 64) and shows entry (x mod 64,
              y mod 48), so a page tile must be written when, and only when, what it shows can have changed: the rows
              and columns that enter once the window has moved by whole periods, or the page when a page or more is left.
              The jumps with no whole period in them are the control: half a period writes the whole page.
              Control: --sdk a tree before #861, whose library writes the whole page at every jump.
Version:      0.1.0
Created:      21-12-2026
Modified:     21-12-2026
Author:       Sebastian Toyos

    py sdk/tests/plane_jump.py <build of the sdk> [--sdk FOLDER] [--keep FOLDER] [the emulator's options, framecheck.py's]
"""

import argparse
import math
import re
import shutil
import sys
import tempfile
from pathlib import Path

import framecheck
from cart_intback import build_disc
from sci_out import parse_sci_out, read_cache

# main.c's sizes, in cells.
MAP_WIDTH = 64
MAP_HEIGHT = 48
PAGE = 64
JUMPS = 13
# SDK discs reach their program near frame 855; the thirteen jumps end well before.
FRAMES = 1500
LINE = re.compile(r"^jump (\w+) (-?\d+) (-?\d+) wrote (\d+) differ (\d+)$")


def rest(jump, map_side):
	"""The tiles a jump leaves to write once whole periods are taken off, the shorter way round: only a jump of a
	page or more is looked at for them (scroll_plane.c), as a shorter one writes less than a page already."""
	if abs(jump) < PAGE:
		return jump
	period = math.lcm(map_side, PAGE)
	left = jump % period
	return left if left < period - left else left - period


def writes(x, y):
	"""The page tiles that a jump of x by y cells must write."""
	x, y = abs(rest(x, MAP_WIDTH)), abs(rest(y, MAP_HEIGHT))
	if x >= PAGE or y >= PAGE:
		return PAGE * PAGE
	# The columns that enter and the rows that enter, each page tile counted once.
	return PAGE * PAGE - (PAGE - x) * (PAGE - y)


def main():
	parser = argparse.ArgumentParser(description="plane_scroll_set's jumps (#861).")
	parser.add_argument("reference", help="the reference build of the sdk (its CMakeCache.txt)")
	parser.add_argument("--sdk", metavar="FOLDER", help="build with this sdk/ and not the reference's")
	parser.add_argument("--keep", metavar="FOLDER", help="run in this folder and keep it")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()

	cache = Path(args.reference).resolve() / "CMakeCache.txt"
	if not cache.is_file():
		print(f"not found: {cache}")
		return 2
	entries = read_cache(cache)
	if args.sdk:
		entries["CMAKE_HOME_DIRECTORY"] = Path(args.sdk).resolve().as_posix()
	run = framecheck.resolve_run(args)
	if run.kind != "native":
		print("plane_jump.py: --sci-out is the native emulator's (#149)")
		return 2

	keep = Path(args.keep).resolve() if args.keep else None
	base = keep if keep else Path(tempfile.mkdtemp(prefix="janus-plane-jump-"))
	base.mkdir(parents=True, exist_ok=True)
	failed = 0
	try:
		failure = build_disc(entries, Path(__file__).resolve().parent / "plane_jump", base / "build")
		if failure:
			print(failure)
			return 1
		out = base / "sci-out.txt"
		code, _lines, stderr = framecheck.run_emulator(run, base / "build" / "plane_jump.cue", FRAMES,
			base / "screen.png", extra_args=["--sci-out", str(out)])
		if code != 0:
			print(f"FAIL the emulator ended with {code}: {stderr[-500:]}")
			return 1
		text = bytes(byte for _frame, cpu, _cycle, byte in parse_sci_out(out) if cpu == "master").decode("ascii", "replace")
		seen = 0
		for line in text.splitlines():
			m = LINE.match(line.strip())
			if not m:
				continue
			seen += 1
			x, y, wrote, differ = (int(v) for v in m.groups()[1:])
			want = writes(x, y)
			good = wrote == want and differ == 0
			failed += not good
			print(f"{'ok  ' if good else 'FAIL'} {m.group(1)} ({x}, {y}): {wrote} names written, "
				f"{'as' if wrote == want else 'not'} {want}; {differ} of the page's words wrong")
		if seen != JUMPS or "jump end" not in text:
			print(f"FAIL {seen} of {JUMPS} jumps seen: {text[-300:]!r}")
			failed += 1
	finally:
		if not keep:
			shutil.rmtree(base, ignore_errors=True)
	print("PASS" if not failed else f"{failed} failed")
	return 1 if failed else 0


if __name__ == "__main__":
	sys.exit(main())
