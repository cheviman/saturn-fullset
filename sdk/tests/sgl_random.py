#!/usr/bin/env python3
"""
Name:         sgl_random.py
Description:  slRandom (#774) on the native emulator: builds sdk/tests/sgl_random against a reference build of the sdk,
              runs its three discs with --sci-out and checks their lines against the generator of spec/sgl/sprite.md
Version:      0.1.0
Created:      25-12-2026
Modified:     25-12-2026
Author:       Sebastian Toyos

The generator (sprite.md, "The generator" and "slRandom", whose sentences are checked there word for word):
S' = S x 1103515245 + 12345 modulo 2^32, one step for each slRandom and each slSynch and five for slInitSystem, and a
value of (S + 8000H) >> 16 of the S it steps from, with the carry: 00010000H from FFFF8000H on. The program calls it
three times before slInitSystem, once after it, and then 400000 times in a row after 8 slSynch, the measurement's count.
Its row starts at another state than the measurement's (the calls before it are steps too), so the values are the
rule's, and the rule is checked here first against the six values and the four states sprite.md gives.

The two controls must fail their part and nothing else: sgl_random_step (slInitSystem's steps one less) everything
after slInitSystem, sgl_random_carry the 1.0s and their blocks.

    py sdk/tests/sgl_random.py <repository's build of the sdk> [--keep <folder>]
        [--emulator native|PATH] [--config INI] [--bios us|eur|jp|PATH] [--bios-dir DIR]
"""

import argparse
import sys
from pathlib import Path

import framecheck
import sci_project

# The program prints its last line near frame 1000 (the native's boot ends near 855).
FRAMES = 1800
SPRITE_MD = Path(__file__).resolve().parent.parent.parent / "spec" / "sgl" / "sprite.md"
SAID = (
	"S' = S × 1103515245 + 12345, modulo 2^32",
	"Each slRandom and each slSynch moves it one step, slInitSystem five, slWindow none; slRandom's value is S's upper 16 bits rounded, (S + 8000H) >> 16, of the S it steps from.",
	"three slRandom calls before it are still in S after it",
	"so 0 when S is below 8000H and 1.0 (00010000H) when it is FFFF8000H or more",
	"among them 4 a program whose state is FFFF8000H or more (FFFFBA6DH, FFFFC28BH, FFFF8129H and FFFFA30DH), all 00010000H. The first six: 0000961C, 0000261F, 0000525F, 00006513, 00007E71, 0000E679.",
)
MULTIPLIER = 1103515245
INCREMENT = 12345
MASK = 0xFFFFFFFF
ONE = 0x10000
# The measurement's row (sprite.md, "slRandom"): 13 steps after 0
MEASURED_STEPS = 13
MEASURED_FIRST = [0x961C, 0x261F, 0x525F, 0x6513, 0x7E71, 0xE679]
MEASURED_ONES = [0xFFFFBA6D, 0xFFFFC28B, 0xFFFF8129, 0xFFFFA30D]
# main.c's numbers, the same names
EARLY = 3
SYNCHS = 8
CALLS = 400000
FIRST = 6
BLOCK = 4000
INIT_STEPS = 5
FNV_OFFSET = 2166136261
FNV_PRIME = 16777619


def states(steps, count):
	"""The states a row of count calls steps from, steps after 0."""
	s = 0
	for _ in range(steps):
		s = (s * MULTIPLIER + INCREMENT) & MASK
	row = []
	for _ in range(count):
		row.append(s)
		s = (s * MULTIPLIER + INCREMENT) & MASK
	return row


def value(s):
	return (s + 0x8000) >> 16


def expected():
	"""The program's lines by part."""
	lines = {"early": [f"early {k} {value(s):08x}" for k, s in enumerate(states(0, EARLY))]}
	lines["after"] = [f"after {value(states(EARLY + INIT_STEPS, 1)[0]):08x}"]
	row = [value(s) for s in states(EARLY + INIT_STEPS + 1 + SYNCHS, CALLS)]
	lines["first"] = [f"first {k} {v:08x}" for k, v in enumerate(row[:FIRST])]
	lines["one"] = [f"one {k}" for k, v in enumerate(row) if v == ONE]
	lines["block"] = []
	for at in range(0, CALLS, BLOCK):
		h = FNV_OFFSET
		for v in row[at:at + BLOCK]:
			h = ((h ^ v) * FNV_PRIME) & MASK
		lines["block"].append(f"block {at // BLOCK} {h:08x}")
	lines["end"] = ["end"]
	return lines


def check(name, got, want):
	"""{part: whether it came out right}, printed."""
	right = {}
	for part, lines in want.items():
		mine = [line for line in got if line.split(" ")[0] == part]
		same = sum(a == b for a, b in zip(mine, lines))
		right[part] = mine == lines
		print(f"{'ok  ' if right[part] else 'FAIL'} {name} {part}: {same} of {len(lines)}" +
			(f", {len(mine)} printed" if len(mine) != len(lines) else ""))
	return right


def main():
	parser = argparse.ArgumentParser(description="slRandom (#774) on the native emulator.")
	parser.add_argument("build", help="the repository's build of the sdk (its CMakeCache.txt)")
	parser.add_argument("--keep", metavar="FOLDER", help="build and run in this folder and keep it")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()

	said = SPRITE_MD.read_text(encoding="utf-8")
	unsaid = [s for s in SAID if s not in said]
	if unsaid:
		print(f"FAIL sprite.md no longer says: {unsaid[0]}")
		return 1
	measured = states(MEASURED_STEPS, CALLS)
	if [value(s) for s in measured[:FIRST]] != MEASURED_FIRST or [s for s in measured if value(s) == ONE] != MEASURED_ONES:
		print("FAIL this script's rule doesn't give sprite.md's six values and four states")
		return 1

	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(f"sgl_random: {e}")
		return 2
	if run.kind != "native":
		print("sgl_random: --sci-out is the native emulator's (chevoz_headless, #149)", file=sys.stderr)
		return 2

	want = expected()
	base = None
	try:
		sdk, entries = sci_project.sdk_folder(args.build)
		base = sci_project.folder(args.keep, "janus-sgl-random-")
		sci_project.build(entries, sdk / "tests" / "sgl_random", base, [])
		right = {name: check(name, sci_project.run_disc(run, base, name, FRAMES, until="end"), want)
			for name in ("sgl_random", "sgl_random_step", "sgl_random_carry")}
	except sci_project.ProjectError as e:
		print(e)
		return 1
	finally:
		if base is not None:
			sci_project.remove(args.keep, base)

	wrong = {
		"sgl_random": set(),
		"sgl_random_step": {"after", "first", "one", "block"},
		"sgl_random_carry": {"one", "block"},
	}
	failed = 0
	for name, parts in wrong.items():
		if {part for part, ok in right[name].items() if not ok} != parts:
			print(f"FAIL {name}: the parts that are wrong must be {sorted(parts) or 'none'}")
			failed += 1
	if failed:
		return 1
	print("PASS sgl_random: slRandom is sprite.md's generator in every call, and each control fails its part")
	return 0


if __name__ == "__main__":
	sys.exit(main())
