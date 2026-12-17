#!/usr/bin/env python3
"""
Name:         vdp1_change.py
Description:  The VDP1 change disc's script (#554, #604, #593): runs sdk/tests/vdp1_change's disc on an emulator,
              reads its record from the VDP2 VRAM dump and prints, for each write point of FBCR = FCM|FCT, when the
              frame buffer change came, by EDSR's CEF and by the mark in the frame buffer being drawn. It checks:
              every list ended and every mark read back before its write; CEF and the mark see the change at the same
              line, and BEF reads 1 there (the change copies CEF, 1, to BEF, ST-013-R3 4.6, p. 52); and the change
              comes where the console makes it (SD folder 1-604 vdp1change, 10-12-2026, docs/decisions.md): a write
              in the V blank (the B points) at that blank's VBLANK-OUT, O1+000 or O1+001, and one in the display
              (the L points, line 0 included) at the next one, O2+000 or O2+001. The native up to 93728b1f, which
              changed one line after VBLANK-IN, fails every point (#554).
              --control runs vdp1_change_no_write, whose trials write nothing: no change may come, and the script
              must say so.
Version:      0.2.1
Created:      10-12-2026
Modified:     16-12-2026 (0.2.1: frames counted from power on with the console drive's boot, #832),
              12-12-2026 (#554: every point judged against the console's answer)
Author:       Sebastian Toyos
"""

import argparse
import pathlib
import re
import sys

import framecheck

# The disc boots near frame 855 (an SDK disc's BIOS, measured at 664 on the native with the ODE); its 136 trials take
# about three fields each, about 410 fields: 1,980 frames cover them with room.
FRAMES = 1980
VDP2_VRAM_SIZE = 0x80000
# A line's worth: CEF and the mark are read in the same pass of the poll loop, so the two see the change at most a
# pass apart, which can fall across an H-blank-in.
AGREE_LINES = 1
# The console's answer: the V-blank edges from the write to the VBLANK-OUT the change comes at, by the write's kind,
# and the H-blank-ins after it the change is seen by.
CHANGE_EDGES = {"VC_KIND_LINE": 2, "VC_KIND_BLANK": 1}
CHANGE_LINES = 1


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

	def at_console(self, kind):
		return self.kind == self.d["VC_EDGE_OUT"] and self.edges == CHANGE_EDGES[kind] and self.lines <= CHANGE_LINES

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
		rows = []
		for r in range(d["VC_REPEATS"]):
			base = d["VC_W_TRIALS"] + d["VC_TRIAL_WORDS"] * (p * d["VC_REPEATS"] + r)
			rows.append(words[base:base + d["VC_TRIAL_WORDS"]])
		reached = [t for t in rows if t[d["VC_T_FLAGS"]] & d["VC_FLAG_REACHED"]]
		reached_total += len(reached)
		notes = []
		if len(reached) < len(rows):
			notes.append("%d of %d not reached" % (len(rows) - len(reached), len(rows)))
			fails.append("%s: a line not reached" % name)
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
					fails.append("%s: a write saw no change (CEF %s, mark %s)" % (name, c, m))
					continue
				if c.edges != m.edges or abs(c.lines - m.lines) > AGREE_LINES:
					fails.append("%s: CEF saw the change at %s, the mark at %s" % (name, c, m))
				if (t[d["VC_T_CEF_EDSR"]] & 1) != 1:
					fails.append("%s: BEF read 0 where CEF went to 0 (EDSR %X)" % (name, t[d["VC_T_CEF_EDSR"]]))
				if not c.at_console(kind):
					fails.append("%s: changed at %s, not at the console's O%d+000 to O%d+%03d" % (name, c,
						CHANGE_EDGES[kind], CHANGE_EDGES[kind], CHANGE_LINES))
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
	print("vdp1_change: passed (%d points, every change at the console's VBLANK-OUT, CEF and the mark agree)" %
		len(points))
	return 0


if __name__ == "__main__":
	sys.exit(main())
