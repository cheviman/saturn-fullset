"""
Name:         make_sync_map.py
Description:  Writes sync_map.png, the tile map of sync.c (#716): a dark field with one light bar, so sync.py can tell
              where the map is on the screen from a single row of a frame.
Version:      0.1.0
Created:      12-12-2026
Modified:     12-12-2026
Author:       Sebastian Toyos

Usage: py -3.14t make_sync_map.py [<out folder>]    (default: this script's folder)

Deterministic: the same file every run.
"""

import os
import sys

from PIL import Image

# The map: 512 x 224 dots, cells of 8 (satasset tile4). sync.c and sync.py name the same numbers.
MAP_WIDTH = 512
MAP_HEIGHT = 224
# The bar: map dots BAR_X to BAR_X + BAR_WIDTH - 1, every row.
BAR_X = 96
BAR_WIDTH = 8
# The colours, each channel a multiple of 8 (the VDP2 keeps 5 bits).
FIELD_COLOUR = (0, 0, 64, 255)
BAR_COLOUR = (248, 248, 248, 255)


def draw():
	image = Image.new("RGBA", (MAP_WIDTH, MAP_HEIGHT), FIELD_COLOUR)
	for y in range(MAP_HEIGHT):
		for x in range(BAR_X, BAR_X + BAR_WIDTH):
			image.putpixel((x, y), BAR_COLOUR)
	return image


def main(argv):
	out = argv[1] if len(argv) > 1 else os.path.dirname(os.path.abspath(__file__))
	os.makedirs(out, exist_ok=True)
	path = os.path.join(out, "sync_map.png")
	draw().save(path)
	print(path)


if __name__ == "__main__":
	main(sys.argv)
