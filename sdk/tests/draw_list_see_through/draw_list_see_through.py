#!/usr/bin/env python3
"""
Name:         draw_list_see_through.py
Description:  Checks the draw_list see-through test (#1164). The frame with draw_list_see_through_*_add() must be, dot by
              dot, the frame drawn by hand, with every table added and the copies counted; with no room for the copies the
              calls must add as many as fit and count the rest. A see-through sprite over the rows the erase doesn't
              reach must give the same frame with draw_list_erase_cover_add() as with no cover. It prints what the call and
              the plain add cost. --control compares the frame of the plain adds with the hand one, and that of a cover
              added as a plain polygon with that of no cover: both must differ.
Version:      0.1.0
Created:      29-12-2026
Modified:     29-12-2026
Author:       Sebastian Toyos

    py -3.14t sdk/tests/draw_list_see_through/draw_list_see_through.py <build>/tests/draw_list_see_through [--control]
"""

import argparse
import pathlib
import sys

# framecheck and chipcheck live in sdk/tests, the parent of this script's folder.
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent.parent))

import chipcheck
import framecheck

# Janus discs reach main() near frame 855 with the US BIOS; 1380 leaves room for the frames.
FRAMES = 1380

TABLE_SIZE = 0x20
# The FRT counts the SH-2's clock over 8.
FRT_DIVIDER = 8


def word(vram, at):
	return int.from_bytes(vram[at:at + 2], "big")


def results(vram, scene, offset, count):
	return [word(vram, scene["RESULT_VRAM"] + offset + 2 * i) for i in range(count)]


def run_disc(run, build, out_dir, name):
	"""Runs a disc; returns (VDP1 VRAM, the frame's pixels)."""
	png = out_dir / (name + ".png")
	dump = out_dir / ("dump_" + name)
	code, _, stderr = framecheck.run_emulator(run, str(build / (name + ".cue")), FRAMES, str(png), dump_dir=str(dump))
	if code != 0:
		raise RuntimeError("%s: the emulator gave %d: %s" % (name, code, stderr))
	return (dump / "vdp1-vram.bin").read_bytes(), framecheck.read_rgba(str(png))


