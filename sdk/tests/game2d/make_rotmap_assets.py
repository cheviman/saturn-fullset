"""
Name:         make_rotmap_assets.py
Description:  Writes the assets of rotmap.c (#720): checker.png, a 512 x 512 map of 32 x 32 blocks, each one of 15
              colours by its column and row, for the rotation screen; checker_big.png, the same blocks on 2048 x 2048
              (#857); and band.png, a 320 x 224 tile map of one colour
              on its top BAND_LINES lines and transparent below, over it. rotmap.py works each dot out from these
              numbers.
Version:      0.2.0
Created:      12-12-2026
Modified:     22-12-2026 (0.2.0: checker_big.png, #857)
              12-12-2026
Author:       Sebastian Toyos

Usage: py -3.14t make_rotmap_assets.py [<out folder>]    (default: this script's folder)

Deterministic. rotmap.py imports block_colour and the sizes from here.
"""

import os
import sys

from PIL import Image

# The map: one page of 64 x 64 tiles of 8 x 8 dots (rotation_plane.h), 512 dots a side.
CHECKER_SIDE = 512
# The big map: four pages a side, the rotation screen's whole display area (rotation_plane.h).
CHECKER_BIG_SIDE = 2048
BLOCK = 32
BLOCK_COLOURS = 15
# Each block's colour index: a step across and another down, so no two neighbours share one.
STEP_X = 3
STEP_Y = 5
# 8-bit channels on 5-bit steps (the VDP2 keeps value >> 3), all of them distinct.
COLOURS = [
	(248, 0, 0), (0, 248, 0), (0, 0, 248), (248, 248, 0), (248, 0, 248), (0, 248, 248), (248, 128, 0),
	(128, 0, 248), (0, 128, 64), (128, 128, 128), (64, 0, 0), (0, 64, 128), (200, 160, 40), (40, 200, 160),
	(160, 40, 200),
]
SCREEN_WIDTH = 320
SCREEN_HEIGHT = 224
BAND_LINES = 32
BAND = (248, 248, 248)


def block_colour(bx, by):
	"""The 8-bit colour of the block at column bx, row by (each counted mod the map's 16)."""
	return COLOURS[(bx * STEP_X + by * STEP_Y) % BLOCK_COLOURS]


def main(argv):
	out = argv[1] if len(argv) > 1 else os.path.dirname(os.path.abspath(__file__))
	os.makedirs(out, exist_ok=True)
	checkers = []
	for side in (CHECKER_SIDE, CHECKER_BIG_SIDE):
		checker = Image.new("RGBA", (side, side))
		blocks = side // BLOCK
		for by in range(blocks):
			for bx in range(blocks):
				block = Image.new("RGBA", (BLOCK, BLOCK), block_colour(bx, by) + (255,))
				checker.paste(block, (bx * BLOCK, by * BLOCK))
		checkers.append(checker)
	band = Image.new("RGBA", (SCREEN_WIDTH, SCREEN_HEIGHT), (0, 0, 0, 0))
	band.paste(Image.new("RGBA", (SCREEN_WIDTH, BAND_LINES), BAND + (255,)), (0, 0))
	for name, image in (("checker.png", checkers[0]), ("checker_big.png", checkers[1]), ("band.png", band)):
		path = os.path.join(out, name)
		image.save(path)
		print(path)


if __name__ == "__main__":
	main(sys.argv)
