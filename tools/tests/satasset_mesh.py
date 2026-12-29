"""
    Name:         satasset_mesh.py
    Description:  The test of satasset's mesh format (#85), which satasset_test.py runs: an independent
                  reader of a Wavefront OBJ model and its MTL materials, a writer of the .c, the .h and the
                  depfile satasset's `mesh` command must produce from them, and the cases: two models compared
                  byte for byte, every malformed input the format refuses, and the usage errors; the textured
                  faces (#140) through satasset_mesh_texture.py's reference; the glTF 2.0 input (#141) through
                  satasset_gltf.py; the sort types (#894) through satasset_mesh_sort.py; the light (#957)
                  through satasset_mesh_light.py; the levels of detail (#1015) through satasset_mesh_levels.py; the models
                  animated by their points and COLLADA (#1047) through satasset_mesh_frames.py; the models
                  seen from a fixed side (#1048) through satasset_mesh_view.py, what a model costs (#1050) through
                  satasset_mesh_cost.py, and its sheet of pictures (#1051) through satasset_mesh_sheet.py; the characters
                  drawn for a model's textured faces (#699) through satasset_mesh_bake.py.
    Version:      0.15.0
    Created:      21-11-2026
    Modified:     29-12-2026 (0.15.0: the characters --bake draws, satasset_mesh_bake.py, #699);
                  27-12-2026 (0.14.0: the sheet of pictures, satasset_mesh_sheet.py, #1051);
                  27-12-2026 (0.13.0: what a model costs, satasset_mesh_cost.py, #1050);
                  27-12-2026 (0.12.0: the models seen from a fixed side, satasset_mesh_view.py, #1048)
                  26-12-2026 (0.11.0: the animated models and COLLADA, satasset_mesh_frames.py, #1047)
                  24-12-2026 (0.10.0: the levels of detail, satasset_mesh_levels.py, #1015)
                  24-12-2026 (0.9.0: the light a model carries, satasset_mesh_light.py, #957)
                  24-12-2026 (0.8.0: the cases without --optimize, and satasset_mesh_optimize.py's, #699)
                  24-12-2026 (0.7.0: the colour modes, satasset_mesh_colors.py, #704)
                  24-12-2026 (0.6.0: the mesh's bounding sphere, #870)
                  21-12-2026 (0.5.0: each face's normal, in whole numbers, and the other winding's control, #618)
                  18-12-2026 (0.4.0: each face's material and expected_files's sorts, for the sort types, #894)
    Author:       Sebastian Toyos

    The reference is this module's own reader and writer, from the spec (model.c's header comment and the
    brief), never satasset's output or its source: satasset is checked against it, not the other way round.
"""

import math
import os
import re

# model.c's header: fix16 of a value v is s = v * 65536.0 rounded, refused unless -32768.0 <= v < 32768.0,
# and refused again when the rounded value reaches 32768 * 65536, one past what fix16 (gamemath's fix16_t,
# 16 integer and 16 fraction bits) holds.
FIX16_SCALE = 65536
FIX16_RANGE = 32768.0
FIX16_LIMIT = 32768 * 65536

# model.c's header: a Kd channel becomes c8 = floor(c * 255.0 + 0.5), c5 = c8 >> 3, and the palette word
# is 0x8000 | b5 << 10 | g5 << 5 | r5: the MSB marks an RGB code (VDP1 User's Manual ST-013-R3, Mode 5, p. 91).
COLOR_SCALE = 255.0
COLOR_DROP = 3
COLOR_OPAQUE = 0x8000
COLOR_BLUE_SHIFT = 10
COLOR_GREEN_SHIFT = 5

# model.c's header: a face before any usemtl, or of a material with no Kd, is drawn in 0xFFFF.
NO_COLOR = 0xFFFF

# model.c: one attribute a face, a VDP1 polygon in its material's colour: CMDCTRL jump assign and the polygon
# command (ST-013-R3 p. 143, Table 6.1 p. 71), CMDPMOD ECD and SPD set, colour mode 000, replace (p. 126, p. 89);
# no texture and no Gouraud table, so both slots 0.
CONTROL_RAW = 0x1004
DRAW_MODE_RAW = 0x00C0
TEXTURE_SLOT = 0
SHADING_SLOT = 0

# VDP1 VRAM's size (ST-013-R3 Figure 2.1, p. 18: 000000-07FFFFH, 4 Mbit): the most characters a model takes.
VDP1_VRAM_SIZE = 0x80000

# The characters' words on a line of the C file: satasset's arrays' (satasset.c VALUES_PER_LINE).
CHARACTER_WORDS_PER_LINE = 8

# model.c's header: a face neither --sort nor --sort-material names is sorted by the centre (#894).
SORT_DEFAULT = "SORT_TYPE_CENTER"

# model.c's header: the MTL statements that carry nothing the VDP1 can take, read past.
MTL_SKIPPED = ("Ka", "Ks", "Ke", "Ns", "Ni", "d", "Tr", "Tf", "illum")

# model.c's header: an index is 1-based among those read so far, or negative counting back from the last.
INT_RE = re.compile(r"^-?[0-9]+$")


class Refused(Exception):
	"""The input is one satasset must refuse with exit 1."""


# The textured faces' reference imports Refused from here, so it comes after it.
import satasset_mesh_texture  # noqa: E402
import satasset_gltf  # noqa: E402


def _read_text(path):
	"""Reads a file as text with universal line ends, or Refused (model.c's header: a file that cannot be read)."""
	try:
		with open(path, "r", encoding="utf-8", newline=None) as handle:
			return handle.read()
	except (OSError, UnicodeDecodeError):
		raise Refused("cannot read %s" % path)


def _number(text, lineno):
	"""model.c's header: a number is a float() that is finite, else Refused."""
	try:
		value = float(text)
	except ValueError:
		raise Refused("line %d: not a number: %r" % (lineno, text))
	if not math.isfinite(value):
		raise Refused("line %d: not a finite number: %r" % (lineno, text))
	return value


def _fix16(value):
	"""model.c's header: fix16 of a value v, refused outside [-32768.0, 32768.0), rounded half away from zero."""
	if not -FIX16_RANGE <= value < FIX16_RANGE:
		raise Refused("fix16 out of range: %r" % value)
	scaled = value * FIX16_SCALE
	if scaled >= 0.0:
		rounded = math.floor(scaled + 0.5)
	else:
		rounded = -math.floor(-scaled + 0.5)
	if rounded >= FIX16_LIMIT:
		raise Refused("fix16 overflows: %r" % value)
	return int(rounded)


def _normalize(x, y, z):
	"""model.c's header: a vn divided by length = sqrt(x * x + y * y + z * z), refused when the length is zero."""
	length = math.sqrt(x * x + y * y + z * z)
	if not length > 0.0:
		raise Refused("a zero-length normal")
	return (_fix16(x / length), _fix16(y / length), _fix16(z / length))