def differing(first, second):
	"""The dots that differ between two frames of read_rgba, and the first one."""
	if first[:2] != second[:2]:
		return -1, None
	width = first[0]
	at = [i // 4 for i in range(0, len(first[2]), 4) if first[2][i:i + 4] != second[2][i:i + 4]]
	return len(at), ((at[0] % width, at[0] // width) if at else None)


def check_frame(name, vram, scene, copies, clips):
	fails = []
	adds = scene["ADDS"]
	# The preamble and the second window's two, then the copies and their clips.
	count = 3 + adds + 2 + copies + clips
	want = [scene["RESULT_MAGIC"], adds, count, 0]
	got = results(vram, scene, 0, len(want))
	if got != want:
		fails.append("%s: results (magic, added, count, refused): got %s, expected %s" % (name, got, want))
	return fails


def check_refuse(vram, scene):
	fails = []
	under = scene["REFUSE_UNDER"]
	magic = scene["RESULT_MAGIC"]
	# The preamble, the sprites and the see-through shape.
	added = 3 + under + 1
	# Room for both clips and as many copies as the list leaves besides the end; the nearest are left out.
	fit = scene["REFUSE_TABLES"] - 1 - added - 2
	for label, offset, count, refused in (("two copies fit", 0, added + 2 + fit, under - fit),
			("no copy fits", 8, added, under)):
		got = results(vram, scene, offset, 4)
		if got != [magic, 1, count, refused]:
			fails.append("refuse, %s: (magic, added, count, refused): got %s, expected %s" %
				(label, got, [magic, 1, count, refused]))
	# The copies are of the farthest sprites, in the order they are drawn: table 3 and 4 are those, after the clip.
	for i in range(fit):
		source = word(vram, (3 + i) * TABLE_SIZE + 0x0C)
		copy = word(vram, (added + 1 + i) * TABLE_SIZE + 0x0C)
		if source != copy:
			fails.append("refuse: copy %d has X %d, the sprite it copies %d" % (i, copy, source))
	return fails


def check_cover(name, vram, scene, adds, copies):
	# The preamble, the adds, and the copies between their two clips.
	want = [scene["RESULT_MAGIC"], adds, 3 + adds + copies + 2, 0]
	got = results(vram, scene, 0, len(want))
	if got != want:
		return ["%s: results (magic, added, count, refused): got %s, expected %s" % (name, got, want)]
	return []


def print_cost(vram, scene):
	got = results(vram, scene, 0, 2 + scene["COST_CASES"] * 3)
	if got[0] != scene["RESULT_MAGIC"]:
		return ["cost: the disc didn't end its run"]
	cases = ((10, 0, ""), (100, 0, ""), (300, 0, ""), (100, 10, ""), (100, 50, ""), (300, 50, ""),
		(100, 50, ", nearest added first"), (100, 0, ", distorted sprites"))
	fails = []
	print("cost, SH-2 cycles (FRT ticks x %d):" % FRT_DIVIDER)
	for i, (looked, copied, order) in enumerate(cases):
		plain, see, made = got[1 + i * 3:4 + i * 3]
		if made != copied:
			fails.append("cost: case %d copied %d tables, expected %d" % (i, made, copied))
		print("  %3d tables looked at, %2d copied%s: the add %d, the see-through add %d" %
			(looked, copied, order, plain * FRT_DIVIDER, see * FRT_DIVIDER))
	adds = scene["COST_ADDS"]
	ticks = got[1 + scene["COST_CASES"] * 3]
	print("  draw_list_sprite_add(), %d of them: %.1f cycles each" % (adds, ticks * FRT_DIVIDER / adds))
	return fails


def main(argv=None):
	parser = argparse.ArgumentParser(description="The draw_list see-through test (#1164).")
	parser.add_argument("build", help="the folder with the discs")
	parser.add_argument("--control", action="store_true", help="the check where it must fail")
	parser.add_argument("--out", default=None, help="output directory (default: <build>/draw_list_see_through_out)")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args(argv)

	scene = chipcheck.read_scene(str(pathlib.Path(__file__).resolve().parent / "scene.h"))
	build = pathlib.Path(args.build)
	out_dir = pathlib.Path(args.out) if args.out else build / "draw_list_see_through_out"
	out_dir.mkdir(parents=True, exist_ok=True)

	copies = scene["COPIES_SHIELD"] + scene["COPIES_BEAM"] + scene["COPIES_NOTHING"] + scene["COPIES_WATER"]

	try:
		run = framecheck.resolve_run(args)
		disc = lambda name: run_disc(run, build, out_dir, name)
		hand = disc("draw_list_see_through_hand")

		if args.control:
			plain = disc("draw_list_see_through_plain")
			dots, first = differing(plain[1], hand[1])
			fails = check_frame("plain", plain[0], scene, 0, 0)
			# A plain polygon is copied with the sprite, and erases the see-through one inside its box.
			covered = disc("draw_list_see_through_cover_plain")
			fails += check_cover("plain cover", covered[0], scene, 3, 2)
			holes, hole = differing(covered[1], disc("draw_list_see_through_cover_none")[1])
			for line in fails:
				print("FAIL " + line)
			if fails or dots <= 0 or holes <= 0:
				print("draw_list_see_through: CONTROL: passed where it must fail")
				return 1
			print("draw_list_see_through: failed as expected (%d dots differ, first %s; with a plain cover %d, first %s)" %
				(dots, first, holes, hole))
			return 0

		call = disc("draw_list_see_through")
		fails = check_frame("call", call[0], scene, copies, 3 * 2)
		# A frame of nothing would be equal in both: the sprites must be there.
		colours = {bytes(hand[1][2][i:i + 3]) for i in range(0, len(hand[1][2]), 4)}
		if len(colours) < 64:
			fails.append("the hand frame shows %d colours: nothing drawn" % len(colours))
		dots, first = differing(call[1], hand[1])
		if dots != 0:
			fails.append("the frame differs from the hand one: %d dots, first %s" % (dots, first))
		covered = disc("draw_list_see_through_cover")
		bare = disc("draw_list_see_through_cover_none")
		fails += check_cover("cover", covered[0], scene, 3, 1)
		fails += check_cover("no cover", bare[0], scene, 2, 1)
		holes, hole = differing(covered[1], bare[1])
		if holes != 0:
			fails.append("the cover changes the frame: %d dots, first %s" % (holes, hole))
		fails += check_refuse(disc("draw_list_see_through_refuse")[0], scene)
		fails += print_cost(disc("draw_list_see_through_cost")[0], scene)
	except (ValueError, OSError, RuntimeError) as e:
		print("draw_list_see_through: FAIL: %s" % e)
		return 2

	for line in fails:
		print("FAIL " + line)
	print("draw_list_see_through: %s" % ("%d FAIL lines" % len(fails) if fails else "passed"))
	return 1 if fails else 0


if __name__ == "__main__":
	sys.exit(main())
