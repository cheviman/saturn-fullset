#!/usr/bin/env python3
"""
Name:         draw_list_heap.py
Description:  Checks the draw_list heap test (#356): the preamble's command tables must have every word set
              whatever the memory under them held. It runs draw_list_heap and draw_list_heap_filled (layer
              discs) and draw_list_heap_own (own disc), reads the command tables from VDP1 VRAM, and checks
              them against the expected preamble. It also compares the layer discs' tables and frames, and
              checks the polygon's colour in the frame. The control disc sets a jump bit in one table by
              hand, so it must fail on that table's CTRL only.
Version:      0.1.1
Created:      01-12-2026
Modified:     16-12-2026 (0.1.1: frames counted from power on with the console drive's boot, #832),
              01-12-2026
Author:       Sebastian Toyos

Why it is built this way: draw_list_init takes its command tables from malloc and draw_list_begin writes the
preamble into the first three with vdp1_env_preamble_populate, which set only each table's command and
vertices before #356: the rest was what the heap block held. draw_list_heap_filled fills a block of the size
malloc gives draw_list_init first (SCENE_FILL puts a jump call and a link in each word), and its tables and
frame must be draw_list_heap's. On 63de62c5 the fill didn't reach the tables, but both layer discs' table 0
held the heap's own words (CTRL 0609H, #356's symptom), so both fail there without the fix; the own disc fills
its own array before calling vdp1_env_preamble_populate, where the fill does reach the tables. The
expected words are the VDP1 manual's (ST-013-R3, pp. 70-78): the command in CTRL, the coordinates in their
vertices and 0 everywhere else. The script reads the tables from VDP1 VRAM (16 big-endian words each, at
index * 0x20). The control sets the jump mode skip next in table SCENE_CONTROL_TABLE of its own array, so it
must fail on that table's CTRL only. The control for the fix itself is the run on the code before it.

    py sdk/tests/draw_list_heap/draw_list_heap.py <build>/tests/draw_list_heap [--control] [--expect-fail TEXT] [--emulator ...]
"""

import argparse
import pathlib
import sys

# framecheck and chipcheck live in sdk/tests, the parent of this script's folder.
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent.parent))

import chipcheck
import framecheck

# Janus discs reach main() near frame 855 with the US BIOS; 1380 leaves room for the flush.
FRAMES = 1380

# VDP1 command table field names, by word index.
WORD_NAMES = ("CTRL", "LINK", "PMOD", "COLR", "SRCA", "SIZE",
	"XA", "YA", "XB", "YB", "XC", "YC", "XD", "YD", "GRDA", "RESERVED")


def expected_tables(scene, own):
	"""The expected VDP1 command tables (lists of 16 ints) for the disc's preamble."""
	width = scene["WIDTH"]
	height = scene["HEIGHT"]
	tables = []

	# Table 0: system clipping
	t0 = [0] * 16
	t0[0] = 0x0009  # CTRL
	t0[10] = width - 1  # XC
	t0[11] = height - 1  # YC
	tables.append(t0)

	# Table 1: user clipping
	t1 = [0] * 16
	t1[0] = 0x0008  # CTRL
	t1[6] = 0  # XA
	t1[7] = 0  # YA
	t1[10] = width - 1  # XC
	t1[11] = height - 1  # YC
	tables.append(t1)

	# Table 2: local coordinates
	t2 = [0] * 16
	t2[0] = 0x000A  # CTRL
	tables.append(t2)

	# Table 3: end (only for own discs)
	if own:
		t3 = [0] * 16
		t3[0] = 0x8000  # CTRL
		tables.append(t3)

	return tables


def check_tables(name, vram, expected):
	"""Check each expected table's words against vram; print ok or FAIL lines. Returns FAIL lines."""
	fail_lines = []
	for i, exp_table in enumerate(expected):
		table_ok = True
		for w, exp_word in enumerate(exp_table):
			off = i * 0x20 + 2 * w
			got = int.from_bytes(vram[off:off + 2], "big")
			if got != exp_word:
				line = "FAIL %s: table %d %s: got 0x%04X, expected 0x%04X" % (
					name, i, WORD_NAMES[w], got, exp_word)
				print(line)
				fail_lines.append(line)
				table_ok = False
		if table_ok:
			print("ok   %s: table %d" % (name, i))
	return fail_lines


