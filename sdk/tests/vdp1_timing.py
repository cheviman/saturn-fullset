#!/usr/bin/env python3
"""
Name:         vdp1_timing.py
Description:  The VDP1 timing disc's script (#428): runs sdk/tests/vdp1_timing's disc on an emulator, reads its
              record from the VDP2 VRAM dump and prints every case's cycles from the PTMR write to the draw end,
              and the COPR timelines. It checks what holds on any VDP1: the record was written, and every run saw
              its draw end command fetched (CEF). The console's figures go in CONSOLE from the disc's pages on the
              SAROO; until then there is nothing to compare the emulator's with.
              --control runs vdp1_timing_no_end, whose lists have no draw end command: every run must time out,
              and the script must say so.
Version:      0.1.0
Created:      03-12-2026
Modified:     03-12-2026
Author:       Sebastian Toyos
"""

import argparse
import pathlib
import re
import sys

import framecheck

# The disc boots in about 700 frames (an SDK disc's BIOS, measured at 664 on the native); the measurement takes a
# few fields, and the control's 123 runs time out at about nine fields each: 2,400 frames cover both.
FRAMES = 2400
VDP2_VRAM_SIZE = 0x80000

# The console's cycles from the PTMR write to the draw end, by case: (least, most) over the disc's runs, from the
# photos of its pages.
#? None yet: the disc has not been run on a console (#428).
CONSOLE = {}
# How far the emulator may be from the console's figure, in cycles: one pass of the disc's poll loop, which the
# runs' reads give, is the measurement's own grain.
#? To be set with the first console figures (#428).
CONSOLE_TOLERANCE = None


def parse_header(path):
	"""The defines and the cases of vdp1_timing_test.h."""
	text = pathlib.Path(path).read_text(encoding="utf-8")
	defines = {}
	for m in re.finditer(r"^#define\s+(VT_\w+)\s+(0x[0-9A-Fa-f]+|\d+)UL?\b", text, re.M):
		defines[m.group(1)] = int(m.group(2), 0)
	for m in re.finditer(r"^#define\s+(VT_\w+)\s+(0x[0-9A-Fa-f]+|\d+)\s*(//.*)?$", text, re.M):
		defines[m.group(1)] = int(m.group(2), 0)
	cases = re.findall(r"^\s*CASE\((\w+),", text, re.M)
	# The computed record offsets, as the header computes them.
	runs = defines["VT_CASE_COUNT"] * defines["VT_REPEATS"]
	defines["VT_W_TIMELINE"] = defines["VT_W_RUNS"] + defines["VT_RUN_WORDS"] * runs
	defines["VT_W_TIMELINE_COUNT"] = defines["VT_W_TIMELINE"] + 2 * defines["VT_TIMELINES"] * defines["VT_TIMELINE_ENTRIES"]
	defines["VT_W_DONE"] = defines["VT_W_TIMELINE_COUNT"] + defines["VT_TIMELINES"]
	defines["VT_RECORD_WORDS"] = defines["VT_W_DONE"] + 1
	timelines = [defines["VT_TIMELINE_CASE_%d" % t] for t in range(defines["VT_TIMELINES"])]
	return defines, cases, timelines


def read_record(dump_path, d):
	vram = pathlib.Path(dump_path).read_bytes()
	if len(vram) != VDP2_VRAM_SIZE:
		return None
	off = d["VT_RECORD_OFFSET"]
	return [int.from_bytes(vram[off + 4 * i:off + 4 * i + 4], "big") for i in range(d["VT_RECORD_WORDS"])]


