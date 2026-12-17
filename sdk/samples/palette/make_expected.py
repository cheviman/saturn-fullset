# Name:         make_expected.py
# Description:  Writes the palette sample's frame check (expected.json) from its two pictures, read
#               with the asset sample's PNG reader of its own: the reference is the PNGs, not
#               satasset's output (#83).
# Version:      0.1.1
# Created:      21-11-2026
# Modified:     16-12-2026 (0.1.1: frames counted from power on with the console drive's boot, #832),
#               22-11-2026
# Author:       Sebastian Toyos

import importlib.util
import json
import os

# One PNG reader of our own for every sample's check, not stb_image (satasset's reader): the asset
# sample's make_expected.py is loaded from its path, relative to this script's folder.
_here = os.path.dirname(os.path.abspath(__file__))
_spec = importlib.util.spec_from_file_location(
	"asset_expected", os.path.join(_here, '..', 'asset', 'make_expected.py'))
_asset_expected = importlib.util.module_from_spec(_spec)
_spec.loader.exec_module(_asset_expected)
read_png = _asset_expected.read_png

# Constants, the same as main.c (change one, change the other)
SCREEN_WIDTH = 320   # VDP2_TVMD_HORZ_NORMAL_A
SCREEN_HEIGHT = 224  # VDP2_TVMD_VERT_224
CELLS16_X = 128
CELLS16_Y = 48
CELLS256_X = 192
CELLS256_Y = 48
FRAMES = 1080
# BACK_COLOR (8, 8, 8) as 5-bit RGB (main.c's RGB1555(1, 8, 8, 8)); the back screen colour
BACK_COLOR = [8, 8, 8]
ALPHA_OPAQUE = 128


def screen_pixel(r, g, b, a):
	"""
	Return what the screen shows for a picture pixel, in the 5 bits per channel framecheck.py compares.
	Alpha below ALPHA_OPAQUE is index 0, the transparent code, so the back screen shows; otherwise
	its palette word holds [r >> 3, g >> 3, b >> 3].
	"""
	if a < ALPHA_OPAQUE:
		return list(BACK_COLOR)
	return [r >> 3, g >> 3, b >> 3]


def paint(grid, path, x0, y0):
	"""Paint a picture's pixels at (x0, y0) over the grid of screen colours."""
	width, height, rows = read_png(path)
	for y in range(height):
		for x in range(width):
			grid[y0 + y][x0 + x] = screen_pixel(*rows[y][x])
	return width, height


def main():
	# Fill the screen with the back screen colour, then paint each picture at its place
	grid = [[list(BACK_COLOR) for _ in range(SCREEN_WIDTH)] for _ in range(SCREEN_HEIGHT)]
	paint(grid, os.path.join(_here, 'cells16.png'), CELLS16_X, CELLS16_Y)
	paint(grid, os.path.join(_here, 'cells256.png'), CELLS256_X, CELLS256_Y)

	# One region per run of equal colours on every screen row: every screen pixel ends in exactly
	# one region, as the asset script does for its picture's rows.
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

	# Write expected.json next to the script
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
