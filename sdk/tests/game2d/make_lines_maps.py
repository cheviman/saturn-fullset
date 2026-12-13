"""
Name:         make_lines_maps.py
Description:  Writes the tile maps of lines.c and mosaic.c (#717): lines_map.png, a dark field with one light bar, so
              lines.py finds on each display line where the line scroll put it; mosaic_map.png, 255 colours in a
              pattern where every dot of a 16 x 16 period has its own, so mosaic.py sees which dot of each block shows.
Version:      0.1.0
Created:      12-12-2026
Modified:     12-12-2026
Author:       Sebastian Toyos

Usage: py -3.14t make_lines_maps.py [<out folder>]    (default: this script's folder)

Deterministic: the same files every run. lines.py and mosaic.py name the same numbers.
"""

import os
import sys

from PIL import Image

# A map with a line scroll fills its page whole (scroll_plane.c: a side dividing the page's 64 cells): 512 x 256.
LINES_WIDTH = 512
LINES_HEIGHT = 256
# The bar: map dots BAR_X to BAR_X + BAR_WIDTH - 1, every row.
BAR_X = 96
BAR_WIDTH = 8
FIELD_COLOUR = (0, 0, 64, 255)
BAR_COLOUR = (248, 248, 248, 255)

# The mosaic's map: the screen's size, in 8-dot cells; 255 colours and the transparent code (satasset tile8).
MOSAIC_WIDTH = 320
MOSAIC_HEIGHT = 224
MOSAIC_COLOURS = 255
# The pattern repeats every MOSAIC_PERIOD dots each way, so its cells repeat (four of them); within a period every
# dot has its own colour number, so a block's top-left dot is told from any other of its block.
MOSAIC_PERIOD = 16


def mosaic_colour(n):
	"""Colour n (0 to 254) as 5-bit channels on 8-bit steps: 255 different ones (the VDP2 keeps 5 bits)."""
	n += 1
	return ((n % 8) * 32 + 8, ((n // 8) % 8) * 32 + 8, ((n // 64) % 4) * 64 + 8, 255)


def mosaic_number(x, y):
	return ((x % MOSAIC_PERIOD) + MOSAIC_PERIOD * (y % MOSAIC_PERIOD)) % MOSAIC_COLOURS


def draw_lines():
	image = Image.new("RGBA", (LINES_WIDTH, LINES_HEIGHT), FIELD_COLOUR)
	for y in range(LINES_HEIGHT):
		for x in range(BAR_X, BAR_X + BAR_WIDTH):
			image.putpixel((x, y), BAR_COLOUR)
	return image


def draw_mosaic():
	image = Image.new("RGBA", (MOSAIC_WIDTH, MOSAIC_HEIGHT))
	px = image.load()
	for y in range(MOSAIC_HEIGHT):
		for x in range(MOSAIC_WIDTH):
			px[x, y] = mosaic_colour(mosaic_number(x, y))
	return image


def main(argv):
	out = argv[1] if len(argv) > 1 else os.path.dirname(os.path.abspath(__file__))
	os.makedirs(out, exist_ok=True)
	for name, image in (("lines_map.png", draw_lines()), ("mosaic_map.png", draw_mosaic())):
		path = os.path.join(out, name)
		image.save(path)
		print(path)


if __name__ == "__main__":
	main(sys.argv)
