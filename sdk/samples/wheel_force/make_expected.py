#!/usr/bin/env python3
"""
Name:         make_expected.py
Description:  Writes expected.json and input.json for the wheel force sample: a wheel with no adapter on port 1 and a pad
              on port 2, the spring turned on with A, and B held. Each letter is checked by the longest row of lit pixels
              its glyph has in the default font's data (default_font.c), not by what a frame showed.
Version:      0.1.0
Created:      26-12-2026
Modified:     26-12-2026
Author:       Sebastian Toyos

    py sdk/samples/wheel_force/make_expected.py

A wheel with force can't be checked here yet: the emulator has no adapter (cheviman/saturn-chevoz#345).
"""

import json
import re
from pathlib import Path

HERE = Path(__file__).resolve().parent
FONT = HERE.parents[1] / "janus" / "libjanus" / "kernel" / "dbgio" / "font" / "default_font.c"

FRAMES = 1100
CELL = 8
WIDTH = 320
TEXT = [31, 31, 0]
BACKGROUND = [0, 0, 16]

# The lines of the screen that this input decides, by their row. The rest of the row is the background.
LINES = {
	3: "  port 1: a wheel with no force",
	4: "  port 2: not a wheel",
	6: "  A      the spring       on",
	7: "  B      to the left      on",
	8: "  C      to the right     off",
}

# A pad's bytes are 0 where a button is down (ST-169-R1, the standard format): A is bit 2 of the first, B bit 0
A_DOWN, B_DOWN, NONE_DOWN = 0xFF & ~0x04, 0xFF & ~0x01, 0xFF
INPUT = [
	{"frame": 780, "set": {"peripheral1": "wheel", "wheel1": 48, "peripheral2": "pad"}},
	{"frame": 1000, "set": {"pad1a": A_DOWN}},
	{"frame": 1020, "set": {"pad1a": NONE_DOWN}},
	{"frame": 1040, "set": {"pad1a": B_DOWN}},
]


def font_read():
	text = FONT.read_text(encoding="utf-8")
	table = text[text.index("_default_font_cg["):]
	table = table[table.index("{"):table.index("}")]
	return [int(value, 16) for value in re.findall(r"0x([0-9A-Fa-f]{2})", table)]


def lit_run(glyph):
	"""(x, y, width) of the glyph's longest row of lit pixels. Bit 0 is the left one: code 10H, the triangle that points
	right, is 01H, 07H, 1FH, 7FH down to its middle."""
	best = (0, 0, 0)
	for y, row in enumerate(glyph):
		for run in re.finditer("1+", f"{row:08b}"[::-1]):
			if len(run[0]) > best[2]:
				best = (run.start(), y, len(run[0]))
	return best


def main():
	font = font_read()
	regions = []
	for row, text in LINES.items():
		for column, letter in enumerate(text):
			if letter == " ":
				regions.append({"name": f"r{row}-c{column}-space", "x": column * CELL, "y": row * CELL, "w": CELL, "h": CELL,
					"rgb555": BACKGROUND})
				continue
			x, y, width = lit_run(font[ord(letter) * CELL:(ord(letter) + 1) * CELL])
			regions.append({"name": f"r{row}-c{column}-{letter}", "x": column * CELL + x, "y": row * CELL + y, "w": width, "h": 1,
				"rgb555": TEXT})
		regions.append({"name": f"r{row}-rest", "x": len(text) * CELL, "y": row * CELL, "w": WIDTH - len(text) * CELL, "h": CELL,
			"rgb555": BACKGROUND})
	lines = ",\n".join("\t\t" + json.dumps(region) for region in regions)
	(HERE / "expected.json").write_text(f'{{\n\t"frames": {FRAMES},\n\t"regions": [\n{lines}\n\t]\n}}\n', encoding="utf-8", newline="\n")
	steps = ",\n".join("\t" + json.dumps(step) for step in INPUT)
	(HERE / "input.json").write_text(f"[\n{steps}\n]\n", encoding="utf-8", newline="\n")


if __name__ == "__main__":
	main()
