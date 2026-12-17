"""
Name:         fix16_atan2.py
Description:  gamemath's fix16_atan2 over the circle (#735) on the native emulator: builds sdk/tests/fix16_atan2 from
              a reference build of the sdk, runs the disc with --sci-out, checks the angle the SH-2 gave for each of
              its points against Python's math.atan2 within the function's stated bound, and reports the cycles a
              call takes.
Version:      0.1.1
Created:      13-12-2026
Modified:     16-12-2026 (0.1.1: frames counted from power on with the console drive's boot, #832),
              13-12-2026
Author:       Sebastian Toyos

The reference is external: math.atan2(y, x) of the point's two fix16 words (their scale cancels), in angle_t units
(65536 a turn, gamemath/angle.h), compared modulo a turn. The bound is fix16_atan2's own (fix16_trig.h), the sum of
what each of its steps can lose, worked out below from the table's parameters (gen_atan.py):
- the final rounding to a unit: half a unit;
- the table's entries, each rounded to a quarter unit: an eighth of a unit;
- the line between two entries 1/256 of a ratio apart: at most h^2 / 8 times the largest |atan''| (3 sqrt(3) / 8, at
  a ratio of 1 / sqrt(3)), in units;
- the ratio from the division unit, truncated to 2^-16: at most 2^-16 times the largest atan' (1, at 0), in units;
- a point with a coordinate of -32768.0 (0x80000000), whose size doesn't fit the division unit's signed divisor:
  both sizes halved, which moves the ratio by under 2^-30.
That is 0.797 units, under one: the angle is the exact one or the next unit either side, about 0.0055 degrees.

The points are main.c's, rebuilt here: the named cases, the walk around a square (every angle) and the generator's
points (every size); the disc prints a hash of the points it took and the script needs it to match, so the
coverage cannot drift.

The control is the sdk before #735 (emu-join, e52f3cb3): its fix16_atan2 took the reduced eighth's ratio times an
eighth of a turn, off by up to 742 units, and fails. The same disc on it gives the cycles a call took before.

    py sdk/tests/fix16_atan2.py [reference] [--discs DIR] [--keep FOLDER] [emulator options]
"""

import argparse
import math
import subprocess
import sys
from pathlib import Path

import framecheck
import sci_project

DISC = "fix16_atan2"
# fix16_atan2's table and its generator, under the sdk folder.
GEN_ATAN = Path("janus/libjanus/gamemath/fix16/gen_atan.py")
# SDK discs reach their program near frame 855; the lines, about 21 KB at the SCI's 9600 bit/s
# (960 bytes a second), take about 22 seconds more.
FRAMES = 3180
LAST_LINE = "done"

WORD = 1 << 32
ANGLE_TURN = 1 << 16
FIX16_ONE = 1 << 16

# main.c's points.
NAMED = [
	(0x00000000, 0x00000000), (0x00000000, 0x00000001), (0x00000000, 0xFFFFFFFF), (0x00000001, 0x00000000),
	(0xFFFFFFFF, 0x00000000), (0x00000000, 0x80000000), (0x80000000, 0x00000000), (0x80000000, 0x80000000),
	(0x7FFFFFFF, 0x7FFFFFFF), (0x7FFFFFFF, 0x80000000), (0x80000000, 0x7FFFFFFF), (0x00000001, 0x7FFFFFFF),
	(0x7FFFFFFF, 0x00000001), (0xFFFFFFFF, 0x80000000), (0x00000001, 0x00000001), (0x00000001, 0xFFFFFFFF),
	(0xFFFFFFFF, 0xFFFFFFFF), (0xFFFFFFFF, 0x00000001), (0x00008000, 0x00010000), (0x000093CD, 0x00010000),
	(0x00008508, 0x00010000), (0x0000FFFF, 0x00010000), (0x00010000, 0x0000FFFF),
]
WALK_COUNT = 2048
WALK_HALF = 0x000A3D00
WALK_STEP = (WALK_HALF * 8) // WALK_COUNT
SEQUENCE_COUNT = 2048
SEQUENCE_SEED = 0x13572468
SEQUENCE_MUL = 1664525
SEQUENCE_ADD = 1013904223
SEQUENCE_Y_SHIFT_AT = 27
SEQUENCE_X_SHIFT_AT = 22
SEQUENCE_SHIFT_MASK = 0x1F
HASH_MUL = 31