def polygon_normal(a, b, c, d):
	"""model.c's header: (C - A) x (D - B) of four points in fix16, one long and each component to the nearest fix16
	step, in whole numbers from end to end: the step r nearest to FIX16_SCALE * |n| / sqrt(s) is the last one with
	(2r - 1) ** 2 * s <= (2 * FIX16_SCALE * n) ** 2. All zeros for a face with no area."""
	ux, uy, uz = (c[k] - a[k] for k in range(3))
	vx, vy, vz = (d[k] - b[k] for k in range(3))
	cross = (uy * vz - uz * vy, uz * vx - ux * vz, ux * vy - uy * vx)
	square = sum(n * n for n in cross)
	if square == 0:
		return (0, 0, 0)
	normal = []
	for n in cross:
		twice = math.isqrt((2 * FIX16_SCALE * n) ** 2 // square)
		step = (twice + 1) // 2
		normal.append(-step if n < 0 else step)
	return tuple(normal)


def bound(points):
	"""model.c's header: the sphere round points in fix16, (x, y, z, radius): the box's centre, the least plus half the
	way to the most rounded down, and the farthest point's distance rounded up, and a step; all zeros when the radius
	is past fix16."""
	least = [min(p[k] for p in points) for k in range(3)]
	most = [max(p[k] for p in points) for k in range(3)]
	center = [a + (b - a) // 2 for a, b in zip(least, most)]
	square = max(sum((p[k] - center[k]) ** 2 for k in range(3)) for p in points)
	radius = math.isqrt(square - 1) + 1 if square > 0 else 0
	return (*center, radius + 1) if radius + 1 < FIX16_LIMIT else (0, 0, 0, 0)


def _color(r, g, b):
	"""model.c's header: a Kd's three channels into the VDP1 palette word."""
	red = math.floor(r * COLOR_SCALE + 0.5) >> COLOR_DROP
	green = math.floor(g * COLOR_SCALE + 0.5) >> COLOR_DROP
	blue = math.floor(b * COLOR_SCALE + 0.5) >> COLOR_DROP
	return COLOR_OPAQUE | (blue << COLOR_BLUE_SHIFT) | (green << COLOR_GREEN_SHIFT) | red


def _index(text, count, lineno):
	"""model.c's header: an index, 1-based among those read so far or negative from the last; 0 or past is refused."""
	if not INT_RE.match(text):
		raise Refused("line %d: not an index: %r" % (lineno, text))
	value = int(text)
	if value > 0:
		if value > count:
			raise Refused("line %d: index %d past the %d read" % (lineno, value, count))
		return value - 1
	if value < 0:
		if -value > count:
			raise Refused("line %d: index %d past the %d read" % (lineno, value, count))
		return count + value
	raise Refused("line %d: index 0" % lineno)


def _corner(text, vertex_count, coord_count, normal_count, lineno):
	"""model.c's header: a corner is v, v/vt, v//vn or v/vt/vn: (vertex, normal or None, vt or None)."""
	parts = text.split("/")
	if len(parts) == 1:
		return _index(parts[0], vertex_count, lineno), None, None
	if len(parts) == 2:
		vertex = _index(parts[0], vertex_count, lineno)
		return vertex, None, _index(parts[1], coord_count, lineno)
	if len(parts) == 3:
		vertex = _index(parts[0], vertex_count, lineno)
		coord = _index(parts[1], coord_count, lineno) if parts[1] != "" else None
		return vertex, _index(parts[2], normal_count, lineno), coord
	raise Refused("line %d: not a corner: %r" % (lineno, text))


def _dirname(path):
	"""model.c's header: an OBJ path's text up to and including its last / or \\, empty when it has none."""
	index = max(path.rfind("/"), path.rfind("\\"))
	return path[:index + 1] if index >= 0 else ""


def _resolve(base, name):
	"""model.c's header: a name at / or \\, or with : as its second character, is taken as is, else beside the OBJ."""
	if name.startswith("/") or name.startswith("\\"):
		return name
	if len(name) >= 2 and name[1] == ":":
		return name
	return base + name


def _basename(path):
	"""model.c's header: a file name without its folder, the text after the last / or \\."""
	index = max(path.rfind("/"), path.rfind("\\"))
	return path[index + 1:]


def _read_mtl(path, materials):
	"""Reads one MTL file into materials (name -> [palette word, its map_Kd's path or None]); model.c's header
	gives the statements. Returns the map_Kd paths in the order the file names them."""
	text = _read_text(path)
	base = _dirname(path)
	maps = []
	current = None
	for lineno, raw in enumerate(text.split("\n"), 1):
		line = raw.split("#", 1)[0]
		fields = line.split()
		if not fields:
			continue
		keyword = fields[0]
		if keyword == "newmtl":
			if len(fields) < 2:
				raise Refused("line %d: newmtl names no material" % lineno)
			current = fields[1]
			materials[current] = [NO_COLOR, None]
		elif keyword == "Kd":
			if current is None:
				raise Refused("line %d: Kd before any newmtl" % lineno)
			if len(fields) != 4:
				raise Refused("line %d: Kd takes three numbers" % lineno)
			channels = [_number(field, lineno) for field in fields[1:]]
			for channel in channels:
				if not 0.0 <= channel <= 1.0:
					raise Refused("line %d: a Kd channel is not 0 to 1" % lineno)
			materials[current][0] = _color(channels[0], channels[1], channels[2])
		elif keyword == "map_Kd":
			if current is None:
				raise Refused("line %d: map_Kd before any newmtl" % lineno)
			if len(fields) != 2 or fields[1].startswith("-"):
				raise Refused("line %d: map_Kd takes one file name and no options" % lineno)
			materials[current][1] = _resolve(base, fields[1])
			maps.append(materials[current][1])
		elif keyword in MTL_SKIPPED:
			continue
		else:
			raise Refused("line %d: not an MTL statement: %s" % (lineno, keyword))
	return maps


def read_model(obj_path, pictures=None):
	"""Reads the OBJ at obj_path and returns its points, normals, polygons, attributes, characters and deps,
	or Refused. pictures: {path: rows of (r, g, b, a), the top row first}, the map_Kd pictures this test
	wrote (normalized paths); one a material names that is not there cannot be read."""
	pictures = {os.path.normpath(k): v for k, v in (pictures or {}).items()}
	text = _read_text(obj_path)
	base = _dirname(obj_path)
	deps = [obj_path]
	materials = {}
	vertices = []
	normals = []
	coords = []
	points = []
	point_index = {}
	polygons = []
	attributes = []
	textured = []
	characters = []
	has_normal = False
	has_plain = False
	current = [NO_COLOR, None]
	# Each face's material's name, None before any usemtl: what --sort-material picks a face's sort type by.
	current_name = None
	face_materials = []

	for lineno, raw in enumerate(text.split("\n"), 1):
		line = raw.split("#", 1)[0]
		fields = line.split()
		if not fields:
			continue
		keyword = fields[0]
		if keyword == "v":
			if len(fields) != 4:
				raise Refused("line %d: v takes three numbers" % lineno)
			vertices.append(tuple(_number(field, lineno) for field in fields[1:]))
		elif keyword == "vn":
			if len(fields) != 4:
				raise Refused("line %d: vn takes three numbers" % lineno)
			normals.append(tuple(_number(field, lineno) for field in fields[1:]))
		elif keyword == "vt":
			# model.c's header: vt u [v [w]], v 0 when not given, w read past.
			if not 2 <= len(fields) <= 4:
				raise Refused("line %d: vt takes one to three numbers" % lineno)
			numbers = [_number(field, lineno) for field in fields[1:]]
			coords.append((numbers[0], numbers[1] if len(numbers) > 1 else 0.0))
		elif keyword in ("o", "g", "s"):
			continue
		elif keyword == "f":
			corners = fields[1:]
			if len(corners) not in (3, 4):
				raise Refused("line %d: f takes three or four corners" % lineno)
			face = []
			uvs = []
			for corner in corners:
				vertex, normal, coord = _corner(corner, len(vertices), len(coords), len(normals), lineno)
				uvs.append(None if coord is None else coords[coord])
				if normal is None:
					has_plain = True
				else:
					has_normal = True
				face.append((vertex, normal))
			polygon = []
			for key in face:
				if key not in point_index:
					point_index[key] = len(points)
					points.append(key)
				polygon.append(point_index[key])
			if len(polygon) == 3:
				polygon.append(polygon[2])
			polygon = tuple(polygon)
			if current[1] is None:
				attributes.append((CONTROL_RAW, DRAW_MODE_RAW, current[0], TEXTURE_SLOT))
				textured.append(False)
			else:
				if len(corners) == 3:
					raise Refused("line %d: a textured triangle" % lineno)
				if None in uvs:
					raise Refused("line %d: a textured face with a corner without vt" % lineno)
				rows = pictures.get(os.path.normpath(current[1]))
				if rows is None:
					raise Refused("line %d: cannot read %s" % (lineno, current[1]))
				turn, flip, rect = satasset_mesh_texture.texture_face(uvs, len(rows[0]), len(rows))
				polygon = satasset_mesh_texture.turn_corners(polygon, turn)
				key = (os.path.normpath(current[1]), rect)
				if key not in characters:
					characters.append(key)
				attributes.append((satasset_mesh_texture.ctrl_of(flip), satasset_mesh_texture.PMOD_TEXTURED,
					satasset_mesh_texture.COLR_TEXTURED, characters.index(key)))
				textured.append(True)
			polygons.append(polygon)
			face_materials.append(current_name)
		elif keyword == "mtllib":
			if len(fields) < 2:
				raise Refused("line %d: mtllib names no file" % lineno)
			for name in fields[1:]:
				path = _resolve(base, name)
				maps = _read_mtl(path, materials)
				deps.append(path)
				# model.c's header: the pictures go in the depfile after their MTL, each once.
				for picture in maps:
					if picture not in deps:
						if os.path.normpath(picture) not in pictures:
							raise Refused("line %d: cannot read %s" % (lineno, picture))
						deps.append(picture)
		elif keyword == "usemtl":
			if len(fields) < 2:
				raise Refused("line %d: usemtl names no material" % lineno)
			name = fields[1]
			if name not in materials:
				raise Refused("line %d: no material named %s" % (lineno, name))
			current = materials[name]
			current_name = name
		else:
			raise Refused("line %d: not an OBJ statement: %s" % (lineno, keyword))

	if not polygons:
		raise Refused("no faces")
	# model.c's header: the characters must fit in VDP1 VRAM (ST-013-R3 Figure 2.1: 000000-07FFFFH, 4 Mbit).
	size = sum(len(satasset_mesh_texture.character_words(pictures[path], *rect)) * 2 for path, rect in characters)
	if size > VDP1_VRAM_SIZE:
		raise Refused("the characters take %d bytes, more than VDP1 VRAM" % size)
	if has_normal and has_plain:
		raise Refused("some corners name a normal and some do not")

	point_coords = []
	for vertex, normal in points:
		point_coords.append(tuple(_fix16(value) for value in vertices[vertex]))

	if has_normal:
		normal_coords = [_normalize(*normals[normal]) for vertex, normal in points]
	else:
		normal_coords = None

	return {
		"points": point_coords,
		"normals": normal_coords,
		"polygons": polygons,
		"attributes": attributes,
		"textured": textured,
		"characters": [(pictures[path], rect) for path, rect in characters],
		"deps": deps,
		"face_materials": face_materials,
	}


def _make_escape(path):
	"""model.c's header: the make escaping the depfile uses, each \\ to /, a space or # escaped, $ doubled."""
	text = path.replace("\\", "/")
	text = text.replace(" ", "\\ ")
	text = text.replace("#", "\\#")
	text = text.replace("$", "$$")
	return text


def expected_files(model, obj_arg, out_c_arg, out_h_arg, symbol, sorts=None):
	"""The .c, the .h and the depfile satasset writes for model, byte for byte (model.c's header gives their shape).
	sorts: each face's sort type's name (satasset_mesh_sort.face_sorts); None, every face SORT_TYPE_CENTER, the
	format's default."""
	upper = symbol.upper()
	obj_name = _basename(obj_arg)
	header_name = _basename(out_h_arg)
	points = model["points"]
	normals = model["normals"]
	polygons = model["polygons"]
	attributes = model["attributes"]
	characters = model["characters"]

	c = []
	c.append("/* Generated by satasset from %s (mesh): the build writes it again, do not edit. */" % obj_name)
	c.append('#include "%s"' % header_name)
	c.append("")
	c.append("/* More points than libmic3d transforms in a render call (CONFIG_MIC3D_POINTS_COUNT) fail here. */")
	c.append("static_assert(%s_POINTS <= CONFIG_MIC3D_POINTS_COUNT);" % upper)
	c.append("")
	c.append("const fix16_vec3_t %s_points[%s_POINTS] __attribute__((aligned(4))) = {" % (symbol, upper))
	for point in points:
		c.append("\t{ %d, %d, %d }," % point)
	c.append("};")
	if normals is not None:
		c.append("")
		c.append("const fix16_vec3_t %s_normals[%s_POINTS] __attribute__((aligned(4))) = {" % (symbol, upper))
		for normal in normals:
			c.append("\t{ %d, %d, %d }," % normal)
		c.append("};")
	c.append("")
	c.append("const polygon_t %s_polygons[%s_POLYGONS] __attribute__((aligned(4))) = {" % (symbol, upper))
	if sorts is None:
		sorts = [SORT_DEFAULT] * len(polygons)
	for polygon, textured, sort in zip(polygons, model["textured"], sorts):
		c.append("\t{ .flags = { .sort_type = %s, .plane_type = PLANE_TYPE_SINGLE, .use_texture = %s }, .indices = { .p = { %d, %d, %d, %d } } }," % ((sort, "true" if textured else "false") + polygon))
	c.append("};")
	c.append("")
	c.append("const fix16_vec3_t %s_polygon_normals[%s_POLYGONS] __attribute__((aligned(4))) = {" % (symbol, upper))
	for polygon in polygons:
		c.append("\t{ %d, %d, %d }," % polygon_normal(*(points[p] for p in polygon)))
	c.append("};")
	c.append("")
	c.append("const attribute_t %s_attributes[%s_POLYGONS] __attribute__((aligned(4))) = {" % (symbol, upper))
	for ctrl, pmod, colr, slot in attributes:
		c.append("\t{ .control = { .raw = 0x%04X }, .draw_mode = { .raw = 0x%04X }, .palette_data = { .raw = 0x%04X }, .texture_slot = %d, .shading_slot = %d }," % (ctrl, pmod, colr, slot, SHADING_SLOT))
	c.append("};")
	c.append("")
	c.append("const mesh_t %s = {" % symbol)
	c.append("\t.points = %s_points," % symbol)
	c.append("\t.points_count = %s_POINTS," % upper)
	c.append("\t.normals = %s," % ("%s_normals" % symbol if normals is not None else "NULL"))
	c.append("\t.polygons = %s_polygons," % symbol)
	c.append("\t.polygon_normals = %s_polygon_normals," % symbol)
	c.append("\t.attributes = %s_attributes," % symbol)
	c.append("\t.polygons_count = %s_POLYGONS," % upper)
	c.append("\t.bound = { .center = { %d, %d, %d }, .radius = %d }," % bound(points))
	c.append("};")
	# model.c's header: the characters, then their textures, only when a face is textured.
	words = []
	entries = []
	for rows, (x0, y0, w, h) in characters:
		entries.append(satasset_mesh_texture.texture_entry(len(words), w, h))
		words += satasset_mesh_texture.character_words(rows, x0, y0, w, h)
	if characters:
		c.append("")
		c.append("const uint16_t %s_characters[%s_CHARACTERS_SIZE / 2] __attribute__((aligned(4))) = {" % (symbol, upper))
		for i in range(0, len(words), CHARACTER_WORDS_PER_LINE):
			c.append("\t" + ", ".join("0x%04X" % w for w in words[i:i + CHARACTER_WORDS_PER_LINE]) + ",")
		c.append("};")
		c.append("")
		c.append("texture_t %s_textures[%s_TEXTURES] = {" % (symbol, upper))
		for index, size in entries:
			c.append("\t{ .vram_index = 0x%04X, .size = 0x%04X }," % (index, size))
		c.append("};")
	c_text = "\n".join(c) + "\n"

	h = []
	h.append("/* Generated by satasset from %s (mesh): the build writes it again, do not edit. */" % obj_name)
	h.append("#ifndef SATASSET_%s_H" % upper)
	h.append("#define SATASSET_%s_H" % upper)
	h.append("")
	h.append("#include <mic3d.h>")
	h.append("")
	h.append("#define %s_POINTS %d" % (upper, len(points)))
	h.append("#define %s_POLYGONS %d" % (upper, len(polygons)))
	h.append("")
	h.append("extern const fix16_vec3_t %s_points[%s_POINTS];" % (symbol, upper))
	if normals is not None:
		h.append("extern const fix16_vec3_t %s_normals[%s_POINTS];" % (symbol, upper))
	h.append("extern const polygon_t %s_polygons[%s_POLYGONS];" % (symbol, upper))
	h.append("extern const fix16_vec3_t %s_polygon_normals[%s_POLYGONS];" % (symbol, upper))
	h.append("extern const attribute_t %s_attributes[%s_POLYGONS];" % (symbol, upper))
	h.append("extern const mesh_t %s;" % symbol)
	if characters:
		h.append("")
		h.append("/* The characters of the textured faces, and their textures: each vram_index counts from the start of")
		h.append(" * %s_characters, so the program copies them to VDP1 VRAM and adds TEXTURE_VRAM_INDEX of where it" % symbol)
		h.append(" * put them before tlist_set. */")
		h.append("#define %s_TEXTURES %d" % (upper, len(characters)))
		h.append("#define %s_CHARACTERS_SIZE %d" % (upper, 2 * len(words)))
		h.append("")
		h.append("extern const uint16_t %s_characters[%s_CHARACTERS_SIZE / 2];" % (symbol, upper))
		h.append("extern texture_t %s_textures[%s_TEXTURES];" % (symbol, upper))
	h.append("")
	h.append("#endif")
	h_text = "\n".join(h) + "\n"

	d = [out_c_arg, ":"]
	for dep in model["deps"]:
		d.append(" ")
		d.append(_make_escape(dep))
	d_text = "".join(d) + "\n"

	return c_text, h_text, d_text


def _put(path, text):
	"""Writes text to path as bytes, making its folder first."""
	folder = os.path.dirname(path)
	if folder:
		os.makedirs(folder, exist_ok=True)
	with open(path, "wb") as handle:
		handle.write(text.encode("utf-8"))


def _get(path):
	"""Reads a file satasset wrote, as text."""
	with open(path, "rb") as handle:
		return handle.read().decode("utf-8")


def _relative(tmp, path):
	"""A depfile path relative to tmp, with \\ turned to /, the way make wants it."""
	if path.startswith(tmp + os.sep):
		path = path[len(tmp) + 1:]
	return path.replace("\\", "/")


def _put_extra(tmp, extra):
	"""Writes a case's other files: text, or a picture (a list of rows of (r, g, b, a)) as a PNG. Returns the
	pictures by path, for the reference."""
	import satasset_test
	pictures = {}
	for path, value in extra.items():
		full = os.path.join(tmp, path)
		if isinstance(value, list):
			os.makedirs(os.path.dirname(full), exist_ok=True)
			satasset_test.write_png(full, value)
			pictures[full] = value
		else:
			_put(full, value)
	return pictures


def _convert(run, tmp, name, obj, extra, fails):
	"""Runs one converting case and compares the three files satasset writes."""
	_put(os.path.join(tmp, name + ".obj"), obj)
	pictures = _put_extra(tmp, extra)
	r = run("mesh", name + ".obj", name + ".c", name + ".h", name, "--depfile", name + ".d")
	if r.returncode:
		fails.append(f"{name} (mesh): exit {r.returncode}: {r.stderr.strip()}")
		return
	model = read_model(os.path.join(tmp, name + ".obj"), pictures)
	model["deps"] = [_relative(tmp, dep) for dep in model["deps"]]
	for ext, want in zip((".c", ".h", ".d"),
			expected_files(model, name + ".obj", name + ".c", name + ".h", name)):
		got = _get(os.path.join(tmp, name + ext))
		if got != want:
			fails.append(f"{name}{ext} (mesh) differs:\n--- got\n{got}--- want\n{want}")


def _refuse(run, tmp, name, what, obj, extra, fails, reference=True):
	"""Runs one refusing case: satasset must exit 1, and the reference must refuse it too."""
	_put(os.path.join(tmp, name + ".obj"), obj)
	pictures = _put_extra(tmp, extra)
	r = run("mesh", name + ".obj", name + ".c", name + ".h", name)
	if r.returncode != 1:
		fails.append(f"mesh {what}: exit {r.returncode}, expected 1")
	if reference:
		try:
			read_model(os.path.join(tmp, name + ".obj"), pictures)
		except Refused:
			pass
		else:
			fails.append(f"mesh {what}: this test's reference accepts it")


def _textured_cases(run, tmp, fails):
	"""The textured faces (#140): one model of every way a face's four texture coordinates can go round a
	character's rectangle (the four flips, and the four orders that need the corners turned), two faces on
	one rectangle sharing its character, a rectangle whose character is padded to MESH_CHAR_ALIGN, the
	untextured faces of a textured model, one model with normals and two MTL files naming one picture, and
	every input a textured face must be refused for."""

	def picture(width, height):
		"""A picture of distinct pixels: r from x, g from y, b from both, all opaque."""
		return [[(x * 4 % 256, y * 16 % 256, (x + y) * 2 % 256, 255) for x in range(width)]
			for y in range(height)]

	def alpha(rows, x, y, a):
		"""The pixel at (x, y) with its alpha replaced: 0 and below 128 are the RGB mode's transparent code."""
		r, g, b, _ = rows[y][x]
		rows[y][x] = (r, g, b, a)

	# tfull: the picture is 64 wide and 16 high, so u = x / 64 and v = 1 - y / 16; a few pixels sit on the
	# transparent code's boundary (pixel.h: under 128 the word is 0x0000).
	tex = picture(64, 16)
	for x, y, a in ((0, 0, 0), (1, 0, 127), (2, 0, 128), (5, 3, 0), (24, 4, 127), (25, 4, 128)):
		alpha(tex, x, y, a)

	# The three rectangles the faces use, as their corners' OBJ corners: A is 16x8 at (0, 0), B is 24x12 at
	# (24, 4), C is 24x11 at (32, 0) - an odd height, so C's character is padded to MESH_CHAR_ALIGN bytes.
	rect_a = {"UL": "1/1", "UR": "2/2", "LR": "3/3", "LL": "4/4"}
	rect_b = {"UL": "1/5", "UR": "2/6", "LR": "3/7", "LL": "4/8"}
	rect_c = {"UL": "1/9", "UR": "2/10", "LR": "3/11", "LL": "4/12"}

	# The eight ways a rectangle's corners can go round a face: the four flips with the corners as the
	# character's, then four that need the corners turned (the reference's search finds them).
	orders = [
		["UL", "UR", "LR", "LL"],
		["UR", "UL", "LL", "LR"],
		["LL", "LR", "UR", "UL"],
		["LR", "LL", "UL", "UR"],
		["LL", "UL", "UR", "LR"],
		["LR", "UR", "UL", "LL"],
		["UL", "LL", "LR", "UR"],
		["UR", "LR", "LL", "UL"],
	]

	lines = [
		"# every order a rectangle's corners can go round a textured face",
		"o tfull",
		"v 0 0 0",
		"v 1 0 0",
		"v 1 1 0",
		"v 0 1 0",
		"v 2 2 0",
		"vt 0 1",
		"vt 0.25 1",
		"vt 0.25 0.5",
		"vt 0 0.5",
		"vt 0.375 0.75",
		"vt 0.75 0.75",
		"vt 0.75 0",
		"vt 0.375 0",
		"vt 0.5 1",
		"vt 0.875 1",
		"vt 0.875 0.3125",
		"vt 0.5 0.3125",
		"mtllib mats/tfull.mtl",
		"f 1/1 2/2 3/3 4/4",
		"usemtl tex",
	]
	for order in orders:
		lines.append("f " + " ".join(rect_a[label] for label in order))
	lines.append("f " + " ".join(rect_b[label] for label in orders[0]))
	lines.append("f " + " ".join(rect_b[label] for label in orders[4]))
	lines.append("f " + " ".join(rect_c[label] for label in orders[6]))
	lines.append("usemtl plain")
	lines.append("f 1/1 2/2 3/3 4/4")
	lines.append("f 1/1 2/2 5/1")
	lines.append("")
	obj_full = "\n".join(lines) + "\n"

	mtl_full = (
		"newmtl tex\n"
		"Kd 0.8 0.6 0.4\n"
		"map_Kd tfull.png\n"
		"\n"
		"newmtl plain\n"
		"Kd 0.2 0.4 0.6\n"
	)
	_convert(run, tmp, "tfull", obj_full,
		{"mats/tfull.mtl": mtl_full, "mats/tfull.png": tex}, fails)

	# tnorm: v/vt/vn corners, two MTL files on one mtllib line both naming the same picture (one dep), a vt
	# of one number (v is 0) and a vt of three (w read past), making the rectangle x 16..32, y 0..16.
	obj_norm = (
		"o tnorm\n"
		"v 0 0 0\n"
		"v 1 0 0\n"
		"v 1 1 0\n"
		"v 0 1 0\n"
		"vt 0.25\n"
		"vt 0.5 1 0\n"
		"vt 0.25 1\n"
		"vt 0.5 0\n"
		"vn 0 0 1\n"
		"mtllib tna.mtl tnb.mtl\n"
		"usemtl texa\n"
		"f 1/3/1 2/2/1 3/4/1 4/1/1\n"
	)
	_convert(run, tmp, "tnorm", obj_norm, {
		"tna.mtl": "newmtl texa\nKd 0.5 0.5 0.5\nmap_Kd tnorm.png\n",
		"tnb.mtl": "newmtl texb\nKd 0.1 0.2 0.3\nmap_Kd tnorm.png\n",
		"tnorm.png": picture(64, 16),
	}, fails)

	def textured_case(name, vts, face="1/1 2/2 3/3 4/4", mtl=None, texture=None):
		"""The OBJ of a case with a textured material: four vertices, the vt lines, one face, and the extra
		files (the MTL and its picture)."""
		obj = ["v 0 0 0", "v 1 0 0", "v 1 1 0", "v 0 1 0"]
		for vt in vts:
			obj.append("vt " + vt)
		obj.append("mtllib %s.mtl" % name)
		obj.append("usemtl tex")
		obj.append("f " + face)
		extra = {
			name + ".mtl": mtl if mtl is not None else "newmtl tex\nKd 1 1 1\nmap_Kd %s.png\n" % name,
			name + ".png": texture if texture is not None else picture(64, 16),
		}
		return "\n".join(obj) + "\n", extra

	# The corners of the 16x8 rectangle at (0, 0): upper left, upper right, lower right, lower left.
	vts = ["0 1", "0.25 1", "0.25 0.5", "0 0.5"]

	# A textured triangle: the VDP1 would squash the character's bottom edge into one point.
	obj, extra = textured_case("tr_tri", vts, face="1/1 2/2 3/3")
	_refuse(run, tmp, "tr_tri", "a textured triangle", obj, extra, fails)

	# A textured quad with a corner that names no vt.
	obj, extra = textured_case("tr_novt", vts, face="1/1 2/2 3/3 4")
	_refuse(run, tmp, "tr_novt", "a textured quad with a corner without vt", obj, extra, fails)

	# A corner moved 8 pixels sideways: the four corners no longer name a rectangle.
	obj, extra = textured_case("tr_notrect", ["0 1", "0.375 1", "0.25 0.5", "0 0.5"])
	_refuse(run, tmp, "tr_notrect", "corners that are not a rectangle", obj, extra, fails)

	# A rectangle 12 pixels wide: CMDSIZE holds a multiple of 8 (ST-013-R3 p. 124).
	obj, extra = textured_case("tr_w12", ["0 1", "0.1875 1", "0.1875 0.5", "0 0.5"])
	_refuse(run, tmp, "tr_w12", "a rectangle 12 pixels wide", obj, extra, fails)

	# A vt a quarter of a pixel inside a pixel (x = 10.25): past MESH_TEXEL_SLACK, so no whole pixel it
	# names, even though the rounded corners would still be the 8x8 rectangle at (10, 0) and the check that
	# only asks whether a coordinate is within half a pixel of a whole number would take it.
	obj, extra = textured_case("tr_pix", ["0.16015625 1", "0.28125 1", "0.28125 0.5", "0.15625 0.5"])
	_refuse(run, tmp, "tr_pix", "a vt inside a pixel", obj, extra, fails)

	# A vt outside its picture, sideways and upwards.
	obj, extra = textured_case("tr_u", ["1.25 1", "0.25 1", "0.25 0.5", "0 0.5"])
	_refuse(run, tmp, "tr_u", "a vt with u above 1", obj, extra, fails)
	obj, extra = textured_case("tr_v", ["0 -0.5", "0.25 1", "0.25 0.5", "0 0.5"])
	_refuse(run, tmp, "tr_v", "a vt with v below 0", obj, extra, fails)

	# The corners crossed: upper left, lower right, upper right, lower left.
	obj, extra = textured_case("tr_cross", vts, face="1/1 2/3 3/2 4/4")
	_refuse(run, tmp, "tr_cross", "corners in a crossed order", obj, extra, fails)

	# All four corners the same vt: no rectangle at all.
	obj, extra = textured_case("tr_same", vts, face="1/1 2/1 3/1 4/1")
	_refuse(run, tmp, "tr_same", "all four corners the same vt", obj, extra, fails)

	# A rectangle 256 pixels high, over CMDSIZE's 255 (ST-013-R3 p. 104): a picture 8x300, y 0..256.
	vlow = "%.17g" % (1.0 - 256.0 / 300.0)
	obj, extra = textured_case("tr_h256", ["0 1", "1 1", "1 " + vlow, "0 " + vlow],
		texture=picture(8, 300))
	_refuse(run, tmp, "tr_h256", "a rectangle 256 pixels high", obj, extra, fails)

	# map_Kd with an option: the format takes one file name and no options.
	obj, extra = textured_case("tr_opt", vts,
		mtl="newmtl tex\nKd 1 1 1\nmap_Kd -s 1 1 1 tr_opt.png\n")
	_refuse(run, tmp, "tr_opt", "map_Kd with an option", obj, extra, fails)

	# map_Kd before any newmtl: no material to give it to.
	obj, extra = textured_case("tr_pre", vts, mtl="map_Kd tr_pre.png\n")
	_refuse(run, tmp, "tr_pre", "map_Kd before any newmtl", obj, extra, fails)

	# vt lines that are not a coordinate: a non-number, no number, and four numbers.
	obj, extra = textured_case("tr_nan", ["0 x", "0.25 1", "0.25 0.5", "0 0.5"])
	_refuse(run, tmp, "tr_nan", "a vt with a non-number", obj, extra, fails)
	obj, extra = textured_case("tr_empty", ["", "0.25 1", "0.25 0.5", "0 0.5"])
	_refuse(run, tmp, "tr_empty", "a vt with no number", obj, extra, fails)
	obj, extra = textured_case("tr_four", ["0 0 0 0", "0.25 1", "0.25 0.5", "0 0.5"])
	_refuse(run, tmp, "tr_four", "a vt with four numbers", obj, extra, fails)

	# Corners with an empty part, in an untextured model (a textured face without vt is refused anyway):
	# v/ and v// are none of the four forms a corner takes.
	_refuse(run, tmp, "tr_slash", "corners v/ with no vt",
		"v 0 0 0\nv 1 0 0\nv 0 1 0\nvt 0 0\nf 1/ 2/ 3/\n", {}, fails)
	_refuse(run, tmp, "tr_slash2", "corners v// with no normal",
		"v 0 0 0\nv 1 0 0\nv 0 1 0\nvn 0 0 1\nf 1// 2// 3//\n", {}, fails)

	# Three 504x255 characters (257,040 bytes each) take more than VDP1 VRAM's 512 KB.
	big = [[(x % 256, y % 256, 0, 255) for x in range(504)] for y in range(765)]
	third = ("0.666666666666666667", "0.333333333333333333")
	obj = ["v 0 0 0", "v 1 0 0", "v 1 1 0", "v 0 1 0"]
	for top, bottom in (("1", third[0]), (third[0], third[1]), (third[1], "0")):
		obj += ["vt 0 " + top, "vt 1 " + top, "vt 1 " + bottom, "vt 0 " + bottom]
	obj += ["mtllib tr_vram.mtl", "usemtl tex"]
	obj += ["f 1/%d 2/%d 3/%d 4/%d" % (k + 1, k + 2, k + 3, k + 4) for k in (0, 4, 8)]
	_refuse(run, tmp, "tr_vram", "characters larger than VDP1 VRAM", "\n".join(obj) + "\n",
		{"tr_vram.mtl": "newmtl tex\nmap_Kd tr_vram.png\n", "tr_vram.png": big}, fails)


# The faces' normals (#618): a box from -1 to 1, each face's corners counterclockwise seen from outside, and the
# normal the geometry gives it, straight out; then a slope, 3-4-5, a triangle of it, and a face with no area.
NORMALS_OBJ = (
	"v -1 -1 -1\nv 1 -1 -1\nv 1 1 -1\nv -1 1 -1\nv -1 -1 1\nv 1 -1 1\nv 1 1 1\nv -1 1 1\n"
	"v 0 0 0\nv 1 0 0\nv 1 4 3\nv 0 4 3\nv 2 0 0\n"
	"f 5 6 7 8\nf 2 1 4 3\nf 6 2 3 7\nf 1 5 8 4\nf 8 7 3 4\nf 1 2 6 5\n"
	"f 9 10 11 12\nf 9 10 11\nf 9 10 13\n"
)
NORMALS_WANT = ((0, 0, 1), (0, 0, -1), (1, 0, 0), (-1, 0, 0), (0, 1, 0), (0, -1, 0),
	(0, -0.6, 0.8), (0, -0.6, 0.8), (0, 0, 0))


def _normals_cases(run, tmp, fails):
	"""The faces' normals (#618): satasset's of NORMALS_OBJ against the ones geometry gives, and a control: the
	other winding's, of the same corners the other way round, must be none of the faces' that have a side. Then the
	largest coordinates fix16 holds, whose products pass 64 bits, through the byte for byte comparison."""
	_convert(run, tmp, "normals", NORMALS_OBJ, {}, fails)
	c_path = os.path.join(tmp, "normals.c")
	if not os.path.isfile(c_path):
		return
	block = _get(c_path).split("normals_polygon_normals[NORMALS_POLYGONS]", 1)[-1].split("};", 1)[0]
	got = [tuple(int(v) for v in row) for row in re.findall(r"\{ (-?\d+), (-?\d+), (-?\d+) \}", block)]
	want = [tuple(_fix16(v) for v in normal) for normal in NORMALS_WANT]
	if got != want:
		fails.append(f"mesh polygon normals: got {got}, want {want}")
	model = read_model(os.path.join(tmp, "normals.obj"), {})
	other = [polygon_normal(*(model["points"][p] for p in (q[0], q[3], q[2], q[1]))) for q in model["polygons"]]
	same = [i for i, (a, b) in enumerate(zip(got, other)) if a == b and any(want[i])]
	if same:
		fails.append(f"mesh polygon normals control: the other winding gives faces {same} the same normal")

	_convert(run, tmp, "normals_far", (
		"v -32768 -32768 -32768\nv 32767.99 -32768 -32767.5\nv 32767.99 32767.99 32767.25\n"
		"v -32768 32767.99 12345.678\nv -32767.99 -32767.99 -32768\nv 0.001 0 0\nv 0 0.001 0.00002\n"
		"f 1 2 3 4\nf 4 3 2 1\nf 1 5 3\nf 1 5 2 3\nf 5 6 7\nf 6 7 1 3\n"), {}, fails)


# The mesh's sphere (#870): a box off the origin with sides of 4, 6 and 12, so 14 from corner to corner (16 + 36 +
# 144 is 196): its sphere is 7 and a step round (3, 5, 9).
BOUND_OBJ = (
	"v 1 2 3\nv 5 2 3\nv 5 8 3\nv 1 8 3\nv 1 2 15\nv 5 2 15\nv 5 8 15\nv 1 8 15\n"
	"f 1 2 3 4\nf 5 6 7 8\n"
)
BOUND_WANT = (3 * FIX16_SCALE, 5 * FIX16_SCALE, 9 * FIX16_SCALE, 7 * FIX16_SCALE + 1)


def _bound_cases(run, tmp, fails):
	"""The mesh's sphere (#870): satasset's of BOUND_OBJ against the one geometry gives, then a mesh whose sphere is
	past fix16, which must have none, through the byte for byte comparison too."""
	for name, obj, want in (("bound", BOUND_OBJ, BOUND_WANT),
			("bound_far", "v -32768 -32768 -32768\nv 32767 32767 32767\nv 0 0 0\nf 1 2 3\n", (0, 0, 0, 0))):
		_convert(run, tmp, name, obj, {}, fails)
		c_path = os.path.join(tmp, name + ".c")
		if not os.path.isfile(c_path):
			continue
		row = re.search(r"\.bound = \{ \.center = \{ (-?\d+), (-?\d+), (-?\d+) \}, \.radius = (\d+) \}", _get(c_path))
		got = tuple(int(v) for v in row.groups()) if row else None
		if got != want:
			fails.append(f"mesh {name}: the sphere is {got}, want {want}")


def check(run, tmp):
	"""satasset_test.py's hook: run(*args) runs satasset in tmp; returns the failures, empty when all pass."""
	import satasset_mesh_bake
	import satasset_mesh_frames
	import satasset_mesh_cost
	import satasset_mesh_sheet
	import satasset_mesh_view
	import satasset_mesh_levels
	import satasset_mesh_light
	import satasset_mesh_optimize
	# The faces paired and merged (#699), a textured glTF, a model's light (#957) and its
	# levels of detail (#1015), each against its own reference.
	fails = satasset_mesh_optimize.check(run, tmp) + satasset_gltf.check_optimized(run, tmp)
	fails += satasset_mesh_bake.check(run, tmp)
	fails += satasset_mesh_light.check(run, tmp)
	fails += satasset_mesh_levels.check(run, tmp)
	# The models animated by their points and the COLLADA ones (#1047).
	fails += satasset_mesh_frames.check(run, tmp)
	fails += satasset_mesh_view.check(run, tmp)
	fails += satasset_mesh_cost.check(run, tmp)
	fails += satasset_mesh_sheet.check(run, tmp)
	# The rest is the mesh with a face for each of the file's, which this module's reference writes byte for byte.
	satasset = run

	def run(*args):
		return satasset(*args, "--optimize", "none")

	if _fix16(0.5 / 65536) != 1 or _fix16(-0.5 / 65536) != -1 or _color(1.0, 0.0, 0.5) != 0x8000 | 16 << 10 | 31:
		fails.append("this test's own arithmetic is wrong")

	# full: quads and triangles, two MTLs (one in a subfolder), three materials with one lacking Kd, a face
	# before any usemtl, non-unit normals, a vertex shared by two normals, negative indices, CRLF line ends.
	obj_full = "\r\n".join([
		"# a comment",
		"o mesh",
		"",
		"g group",
		"s 1",
		"v 0.00000762939453125 0 0",
		"v -0.00000762939453125 0 0",
		"v 0.0000190734863281 0 0",
		"v -0.0000419616699219 0 0",
		"v 1e-7 0 0",
		"v 32767.99 0 0",
		"v -32768 0 0",
		"vt 0 0",
		"vt 1 1",
		"vn 0 0 1",
		"vn 0 0 2",
		"mtllib a.mtl mats/b.mtl",
		"f 1//1 2//2 3//1 4//2",
		"usemtl red",
		"f 1/1/1 2/2/2 3/1/1",
		"usemtl green",
		"f -4//1 -3//2 -2//1 -1//2",
		"usemtl blue",
		"f 1/1/2 5/2/1 6/1/2",
		"",
	]) + "\r\n"
	mtl_a = (
		"# a comment\n"
		"newmtl red\n"
		"Ka 0 0 0\n"
		"Kd 0.5 0.25 0.15\n"
		"Ks 0 0 0\n"
		"Ns 10\n"
		"d 1\n"
		"illum 2\n"
		"\n"
		"newmtl green\n"
		"Ka 0 0 0\n"
		"Ks 0 0 0\n"
		"Ns 10\n"
		"d 1\n"
		"illum 2\n"
	)
	mtl_b = (
		"newmtl blue\n"
		"Kd 0.999 1.0 0.0\n"
		"Kd 0.003 0.003 0.003\n"
	)
	_convert(run, tmp, "full", obj_full, {"a.mtl": mtl_a, "mats/b.mtl": mtl_b}, fails)

	# plain: no normals and no mtllib, a quad and a triangle, corners v and v/vt.
	obj_plain = (
		"v 0 0 0\n"
		"v 1 0 0\n"
		"v 1 1 0\n"
		"v 0 1 0\n"
		"v 2 2 0\n"
		"vt 0 0\n"
		"vt 1 1\n"
		"f 1 2 3 4\n"
		"f 1/1 2/2 5/1\n"
	)
	_convert(run, tmp, "plain", obj_plain, {}, fails)
	_normals_cases(run, tmp, fails)
	_bound_cases(run, tmp, fails)

	# Refused cases, one file each, LF line ends.
	_refuse(run, tmp, "r5", "a five-corner face",
		"v 0 0 0\nv 1 0 0\nv 1 1 0\nv 0 1 0\nv 2 2 0\nf 1 2 3 4 5\n", {}, fails)
	_refuse(run, tmp, "r2", "a two-corner face",
		"v 0 0 0\nv 1 0 0\nf 1 2\n", {}, fails)
	_refuse(run, tmp, "r0", "corner index 0",
		"v 0 0 0\nv 1 0 0\nv 0 1 0\nf 0 1 2\n", {}, fails)
	_refuse(run, tmp, "rv", "a corner index past the vertices read",
		"v 0 0 0\nv 1 0 0\nv 0 1 0\nf 1 2 4\n", {}, fails)
	_refuse(run, tmp, "rn", "a normal index past the normals read",
		"v 0 0 0\nv 1 0 0\nv 0 1 0\nvn 0 0 1\nf 1//1 2//2 3//1\n", {}, fails)
	_refuse(run, tmp, "rt", "a vt index past the texture coordinates read",
		"v 0 0 0\nv 1 0 0\nv 0 1 0\nvt 0 0\nf 1/1 2/2 3/1\n", {}, fails)
	_refuse(run, tmp, "rv2", "v with two numbers",
		"v 1 2\n", {}, fails)
	_refuse(run, tmp, "rvx", "v with a non-number",
		"v 1 2 x\n", {}, fails)
	_refuse(run, tmp, "rbig", "a vertex of 32768 used by a face",
		"v 0 0 0\nv 1 0 0\nv 32768 0 0\nf 1 2 3\n", {}, fails)
	_refuse(run, tmp, "rsmall", "a vertex of -32768.01 used by a face",
		"v 0 0 0\nv 1 0 0\nv -32768.01 0 0\nf 1 2 3\n", {}, fails)
	_refuse(run, tmp, "rum", "usemtl of a material its MTL does not define",
		"v 0 0 0\nv 1 0 0\nv 0 1 0\nmtllib rum.mtl\nusemtl nope\nf 1 2 3\n",
		{"rum.mtl": "newmtl red\nKd 1 1 1\n"}, fails)
	_refuse(run, tmp, "run", "usemtl with no mtllib",
		"v 0 0 0\nv 1 0 0\nv 0 1 0\nusemtl red\nf 1 2 3\n", {}, fails)
	_refuse(run, tmp, "rml", "mtllib of a file that is not there",
		"v 0 0 0\nv 1 0 0\nv 0 1 0\nmtllib missing.mtl\nf 1 2 3\n", {}, fails)
	_refuse(run, tmp, "rmap", "map_Kd of a picture that is not there",
		"v 0 0 0\nv 1 0 0\nv 0 1 0\nmtllib rmap.mtl\nusemtl red\nf 1 2 3\n",
		{"rmap.mtl": "newmtl red\nKd 1 1 1\nmap_Kd tex.png\n"}, fails)
	_refuse(run, tmp, "rkd1", "a Kd channel above 1",
		"v 0 0 0\nv 1 0 0\nv 0 1 0\nmtllib rkd1.mtl\nusemtl red\nf 1 2 3\n",
		{"rkd1.mtl": "newmtl red\nKd 1.5 0 0\n"}, fails)
	_refuse(run, tmp, "rkd2", "a Kd with two numbers",
		"v 0 0 0\nv 1 0 0\nv 0 1 0\nmtllib rkd2.mtl\nusemtl red\nf 1 2 3\n",
		{"rkd2.mtl": "newmtl red\nKd 0 0\n"}, fails)
	_refuse(run, tmp, "rl", "an l line",
		"v 0 0 0\nv 1 0 0\nl 1 2\n", {}, fails)
	_refuse(run, tmp, "rmix", "corners with and without normals in one file",
		"v 0 0 0\nv 1 0 0\nv 0 1 0\nvn 0 0 1\nf 1//1 2 3\n", {}, fails)
	_refuse(run, tmp, "rzero", "a zero-length normal used by a face",
		"v 0 0 0\nv 1 0 0\nv 0 1 0\nvn 0 0 0\nf 1//1 2//1 3//1\n", {}, fails)
	_refuse(run, tmp, "rnof", "vertices and no faces",
		"v 0 0 0\nv 1 0 0\nv 0 1 0\n", {}, fails)

	# The textured faces (#140).
	_textured_cases(run, tmp, fails)
	fails += satasset_mesh_texture.check(run, tmp)

	# An input that is not there: exit 1, the reference need not be asked.
	r = run("mesh", "nope.obj", "nope.c", "nope.h", "nope")
	if r.returncode != 1:
		fails.append(f"mesh a missing input: exit {r.returncode}, expected 1")

	# Usage, exit 2: mesh takes no --cell, and a symbol must be a C identifier.
	_put(os.path.join(tmp, "use.obj"), "v 0 0 0\nv 1 0 0\nv 0 1 0\nf 1 2 3\n")
	for args, what in ((("mesh", "use.obj", "use.c", "use.h", "use", "--cell", "8"), "a --cell given to mesh"),
			(("mesh", "use.obj", "use.c", "use.h", "1x"), "a symbol that is not a C identifier")):
		r = run(*args)
		if r.returncode != 2:
			fails.append(f"mesh {what}: exit {r.returncode}, expected 2")

	fails += satasset_gltf.check(run, tmp)
	# The sort types (#894): imported here, since it reads this module's reference.
	import satasset_mesh_sort
	fails += satasset_mesh_sort.check(run, tmp)
	return fails