def main(argv=None):
	parser = argparse.ArgumentParser(description="The VDP1 timing disc (#428).")
	parser.add_argument("build", help="the folder with vdp1_timing.cue (build/sdk/tests/vdp1_timing)")
	parser.add_argument("--control", action="store_true",
		help="run vdp1_timing_no_end: every run must time out")
	parser.add_argument("--out", default=None, help="output folder (default: <build>/vdp1_timing_out)")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args(argv)

	here = pathlib.Path(__file__).resolve().parent
	d, cases, timelines = parse_header(here / "vdp1_timing" / "vdp1_timing_test.h")
	if len(cases) != d["VT_CASE_COUNT"]:
		print("vdp1_timing: FAIL: the header has %d cases, VT_CASE_COUNT says %d" % (len(cases), d["VT_CASE_COUNT"]))
		return 1

	build = pathlib.Path(args.build)
	out = pathlib.Path(args.out) if args.out else build / "vdp1_timing_out"
	out.mkdir(parents=True, exist_ok=True)
	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(str(e), file=sys.stderr)
		return 2

	disc = "vdp1_timing_no_end" if args.control else "vdp1_timing"
	dump = out / ("dump_" + disc)
	code, _lines, stderr = framecheck.run_emulator(run, str(build / (disc + ".cue")), FRAMES,
		str(out / (disc + ".png")), dump_dir=str(dump))
	if code != 0:
		print(stderr, file=sys.stderr)
		return 2

	words = read_record(dump / "vdp2-vram.bin", d)
	fails = []
	if words is None:
		fails.append("no VDP2 VRAM dump")
	elif words[d["VT_W_MAGIC"]] != d["VT_MAGIC"]:
		fails.append("the record's magic is %08X: the disc didn't write it" % words[d["VT_W_MAGIC"]])
	elif words[d["VT_W_DONE"]] != d["VT_DONE"]:
		fails.append("the record has no done mark: the disc didn't finish")

	timed_out = 0
	if not fails:
		per_tick = d["VT_CYCLES_PER_TICK"]
		print("emulator: %s" % run)
		print("%-14s %9s %9s %6s  %s" % ("case", "min cyc", "max cyc", "reads", "console"))
		for k, name in enumerate(cases):
			ticks = []
			for r in range(d["VT_REPEATS"]):
				w = d["VT_W_RUNS"] + d["VT_RUN_WORDS"] * (k * d["VT_REPEATS"] + r)
				ticks.append((words[w], words[w + 1], words[w + 2]))
			outs = [t for t in ticks if t[0] == d["VT_TIMED_OUT"]]
			if outs:
				timed_out += len(outs)
				fails.append("%s: %d of %d runs saw no draw end" % (name, len(outs), len(ticks)))
				continue
			cycles = [t[0] * per_tick for t in ticks]
			console = CONSOLE.get(name)
			print("%-14s %9d %9d %6d  %s" % (name, min(cycles), max(cycles), ticks[0][1],
				"%d-%d" % console if console else "-"))
			if console and CONSOLE_TOLERANCE is not None:
				if abs(min(cycles) - console[0]) > CONSOLE_TOLERANCE or abs(max(cycles) - console[1]) > CONSOLE_TOLERANCE:
					fails.append("%s: %d-%d cycles, the console's %d-%d" % (name, min(cycles), max(cycles), *console))
		for t, k in enumerate(timelines):
			n = words[d["VT_W_TIMELINE_COUNT"] + t]
			changes = []
			for e in range(n):
				w = d["VT_W_TIMELINE"] + 2 * (t * d["VT_TIMELINE_ENTRIES"] + e)
				changes.append("%04X@%d" % (words[w], words[w + 1] * per_tick))
			print("COPR %s: %s" % (cases[k], " ".join(changes)))
		if not CONSOLE:
			print("vdp1_timing: no console figures yet (#428): the emulator's are printed, not compared")

	runs = d["VT_CASE_COUNT"] * d["VT_REPEATS"]
	if args.control:
		if timed_out == runs:
			print("vdp1_timing: the control was caught: all %d runs saw no draw end" % runs)
			return 0
		print("vdp1_timing: FAIL: the control was not caught: %d of %d runs timed out" % (timed_out, runs))
		for line in fails[:5]:
			print("vdp1_timing: FAIL: " + line)
		return 1
	for line in fails:
		print("vdp1_timing: FAIL: " + line)
	if fails:
		return 1
	print("vdp1_timing: passed (%d cases, every run saw its draw end)" % len(cases))
	return 0


if __name__ == "__main__":
	sys.exit(main())
