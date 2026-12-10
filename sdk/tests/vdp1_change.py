#!/usr/bin/env python3
"""
Name:         vdp1_change.py
Description:  The VDP1 change disc's script (#554, #604, #593): runs sdk/tests/vdp1_change's disc on an emulator,
              reads its record from the VDP2 VRAM dump and prints, for each write point of FBCR = FCM|FCT, when the
              frame buffer change came, by EDSR's CEF and by the mark in the frame buffer being drawn. It checks what
              holds on any VDP1: every list ended and every mark read back before its write; a write in the display
              (the L points but L0, the line the manual keeps FBCR's writes out of) is taken at the change of the
              blank that ends its field, after the first VBLANK-IN and before the second (ST-013-R3 4.2, p. 38); CEF and the mark see the change at the same line, and BEF
              reads 1 there (the change copies CEF, 1, to BEF, 4.6, p. 52). The B points, writes inside the V blank,
              are printed and not judged: the console takes every one of them at that blank's VBLANK-OUT, O1+000 to
              O1+001 (SD folder 1-604 vdp1change, 10-12-2026, docs/decisions.md), and the native, which changes one
              line after VBLANK-IN, from B2 on at the next blank; they are judged once the native agrees.
              --control runs vdp1_change_no_write, whose trials write nothing: no change may come, and the script
              must say so.
Version:      0.1.1
Created:      10-12-2026
Modified:     10-12-2026 (the console's answer for the B points)
Author:       Sebastian Toyos
"""

import argparse
import pathlib
import re
import sys

import framecheck

# The disc boots in about 700 frames (an SDK disc's BIOS, measured at 664 on the native); its 136 trials take about
# three fields each, about 410 fields: 1,800 frames cover them with room.
FRAMES = 1800
VDP2_VRAM_SIZE = 0x80000
# A line's worth: CEF and the mark are read in the same pass of the poll loop, so the two see the change at most a
# pass apart, which can fall across an H-blank-in.
AGREE_LINES = 1
# The display line after VBLANK-OUT where the manual forbids an access to FBCR (ST-013-R3 4.2, p. 38).
FORBIDDEN_LINE = 0


def parse_header(path):
	"""The defines and the write points of vdp1_change_test.h."""
	text = pathlib.Path(path).read_text(encoding="utf-8")
	defines = {}
	for m in re.finditer(r"^#define\s+(VC_\w+)\s+(0x[0-9A-Fa-f]+|\d+)\b", text, re.M):
		defines[m.group(1)] = int(m.group(2), 0)
	points = [(m.group(1), m.group(2), int(m.group(3)))
		for m in re.finditer(r"POINT\((\w+),\s*(VC_KIND_\w+),\s*(\d+)\)", text)]
	trials = defines["VC_POINT_COUNT"] * defines["VC_REPEATS"]
	defines["VC_W_DONE"] = defines["VC_W_TRIALS"] + defines["VC_TRIAL_WORDS"] * trials
	defines["VC_RECORD_WORDS"] = defines["VC_W_DONE"] + 1
	return defines, points


def read_record(dump_path, d):
	vram = pathlib.Path(dump_path).read_bytes()
	if len(vram) != VDP2_VRAM_SIZE:
		return None
	off = d["VC_RECORD_OFFSET"]
	return [int.from_bytes(vram[off + 4 * i:off + 4 * i + 4], "big") for i in range(d["VC_RECORD_WORDS"])]


class Pos:
	"""A position of the record: V-blank edges since the write, the last edge's kind, H-blank-ins since it."""

	def __init__(self, word, d):
		self.none = word == d["VC_NONE"]
		self.word = word
		self.edges = word >> d["VC_POS_EDGES_SHIFT"]
		self.kind = (word >> d["VC_POS_KIND_SHIFT"]) & 0xF
		self.lines = word & d["VC_POS_LINES_MASK"]
		self.d = d

	def ins(self, from_blank):
		return self.edges // 2 if from_blank else (self.edges + 1) // 2

	def __str__(self):
		if self.none:
			return "------"
		letter = {self.d["VC_EDGE_IN"]: "I", self.d["VC_EDGE_OUT"]: "O"}.get(self.kind, "W")
		return "%s%d+%03d" % (letter, self.edges, self.lines)


