# Name:         make_assets.py
# Description:  Draws the editors sample's assets (#691) and writes them twice: as a Tiled map, an LDtk file and an
#               Aseprite sprite over their tile sheets (editor_files.py), and as the PNG of each layer, level and sheet of
#               frames, drawn here from the same values, not from those files. The art is ours, CC0 (sdk/ASSETS.md).
# Version:      0.1.0
# Created:      24-12-2026
# Modified:     24-12-2026
# Author:       Sebastian Toyos
#
#     py sdk/samples/editors/make_assets.py

import pathlib
import random

import editor_files as ed

HERE = pathlib.Path(__file__).resolve().parent
CLEAR = (0, 0, 0, 0)


def color(r, g, b):
	"""Five bits a channel, as RGB1555 has: the PNG's and the sheet's are the same word."""
	return (r << 3, g << 3, b << 3, 255)


def tile(side, dot):
	return [[dot(x, y) or CLEAR for x in range(side)] for y in range(side)]


def flip(t, how):
	"""How Tiled draws a tile: across the diagonal first, then left to right, then up to down."""
	if how & ed.FLIP_D:
		t = [list(row) for row in zip(*t)]
	if how & ed.FLIP_H:
		t = [row[::-1] for row in t]
	if how & ed.FLIP_V:
		t = t[::-1]
	return t


