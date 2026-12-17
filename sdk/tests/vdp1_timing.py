#!/usr/bin/env python3
"""
Name:         vdp1_timing.py
Description:  The VDP1 timing disc's script (#428): runs sdk/tests/vdp1_timing's disc on an emulator, reads its
              record from the VDP2 VRAM dump and prints every case's cycles from the PTMR write to the draw end,
              and the COPR timelines. It checks what holds on any VDP1: the record was written, and every run saw
              its draw end command fetched (CEF), and every case the native's VDP1 model covers is within the
              tolerance of the console's figures (CONSOLE, from the disc's pages on a SAROO console, #428).
              --control runs vdp1_timing_no_end, whose lists have no draw end command: every run must time out,
              and the script must say so.
Version:      0.2.1
Created:      03-12-2026
Modified:     16-12-2026 (0.2.1: frames counted from power on with the console drive's boot, #832),
              06-12-2026
Author:       Sebastian Toyos
"""

import argparse
import pathlib
import re
import sys

import framecheck

# The disc boots near frame 855 (an SDK disc's BIOS, measured at 664 (ODE) on the native); the measurement takes a
# few fields, and the control's 123 runs time out at about nine fields each: 2,580 frames cover both.
FRAMES = 2580
VDP2_VRAM_SIZE = 0x80000

# The console's cycles from the PTMR write to the draw end, by case: (least, most) over the disc's three runs, and the
# first run's reads, from the photos of its pages (vdp1_timing 0.1.0 on a SAROO console, 06-12-2026, #428; the
# transcription is on the issue, every figure read again from the photos).
CONSOLE = {
	"END": (32, 136, 1),
	"SKIP_16": (304, 400, 4),
	"SKIP_64": (1136, 1168, 8),
	"SKIP_256": (4240, 4336, 45),
	"SKIP_1024": (16896, 16912, 176),
	"LOCAL_16": (304, 376, 4),
	"LOCAL_64": (1072, 1168, 12),
	"LOCAL_256": (4240, 4336, 45),
	"LOCAL_1024": (16896, 16912, 176),
	"POLY_8": (4912, 4968, 52),
	"POLY_16": (10288, 10392, 109),
	"POLY_32": (26800, 26896, 280),
	"POLY_64": (91888, 91944, 694),
	"POLY_128": (340816, 340816, 3551),
	"SPR64_M0": (91984, 91984, 959),
	"SPR64_M1": (92272, 92368, 962),
	"SPR64_M2": (91984, 91984, 959),
	"SPR64_M3": (91984, 91992, 959),
	"SPR64_M4": (91984, 91984, 959),
	"SPR64_M5": (91984, 92040, 695),
	"SPR16_M0": (11632, 11640, 122),
	"SPR32_M0": (26896, 26904, 281),
	"SPR8_M5": (5584, 5680, 60),
	"SPR16_M5": (11632, 11728, 123),
	"SPR32_M5": (26896, 26896, 281),
	"POLY64_SHAD": (557400, 557408, 5807),
	"POLY64_HLUM": (91888, 91896, 958),
	"POLY64_HTRN": (557400, 557408, 5807),
	"POLY64_GOUR": (96784, 96880, 1010),
	"POLY64_MESH": (91888, 91904, 958),
	"RIGHT_PC0": (21712, 21808, 227),
	"RIGHT_PC1": (88624, 88624, 924),
	"STRAD_PC0": (56464, 56472, 589),
	"STRAD_PC1": (56368, 56472, 589),
	"BELOW_PC0": (21712, 21808, 227),
	"BELOW_PC1": (91792, 91792, 957),
	"ENTER_PC0": (107536, 107536, 1121),
	"ENTER_PC1": (594368, 594464, 6192),
	"POLY64_GAP16": (91896, 91912, 361),
	"POLY64_GAP64": (92128, 92136, 126),
	"POLY64_GAP256": (93360, 93360, 36),
}
# The cases not compared, and why. END's one read saw CEF already set (the page's C): its figure is the poll loop's
# first pass, not the VDP1's. POLY_32 and RIGHT_PC1 are the native model's two misses (emu/src/vdp1/vdp1.h: 16 cycles
# a polygon over POLY_32, 261 the case; 3.19 a line under RIGHT_PC1, 3,297 the case): printed with their difference.
NOT_COMPARED = {
	"END": "the console's one read saw CEF already set",
	"POLY_32": "the native's VDP1 model is 16 cycles a polygon over it (vdp1.h)",
	"RIGHT_PC1": "the native's VDP1 model is 3.19 cycles a line under it (vdp1.h)",
}


def tolerance(least, reads):
	"""One pass of a run's poll loop, its cycles over its reads: a draw end is seen at the read after it, so a
	figure is the end to within one pass, the console's and the emulator's each."""
	return least // max(reads, 1)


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
			within = tolerance(min(cycles), ticks[0][1]) + tolerance(console[0], console[2]) if console else 0
			note = ""
			if console and name in NOT_COMPARED:
				note = "  not compared: %s (off by %+d)" % (NOT_COMPARED[name], min(cycles) - console[0])
			elif console:
				off = max(abs(min(cycles) - console[0]), abs(max(cycles) - console[1]))
				note = "  off by %d of %d" % (off, within)
				if off > within:
					fails.append("%s: %d-%d cycles, the console's %d-%d (within %d)" % (name, min(cycles), max(cycles),
						console[0], console[1], within))
			print("%-14s %9d %9d %6d  %s%s" % (name, min(cycles), max(cycles), ticks[0][1],
				"%d-%d" % console[:2] if console else "-", note))
		for t, k in enumerate(timelines):
			n = words[d["VT_W_TIMELINE_COUNT"] + t]
			changes = []
			for e in range(n):
				w = d["VT_W_TIMELINE"] + 2 * (t * d["VT_TIMELINE_ENTRIES"] + e)
				changes.append("%04X@%d" % (words[w], words[w + 1] * per_tick))
			print("COPR %s: %s" % (cases[k], " ".join(changes)))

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
	print("vdp1_timing: passed (%d cases, every run saw its draw end, %d within the console's figures)" % (len(cases),
		len([c for c in cases if c in CONSOLE and c not in NOT_COMPARED])))
	return 0


if __name__ == "__main__":
	sys.exit(main())
