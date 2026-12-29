#!/usr/bin/env python3
"""
Name:         draw_list_frames.py
Description:  Checks the frames' test (#1182). draw_list_frames_two, _auto and _commit (draw_list's list in two places)
              against draw_list_frames_hand (the list the program writes itself, at table 0): while the lists change,
              every picture taken is one whole list; once they are all the same, the picture is the hand-written one's,
              dot for dot; and the lists take one field each where the hand-written ones take two. --control checks the
              disc whose draw_list sends each list over the one being drawn, which must fail on a picture.
Version:      0.1.0
Created:      29-12-2026
Modified:     29-12-2026
Author:       Sebastian Toyos

    py sdk/tests/draw_list_frames/draw_list_frames.py <build>/tests/draw_list_frames [--control] [--emulator ...]
"""

import argparse
import pathlib
import sys

# framecheck and chipcheck live in sdk/tests, the parent of this script's folder.
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent.parent))

import chipcheck
import framecheck

# Janus discs reach main() around frame 855 with the US BIOS. The lists change up to their number 200: at these frames
# every program is still changing them.
MOVING = (951, 978, 1005)
# All the lists alike by now, in the slowest program too.
STILL = 1380

RESULT_NAMES = ("magic", "lists", "fields", "submit")


def word(data, offset):
	"""The big-endian 16-bit word at offset."""
	return int.from_bytes(data[offset:offset + 2], "big")


def run_disc(run, build, out_dir, disc, frames, dump=False):
	"""One disc's frame (width, height, rgba), and VDP1 VRAM when asked for."""
	png = out_dir / ("%s_%d.png" % (disc, frames))
	dump_dir = out_dir / ("dump_" + disc) if dump else None
	code, _, stderr = framecheck.run_emulator(run, str(build / (disc + ".cue")), frames, str(png),
		dump_dir=str(dump_dir) if dump else None)
	if code != 0:
		print(stderr, file=sys.stderr)
		raise SystemExit(2)
	vram = (dump_dir / "vdp1-vram.bin").read_bytes() if dump else None
	return framecheck.read_rgba(str(png)), vram


def strips_of(scene, frame):
	"""The colours of each strip of a picture, but its first and last dots."""
	width, _, data = frame
	height = scene["STRIP_HEIGHT"]
	colours = []
	for strip in range(scene["STRIPS"]):
		seen = set()
		for y in range(strip * height, (strip + 1) * height):
			for x in range(0, width):
				at = (y * width + x) * 4
				seen.add(bytes(data[at:at + 3]))
		colours.append(seen)
	return colours


def whole(scene, frame):
	"""Whether the picture is one list: every strip of one colour, the same."""
	seen = set()
	for colours in strips_of(scene, frame):
		seen |= colours
	return len(seen) == 1


def check(ok, what, fails):
	print("%s %s" % ("ok  " if ok else "FAIL", what))
	if not ok:
		fails.append(what)


def main(argv=None):
	parser = argparse.ArgumentParser(description="The frames' test (#1182).")
	parser.add_argument("build", help="the folder with the discs")
	parser.add_argument("--control", action="store_true", help="check the control disc: it must fail")
	parser.add_argument("--out", default=None, help="output directory (default: <build>/draw_list_frames_out)")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args(argv)

	scene = chipcheck.read_scene(str(pathlib.Path(__file__).resolve().parent / "scene.h"))
	build = pathlib.Path(args.build)
	out_dir = pathlib.Path(args.out) if args.out else build / (
		"draw_list_frames_control_out" if args.control else "draw_list_frames_out")
	out_dir.mkdir(parents=True, exist_ok=True)

	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(str(e), file=sys.stderr)
		return 2

	discs = ("control",) if args.control else ("hand", "two", "auto", "commit")
	hand_still, _ = run_disc(run, build, out_dir, "draw_list_frames_hand", STILL)
	fails = []

	for way in discs:
		disc = "draw_list_frames_" + way
		still, vram = run_disc(run, build, out_dir, disc, STILL, dump=True)
		results = {name: word(vram, scene["RESULT_VRAM"] + 2 * i) for i, name in enumerate(RESULT_NAMES)}
		check(results["magic"] == scene["RESULT_MAGIC"], way + " ran", fails)

		for frames in MOVING:
			moving, _ = run_disc(run, build, out_dir, disc, frames)
			check(whole(scene, moving), "%s: one whole list at frame %d" % (way, frames), fails)

		check(still[2] == hand_still[2], way + ": the still picture is the hand-written one's", fails)

		lists, fields = results["lists"], results["fields"]
		# The hand-written one waits for the VDP1 before it starts on the next list: two fields each.
		want = 2 if way == "hand" else 1
		check(abs(fields - want * lists) <= lists // 20,
			"%s: %d lists in %d fields, %d each" % (way, lists, fields, want), fails)

		if way != "hand":
			print("cost, %s, the longest submit: %d SH-2 cycles" % (way, results["submit"] * 8))

	if args.control:
		if any(" ran" in f for f in fails) or not any("one whole list" in f for f in fails):
			print("draw_list_frames: CONTROL: no picture was broken")
			return 1
		print("draw_list_frames: control failed as it must")
		return 0

	if fails:
		print("draw_list_frames: %d FAIL" % len(fails))
		return 1
	print("draw_list_frames: passed")
	return 0


if __name__ == "__main__":
	sys.exit(main())
