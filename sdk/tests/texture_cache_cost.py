#!/usr/bin/env python3
"""
Name:         texture_cache_cost.py
Description:  What the 2D layer's texture cache costs (#968): builds sdk/tests/texture_cache_cost from a reference
              build of the sdk, runs its disc on the native emulator with --sci-out and gives the cycles of a
              texture_cache_add with 100, 400 and 1400 textures held, its records in high and in low work RAM, when a
              gap fits, when it evicts and when it fails; an add's cost may not grow with the textures held. And of
              a texture_cache_add_end (#988) with 150 and 600 held, which walks the ones between its end and its place.
Version:      0.2.0
Created:      21-12-2026
Modified:     23-12-2026 (0.2.0: texture_cache_add_end's cases, #988)
Author:       Sebastian Toyos

The disc times each call alone, with the cache purged before it, and prints the ticks of each case (main.c says why and
how each is set up). The cases:

    fit     an add with a gap that fits: at 1400 textures it may cost FIT_GROWTH times what it costs at 100 (#968)
    evict   an add that evicts, in a full region: at most EVICT_GROWTH times
    fail    a frame's first add that fails, which walks every texture held: reported, not judged
    again   the same add again in the same frame, which fails by what that walk found: at most FIT_GROWTH times
    walk    texture_cache_stats_get, a walk of every texture held: the control

And of texture_cache_add_end, with 150 textures held (OutRunners' port's sprites) and with 600:

    near    into a gap at its own end, with no texture to walk: at 600 at most FIT_GROWTH times what it costs at 150
    over    over what lies at its own end, evicting it: at most EVICT_GROWTH times
    far     into that same gap from the other end, past every texture held, all kept: the most a placing walks.
            Reported; and what it costs over near, the walk alone, must grow at least END_WALK_GROWTH times

The controls: the walk, whose cost is known to go with the textures, must cost WALK_GROWTH times more at 1400 than at
100, or the probe wouldn't see an add that walks; the interval with nothing in it is what the probe itself adds, and is
taken off every figure; and each case runs twice, in the other order the second time, and must give the same ticks.

The figures are the emulator's, as good as its model of the bus is. //? The console hasn't run it: its low work RAM took
15.7 cycles a longword read through the cache against high work RAM's 3.4 (OutRunners' port, a US Model 2).

    py sdk/tests/texture_cache_cost.py <reference build of the sdk> [--keep FOLDER] [--emulator ...]
"""

import argparse
import re
import sys
from pathlib import Path

import framecheck
import sci_project

DISC = "texture_cache_cost"
# The disc's program starts near frame 855 and its cases take a few seconds of the console's time; FRAMES is only the
# cap (#621), and LAST_LINE, its main's last printf, ends the run.
FRAMES = 3180
LAST_LINE = "done"

COUNTS = (100, 400, 1400)
MEMORIES = ("high", "low")
CASES = ("fit", "evict", "fail", "again", "walk")
PASSES = 2
# main.c's TEST_ADDS and TEST_FAILS.
CALLS = {"fit": 64, "evict": 64, "fail": 8, "again": 8, "walk": 8, "near": 64, "over": 64, "far": 64}
# texture_cache_add_end's (#988): main.c's _end_counts, and its cases.
END_COUNTS = (150, 600)
END_CASES = ("near", "over", "far")
# Every line the disc must print, but for the pass and the memory.
LINES = ([(count, case) for count in COUNTS for case in CASES]
	+ [(count, case) for count in END_COUNTS for case in END_CASES])
# Where the records must be: high and low work RAM (map.h).
AREAS = {"high": range(0x06000000, 0x06100000), "low": range(0x00200000, 0x00300000)}

