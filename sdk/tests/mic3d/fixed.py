#!/usr/bin/env python3
"""
Name:         fixed.py
Description:  Runs the test disc of a model drawn from its lists (#1048, sdk/tests/mic3d/fixed.c) and checks where libmic3d says
              the camera is within the lists' range, against the range of walk.view in floating point.
Version:      0.1.0
Created:      26-12-2026
Author:       Sebastian Toyos

The cameras are fixed.h's: distances and heights on both sides of the range's ends, turns all the way round, with the model as
it is and turned and moved in the world, and the same for a range of more than half a turn. The control asks for the range a
step of the turns further. With --refused the disc is mic3d_fixed_refused, which draws from 4 degrees past the range and must
stop on the assert.

    py sdk/tests/mic3d/fixed.py <mic3d_fixed.cue> [--control | --refused] [--out FOLDER] [emulator options]
"""

import argparse
import re
import struct
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent))

import chipcheck
import framecheck

FRAMES = 1900
FRAMES_REFUSED = 1100
VIEW = HERE.parent.parent / "samples" / "walker" / "walk.view"
ASSERTION = "mesh_fixed_camera_test("


def read_header():
	text = (HERE / "fixed.h").read_text(encoding="utf-8")
	h = {name: int(value, 0) for name, value in re.findall(r"^#define FIXED_(\w+) (0x[0-9A-Fa-f]+|\d+)$", text, re.M)}
	h.update({name: [int(x) for x in values.split(",")] for name, values in re.findall(r"^#define FIXED_(\w+) \{(.*)\}$", text, re.M)})
	return h


def read_view():
	view = {}
	for line in VIEW.read_text(encoding="utf-8").splitlines():
		words = line.split("#")[0].split()
		if words:
			view[words[0]] = [float(x) for x in words[1:]]
	return {name: (v[0], v[-1]) for name, v in view.items() if name in ("distance", "height", "turn")}


def expected(h, control):
	"""Each place's answer, in fixed.c's order, and what it is."""
	view = read_view()
	turns = (view["turn"], (h["WIDE_FIRST"], h["WIDE_LAST"]))
	for first, last in turns:
		for world in range(h["WORLDS"]):
			for distance in h["DISTANCE_LIST"]:
				for height in h["HEIGHT_LIST"]:
					for t in range(h["TURNS"]):
						turn = h["TURN_FIRST"] + t * h["TURN_STEP"]
						past = (turn - first - (h["TURN_STEP"] if control else 0)) % 360
						inside = view["distance"][0] <= distance <= view["distance"][1] and past <= last - first \
							and view["height"][0] <= height <= view["height"][1]
						yield inside, f"from {first:g} to {last:g}, world {world}: distance {distance}, height {height}, turn {turn}"


def check(run, cue, folder, control):
	dump = folder / "dump"
	dump.mkdir(parents=True, exist_ok=True)
	code, lines, stderr = framecheck.run_emulator(run, cue, FRAMES, folder / "frame.png", None, dump)
	if code != 0:
		return [f"{run.kind}: exit {code}\n" + "\n".join(lines) + stderr[-2000:]], ""
	h = read_header()
	vram = (dump / "vdp2-vram.bin").read_bytes()[h["RECORD_OFFSET"]:]
	done, drawn, other = struct.unpack(">3I", vram[:12])
	if done != h["DONE"]:
		return [f"not done in {FRAMES} frames"], ""
	places = list(expected(h, control))
	answers = vram[h["WORDS"] * 4:][:len(places)]
	fails = [f"{what}: {'in' if got else 'out'}, not {'in' if want else 'out'}" for got, (want, what) in zip(answers, places)
		if bool(got) != want]
	inside = sum(want for want, _ in places[:len(places) // h["RANGES"]])
	if not control and (drawn != inside or other):
		fails.append(f"{drawn} places drawn of {inside}, {other} with another count of commands than the frame's list")
	return fails, f"{len(places)} cameras, {sum(want for want, _ in places)} of them within the range; {drawn} pictures drawn, each with its list's commands"


def check_refused(run, cue, folder):
	dump = folder / "dump"
	dump.mkdir(parents=True, exist_ok=True)
	code, lines, stderr = framecheck.run_emulator(run, cue, FRAMES_REFUSED, folder / "frame.png", None, dump)
	if code != 0:
		return [f"{run.kind}: exit {code}\n" + "\n".join(lines) + stderr[-2000:]], ""
	screen = "".join("".join(line.split()) for line in chipcheck.dbgio_text((dump / "vdp2-vram.bin").read_bytes()))
	return ([] if ASSERTION in screen else [f"no assert with {ASSERTION}: {screen[:300]}"]), f"stopped on {ASSERTION}"


def main():
	parser = argparse.ArgumentParser(description="Where a model's lists may be drawn from, against walk.view.")
	parser.add_argument("cue", help="mic3d_fixed's .cue file")
	parser.add_argument("--control", action="store_true", help="ask for a range a step further: the check must fail")
	parser.add_argument("--refused", action="store_true", help="the disc must stop on its assert")
	parser.add_argument("--out", metavar="FOLDER", help="run in this folder and keep it")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()
	cue = Path(args.cue).resolve()
	if not cue.is_file():
		parser.error(f"no such file: {cue}")
	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(f"fixed: {e}")
		return 2
	print(f"emulator: {run}")
	with tempfile.TemporaryDirectory(prefix="janus-fixed-") as tmp:
		folder = Path(args.out).resolve() if args.out else Path(tmp)
		fails, text = check_refused(run, cue, folder) if args.refused else check(run, cue, folder, args.control)
	good = bool(fails) if args.control else not fails
	print(f"{'ok' if good else 'FAIL'} {cue.stem}{' (control, it must fail)' if args.control else ''}: {text}")
	for fail in fails[:8]:
		print(f"     {fail}")
	return 0 if good else 1


if __name__ == "__main__":
	sys.exit(main())