# The bound's terms (the docstring's list), from gen_atan.py's table: 2^8 steps, entries in quarters of a unit.
UNITS_A_RADIAN = ANGLE_TURN / (2 * math.pi)
TABLE_STEP = 1 / 256
TABLE_ENTRY_ROUNDING = 1 / 8
ATAN_SECOND_MAX = 3 * math.sqrt(3) / 8
RATIO_TRUNCATION = 2 ** -16
HALVING = 2 ** -30
BOUND = 0.5 + TABLE_ENTRY_ROUNDING + (TABLE_STEP ** 2 / 8) * ATAN_SECOND_MAX * UNITS_A_RADIAN + \
	(RATIO_TRUNCATION + HALVING) * UNITS_A_RADIAN

# The FRT's divisor by TCR's CKS1-0: phi/8, /32, /128 (SH7604 hardware manual, TCR, p.302); FRC is 16 bits
# (11.2.1, p.298), so a timed pass must take fewer ticks than one wrap.
FRT_DIVISORS = {0: 8, 1: 32, 2: 128}
FRC_WRAP_TICKS = 0x10000


def signed(word):
	return word - WORD if word & 0x80000000 else word


def points():
	"""main.c's points, in its order, as (y, x) words."""
	out = list(NAMED)
	side = 2 * WALK_HALF
	for k in range(WALK_COUNT):
		p = k * WALK_STEP
		if p < side:
			x, y = WALK_HALF, -WALK_HALF + p
		elif p < 2 * side:
			x, y = WALK_HALF - (p - side), WALK_HALF
		elif p < 3 * side:
			x, y = -WALK_HALF, WALK_HALF - (p - 2 * side)
		else:
			x, y = -WALK_HALF + (p - 3 * side), -WALK_HALF
		out.append((y % WORD, x % WORD))
	state = SEQUENCE_SEED
	for _ in range(SEQUENCE_COUNT):
		state = (state * SEQUENCE_MUL + SEQUENCE_ADD) % WORD
		y = state
		state = (state * SEQUENCE_MUL + SEQUENCE_ADD) % WORD
		x = state
		state = (state * SEQUENCE_MUL + SEQUENCE_ADD) % WORD
		y_shift = (state >> SEQUENCE_Y_SHIFT_AT) & SEQUENCE_SHIFT_MASK
		x_shift = (state >> SEQUENCE_X_SHIFT_AT) & SEQUENCE_SHIFT_MASK
		out.append(((signed(y) >> y_shift) % WORD, (signed(x) >> x_shift) % WORD))
	return out


def points_hash(pts):
	h = 0
	for y, x in pts:
		h = (h * HASH_MUL + y) % WORD
		h = (h * HASH_MUL + x) % WORD
	return h


def off_units(y, x, got):
	"""How far the angle got is from math.atan2 of the point, in units, the shorter way round the turn."""
	exact = math.atan2(signed(y), signed(x)) * UNITS_A_RADIAN
	return ((got - exact + ANGLE_TURN / 2) % ANGLE_TURN) - ANGLE_TURN / 2


def parse(lines):
	"""(inputs, angles by index, cost fields) from the disc's lines."""
	inputs = None
	angles = {}
	cost = None
	for line in lines:
		fields = line.split()
		if not fields:
			continue
		if fields[0] == "inputs" and len(fields) == 3:
			inputs = (int(fields[1]), int(fields[2], 16))
		elif fields[0] == "a" and len(fields) >= 2:
			first = int(fields[1])
			for j, word in enumerate(fields[2:]):
				angles[first + j] = int(word, 16)
		elif fields[0] == "cost":
			cost = fields[1:]
	return inputs, angles, cost


