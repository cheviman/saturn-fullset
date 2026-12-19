#!/usr/bin/env python3
"""
Name:         clock_change.py
Description:  The clock change disc's script (#421): runs sdk/tests/clock_change's disc on an emulator, reads its
              record from the VDP2 VRAM dump and prints what VDP1 VRAM, the frame buffer, VDP2 VRAM and colour RAM
              kept after CKCHG352, MODR, the frame buffer's samples, and what NMIREQ and MSHON gave the master.
              --control runs clock_change_control, which does all of it but the CKCHG: every memory must read as
              kept, MODR as it was set, NMIREQ must give its NMI, and the 1-cycle mode's erase must write EWDR
              inside the erase area only. That is what proves the disc's readout; the clock change's own figures
              are compared with CONSOLE, the console's, from the disc's pages on the SAROO.
Version:      0.1.2
Created:      04-12-2026
Modified:     16-12-2026 (0.1.2: frames counted from power on with the console drive's boot, #832),
              04-12-2026
Author:       Sebastian Toyos
"""

import argparse
import pathlib
import re
import sys

import framecheck

# The disc boots near frame 855 (an SDK disc's BIOS, measured at 664 on the native with the ODE); the measurement takes
# about 40 fields, and MSHON is issued after two cycles of two pages of 480 fields: 3,180 frames see its result.
FRAMES = 3180
VDP2_VRAM_SIZE = 0x80000

MEMS = ["VDP1 VRAM", "VDP1 FB", "VDP2 VRAM", "CRAM as is", "CRAM CRMD 1"]
# The words each memory has (VDP1 VRAM 512 KiB, a frame buffer 256 KiB, VDP2 VRAM 512 KiB, colour RAM 4 KiB).
MEM_WORDS = [0x40000, 0x20000, 0x40000, 0x800, 0x800]
POINTS = ["in", "right", "below", "far"]

# The console's answer, from the photos of the disc's pages on the SAROO (#421, 04-12-2026, 421a-ckchg and
# 421b-ctrl at eeff86c): after CKCHG352 every word of VDP1 VRAM, VDP2 VRAM and colour RAM is kept, the frame
# buffer holds A's and B's patterns but for the erase area, which reads EWDR (else 15,812: the area's 15,808 and
# words read while a bank changed), MODR reads 1000H, SF 0EH, and from the first field on the point inside the erase
# area reads EWDR with PTMR at 00B. The NMI came 362,140 and 362,162 ticks after the COMREG write (two runs). The
# NMIREQ issued after the clock changes gives no NMI (SF 18H); the control's gives it after 181 ticks with SF still
# busy (19H). MSHON gives no NMI and resets nothing on either (SF 00H). The times and the missing NMI are #452's.
CONSOLE = {
	"kept": {0: 0x40000, 2: 0x40000, 3: 0x800, 4: 0x800},
	"fb_zero": 0,
	"fb_else": 15812,
	"modr_after": 0x1000,
	"sf": 0x0E,
	"ckchg_ticks": 362140,
}
# How far the frame buffer's else count may be from the console's: the words a bank change catches mid-count.
FB_ELSE_TOLERANCE = 16


def parse_header(path):
	"""The defines of clock_change_test.h, the computed ones computed as the header does."""
	text = pathlib.Path(path).read_text(encoding="utf-8")
	d = {}
	for m in re.finditer(r"^#define\s+(CC_\w+)\s+(0x[0-9A-Fa-f]+|\d+)(UL)?\b", text, re.M):
		d[m.group(1)] = int(m.group(2), 0)
	d["CC_W_SAMPLES"] = d["CC_W_MEMS"] + d["CC_MEM_WORDS"] * d["CC_MEMS"]
	d["CC_W_CMDS"] = d["CC_W_SAMPLES"] + d["CC_POINTS"] * d["CC_PHASE_FIELDS"] * d["CC_PHASES"]
	d["CC_W_DONE"] = d["CC_W_CMDS"] + d["CC_CMD_WORDS"] * d["CC_CMDS"]
	d["CC_RECORD_WORDS"] = d["CC_W_DONE"] + 1
	return d


def pattern(seed, i):
	return ((i * 0x9E37) ^ seed) & 0xFFFF


def point_index(d, name):
	key = name.upper()
	return d["CC_POINT_%s_Y" % key] * 512 + d["CC_POINT_%s_X" % key]


