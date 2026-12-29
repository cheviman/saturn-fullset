#!/usr/bin/env python3
"""
Name:         draw_list_region.py
Description:  Checks the frames' region test (#1183). draw_list_region_shared (the list and a run in one region of
              1,600 tables) against draw_list_region_hand (the list the program writes itself) and
              draw_list_region_places (the run in two fixed places): while the lists change, every picture taken is one
              whole list; once they are all the same, the picture is the hand-written one's, dot for dot; the lists of
              200 and 1,300 tables by turns take the fields they take with fixed places; and a run longer than the
              region is refused. --control checks the disc whose draw_list lays one frame over the other, which must
              fail on a picture.
Version:      0.1.0
Created:      29-12-2026
Modified:     29-12-2026
Author:       Sebastian Toyos

    py sdk/tests/draw_list_region/draw_list_region.py <build>/tests/draw_list_region [--control] [--emulator ...]
"""

import argparse
import pathlib
import sys

# framecheck and chipcheck live in sdk/tests, the parent of this script's folder.
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent.parent))

import chipcheck
import framecheck

# Janus discs reach main() around frame 855 with the US BIOS. The lists change up to their number 200: at these frames
# every program is still changing them. At the last one every list is 1,300 tables long and waits for the one before.
MOVING = (951, 978, 1005, 1040)
# All the lists alike by now, in the slowest program too.
STILL = 1380

RESULT_NAMES = ("magic", "lists", "fields", "submit", "refused")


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


def whole(scene, frame):
	"""Whether the picture is one list: two colours, the second half of the first."""
	width, _, data = frame
	height = scene["STRIPS"] * scene["STRIP_HEIGHT"]
	seen = {bytes(data[(y * width + x) * 4:(y * width + x) * 4 + 3]) for y in range(height) for x in range(width)}
	if len(seen) != 2:
		return False
	dark, bright = sorted(seen, key=sum)
	return all((d == 0) == (b == 0) and (b == 0 or b // 3 < d < 2 * b // 3) for d, b in zip(dark, bright))


def check(ok, what, fails):
	print("%s %s" % ("ok  " if ok else "FAIL", what))
	if not ok:
		fails.append(what)


def main(argv=None):
	parser = argparse.ArgumentParser(description="The frames' region test (#1183).")
	parser.add_argument("build", help="the folder with the discs")
	parser.add_argument("--control", action="store_true", help="check the control disc: it must fail")
	parser.add_argument("--out", default=None, help="output directory (default: <build>/draw_list_region_out)")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args(argv)

	scene = chipcheck.read_scene(str(pathlib.Path(__file__).resolve().parent / "scene.h"))
	build = pathlib.Path(args.build)
	out_dir = pathlib.Path(args.out) if args.out else build / (
		"draw_list_region_control_out" if args.control else "draw_list_region_out")
	out_dir.mkdir(parents=True, exist_ok=True)

	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(str(e), file=sys.stderr)
		return 2

	discs = ("control",) if args.control else ("hand", "places", "shared")
	hand_still, _ = run_disc(run, build, out_dir, "draw_list_region_hand", STILL)
	fails = []
	fields_of = {}

	for way in discs:
		disc = "draw_list_region_" + way
		still, vram = run_disc(run, build, out_dir, disc, STILL, dump=True)
		results = {name: word(vram, scene["RESULT_VRAM"] + 2 * i) for i, name in enumerate(RESULT_NAMES)}
		check(results["magic"] == scene["RESULT_MAGIC"], way + " ran", fails)

		for frames in MOVING:
			moving, _ = run_disc(run, build, out_dir, disc, frames)
			check(whole(scene, moving), "%s: one whole list at frame %d" % (way, frames), fails)

		check(still[2] == hand_still[2], way + ": the still picture is the hand-written one's", fails)

		lists, fields = results["lists"], results["fields"]
		lists, fields = results["lists"], results["fields"]
		fields_of[way] = fields
		print("%s: %d lists in %d fields" % (way, lists, fields))

		if way != "hand":
			print("cost, %s, the longest submit: %d SH-2 cycles" % (way, results["submit"] * 8))
		if way == "shared":
			check(results["refused"] == 1, "shared: a run longer than the region is refused", fails)
			check(fields <= fields_of["places"] + lists // 20,
				"shared: %d fields, %d with fixed places" % (fields, fields_of["places"]), fails)

	if args.control:
		if any(" ran" in f for f in fails) or not any("one whole list" in f for f in fails):
			print("draw_list_region: CONTROL: no picture was broken")
			return 1
		print("draw_list_region: control failed as it must")
		return 0

	if fails:
		print("draw_list_region: %d FAIL" % len(fails))
		return 1
	print("draw_list_region: passed")
	return 0


if __name__ == "__main__":
	sys.exit(main())
