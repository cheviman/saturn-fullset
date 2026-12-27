# Name:         make_pictures.py
# Description:  Draws the two pictures of the map_pictures test (#1077): hills.png, a screen of ground and sky, and
#               trees.png, wider and mostly clear, drawn apart over the same 8x8 art, some of it flipped, with a tile and
#               colours of its own. The art is ours, CC0 (sdk/ASSETS.md).
# Version:      0.1.0
# Created:      27-12-2026
# Modified:     27-12-2026
# Author:       Sebastian Toyos
#
#     py sdk/tests/map_pictures/make_pictures.py

import pathlib
import struct
import sys
import zlib

HERE = pathlib.Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent))
import chipcheck

SIDE = 8
HILLS = (40, 28)
TREES = (64, 28)


def colour(r, g, b):
	"""Five bits a channel, as colour RAM has."""
	return r << 3, g << 3, b << 3, 255


CLEAR = (0, 0, 0, 0)
GREENS = [colour(4 + n, 14 + 2 * n, 5) for n in range(4)]
EARTHS = [colour(14 + n, 9 + n, 5) for n in range(4)]
BLUES = [colour(9 + n, 17 + n, 28) for n in range(3)]
# The colours of trees.png alone, with which a set of its tiles takes a second palette.
FRUITS = [colour(31 - n, 2 * n, 9 + n) for n in range(12)]

ART = {
	"sky": lambda x, y: BLUES[(x * y) % 7 == 3],
	"grass": lambda x, y: GREENS[(x * 3 + y * 5) % 4] if y > x % 3 else BLUES[2],
	"earth": lambda x, y: EARTHS[(x * 5 + y * 3 + x * y) % 4],
	# None of these two is the same flipped, either way.
	"leaf": lambda x, y: GREENS[(x + 2 * y) % 4] if x + y > 3 else CLEAR,
	"trunk": lambda x, y: EARTHS[x // 2] if y < 7 or x < 4 else CLEAR,
	"fruit": lambda x, y: FRUITS[(x + y * 3) % 12] if 0 < x < 7 else CLEAR,
}


def tile(name, flip=""):
	rows = [[ART[name](x, y) for x in range(SIDE)] for y in range(SIDE)]
	if "h" in flip:
		rows = [row[::-1] for row in rows]
	if "v" in flip:
		rows = rows[::-1]
	return rows


def hills(x, y):
	top = 18 + (x // 5) % 3
	return tile("sky") if y < top else tile("grass") if y == top else tile("earth", "h" if (x + y) % 3 == 0 else "")


def trees(x, y):
	at, base = x % 9, 17 + (x // 9) % 2
	if y == base + 1:
		return tile("grass")
	# The hills' earth, upside down: the same tile with a flip.
	if y == base + 2:
		return tile("earth", "v")
	if base - 3 <= y <= base and at == 3:
		return tile("trunk", "v" if y % 2 else "")
	if base - 6 <= y < base - 3 and 2 <= at <= 4:
		if y == base - 5 and at == 3:
			return tile("fruit")
		return tile("leaf", ("h" if at > 3 else "") + ("v" if y == base - 4 else ""))
	return None


def picture(size, cell):
	rows = [[CLEAR] * (size[0] * SIDE) for _ in range(size[1] * SIDE)]
	for cy in range(size[1]):
		for cx in range(size[0]):
			for y, row in enumerate(cell(cx, cy) or ()):
				rows[cy * SIDE + y][cx * SIDE:cx * SIDE + SIDE] = row
	return rows


def write(path, rows):
	raw = b"".join(b"\0" + bytes(v for dot in row for v in dot) for row in rows)
	header = struct.pack(">IIBBBBB", len(rows[0]), len(rows), 8, 6, 0, 0, 0)
	path.write_bytes(b"\x89PNG\r\n\x1a\n" + chipcheck._chunk(b"IHDR", header)
		+ chipcheck._chunk(b"IDAT", zlib.compress(raw, 9)) + chipcheck._chunk(b"IEND", b""))


if __name__ == "__main__":
	write(HERE / "hills.png", picture(HILLS, hills))
	write(HERE / "trees.png", picture(TREES, trees))
