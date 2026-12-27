#!/usr/bin/env python3
"""
Name:         vdp1_timing_shrink.py
Description:  The third VDP1 timing disc (cheviman/saturn-chevoz#296, #226): runs vdp1_timing_shrink on the native
              emulator and reads its record from the VDP2 VRAM dump. The first five cases are the second disc's, whose
              console figures are known: those are checked, and every run must see its draw end. Every other case's
              cycles and dots are printed as the native gives them, to set beside the console's photos: they are not
              expected values.
Version:      0.1.0
Created:      26-12-2026
Modified:     26-12-2026
Author:       Sebastian Toyos

    py sdk/tests/vdp1_timing_shrink.py <folder with vdp1_timing_shrink.cue> --emulator <chevoz_headless> --bios <file>
"""

import argparse
import pathlib
import re
import sys
import tempfile

import framecheck
from vdp1_timing import PARTS_CONSOLE, PARTS_DOTS, PARTS_FRAMES, parse_header, read_record, tolerance

CONTROLS = ("END", "POLY_64", "SPR64_M0", "SCL_32", "SCL_W32")


def main():
	parser = argparse.ArgumentParser(description=__doc__)
	parser.add_argument("build", help="the folder with vdp1_timing_shrink.cue")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()
	headers = pathlib.Path(__file__).resolve().parent / "vdp1_timing"
	d, _, _ = parse_header(headers / "vdp1_timing_test.h", headers / "vdp1_timing_parts.h")
	# The third disc's header stands for the second's cases.
	text = (headers / "vdp1_timing_shrink.h").read_text(encoding="utf-8")
	cases = re.findall(r"^\s*CASE\((\w+),", text, re.M)
	d["VT_CASE_COUNT"] = int(re.search(r"^#define VT_CASE_COUNT\s+(\d+)", text, re.M).group(1))
	if len(cases) != d["VT_CASE_COUNT"]:
		sys.exit(f"FAIL: the header has {len(cases)} cases, VT_CASE_COUNT says {d['VT_CASE_COUNT']}")
	runs = d["VT_CASE_COUNT"] * d["VT_REPEATS"]
	d["VT_W_TIMELINE"] = d["VT_W_RUNS"] + d["VT_RUN_WORDS"] * runs
	d["VT_W_TIMELINE_COUNT"] = d["VT_W_TIMELINE"] + 2 * d["VT_TIMELINES"] * d["VT_TIMELINE_ENTRIES"]
	d["VT_W_DONE"] = d["VT_W_TIMELINE_COUNT"] + d["VT_TIMELINES"]
	d["VT_W_DOTS"] = d["VT_W_DONE"] + 1
	d["VT_RECORD_WORDS"] = d["VT_W_DOTS"] + d["VT_CASE_COUNT"]

	emu = framecheck.resolve_run(args)
	fails = []
	with tempfile.TemporaryDirectory() as tmp:
		tmp = pathlib.Path(tmp)
		code, _, stderr = framecheck.run_emulator(emu, str(pathlib.Path(args.build) / "vdp1_timing_shrink.cue"),
			PARTS_FRAMES, str(tmp / "shot.png"), dump_dir=str(tmp / "dump"))
		if code != 0:
			sys.exit(f"FAIL: the emulator exited {code}\n{stderr[-2000:]}")
		words = read_record(tmp / "dump" / "vdp2-vram.bin", d)
	if words is None or words[d["VT_W_MAGIC"]] != d["VT_MAGIC"] or words[d["VT_W_DONE"]] != d["VT_DONE"]:
		sys.exit("FAIL: the disc didn't finish its record")

	print("%-12s %9s %9s %6s %6s" % ("case", "min cyc", "max cyc", "reads", "dots"))
	for k, name in enumerate(cases):
		ticks, reads = [], 0
		for r in range(d["VT_REPEATS"]):
			w = d["VT_W_RUNS"] + d["VT_RUN_WORDS"] * (k * d["VT_REPEATS"] + r)
			ticks.append(words[w])
			reads = reads or words[w + 1]
		dots = words[d["VT_W_DOTS"] + k]
		if d["VT_TIMED_OUT"] in ticks:
			fails.append(f"{name}: a run saw no draw end")
			continue
		cycles = [t * d["VT_CYCLES_PER_TICK"] for t in ticks]
		print("%-12s %9d %9d %6d %6d" % (name, min(cycles), max(cycles), reads, dots))
		if name in CONTROLS:
			console = PARTS_CONSOLE[name]
			within = tolerance(min(cycles), reads) + tolerance(console[0], console[2])
			off = max(abs(min(cycles) - console[0]), abs(max(cycles) - console[1]))
			if off > within or dots != PARTS_DOTS[name]:
				fails.append(f"{name}: {min(cycles)}-{max(cycles)} cycles and {dots} dots, the console's "
					f"{console[0]}-{console[1]} and {PARTS_DOTS[name]}")
	for f in fails:
		print("FAIL", f)
	if not fails:
		print("ok   the five controls give the console's figures of the second disc")
	sys.exit(1 if fails else 0)


if __name__ == "__main__":
	main()
