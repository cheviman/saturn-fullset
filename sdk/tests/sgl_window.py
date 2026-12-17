#!/usr/bin/env python3
"""
Name:         sgl_window.py
Description:  libsgl's windows in VDP1 VRAM (#509) on the native emulator: builds sdk/tests/sgl_window against a
              reference build of the sdk, runs its three discs with --sci-out and checks their lines against
              spec/sgl/sprite.md's slWindow
Version:      0.1.1
Created:      14-12-2026
Modified:     16-12-2026 (0.1.1: frames counted from power on with the console drive's boot, #832),
              14-12-2026
Author:       Sebastian Toyos

What is checked, each from sprite.md's slWindow (its sentences are checked there word for word, never copied into the
expected values but for the numbers the program uses, which main.c names):
- the first slWindow of a frame replaces the window of tables 1 and 2 when no command came before it, so the lag
  control's frames each hold the frame's own first window in table 1 with that frame's sprite in table 3;
- the user clipping command has 512 and 320 (0200, 0140) in words 2 and 3, P's left and top in 4 and 5, W's left and
  top in 6 and 7 (XA, YA), P's right and bottom in 8 and 9, W's right and bottom in 10 and 11 (XC, YC), P's Zlimit
  in 12, 1 in 13 and W's Zlimit in 14;
- the local coordinates command has W's width and height (right - left + 1, bottom - top + 1) in words 2 and 3, P's
  cx and cy in 4 and 5, W's cx and cy in 6 and 7 (XA, YA), the state of slRandom's generator when slWindow is called
  in 8 and 9 (word 8 the upper half), and words 10 and 11 hold an address in SGL's work area, which the judge doesn't
  compare (spec/README.md);
- each slRandom and each slSynch moves the generator one step, slInitSystem five, slWindow none.
The lag control (sgl_window_lag) draws a window every frame, so its frames hold a window that isn't the frame's own
first one and its second part passes; the words control (sgl_window_words) draws the window twice in a frame, so its
lag part passes and its second part fails.

    py sdk/tests/sgl_window.py <repository's build of the sdk> [--keep <folder>]
        [--emulator native|PATH] [--config INI] [--bios us|eur|jp|PATH] [--bios-dir DIR]
"""

import argparse
import re
import sys
from pathlib import Path

import framecheck
import sci_project

# The program prints its 17 lines in about two seconds once the BIOS hands over, near frame 855.
FRAMES = 1680
SPRITE_MD = Path(__file__).resolve().parent.parent.parent / "spec" / "sgl" / "sprite.md"
SAID = (
	"The first slWindow of a frame replaces the window of tables 1 and 2 when no command came before it",
	"the user clipping command has 512 and 320 (0200, 0140) in words 2 and 3, P's left and top in 4 and 5, W's left and top in 6 and 7 (XA, YA), P's right and bottom in 8 and 9, W's right and bottom in 10 and 11 (XC, YC), P's Zlimit in 12, 1 in 13 and W's Zlimit in 14.",
	"The local coordinates command has W's width and height (right - left + 1, bottom - top + 1) in words 2 and 3, P's cx and cy in 4 and 5, W's cx and cy in 6 and 7 (XA, YA), the state of slRandom's generator when slWindow is called in 8 and 9 (word 8 the upper half)",
	"Each slRandom and each slSynch moves it one step, slInitSystem five, slWindow none",
)
# main.c's numbers, the same names
LAG_FRAMES = 8
SECOND_FRAMES = 4
LAG_LEFT = 1
P_LEFT, P_TOP, P_RIGHT, P_BOTTOM, P_DEPTH, P_CX, P_CY = 10, 20, 300, 200, 1000, 150, 100
W_LEFT, W_TOP, W_RIGHT, W_BOTTOM, W_DEPTH, W_CX, W_CY = 40, 30, 250, 180, 500, 140, 90
# sprite.md, "The generator"
LCG_MULTIPLIER = 1103515245
LCG_INCREMENT = 12345
LCG_MASK = 0xFFFFFFFF
INIT_STEPS = 5
# The local coordinates command's words 10 and 11 hold an address in SGL's work area, which the judge doesn't compare (spec/README.md)
NOT_COMPARED = (10, 11)
WORD_FIRST = 2
WORD_LAST = 14

