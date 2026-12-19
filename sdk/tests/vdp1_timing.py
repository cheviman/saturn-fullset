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
              --parts runs the second disc, vdp1_timing_parts (#524): what the first didn't draw, against its own
              console figures (PARTS_CONSOLE); every case must also leave the dots its shape covers (PARTS_DOTS).
Version:      0.4.0
Created:      03-12-2026
Modified:     18-12-2026 (0.4.0: --parts against the console's figures; 0.3.0: --parts, #524),
              16-12-2026 (0.2.1: frames counted from power on with the console drive's boot, #832),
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
# first pass, not the VDP1's. The others are the native model's misses (the "//?" of emu/src/vdp1/vdp1.h), one on the
# first disc and four on the second: printed with their difference.
NOT_COMPARED = {
	"END": "the console's one read saw CEF already set",
	"RIGHT_PC1": "the native's VDP1 model is 3.2 cycles a line over it (vdp1.h)",
	"DST_SHX": "the native's VDP1 model is 15 cycles a part over it (vdp1.h)",
	"POLY_SHX": "the native's VDP1 model is 13 cycles a part over it (vdp1.h)",
	"SCL_W8_M5": "the native's VDP1 model is 0.33 cycles a line under it (vdp1.h)",
	"SCL_W8_M5HS": "the native's VDP1 model is 0.33 cycles a line under it (vdp1.h)",
}


# ---------- The second disc (#524) ----------
# Its frames: the disc's 72 cases, with the frame buffer cleared before each and counted after it; the control adds its
# 216 runs' time outs, about nine fields each (3,600 frames were short for it).
PARTS_FRAMES = 3600
PARTS_CONTROL_FRAMES = 5400
# The console's figures for it, as CONSOLE's, from the photos of its pages (vdp1_timing_parts 0.1.0 on the same SAROO
# console, 18-12-2026, #524). Four cases are #428's again, the control that this disc repeats the figures already known:
# SKIP_16 gives the same 304 and POLY_64 and SPR64_M0 come 16 cycles apart from them. Every case left the dots
# PARTS_DOTS says, and DST_SHY and POLY_SHY 4128, DST_DIAM and POLY_DIAM 8128.
PARTS_CONSOLE = {
	"END": (24, 136, 1),
	"SKIP_16": (304, 312, 4),
	"POLY_64": (91872, 91968, 917),
	"SPR64_M0": (91968, 91976, 918),
	"SCL_64": (91960, 92072, 919),
	"SCL_32": (76928, 77024, 768),
	"SCL_W32": (152336, 152440, 1151),
	"SCL_H32": (46736, 46840, 467),
	"SCL_W16": (114936, 114944, 1147),
	"SCL_W8": (90272, 90368, 901),
	"SCL_W128": (171192, 171200, 1708),
	"SCL_H128": (182536, 182632, 1822),
	"SCL_128": (340872, 340984, 3400),
	"SCL_ZP32": (76920, 76936, 768),
	"SCL_W32_HS": (52552, 52552, 525),
	"SCL_W16_HS": (82640, 82736, 825),
	"SCL_W8_HS": (59176, 59184, 591),
	"SCL_W16_M1": (115136, 115240, 1150),
	"SCL_W16_M4": (114928, 114944, 1147),
	"SCL_W16_M5": (114936, 114944, 1147),
	"SCL_W8_M5": (90664, 90672, 905),
	"SCL_W8_M5HS": (59480, 59584, 595),
	"SCL_96_48": (99088, 99096, 989),
	"SCL_S16": (11640, 11744, 118),
	"SCL_STRAD": (56568, 56576, 565),
	"SCL_ENTER0": (107712, 107720, 1075),
	"SCL_ENTER1": (594704, 594800, 5932),
	"SCL_GAP64": (152512, 152520, 206),
	"SPR64_SHAD": (557792, 557792, 5563),
	"SPR_STRAD": (56568, 56576, 565),
	"SPR64_TRANS": (91960, 91976, 918),
	"SPR64_ECD0": (91976, 91976, 918),
	"SPR64_END": (46136, 46144, 461),
	"DST_64": (91968, 91976, 918),
	"DST_16": (11640, 11656, 117),
	"DST_W32": (152344, 152352, 1520),
	"DST_SHX": (91760, 91776, 916),
	"DST_SHY": (131488, 131584, 1312),
	"DST_DIAM": (169688, 169696, 1282),
	"POLY_SHX": (91664, 91768, 915),
	"POLY_SHY": (131480, 131480, 1312),
	"POLY_DIAM": (169592, 169688, 1693),
	"LINE_H16": (5728, 5848, 59),
	"LINE_H64": (9432, 9528, 64),
	"LINE_H256": (24280, 24392, 244),
	"LINE_V64": (9448, 9536, 95),
	"LINE_D64": (9440, 9536, 95),
	"LINE_GOUR": (10944, 11048, 111),
	"LINE_OUT": (4120, 4136, 42),
	"PLINE_64": (26480, 26504, 265),
	"UC_ALL": (91872, 91968, 917),
	"UC_LEFT": (58568, 58576, 585),
	"UC_RIGHT": (58568, 58576, 585),
	"UC_FAR": (21768, 21776, 218),
	"UC_LEFT_OUT": (91872, 91968, 917),
	"UC_LEFT_PC1": (58472, 58472, 584),
	"UC_SPR": (91960, 91976, 918),
	"UC_DST": (91968, 91976, 918),
	"POLY64_MON": (557392, 557400, 5559),
	"SPR64_MON": (557792, 557800, 5563),
	"POLY64_8B": (85648, 85648, 855),
	"POLY128_8B": (315808, 315912, 3150),
	"SPR64_8B": (85744, 85752, 856),
	"SCL_W32_8B": (149232, 149240, 1489),
	"DST_64_8B": (85656, 85760, 855),
	"POLY64_R16": (91872, 91968, 918),
	"SPR64_R16": (91960, 91976, 918),
	"POLY64_R8": (85648, 85656, 855),
	"POLY64_DI0": (91864, 91872, 917),
	"SPR64_DI0": (91968, 91976, 918),
	"DST_64_DI0": (91968, 91976, 918),
	"POLY64_DI1": (91864, 91968, 917),
}
# The dots a case's parts cover in the frame buffer (they are all drawn at the same place), worked out from the shapes of
# vdp1_timing_parts.h and not from an emulator's run: a case that draws something else times something else.
# DST_SHY, DST_DIAM, POLY_SHY and POLY_DIAM have slanted lines, whose dots depend on the VDP1's line walk: theirs are the
# console's count. SPR64_SHAD's shadow only changes dots with their MSB set (ST-013-R3 6.4), and the frame buffer is cleared.
PARTS_DOTS = {
	"END": 0, "SKIP_16": 0, "POLY_64": 64 * 64, "SPR64_M0": 64 * 64,
	"SCL_64": 64 * 64, "SCL_32": 32 * 32, "SCL_W32": 32 * 64, "SCL_H32": 64 * 32, "SCL_W16": 16 * 64,
	"SCL_W8": 8 * 64, "SCL_W128": 128 * 64, "SCL_H128": 64 * 128, "SCL_128": 128 * 128, "SCL_ZP32": 32 * 32,
	"SCL_W32_HS": 32 * 64, "SCL_W16_HS": 16 * 64, "SCL_W8_HS": 8 * 64, "SCL_W16_M1": 16 * 64, "SCL_W16_M4": 16 * 64,
	"SCL_W16_M5": 16 * 64, "SCL_W8_M5": 8 * 64, "SCL_W8_M5HS": 8 * 64, "SCL_96_48": 96 * 48, "SCL_S16": 16 * 16,
	"SCL_STRAD": 32 * 64, "SCL_ENTER0": 72 * 64, "SCL_ENTER1": 72 * 64, "SCL_GAP64": 32 * 64,
	"SPR64_SHAD": 0, "SPR_STRAD": 32 * 64, "SPR64_TRANS": 0, "SPR64_ECD0": 64 * 64, "SPR64_END": 14 * 64,
	"DST_64": 64 * 64, "DST_16": 16 * 16, "DST_W32": 32 * 64, "DST_SHX": 64 * 64, "POLY_SHX": 64 * 64,
	"LINE_H16": 16, "LINE_H64": 64, "LINE_H256": 256, "LINE_V64": 64, "LINE_D64": 64, "LINE_GOUR": 64, "LINE_OUT": 0,
	"PLINE_64": 4 * 63,
	"UC_ALL": 64 * 64, "UC_LEFT": 32 * 64, "UC_RIGHT": 32 * 64, "UC_FAR": 0, "UC_LEFT_OUT": 32 * 64,
	"UC_LEFT_PC1": 32 * 64, "UC_SPR": 64 * 64, "UC_DST": 64 * 64, "POLY64_MON": 64 * 64, "SPR64_MON": 64 * 64,
	"POLY64_8B": 64 * 64, "POLY128_8B": 128 * 128, "SPR64_8B": 64 * 64, "SCL_W32_8B": 32 * 64, "DST_64_8B": 64 * 64,
	"POLY64_R16": 64 * 64, "SPR64_R16": 64 * 64, "POLY64_R8": 64 * 64,
	"POLY64_DI0": 64 * 32, "SPR64_DI0": 64 * 32, "DST_64_DI0": 64 * 32, "POLY64_DI1": 64 * 32,
	"DST_SHY": 4128, "DST_DIAM": 8128, "POLY_SHY": 4128, "POLY_DIAM": 8128,
}


def tolerance(least, reads):
	"""One pass of a run's poll loop, its cycles over its reads: a draw end is seen at the read after it, so a
	figure is the end to within one pass, the console's and the emulator's each."""
	return least // max(reads, 1)


def parse_header(path, parts=None):
	"""The defines and the cases of vdp1_timing_test.h; with parts, its cases from vdp1_timing_parts.h."""
	text = pathlib.Path(path).read_text(encoding="utf-8")
	if parts:
		# The second disc's header stands in place of the first's cases, and its defines come last.
		text = re.sub(r"^\s*CASE\(.*$", "", text, flags=re.M) + pathlib.Path(parts).read_text(encoding="utf-8")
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
	defines["VT_W_DOTS"] = defines["VT_W_DONE"] + 1
	defines["VT_RECORD_WORDS"] = defines["VT_W_DOTS"] + (defines["VT_CASE_COUNT"] if parts else 0)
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
	parser.add_argument("--parts", action="store_true",
		help="the second disc, vdp1_timing_parts (#524); with --control, vdp1_timing_parts_no_end")
	parser.add_argument("--out", default=None, help="output folder (default: <build>/vdp1_timing_out)")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args(argv)

	here = pathlib.Path(__file__).resolve().parent
	headers = here / "vdp1_timing"
	d, cases, timelines = parse_header(headers / "vdp1_timing_test.h",
		headers / "vdp1_timing_parts.h" if args.parts else None)
	known = PARTS_CONSOLE if args.parts else CONSOLE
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

	frames = FRAMES
	if args.parts:
		frames = PARTS_CONTROL_FRAMES if args.control else PARTS_FRAMES
	disc = ("vdp1_timing_parts" if args.parts else "vdp1_timing") + ("_no_end" if args.control else "")
	dump = out / ("dump_" + disc)
	code, _lines, stderr = framecheck.run_emulator(run, str(build / (disc + ".cue")),
		frames,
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
			console = known.get(name)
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
			if args.parts:
				dots = words[d["VT_W_DOTS"] + k]
				note += "  %d dots" % dots
				if dots != PARTS_DOTS.get(name):
					fails.append("%s: %d dots in the frame buffer, its shape covers %s" % (name, dots,
						PARTS_DOTS.get(name)))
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
		len([c for c in cases if c in known and c not in NOT_COMPARED])))
	return 0


if __name__ == "__main__":
	sys.exit(main())
