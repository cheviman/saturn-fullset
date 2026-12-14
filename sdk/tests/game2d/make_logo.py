"""
Name:         make_logo.py
Description:  Writes logo.png, the Cheviman Ports logo as a sprite for rotated.c (#719): the 288 x 192 picture of the
              ports' boot screens halved to 144 x 96, its black surround made transparent (alpha 0, satasset's
              transparent code) by a fill from the border, so the turned sprite shows the logo and not a black box.
Version:      0.1.0
Created:      12-12-2026
Modified:     12-12-2026
Author:       Sebastian Toyos

Usage: py -3.14t make_logo.py <chevimanports.bmp> [<out folder>]    (default: this script's folder)

The source is the ports' own picture (sunset-port's console/art/chevimanports.bmp); logo.png is kept in the repo, so
the build doesn't need it. Deterministic: the same file from the same source.
"""

import os
import sys

from PIL import Image

# The sprite's size: half the picture's, a width the VDP1 takes (a multiple of 8, ST-013-R3 6.4, CMDSIZE).
LOGO_WIDTH = 144
LOGO_HEIGHT = 96
# A dot of the surround: every channel at most this (the picture's black, with the halving's blur at its edge).
SURROUND_MAX = 24


def _surround(image):
	"""The dots joined to the border through dots of the surround, by a fill of four neighbours."""
	w, h = image.size
	px = image.load()
	dark = lambda x, y: max(px[x, y][:3]) <= SURROUND_MAX
	seen = set()
	stack = [(x, y) for x in range(w) for y in (0, h - 1)] + [(x, y) for y in range(h) for x in (0, w - 1)]
	while stack:
		x, y = stack.pop()
		if (x, y) in seen or not (0 <= x < w and 0 <= y < h) or not dark(x, y):
			continue
		seen.add((x, y))
		stack.extend(((x + 1, y), (x - 1, y), (x, y + 1), (x, y - 1)))
	return seen


def make(source):
	image = Image.open(source).convert("RGB").resize((LOGO_WIDTH, LOGO_HEIGHT), Image.LANCZOS).convert("RGBA")
	px = image.load()
	for x, y in _surround(image):
		px[x, y] = (0, 0, 0, 0)
	return image


def main(argv):
	if len(argv) < 2:
		sys.stderr.write(__doc__)
		return 2
	out = argv[2] if len(argv) > 2 else os.path.dirname(os.path.abspath(__file__))
	path = os.path.join(out, "logo.png")
	make(argv[1]).save(path)
	print(path)
	return 0


if __name__ == "__main__":
	sys.exit(main(sys.argv))
