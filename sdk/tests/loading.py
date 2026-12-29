#!/usr/bin/env python3
"""
Name:         loading.py
Description:  Checks that a loading screen moves by itself through a blocking load (#914): every emulated frame of each
              fs_load() of the loading discs shows another picture, and the picture is the one before once it stops.
Version:      0.2.0
Created:      24-12-2026
Modified:     29-12-2026 (0.2.0: the fade's discs, #1187)
Author:       Sebastian Toyos

The discs (sdk/tests/loading) make a pass for each kind of piece: the picture still, loading_start, a blocking
fs_load() of 600 KB, loading_stop, the picture still. They print a line at each of those moments (STILL, LOAD, LOADED,
BACK), and --sci-out says the frame of each. With --frame-hashes, the hash of every frame's picture:

1. still before the pass: one picture;
2. from LOAD to LOADED: no frame has the picture of the one before it, so none of the load's fields is frozen;
3. after BACK's fields: the picture of 1, so the screen is given back;
4. the disc's own count: the V-blank-ins of the load are the ones the pieces moved in, colour RAM and the names are as
   they were, and the file was whole.

--control runs the discs without loading_start (loading_still, loading_game2d_still): every pass must fail 2 on every
frame, and nothing else.

The fade's disc (loading_fade, #1187) is checked picture by picture. It first shows each offset its fades go through,
set by the program (REF lines), and every frame of a pass, from its SET line to its BACK line, must be one of those
pictures, in the fade's order: one frame each step, the ends standing. So no frame is at a wrong offset before the
pieces start or after they stop and the program commits its shadow. The first pass fades out of white in one blocking
read and to black in the next; the second is sent back to white on its way. Its control (loading_fade_still) has no
piece: the screen stays white, and each pass must fail by that alone.

    py sdk/tests/loading.py <build of the sdk> [--control] [--jobs N] [--keep FOLDER] [the emulator's options]

The console's disc, loading_console, isn't run here: its sheet is in sdk/README.md.
"""

import argparse
import re
import shutil
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

import framecheck
import sci_project
from sci_out import parse_sci_out

DISCS = {"loading": 7, "loading_game2d": 3, "loading_game2d_field": 3}
CONTROLS = {"loading_still": 7, "loading_game2d_still": 3}
# The passes from the boot (frame 855) on, each about 150 fields and its lines: the run stops on the last line, FRAMES
# only the cap (#621).
FRAMES = 4200
LAST_LINE = "DONE"
# A frame's picture is the one the VDP2 showed in it, and a line's frame the one its last letter went out in: the frame
# a line falls in and its neighbour are left out of what is compared.
EDGE = 2
# The least fields a pass's load has to take, a second: less is no load to look at.
LOAD_FIELDS_MIN = 60
FILE_BYTES = 614400

# The fade's disc (fade_test.h): the offset between two steps and the fields of a whole fade's half.
FADE_DISC, FADE_CONTROL = "loading_fade", "loading_fade_still"
FT_STEP, FT_FIELDS, FT_TURN_STEPS = 17, 15, 7
WHITE = FT_STEP * FT_FIELDS
# Each pass's offsets in order; the ones in HELD stand for a few frames at least, the others for one.
FADES = {
	0: list(range(WHITE, -WHITE - 1, -FT_STEP)),
	1: list(range(WHITE, WHITE - FT_STEP * FT_TURN_STEPS - 1, -FT_STEP))
		+ list(range(WHITE - FT_STEP * (FT_TURN_STEPS - 1), WHITE + 1, FT_STEP)),
}
FADE_NAMES = {0: "out of white and to black in two reads", 1: "sent back to white on its way"}
HELD = {WHITE, 0, -WHITE}


def lines_get(path):
	"""The master's lines as (first frame, last frame, text)."""
	lines, text, first = [], bytearray(), None
	for frame, cpu, _cycle, byte in parse_sci_out(path):
		if cpu != "master":
			continue
		if first is None:
			first = frame
		if byte == 10:
			lines.append((first, frame, text.decode("latin-1").strip()))
			text, first = bytearray(), None
		else:
			text.append(byte)
	return lines


