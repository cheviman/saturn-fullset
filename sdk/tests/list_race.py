#!/usr/bin/env python3
"""
Name:         list_race.py
Description:  Counts the command lists a disc sends to the VDP1 while the VDP1 is still drawing the last one (#890), on
              the native emulator: each such list is a field drawn half from one list and half from the other wherever
              the two differ (#889).
Version:      0.1.0
Created:      24-12-2026
Modified:     24-12-2026
Author:       Sebastian Toyos

The native's --events has the SH-2 master's writes to the SCU's level 0 (its write address, 05FE0004H, and its start,
05FE0010H) and its V-blank-in interrupt (vector 40H), on the master's cycle count; --zones has each of the VDP1's drawings
and each V-blank in on one timeline. The V-blank in puts both on the same one, field by field. A level 0 start whose write
address is in VDP1 VRAM, below --tables, inside a drawing is a list sent while the VDP1 reads the last one.

A list equal to the last one does no harm wherever it goes: what a program with a still picture counts here says nothing
of its picture. --expect-none is for the ones whose list changes.

//? A program that sends its list with something else than SCU level 0, Janus's, isn't seen here.

    py sdk/tests/list_race.py <disc.cue> [...] --fields 1200-1500 [--input FILE.json] [--expect-none | --expect-some]
        [emulator options]
"""

import argparse
import bisect
import json
import re
import sys
import tempfile
from pathlib import Path

import framecheck

EVENT = re.compile(r"^ev (irq l=(\d+) v=([0-9a-f]+)|w([124]) a=([0-9a-f]{8}) v=([0-9a-f]{8})) m=[0-9a-f]+ mc=(\d+)")

D0W = 0x05FE0004
D0EN = 0x05FE0010
D0EN_START = 0x001
D0EN_ENABLE = 0x100
VDP1_VRAM = 0x05C00000
VBLANK_IN = 0x40


def timeline(path):
	"""(V-blank-in's time by frame, the VDP1's drawings as (start, end)), in microseconds, and the drawings' cycles a
	microsecond, the SH-2's."""
	blanks, drawings, rate = {}, [], None
	for event in json.loads(Path(path).read_text(encoding="utf-8"))["traceEvents"]:
		if event["name"] == "V-blank in":
			blanks[event["args"]["frame"]] = event["ts"]
		elif event["name"] == "VDP1 draw":
			drawings.append((event["ts"], event["ts"] + event["dur"]))
			if event["dur"] > 0:
				rate = event["args"]["cycles"] / event["dur"]
	return blanks, drawings, rate


def irq_frames(times, last, field):
	"""Each V-blank-in interrupt's frame, from the last one's back by the cycles between them: Janus's start keeps its
	interrupts off for some fields, so there are fewer than frames and the first one isn't the first frame's."""
	frames, frame = {}, last
	for k in range(len(times) - 1, -1, -1):
		frames[times[k]] = frame
		if k:
			frame -= max(1, round((times[k] - times[k - 1]) / field))
	return frames


def races(lines, tables, first, last, blanks, drawings, rate):
	"""(lists sent, those sent inside a drawing) of the events' lines, of the frames first to last."""
	starts = [d[0] for d in drawings]
	events = [m for m in (EVENT.match(line) for line in lines) if m]
	field = (blanks[last] - blanks[last - 1]) * rate
	frames = irq_frames([int(m.group(7)) for m in events if m.group(2) and int(m.group(3), 16) == VBLANK_IN], last, field)
	anchor = dst = None
	lists = mixed = 0
	for m in events:
		cycles = int(m.group(7))
		if m.group(2):
			if int(m.group(3), 16) == VBLANK_IN:
				anchor = cycles
			continue
		address, value = int(m.group(5), 16) & 0x07FFFFFF, int(m.group(6), 16)
		if address == D0W:
			dst = value & 0x07FFFFFF
		elif address == D0EN and value & D0EN_ENABLE and value & D0EN_START:
			if anchor is None or frames[anchor] not in blanks or dst is None or not VDP1_VRAM <= dst < VDP1_VRAM + tables:
				continue
			lists += 1
			at = blanks[frames[anchor]] + (cycles - anchor) / rate
			k = bisect.bisect_right(starts, at) - 1
			if k >= 0 and at < drawings[k][1]:
				mixed += 1
	return lists, mixed


def main():
	parser = argparse.ArgumentParser(description="The command lists sent while the VDP1 still draws the last one.")
	parser.add_argument("cues", nargs="+")
	parser.add_argument("--fields", default="1200-1500", help="the fields looked at, counted from power on")
	parser.add_argument("--input", help="the pads' input, frame.mjs's JSON")
	parser.add_argument("--tables", type=lambda v: int(v, 0), default=0x10000,
		help="the VDP1 VRAM the lists are in, in bytes (Janus's 2,048 tables)")
	parser.add_argument("--expect-none", action="store_true", help="fail when a list is sent while the VDP1 draws")
	parser.add_argument("--expect-some", action="store_true", help="fail when none is: a control")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()
	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(f"list_race: {e}")
		return 2
	if run.kind != "native":
		print("list_race: --events is the native's")
		return 2
	first, last = (int(v) for v in args.fields.split("-"))
	failed = False
	with tempfile.TemporaryDirectory(prefix="janus-race-") as tmp:
		for cue in args.cues:
			zones = Path(tmp) / "zones.json"
			_, lines, stderr = framecheck.run_emulator(run, Path(cue).resolve(), last + 1, Path(tmp) / "frame.png",
				args.input, None, [f"--events={first}-{last}", "--zones", str(zones)])
			blanks, drawings, rate = timeline(zones)
			lists, mixed = races(lines + stderr.splitlines(), args.tables, first, last, blanks, drawings, rate)
			bad = lists == 0 or (args.expect_none and mixed != 0) or (args.expect_some and mixed == 0)
			failed = failed or bad
			print(f"{'FAIL' if bad else 'ok'} {Path(cue).stem}: {mixed} of {lists} lists sent while the VDP1 drew the last "
				f"one ({last - first + 1} fields)", flush=True)
	return 1 if failed else 0


if __name__ == "__main__":
	sys.exit(main())
