#!/usr/bin/env python3
"""
Name:         room.py
Description:  Runs libmic3d's corridor test disc (#959, sdk/tests/mic3d/room.c; the scene and the record in room.h) and
              prints what it costs to draw it whole, in the program's pieces and in the ones libmic3d picks: commands,
              the master's time and the VDP1's. Checks that the corridor drawn with the picked ones takes fewer commands
              than with the program's at every step but none less than whole, and that the copies are made once.
Version:      0.1.0
Created:      24-12-2026
Author:       Sebastian Toyos

The program's pieces are what tlist_pieces_make and render_subdivide_set ask of it: 4 by 4 for every texture, nearer
than the distance from which no square of the corridor slides 8 dots, which this script works out too (slide.py's model,
the squares seen edge on from the axis) and checks room.h's against.

    py sdk/tests/mic3d/room.py <mic3d_room.cue> [--frames N] [--out FOLDER] [emulator options]
"""

import argparse
import math
import re
import struct
import sys
import tempfile
from pathlib import Path

# framecheck and frt_perf are in sdk/tests, one folder up from this script.
sys.path.insert(0, str(Path(__file__).resolve().parent.parent))

import framecheck
from frt_perf import CLOCK_HZ

# The program starts near frame 855 with the US BIOS (#832), and each of the 99 frames takes a few fields.
FRAMES = 2400
WAYS = ("whole", "by hand", "by itself")
LIMIT = 8
HALF_SCREEN = 160
# perf_meter.h's PERF_METER_EXACT.
MARK_EXACT = 2


def read_header(path):
	"""room.h's whole numbers."""
	defines = {}
	for name, value in re.findall(r"^#define\s+(ROOM_\w+)\s+(0x[0-9A-Fa-f]+|\d+)(?:UL)?(?=\s|$)",
			path.read_text(encoding="utf-8"), re.M):
		defines[name] = int(value, 0)
	return defines


def slide(dots, near, far):
	"""How far a texture slides along a side, in dots (mic3d/subdivide_auto.h)."""
	root = math.sqrt(far / near)
	return dots * (root - 1) / (root + 1)


def reach(h):
	"""The depth from which no square of the corridor slides LIMIT dots with the 90 degree view: the side of one along
	the corridor, its two ends as far off the axis as a corner can be from the camera."""
	off = 2 * h["ROOM_HALF"] * math.sqrt(2)
	w = 1.0
	while slide(HALF_SCREEN * off * (1 / w - 1 / (w + h["ROOM_CELL"])), w, w + h["ROOM_CELL"]) > LIMIT:
		w += 0.25
	return w


def main():
	parser = argparse.ArgumentParser(description="libmic3d's corridor: whole, in the program's pieces and in its own.")
	parser.add_argument("cue", help="the mic3d_room.cue")
	parser.add_argument("--frames", type=int, default=FRAMES)
	parser.add_argument("--out", metavar="FOLDER", help="run in this folder and keep it")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()
	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(f"room: {e}")
		return 2
	print(f"emulator: {run}")
	h = read_header(Path(__file__).resolve().parent / "room.h")

	with tempfile.TemporaryDirectory(prefix="janus-room-") as tmp:
		folder = Path(args.out).resolve() if args.out else Path(tmp)
		dump = folder / "dump"
		dump.mkdir(parents=True, exist_ok=True)
		code, lines, stderr = framecheck.run_emulator(run, Path(args.cue).resolve(), args.frames, folder / "room.png",
			None, dump)
		if code not in (0, 1):
			print(f"FAIL: {run.kind}: exit {code}\n" + "\n".join(lines) + stderr[-2000:])
			return 1
		vram = (dump / "vdp2-vram.bin").read_bytes()

	rows = h["ROOM_STEPS"] * h["ROOM_WAYS"]
	w = struct.unpack_from(f">{h['ROOM_W_ROWS'] + rows * h['ROOM_ROW_WORDS']}I", vram, h["ROOM_RECORD_OFFSET"])
	if w[h["ROOM_W_DONE"]] != h["ROOM_DONE"]:
		print(f"FAIL: not done in {args.frames} frames")
		return 1
	us = (8 << (2 * w[h["ROOM_W_CLOCK_DIV"]])) * 1e6 / CLOCK_HZ[w[h["ROOM_W_CLOCK"]]]

	def column(way, word):
		return [w[h["ROOM_W_ROWS"] + (step * h["ROOM_WAYS"] + way) * h["ROOM_ROW_WORDS"] + h[word]]
			for step in range(h["ROOM_STEPS"])]

	fails = []
	commands = [column(way, "ROOM_ROW_COMMANDS") for way in range(h["ROOM_WAYS"])]
	for way, name in enumerate(WAYS):
		master = column(way, "ROOM_ROW_MASTER")
		vdp1 = [v & ((1 << h["ROOM_MARK_SHIFT"]) - 1) for v in column(way, "ROOM_ROW_VDP1")]
		marks = [v >> h["ROOM_MARK_SHIFT"] for v in column(way, "ROOM_ROW_VDP1")]
		copies = column(way, "ROOM_ROW_COPIES")
		count = len(master)
		line = (f"{name:10s} {sum(commands[way]) / count:6.1f} commands, "
			f"master {sum(master) / count * us / 1000:6.3f} ms (to {max(master) * us / 1000:.3f}), "
			f"VDP1 {sum(vdp1) / count * us / 1000:6.3f} ms")
		if any(copies):
			line += f", {sum(copies)} copies, the last at step {max(s for s, c in enumerate(copies) if c)}"
		if any(m != MARK_EXACT for m in marks):
			line += f"; {sum(m != MARK_EXACT for m in marks)} VDP1 times not exact"
		print(line)
		if way == h["ROOM_WAY_AUTO"]:
			textures = h["ROOM_TEXTURES"]
			if not any(copies) or sum(copies) > textures * 2:
				fails.append(f"{sum(copies)} copies for {textures} textures in 2 and 4 columns")
	whole, hand, auto = commands
	if any(a >= b for a, b in zip(auto, hand)):
		fails.append("as many commands as by hand at a step")
	if any(a < b for a, b in zip(auto, whole)):
		fails.append("fewer commands than whole at a step")
	far = reach(h)
	print(f"by hand: nearer than {h['ROOM_HAND_DISTANCE']} units; no square slides over {LIMIT} dots from {far:.1f} on")
	if not far <= h["ROOM_HAND_DISTANCE"] < far + 2:
		fails.append("room.h's distance isn't the model's")
	for fail in fails:
		print(f"FAIL: {fail}")
	print("room: " + ("failed" if fails else "passed"))
	return 1 if fails else 0


if __name__ == "__main__":
	sys.exit(main())