def read_record(dump_path, d):
	vram = pathlib.Path(dump_path).read_bytes()
	if len(vram) != VDP2_VRAM_SIZE:
		return None
	off = d["CC_RECORD_OFFSET"]
	return [int.from_bytes(vram[off + 4 * i:off + 4 * i + 4], "big") for i in range(d["CC_RECORD_WORDS"])]


def show(words, d):
	"""Prints the record and returns it as a dictionary."""
	r = {}
	nmi = words[d["CC_W_CKCHG"]]
	r["ckchg_nmi"] = nmi != d["CC_NO_NMI"]
	print("CKCHG: %s, nmis %d, SF %02X" % ("NMI after %d ticks" % nmi if r["ckchg_nmi"] else "no NMI",
		words[d["CC_W_CKCHG"] + 1], words[d["CC_W_CKCHG"] + 2]))
	r["modr"] = (words[d["CC_W_MODR"]], words[d["CC_W_MODR"] + 1])
	print("MODR %04X -> %04X, EDSR %04X" % (r["modr"][0], r["modr"][1], words[d["CC_W_EDSR"]]))
	r["mems"] = []
	print("%-12s %7s %7s %7s %7s  first else" % ("memory", "kept", "other", "zero", "else"))
	for m, name in enumerate(MEMS):
		w = d["CC_W_MEMS"] + d["CC_MEM_WORDS"] * m
		kept, other, zero, rest, first, value = words[w:w + 6]
		r["mems"].append((kept, other, zero, rest))
		print("%-12s %7d %7d %7d %7d  %s" % (name, kept, other, zero, rest,
			"none" if first == d["CC_NONE"] else "word %05X = %04X" % (first, value)))
	seeds = (d["CC_SEED_FB_A"], d["CC_SEED_FB_B"])
	print("frame buffer points: A %s, B %s, EWDR %04X" % (
		" ".join("%04X" % pattern(seeds[0], point_index(d, p)) for p in POINTS),
		" ".join("%04X" % pattern(seeds[1], point_index(d, p)) for p in POINTS), d["CC_EWDR"]))
	r["samples"] = []
	for ph in range(d["CC_PHASES"]):
		fields = []
		for f in range(d["CC_PHASE_FIELDS"]):
			w = d["CC_W_SAMPLES"] + d["CC_POINTS"] * (ph * d["CC_PHASE_FIELDS"] + f)
			fields.append(words[w:w + d["CC_POINTS"]])
			print("phase %d field %d: %s" % (ph + 1, f, " ".join("%04X" % v for v in fields[-1])))
		r["samples"].append(fields)
	r["cmds"] = []
	for c, name in enumerate(["NMIREQ", "MSHON"]):
		w = d["CC_W_CMDS"] + d["CC_CMD_WORDS"] * c
		ticks, nmis, sf, issued = words[w:w + 4]
		r["cmds"].append((issued, ticks != d["CC_NO_NMI"], nmis))
		if not issued:
			print("%s: not issued" % name)
		else:
			print("%s: %s, nmis %d, SF %02X" % (name, "NMI after %d ticks" % ticks if ticks != d["CC_NO_NMI"]
				else "no NMI", nmis, sf))
	return r


def control_fails(r, d):
	"""What the control must show for the readout to be trusted."""
	fails = []
	for m, name in enumerate(MEMS):
		kept, other, zero, rest = r["mems"][m]
		# The frame buffer may have been changed once more by the manual change: A's or B's pattern, all of it.
		whole = kept + other if m == 1 else kept
		if whole != MEM_WORDS[m]:
			fails.append("%s: %d of %d words kept" % (name, whole, MEM_WORDS[m]))
	if r["modr"][0] != r["modr"][1]:
		fails.append("MODR changed with no clock change: %04X -> %04X" % r["modr"])
	if r["ckchg_nmi"]:
		fails.append("an NMI came with no command")
	# Phase 2, the 1-cycle mode: from its third field on, the point inside the erase area reads EWDR and the others
	# their buffers' patterns.
	seeds = (d["CC_SEED_FB_A"], d["CC_SEED_FB_B"])
	for f, values in enumerate(r["samples"][1][2:], start=2):
		if values[0] != d["CC_EWDR"]:
			fails.append("phase 2 field %d: the point inside the erase area reads %04X, not EWDR" % (f, values[0]))
		for p in range(1, len(POINTS)):
			if values[p] not in [pattern(s, point_index(d, POINTS[p])) for s in seeds]:
				fails.append("phase 2 field %d: point %s reads %04X, neither buffer's" % (f, POINTS[p], values[p]))
	issued, nmi, _ = r["cmds"][0]
	if issued and not nmi:
		fails.append("NMIREQ gave no NMI")
	if not issued:
		fails.append("NMIREQ was not issued: run more frames")
	return fails


