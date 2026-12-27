#!/usr/bin/env python3
"""
Name:         vdp2_split.py
Description:  Checks the split screens' corners (vdp2/split.h, #1097) on the native emulator, by the hash of every field's
              picture: sdk/tests/vdp2_split's three discs show bands of one colour, whose lines and colours are worked out
              here from what each frame asks for.
Version:      0.1.0
Created:      27-12-2026
Modified:     27-12-2026
Author:       Sebastian Toyos

split_cases: four splits in a frame, three on lines that follow one another; a split that changes 1 to 31 registers, where
the last one written still has to land on its line; interrupts held over the split's line and the V blank, a field that has
no split and leaves the next one whole; a split in double-density interlace. split_game2d and split_game2d_field: every
frame of libgame2d with its own colour and its own line, or none, in FRAME_SYNC_LIST and in FRAME_SYNC_FIELD.

The control is in the comparison: each picture is also looked for with its split a line lower, and must not be that one.

It needs an emulator that draws a register written during the display from the next line on (cheviman/saturn-chevoz#339).

    py sdk/tests/vdp2_split.py <build>/tests/vdp2_split [--emulator native|PATH] [--config INI] [--bios us|eur|jp|PATH]
        [--bios-dir DIR] [--keep FOLDER]
"""

import argparse
import itertools
import sys
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

import framecheck
import sci_project
from split import fnv

# The programs start around frame 855 (#832).
FRAMES = 1100
WIDTH, HEIGHT = 320, 224
# The emulator composes double density whole until this.
DOUBLE_ISSUE = "cheviman/saturn-chevoz#360"
# cases.c's
FIELDS = 4
LINE = 100
REGISTERS = 31
# game.c's
COLOURS, LINE_STEP, NONE_EVERY, UNDER = 31, 7, 5, 200


def bands(*starts, height=HEIGHT):
	"""The picture's hash and size: (first line, colour) in order."""
	ends = [line for line, _ in starts[1:]] + [height]
	data = b"".join(bytes(colour + (255,)) * (WIDTH * (end - line)) for (line, colour), end in zip(starts, ends))
	return fnv(data), f"{WIDTH}x{height}"


def cases():
	"""split_cases's pictures in order: (name, the picture, the same a line lower, the fields it stays, None for the
	last)."""
	out = []

	def four(low):
		return bands((0, (16, 0, 0)), (50 + low, (32, 0, 64)), (51 + low, (151, 0, 64)), (52 + low, (152, 0, 64)),
			*([(223, (48, 0, 64))] if not low else []))

	def one(top, under, line=LINE, height=HEIGHT):
		return tuple(bands((0, top), (line + low, under), height=height) for low in (0, 1))

	out.append(("four splits, three on lines that follow", four(0), four(1), FIELDS))
	for count in range(1, REGISTERS + 1):
		out.append((f"{count} registers", *one((count * 4, 128, 0), (count * 4, 128, 255)), FIELDS))
	return out


def rows_read(path):
	return [tuple(line.split()[1:]) for line in path.read_text().splitlines()]


def shown(run, folder, disc, base):
	path = base / f"{disc}.hashes"
	path.unlink(missing_ok=True)
	code, lines, err = framecheck.run_emulator(run, folder / f"{disc}.cue", FRAMES, base / f"{disc}.png",
		extra_args=["--frame-hashes", path])
	if code:
		raise sci_project.ProjectError(f"FAIL {disc}: exit {code}\n" + "\n".join(lines) + err[-2000:])
	return rows_read(path)


def cases_check(rows, say):
	runs = [(value, len(list(group))) for value, group in itertools.groupby(rows)]
	wants = cases()
	at = next((n for n, (value, _) in enumerate(runs) if value == wants[0][1]), None)
	if at is None:
		say(False, "the first picture of split_cases never comes")
		return
	in_time = 0
	for n, (name, want, lower, fields) in enumerate(wants):
		got, stays = runs[at + n]
		where = " (a line lower)" if got == lower else ""
		if name.endswith("registers"):
			in_time = int(name.split()[0]) if got == want and in_time == int(name.split()[0]) - 1 else in_time
			if got in (want, lower) and stays == fields:
				continue
		say(got == want and stays == fields, f"{name}: {stays} fields{where}")
	say(in_time == REGISTERS, f"up to {in_time} registers of {REGISTERS} are written before the split's line")

	# Held: the picture, one field with no split, the picture again
	tail = runs[at + len(wants):]
	split, lower = (bands((0, (200, 0, 0)), (LINE + low, (200, 0, 255))) for low in (0, 1))
	whole = bands((0, (200, 0, 0)))
	say([value for value, _ in tail[:3]] == [split, whole, split] and tail[1][1] == 1,
		"interrupts held over the line and the V blank: that field has no split, and the next ones are whole")

	# In double density the emulator's picture has both fields' lines
	double = bands((0, (0, 200, 0)), (LINE, (0, 200, 255)), height=HEIGHT * 2)
	after = [value for value, _ in tail[3:]]
	if after[:1] == [bands((0, (0, 200, 255)), height=HEIGHT * 2)]:
		# The picture whole with the registers of the field's end: the emulator's, not the split's
		print(f"--   double-density interlace: not drawn by this emulator ({DOUBLE_ISSUE})")
	else:
		say(double in after, "double-density interlace: the split of line 101 is at 100 of 448")


def game_check(rows, disc, say):
	def frame(n):
		colour = 1 + n % COLOURS
		top = (colour * 8, (31 - colour) * 8, 0)
		if n % NONE_EVERY == 0:
			return bands((0, top))
		return bands((0, top), (colour * LINE_STEP, top[:2] + (UNDER,)))

	count = 155
	wants = [frame(n) for n in range(count)]
	runs = [value for value, _ in itertools.groupby(rows)]
	at = next((n for n in range(len(runs)) if runs[n:n + 3] == wants[1:4]), None)
	if at is None:
		say(False, f"{disc}: its first frames never come")
		return
	got = runs[at:]
	same = next((n for n, (a, b) in enumerate(zip(got, wants[1:])) if a != b), min(len(got), count - 1))
	say(same == min(len(got), count - 1) and same > 60, f"{disc}: {same} frames in a row, each with its own line and colour")


def main():
	parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
	parser.add_argument("folder", type=Path, help="the build's tests/vdp2_split")
	framecheck.add_emulator_args(parser)
	parser.add_argument("--keep", help="keep the runs' files in this folder")
	args = parser.parse_args()
	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(f"vdp2_split.py: {e}")
		return 2
	if run.kind != "native":
		print("vdp2_split.py: --frame-hashes is the native emulator's")
		return 2
	print(f"emulator: {run}")

	failures = []

	def say(good, text):
		print(("ok   " if good else "FAIL ") + text)
		if not good:
			failures.append(text)

	base = sci_project.folder(args.keep, "vdp2-split-")
	try:
		discs = ("split_cases", "split_game2d", "split_game2d_field")
		with ThreadPoolExecutor(2) as pool:
			rows = list(pool.map(lambda disc: shown(run, args.folder, disc, base), discs))
		cases_check(rows[0], say)
		for disc, got in zip(discs[1:], rows[1:]):
			game_check(got, disc, say)
	except sci_project.ProjectError as e:
		print(e)
		failures.append(str(e))
	finally:
		sci_project.remove(args.keep, base)
	if failures:
		print("(an emulator from before cheviman/saturn-chevoz#339 shows no split: each picture whole, and this fails)")
	return 1 if failures else 0


if __name__ == "__main__":
	sys.exit(main())