# #968's criterion: with a gap that fits, an add at 1400 textures within 20% of one at 100.
FIT_GROWTH = 1.20
# An add that evicts does the same work for each eviction, and how many it takes varies with what is the oldest: the
# three regions are different, so the evictions an add aren't equal. A walk of the textures would make it 14 times.
EVICT_GROWTH = 1.50
# 1400 textures walked against 100 is 14 times the work, less what a call costs whatever it walks.
WALK_GROWTH = 8
# 600 textures walked against 150 is 4 times the work, and what far costs over near is little else: a walk that stopped
# short, or a probe that didn't see it, would give less than 3.
END_WALK_GROWTH = 3
# The two passes do the same calls on the same records with the cache purged, so each gives the same ticks, but for the
# FRT's phase, one tick a call.
SAME_TICKS_A_CALL = 1
# How far the textures held may be from the count in the full regions, which have room for count textures of the average
# size: the sizes are random, and a hundred of them add up to some 8% more or less, twice that now and then, beside the
# gaps left between them.
HELD_WITHIN = 0.30
# A call must end within one wrap of the FRC to be read whole at interrupt mask 15 (cpu/perf.h).
WRAP_TICKS = 65536
# CCR's CE (SH7604 hardware manual, the cache's control register): the cache on.
CCR_CE = 0x01
# FRT cycles a tick by TCR's CKS1-0 (SH7604 hardware manual, 11.2.6).
FRT_DIVISORS = {0: 8, 1: 32, 2: 128}
# The SH-2's clock with 320 dots on NTSC, for the microseconds (cpu/frt.h, CPU_CLOCK_NTSC_320_HZ).
CLOCK_MHZ = 26.8741

START_RE = re.compile(r"ccr ([0-9A-F]{2}) cks (\d+) record (\d+) cache (\d+)")
RECORDS_RE = re.compile(r"records high ([0-9A-F]{8}) low ([0-9A-F]{8})")
NOTHING_RE = re.compile(r"nothing calls (\d+) ticks (\d+) most (\d+)")
CASE_RE = re.compile(r"pass (\d+) (high|low) (\d+) (fit|evict|fail|again|walk|near|over|far) calls (\d+) ticks (\d+)"
	r" most (\d+) evictions (\d+) held (\d+)")


class Results:
	"""What the disc printed: start's four numbers, the records' addresses, the empty interval and the cases, by
	(pass, memory, count, case)."""

	def __init__(self, lines):
		self.start = None
		self.records = None
		self.nothing = None
		self.cases = {}
		self.bad = []
		for line in lines:
			line = line.strip()
			if m := START_RE.fullmatch(line):
				self.start = (int(m.group(1), 16), *(int(g) for g in m.groups()[1:]))
			elif m := RECORDS_RE.fullmatch(line):
				self.records = dict(zip(MEMORIES, (int(g, 16) for g in m.groups())))
			elif m := NOTHING_RE.fullmatch(line):
				self.nothing = tuple(int(g) for g in m.groups())
			elif m := CASE_RE.fullmatch(line):
				key = (int(m.group(1)), m.group(2), int(m.group(3)), m.group(4))
				self.cases[key] = dict(zip(("calls", "ticks", "most", "evictions", "held"),
					(int(g) for g in m.groups()[4:])))
			elif line.startswith("bad "):
				self.bad.append(line)

	def problem(self):
		"""Why the figures can't be read, or None."""
		if self.bad:
			return f"the disc could not set a case up: {'; '.join(self.bad)}"
		if self.start is None or self.records is None or self.nothing is None:
			return "no ccr, records or nothing line"
		if self.start[1] not in FRT_DIVISORS:
			return f"the FRT counted with CKS1-0 {self.start[1]}, not phi/8, /32 or /128"
		missing = [f"pass {p} {memory} {count} {case}" for p in range(PASSES) for memory in MEMORIES
			for count, case in LINES if (p, memory, count, case) not in self.cases]
		return f"no line for {', '.join(missing)}" if missing else None


class Judge:
	"""Prints each check's line and counts the ones that failed."""

	def __init__(self):
		self.failed = 0

	def check(self, good, text):
		print(f"{'ok  ' if good else 'FAIL'} {text}")
		self.failed += 0 if good else 1


