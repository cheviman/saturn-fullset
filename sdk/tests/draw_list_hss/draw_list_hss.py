#!/usr/bin/env python3
"""
Name:         draw_list_hss.py
Description:  Checks high-speed shrink through liblayer2d's draw_list (#706): it runs draw_list_hss and compares every
              dot of its frame with the columns the VDP1 User's Manual gives (ST-013-R3, Figure 6.5, p. 82).
Version:      0.1.0
Created:      24-12-2026
Modified:     24-12-2026
Author:       Sebastian Toyos

scene.h's characters have a colour a column, so a dot of the frame says which column was sampled. With high-speed shrink
(HSS, CMDPMOD bit 12, p. 81) a line drawn narrower than its character takes only the columns of one parity, FBCR's EOS
(p. 44), which Janus leaves at 0, the even ones; without it, or drawn as wide or wider, all of them. Which column each dot
takes is the figure's, for an 8-dot character drawn 3 to 10 dots wide; the two rules below give its every row, and the
script checks that before anything else. They are chevoz's for the figure (tests/vdp1/hss.py, cheviman/saturn-chevoz#28).
//? The other widths, and a flipped character, whose columns are taken as the parity of the character as it is stored
("the original picture", p. 81), follow the same rules here and on the native; the console is to say.

The control disc draws the same scene with the bit left off, and must fail in every line of HSS that is reduced and in no
other.

    py sdk/tests/draw_list_hss/draw_list_hss.py <build>/tests/draw_list_hss [--control] [--emulator ...]
"""

import argparse
import pathlib
import re
import sys

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent.parent))

import framecheck

# Janus discs reach main() around frame 855 with the US BIOS; 1200 leaves room for the first frames.
FRAMES = 1200

# Figure 6.5's rows, by the drawn width: the columns of an 8-dot character with HSS off, and with HSS on and EOS 0.
FIGURE_WIDTH = 8
FIGURE_OFF = {
	3: [1, 4, 6], 4: [1, 3, 5, 7], 5: [0, 2, 4, 5, 7], 6: [0, 2, 3, 4, 6, 7], 7: [0, 1, 2, 4, 5, 6, 7],
	8: [0, 1, 2, 3, 4, 5, 6, 7], 9: [0, 1, 2, 3, 3, 4, 5, 6, 7], 10: [0, 1, 2, 2, 3, 4, 5, 5, 6, 7],
}
FIGURE_ON = {
	3: [0, 4, 6], 4: [0, 2, 4, 6], 5: [0, 2, 2, 4, 6], 6: [0, 2, 2, 4, 4, 6], 7: [0, 0, 2, 2, 4, 4, 6],
	8: FIGURE_OFF[8], 9: FIGURE_OFF[9], 10: FIGURE_OFF[10],
}
# The frame's lines of a character: (form, HSS, flipped), in main.c's order.
LINES = [(form, hss, flip) for form in ("scaled", "distorted") for hss in (False, True) for flip in (False, True)]


