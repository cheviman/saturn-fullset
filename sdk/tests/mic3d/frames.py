#!/usr/bin/env python3
"""
Name:         frames.py
Description:  Runs the test disc of a model animated by its points (#1047, sdk/tests/mic3d/frames.c) and checks what it
              counted: each frame of the walker sample's model against the still model of the same file.
Version:      0.1.0
Created:      26-12-2026
Author:       Sebastian Toyos

In 16 bits the points are the files' (their coordinates are on a grid the 16 bits hold), so every command must be the still
model's, word by word; a normal has 14 bits of its 16, so a light may be one of 32 levels apart where it was on the edge of
two. In 8 bits a point is half a 255th of the model's size off at most, some 0.14 units here, so a corner may be a dot apart,
a face on edge be seen or not, two faces trade places in the sort, and a light be two levels off. Half way between two frames a point is the middle of the two to a step of fix16, and inside the
sphere. The control, mic3d_frames_control, compares each frame with the next one's file and passes only when it fails.

    py sdk/tests/mic3d/frames.py <mic3d_frames.cue> [--control] [--frames N] [--out FOLDER] [emulator options]
"""

import argparse
import re
import struct
import sys
import tempfile
from pathlib import Path

# framecheck is in sdk/tests, one folder up from this script.
sys.path.insert(0, str(Path(__file__).resolve().parent.parent))

import framecheck

HERE = Path(__file__).resolve().parent
# The program starts near frame 855 (#832), and compares 56 pairs of lists.
FRAMES = 1300
WALK_FRAMES = 8
FACES_MOST = 72
# The rows that aren't lists of 16 bits: how many dots a corner and how many levels a light may be off.
DOTS_BYTES = 1
LEVELS = {"16": 1, "8": 2}
# A flat light one level apart is one word of a command, and so is a face's place in the list: how many of the lists' faces
# may have one, of a hundred.
FACES_APART = {"16": 2, "8": 20}


def read_header(path):
	text = path.read_text(encoding="utf-8")
	h = {name: int(value.removesuffix("UL"), 0) for name, value in
		re.findall(r"^#define\s+(FRAMES_\w+)\s+((?:0x[0-9A-Fa-f]+|\d+)(?:UL)?)\s*$", text, re.M)}
	h["names"] = re.findall(r'"([^"]+)"', re.search(r"FRAMES_ROW_NAMES (.*)", text)[1])
	return h


def check(run, cue, h, frames, folder):
	dump = folder / (cue.stem + "-dump")
	dump.mkdir(parents=True, exist_ok=True)
	code, lines, stderr = framecheck.run_emulator(run, cue, frames, folder / (cue.stem + ".png"), None, dump)
	if code != 0:
		return [f"{run.kind}: exit {code}\n" + "\n".join(lines) + stderr[-2000:]], ""
	rows, words, costs = h["FRAMES_ROWS"], h["FRAMES_ROW_WORDS"], h["FRAMES_COSTS"]
	record = struct.unpack_from(f">{1 + rows * words + costs}I", (dump / "vdp2-vram.bin").read_bytes(), h["FRAMES_RECORD_OFFSET"])
	if record[0] != h["FRAMES_DONE"]:
		return [f"not done in {frames} frames"], ""
	fails = []
	for r, name in enumerate(h["names"]):
		lists, commands, other, corners, dots, wrong, lights, levels = record[1 + r * words:][:words]
		print(f"  {name:13} {lists:3} compared, {commands:5} commands or points, {other} of another length, {corners} coordinates apart by "
			f"{dots} at most, {wrong} other words, {lights} corners' colours by {levels} levels")
		if name == "between":
			if lists != WALK_FRAMES * 3 or corners or dots > 1 or wrong:
				fails.append(f"{name}: {corners} coordinates past a step, {dots} at most, {wrong} points out of the sphere")
			continue
		bits = name.split()[0]
		if lists != WALK_FRAMES or not WALK_FRAMES * 20 < commands <= WALK_FRAMES * FACES_MOST or other > (0 if bits == "16" else WALK_FRAMES // 2):
			fails.append(f"{name}: {lists} lists of {commands} commands, {other} of another length")
		if dots > (0 if bits == "16" else DOTS_BYTES):
			fails.append(f"{name}: a corner is {dots} dots from the still model's")
		if wrong * 100 > commands * (0 if name == "16 bits" else FACES_APART[bits]):
			fails.append(f"{name}: {wrong} words that aren't corners differ")
		if levels > LEVELS[bits] or (lights and "lit" not in name):
			fails.append(f"{name}: a corner's light is {levels} levels from the still model's")
	made, made_bytes, between, drawn = record[1 + rows * words:]
	return fails, (f"a frame worked out in {made} counts of the FRT from 16 bits, {made_bytes} from 8, {between} between two; "
		f"a still model's points and commands {drawn}")


def main():
	parser = argparse.ArgumentParser(description="A model animated by its points against its files one by one.")
	parser.add_argument("cue", help="mic3d_frames's .cue file")
	parser.add_argument("--control", action="store_true", help="the disc is the control: it must fail")
	parser.add_argument("--frames", type=int, default=FRAMES)
	parser.add_argument("--out", metavar="FOLDER", help="run in this folder and keep it")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()
	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(f"frames: {e}")
		return 2
	print(f"emulator: {run}")
	cue = Path(args.cue).resolve()
	if not cue.is_file():
		print(f"not found: {cue}")
		return 2
	with tempfile.TemporaryDirectory(prefix="janus-frames-") as tmp:
		folder = Path(args.out).resolve() if args.out else Path(tmp)
		folder.mkdir(parents=True, exist_ok=True)
		fails, text = check(run, cue, read_header(HERE / "frames.h"), args.frames, folder)
	good = bool(fails) if args.control else not fails
	print(f"{'ok' if good else 'FAIL'} {cue.stem}{' (control, it must fail)' if args.control else ''}: {text}")
	for fail in fails:
		print(f"     {fail}")
	return 0 if good else 1


if __name__ == "__main__":
	sys.exit(main())