def report(results):
	"""Prints the cycles of each case and the checks; returns how many checks failed."""
	ccr, cks, record, cache = results.start
	tick = FRT_DIVISORS[cks]
	nothing = results.nothing[1] / results.nothing[0]

	def cycles(memory, count, case):
		"""A call's cycles, the mean of the two passes, less the empty interval's."""
		runs = [results.cases[p, memory, count, case] for p in range(PASSES)]
		return (sum(r["ticks"] for r in runs) / sum(r["calls"] for r in runs) - nothing) * tick

	print(f"{tick} cycles a tick; CCR {ccr:02X}; {record} bytes a record, {cache} the cache's struct; the empty interval"
		f" {nothing * tick:.0f} cycles, taken off")
	for memory in MEMORIES:
		for count in COUNTS:
			figures = "  ".join(f"{case} {cycles(memory, count, case):8.0f}" for case in CASES)
			evict = results.cases[0, memory, count, "evict"]
			print(f"{memory:4} work RAM, {count:4} textures, cycles a call: {figures}"
				f"  ({evict['evictions'] / evict['calls']:.2f} evictions an add, {evict['held']} held)")
	for memory in MEMORIES:
		for count in END_COUNTS:
			figures = "  ".join(f"{case} {cycles(memory, count, case):8.0f}" for case in END_CASES)
			over = results.cases[0, memory, count, "over"]
			walked = (cycles(memory, count, "far") - cycles(memory, count, "near")) / count
			print(f"{memory:4} work RAM, {count:4} textures, from an end, cycles a call: {figures}  ({walked:.1f} a texture"
				f" walked, {over['evictions'] / over['calls']:.2f} evictions an add over, {over['held']} held)")
	print("for texture_cache.h and the skill's layer2d.md, microseconds an add at 1400 textures, 320 dots on NTSC: "
		+ "; ".join(f"{memory} work RAM: " + ", ".join(f"{case} {cycles(memory, 1400, case) / CLOCK_MHZ:.0f}"
			for case in ("fit", "evict", "fail")) for memory in MEMORIES))
	print(f"and for texture_cache_add_end, at {END_COUNTS[0]} and {END_COUNTS[1]} textures: "
		+ "; ".join(f"{memory} work RAM: " + ", ".join(f"{case} "
			+ " and ".join(f"{cycles(memory, count, case) / CLOCK_MHZ:.0f}" for count in END_COUNTS)
			for case in END_CASES) for memory in MEMORIES))

	judge = Judge()
	judge.check(ccr & CCR_CE, f"the cache is on (CCR {ccr:02X})")
	for memory in MEMORIES:
		address = results.records[memory]
		judge.check(address in AREAS[memory], f"the records of {memory} work RAM are at {address:08X}")
	longest = max([results.nothing[2]] + [r["most"] for r in results.cases.values()])
	judge.check(longest < WRAP_TICKS, f"every call under one FRC wrap: the longest {longest} ticks of {WRAP_TICKS}")

	wrong = [f"{memory} {count} {case}: {r['calls']}" for (_, memory, count, case), r in results.cases.items()
		if r["calls"] != CALLS[case]]
	judge.check(not wrong, f"the calls of each case are the disc's {CALLS}" + "".join(f"; {w}" for w in wrong))

	apart = []
	for memory in MEMORIES:
		for count, case in LINES:
			a, b = (results.cases[p, memory, count, case] for p in range(PASSES))
			if abs(a["ticks"] - b["ticks"]) > SAME_TICKS_A_CALL * a["calls"] or a["evictions"] != b["evictions"] \
					or a["held"] != b["held"]:
				apart.append(f"{memory} {count} {case}: {a} and {b}")
	judge.check(not apart, f"control, each case twice, in the other order: the same ticks within {SAME_TICKS_A_CALL} a call"
		+ "".join(f"; {x}" for x in apart))

	wrong = []
	for (_, memory, count, case), r in results.cases.items():
		gap = case in ("fit", "near", "far")
		if gap and (r["held"] != count or r["evictions"] != 0):
			wrong.append(f"{memory} {count} {case}: {r['held']} held, {r['evictions']} evictions")
		elif not gap and abs(r["held"] - count) > HELD_WITHIN * count:
			wrong.append(f"{memory} {count} {case}: {r['held']} held")
		elif case in ("evict", "over") and r["evictions"] < r["calls"]:
			wrong.append(f"{memory} {count} {case}: {r['evictions']} evictions in {r['calls']} adds")
	judge.check(not wrong, "each case is what it says: the count held (within"
		f" {HELD_WITHIN:.0%} in the full regions), no eviction where a gap fits, one or more in each add that evicts"
		+ "".join(f"; {w}" for w in wrong))

	least, most = COUNTS[0], COUNTS[-1]
	for memory in MEMORIES:
		growth = {case: cycles(memory, most, case) / cycles(memory, least, case) for case in CASES}
		judge.check(growth["walk"] >= WALK_GROWTH, f"control, {memory} work RAM: a walk of the textures costs"
			f" {growth['walk']:.2f} times more at {most} than at {least} (at least {WALK_GROWTH})")
		judge.check(growth["fit"] <= FIT_GROWTH, f"{memory} work RAM, a gap that fits: {growth['fit']:.2f} times at {most}"
			f" what it costs at {least} (at most {FIT_GROWTH:.2f})")
		judge.check(growth["evict"] <= EVICT_GROWTH, f"{memory} work RAM, evictions: {growth['evict']:.2f} times at {most}"
			f" what they cost at {least} (at most {EVICT_GROWTH:.2f})")
		judge.check(growth["again"] <= FIT_GROWTH, f"{memory} work RAM, a failure the frame knows already:"
			f" {growth['again']:.2f} times at {most} what it costs at {least} (at most {FIT_GROWTH:.2f})")

	least, most = END_COUNTS
	for memory in MEMORIES:
		near, over = (cycles(memory, most, case) / cycles(memory, least, case) for case in ("near", "over"))
		walk_least, walk_most = (cycles(memory, count, "far") - cycles(memory, count, "near") for count in END_COUNTS)
		judge.check(near <= FIT_GROWTH, f"{memory} work RAM, from an end into a gap there: {near:.2f} times at {most} what"
			f" it costs at {least} (at most {FIT_GROWTH:.2f})")
		judge.check(over <= EVICT_GROWTH, f"{memory} work RAM, from an end over what lies there: {over:.2f} times at {most}"
			f" what it costs at {least} (at most {EVICT_GROWTH:.2f})")
		judge.check(walk_least > 0 and walk_most >= END_WALK_GROWTH * walk_least, f"control, {memory} work RAM: the walk"
			f" to a gap at the other end is {walk_most:.0f} cycles at {most} and {walk_least:.0f} at {least} (at least"
			f" {END_WALK_GROWTH} times more)")
	return judge.failed


def main():
	parser = argparse.ArgumentParser(description="What the 2D layer's texture cache costs (#968).")
	parser.add_argument("reference", help="the reference build of the sdk (its CMakeCache.txt)")
	parser.add_argument("--keep", metavar="FOLDER", help="run in this folder and keep it")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()

	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(f"texture_cache_cost.py: {e}")
		return 2
	print(f"emulator: {run}")
	if run.kind != "native":
		print("texture_cache_cost.py: --sci-out is the native emulator's (chevoz_headless, #149)", file=sys.stderr)
		return 2

	base = sci_project.folder(args.keep, f"janus-{DISC}-")
	try:
		sdk, entries = sci_project.sdk_folder(args.reference)
		print(f"sdk: {sdk}")
		sci_project.build(entries, Path(__file__).resolve().parent / DISC, base)
		lines = sci_project.run_disc(run, base, DISC, FRAMES, until=LAST_LINE)
		if LAST_LINE not in lines:
			print(f"FAIL {DISC}: the program did not reach its end")
			print("\n".join(lines[-5:]))
			return 1
		results = Results(lines)
		problem = results.problem()
		if problem:
			print(f"FAIL {DISC}: {problem}")
			return 1
		failed = report(results)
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