def report_cost(cost):
	"""Prints the cycles a call takes and returns a problem or None."""
	if not cost or "/" not in cost:
		return f"no cost line: {cost}"
	try:
		calls, cks = int(cost[0]), int(cost[1])
		slash = cost.index("/")
		ticks = [int(t) for t in cost[2:slash]]
		empty = [int(t) for t in cost[slash + 1:]]
	except ValueError:
		return f"the cost line is not numbers: {cost}"
	if cks not in FRT_DIVISORS:
		return f"the FRT counted with CKS1-0 {cks}, not phi/8, /32 or /128"
	if any(t >= FRC_WRAP_TICKS for t in ticks + empty):
		return f"a pass took {max(ticks + empty)} ticks, one FRC wrap or more"
	divisor = FRT_DIVISORS[cks]
	print(f"cost: {calls} calls a pass, ticks at phi/{divisor} by pass {ticks}, empty passes {empty}; the last, "
		f"{(ticks[-1] - empty[-1]) * divisor / calls:.1f} cycles a call of fix16_atan2 "
		f"({ticks[-1] * divisor / calls:.1f} with its loop)")
	return None


def main():
	parser = argparse.ArgumentParser(description="gamemath's fix16_atan2 over the circle (#735) on the native "
		"emulator.")
	parser.add_argument("reference", nargs="?", help="the reference build of the sdk (its CMakeCache.txt)")
	parser.add_argument("--discs", metavar="DIR",
		help="take the disc from DIR (a kept run's <keep>/build) and build nothing")
	parser.add_argument("--keep", metavar="FOLDER", help="run in this folder and keep it")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()

	if not args.reference and not args.discs:
		parser.print_usage(sys.stderr)
		print("fix16_atan2.py: error: one of reference or --discs is required", file=sys.stderr)
		return 2

	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(f"fix16_atan2.py: {e}")
		return 2
	print(f"emulator: {run}")
	if run.kind != "native":
		print("fix16_atan2.py: --sci-out is the native emulator's (chevoz_headless, #149)", file=sys.stderr)
		return 2

	base = sci_project.folder(args.keep, "janus-fix16_atan2-")
	try:
		if args.discs:
			disc_base = Path(args.discs).resolve().parent
		else:
			disc_base = base
			sdk, entries = sci_project.sdk_folder(args.reference)
			# The table the reference builds is the one its generator writes (a tree before #735 has neither).
			gen = sdk / GEN_ATAN
			if gen.is_file():
				r = subprocess.run([sys.executable, str(gen), "--check"], capture_output=True, text=True)
				if r.returncode:
					print(f"FAIL {r.stdout.strip()}{r.stderr.strip()}")
					return 1
				print(f"ok   {r.stdout.strip()}")
			sci_project.build(entries, Path(__file__).resolve().parent / DISC, base)

		lines = sci_project.run_disc(run, disc_base, DISC, FRAMES, until=LAST_LINE)
		if LAST_LINE not in lines:
			print("FAIL the program did not reach its end\n" + "\n".join(lines[-5:]))
			return 1

		pts = points()
		inputs, angles, cost = parse(lines)
		if inputs != (len(pts), points_hash(pts)):
			print(f"FAIL the disc took other points: it printed {inputs}, the script has "
				f"({len(pts)}, {points_hash(pts):08X})")
			return 1

		failed = 0
		worst = (0.0, None)
		groups = {"named": (0, len(NAMED)), "walk": (len(NAMED), len(NAMED) + WALK_COUNT),
			"sequence": (len(NAMED) + WALK_COUNT, len(pts))}
		for group, (first, end) in groups.items():
			group_failed = 0
			group_worst = 0.0
			for i in range(first, end):
				y, x = pts[i]
				if i not in angles:
					group_failed += 1
					print(f"FAIL point {i} ({y:08X}, {x:08X}): no angle printed")
					continue
				off = off_units(y, x, angles[i])
				group_worst = max(group_worst, abs(off))
				if abs(off) > worst[0]:
					worst = (abs(off), i)
				if abs(off) > BOUND:
					group_failed += 1
					if group_failed <= 10:
						print(f"FAIL point {i} ({y:08X}, {x:08X}): {angles[i]:04X}, {off:+.3f} units from atan2")
			status = "FAIL" if group_failed else "ok  "
			print(f"{status} {group}: {end - first} points, {group_failed} past the bound, largest off "
				f"{group_worst:.3f} units")
			failed += group_failed
		if worst[1] is not None:
			y, x = pts[worst[1]]
			print(f"largest off: {worst[0]:.3f} units at point {worst[1]} ({y:08X}, {x:08X}); bound {BOUND:.3f}")

		problem = report_cost(cost)
		if problem:
			print(f"FAIL cost: {problem}")
			failed += 1

		if failed:
			print(f"FAIL {failed} of {len(pts)} points or checks")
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
