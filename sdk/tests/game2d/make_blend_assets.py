"""
Name:         make_blend_assets.py
Description:  Writes the assets of blend.c (#721): glow.png, a 32 x 32 sprite of one colour (sprite8), and
              ground.png, a tile map of one colour on the screen's left half and transparent on its right, so
              blend.py knows what is under each sprite.
Version:      0.1.0
Created:      12-12-2026
Modified:     12-12-2026
Author:       Sebastian Toyos

Usage: py -3.14t make_blend_assets.py [<out folder>]    (default: this script's folder)

Deterministic. blend.py imports the colours from here.
"""

import os
import sys

from PIL import Image

GLOW_SIZE = 32
# 8-bit channels on 5-bit steps (the VDP2 keeps 5 bits: value >> 3).
GLOW = (248, 128, 0)
MAP_WIDTH = 320
MAP_HEIGHT = 224
# The map's colour on dots x < GROUND_WIDTH; transparent beyond.
GROUND_WIDTH = 160
GROUND = (0, 64, 248)


def main(argv):
	out = argv[1] if len(argv) > 1 else os.path.dirname(os.path.abspath(__file__))
	os.makedirs(out, exist_ok=True)
	glow = Image.new("RGBA", (GLOW_SIZE, GLOW_SIZE), GLOW + (255,))
	ground = Image.new("RGBA", (MAP_WIDTH, MAP_HEIGHT), (0, 0, 0, 0))
	ground.paste(Image.new("RGBA", (GROUND_WIDTH, MAP_HEIGHT), GROUND + (255,)), (0, 0))
	for name, image in (("glow.png", glow), ("ground.png", ground)):
		path = os.path.join(out, name)
		image.save(path)
		print(path)


if __name__ == "__main__":
	main(sys.argv)