LINES = {
	"lag": re.compile(r"^lag (\d+) xa=([0-9a-f]{4}) color=([0-9a-f]{4})$"),
	"clip": re.compile(r"^clip (\d+)((?: [0-9a-f]{4}){13})$"),
	"local": re.compile(r"^local (\d+)((?: [0-9a-f]{4}){13})$"),
}


def lcg(steps):
	"""The state after `steps` steps from 0."""
	s = 0
	for _ in range(steps):
		s = (s * LCG_MULTIPLIER + LCG_INCREMENT) & LCG_MASK
	return s


def window(j):
	"""(p, w), two dicts with keys left, top, right, bottom, depth, cx, cy, for frame j."""
	p = {
		"left": P_LEFT + j,
		"top": P_TOP + j,
		"right": P_RIGHT - j,
		"bottom": P_BOTTOM - j,
		"depth": P_DEPTH + j,
		"cx": P_CX + j,
		"cy": P_CY + j,
	}
	w = {
		"left": W_LEFT + 2 * j,
		"top": W_TOP + 2 * j,
		"right": W_RIGHT - 2 * j,
		"bottom": W_BOTTOM - 2 * j,
		"depth": W_DEPTH + j,
		"cx": W_CX - j,
		"cy": W_CY - j,
	}
	return p, w


def expected(j):
	"""(clip, local), two lists of 13 values for words 2 to 14 (None for a word not compared), every value & 0xFFFF."""
	p, w = window(j)
	clip = [0x0200, 0x0140, p["left"], p["top"], w["left"], w["top"], p["right"], p["bottom"], w["right"], w["bottom"], p["depth"], 1, w["depth"]]
	s = lcg(INIT_STEPS + LAG_FRAMES + j)
	local = [w["right"] - w["left"] + 1, w["bottom"] - w["top"] + 1, p["cx"], p["cy"], w["cx"], w["cy"], s >> 16, s & 0xFFFF, None, None, 0, 0, 0]
	return [v & 0xFFFF if v is not None else None for v in clip], [v & 0xFFFF if v is not None else None for v in local]


def parse(lines):
	"""The program's lines by name (LINES); 'lag' -> {k: (xa, color)}, 'clip' -> {j: [13 ints]}, 'local' -> {j: [13 ints]}, 'end' -> bool."""
	got = {"lag": {}, "clip": {}, "local": {}, "end": False}
	for line in lines:
		m = LINES["lag"].match(line)
		if m is not None:
			got["lag"][int(m.group(1))] = (int(m.group(2), 16), int(m.group(3), 16))
		m = LINES["clip"].match(line)
		if m is not None:
			got["clip"][int(m.group(1))] = [int(x, 16) for x in m.group(2).split()]
		m = LINES["local"].match(line)
		if m is not None:
			got["local"][int(m.group(1))] = [int(x, 16) for x in m.group(2).split()]
		if line == "end":
			got["end"] = True
	return got


def check(got):
	"""(lag_ok, lag_detail, second_ok, second_detail)."""
	if not got["end"]:
		return False, "the program's last line didn't come", False, "the program's last line didn't come"

	# Check lag part
	lag_ok = True
	lag_detail = ""
	for k in range(LAG_FRAMES):
		if k not in got["lag"]:
			lag_ok = False
			lag_detail = f"tables 1 and 3 from the same frame in {k} of {LAG_FRAMES}; frame {k}: no line"
			break
		xa, color = got["lag"][k]
		if xa != LAG_LEFT + k or color != k:
			lag_ok = False
			lag_detail = f"tables 1 and 3 from the same frame in {k} of {LAG_FRAMES}; frame {k}: table 1's XA {xa:04X} (frame {xa - LAG_LEFT}'s window) with table 3's color {color:04X}"
			break
	if lag_ok:
		lag_detail = f"tables 1 and 3 from the same frame in {LAG_FRAMES} of {LAG_FRAMES}"

	# Check second part
	second_ok = True
	second_detail = ""
	first_diff = None
	for j in range(SECOND_FRAMES):
		if j not in got["clip"] or j not in got["local"]:
			second_ok = False
			second_detail = f"every compared word of tables 4 and 5 as sprite.md gives them in {j} of {SECOND_FRAMES} frames; frame {j}: no line"
			break
		exp_clip, exp_local = expected(j)
		for idx in range(13):
			word_num = WORD_FIRST + idx
			word_idx = idx
			if word_num in NOT_COMPARED:
				continue
			got_clip = got["clip"][j][idx]
			got_local = got["local"][j][idx]
			if got_clip != exp_clip[idx]:
				second_ok = False
				first_diff = f"frame {j} table 4 word {word_num}: {got_clip:04X}, sprite.md's {exp_clip[idx]:04X}"
				break
			if got_local != exp_local[idx]:
				second_ok = False
				first_diff = f"frame {j} table 5 word {word_num}: {got_local:04X}, sprite.md's {exp_local[idx]:04X}"
				break
		if not second_ok:
			break

	if second_ok:
		second_detail = f"every compared word of tables 4 and 5 as sprite.md gives them in {SECOND_FRAMES} of {SECOND_FRAMES} frames"
	elif first_diff is not None:	# a missing line already said so
		# The frames before the first that differs: the loop stops there.
		second_detail = f"every compared word of tables 4 and 5 as sprite.md gives them in {j} of {SECOND_FRAMES} frames; {first_diff}"

	return lag_ok, lag_detail, second_ok, second_detail


