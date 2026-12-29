#!/usr/bin/env python3
"""
Name:         draw_list_auto.py
Description:  Checks the automatic interval's test (#1182). draw_list_auto_show shows a list and a VDP2 setting a field,
              with about 80 % of it taken in the CPU and in the VDP1: every picture taken has the sprites and the back
              screen of the same list, and 120 lists take 120 fields. --control checks the disc that writes table 0's
              CMDLINK itself in the V blank that applies the registers, which must show sprites and back screen of
              different lists.
Version:      0.1.0
Created:      29-12-2026
Modified:     29-12-2026
Author:       Sebastian Toyos

    py sdk/tests/draw_list_auto/draw_list_auto.py <build>/tests/draw_list_auto [--control] [--emulator ...]
"""

import argparse
import pathlib
import sys

# framecheck and chipcheck live in sdk/tests, the parent of this script's folder.
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent.parent))

import chipcheck
import framecheck

# Janus discs reach main() around frame 855 with the US BIOS. Consecutive frames: a picture out of step can be one of
# several.
MOVING = (951, 952, 953, 978, 1005)

RESULT_NAMES = ("magic", "lists", "fields", "draw", "show")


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


def colours(frame, top, bottom):
	width, _, data = frame
	return {bytes(data[(y * width + x) * 4:(y * width + x) * 4 + 3]) for y in range(top, bottom) for x in range(width)}


def one_list(scene, frame):
	"""Whether the sprites and the back screen are of one list: a colour each, the sprites' half the back screen's."""
	sprites = colours(frame, 0, scene["STRIPS"] * scene["STRIP_HEIGHT"])
	back = colours(frame, scene["STRIPS"] * scene["STRIP_HEIGHT"], frame[1])
	if len(sprites) != 1 or len(back) != 1:
		return False
	dark, bright = sprites.pop(), back.pop()
	return dark != bright and all((d == 0) == (b == 0) and (b == 0 or b // 3 < d < 2 * b // 3)
		for d, b in zip(dark, bright))


def check(ok, what, fails):
	print("%s %s" % ("ok  " if ok else "FAIL", what))
	if not ok:
		fails.append(what)


def main(argv=None):
	parser = argparse.ArgumentParser(description="The automatic interval's test (#1182).")
	parser.add_argument("build", help="the folder with the discs")
	parser.add_argument("--control", action="store_true", help="check the control disc: it must fail")
	parser.add_argument("--out", default=None, help="output directory (default: <build>/draw_list_auto_out)")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args(argv)

	scene = chipcheck.read_scene(str(pathlib.Path(__file__).resolve().parent / "scene.h"))
	build = pathlib.Path(args.build)
	out_dir = pathlib.Path(args.out) if args.out else build / (
		"draw_list_auto_control_out" if args.control else "draw_list_auto_out")
	out_dir.mkdir(parents=True, exist_ok=True)

	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(str(e), file=sys.stderr)
		return 2

	way = "control" if args.control else "show"
	disc = "draw_list_auto_" + way
	fails = []
	_, vram = run_disc(run, build, out_dir, disc, MOVING[-1] + 200, dump=True)
	results = {name: word(vram, scene["RESULT_VRAM"] + 2 * i) for i, name in enumerate(RESULT_NAMES)}
	check(results["magic"] == scene["RESULT_MAGIC"], way + " ran", fails)

	for frames in MOVING:
		picture, _ = run_disc(run, build, out_dir, disc, frames)
		check(one_list(scene, picture), "%s: sprites and back screen of one list at frame %d" % (way, frames), fails)

	lists, fields = results["lists"], results["fields"]
	check(abs(fields - lists) <= lists // 20, "%s: %d lists in %d fields" % (way, lists, fields), fails)
	print("%s: the VDP1's drawing took %d SH-2 cycles" % (way, results["draw"] * 8))

	if not args.control:
		# Not a wait for the change, which is up to a field: 448,000 cycles.
		check(results["show"] * 8 < 20000, "show: draw_list_show returns at once", fails)
		print("show: draw_list_show with no change to wait for took %d SH-2 cycles" % (results["show"] * 8))

	if args.control:
		if not any("of one list" in f for f in fails):
			print("draw_list_auto: CONTROL: every picture was of one list")
			return 1
		print("draw_list_auto: control failed as it must")
		return 0

	if fails:
		print("draw_list_auto: %d FAIL" % len(fails))
		return 1
	print("draw_list_auto: passed")
	return 0


if __name__ == "__main__":
	sys.exit(main())
