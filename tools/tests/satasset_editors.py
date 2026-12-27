"""
    Name:         satasset_editors.py
    Description:  The test of satasset on the files of Tiled, LDtk and Aseprite (#691), which satasset_test.py runs. The
                  files are written by sdk/samples/editors/editor_files.py from pictures drawn here, and what satasset
                  makes of a file must be, value for value, what it makes of the PNG of the same picture, in every
                  picture format: each way Tiled stores a layer, its flips, sheets with margins, picture collections and
                  external tile sets; LDtk's layers, flips, offsets and separate level files; Aseprite's depths, layers,
                  groups, linked cels, opacity and z-index. Then the tables: objects, grids and animations, against the
                  values the files were written from. And what must fail, with the tile or the frame in the message.
    Version:      0.1.1
    Created:      24-12-2026
    Modified:     27-12-2026 (0.1.1: --map's layers and their files in the depfile, #1077); 24-12-2026
    Author:       Sebastian Toyos

    The reference is the pictures and values below, never satasset's output or source.
"""

import os
import random
import re
import sys

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "sdk", "samples", "editors"))
import editor_files as ed

CLEAR = (0, 0, 0, 0)
H, V, D = ed.FLIP_H, ed.FLIP_V, ed.FLIP_D
SIDE = 8
COLUMNS = 4


def solid(r, g, b):
	return (r << 3, g << 3, b << 3, 255)


def art(seed, side, colors=14):
	"""A tile with no symmetry, of its own few colours, and some transparent dots."""
	r = random.Random(seed)
	bank = [solid(r.randrange(32), r.randrange(32), r.randrange(32)) for _ in range(colors)]
	return [[CLEAR if r.random() < 0.15 else r.choice(bank) for _ in range(side)] for _ in range(side)]


def flipped(t, how):
	if how & D:
		t = [list(row) for row in zip(*t)]
	if how & H:
		t = [row[::-1] for row in t]
	return t[::-1] if how & V else t


def paint(rows, t, x0, y0):
	for y, row in enumerate(t):
		for x, dot in enumerate(row):
			if dot[3] and 0 <= y0 + y < len(rows) and 0 <= x0 + x < len(rows[0]):
				rows[y0 + y][x0 + x] = dot
	return rows


def blank(w, h):
	return [[CLEAR] * w for _ in range(h)]


