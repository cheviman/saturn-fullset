#!/usr/bin/env python3
"""
Name:         light_tables.py
Description:  Runs light_tables's disc (main.c: a lit room, its light in Gouraud tables on the left and multiplied into
              lookup tables too on the right, #1245) and prints what each takes of VDP1 VRAM and of the VDP1's time, as
              the emulator counts it. It fails unless the right room draws with more lookup tables, both rooms are on the
              frame, and each room's mean colour is near the other's: the light is the same, only where it is put differs.
              The control, light_tables_control, whose right room is made as the left, must fail. With --look neither the tables
              nor the means are checked: light_shade's right room is darker on purpose (#1247).
Version:      0.1.0
Created:      30-12-2026
Author:       Sebastian Toyos

    py sdk/tests/light_tables/light_tables.py <light_tables.cue> [--frames N] [--png FILE] [emulator options]
"""

import argparse
import struct
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent))

import framecheck

FRAMES = 1300
DONE = 0x4C544142
# A room's words of the record (main.c).
ROOM_WORDS = 4
# The frame's lines below the text, and how far apart the two rooms' means may be, of 255 a channel: the means are the
# same light's, and the right one's steps are of 5 bits.
FIRST_LINE = 40
MEAN_OFF = 16.0


def room_mean(width, height, rgba, left):
	sums, count = [0, 0, 0], 0
	for y in range(FIRST_LINE, height):
		for x in range(0 if left else width // 2, width // 2 if left else width):
			at = 4 * (y * width + x)
			# The back screen is near black, and a room's darkest dot is not.
			if sum(rgba[at:at + 3]) > 24:
				count += 1
				for c in range(3):
					sums[c] += rgba[at + c]
	return count, [s / count if count else 0.0 for s in sums]


def check(run, cue, frames, png, look):
	with tempfile.TemporaryDirectory() as folder:
		dump = Path(folder) / "dump"
		png = png or str(Path(folder) / "frame.png")
		code, lines, stderr = framecheck.run_emulator(run, cue, frames, png, None, dump)
		if code != 0:
			return [f"{run.kind}: exit {code}\n" + "\n".join(lines) + stderr[-2000:]]
		record = struct.unpack_from(f">{1 + 2 * ROOM_WORDS}I", (dump / "vdp2-vram.bin").read_bytes(), 0)
		if record[0] != DONE:
			return ["the program didn't get to its record"]
		rooms = [record[1:1 + ROOM_WORDS], record[1 + ROOM_WORDS:]]
		for name, (us, characters, gourauds, tables) in zip(("left", "right"), rooms):
			print(f"{name}: VDP1 {us} us (the emulator's), {characters} bytes of characters and lookup tables ({tables} tables), "
				f"{gourauds} of Gouraud tables")
		fails = []
		if not look and rooms[1][3] <= rooms[0][3]:
			fails.append(f"the right room has {rooms[1][3]} lookup tables, the left {rooms[0][3]}")
		width, height, rgba = framecheck.read_rgba(str(png))
		(left, mean_left), (right, mean_right) = (room_mean(width, height, rgba, side) for side in (True, False))
		print(f"dots drawn: left {left}, right {right}; mean colour of 255: left {[round(v, 1) for v in mean_left]}, "
			f"right {[round(v, 1) for v in mean_right]}")
		if min(left, right) < 2000:
			fails.append(f"a room isn't on the frame: {left} and {right} dots")
		elif not look and max(abs(a - b) for a, b in zip(mean_left, mean_right)) > MEAN_OFF:
			fails.append("the two rooms' mean colours are apart")
		return fails


def main():
	parser = argparse.ArgumentParser(description="The lit room drawn both ways (#1245), its memory and its time.")
	parser.add_argument("cue", help="light_tables's .cue file")
	parser.add_argument("--frames", type=int, default=FRAMES)
	parser.add_argument("--png", help="keep the last frame here")
	parser.add_argument("--look", action="store_true", help="only that both rooms are drawn: for light_shade")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()
	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(f"light_tables.py: {e}", file=sys.stderr)
		return 2
	fails = check(run, args.cue, args.frames, args.png, args.look)
	for f in fails:
		print(f"FAIL {f}")
	print("light_tables.py: " + ("FAIL" if fails else "pass"))
	return 1 if fails else 0


if __name__ == "__main__":
	sys.exit(main())