def main(argv=None):
	parser = argparse.ArgumentParser(description="The VDP1 change disc (#554, #604, #593).")
	parser.add_argument("build", help="the folder with vdp1_change.cue (build/sdk/tests/vdp1_change)")
	parser.add_argument("--control", action="store_true",
		help="run vdp1_change_no_write: no trial may see a change")
	parser.add_argument("--out", default=None, help="output folder (default: <build>/vdp1_change_out)")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args(argv)

	here = pathlib.Path(__file__).resolve().parent
	d, points = parse_header(here / "vdp1_change" / "vdp1_change_test.h")
	if len(points) != d["VC_POINT_COUNT"]:
		print("vdp1_change: FAIL: the header has %d points, VC_POINT_COUNT says %d" % (len(points), d["VC_POINT_COUNT"]))
		return 1

	build = pathlib.Path(args.build)
	out = pathlib.Path(args.out) if args.out else build / "vdp1_change_out"
	out.mkdir(parents=True, exist_ok=True)
	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(str(e), file=sys.stderr)
		return 2

	disc = "vdp1_change_no_write" if args.control else "vdp1_change"
	dump = out / ("dump_" + disc)
	code, _lines, stderr = framecheck.run_emulator(run, str(build / (disc + ".cue")), FRAMES,
		str(out / (disc + ".png")), dump_dir=str(dump))
	if code != 0:
		print(stderr, file=sys.stderr)
		return 2

	words = read_record(dump / "vdp2-vram.bin", d)
	if words is None:
		print("vdp1_change: FAIL: no VDP2 VRAM dump")
		return 1
	if words[d["VC_W_MAGIC"]] != d["VC_MAGIC"]:
		print("vdp1_change: FAIL: the record's magic is %08X: the disc didn't write it" % words[d["VC_W_MAGIC"]])
		return 1
	if words[d["VC_W_DONE"]] != d["VC_DONE"]:
		print("vdp1_change: FAIL: the record has no done mark: the disc didn't finish")
		return 1
	if words[d["VC_W_CONTROL"]] != (1 if args.control else 0):
		print("vdp1_change: FAIL: the record's control word is %d: the wrong disc ran" % words[d["VC_W_CONTROL"]])
		return 1

	print("emulator: %s" % run)
	print("V blank: %d H-blank-ins, VCNT %d after VBLANK-IN, %d after VBLANK-OUT" % (words[d["VC_W_BLANK_LINES"]],
		words[d["VC_W_VCNT_AT_IN"]], words[d["VC_W_VCNT_AT_OUT"]]))
	print("%-5s %-9s %-15s %-15s %s" % ("point", "VCNT", "CEF 0 first-last", "mark first-last", "notes"))

	fails = []
	changes_seen = 0
	reached_total = 0
	cef_bit = d["VC_FLAG_LIST_ENDED"] | d["VC_FLAG_MARK_OK"]
	for p, (name, kind, value) in enumerate(points):
		# Line 0 is the line ST-013-R3 4.2 (p. 38) keeps FBCR's writes out of: what a write there does is printed, not
		# judged.
		from_line = kind == "VC_KIND_LINE" and value != FORBIDDEN_LINE
		rows = []
		for r in range(d["VC_REPEATS"]):
			base = d["VC_W_TRIALS"] + d["VC_TRIAL_WORDS"] * (p * d["VC_REPEATS"] + r)
			rows.append(words[base:base + d["VC_TRIAL_WORDS"]])
		reached = [t for t in rows if t[d["VC_T_FLAGS"]] & d["VC_FLAG_REACHED"]]
		reached_total += len(reached)
		notes = []
		if len(reached) < len(rows):
			notes.append("%d of %d not reached" % (len(rows) - len(reached), len(rows)))
			if from_line:
				fails.append("%s: a display line not reached" % name)
		for t in reached:
			if (t[d["VC_T_FLAGS"]] & cef_bit) != cef_bit:
				fails.append("%s: a list not ended or a mark not read back (flags %X)" % (name, t[d["VC_T_FLAGS"]]))
		cef = [Pos(t[d["VC_T_CEF_POS"]], d) for t in reached]
		mark = [Pos(t[d["VC_T_MARK_POS"]], d) for t in reached]
		changes_seen += len([c for c in cef if not c.none]) + len([m for m in mark if not m.none])
		vcnts = sorted(set(t[d["VC_T_WRITE_VCNT"]] for t in reached))
		if not args.control:
			for t, c, m in zip(reached, cef, mark):
				if c.none or m.none:
					notes.append("a change not seen")
					if from_line:
						fails.append("%s: a write in the display saw no change (CEF %s, mark %s)" % (name, c, m))
					continue
				if c.edges != m.edges or abs(c.lines - m.lines) > AGREE_LINES:
					fails.append("%s: CEF saw the change at %s, the mark at %s" % (name, c, m))
				if (t[d["VC_T_CEF_EDSR"]] & 1) != 1:
					fails.append("%s: BEF read 0 where CEF went to 0 (EDSR %X)" % (name, t[d["VC_T_CEF_EDSR"]]))
				if from_line and c.ins(False) != 1:
					fails.append("%s: a write in the display changed at %s, not in the blank after it" % (name, c))
		seen_c = [c for c in cef if not c.none]
		seen_m = [m for m in mark if not m.none]
		cef_text = "%s-%s" % (min(seen_c, key=lambda x: x.word), max(seen_c, key=lambda x: x.word)) if seen_c else "------"
		mark_text = "%s-%s" % (min(seen_m, key=lambda x: x.word), max(seen_m, key=lambda x: x.word)) if seen_m else "------"
		print("%-5s %-9s %-15s %-15s %s" % (name, "-".join(str(v) for v in (vcnts[:1] + vcnts[-1:])) if vcnts else "-",
			cef_text, mark_text, "; ".join(sorted(set(notes)))))

	if args.control:
		if changes_seen == 0 and reached_total > 0:
			print("vdp1_change: the control was caught: no change in %d trials with no write" % reached_total)
			return 0
		print("vdp1_change: FAIL: the control was not caught: %d changes seen with no write" % changes_seen)
		return 1
	for line in fails:
		print("vdp1_change: FAIL: " + line)
	if fails:
		return 1
	print("vdp1_change: passed (%d points, every display write changed in its blank, CEF and the mark agree)" %
		len(points))
	return 0


if __name__ == "__main__":
	sys.exit(main())