def sheet(tiles, side, columns, margin=0, spacing=0):
	pitch = side + spacing
	rows = blank(2 * margin + columns * pitch - spacing, 2 * margin + -(-len(tiles) // columns) * pitch - spacing)
	for i, t in enumerate(tiles):
		paint(rows, t, margin + i % columns * pitch, margin + i // columns * pitch)
	return rows


def fields(text):
	"""A generated table's entries: a list of {field: its text}."""
	body = text[text.index("[", text.rindex("\nconst ")):]
	return [dict(re.findall(r"\.(\w+) = (\"(?:\\.|[^\"\\])*\"|[^,}]+)", entry)) for entry in re.split(r"\n\t\{", body)[1:]]


def check(run, tmp, write_png):
	fails = []
	folder = os.path.join(tmp, "editors")
	os.makedirs(os.path.join(folder, "sub"), exist_ok=True)
	at = lambda name: "editors/" + name

	def write(name, data):
		with open(os.path.join(folder, name), "wb") as f:
			f.write(data if isinstance(data, bytes) else ed.dump(data))

	def text(name):
		with open(os.path.join(folder, name), encoding="utf-8") as f:
			return f.read()

	def ran(name, r, code=0, holds=()):
		if r.returncode != code or any(h not in r.stderr for h in holds):
			fails.append("editors %s: exit %d, expected %d naming %s; stderr %r" % (name, r.returncode, code, holds, r.stderr))
			return False
		return True

	def convert(fmt, name, out, *options):
		return run(fmt, at(name), at(out + ".c"), at(out + ".h"), out, *options)

	def same(what, name, picture, formats, *options, png_options=()):
		"""name converts as the PNG of picture does, in each format; options are the file's, png_options both's."""
		write_png(os.path.join(folder, "want.png"), picture)
		for fmt in formats:
			extra = ("--frame", "%dx%d" % png_options) if fmt.startswith("sprite") and png_options else ()
			got = {}
			for source, more in ((name, options), ("want.png", extra)):
				if not ran("%s, %s" % (what, fmt), convert(fmt, source, "same", *more)):
					return
				got[source] = [text("same" + end).split("\n", 1)[1] for end in (".c", ".h")]
			if got[name] != got["want.png"]:
				fails.append("editors %s, %s: not what the PNG of it gives" % (what, fmt))

	TILE_FORMATS = ("rgb555", "tile4", "tile8", "pal8")

	# Tiled: the same map in each of its encodings, with every combination of flips, two layers and a hidden one.
	tiles = [art(n, SIDE, 6) for n in range(COLUMNS * 3)]
	page = sheet(tiles, SIDE, COLUMNS, 1, 2)
	write_png(os.path.join(folder, "tiles.png"), page)
	terrain = ed.tileset("terrain", "tiles.png", (SIDE, SIDE), (len(page[0]), len(page)), 1, 2, tiles=[
		dict(id=2, type="wall"), dict(id=5, type="deep water")])
	w, h = 9, 6
	r = random.Random(691)
	low = [(r.randrange(len(tiles)), r.choice((0, H, V, H | V, D, D | H, D | V, D | H | V))) for _ in range(w * h)]
	high = [(r.randrange(len(tiles)), H if r.random() < 0.5 else 0) if r.random() < 0.4 else None for _ in range(w * h)]
	def gids(cells, first=1):
		return [c[0] + first | c[1] if c else 0 for c in cells]
	def draw(*layers, side=SIDE, across=w, art_of=tiles):
		rows = blank(across * side, len(layers[0]) // across * side)
		for cells in layers:
			for i, c in enumerate(cells):
				if c:
					paint(rows, flipped(art_of[c[0]], c[1]), i % across * side, i // across * side)
		return rows
	both, first_layer = draw(low, high), draw(low)
	inner = dict(terrain, firstgid=1)
	for encoding, compression in (("", ""), ("base64", ""), ("base64", "zlib"), ("base64", "gzip")):
		pack = lambda name, cells, **more: ed.tile_layer(name, gids(cells), w, encoding, compression, **more)
		m = ed.tiled_map(w, h, (SIDE, SIDE), [inner], [pack("low", low), dict(type="group", name="over", visible=True, layers=[
			pack("high", high), pack("notes", low[::-1], visible=False)])])
		write("map.tmj", m)
		write("map.tmx", ed.tmx(m))
		what = "Tiled %s" % (" ".join((encoding, compression)).strip() or "csv")
		same(what, "map.tmj", both, TILE_FORMATS)
		same(what + " .tmx", "map.tmx", both, ("rgb555",))
		same(what + " one layer", "map.tmx", first_layer, ("rgb555", "tile4"), "--layer", "low")
	same("Tiled a hidden layer by its name", "map.tmj", draw(low[::-1]), ("rgb555",), "--layer", "over/notes")
	write("xml.tmx", ed.tmx(ed.tiled_map(w, h, (SIDE, SIDE), [inner], [ed.tile_layer("low", gids(low), w)]), True))
	same("Tiled XML tiles", "xml.tmx", first_layer, ("rgb555",))

	# --map (#1077): the layers of one file and a PNG over one set are what their pictures' PNGs give, each --layer its own.
	write_png(os.path.join(folder, "one.png"), first_layer)
	write_png(os.path.join(folder, "two.png"), draw(high))
	made = []
	for source, options in (("map.tmj", ("--layer", "low", "--map", "top", at("map.tmj"), "--layer", "high", "--map", "all",
			at("one.png"), "--depfile", at("maps.d"))),
			("one.png", ("--map", "top", at("two.png"), "--map", "all", at("one.png")))):
		if ran("--map with layers", convert("tile4", source, "maps", *options)):
			made.append([text("maps" + end).split("\n", 1)[1] for end in (".c", ".h")])
	if len(made) != 2 or made[0] != made[1] or "maps_top_map" not in made[0][0]:
		fails.append("editors --map: a file's layers aren't what their PNGs give")
	if os.path.exists(os.path.join(folder, "maps.d")) and at("map.tmj") not in text("maps.d"):
		fails.append("editors --map: the depfile hasn't the map's file")
	ran("--map: a PNG's layer", convert("tile4", "map.tmj", "x", "--map", "top", at("one.png"), "--layer", "low"), 2)

	# Two tile sets, both in files of their own, one of them a collection; a transparent colour.
	keyed = [[dot if dot[3] else solid(31, 0, 31) for dot in row] for row in sheet(tiles, SIDE, COLUMNS)]
	write_png(os.path.join(folder, "sub", "keyed.png"), keyed)
	odd = [art(100 + n, SIDE, 5) for n in range(3)]
	for n, t in enumerate(odd):
		write_png(os.path.join(folder, "sub", "odd%d.png" % n), t)
	write("sub/keyed.tsx", ed.tsx(ed.tileset("keyed", "keyed.png", (SIDE, SIDE), (len(keyed[0]), len(keyed)),
		transparentcolor="#f800f8")))
	write("sub/odd.tsj", dict(name="odd", type="tileset", tilewidth=SIDE, tileheight=SIDE, margin=0, spacing=0, columns=0,
		tilecount=3, tiles=[dict(id=2 * n, image="odd%d.png" % n, imagewidth=SIDE, imageheight=SIDE) for n in range(3)]))
	mixed = [(i * 5 % 12, 0) if i % 3 else (12 + i // 3 % 3, 0) for i in range(w * h)]
	mixed_gids = [c[0] + 1 if c[0] < 12 else 40 + 2 * (c[0] - 12) for c in mixed]
	write("mixed.tmx", ed.tmx(ed.tiled_map(w, h, (SIDE, SIDE), [dict(firstgid=1, source="sub/keyed.tsx"), dict(firstgid=40,
		source="sub/odd.tsj")], [ed.tile_layer("low", mixed_gids, w)])))
	same("Tiled external sets", "mixed.tmx", draw(mixed, art_of=tiles + odd), ("rgb555", "tile8"))
	ran("a depfile", convert("tile8", "mixed.tmx", "dep", "--depfile", at("dep.d")))
	made = text("dep.d").replace("\\\n", " ").split()
	if made[0] != "editors/dep.c:" or sorted(made[1:]) != sorted(at(n) for n in ("mixed.tmx", "sub/keyed.tsx",
			"sub/keyed.png", "sub/odd.tsj", "sub/odd0.png", "sub/odd1.png", "sub/odd2.png")):
		fails.append("editors depfile: %s" % made)

	# 16-dot cells.
	big = [art(200 + n, 16, 6) for n in range(4)]
	write_png(os.path.join(folder, "big.png"), sheet(big, 16, 2))
	cells = [(i % 4, (0, H, V, H | V)[i // 4 % 4]) for i in range(24)]
	write("big.tmj", ed.tiled_map(6, 4, (16, 16), [dict(ed.tileset("big", "big.png", (16, 16), (32, 32)), firstgid=1)],
		[ed.tile_layer("low", gids(cells), 6)]))
	write_png(os.path.join(folder, "want.png"), draw(cells, side=16, across=6, art_of=big))
	for name in ("big.tmj", "want.png"):
		ran("16-dot cells", convert("tile4", name, "cell_" + name[:3], "--cell", "16"))
	if text("cell_big.c").split("= {", 1)[1].replace("cell_big", "").replace("CELL_BIG", "") != text("cell_wan.c").split(
			"= {", 1)[1].replace("cell_wan", "").replace("CELL_WAN", ""):
		fails.append("editors 16-dot cells: not what the PNG of it gives")
	tiles_made = int(re.search(r"CELL_BIG_TILES (\d+)", text("cell_big.h")).group(1))
	if tiles_made != 4:
		fails.append("editors 16-dot cells: %d tiles, and the flips are the pattern name's: 4" % tiles_made)

	# Tiled's objects.
	everything = [
		ed.tiled_object(4, "start", "Hero", 10.4, 20.6, 16, 24, properties=[("speed", "float", -1.5), ("lives", "int", -3),
			("alive", "bool", True), ("motto", "string", "a \"b\"\\ \u00f1\nend??/"), ("tint", "color", "#80ff0010"),
			("friend", "object", 9), ("key", "file", "a/b.txt")]),
		ed.tiled_object(9, "door way", "Door", 100, 64, 32, 16, gid=(3 + 1) | H, rotation=0),
		ed.tiled_object(12, "", "", 5, 6, point=True),
		ed.tiled_object(13, "", "Door", 1, 2, 30, 40, ellipse=True, properties=[("lives", "int", 7)]),
		ed.tiled_object(14, "", "", 50, 60, polygon=[dict(x=0, y=0), dict(x=10.6, y=-4), dict(x=3, y=9)]),
		ed.tiled_object(15, "", "", 50, 60, polyline=[dict(x=0, y=0), dict(x=-7, y=0)]),
	]
	m = ed.tiled_map(w, h, (SIDE, SIDE), [inner], [ed.object_layer("things", everything[:4]), ed.object_layer("far", everything[4:],
		offsetx=2, offsety=-1)])
	write("objects.tmj", m)
	write("objects.tmx", ed.tmx(m))
	def objects_of(name, *options):
		if not ran("objects of " + name, convert("objects", name, "table", *options)):
			return [], "", ""
		return fields(text("table.c")), text("table.c"), text("table.h")
	table, source, header = objects_of("objects.tmj")
	table_xml, source_xml, _ = objects_of("objects.tmx")
	if source.split("\n")[1:] != source_xml.split("\n")[1:]:
		fails.append("editors objects: .tmx doesn't give what .tmj gives")
	want = [
		dict(x="10", y="21", width="16", height="24", tile="-1", type="TABLE_TYPE_HERO", layer="TABLE_LAYER_THINGS",
			shape="TABLE_SHAPE_BOX", name='"start"', prop_speed="(int32_t)-98304L", prop_lives="(int32_t)-3L",
			prop_alive="true", prop_motto='"a \\"b\\"\\\\ \\303\\261\\012end\\?\\?/"', prop_tint="0x887F".replace("887F", "%04X" % (
			0x8000 | (0x10 >> 3) << 10 | 0 << 5 | 31)), prop_friend="1", prop_key='"a/b.txt"'),
		# A tile object's place is its bottom left corner in the file.
		dict(x="100", y="48", width="32", height="16", tile="3", flip="1", type="TABLE_TYPE_DOOR", name='"door way"',
			prop_friend="-1", prop_motto='""', prop_alive="false", prop_lives="0"),
		dict(x="5", y="6", shape="TABLE_SHAPE_POINT", type="TABLE_TYPE_NONE"),
		dict(x="1", y="2", width="30", height="40", shape="TABLE_SHAPE_ELLIPSE", prop_lives="(int32_t)7L"),
		dict(x="52", y="59", shape="TABLE_SHAPE_POLYGON", point_count="3", points="_points + 0", layer="TABLE_LAYER_FAR"),
		dict(x="52", y="59", shape="TABLE_SHAPE_POLYLINE", point_count="2", points="_points + 3"),
	]
	for n, expected in enumerate(want):
		got = {k: table[n].get(k, "").strip() for k in expected} if n < len(table) else {}
		if got != expected:
			fails.append("editors object %d: %s, expected %s" % (n, got, expected))
	if re.findall(r"\t\{ (-?\d+), (-?\d+) \}", source) != [("0", "0"), ("11", "-4"), ("3", "9"), ("0", "0"), ("-7", "0")]:
		fails.append("editors objects: the points are wrong")
	for line in ("#define TABLE_COUNT 6", "#define TABLE_OBJECT_DOOR_WAY 1", "#define TABLE_TYPE_DOOR 2", "\tbool prop_alive;"):
		if line not in header:
			fails.append("editors objects: the header has no %r" % line)
	table, _, _ = objects_of("objects.tmj", "--layer", "far")
	if len(table) != 2:
		fails.append("editors objects of a layer: %d, expected 2" % len(table))

	# A tile layer as a grid: the tile's number in its set and one more, its classes the names.
	def grid_of(name, *options):
		if not ran("grid of " + name, convert("grid", name, "cells", *options)):
			return [], ""
		body = text("cells.c").split("= {", 1)[1]
		return [int(v) for v in re.findall(r"\d+", body)], text("cells.h")
	values, header = grid_of("map.tmj", "--layer", "high")
	if values != [c[0] + 1 if c else 0 for c in high] or "#define CELLS_VALUE_WALL 3\n#define CELLS_VALUE_DEEP_WATER 6" not in \
			header or "#define CELLS_WIDTH 9\n#define CELLS_HEIGHT 6\n#define CELLS_CELL 8" not in header:
		fails.append("editors grid of a Tiled layer")

	# LDtk: two levels, the second in its own file; flips, an offset, the order of the layers, IntGrid and entities.
	lw, lh = 5, 4
	area = (lw * 16, lh * 16)
	ground = [(i * 3 % 4, i % 4) for i in range(lw * lh)]
	over = [((i + 1) % 4, 0) if i % 3 == 0 else None for i in range(lw * lh)]
	numbers = [i % 3 for i in range(lw * lh)]
	kind = dict(__tilesetDefUid=10, __tilesetRelPath="big.png")
	layers = [
		ed.ldtk_layer("Things", "Entities", area, 16, 1, entityInstances=[
			ed.ldtk_entity("Mob", "aa", 40, 32, 16, 20, [("hp", "Int", 5), ("aim", "EntityRef", dict(entityIid="bb")),
				("path", "Array<Point>", [])], (0.5, 1)),
			ed.ldtk_entity("Coin", "bb", 8, 8, 8, 8, [("mode", "LocalEnum.Mode", "Slow"), ("rate", "Float", 0.25),
				("on", "Bool", None)])]),
		ed.ldtk_layer("Over", "Tiles", area, 16, 2, gridTiles=ed.ldtk_tiles(over, lw, 16, 2), __pxTotalOffsetX=4,
			__pxTotalOffsetY=-3, **kind),
		ed.ldtk_layer("Ground", "IntGrid", area, 16, 3, intGridCsv=numbers, autoLayerTiles=ed.ldtk_tiles(ground, lw, 16, 2),
			**kind),
	]
	one = ed.ldtk_level("One", area, layers)
	two = ed.ldtk_level("Two", area, layers[2:])
	write("sub/two.ldtkl", dict(two, layerInstances=[dict(layers[2], __tilesetRelPath="big.png")]))
	defs = ([(10, "big", "big.png", (32, 32), 16)], [(3, [(1, "wall"), (2, "slope")])], [("Boss", [("hp", "Int")]), ("Mob", [
		("hp", "Int"), ("aim", "EntityRef"), ("path", "Array<Point>")]), ("Coin", [("mode", "LocalEnum.Mode"), ("rate", "Float"),
		("on", "Bool")])], 16)
	write("game.ldtk", ed.ldtk([one, dict(two, layerInstances=None, externalRelPath="sub/two.ldtkl")], *defs))
	write("alone.ldtk", ed.ldtk([one], *defs))
	turn = lambda cells: [c and (c[0], (H if c[1] & 1 else 0) | (V if c[1] & 2 else 0)) for c in cells]
	below = draw(turn(ground), side=16, across=lw, art_of=big)
	whole = draw(turn(ground), side=16, across=lw, art_of=big)
	for i, c in enumerate(over):
		if c:
			paint(whole, big[c[0]], i % lw * 16 + 4, i // lw * 16 - 3)
	same("LDtk", "alone.ldtk", whole, TILE_FORMATS)
	same("LDtk a level", "game.ldtk", whole, ("rgb555",), "--level", "One")
	same("LDtk a level in its file", "game.ldtk", below, ("rgb555", "tile4"), "--level", "Two")
	same("LDtk a layer", "alone.ldtk", below, ("rgb555",), "--layer", "Ground")
	values, header = grid_of("alone.ldtk")
	if values != numbers or "#define CELLS_VALUE_WALL 1\n#define CELLS_VALUE_SLOPE 2" not in header:
		fails.append("editors grid of an LDtk level")
	table, _, header = objects_of("alone.ldtk")
	want = [dict(x="32", y="12", width="16", height="20", type="TABLE_TYPE_MOB", prop_hp="(int32_t)5L", prop_aim="1",
		prop_mode='""'), dict(x="8", y="8", type="TABLE_TYPE_COIN", prop_mode='"Slow"', prop_rate="(int32_t)16384L",
		prop_on="false", prop_aim="-1")]
	got = [{k: row.get(k, "").strip() for k in expected} for row, expected in zip(table, want)]
	if got != want or "#define TABLE_TYPE_BOSS 1\n#define TABLE_TYPE_MOB 2\n#define TABLE_TYPE_COIN 3" not in header:
		fails.append("editors LDtk entities: %s" % got)
	r = convert("objects", "alone.ldtk", "table")
	if "'path' isn't in the output" not in r.stdout:
		fails.append("editors LDtk: a field left out isn't said: %r" % r.stdout)
	table, _, _ = objects_of("objects.tmj")

	# Aseprite: RGB, grey and indexed; layers, a hidden one, a hidden group's, opacity, a linked cel, a cel past the
	# canvas, z-index and raw cels.
	aw, ah = 12, 10
	base, top = art(300, 12), art(301, 6)
	dots = lambda rows: bytes(v for row in rows for dot in row for v in dot)
	names = [ed.ase_layer("base"), ed.ase_layer("hidden", 0), ed.ase_layer("group", 0, ed.GROUP), ed.ase_layer("child", level=1),
		ed.ase_layer("top"), ed.ase_layer("reference", 1 | 64)]
	full = art(302, 12)
	frames = [
		(100, names + [ed.ase_cel(0, 0, 0, 12, 12, dots(base)), ed.ase_cel(1, 0, 0, 12, 12, dots(full)),
			ed.ase_cel(3, 0, 0, 12, 12, dots(full)), ed.ase_cel(4, -2, 5, 6, 6, dots(top), raw=True),
			ed.ase_cel(5, 0, 0, 12, 12, dots(full))]),
		(50, [ed.ase_link(0, 0), ed.ase_cel(4, 8, 2, 6, 6, dots(top))]),
		(50, [ed.ase_cel(0, 0, 0, 12, 12, dots(base), z=5), ed.ase_cel(4, 3, 3, 6, 6, dots(top))]),
	]
	write("rgb.ase", ed.ase(aw, ah, 32, frames))
	canvas = lambda *cels: [cel for cel in [blank(aw, ah)] for t, x, y in cels if paint(cel, t, x, y)][0]
	stack = canvas((base, 0, 0), (top, -2, 5)) + canvas((base, 0, 0), (top, 8, 2)) + canvas((top, 3, 3), (base, 0, 0))
	same("Aseprite RGB", "rgb.ase", stack, ("rgb555", "sprite16", "sprite8"), png_options=(aw, ah))

	gray = [[(v, v, v, 255) for v in (8 * (x + y) for x in range(8))] for y in range(8)]
	write("gray.ase", ed.ase(8, 8, 16, [(100, [ed.ase_layer("g"), ed.ase_cel(0, 0, 0, 8, 8, bytes(v for row in gray for dot in
		row for v in dot[2:]))])]))
	same("Aseprite grey", "gray.ase", gray, ("rgb555",))

	# 50.2% of one opaque layer over another: Aseprite's normal blend is the mean each channel's way, rounded.
	under, over_it = [[solid(x, y, 9) for x in range(8)] for y in range(8)], [[solid(31 - x, 3, y) for x in range(8)] for y in
		range(8)]
	mean = [[tuple(int(a[c] + (b[c] - a[c]) * 128 / 255 + 0.5) for c in range(3)) + (255,) for a, b in zip(*rows)]
		for rows in zip(under, over_it)]
	write("half.ase", ed.ase(8, 8, 32, [(100, [ed.ase_layer("a"), ed.ase_layer("b", opacity=128), ed.ase_cel(0, 0, 0, 8, 8,
		dots(under)), ed.ase_cel(1, 0, 0, 8, 8, dots(over_it))])]))
	data = bytearray(open(os.path.join(folder, "half.ase"), "rb").read())
	data[14] = 1
	write("half.ase", bytes(data))
	same("Aseprite opacity", "half.ase", mean, ("rgb555",))

	# The palette is the file's, in its order; the transparent index, 3 here, is 0 and 0 is 3.
	colors = [solid(n + 1, 2 * n, 31 - n) for n in range(16)]
	index = [[(x + y) % 16 for x in range(8)] for y in range(8)]
	def indexed(name, transparent, rows, *chunks, flags=1, palette=ed.ase_palette(colors)):
		write(name, ed.ase(8, 8, 8, [(100, [palette, ed.ase_layer("a", flags), ed.ase_cel(0, 0, 0, 8, 8, bytes(v for row in
			rows for v in row)), *chunks])], transparent, 16))
	for palette in (ed.ase_palette(colors), ed.ase_palette_old(colors)):
		indexed("index.ase", 3, index, palette=palette)
		if ran("an indexed sprite", convert("sprite4", "index.ase", "marks")):
			made = text("marks.c").split("= {")
			got = [int(v, 16) for v in re.findall(r"0x(\w+)", made[1])]
			swap = lambda v: {3: 0, 0: 3}.get(v, v)
			if got != [swap(row[x]) << 4 | swap(row[x + 1]) for row in index for x in range(0, 8, 2)]:
				fails.append("editors indexed: its dots aren't the file's numbers")
			word = lambda c: "0x%04X" % (0x8000 | c[2] >> 3 << 10 | c[1] >> 3 << 5 | c[0] >> 3)
			order = ["0x0000"] + [word(c) for c in colors[1:3]] + [word(colors[0])] + [word(c) for c in colors[4:]]
			if re.findall(r"0x\w+", made[2]) != order:
				fails.append("editors indexed: its palette isn't the file's")
	# A background has no transparent dots, so its colours are numbered anew, and it says so.
	indexed("floor.ase", 0, index, flags=1 | ed.BACKGROUND)
	r = convert("sprite8", "floor.ase", "floor8")
	if ran("an indexed background", r) and "isn't kept" not in r.stdout:
		fails.append("editors indexed background: not said: %r" % r.stdout)
	same("Aseprite background", "floor.ase", [[colors[v] for v in row] for row in index], ("rgb555", "sprite8"),
		png_options=(8, 8))

	# The tags: the frames, and when each ends at 60 and at 50 Hz, from the milliseconds.
	ms = [100, 33, 33, 34, 8, 500]
	tags = [("run", 0, 3, ed.FORWARD, 0), ("back", 0, 2, ed.REVERSE, 0), ("sway", 1, 4, ed.PINGPONG, 0),
		("bounce", 2, 4, ed.PINGPONG_REVERSE, 3), ("hit", 4, 5, ed.FORWARD, 2), ("one", 5, 5, ed.PINGPONG, 0)]
	order = dict(run=[0, 1, 2, 3], back=[2, 1, 0], sway=[1, 2, 3, 4, 3, 2], bounce=[4, 3, 2, 3, 4, 3, 2], hit=[4, 5, 4, 5],
		one=[5])
	write("tags.ase", ed.ase(8, 8, 32, [(t, [ed.ase_layer("a"), ed.ase_tags(tags)] if n == 0 else []) for n, t in enumerate(ms)]))
	for hz in (60, 50):
		if not ran("tags", convert("animation", "tags.ase", "tags", "--hz", str(hz))):
			continue
		source = text("tags.c")
		for n, (name, _, _, _, repeat) in enumerate(tags):
			steps = re.search(r"_steps_%d\[\d+\][^{]*\{(.*?)\n\};" % n, source, re.S).group(1)
			got = [tuple(map(int, s)) for s in re.findall(r"\.frame = (\d+), \.end = (\d+)", steps)]
			want, total, end = [], 0, 0
			for f in order[name]:
				total += ms[f]
				end = max(end + 1, int(total * hz / 1000 + 0.5))
				want.append((f, end))
			line = "[TAGS_%s] = { .first = 0, .count = %d, .loop = %s," % (name.upper(), len(want), "false" if repeat else "true")
			if got != want or line not in source:
				fails.append("editors tag %s at %d Hz: %s, expected %s" % (name, hz, got, want))
	write("untagged.ase", ed.ase(8, 8, 32, [(100, [])] * 2))
	if ran("no tags", convert("animation", "untagged.ase", "tags")) and "#define TAGS_ALL 0" not in text("tags.h"):
		fails.append("editors a sprite with no tags has no ALL")

	# What must fail, and what the message names. A tile of 17 colours, at column 3, row 1.
	many = [[solid(x * 4, y * 4, 5) if y * 8 + x < 17 else CLEAR for x in range(8)] for y in range(8)]
	write_png(os.path.join(folder, "many.png"), sheet(tiles[:5] + [many], SIDE, 3))
	crowd = dict(ed.tileset("crowd", "many.png", (SIDE, SIDE), (24, 16)), firstgid=1)
	cells = [0] * 8
	cells[7] = 6
	write("many.tmj", ed.tiled_map(4, 2, (SIDE, SIDE), [crowd], [ed.tile_layer("low", cells, 4)]))
	ran("17 colours in a 16-colour tile", convert("tile4", "many.tmj", "x"), 1, ("column 3, row 1", "tile 5 of 'crowd'"))
	ran("17 colours in a 256-colour tile (the control)", convert("tile8", "many.tmj", "x"))
	write_png(os.path.join(folder, "sixteen.png"), [[dot if (y * 8 + x) < 15 else CLEAR for x, dot in enumerate(row)] for y, row
		in enumerate(many)])
	ran("15 colours (the control)", convert("tile4", "sixteen.png", "x"))
	write_png(os.path.join(folder, "wide.png"), blank(24, 8) + many_row(many))
	ran("17 colours in a PNG", convert("tile4", "wide.png", "x"), 1, ("column 2, row 1",))
	write("crowd.ase", ed.ase(8, 8, 32, [(100, [ed.ase_layer("a")]), (100, [ed.ase_cel(0, 0, 0, 8, 8, dots(many))])]))
	ran("17 colours in a sprite", convert("sprite4", "crowd.ase", "x"), 1, ("from frame 1 on",))
	write("high.ase", ed.ase(8, 8, 8, [(100, [ed.ase_palette(colors * 2), ed.ase_layer("a")]), (100, []), (100, [ed.ase_cel(
		0, 0, 0, 1, 1, bytes([20]))])], 0, 32))
	ran("colour 20 of an indexed sprite", convert("sprite4", "high.ase", "x"), 1, ("frame 2", "colour 20"))
	ran("the same in 256 colours (the control)", convert("sprite8", "high.ase", "x"))

	# A plane.
	long_map = ed.tiled_map(130, 2, (SIDE, SIDE), [inner], [ed.tile_layer("low", [1] * 260, 130)])
	write("long.tmj", long_map)
	ran("a map larger than a plane", convert("tile4", "long.tmj", "x", "--plane", "2x1"), 1, ("column 128, row 0",))
	ran("the same with no plane (the control)", convert("tile4", "long.tmj", "x"))
	ran("a plane of 1x2, which the VDP2 hasn't", convert("tile4", "long.tmj", "x", "--plane", "1x2"), 2)

	# Cells that aren't the tiles'.
	small = [art(400 + n, 12, 4) for n in range(2)]
	write_png(os.path.join(folder, "small.png"), sheet(small, 12, 2))
	write("small.tmj", ed.tiled_map(4, 2, (12, 12), [dict(ed.tileset("small", "small.png", (12, 12), (24, 12)), firstgid=1)],
		[ed.tile_layer("low", [1, 2] * 4, 4)]))
	ran("12-dot tiles", convert("tile4", "small.tmj", "x"), 1, ("12x12 dots",))

	def refused(what, m, *holds, fmt="tile8", options=()):
		write("refused.tmj", m)
		ran(what, convert(fmt, "refused.tmj", "x", *options), 1, holds)
	plain = lambda **more: ed.tiled_map(2, 1, (SIDE, SIDE), [inner], [ed.tile_layer("low", [1, 2], 2)], **more)
	refused("an infinite map", plain(infinite=True), "infinite")
	refused("an isometric map", plain(orientation="isometric"), "isometric")
	refused("zstd", ed.tiled_map(2, 1, (SIDE, SIDE), [inner], [ed.tile_layer("low", [1, 2], 2, "base64", "zstd")]), "'low'", "zstd")
	refused("a tile past its set", ed.tiled_map(2, 1, (SIDE, SIDE), [inner], [ed.tile_layer("low", [1, 99], 2)]), "column 1, row 0")
	refused("a layer that isn't there", plain(), "'nope'", options=("--layer", "nope"))
	refused("a layer cut short", ed.tiled_map(2, 1, (SIDE, SIDE), [inner], [ed.tile_layer("low", [1], 1)]), "'low'")
	refused("no tile layer", ed.tiled_map(2, 1, (SIDE, SIDE), [inner], []), "no visible tile layer")
	refused("a property of two types", ed.tiled_map(2, 1, (SIDE, SIDE), [inner], [ed.object_layer("o", [ed.tiled_object(1, "a",
		"", 0, 0, properties=[("p", "int", 1)]), ed.tiled_object(2, "b", "", 0, 0, properties=[("p", "string", "")])])]), "'p'",
		"object 2", fmt="objects")
	refused("an object past 16 bits", ed.tiled_map(2, 1, (SIDE, SIDE), [inner], [ed.object_layer("o", [ed.tiled_object(1, "a",
		"", 40000, 0)])]), "'a'", "40000", fmt="objects")
	ran("two levels and no name", convert("tile4", "game.ldtk", "x"), 1, ("One, Two",))
	ran("a level that isn't there", convert("tile4", "game.ldtk", "x", "--level", "Three"), 1, ("'Three'", "One, Two"))
	write("blend.ase", ed.ase(8, 8, 32, [(100, [ed.ase_layer("glow", blend=1), ed.ase_cel(0, 0, 0, 1, 1, bytes(4))])]))
	ran("a blend mode", convert("rgb555", "blend.ase", "x"), 1, ("frame 0", "'glow'"))
	write("tilemap.ase", ed.ase(8, 8, 32, [(100, [ed.ase_layer("cells", kind=2), ed.ase_tilemap_cel(0)])]))
	ran("a tilemap layer", convert("rgb555", "tilemap.ase", "x"), 1, ("frame 0", "'cells'"))
	ran("a map's animation", convert("animation", "map.tmj", "x"), 1, ("Aseprite",))
	ran("a sprite's objects", convert("objects", "rgb.ase", "x"), 1, ("Tiled",))
	ran("a PNG's layer", convert("tile4", "sixteen.png", "x", "--layer", "low"), 2)

	# Damaged files are errors, never a crash: each file cut and with bytes changed.
	r = random.Random(1)
	for name in ("map.tmj", "map.tmx", "game.ldtk", "rgb.ase", "index.ase", "tags.ase"):
		whole_file = open(os.path.join(folder, name), "rb").read()
		for n in range(40):
			data = bytearray(whole_file)
			if n % 2:
				data = data[:r.randrange(len(data))]
			else:
				for _ in range(3):
					data[r.randrange(len(data))] = r.randrange(256)
			broken = "broken" + os.path.splitext(name)[1]
			write(broken, bytes(data))
			for fmt in ("rgb555", "animation" if name.endswith(".ase") else "objects"):
				code = convert(fmt, broken, "x", *(("--level", "One") if name == "game.ldtk" else ())).returncode
				if code not in (0, 1):
					fails.append("editors damaged %s, %d, %s: exit %d" % (name, n, fmt, code))
	return fails


def many_row(t):
	"""8 rows of 24 dots, t the last third."""
	return [[CLEAR] * 16 + list(row) for row in t]
