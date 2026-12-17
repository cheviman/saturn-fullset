# Name:         make_expected.py
# Description:  Writes the tiles sample's frame check (expected.json) from its three pictures, read with the
#               asset sample's PNG reader of its own: the reference is the PNGs, not satasset's tiles, map or
#               frames (#129). The screen must show each picture as it is, wherever the tile set kept a cell
#               once or flipped it.
# Version:      0.1.1
# Created:      21-11-2026
# Modified:     16-12-2026 (0.1.1: frames counted from power on with the console drive's boot, #832),
#               22-11-2026
# Author:       Sebastian Toyos

import importlib.util
import json
import os

# One PNG reader of our own for every sample's check, not stb_image (satasset's reader): the asset sample's
# make_expected.py is loaded from its path, relative to this script's folder.
_here = os.path.dirname(os.path.abspath(__file__))
_spec = importlib.util.spec_from_file_location(
	"asset_expected", os.path.join(_here, '..', 'asset', 'make_expected.py'))
_asset_expected = importlib.util.module_from_spec(_spec)
_spec.loader.exec_module(_asset_expected)
read_png = _asset_expected.read_png

# Constants, the same as main.c (change one, change the other)
SCREEN_WIDTH = 320   # VDP2_TVMD_HORZ_NORMAL_A
SCREEN_HEIGHT = 224  # VDP2_TVMD_VERT_224
PLANE_X = 16         # plane.png on NBG0, 8x8 tiles of 16 colours
PLANE_Y = 16
BIG_X = 16           # big.png on NBG1, 16x16 tiles of 256 colours
BIG_Y = 80
SHEET_FRAME_WIDTH = 12   # sheet.png's frames (FRAME 12x10 in CMakeLists.txt)
SHEET_FRAME_HEIGHT = 10
SPRITE_X = 160       # the sheet's frames side by side, each one SPRITE_STEP dots right of the one before
SPRITE_Y = 40
SPRITE_STEP = 24
FRAMES = 1080
# BACK_COLOR (8, 8, 8) as 5-bit RGB (main.c's RGB1555(1, 8, 8, 8)); the back screen colour
BACK_COLOR = [8, 8, 8]
ALPHA_OPAQUE = 128


def screen_pixel(r, g, b, a):
	"""
	What the screen shows for a picture pixel, in the 5 bits per channel framecheck.py compares, or None where the
	picture is transparent (alpha below ALPHA_OPAQUE: index 0, the transparent code) and what is under shows.
	"""
	if a < ALPHA_OPAQUE:
		return None
	return [r >> 3, g >> 3, b >> 3]


def paint(grid, rows, x0, y0, x_from=0, width=None):
	"""Paint the opaque pixels of rows (columns x_from to x_from + width) at (x0, y0) over the grid."""
	width = width if width is not None else len(rows[0])
	for y in range(len(rows)):
		for x in range(width):
			p = screen_pixel(*rows[y][x_from + x])
			if p is not None:
				grid[y0 + y][x0 + x] = p


def main():
	grid = [[list(BACK_COLOR) for _ in range(SCREEN_WIDTH)] for _ in range(SCREEN_HEIGHT)]
	for name, x0, y0 in (('plane.png', PLANE_X, PLANE_Y), ('big.png', BIG_X, BIG_Y)):
		width, height, rows = read_png(os.path.join(_here, name))
		paint(grid, rows, x0, y0)
	# Each frame as the sheet holds it: the padding satasset adds on its right is transparent, so it shows
	# nothing, and the frame's own transparent dots show the back screen.
	width, height, rows = read_png(os.path.join(_here, 'sheet.png'))
	for i in range(width // SHEET_FRAME_WIDTH):
		paint(grid, rows, SPRITE_X + i * SPRITE_STEP, SPRITE_Y, i * SHEET_FRAME_WIDTH, SHEET_FRAME_WIDTH)

	# One region per run of equal colours on every screen row: every screen pixel ends in exactly one
	# region, as the asset and palette samples do.
	regions = []
	for y in range(SCREEN_HEIGHT):
		row = grid[y]
		x = 0
		while x < SCREEN_WIDTH:
			colour = row[x]
			run_len = 1
			while x + run_len < SCREEN_WIDTH and row[x + run_len] == colour:
				run_len += 1
			regions.append({
				'name': 'row%d-x%d' % (y, x),
				'x': x,
				'y': y,
				'w': run_len,
				'h': 1,
				'rgb555': colour
			})
			x += run_len

	expected = {
		'frames': FRAMES,
		'regions': regions
	}
	out_path = os.path.join(_here, 'expected.json')
	with open(out_path, 'w', newline='\n') as f:
		json.dump(expected, f, indent=1)
		f.write('\n')

	print('wrote %d regions' % len(regions))


if __name__ == '__main__':
	main()