def main():
	parser = argparse.ArgumentParser(description="libsgl's windows in VDP1 VRAM (#509) on the native emulator.")
	parser.add_argument("build", help="the repository's build of the sdk (its CMakeCache.txt)")
	parser.add_argument("--keep", metavar="FOLDER", help="build and run in this folder and keep it")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()

	said = SPRITE_MD.read_text(encoding="utf-8")
	unsaid = [s for s in SAID if s not in said]
	if unsaid:
		print(f"FAIL sprite.md no longer says: {unsaid[0]}")
		return 1

	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(f"sgl_window: {e}")
		return 2
	if run.kind != "native":
		print("sgl_window: --sci-out is the native emulator's (chevoz_headless, #149)", file=sys.stderr)
		return 2

	base = None
	try:
		sdk, entries = sci_project.sdk_folder(args.build)
		base = sci_project.folder(args.keep, "janus-sgl-window-")
		sci_project.build(entries, sdk / "tests" / "sgl_window", base, [])

		lines = sci_project.run_disc(run, base, "sgl_window", FRAMES)
		lag_ok, lag_detail, second_ok, second_detail = check(parse(lines))
		print(f"{'ok  ' if lag_ok else 'FAIL'} sgl_window lag: {lag_detail}")
		print(f"{'ok  ' if second_ok else 'FAIL'} sgl_window second: {second_detail}")

		lines = sci_project.run_disc(run, base, "sgl_window_lag", FRAMES)
		lag_ok_ctrl, lag_detail_ctrl, second_ok_ctrl, second_detail_ctrl = check(parse(lines))
		print(f"{'ok  ' if lag_ok_ctrl else 'FAIL'} sgl_window_lag lag: {lag_detail_ctrl}")
		print(f"{'ok  ' if second_ok_ctrl else 'FAIL'} sgl_window_lag second: {second_detail_ctrl}")

		lines = sci_project.run_disc(run, base, "sgl_window_words", FRAMES)
		lag_ok_words, lag_detail_words, second_ok_words, second_detail_words = check(parse(lines))
		print(f"{'ok  ' if lag_ok_words else 'FAIL'} sgl_window_words lag: {lag_detail_words}")
		print(f"{'ok  ' if second_ok_words else 'FAIL'} sgl_window_words second: {second_detail_words}")
	except sci_project.ProjectError as e:
		print(e)
		return 1
	finally:
		if base is not None:
			sci_project.remove(args.keep, base)

	# Check the three discs
	if not (lag_ok and second_ok):
		if not lag_ok:
			print("FAIL sgl_window: the lag part didn't come out as it must")
		else:
			print("FAIL sgl_window: the second part didn't come out as it must")
		return 1

	if not (not lag_ok_ctrl and second_ok_ctrl):
		if lag_ok_ctrl:
			print("FAIL sgl_window_lag: the lag part didn't come out as it must")
		else:
			print("FAIL sgl_window_lag: the second part didn't come out as it must")
		return 1

	if not (lag_ok_words and not second_ok_words):
		if not lag_ok_words:
			print("FAIL sgl_window_words: the lag part didn't come out as it must")
		else:
			print("FAIL sgl_window_words: the second part didn't come out as it must")
		return 1

	print("sgl_window: tables 1 and 2 hold the frame's own first window, a second window's tables have sprite.md's words, and each control fails its part")
	return 0


if __name__ == "__main__":
	sys.exit(main())
