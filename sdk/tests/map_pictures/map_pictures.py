# Name:         map_pictures.py
# Description:  The check of two pictures converted into one tile set (#1077): runs map_pictures and checks every dot of
#               the frame against the PNGs, that the set has as many tiles as the two pictures have different ones,
#               counted here from their dots, and that VRAM has those and no other. Then the control: map_pictures_apart, the
#               same pictures as an asset each, must draw the same frame and have more tiles.
# Version:      0.1.0
# Created:      27-12-2026
# Modified:     27-12-2026
# Author:       Sebastian Toyos
#
#     py sdk/tests/map_pictures/map_pictures.py build/sdk/tests/map_pictures

import argparse
import json
import pathlib
import re
import sys

HERE = pathlib.Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent))
import chipcheck
import framecheck

# Counted from power on: the program starts near frame 855.
FRAMES = 1100
WIDTH, HEIGHT = 320, 224
SIDE = 8
TILE_BYTES = 32
# VRAM-B1, where libgame2d's maps have their names (game2d.h, loadTileMap): the tiles are below.
NAMES_FROM = 0x60000
# main.c's: change one, change the other.
TREES_X = 76


def read_dots(name):
	"""A picture's rows of 5-bit colours, None where it is transparent."""
	w, h, rgba = framecheck.read_rgba(HERE / name)
	return [[tuple(v >> 3 for v in rgba[i:i + 3]) if rgba[i + 3] >= 128 else None
		for i in range((y * w) * 4, (y * w + w) * 4, 4)] for y in range(h)]


def different_tiles(pictures):
	"""How many tiles the pictures have between them, one flipped being the same one."""
	kept = set()
	for rows in pictures:
		for ty in range(0, len(rows), SIDE):
			for tx in range(0, len(rows[0]), SIDE):
				t = tuple(tuple(row[tx:tx + SIDE]) for row in rows[ty:ty + SIDE])
				h = tuple(row[::-1] for row in t)
				if not kept & {t, h, t[::-1], h[::-1]}:
					kept.add(t)
	return len(kept)


def converted_tiles(path):
	"""The tiles satasset wrote in a C file."""
	data = re.search(r"const uint8_t hills\[[^{]*\{([^}]*)\}", path.read_text(encoding="utf-8")).group(1)
	data = bytes(int(v, 16) for v in re.findall(r"0x[0-9A-F]+", data))
	return [data[i:i + TILE_BYTES] for i in range(0, len(data), TILE_BYTES)]


def run(args, name, out, rows, tiles):
	"""A disc's frame, right or not, how many tiles VRAM has below the maps, and whether they are the ones of tiles, each
	once. The clear tile isn't counted: it is as the memory nobody wrote."""
	folder = out / name
	folder.mkdir(parents=True, exist_ok=True)
	(folder / "expected.json").write_text(json.dumps({"frames": FRAMES, "png": "expected.png"}))
	chipcheck.write_png(folder / "expected.png", rows)
	_, lines, stderr = chipcheck.run_frame("map_pictures", args, str(pathlib.Path(args.build) / (name + ".cue")), folder)
	vram = chipcheck.read_dump("map_pictures", folder, stderr)["vdp2-vram"]
	cells = [vram[i:i + TILE_BYTES] for i in range(0, NAMES_FROM, TILE_BYTES)]
	cells = [c for c in cells if any(c)]
	return not lines, len(cells), sorted(cells) == sorted(t for t in tiles if any(t))


def main(argv):
	parser = argparse.ArgumentParser(description="Two pictures into one tile set (#1077).")
	parser.add_argument("build", help="the folder with the discs (<build>/tests/map_pictures)")
	parser.add_argument("--out", default=None)
	chipcheck.add_emulator_args(parser)
	args = parser.parse_args(argv)
	out = pathlib.Path(args.out) if args.out else pathlib.Path(args.build) / "map_pictures_out"
	hills, trees = read_dots("hills.png"), read_dots("trees.png")
	rows = [[trees[y][x + TREES_X] or hills[y][x] for x in range(WIDTH)] for y in range(HEIGHT)]
	tiles = converted_tiles(pathlib.Path(args.build) / "map_pictures.assets" / "hills.c")
	bad = 0

	want = different_tiles((hills, trees))
	apart = different_tiles((hills,)) + different_tiles((trees,))
	if len(tiles) != want or want >= apart:
		bad += 1
		print("FAIL set: %d tiles, where the pictures have %d different ones, %d a set each" % (len(tiles), want, apart))
	else:
		print("ok   set: %d tiles for the two pictures, %d a set each" % (want, apart))
	drawn, count, once = run(args, "map_pictures", out, rows, tiles)
	if not drawn or not once:
		bad += 1
		print("FAIL map_pictures: frame %s, %d tiles in VRAM, %s" % ("right" if drawn else "wrong", count,
			"the set's" if once else "not the set's, each once"))
	else:
		print("ok   map_pictures: the frame is the pictures', and VRAM has the set's %d tiles with a dot, each once" % count)
	drawn, more, once = run(args, "map_pictures_apart", out, rows, tiles)
	if not drawn or once or more <= count:
		bad += 1
		print("FAIL control: an asset each: frame %s, %d tiles in VRAM" % ("right" if drawn else "wrong", more))
	else:
		print("ok   control: with an asset each the frame is the same and VRAM has %d tiles" % more)
	print("map_pictures: %s" % ("failed" if bad else "passed"))
	return 1 if bad else 0


if __name__ == "__main__":
	sys.exit(main(sys.argv[1:]))