def pass_check(lines, hashes, number):
	"""A pass's (failures, frames of the load, the ones frozen)."""
	at = {}
	for first, last, text in lines:
		match = re.match(rf"(STILL|LOAD|LOADED|BACK) {number}\b", text)
		if match:
			at[match.group(1)] = (first, last, text)
	if len(at) != 4:
		return [f"its lines are {sorted(at)}"], 0, 0
	failures = []
	still = {hashes.get(f) for f in range(at["STILL"][1] + 1, at["STILL"][1] + EDGE + 1)}
	if len(still) != 1 or None in still:
		failures.append("the picture isn't still before it")
	load = range(at["LOAD"][1] + EDGE, at["LOADED"][0] - EDGE + 1)
	if len(load) < LOAD_FIELDS_MIN:
		failures.append(f"the load took {len(load)} frames")
	frozen = sum(hashes.get(f) is None or hashes.get(f) == hashes.get(f - 1) for f in load)
	if frozen:
		failures.append(f"{frozen} of the load's {len(load)} frames are the picture before")
	back = hashes.get(at["BACK"][0] - 1)
	if back not in still:
		failures.append("the picture isn't given back")
	count = re.match(r"BACK \d+ fields (\d+) moved (\d+) memory (\d) size (\d+) (\w+)", at["BACK"][2])
	if not count:
		return failures + [f"its line: {at['BACK'][2]}"], len(load), frozen
	fields, moved, memory, size, status = count.groups()
	if moved != fields:
		failures.append(f"it moved in {moved} of the load's {fields} V-blank-ins")
	if memory != "1":
		failures.append("colour RAM or the names aren't given back")
	if (int(size), status) != (FILE_BYTES, "FS_LOAD_OK"):
		failures.append(f"the load: {status}, {size} bytes")
	return failures, len(load), frozen


def fade_references(lines, hashes):
	"""({picture's hash: offset} from the REF lines, what is wrong with them)."""
	references, failures = {}, []
	for _first, last, text in lines:
		match = re.match(r"REF (-?\d+)", text)
		if match:
			picture = hashes.get(last + 1)
			if picture is None or picture != hashes.get(last + 2):
				failures.append(f"the picture of offset {match.group(1)} isn't still")
			references[picture] = int(match.group(1))
	if len(references) != len(range(-WHITE, WHITE + 1, FT_STEP)):
		failures.append(f"{len(references)} different reference pictures")
	return references, failures


def fade_check(lines, hashes, references, number):
	"""A fade pass's (failures, its frames as [offset, how many])."""
	at = {}
	for first, last, text in lines:
		match = re.match(rf"(SET|BACK) {number}\b", text)
		if match:
			at[match.group(1)] = (first, last, text)
	if len(at) != 2:
		return [f"its lines are {sorted(at)}"], []
	runs = []
	for frame in range(at["SET"][1] + 1, at["BACK"][0]):
		offset = references.get(hashes.get(frame), "?")
		if runs and runs[-1][0] == offset:
			runs[-1][1] += 1
		else:
			runs.append([offset, 1])
	failures = []
	if [offset for offset, _count in runs] != FADES[number]:
		failures.append("its offsets are " + " ".join(f"{offset}x{count}" for offset, count in runs))
	else:
		# The turn's end is its start's value; 136, where it turns, is one frame as any step.
		wrong = [f"{offset}x{count}" for offset, count in runs if (count < 2 if offset in HELD else count != 1)]
		if wrong:
			failures.append("steps of the wrong length: " + " ".join(wrong))
	if number == 0:
		count = re.match(r"BACK 0 fields (\d+) (\d+) done (\d) (\d) load (\d)", at["BACK"][2])
		if not count:
			return failures + [f"its line: {at['BACK'][2]}"], runs
		first_read, second_read, done_first, done_second, good = map(int, count.groups())
		if min(first_read, second_read) < LOAD_FIELDS_MIN:
			failures.append(f"the reads took {first_read} and {second_read} fields")
		if not good:
			failures.append("a file didn't come whole")
		if not (done_first and done_second):
			failures.append(f"the fades at the end of their reads: {done_first} {done_second}")
	return failures, runs


