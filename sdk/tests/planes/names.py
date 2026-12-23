#!/usr/bin/env python3
"""
Name:         names.py
Description:  Checks the pattern names the scroll planes write (#944): runs the planes_names disc (names.c) and works
              out, from the random maps and planes_rules' pattern name rules alone, the hash of the page after the
              first placement and after each move of the path. Any entry the layer writes wrong, or doesn't write,
              changes a hash. The control is a layer built broken (a flip bit swapped): it must fail.
Version:      0.1.0
Created:      22-12-2026
Modified:     22-12-2026
Author:       Sebastian Toyos

    py sdk/tests/planes/names.py <build of the sdk>/tests/planes/planes_names.cue
        [the emulator's options, framecheck.py's]
"""

import argparse
import pathlib
import shutil
import struct
import sys

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[1]))
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[1] / "layer2d"))
import framecheck
import planes_rules

# names.c's numbers.
MAGIC = 0x4E414D45
SEED = 0x9E3779B9
MAP_W, MAP_H = 41, 29
TILES = 40
RESULTS = 0x20000 + 0x20000 - 0x4000
CASE_HEAD = 2
HASH_PRIME = 16777619
HASH_START = 2166136261
# names.c's FORMATS: (colours, big, two words).
FORMATS = [(c, big, two) for c in (16, 256, 2048, 32768) for big in (False, True) for two in (False, True)]
PATH = [(9, 0), (17, 0), (17, 17), (-8, 14), (-48, -26), (-40, -9), (600, -9), (-1000, -777), (4003, 3001),
	(20992 + 4019, 3001), (20992 + 4011, 14848 + 3009), (-3, -3), (511, 511), (0, 0)]
SCREEN_W, SCREEN_H = 320, 224
# SDK discs leave the BIOS at about frame 855; the 16 formats and their hashes take under 300 frames after it.
FRAMES = 1500


class Random:
	"""names.c's xorshift32."""

	def __init__(self):
		self.state = SEED

	def below(self, n):
		x = self.state
		x = (x ^ (x << 13)) & 0xFFFFFFFF
		x ^= x >> 17
		x = (x ^ (x << 5)) & 0xFFFFFFFF
		self.state = x
		return x % n


def cell(r, colours, two):
	"""names.c's _cell, the same draws in the same order."""
	tile = r.below(TILES)
	if colours == 16:
		palette = r.below(64) if two else 16 + r.below(16)
	elif colours == 256:
		palette = r.below(8)
	elif colours == 2048:
		palette = 0
	else:
		palette = r.below(256)
	flags = r.below(4)
	if two:
		flags |= r.below(4) << 2
	return (flags << 24) | (palette << 16) | tile


def make_map(r, colours, two):
	cells = []
	for i in range(MAP_W * MAP_H):
		if i > 0 and r.below(2) == 0:
			cells.append(cells[-1])
		else:
			cells.append(cell(r, colours, two))
	return cells


def page_hash(p, lay, cells, scroll):
	"""The hash of the page when the window is at the scroll's (scroll_plane.h: a map tile is at page tile
	tile mod the page's side, the window a page's side of tiles with half the spare ones before the screen)."""
	dots = 16 if p["big"] else 8
	side = 32 if p["big"] else 64
	margin_x = (side - (SCREEN_W // dots + 1)) // 2
	margin_y = (side - (SCREEN_H // dots + 1)) // 2
	x0 = scroll[0] // dots - margin_x
	y0 = scroll[1] // dots - margin_y
	page = [0] * (side * side)
	for y in range(y0, y0 + side):
		for x in range(x0, x0 + side):
			page[(y % side) * side + (x % side)] = planes_rules.pattern_name(p, lay,
				cells[(y % MAP_H) * MAP_W + (x % MAP_W)])
	value = HASH_START
	for name in page:
		value = ((value ^ name) * HASH_PRIME) & 0xFFFFFFFF
	return value


def main(argv):
	parser = argparse.ArgumentParser(description="Check the scroll planes' pattern names.")
	parser.add_argument("cue", help="the planes_names disc (.cue)")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args(argv)
	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		sys.stderr.write("names: %s\n" % e)
		return 2
	print("emulator: %s" % run)

	cue = pathlib.Path(args.cue).resolve()
	out = cue.parent / (cue.stem + ".check")
	out.mkdir(exist_ok=True)
	(out / "frame.png").unlink(missing_ok=True)
	shutil.rmtree(out / "dump", ignore_errors=True)
	code, lines, stderr = framecheck.run_emulator(run, cue, FRAMES, out / "frame.png", None, out / "dump")
	if code != 0:
		sys.stderr.write("\n".join(lines) + "\n" + stderr)
		return 2
	vram = (out / "dump" / "vdp2-vram.bin").read_bytes()
	magic, count = struct.unpack_from(">II", vram, RESULTS)
	if magic != MAGIC or count != len(FORMATS):
		print("FAIL names: no results (%08X, %d formats, expected %d)" % (magic, count, len(FORMATS)))
		return 1
	at = RESULTS + 8
	r = Random()
	failed = 0
	steps = 1 + len(PATH)
	for colours, big, two in FORMATS:
		cells = make_map(r, colours, two)
		got_two, first_char = struct.unpack_from(">II", vram, at)
		got = struct.unpack_from(">%dI" % steps, vram, at + 4 * CASE_HEAD)
		at += 4 * (CASE_HEAD + steps)
		bits = planes_rules.COLOURS_BITS[colours]
		p = {"kind": "cells", "colours": colours, "big": big, "tile_count": TILES, "cells": cells}
		tile_bytes = (4 if big else 1) * 64 * bits // 8
		lay = {"first_char": first_char, "tile_bytes": tile_bytes, "two_words": bool(got_two)}
		name = "%d colours, %s tiles, %s" % (colours, "16x16" if big else "8x8", "two words" if two else "one word")
		want_two = not (planes_rules.one_word_allowed(p) and planes_rules.chars_share(p, first_char, tile_bytes))
		if bool(got_two) != want_two or want_two != two:
			print("FAIL %s: the layer chose %d-word names, the rules %d, the format meant %d" %
				(name, 2 if got_two else 1, 2 if want_two else 1, 2 if two else 1))
			failed += 1
			continue
		bad = [i for i, scroll in enumerate([(0, 0)] + PATH) if page_hash(p, lay, cells, scroll) != got[i]]
		if bad:
			print("FAIL %s: the page differs after %d of the %d moves (first: move %d)" % (name, len(bad), steps, bad[0]))
			failed += 1
		else:
			print("ok   %s: %d pages" % (name, steps))
	if failed:
		print("FAIL names: %d of %d formats differ" % (failed, len(FORMATS)))
		return 1
	print("ok   names: %d formats, %d pages each" % (len(FORMATS), steps))
	return 0


if __name__ == "__main__":
	sys.exit(main(sys.argv[1:]))
