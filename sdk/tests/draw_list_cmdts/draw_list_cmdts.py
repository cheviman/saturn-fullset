#!/usr/bin/env python3
"""
Name:         draw_list_cmdts.py
Description:  Checks the program's tables test (#1180): draw_list_cmdts_copy (the models copied into the list) and
              draw_list_cmdts_run (the models in called runs) against draw_list_cmdts_hand (the same tables in a
              list the program writes itself): the pictures are the same, dot for dot, and the run too short refused.
              It prints the costs the programs measured. --control checks the disc with the first model at another
              depth, which must fail on the picture.
Version:      0.1.0
Created:      29-12-2026
Modified:     29-12-2026
Author:       Sebastian Toyos

    py sdk/tests/draw_list_cmdts/draw_list_cmdts.py <build>/tests/draw_list_cmdts [--control] [--emulator ...]
"""

import argparse
import pathlib
import sys

# framecheck and chipcheck live in sdk/tests, the parent of this script's folder.
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent.parent))

import chipcheck
import framecheck

# Janus discs reach main() around frame 855 with the US BIOS; the models last move at their frame 8.
FRAMES = 1380

# The result words, by index.
RESULT_NAMES = ("magic", "refused", "ticks_model1", "ticks_model2", "ticks_list")


def word(data, offset):
	"""The big-endian 16-bit word at offset."""
	return int.from_bytes(data[offset:offset + 2], "big")


def run_disc(run, build, out_dir, disc):
	"""One disc's frame (width, height, rgba) and VDP1 VRAM."""
	png = out_dir / (disc + ".png")
	dump = out_dir / ("dump_" + disc)
	code, _, stderr = framecheck.run_emulator(run, str(build / (disc + ".cue")), FRAMES, str(png),
		dump_dir=str(dump))
	if code != 0:
		print(stderr, file=sys.stderr)
		raise SystemExit(2)
	return framecheck.read_rgba(str(png)), (dump / "vdp1-vram.bin").read_bytes()


def results_of(scene, vram):
	return {name: word(vram, scene["RESULT_VRAM"] + 2 * i) for i, name in enumerate(RESULT_NAMES)}


def check(ok, what, fails):
	print("%s %s" % ("ok  " if ok else "FAIL", what))
	if not ok:
		fails.append(what)


def differing_dots(a, b):
	"""How many dots of two frames differ, and the first one."""
	width, height, first = a[0], a[1], None
	count = 0
	for y in range(height):
		row = slice(y * width * 4, (y + 1) * width * 4)
		if a[2][row] == b[2][row]:
			continue
		for x in range(width):
			at = slice((y * width + x) * 4, (y * width + x) * 4 + 3)
			if a[2][at] != b[2][at]:
				count += 1
				first = first or (x, y)
	return count, first


def main(argv=None):
	parser = argparse.ArgumentParser(description="The program's tables test (#1180).")
	parser.add_argument("build", help="the folder with the discs")
	parser.add_argument("--control", action="store_true", help="check the control disc: it must fail")
	parser.add_argument("--out", default=None, help="output directory (default: <build>/draw_list_cmdts_out)")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args(argv)

	scene = chipcheck.read_scene(str(pathlib.Path(__file__).resolve().parent / "scene.h"))
	build = pathlib.Path(args.build)
	out_dir = pathlib.Path(args.out) if args.out else build / (
		"draw_list_cmdts_control_out" if args.control else "draw_list_cmdts_out")
	out_dir.mkdir(parents=True, exist_ok=True)

	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(str(e), file=sys.stderr)
		return 2

	discs = ("control",) if args.control else ("copy", "run")
	hand_frame, hand_vram = run_disc(run, build, out_dir, "draw_list_cmdts_hand")
	fails = []

	check(results_of(scene, hand_vram)["magic"] == scene["RESULT_MAGIC"], "hand ran", fails)
	colours = {bytes(hand_frame[2][i:i + 3]) for i in range(0, len(hand_frame[2]), 4)}
	check(len(colours) > 64, "the picture shows the models (%d colours)" % len(colours), fails)

	for way in discs:
		frame, vram = run_disc(run, build, out_dir, "draw_list_cmdts_" + way)
		results = results_of(scene, vram)
		check(results["magic"] == scene["RESULT_MAGIC"], way + " ran", fails)

		if way == "run":
			check(results["refused"] == 1, "a run too short refuses (got %d)" % results["refused"], fails)

		count, first = differing_dots(frame, hand_frame)
		check(count == 0, "%s: the picture is the hand-written one's (%d dots differ, first %s)" %
			(way, count, first), fails)
		print("cost, %s, SH-2 cycles (FRT ticks x 8): first model %d, second %d, the whole list %d" %
			(way, results["ticks_model1"] * 8, results["ticks_model2"] * 8, results["ticks_list"] * 8))

	if args.control:
		if any(" ran" in f for f in fails) or not any("picture is" in f for f in fails):
			print("draw_list_cmdts: CONTROL: it did not fail on the picture")
			return 1
		print("draw_list_cmdts: control failed as it must")
		return 0

	if fails:
		print("draw_list_cmdts: %d FAIL" % len(fails))
		return 1
	print("draw_list_cmdts: passed")
	return 0


if __name__ == "__main__":
	sys.exit(main())
