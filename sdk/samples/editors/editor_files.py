# Name:         editor_files.py
# Description:  Writes files of Tiled (.tmj, .tmx), LDtk (.ldtk) and Aseprite (.aseprite) from Python values (#691), by
#               the formats' public descriptions: Tiled's manual ("JSON Map Format", "TMX Map Format"), LDtk's "LDtk Json
#               structure" and Aseprite's docs/ase-file-specs.md. make_assets.py makes the editors sample's with it, and
#               tools/tests/satasset_editors.py the ones it tests satasset on. None of the three editors has opened a
#               file of these.
# Version:      0.1.0
# Created:      24-12-2026
# Modified:     24-12-2026
# Author:       Sebastian Toyos

import base64
import gzip
import json
import struct
import zlib
from xml.sax.saxutils import escape, quoteattr

# A global tile ID's flips.
FLIP_H, FLIP_V, FLIP_D = 0x80000000, 0x40000000, 0x20000000

# ase()'s constants, from the format's description.
VISIBLE, BACKGROUND = 1, 8
NORMAL, GROUP = 0, 1
FORWARD, REVERSE, PINGPONG, PINGPONG_REVERSE = range(4)


def png(path, rows):
	"""rows of (r, g, b, a) into a PNG."""
	raw = b"".join(b"\0" + b"".join(bytes(dot) for dot in row) for row in rows)
	def chunk(kind, data):
		return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data))
	header = struct.pack(">IIBBBBB", len(rows[0]), len(rows), 8, 6, 0, 0, 0)
	with open(path, "wb") as f:
		f.write(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", header) + chunk(b"IDAT", zlib.compress(raw, 9)) + chunk(b"IEND", b""))


# Tiled.

def tileset(name, image, tile, size, margin=0, spacing=0, **more):
	columns = (size[0] - 2 * margin + spacing) // (tile[0] + spacing)
	rows = (size[1] - 2 * margin + spacing) // (tile[1] + spacing)
	return dict(name=name, image=image, imagewidth=size[0], imageheight=size[1], tilewidth=tile[0], tileheight=tile[1],
		margin=margin, spacing=spacing, columns=columns, tilecount=columns * rows, type="tileset", version="1.10",
		tiledversion="1.10.2", **more)


def tile_layer(name, gids, width, encoding="", compression="", **more):
	"""gids: the rows one after another."""
	layer = dict(name=name, type="tilelayer", x=0, y=0, width=width, height=len(gids) // width, opacity=1, visible=True)
	if encoding == "base64":
		raw = b"".join(struct.pack("<I", gid) for gid in gids)
		pack = {"": bytes, "zlib": zlib.compress, "gzip": lambda d: gzip.compress(d, mtime=0), "zstd": bytes}[compression]
		layer.update(encoding=encoding, compression=compression, data=base64.b64encode(pack(raw)).decode())
	else:
		layer["data"] = list(gids)
	layer.update(more)
	return layer


def tiled_object(number, name, kind, x, y, w=0, h=0, properties=(), **more):
	"""properties: (name, type, value) each."""
	o = dict(id=number, name=name, type=kind, x=x, y=y, width=w, height=h, rotation=0, visible=True)
	if properties:
		o["properties"] = [dict(name=n, type=t, value=v) for n, t, v in properties]
	o.update(more)
	return o


def object_layer(name, objects, **more):
	return dict(name=name, type="objectgroup", draworder="topdown", x=0, y=0, opacity=1, visible=True, objects=objects,
		**more)


def tiled_map(width, height, tile, tilesets, layers, **more):
	m = dict(type="map", version="1.10", tiledversion="1.10.2", orientation="orthogonal", renderorder="right-down",
		compressionlevel=-1, infinite=False, width=width, height=height, tilewidth=tile[0], tileheight=tile[1],
		nextlayerid=len(layers) + 1, nextobjectid=100, tilesets=tilesets, layers=layers)
	m.update(more)
	return m


def dump(value):
	return (json.dumps(value, indent=1, ensure_ascii=False) + "\n").encode("utf-8")


def _attributes(d, names):
	return "".join(" %s=%s" % (n, quoteattr({True: "1", False: "0"}.get(d[n], str(d[n])) if isinstance(d[n], bool) else str(d[n])))
		for n in names if n in d)


def _tmx_properties(d):
	out = ""
	for p in d.get("properties", ()):
		value = ("true" if p["value"] else "false") if p["type"] == "bool" else str(p["value"])
		lead = "<property name=%s" % quoteattr(p["name"]) + ("" if p["type"] == "string" else " type=%s" % quoteattr(p["type"]))
		out += lead + (">%s</property>" % escape(value) if "\n" in value else " value=%s/>" % quoteattr(value))
	return "<properties>%s</properties>" % out if out else ""


def _tmx_set(t):
	if "source" in t:
		return "<tileset%s/>\n" % _attributes(t, ("firstgid", "source"))
	out = "<tileset%s>" % _attributes(t, ("firstgid", "name", "tilewidth", "tileheight", "spacing", "margin", "tilecount",
		"columns"))
	def image(d):
		return "<image source=%s%s width=\"%d\" height=\"%d\"/>" % (quoteattr(d["image"]), " trans=%s" % quoteattr(
			d["transparentcolor"].lstrip("#")) if "transparentcolor" in d else "", d["imagewidth"], d["imageheight"])
	if "image" in t:
		out += image(t)
	for tile in t.get("tiles", ()):
		out += "<tile%s>%s</tile>" % (_attributes(tile, ("id", "type")), image(tile) if "image" in tile else "")
	return out + "</tileset>\n"


def _tmx_layer(l, xml_tiles):
	names = ("name", "class", "visible", "opacity", "offsetx", "offsety", "tintcolor")
	if l["type"] == "group":
		return "<group%s>%s</group>\n" % (_attributes(l, names), "".join(_tmx_layer(c, xml_tiles) for c in l["layers"]))
	if l["type"] == "tilelayer":
		out = "<layer%s>" % _attributes(l, ("name", "width", "height") + names[1:])
		if "encoding" in l:
			packed = " compression=%s" % quoteattr(l["compression"]) if l["compression"] else ""
			out += "<data encoding=\"base64\"%s>\n   %s\n  </data>" % (packed, l["data"])
		elif xml_tiles:
			out += "<data>%s</data>" % "".join("<tile gid=\"%d\"/>" % g if g else "<tile/>" for g in l["data"])
		else:
			w = l["width"]
			rows = [",".join(map(str, l["data"][i:i + w])) for i in range(0, len(l["data"]), w)]
			out += "<data encoding=\"csv\">\n%s\n</data>" % ",\n".join(rows)
		return out + "</layer>\n"
	out = "<objectgroup%s>" % _attributes(l, names)
	for o in l["objects"]:
		out += "<object%s>" % _attributes(o, ("id", "name", "type", "gid", "x", "y", "width", "height", "rotation"))
		out += _tmx_properties(o)
		out += "<point/>" if o.get("point") else "<ellipse/>" if o.get("ellipse") else ""
		for shape in ("polygon", "polyline"):
			if shape in o:
				out += "<%s points=\"%s\"/>" % (shape, " ".join("%g,%g" % (p["x"], p["y"]) for p in o[shape]))
		if "text" in o:
			out += "<text wrap=\"1\">%s</text>" % escape(o["text"]["text"])
		out += "</object>"
	return out + "</objectgroup>\n"


def tmx(m, xml_tiles=False):
	"""The .tmx of a tiled_map()."""
	return ("<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<!-- a map -->\n<map%s>\n" % _attributes(m, ("version",
		"tiledversion", "orientation", "renderorder", "width", "height", "tilewidth", "tileheight", "infinite")) +
		_tmx_properties(m) + "".join(_tmx_set(t) for t in m["tilesets"]) +
		"".join(_tmx_layer(l, xml_tiles) for l in m["layers"]) + "</map>\n").encode("utf-8")


def tsx(t):
	return b"<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n" + _tmx_set(t).encode("utf-8")


# LDtk.

def ldtk_tiles(cells, width, side, columns):
	"""cells: (tile, flip) or None, the rows one after another; flip: 1 in X, 2 in Y."""
	return [dict(px=[i % width * side, i // width * side], src=[c[0] % columns * side, c[0] // columns * side], f=c[1],
		t=c[0], d=[i], a=1) for i, c in enumerate(cells) if c]


def ldtk_layer(name, kind, size, side, uid, **more):
	layer = {"__identifier": name, "__type": kind, "__cWid": size[0] // side, "__cHei": size[1] // side, "__gridSize": side,
		"__opacity": 1, "__pxTotalOffsetX": 0, "__pxTotalOffsetY": 0, "__tilesetDefUid": None, "__tilesetRelPath": None,
		"iid": "layer-%d" % uid, "levelId": 0, "layerDefUid": uid, "pxOffsetX": 0, "pxOffsetY": 0, "visible": True,
		"optionalRules": [], "intGridCsv": [], "autoLayerTiles": [], "seed": 1, "overrideTilesetUid": None,
		"gridTiles": [], "entityInstances": []}
	layer.update(more)
	return layer


def ldtk_entity(name, iid, x, y, w, h, fields=(), pivot=(0, 0)):
	"""fields: (name, type, value) each; (x, y) is the pivot's place."""
	return {"__identifier": name, "__grid": [0, 0], "__pivot": list(pivot), "__tags": [], "__tile": None,
		"__smartColor": "#94D9B3", "iid": iid, "width": w, "height": h, "defUid": 1, "px": [x, y], "fieldInstances": [
		{"__identifier": n, "__type": t, "__value": v, "__tile": None, "defUid": 2, "realEditorValues": []}
		for n, t, v in fields]}


def ldtk_level(name, size, layers, **more):
	level = {"identifier": name, "iid": "level-" + name, "uid": 0, "worldX": 0, "worldY": 0, "worldDepth": 0,
		"pxWid": size[0], "pxHei": size[1], "__bgColor": "#000000", "bgColor": None, "externalRelPath": None,
		"fieldInstances": [], "layerInstances": layers, "__neighbours": []}
	level.update(more)
	return level


def ldtk(levels, tilesets, values=(), entities=(), side=16):
	"""tilesets: (uid, name, picture, size, side); values: (IntGrid layer's uid, [(value, name)]); entities: (name,
	[(field, type)])."""
	return {"__header__": {"fileType": "LDtk Project JSON", "app": "LDtk", "appVersion": "1.5.3"}, "jsonVersion": "1.5.3",
		"iid": "project", "worldLayout": "Free", "defaultGridSize": side, "externalLevels": False, "defs": {
		"layers": [{"__type": "IntGrid", "identifier": "Terrain", "uid": uid, "gridSize": side, "intGridValues": [
			{"value": v, "identifier": n, "color": "#000000", "tile": None, "groupUid": 0} for v, n in names]}
			for uid, names in values],
		"entities": [{"identifier": n, "uid": 50 + i, "fieldDefs": [{"identifier": f, "__type": t} for f, t in fields]}
			for i, (n, fields) in enumerate(entities)],
		"tilesets": [{"identifier": n, "uid": uid, "relPath": path, "pxWid": size[0], "pxHei": size[1],
			"tileGridSize": s, "spacing": 0, "padding": 0, "__cWid": size[0] // s, "__cHei": size[1] // s}
			for uid, n, path, size, s in tilesets], "enums": [], "externalEnums": [], "levelFields": []},
		"levels": levels, "worlds": []}


# Aseprite.

def _string(text):
	data = text.encode("utf-8")
	return struct.pack("<H", len(data)) + data


def _chunk(kind, data):
	return struct.pack("<IH", len(data) + 6, kind) + data


def ase_layer(name, flags=VISIBLE, kind=NORMAL, level=0, blend=0, opacity=255):
	return _chunk(0x2004, struct.pack("<HHHHHHB3x", flags, kind, level, 0, 0, blend, opacity) + _string(name))


def ase_cel(layer, x, y, w, h, dots, opacity=255, z=0, raw=False):
	"""dots: the bytes of the w x h dots."""
	head = struct.pack("<HhhBHh5x", layer, x, y, opacity, 0 if raw else 2, z)
	return _chunk(0x2005, head + struct.pack("<HH", w, h) + (dots if raw else zlib.compress(dots, 9)))


def ase_link(layer, frame):
	return _chunk(0x2005, struct.pack("<HhhBHh5xH", layer, 0, 0, 255, 1, 0, frame))


def ase_tilemap_cel(layer):
	return _chunk(0x2005, struct.pack("<HhhBHh5x", layer, 0, 0, 255, 3, 0) + bytes(32))


def ase_palette(colors, first=0):
	"""colors: (r, g, b, a) each."""
	return _chunk(0x2019, struct.pack("<III8x", first + len(colors), first, first + len(colors) - 1) + b"".join(
		struct.pack("<H4B", 0, *c) for c in colors))


def ase_palette_old(colors):
	return _chunk(0x0004, struct.pack("<HBB", 1, 0, len(colors) & 0xFF) + b"".join(bytes(c[:3]) for c in colors))


def ase_tags(tags):
	"""tags: (name, from, to, direction, repeat) each."""
	return _chunk(0x2018, struct.pack("<H8x", len(tags)) + b"".join(struct.pack("<HHBH6x3Bx", first, last, direction,
		repeat, 0, 0, 0) + _string(name) for name, first, last, direction, repeat in tags))


def ase(width, height, depth, frames, transparent=0, colors=0):
	"""frames: (milliseconds, [chunks]) each."""
	body = b""
	for ms, chunks in frames:
		data = b"".join(chunks)
		body += struct.pack("<IHHH2xI", 16 + len(data), 0xF1FA, len(chunks), ms, len(chunks)) + data
	header = struct.pack("<IHHHHHIHIIB3xHBBhhHH", 128 + len(body), 0xA5E0, len(frames), width, height, depth, 1, 100, 0, 0,
		transparent, colors, 1, 1, 0, 0, 16, 16)
	return header.ljust(128, b"\0") + body