def picture(cells, width, side, tiles, base=None):
	"""cells: (tile, flips) or None, the rows one after another."""
	rows = base or [[CLEAR] * (width * side) for _ in range(len(cells) // width * side)]
	for i, cell in enumerate(cells):
		if cell:
			for y, row in enumerate(flip(tiles[cell[0]], cell[1])):
				for x, dot in enumerate(row):
					if dot[3]:
						rows[i // width * side + y][i % width * side + x] = dot
	return rows


def sheet(tiles, columns, side, margin=0, spacing=0):
	pitch = side + spacing
	rows = [[CLEAR] * (2 * margin + columns * pitch - spacing) for _ in range(
		2 * margin + (len(tiles) + columns - 1) // columns * pitch - spacing)]
	for i, t in enumerate(tiles):
		for y in range(side):
			for x in range(side):
				rows[margin + i // columns * pitch + y][margin + i % columns * pitch + x] = t[y][x]
	return rows


# The village: 8x8 tiles in Tiled, a sheet with a margin and a gap.

V, V_SIDE, V_COLUMNS, V_MARGIN, V_SPACING = {}, 8, 6, 1, 2
V_WIDTH, V_HEIGHT = 64, 28


def village_tiles():
	r = random.Random(691)
	grain = [[r.random() for _ in range(8)] for _ in range(8)]
	sky = [color(10 + n, 18 + n, 28) for n in range(4)]
	grass = [color(4, 14 + 2 * n, 5) for n in range(4)]
	dirt = [color(14 + n, 9 + n, 5) for n in range(4)]
	brick, mortar = [color(21 + n, 9 + n, 7) for n in range(3)], color(26, 23, 18)
	roof = [color(9 + 2 * n, 5 + n, 14 + n) for n in range(4)]
	made = [
		("sky", lambda x, y: sky[int(grain[y][x] > 0.96)]),
		("low_sky", lambda x, y: sky[2 + int(grain[y][x] > 0.9)]),
		("grass", lambda x, y: grass[min(3, 4 - y)] if y < 4 and (y > 0 or grain[0][x] > 0.4) else
			sky[2] if y == 0 else dirt[int(grain[y][x] * 4)]),
		("dirt", lambda x, y: dirt[int(grain[x][y] * 4)]),
		("brick", lambda x, y: mortar if y % 4 == 3 or (x + (y // 4) * 4) % 8 == 7 else brick[int(grain[y][x] * 3)]),
		("roof", lambda x, y: roof[(x + y) % 4] if x + y >= 7 else None),
		("roof_full", lambda x, y: roof[(x + y) % 4]),
		("window", lambda x, y: mortar if x in (0, 7) or y in (0, 7) else color(30, 28, 12) if (x + y) % 5 else
			color(31, 31, 22)),
		("leaf", lambda x, y: grass[int(grain[y][x] * 4)] if (x - 3.5) ** 2 + (y - 3.5) ** 2 < 19 else None),
		("trunk", lambda x, y: dirt[(x + y // 3) % 3] if 2 <= x <= 5 else None),
		("cloud", lambda x, y: color(29, 30, 31) if y > 7 - x - grain[0][x] * 2 else None),
		("cloud_full", lambda x, y: color(29, 30, 31)),
		("vine", lambda x, y: grass[3] if x == y or (y == 2 and x < 2) else grass[1] if x == y + 1 else None),
	]
	for n, (name, dot) in enumerate(made):
		V[name] = n
	return [tile(V_SIDE, dot) for _, dot in made]


def village_cells():
	ground, decor = [], []
	for y in range(V_HEIGHT):
		for x in range(V_WIDTH):
			top = 22 + (x // 11) % 2
			ground.append((V["sky"] if y < 12 else V["low_sky"] if y < top else V["grass"] if y == top else V["dirt"],
				ed.FLIP_H if y > top and (x * 7 + y) % 3 == 0 else 0))
			decor.append(None)
	def put(x, y, name, how=0):
		decor[y * V_WIDTH + x] = (V[name], how)
	for house in (4, 26, 44):
		floor = 22 + (house // 11) % 2
		for y in range(floor - 6, floor):
			for x in range(house, house + 9):
				put(x, y, "window" if y == floor - 4 and x - house in (2, 6) else "brick")
		for step in range(4):
			y = floor - 7 - step
			put(house + step, y, "roof")
			put(house + 8 - step, y, "roof", ed.FLIP_H)
			for x in range(house + step + 1, house + 8 - step):
				put(x, y, "roof_full")
		# A vine that turns: a tile across its diagonal, and with each flip.
		for n, how in enumerate((0, ed.FLIP_D, ed.FLIP_D | ed.FLIP_H, ed.FLIP_D | ed.FLIP_V,
				ed.FLIP_H | ed.FLIP_V | ed.FLIP_D)):
			put(house + n, floor - 1, "vine", how)
	for trunk in (17, 38, 57):
		floor = 22 + (trunk // 11) % 2
		for y in range(floor - 5, floor):
			put(trunk, y, "trunk")
		for y in range(floor - 9, floor - 5):
			for x in range(trunk - 2, trunk + 3):
				put(x, y, "leaf", ed.FLIP_V if x % 2 else 0)
	for cloud, y in ((10, 3), (32, 5), (50, 2)):
		put(cloud, y, "cloud")
		put(cloud + 4, y, "cloud", ed.FLIP_H)
		put(cloud, y + 1, "cloud", ed.FLIP_V)
		put(cloud + 4, y + 1, "cloud", ed.FLIP_H | ed.FLIP_V)
		for x in range(cloud + 1, cloud + 4):
			put(x, y, "cloud_full")
			put(x, y + 1, "cloud_full")
	return ground, decor


def village(folder):
	tiles = village_tiles()
	ground, decor = village_cells()
	page = sheet(tiles, V_COLUMNS, V_SIDE, V_MARGIN, V_SPACING)
	ed.png(folder / "village_tiles.png", page)

	tileset = ed.tileset("village", "village_tiles.png", (8, 8), (len(page[0]), len(page)), V_MARGIN, V_SPACING, tiles=[
		dict(id=V["grass"], type="ground"), dict(id=V["dirt"], type="dirt")])
	(folder / "village.tsj").write_bytes(ed.dump(tileset))
	def gids(cells):
		return [cell[0] + 1 | cell[1] if cell else 0 for cell in cells]
	coins = [ed.tiled_object(10 + n, "", "Coin", 100 + 26 * n, 130 - 8 * (n % 2), point=True, properties=[
		("tint", "color", "#ff%02xc810" % (0xF8 - 24 * n)), ("worth", "int", 10 * (n + 1))]) for n in range(5)]
	objects = [
		ed.tiled_object(1, "start", "Hero", 24, 100, 16, 16, properties=[("speed", "float", 1.25)]),
		ed.tiled_object(2, "guard", "Guard", 216, 60, 16, 16, properties=[("watches", "object", 1), ("asleep", "bool", False),
			("says", "string", "Halt! \"Who\" goes?")]),
		ed.tiled_object(3, "gate", "Zone", 184.0, 120.0, properties=[("tint", "color", "#ffff4040")], polygon=[
			dict(x=0, y=0), dict(x=16, y=8), dict(x=0, y=16)]),
	] + coins
	# The map as Tiled saves it by default (CSV), and the decor layer as Base64 with zlib.
	made = ed.tiled_map(V_WIDTH, V_HEIGHT, (8, 8), [dict(firstgid=1, source="village.tsj")], [
		ed.tile_layer("ground", gids(ground), V_WIDTH, id=1),
		ed.tile_layer("decor", gids(decor), V_WIDTH, "base64", "zlib", id=2),
		ed.object_layer("things", objects, id=3)])
	(folder / "village.tmj").write_bytes(ed.dump(made))
	ed.png(folder / "village_ground.png", picture(ground, V_WIDTH, V_SIDE, tiles))
	ed.png(folder / "village_decor.png", picture(decor, V_WIDTH, V_SIDE, tiles))


# The cave: 16x16 tiles in LDtk, 256 colours.

C, C_SIDE, C_COLUMNS = {}, 16, 4
C_WIDTH, C_HEIGHT = 20, 14


def cave_tiles():
	r = random.Random(1691)
	grain = [[r.random() for _ in range(16)] for _ in range(16)]
	def rock(x, y, light):
		return color(int(6 + light + grain[y][x] * 5), int(5 + light + grain[x][y] * 4), int(9 + light + grain[y][x] * 6))
	made = [
		("back", lambda x, y: color(2 + (x ^ y) // 6, 2, 4 + (x + y) // 10)),
		("rock", lambda x, y: rock(x, y, 0)),
		("floor", lambda x, y: rock(x, y, 8 - 2 * y) if y < 4 else rock(x, y, 0)),
		("edge", lambda x, y: rock(x, y, 6 - x) if x < 6 else rock(x, y, 0)),
		("lava", lambda x, y: color(31, int(8 + 16 * grain[y][x] * (16 - y) / 16), 2) if y > int(3 * grain[0][x]) else None),
		("crystal", lambda x, y: color(8 + y, 20 + x // 2, 31) if abs(x - 7.5) < y / 2 and y > 2 else None),
		("drip", lambda x, y: rock(x, y, 2) if abs(x - 7.5) < (14 - y) / 2 else None),
		("sign", lambda x, y: color(18, 12, 5) if 3 <= y <= 9 or 7 <= x <= 8 else None),
	]
	for n, (name, dot) in enumerate(made):
		C[name] = n
	return [tile(C_SIDE, dot) for _, dot in made]


# 1 a wall, 2 lava.
CAVE = """
11111111111111111111
11111111111111111111
11100000001111000011
10000000000110000001
10000000000000000001
10000000000000000001
10000000000000000001
11110000000000001111
10000000000000000001
10000000000000000001
10000001111100000001
11100000000000000111
11122221111111222111
11111111111111111111
""".split()


def cave_cells():
	def wall(x, y):
		return not (0 <= x < C_WIDTH and 0 <= y < C_HEIGHT) or CAVE[y][x] == "1"
	terrain, decor = [], []
	for y in range(C_HEIGHT):
		for x in range(C_WIDTH):
			cell = (C["back"], 0)
			if CAVE[y][x] == "2":
				cell = (C["lava"], x % 2)
			elif wall(x, y):
				cell = ((C["floor"], 0) if not wall(x, y - 1) else (C["edge"], 0) if not wall(x - 1, y) else
					(C["edge"], 1) if not wall(x + 1, y) else (C["rock"], (x + 2 * y) % 4))
			terrain.append(cell)
			decor.append(None)
	for x, y, name, how in ((4, 2, "drip", 0), (13, 4, "drip", 1), (16, 2, "drip", 0), (5, 9, "sign", 0), (14, 11, "crystal", 0),
			(9, 11, "crystal", 1), (10, 11, "crystal", 0), (2, 8, "crystal", 2)):
		decor[y * C_WIDTH + x] = (C[name], how)
	return terrain, decor


def cave(folder):
	tiles = cave_tiles()
	terrain, decor = cave_cells()
	page = sheet(tiles, C_COLUMNS, C_SIDE)
	size, area = (len(page[0]), len(page)), (C_WIDTH * C_SIDE, C_HEIGHT * C_SIDE)
	ed.png(folder / "cave_tiles.png", page)

	drawn = dict(__tilesetDefUid=10, __tilesetRelPath="cave_tiles.png")
	entities = [
		ed.ldtk_entity("Hero", "hero-1", 152, 160, 16, 16, [("jumps", "Int", 2)], (0.5, 1)),
		ed.ldtk_entity("Gem", "gem-1", 40, 104, 6, 6, [("tint", "Color", "#40F8F8"), ("near", "EntityRef", dict(
			entityIid="hero-1", layerIid="layer-1", levelIid="level-Cave", worldIid="world"))]),
		ed.ldtk_entity("Gem", "gem-2", 272, 104, 6, 6, [("tint", "Color", "#F840F8"), ("near", "EntityRef", None)]),
	]
	# The first layer is the one on top. The background's cells aren't in the IntGrid.
	layers = [
		ed.ldtk_layer("Things", "Entities", area, C_SIDE, 1, entityInstances=entities),
		ed.ldtk_layer("Decor", "Tiles", area, C_SIDE, 2, gridTiles=ed.ldtk_tiles(decor, C_WIDTH, C_SIDE, C_COLUMNS), **drawn),
		ed.ldtk_layer("Terrain", "IntGrid", area, C_SIDE, 3, intGridCsv=[int(c) for row in CAVE for c in row],
			autoLayerTiles=ed.ldtk_tiles(terrain, C_WIDTH, C_SIDE, C_COLUMNS), **drawn),
	]
	project = ed.ldtk([ed.ldtk_level("Cave", area, layers)], [(10, "cave", "cave_tiles.png", size, C_SIDE)],
		[(3, [(1, "wall"), (2, "lava")])], [("Hero", [("jumps", "Int")]), ("Gem", [("tint", "Color"),
		("near", "EntityRef")])], C_SIDE)
	(folder / "caves.ldtk").write_bytes(ed.dump(project))
	def tiled(cells):
		return [cell and (cell[0], (ed.FLIP_H if cell[1] & 1 else 0) | (ed.FLIP_V if cell[1] & 2 else 0)) for cell in cells]
	whole = picture(tiled(terrain), C_WIDTH, C_SIDE, tiles)
	ed.png(folder / "cave.png", picture(tiled(decor), C_WIDTH, C_SIDE, tiles, whole))


# The hero: 16x16, indexed, in two layers.

H_SIDE = 16
H_COLORS = [CLEAR, color(3, 3, 6), color(30, 22, 16), color(24, 6, 5), color(29, 12, 8), color(6, 8, 22), color(10, 14, 29),
	color(27, 26, 9), color(31, 31, 31)]
# Each frame's milliseconds, and how the body is: how much it drops, the legs' step, how far it is off the ground.
H_FRAMES = [(500, 0, 0, 0), (133, 1, 0, 0), (100, 0, 1, 0), (70, 0, 2, 1), (100, 0, 3, 0), (70, 0, 2, 1), (120, 2, 0, 0),
	(250, 0, 4, 4), (90, 1, 1, 0)]
H_TAGS = [("idle", 0, 1, ed.FORWARD, 0), ("walk", 2, 4, ed.PINGPONG, 0), ("jump", 6, 8, ed.FORWARD, 2)]


def hero_frame(drop, step, up):
	"""The body's dots and the cape's, as indices."""
	body, cape = [[0] * 16 for _ in range(16)], [[0] * 16 for _ in range(16)]
	def box(rows, x0, y0, x1, y1, c):
		for y in range(y0, y1 + 1):
			for x in range(x0, x1 + 1):
				if 0 <= y < 16 and 0 <= x < 16:
					rows[y][x] = c
	top = drop - up + 1
	box(body, 5, top, 10, top + 5, 2)
	box(body, 4, top, 10, top + 1, 1)
	box(body, 9, top + 3, 9, top + 3, 1)
	box(body, 5, top + 6, 10, top + 10, 5)
	box(body, 6, top + 7, 9, top + 7, 6)
	box(body, 5, top + 9, 10, top + 9, 7)
	legs = {0: (5, 9), 1: (4, 10), 2: (6, 8), 3: (5, 11), 4: (4, 9)}[step]
	for leg in legs:
		box(body, leg, top + 11, leg + 1, 14 - up, 1)
	box(cape, 3 - (step > 0), top + 6, 4, top + 9 + (step == 2), 3)
	box(cape, 3, top + 6, 4, top + 7, 4)
	return body, cape


def hero(folder):
	frames, pages = [], []
	for n, (ms, *pose) in enumerate(H_FRAMES):
		body, cape = hero_frame(*pose)
		chunks = []
		if n == 0:
			chunks = [ed.ase_palette(H_COLORS), ed.ase_layer("cape"), ed.ase_layer("body"), ed.ase_layer("sketch", 0),
				ed.ase_tags(H_TAGS)]
		same = [H_FRAMES[k][1:] for k in range(n)]
		for layer, dots in enumerate((cape, body)):
			# A frame as one before it is linked, as Aseprite's Link Cels does.
			chunks.append(ed.ase_link(layer, same.index(tuple(pose))) if tuple(pose) in same else
				ed.ase_cel(layer, 0, 0, 16, 16, bytes(v for row in dots for v in row)))
		chunks.append(ed.ase_cel(2, 3, 3, 4, 4, bytes([8] * 16)))
		frames.append((ms, chunks))
		pages += [[H_COLORS[body[y][x] or cape[y][x]] for x in range(16)] for y in range(16)]
	(folder / "hero.aseprite").write_bytes(ed.ase(H_SIDE, H_SIDE, 8, frames, 0, len(H_COLORS)))
	ed.png(folder / "hero.png", pages)
	# The control's: one dot of the first frame.
	pages[4][7] = H_COLORS[8]
	ed.png(folder / "hero_moved.png", pages)


def main():
	village(HERE)
	cave(HERE)
	hero(HERE)


if __name__ == "__main__":
	main()