def main(argv=None):
	parser = argparse.ArgumentParser(description="The draw_list heap test (#356).")
	parser.add_argument("build", nargs="?", default=None, help="the folder with the discs")
	parser.add_argument("--scene-h", default=None, help="scene.h path (default: beside the script)")
	parser.add_argument("--control", action="store_true", help="run the control disc")
	parser.add_argument("--expect-fail", action="append", default=[], metavar="TEXT",
		help="the run must fail and each TEXT must be in some FAIL line")
	parser.add_argument("--out", default=None, help="output directory (default: <build>/draw_list_heap_out)")
	parser.add_argument("--list", action="store_true", help="list the expected tables and exit")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args(argv)

	here = pathlib.Path(__file__).resolve().parent
	scene_path = pathlib.Path(args.scene_h) if args.scene_h else here / "scene.h"
	scene = chipcheck.read_scene(str(scene_path))

	if args.list:
		tables = expected_tables(scene, True)
		for i, table in enumerate(tables):
			words = " ".join("%04X" % w for w in table)
			print("table %d: %s" % (i, words))
		return 0

	if args.build is None:
		parser.error("build is required unless --list")

	build = pathlib.Path(args.build)
	out_dir = pathlib.Path(args.out) if args.out else build / "draw_list_heap_out"
	out_dir.mkdir(parents=True, exist_ok=True)

	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(str(e), file=sys.stderr)
		return 2

	fail_lines = []

	if args.control:
		# Control run: draw_list_heap_control.cue only
		cue = build / "draw_list_heap_control.cue"
		png = out_dir / "draw_list_heap_control.png"
		dump = out_dir / "dump_draw_list_heap_control"

		code, stdout_lines, stderr = framecheck.run_emulator(run, str(cue), FRAMES, str(png), dump_dir=str(dump))
		if code != 0:
			print(stderr, file=sys.stderr)
			return 2

		vram_path = dump / "vdp1-vram.bin"
		if not vram_path.exists():
			print("draw_list_heap: FAIL: %s not found" % vram_path)
			return 1
		vram = vram_path.read_bytes()

		expected = expected_tables(scene, True)
		fail_lines = check_tables("draw_list_heap_control", vram, expected)

		if args.expect_fail:
			if not fail_lines:
				print("draw_list_heap: CONTROL: no failures, expected failures")
				return 1
			missing = [t for t in args.expect_fail if not any(t in line for line in fail_lines)]
			if missing:
				print("draw_list_heap: CONTROL: no FAIL line names %s" % ", ".join(missing))
				return 1
			print("draw_list_heap: failed as expected")
			return 0

		if fail_lines:
			print("draw_list_heap: %d FAIL lines" % len(fail_lines))
			return 1
		print("draw_list_heap: passed")
		return 0

	# Default run: three discs
	discs = [
		("draw_list_heap", False),
		("draw_list_heap_filled", False),
		("draw_list_heap_own", True),
	]

	vrams = {}
	pngs = {}

	for disc_name, own in discs:
		cue = build / (disc_name + ".cue")
		png = out_dir / (disc_name + ".png")
		dump = out_dir / ("dump_" + disc_name)

		code, stdout_lines, stderr = framecheck.run_emulator(run, str(cue), FRAMES, str(png), dump_dir=str(dump))
		if code != 0:
			print(stderr, file=sys.stderr)
			return 2

		vram_path = dump / "vdp1-vram.bin"
		if not vram_path.exists():
			print("draw_list_heap: FAIL: %s not found" % vram_path)
			return 1
		vram = vram_path.read_bytes()
		vrams[disc_name] = vram
		pngs[disc_name] = png

		expected = expected_tables(scene, own)
		fail_lines.extend(check_tables(disc_name, vram, expected))

	# Compare draw_list_heap and draw_list_heap_filled tables (first 5 tables)
	vram_a = vrams["draw_list_heap"]
	vram_b = vrams["draw_list_heap_filled"]
	for i in range(5):
		for w in range(16):
			off = i * 0x20 + 2 * w
			word_a = int.from_bytes(vram_a[off:off + 2], "big")
			word_b = int.from_bytes(vram_b[off:off + 2], "big")
			if word_a != word_b:
				line = "FAIL draw_list_heap_filled: table %d %s differs from draw_list_heap's: got 0x%04X, expected 0x%04X" % (
					i, WORD_NAMES[w], word_b, word_a)
				print(line)
				fail_lines.append(line)

	# Compare frames
	try:
		w_a, h_a, rgba_a = framecheck.read_rgba(str(pngs["draw_list_heap"]))
		w_b, h_b, rgba_b = framecheck.read_rgba(str(pngs["draw_list_heap_filled"]))
	except Exception as e:
		print("draw_list_heap: FAIL: could not read frames: %s" % e)
		return 1

	if (w_a, h_a) != (w_b, h_b):
		line = "FAIL draw_list_heap_filled: the frame differs from draw_list_heap's size %dx%d, expected %dx%d" % (
			w_b, h_b, w_a, h_a)
		print(line)
		fail_lines.append(line)
	else:
		for y in range(h_a):
			for x in range(w_a):
				idx = (y * w_a + x) * 4
				if rgba_a[idx:idx + 4] != rgba_b[idx:idx + 4]:
					line = "FAIL draw_list_heap_filled: the frame differs from draw_list_heap's at (%d, %d)" % (x, y)
					print(line)
					fail_lines.append(line)
					break
			else:
				continue
			break

	# Check polygon colour in draw_list_heap's frame
	poly_color = scene["POLY_COLOR"]
	r5 = poly_color & 31
	g5 = (poly_color >> 5) & 31
	b5 = (poly_color >> 10) & 31
	expected_rgb = (r5 << 3, g5 << 3, b5 << 3)

	cx = (scene["POLY_LEFT"] + scene["POLY_RIGHT"]) // 2
	cy = (scene["POLY_TOP"] + scene["POLY_BOTTOM"]) // 2

	if 0 <= cx < w_a and 0 <= cy < h_a:
		idx = (cy * w_a + cx) * 4
		got_r, got_g, got_b = rgba_a[idx], rgba_a[idx + 1], rgba_a[idx + 2]
		if (got_r, got_g, got_b) != expected_rgb:
			line = "FAIL draw_list_heap: the polygon's centre is (%d, %d, %d), expected (%d, %d, %d)" % (
				got_r, got_g, got_b, expected_rgb[0], expected_rgb[1], expected_rgb[2])
			print(line)
			fail_lines.append(line)

	# Corner (2, 2) must not have the polygon's colour
	if 0 <= 2 < w_a and 0 <= 2 < h_a:
		idx = (2 * w_a + 2) * 4
		got_r, got_g, got_b = rgba_a[idx], rgba_a[idx + 1], rgba_a[idx + 2]
		if (got_r, got_g, got_b) == expected_rgb:
			line = "FAIL draw_list_heap: the corner (2, 2) has the polygon's colour"
			print(line)
			fail_lines.append(line)

	if args.expect_fail:
		if not fail_lines:
			print("draw_list_heap: CONTROL: no failures, expected failures")
			return 1
		missing = [t for t in args.expect_fail if not any(t in line for line in fail_lines)]
		if missing:
			print("draw_list_heap: CONTROL: no FAIL line names %s" % ", ".join(missing))
			return 1
		print("draw_list_heap: failed as expected")
		return 0

	if fail_lines:
		print("draw_list_heap: %d FAIL lines" % len(fail_lines))
		return 1
	print("draw_list_heap: passed")
	return 0


if __name__ == "__main__":
	sys.exit(main())
