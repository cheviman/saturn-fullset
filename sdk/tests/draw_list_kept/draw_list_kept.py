#!/usr/bin/env python3
"""
Name:         draw_list_kept.py
Description:  Checks the kept run test (#1144): draw_list_kept (a run of tables kept in VDP1 VRAM and called with
              draw_list_kept_add) against draw_list_kept_one_by_one (the same tables added with draw_list_sprite_add
              and draw_list_shape_add): the two pictures are the same, dot for dot; the run's place holds the very
              tables the other disc's list has, then a skip return; and each list calls it where the other has them.
              It prints the two costs the program measured. The control disc sorts the call as the nearest table,
              and must fail on the picture.
Version:      0.1.0
Created:      28-12-2026
Modified:     29-12-2026 (the control needs both programs to have run)
Author:       Sebastian Toyos

    py sdk/tests/draw_list_kept/draw_list_kept.py <build>/tests/draw_list_kept [--control] [--emulator ...]
"""

import argparse
import pathlib
import sys

# framecheck and chipcheck live in sdk/tests, the parent of this script's folder.
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent.parent))

import chipcheck
import framecheck

# Janus discs reach main() around frame 855 with the US BIOS; the run's last writing is its frame 8.
FRAMES = 1380

TABLE_BYTES = 32

# CMDCTRL's words (ST-013-R3, the jump modes): the end bit, the skip call and the skip return.
CTRL_END = 0x8000
CTRL_SKIP_CALL = 0x6000
CTRL_SKIP_RETURN = 0x7000

# The result words, by index.
RESULT_NAMES = ("magic", "place0", "place1", "count", "refused", "ticks_frame", "ticks_write")


def word(data, offset):
	"""The big-endian 16-bit word at offset."""
	return int.from_bytes(data[offset:offset + 2], "big")


def list_tables(vram):
	"""The list's tables from table 0 to its end, as they lie (no link followed), 32 bytes each."""
	tables = []
	for offset in range(0, len(vram), TABLE_BYTES):
		tables.append(bytes(vram[offset:offset + TABLE_BYTES]))
		if word(vram, offset) & CTRL_END:
			return tables
	raise ValueError("the list has no end")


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
	parser = argparse.ArgumentParser(description="The kept run test (#1144).")
	parser.add_argument("build", help="the folder with the discs")
	parser.add_argument("--control", action="store_true", help="check the control disc: it must fail")
	parser.add_argument("--out", default=None, help="output directory (default: <build>/draw_list_kept_out)")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args(argv)

	scene = chipcheck.read_scene(str(pathlib.Path(__file__).resolve().parent / "scene.h"))
	build = pathlib.Path(args.build)
	out_dir = pathlib.Path(args.out) if args.out else build / ("draw_list_kept_control_out" if args.control else "draw_list_kept_out")
	out_dir.mkdir(parents=True, exist_ok=True)

	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(str(e), file=sys.stderr)
		return 2

	disc = "draw_list_kept_control" if args.control else "draw_list_kept"
	kept_frame, kept_vram = run_disc(run, build, out_dir, disc)
	one_frame, one_vram = run_disc(run, build, out_dir, "draw_list_kept_one_by_one")

	fails = []
	kept = results_of(scene, kept_vram)
	one = results_of(scene, one_vram)
	capacity = scene["KEPT_TABLES"]

	check(kept["magic"] == scene["RESULT_MAGIC"] and one["magic"] == scene["RESULT_MAGIC"],
		"both programs ran", fails)
	check(kept["count"] == capacity, "the run holds %d tables (got %d)" % (capacity, kept["count"]), fails)
	check(kept["refused"] == 1, "a full run refuses one more", fails)

	# Written three times (frame 0, MOVE_1, MOVE_2), the run is in its second place.
	place = kept["place1"] * 8
	run_bytes = kept_vram[place:place + capacity * TABLE_BYTES]
	check(word(kept_vram, place + capacity * TABLE_BYTES) == CTRL_SKIP_RETURN, "the run ends in a skip return", fails)

	kept_list = list_tables(kept_vram)
	one_list = list_tables(one_vram)
	calls = [t for t in kept_list if word(t, 0) == CTRL_SKIP_CALL]
	check(len(calls) == 2, "one call a window (got %d)" % len(calls), fails)
	check(all(word(t, 2) == kept["place1"] for t in calls), "each call's link is the run's place", fails)

	# The list with each call replaced by the run's tables is the other disc's list.
	expanded = []
	for t in kept_list:
		if word(t, 0) == CTRL_SKIP_CALL:
			expanded += [run_bytes[i:i + TABLE_BYTES] for i in range(0, len(run_bytes), TABLE_BYTES)]
		else:
			expanded.append(t)
	differ = [i for i, (a, b) in enumerate(zip(expanded, one_list)) if a != b]
	if not args.control:
		check(len(expanded) == len(one_list) and not differ,
			"the list with its calls expanded is the one added one by one: %d tables against %d, first different %s"
			% (len(expanded), len(one_list), differ[0] if differ else "none"), fails)

	count, first = differing_dots(kept_frame, one_frame)
	check(count == 0, "the two pictures are the same (%d dots differ, first %s)" % (count, first), fails)

	colours = {bytes(one_frame[2][i:i + 3]) for i in range(0, len(one_frame[2]), 4)}
	check(len(colours) > 64, "the picture shows the plane (%d colours)" % len(colours), fails)

	print("cost, SH-2 cycles (FRT ticks x 32): a frame's list kept %d, one by one %d; writing the run again %d" %
		(kept["ticks_frame"] * 32, one["ticks_frame"] * 32, kept["ticks_write"] * 32))
	print("cost, tables sent to VDP1 VRAM a frame: kept %d, one by one %d" % (len(kept_list), len(one_list)))

	if args.control:
		# Two programs stopped at the start give different pictures too.
		if any("both programs ran" in f for f in fails):
			print("draw_list_kept: CONTROL: a program did not run")
			return 1
		if not any("pictures" in f for f in fails):
			print("draw_list_kept: CONTROL: the picture check did not fail")
			return 1
		print("draw_list_kept: control failed as it must")
		return 0

	if fails:
		print("draw_list_kept: %d FAIL" % len(fails))
		return 1
	print("draw_list_kept: passed")
	return 0


if __name__ == "__main__":
	sys.exit(main())
