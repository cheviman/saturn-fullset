#!/usr/bin/env python3
"""
Name:         mic3d_lists.py
Description:  libmic3d's two lists' script (#1142): runs sdk/tests/mic3d_lists' discs on an emulator. It checks:
              - with two lists the VDP1 starts at the change of buffers (vdp1_sync_render() returns within LINE_MAX
                lines of the field's first), with one list, waiting for the change before render_end(), after the
                list's copy, later; every render_end() of two lists is called with the list before being drawn and
                returns with none, which is when it writes the lights' tables;
              - the frames held after 30 and 31 frames are the same with two lists and with one, dot by dot;
              - render_list_send() takes less of the master than render_end() at its longest, the frames of the split disc
                are its unlit twin's dot by dot, and its drawings start by LINE_MAX;
              - a list longer than its half of the region, the automatic interval and double-density interlace stop on
                an assert that names them.
              --control asks the one list disc for the two lists' line and the other frame's picture for this one's:
              both must fail.
Version:      0.1.0
Created:      28-12-2026
Author:       Sebastian Toyos

    py sdk/tests/mic3d_lists.py build/sdk/tests/mic3d_lists [--control] [--out FOLDER] [emulator options]
"""

import argparse
import pathlib
import re
import sys

import chipcheck
import framecheck

# The program starts near frame 855 (#832), and its 31 frames take under 100 fields
FRAMES = 1100
VDP2_VRAM_SIZE = 0x80000
# The line the drawing with two lists starts by, the V blank's end being line 0
LINE_MAX = 3
# One list's copy of these commands takes the DMA more lines than this
LINE_LATER = 10
HELD = (30, 31)
ASSERTS = (
	("long", "vdp1_vram_partitions_set's 2048 tables hold 2 lists of 1022, 1023 asked"),
	("auto", "vdp1_sync_interval_get() != 0"),
	("double", "!render->display.double_density"),
)


def parse_header(path):
	"""The numbers lists.h defines."""
	text = pathlib.Path(path).read_text(encoding="utf-8")
	return {m.group(1): int(m.group(2), 0)
		for m in re.finditer(r"^#define\s+(ML_\w+)\s+(0x[0-9A-Fa-f]+|\d+)\b", text, re.M)}


def run_disc(run, build, out, name):
	"""Returns (the dump's folder, the picture's path), or None when the run failed."""
	dump = out / name
	png = out / (name + ".png")
	code, _lines, stderr = framecheck.run_emulator(run, str(build / ("mic3d_lists_%s.cue" % name)), FRAMES, str(png),
		dump_dir=str(dump))
	if code != 0:
		print("FAIL %s: the run failed %s" % (name, stderr.strip()[-300:]))
		return None
	return dump, png


def read_record(dump, d):
	vram = (dump / "vdp2-vram.bin").read_bytes()
	if len(vram) != VDP2_VRAM_SIZE:
		return None
	words = [int.from_bytes(vram[at:at + 4], "big")
		for at in range(d["ML_RECORD_OFFSET"], d["ML_RECORD_OFFSET"] + 4 * (d["ML_W_DONE"] + 1), 4)]
	return words if words[d["ML_W_MAGIC"]] == d["ML_MAGIC"] and words[d["ML_W_DONE"]] == d["ML_DONE"] else None


def said(name, w, d):
	counted = w[d["ML_W_FRAMES"]] - d["ML_SKIP"]
	return ("%s: the drawing starts at line %d to %d (%.1f mean), %d fields for %d frames, render_end() called while "
		"drawing %d, returned idle %d" % (name, w[d["ML_W_LINE_MIN"]], w[d["ML_W_LINE_MAX"]],
		w[d["ML_W_LINE_SUM"]] / counted, w[d["ML_W_FIELDS"]], counted, w[d["ML_W_CALLED_DRAWING"]],
		w[d["ML_W_RETURNED_IDLE"]]))