def sampled(count, drawn):
	"""Which of count dots each of drawn takes: reduced, the centre of its share; enlarged, the nearest, a half going
	down, so the first and the last are drawn."""
	if drawn <= count:
		return [((2 * k + 1) * count) // (2 * drawn) for k in range(drawn)]
	return [-(-(2 * k * (count - 1) - (drawn - 1)) // (2 * (drawn - 1))) for k in range(drawn)]


def columns(width, drawn, hss, flip):
	"""The character's column in each drawn dot, left to right."""
	if hss and drawn < width:
		if flip:
			return [width - 1 - (2 * s + 1) for s in sampled(width // 2, drawn)]
		return [2 * s for s in sampled(width // 2, drawn)]
	return [width - 1 - s if flip else s for s in sampled(width, drawn)]


def figure_check():
	"""The rows of Figure 6.5 the rules don't give."""
	return [f"HSS {'on' if hss else 'off'}, {drawn} dots wide"
		for hss, rows in ((False, FIGURE_OFF), (True, FIGURE_ON)) for drawn, row in rows.items()
		if columns(FIGURE_WIDTH, drawn, hss, False) != row]


def read_scene():
	text = (pathlib.Path(__file__).resolve().parent / "scene.h").read_text(encoding="utf-8")
	scene = {name: int(value) for name, value in re.findall(r"#define SCENE_(\w+)\s+(\d+)$", text, re.M)}
	widths = re.search(r"#define SCENE_CHAR_WIDTHS\s+\{([^}]*)\}", text).group(1)
	scene["widths"] = [int(v) for v in widths.split(",")]
	drawn = text[text.index("#define SCENE_DRAWN_WIDTHS"):]
	scene["drawn"] = [[int(v) for v in row.split(",") if int(v)] for row in re.findall(r"\{((?:\s*\d+,?)+)\s*\}", drawn)]
	assert len(scene["widths"]) == len(scene["drawn"]) == scene["CHAR_COUNT"], "scene.h isn't as this script reads it"
	return scene


def main():
	parser = argparse.ArgumentParser(description="Checks high-speed shrink through liblayer2d's draw_list (#706).")
	parser.add_argument("discs", help="the build's folder of the discs, <build>/tests/draw_list_hss")
	parser.add_argument("--control", action="store_true", help="the control disc, which must fail where HSS reduces")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()

	wrong = figure_check()
	if wrong:
		print(f"FAIL the rules don't give Figure 6.5's rows: {'; '.join(wrong)}")
		return 1
	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(f"draw_list_hss: {e}", file=sys.stderr)
		return 2

	disc = pathlib.Path(args.discs) / ("draw_list_hss_control.cue" if args.control else "draw_list_hss.cue")
	png = disc.with_suffix(".png")
	code, lines, stderr = framecheck.run_emulator(run, disc, FRAMES, png)
	if code:
		print("\n".join(lines) + stderr)
		return 2
	w, h, rgba = framecheck.read_rgba(str(png))

	scene = read_scene()
	want = [[(0, 0, 0)] * w for _ in range(h)]
	owner = {}
	y = scene["Y"]
	sprites = 0
	for i, width in enumerate(scene["widths"]):
		for form, hss, flip in LINES:
			x = scene["X"]
			for drawn in scene["drawn"][i]:
				what = (width, form, hss, flip, drawn)
				for k, c in enumerate(columns(width, drawn, hss, flip)):
					color = tuple(v << 3 for v in (c, 31 - c, scene["BLUE_FIRST"] + i * scene["BLUE_STEP"]))
					for row in range(scene["CHAR_HEIGHT"]):
						want[y + row][x + k] = color
						owner[(x + k, y + row)] = what
				x += drawn + scene["GAP"]
				sprites += 1
			y += scene["LINE"]

	# A colour's 5 bits, as the frame widens them
	failed = {}
	dots = 0
	for y in range(h):
		for x in range(w):
			at = (y * w + x) * 4
			got = tuple(v & 0xF8 for v in rgba[at:at + 3])
			if got != want[y][x]:
				dots += 1
				failed.setdefault(owner.get((x, y), "outside every sprite"), (x, y, got, want[y][x]))

	for what, (x, y, got, expected) in list(failed.items())[:10]:
		name = what if isinstance(what, str) else (f"{what[0]} dots, {what[1]}, HSS {'on' if what[2] else 'off'}"
			f"{', flipped' if what[3] else ''}, drawn {what[4]} wide")
		print(f"FAIL {name}: ({x}, {y}) is {got}, expected {expected}")

	if args.control:
		# Reduced, and to a width at which the two samplings aren't the same columns
		reduced = {(width, form, hss, flip, drawn) for i, width in enumerate(scene["widths"]) for form, hss, flip in LINES
			for drawn in scene["drawn"][i] if columns(width, drawn, hss, flip) != columns(width, drawn, False, flip)}
		if set(failed) != reduced:
			print(f"draw_list_hss: CONTROL: {len(failed)} sprites failed, {len(reduced)} must")
			return 1
		print(f"draw_list_hss: control failed as it must: the {len(reduced)} sprites HSS changes, and no other")
		return 0
	if failed:
		print(f"draw_list_hss: {len(failed)} of {sprites} sprites wrong, {dots} dots")
		return 1
	print(f"ok   {sprites} sprites, every dot of the {w}x{h} frame")
	print("draw_list_hss: passed")
	return 0


if __name__ == "__main__":
	sys.exit(main())