def main(argv=None):
	parser = argparse.ArgumentParser(description="The clock change disc (#421).")
	parser.add_argument("build", help="the folder with clock_change.cue (build/sdk/tests/clock_change)")
	parser.add_argument("--control", action="store_true", help="run clock_change_control: everything kept")
	parser.add_argument("--frames", type=int, default=FRAMES)
	parser.add_argument("--out", default=None, help="output folder (default: <build>/clock_change_out)")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args(argv)

	here = pathlib.Path(__file__).resolve().parent
	d = parse_header(here / "clock_change" / "clock_change_test.h")

	build = pathlib.Path(args.build)
	out = pathlib.Path(args.out) if args.out else build / "clock_change_out"
	out.mkdir(parents=True, exist_ok=True)
	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(str(e), file=sys.stderr)
		return 2

	disc = "clock_change_control" if args.control else "clock_change"
	dump = out / ("dump_" + disc)
	code, _lines, stderr = framecheck.run_emulator(run, str(build / (disc + ".cue")), args.frames,
		str(out / (disc + ".png")), dump_dir=str(dump))
	if code != 0:
		print(stderr, file=sys.stderr)
		return 2

	words = read_record(dump / "vdp2-vram.bin", d)
	if words is None:
		print("clock_change: FAIL: no VDP2 VRAM dump")
		return 1
	if words[d["CC_W_MAGIC"]] != d["CC_MAGIC"]:
		print("clock_change: FAIL: the record's magic is %08X: the disc didn't write it" % words[d["CC_W_MAGIC"]])
		return 1
	if words[d["CC_W_DONE"]] != d["CC_DONE"]:
		print("clock_change: FAIL: the record has no done mark")
		return 1
	if words[d["CC_W_CONTROL"]] != (1 if args.control else 0):
		print("clock_change: FAIL: the record is the other disc's")
		return 1

	print("emulator: %s, %s" % (run, disc))
	r = show(words, d)

	if args.control:
		fails = control_fails(r, d)
		for line in fails:
			print("clock_change: FAIL: control: " + line)
		if fails:
			return 1
		print("clock_change: the control reads every memory kept, MODR as set and the erase where it was set")
		return 0

	if not r["ckchg_nmi"]:
		print("clock_change: FAIL: CKCHG352 gave the master no NMI")
		return 1
	fails = []
	for m, words_kept in CONSOLE["kept"].items():
		if r["mems"][m][0] != words_kept:
			fails.append("%s: %d words kept, the console keeps %d" % (MEMS[m], r["mems"][m][0], words_kept))
	if r["mems"][1][2] != CONSOLE["fb_zero"]:
		fails.append("VDP1 FB: %d words zero, the console's none" % r["mems"][1][2])
	if abs(r["mems"][1][3] - CONSOLE["fb_else"]) > FB_ELSE_TOLERANCE:
		fails.append("VDP1 FB: %d words else, the console's %d" % (r["mems"][1][3], CONSOLE["fb_else"]))
	if r["modr"][1] != CONSOLE["modr_after"]:
		fails.append("MODR after %04X, the console's %04X" % (r["modr"][1], CONSOLE["modr_after"]))
	if words[d["CC_W_CKCHG"] + 2] != CONSOLE["sf"]:
		fails.append("SF %02X, the console's %02X" % (words[d["CC_W_CKCHG"] + 2], CONSOLE["sf"]))
	for ph in range(d["CC_PHASES"]):
		for f, values in enumerate(r["samples"][ph]):
			if values[0] != d["CC_EWDR"]:
				fails.append("phase %d field %d: the point inside the erase area reads %04X, the console's EWDR"
					% (ph + 1, f, values[0]))
	#? The NMI's time is printed, not compared: when within the command the clock changes is not known (#421).
	print("CKCHG's NMI: %d ticks, the console's %d" % (words[d["CC_W_CKCHG"]], CONSOLE["ckchg_ticks"]))
	for line in fails:
		print("clock_change: FAIL: " + line)
	if fails:
		return 1
	print("clock_change: passed: the memories, MODR, SF and the erase as the console has them")
	return 0


if __name__ == "__main__":
	sys.exit(main())