def fade_report(name, lines, hashes, control):
	"""Prints a fade disc's passes and returns how many failed."""
	references, broken = fade_references(lines, hashes)
	if broken:
		print(f"FAIL {name}: " + "; ".join(broken))
		return 1
	failed = 0
	for number in FADES:
		failures, runs = fade_check(lines, hashes, references, number)
		what = f"{name}: {FADE_NAMES[number]}"
		if control:
			# White in every frame, and nothing else wrong but the offsets and the fades that weren't asked for.
			rest = [f for f in failures if not f.startswith("its offsets") and not f.startswith("the fades at")]
			ok = [offset for offset, _count in runs] == [WHITE] and bool(failures) and not rest
			failed += not ok
			print(f"{'ok  ' if ok else 'FAIL'} {what}: " + "; ".join(failures or ["it faded"]))
		elif failures:
			failed += 1
			print(f"FAIL {what}: " + "; ".join(failures))
		else:
			print(f"ok   {what}: {len(FADES[number])} pictures, a frame a step")
	return failed


def disc_run(run, cue, folder):
	"""A disc's (lines, {frame: hash}), or the text of its failure."""
	sci, hashes = folder / f"{cue.stem}.sci", folder / f"{cue.stem}.hashes"
	code, _lines, stderr = framecheck.run_emulator(run, cue, FRAMES, folder / f"{cue.stem}.png",
		extra_args=["--sci-out", sci, "--frame-hashes", hashes, *sci_project.until_args(run, LAST_LINE)])
	if code != 0 or not sci.is_file() or not hashes.is_file():
		return f"exit {code}: {stderr[-800:]}"
	pictures = {}
	for line in hashes.read_text().splitlines():
		words = line.split()
		if len(words) >= 2:
			pictures[int(words[0])] = words[1]
	return lines_get(sci), pictures


def main():
	parser = argparse.ArgumentParser(description="Check that a loading screen moves in every field of a load (#914).")
	parser.add_argument("build", help="the build folder of the sdk")
	parser.add_argument("--control", action="store_true", help="the discs without loading_start: each pass must fail")
	parser.add_argument("--jobs", type=int, default=3, help="the number of discs to run in parallel")
	parser.add_argument("--keep", metavar="FOLDER", help="leave the runs' files in this folder")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()
	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(f"loading.py: {e}")
		return 2
	if run.kind != "native":
		print("loading.py: --frame-hashes and --sci-out are the native emulator's")
		return 2
	print(f"emulator: {run}")

	discs = dict(CONTROLS if args.control else DISCS)
	discs[FADE_CONTROL if args.control else FADE_DISC] = len(FADES)
	folder = Path(args.keep).resolve() if args.keep else Path(tempfile.mkdtemp(prefix="janus-loading-"))
	folder.mkdir(parents=True, exist_ok=True)
	cues = [Path(args.build).resolve() / "tests" / "loading" / f"{name}.cue" for name in discs]
	for cue in cues:
		if not cue.is_file():
			print(f"not found: {cue}")
			return 2
	failed = 0
	try:
		with ThreadPoolExecutor(max_workers=args.jobs) as pool:
			results = list(pool.map(lambda cue: disc_run(run, cue, folder), cues))
		for (name, passes), result in zip(discs.items(), results):
			if isinstance(result, str):
				failed += 1
				print(f"FAIL {name}: {result}")
				continue
			lines, hashes = result
			if name in (FADE_DISC, FADE_CONTROL):
				failed += fade_report(name, lines, hashes, args.control)
				continue
			names = {int(m.group(1)): m.group(2) for _f, _l, text in lines
				for m in [re.match(r"PASS (\d+) (.+)", text)] if m}
			for number in range(passes):
				failures, frames, frozen = pass_check(lines, hashes, number)
				what = f"{name}: {names.get(number, number)}"
				if args.control:
					# Frozen in all its frames, and right in everything else (moved is 0 without the pieces).
					rest = [f for f in failures if "the picture before" not in f and "V-blank-ins" not in f]
					ok = frames >= LOAD_FIELDS_MIN and frozen == frames and not rest
					failed += not ok
					print(f"{'ok  ' if ok else 'FAIL'} {what}: frozen in {frozen} of {frames} frames"
						+ ("" if not rest else ", and " + "; ".join(rest)))
				elif failures:
					failed += 1
					print(f"FAIL {what}: " + "; ".join(failures))
				else:
					print(f"ok   {what}: another picture in each of the load's {frames} frames, and given back")
	finally:
		if not args.keep:
			shutil.rmtree(folder, ignore_errors=True)
	print("loading: " + ("FAILED" if failed else "controls caught" if args.control else "passed"))
	return 1 if failed else 0


if __name__ == "__main__":
	sys.exit(main())