def main(argv=None):
	parser = argparse.ArgumentParser(description="libmic3d's two lists (#1142).")
	parser.add_argument("build", help="the folder with the discs (build/sdk/tests/mic3d_lists)")
	parser.add_argument("--control", action="store_true", help="ask for what must fail")
	parser.add_argument("--out", default=None, help="output folder (default: <build>/mic3d_lists_out)")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args(argv)

	d = parse_header(pathlib.Path(__file__).resolve().parent / "mic3d_lists" / "lists.h")
	build = pathlib.Path(args.build)
	out = pathlib.Path(args.out) if args.out else build / ("mic3d_lists_control_out" if args.control else "mic3d_lists_out")
	out.mkdir(parents=True, exist_ok=True)
	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(str(e), file=sys.stderr)
		return 2
	print("emulator: %s" % run)

	failures = []

	def check(ok, line):
		if not ok:
			failures.append(line)
		print("%s %s" % ("ok  " if ok else "FAIL", line))

	pictures, records = {}, {}
	for disc in ("one", "two"):
		for held in HELD:
			name = "%s%d" % (disc, held)
			got = run_disc(run, build, out, name)
			record = got and read_record(got[0], d)
			if not record:
				check(False, "%s: no whole record, the disc didn't finish" % name)
				continue
			records[name] = record
			pictures[name] = got[1].read_bytes()
	if len(records) == 4:
		for held in HELD:
			one, two = records["one%d" % held], records["two%d" % held]
			asked = one if args.control else two
			counted = two[d["ML_W_FRAMES"]] - d["ML_SKIP"]
			print(said("one%d" % held, one, d))
			print(said("two%d" % held, two, d))
			check(asked[d["ML_W_LINE_MAX"]] <= LINE_MAX, "frame %d: two lists start by line %d: line %d" % (
				held, LINE_MAX, asked[d["ML_W_LINE_MAX"]]))
			check(one[d["ML_W_LINE_MIN"]] > asked[d["ML_W_LINE_MAX"]] + LINE_LATER, "frame %d: one list starts over %d "
				"lines later: line %d against %d" % (held, LINE_LATER, one[d["ML_W_LINE_MIN"]],
				asked[d["ML_W_LINE_MAX"]]))
			check((two[d["ML_W_CALLED_DRAWING"]], two[d["ML_W_RETURNED_IDLE"]]) == (counted, counted),
				"frame %d: every render_end() called while drawing and returned with the VDP1 idle" % held)
			other = HELD[0] + HELD[1] - held if args.control else held
			check(pictures["two%d" % held] == pictures["one%d" % other], "frame %d: the picture with two lists is the "
				"one with one, frame %d's" % (held, other))
		check(pictures["one30"] != pictures["one31"], "the frames' pictures differ from one another")

	split = {}
	for disc in ("unlit", "split"):
		for held in HELD:
			name = "%s%d" % (disc, held)
			got = run_disc(run, build, out, name)
			record = got and read_record(got[0], d)
			if not record:
				check(False, "%s: no whole record, the disc didn't finish" % name)
				continue
			split[name] = (record, got[1].read_bytes())
	if len(split) == 4:
		for held in HELD:
			(end, end_png), (send, send_png) = split["unlit%d" % held], split["split%d" % held]
			asked = end if args.control else send
			print(said("split%d" % held, send, d))
			print("split%d: render_list_send() at most %d ticks of phi/8, render_end() %d" % (held,
				send[d["ML_W_SEND_MAX"]], end[d["ML_W_SEND_MAX"]]))
			check(asked[d["ML_W_SEND_MAX"]] < end[d["ML_W_SEND_MAX"]], "frame %d: render_list_send() takes less "
				"than render_end()" % held)
			check(send[d["ML_W_LINE_MAX"]] <= LINE_MAX, "frame %d: the split's drawings start by line %d: line %d" % (
				held, LINE_MAX, send[d["ML_W_LINE_MAX"]]))
			check(send_png == split["unlit%d" % (HELD[0] + HELD[1] - held if args.control else held)][1],
				"frame %d: the split's picture is render_end()'s" % held)

	for name, message in ASSERTS:
		got = run_disc(run, build, out, name)
		if not got:
			failures.append(name)
			continue
		vram = (got[0] / "vdp2-vram.bin").read_bytes()
		screen = "".join("".join(line.split()) for line in chipcheck.dbgio_text(vram))
		check(message.replace(" ", "") in screen, "%s: libmic3d stopped on its assert: %s" % (name, message))

	print("mic3d_lists: %s" % ("FAIL %d" % len(failures) if failures else "ok"))
	return 1 if failures else 0


if __name__ == "__main__":
	sys.exit(main())
