#!/usr/bin/env python3
"""
Name:         list_race.py
Description:  Counts the command lists a disc sends to the VDP1 while the VDP1 is still drawing the last one (#890), on
              the native emulator: each such list is a field drawn half from one list and half from the other wherever
              the two differ (#889).
Version:      0.1.0
Created:      24-12-2026
Author:       Sebastian Toyos

What the native's --events says of a field, by the SH-2 master's own bus and interrupts: PTMR's writes (05D00004H: 1
draws once, now; 2 draws at every change of frame buffers, ST-013-R3 4.3 p. 44), VBLANK-OUT (vector 41H), the draw's
end (sprite end, vector 4DH) and the SCU's level 0 DMA, its write address (05FE0004H) and its start (05FE0010H). The
VDP1 is drawing from a PTMR of 1, or from each VBLANK-OUT under a PTMR of 2, to the next draw end. A level 0 start
whose write address is in VDP1 VRAM, below --tables, while it draws is counted.

//? The program must take the sprite end's interrupt, as Janus's vdp_sync does for every one of its programs, and send its
//? list by SCU level 0; a list of a program that does neither isn't seen here.

    py sdk/tests/list_race.py <disc.cue> [...] --fields 1200-1500 [--input FILE.json] [--expect-none | --expect-some]
        [emulator options]
"""

import argparse
import re
import sys
import tempfile
from pathlib import Path

import framecheck

EVENT = re.compile(r"^ev (irq l=(\d+) v=([0-9a-f]+)|w([124]) a=([0-9a-f]{8}) v=([0-9a-f]{8})) m=[0-9a-f]+ mc=(\d+)")

PTMR = 0x05D00004
D0W = 0x05FE0004
D0EN = 0x05FE0010
VDP1_VRAM = 0x05C00000
VBLANK_OUT = 0x41
SPRITE_END = 0x4D


def races(lines, tables):
	"""(lists sent, those sent while the VDP1 drew, drawings that ended, fields) of the events' lines."""
	ptmr = None
	drawing = None
	dst = None
	lists = mixed = ends = fields = 0
	for line in lines:
		m = EVENT.match(line)
		if not m:
			continue
		if m.group(2):
			vector = int(m.group(3), 16)
			if vector == VBLANK_OUT:
				fields += 1
				if ptmr == 2:
					drawing = True
			elif vector == SPRITE_END:
				ends += 1
				drawing = False
			continue
		address, value = int(m.group(5), 16) & 0x07FFFFFF, int(m.group(6), 16)
		if address == PTMR:
			ptmr = value & 3
			if ptmr == 1:
				drawing = True
		elif address == D0W:
			dst = value & 0x07FFFFFF
		elif address == D0EN and value & 0x100:
			if dst is not None and VDP1_VRAM <= dst < VDP1_VRAM + tables:
				lists += 1
				# Before the first draw end or VBLANK-OUT of the window nothing is known.
				mixed += 1 if drawing else 0
	return lists, mixed, ends, fields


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
			_, lines, stderr = framecheck.run_emulator(run, Path(cue).resolve(), last + 1, Path(tmp) / "frame.png",
				args.input, None, [f"--events={first}-{last}"])
			lists, mixed, ends, fields = races(lines + stderr.splitlines(), args.tables)
			bad = lists == 0 or (args.expect_none and mixed != 0) or (args.expect_some and mixed == 0)
			failed = failed or bad
			print(f"{'FAIL' if bad else 'ok'} {Path(cue).stem}: {mixed} of {lists} lists sent while the VDP1 drew the last "
				f"one ({fields} fields, {ends} draw ends)", flush=True)
	return 1 if failed else 0


if __name__ == "__main__":
	sys.exit(main())
