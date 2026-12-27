#!/usr/bin/env python3
"""
Name:         split.py
Description:  Checks the split sample (#1097) on the native emulator: works out, line by line, each picture its three parts
              show, and holds every field's against it (--frame-hashes): the water's line at each place from the first to the
              last, with frames of one field and of three, with a status bar under it, and with the split taken off.
Version:      0.1.0
Created:      27-12-2026
Modified:     27-12-2026
Author:       Sebastian Toyos

The pictures are worked out here from the sample's numbers (split.h) and the rules of main.c, not from the emulator: the
dot of a plane at (x, y) is its map's at (x + scroll, y + scroll) (ST-058-R2 5.1), its colour the palette's at the colour
RAM offset of that line, and the colour offset is added to it and kept in 0 to 255 (p. 251).

It needs an emulator that draws a register written during the display from the next line on (cheviman/saturn-chevoz#339).

The control is the disc split_whole, whose water starts at line 0 in every frame: it must not pass.

    py sdk/tests/split.py <build>/samples/split [--emulator native|PATH] [--config INI] [--bios us|eur|jp|PATH]
        [--bios-dir DIR] [--keep FOLDER]
"""

import argparse
import os
import re
import sys
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

import framecheck
import sci_project

SAMPLE = Path(__file__).resolve().parent.parent / "samples" / "split"
# The program starts around frame 855 (#832); its three parts take 438 fields.
FRAMES = 1420
PAGE = 512
TILE = 8
CELLS = 64
# FNV-1a, 32 bits: --frame-hashes's, over the picture's RGBA.
FNV_START, FNV_PRIME = 0x811C9DC5, 0x01000193
WORKERS = min(16, max(1, (os.cpu_count() or 2) // 2))


def numbers():
	"""split.h's #defines."""
	text = (SAMPLE / "split.h").read_text(encoding="utf-8")
	return {name: int(value) for name, value in re.findall(r"#define SPLIT_(\w+) \(?(-?\d+)\)?", text)}


N = numbers()
WIDTH, HEIGHT = N["WIDTH"], N["HEIGHT"]


def rgba(r, g, b, offset=(0, 0, 0)):
	return bytes(min(255, max(0, (c << 3) + o)) for c, o in zip((r, g, b), offset)) + b"\xff"


# main.c's palettes. The back's under the water has the colour offset on.
GROUND = [rgba(31 - i, 12 + i, 4) for i in range(16)]
BACK = [rgba(10 + i, 16 + (i >> 1), 31 - i) for i in range(16)]
GROUND_WATER = [rgba(6, 10 + (i >> 1), 16 + (i >> 1)) for i in range(16)]
BACK_WATER = [rgba(8 + (i >> 1), 12 + (i >> 1), 24 - i, (N["WATER_R"], N["WATER_G"], N["WATER_B"])) for i in range(16)]
BLACK = rgba(0, 0, 0)


def ground_dot(x, y):
	column, row, x, y = x // TILE, y // TILE, x % TILE, y % TILE
	if row >= N["BAR_ROW"]:
		return 9 + (y >> 1)
	if row % 7 == 5 or (column % 9 < 2 and row % 7 > 2):
		return 1 + ((x ^ y) & 7)
	return 0


def back_dot(x, y):
	column, row, x, y = x // TILE, y // TILE, x % TILE, y % TILE
	return 9 + ((x ^ y) >> 1) if ((column >> 2) + (row >> 1)) & 1 else 1 + ((x + y) & 7)


GROUND_ROWS = [[ground_dot(x, y) for x in range(PAGE)] for y in range(PAGE)]
BACK_ROWS = [[back_dot(x, y) for x in range(PAGE)] for y in range(PAGE)]


def picture(frame, line, bar):
	"""The picture of a frame: line is the water's, HEIGHT for none."""
	out = []
	for y in range(HEIGHT):
		if bar and y >= N["BAR_LINE"]:
			row = GROUND_ROWS[(y + N["BAR_ROW"] * TILE - N["BAR_LINE"]) % PAGE]
			out += [GROUND[row[x]] if row[x] else BLACK for x in range(WIDTH)]
			continue
		water = y >= line
		ground, back = (GROUND_WATER, BACK_WATER) if water else (GROUND, BACK)
		front, behind = GROUND_ROWS[y], BACK_ROWS[y]
		shift = (frame >> 1) + (N["WATER_SHIFT"] if water else 0)
		for x in range(WIDTH):
			dot = front[(x + frame) % PAGE]
			out.append(ground[dot] if dot else back[behind[(x + shift) % PAGE]])
	return b"".join(out)


def fnv(data):
	value = FNV_START
	for byte in data:
		value = ((value ^ byte) * FNV_PRIME) & 0xFFFFFFFF
	return f"{value:08x}"


def timeline():
	"""main.c's frames in order: (frame, the water's line, the bar, the fields it is made in)."""
	out = []

	def part(step, bar, fields):
		last = HEIGHT - 1
		lines = list(range(0, last, step)) + [last - moved for moved in range(0, last, step)]
		for line in lines:
			out.append((len(out), line if line < (N["BAR_LINE"] if bar else HEIGHT) else HEIGHT, bar, fields))
		for _ in range(N["NONE_FRAMES"]):
			out.append((len(out), HEIGHT, False, 1))

	part(N["FAST_STEP"], False, 1)
	part(N["LONG_STEP"], False, N["LONG_FIELDS"])
	part(N["FAST_STEP"], True, 1)
	return out


def named(entry):
	frame, line, bar, fields = entry
	where = "no water" if line == HEIGHT else f"the water at line {line}"
	return f"frame {frame} ({where}{', the bar' if bar else ''}, made in {fields} field{'s' if fields > 1 else ''})"


def fields_expected(frames):
	"""The timeline's entry of each field: a frame stays until the next one is ready."""
	out = []
	for at, entry in enumerate(frames):
		stays = frames[at + 1][3] if at + 1 < len(frames) else 1
		out += [entry] * stays
	return out


def shown(run, cue, base):
	"""The hash of every frame the emulator composes."""
	path = base / f"{cue.stem}.hashes"
	path.unlink(missing_ok=True)
	code, lines, err = framecheck.run_emulator(run, cue, FRAMES, base / f"{cue.stem}.png",
		extra_args=["--frame-hashes", path])
	if code:
		raise sci_project.ProjectError(f"FAIL {cue.stem}: exit {code}\n" + "\n".join(lines) + err[-2000:])
	return [line.split()[1:] for line in path.read_text().splitlines()]


def compare(hashes, expected, first):
	"""(the fields that match from the first picture on, what differs)."""
	size = f"{WIDTH}x{HEIGHT}"
	at = next((n for n, (value, _) in enumerate(hashes) if value == first), None)
	if at is None:
		return 0, "the first picture never comes"
	if len(hashes) - at < len(expected):
		return 0, f"only {len(hashes) - at} fields after the first picture, {len(expected)} wanted"
	for n, (entry, want) in enumerate(expected):
		if hashes[at + n] != [want, size]:
			return n, f"emulator frame {at + n}: not {named(entry)}"
	return len(expected), ""


def main():
	parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
	parser.add_argument("folder", type=Path, help="the build's samples/split, with split.cue and split_whole.cue")
	framecheck.add_emulator_args(parser)
	parser.add_argument("--keep", help="keep the runs' files in this folder")
	args = parser.parse_args()
	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(f"split.py: {e}")
		return 2
	if run.kind != "native":
		print("split.py: --frame-hashes is the native emulator's")
		return 2
	print(f"emulator: {run}")

	base = sci_project.folder(args.keep, "split-")
	failures = 0
	try:
		frames = timeline()
		with ThreadPoolExecutor(WORKERS) as pool:
			runs = [pool.submit(shown, run, args.folder / f"{disc}.cue", base) for disc in ("split", "split_whole")]
			wants = dict(zip(frames, pool.map(lambda entry: fnv(picture(*entry[:3])), frames)))
			split, whole = (r.result() for r in runs)
		expected = [(entry, wants[entry]) for entry in fields_expected(frames)]
		first = expected[0][1]

		count, why = compare(split, expected, first)
		failures += count != len(expected)
		print(f"{'ok  ' if count == len(expected) else 'FAIL'} split: {count} of {len(expected)} fields are the expected "
			f"picture{': ' + why if why else ''}")
		if count == len(expected):
			lines = {line for _, line, _, _ in frames}
			print(f"     the water at {len(lines) - 1} lines, {min(lines)} and {HEIGHT - 1} among them: {HEIGHT - 1 in lines}")
		# The control starts as the sample does, with the water at line 0, and stays there
		count, why = compare(whole, expected, first)
		failures += count == len(expected)
		print(f"{'FAIL' if count == len(expected) else 'ok  '} control, the water always at line 0: {count} fields, {why}")
	except sci_project.ProjectError as e:
		print(e)
		failures += 1
	finally:
		sci_project.remove(args.keep, base)
	if failures:
		print("(an emulator from before cheviman/saturn-chevoz#339 shows no split: each picture whole, and this fails)")
	return 1 if failures else 0


if __name__ == "__main__":
	sys.exit(main())
