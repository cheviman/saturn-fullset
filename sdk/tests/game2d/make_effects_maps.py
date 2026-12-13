"""
Name:         make_effects_maps.py
Description:  Writes the three tile maps of effects.c (#718), each one colour over the whole screen, so effects.py
              knows each dot's colour from which map shows there: fog.png (blended over the back gradient),
              panel.png (inside a rectangle window) and beam.png (inside a line window).
Version:      0.1.0
Created:      12-12-2026
Modified:     12-12-2026
Author:       Sebastian Toyos

Usage: py -3.14t make_effects_maps.py [<out folder>]    (default: this script's folder)

Deterministic. effects.py imports the colours from here.
"""

import os
import sys

from PIL import Image

# The screen's size, in 8-dot cells (satasset tile4).
MAP_WIDTH = 320
MAP_HEIGHT = 224
# Each map's colour, 8-bit channels on 5-bit steps (the VDP2 keeps 5 bits: value >> 3).
FOG = (248, 248, 248)
PANEL = (0, 248, 0)
BEAM = (248, 248, 0)
MAPS = (("fog.png", FOG), ("panel.png", PANEL), ("beam.png", BEAM))


def main(argv):
	out = argv[1] if len(argv) > 1 else os.path.dirname(os.path.abspath(__file__))
	os.makedirs(out, exist_ok=True)
	for name, colour in MAPS:
		path = os.path.join(out, name)
		Image.new("RGBA", (MAP_WIDTH, MAP_HEIGHT), colour + (255,)).save(path)
		print(path)


if __name__ == "__main__":
	main(sys.argv)
