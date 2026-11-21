"""
    Name:         satasset_mesh.py
    Description:  The test of satasset's mesh format (#85), which satasset_test.py runs: an independent
                  reader of a Wavefront OBJ model and its MTL materials, a writer of the .c, the .h and the
                  depfile satasset's `mesh` command must produce from them, and the cases: two models compared
                  byte for byte, every malformed input the format refuses, and the usage errors.
    Version:      0.1.0
    Created:      21-11-2026
    Modified:     21-11-2026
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

# model.c's header: the MTL statements that carry nothing the VDP1 can take, read past.
MTL_SKIPPED = ("Ka", "Ks", "Ke", "Ns", "Ni", "d", "Tr", "Tf", "illum")

# model.c's header: an index is 1-based among those read so far, or negative counting back from the last.
INT_RE = re.compile(r"^-?[0-9]+$")


class Refused(Exception):
	"""The input is one satasset must refuse with exit 1."""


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
	"""model.c's header: a corner is v, v/vt, v//vn or v/vt/vn; the vt is checked but not kept (#140)."""
	parts = text.split("/")
	if len(parts) == 1:
		return _index(parts[0], vertex_count, lineno), None
	if len(parts) == 2:
		vertex = _index(parts[0], vertex_count, lineno)
		_index(parts[1], coord_count, lineno)
		return vertex, None
	if len(parts) == 3:
		vertex = _index(parts[0], vertex_count, lineno)
		if parts[1] != "":
			_index(parts[1], coord_count, lineno)
		return vertex, _index(parts[2], normal_count, lineno)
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
	"""Reads one MTL file into materials (name -> palette word); model.c's header gives the statements."""
	text = _read_text(path)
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
			materials[current] = NO_COLOR
		elif keyword == "Kd":
			if current is None:
				raise Refused("line %d: Kd before any newmtl" % lineno)
			if len(fields) != 4:
				raise Refused("line %d: Kd takes three numbers" % lineno)
			channels = [_number(field, lineno) for field in fields[1:]]
			for channel in channels:
				if not 0.0 <= channel <= 1.0:
					raise Refused("line %d: a Kd channel is not 0 to 1" % lineno)
			materials[current] = _color(channels[0], channels[1], channels[2])
		elif keyword == "map_Kd":
			raise Refused("line %d: map_Kd is not converted (#140)" % lineno)
		elif keyword in MTL_SKIPPED:
			continue
		else:
			raise Refused("line %d: not an MTL statement: %s" % (lineno, keyword))


def read_model(obj_path):
	"""Reads the OBJ at obj_path and returns its points, normals, polygons, colours and deps, or Refused."""
	text = _read_text(obj_path)
	base = _dirname(obj_path)
	deps = [obj_path]
	materials = {}
	vertices = []
	normals = []
	coords = 0
	points = []
	point_index = {}
	polygons = []
	colors = []
	has_normal = False
	has_plain = False
	current_color = NO_COLOR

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
			coords += 1
		elif keyword in ("o", "g", "s"):
			continue
		elif keyword == "f":
			corners = fields[1:]
			if len(corners) not in (3, 4):
				raise Refused("line %d: f takes three or four corners" % lineno)
			face = []
			for corner in corners:
				vertex, normal = _corner(corner, len(vertices), coords, len(normals), lineno)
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
			polygons.append(tuple(polygon))
			colors.append(current_color)
		elif keyword == "mtllib":
			if len(fields) < 2:
				raise Refused("line %d: mtllib names no file" % lineno)
			for name in fields[1:]:
				path = _resolve(base, name)
				_read_mtl(path, materials)
				deps.append(path)
		elif keyword == "usemtl":
			if len(fields) < 2:
				raise Refused("line %d: usemtl names no material" % lineno)
			name = fields[1]
			if name not in materials:
				raise Refused("line %d: no material named %s" % (lineno, name))
			current_color = materials[name]
		else:
			raise Refused("line %d: not an OBJ statement: %s" % (lineno, keyword))

	if not polygons:
		raise Refused("no faces")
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
		"colors": colors,
		"deps": deps,
	}


def _make_escape(path):
	"""model.c's header: the make escaping the depfile uses, each \\ to /, a space or # escaped, $ doubled."""
	text = path.replace("\\", "/")
	text = text.replace(" ", "\\ ")
	text = text.replace("#", "\\#")
	text = text.replace("$", "$$")
	return text


def expected_files(model, obj_arg, out_c_arg, out_h_arg, symbol):
	"""The .c, the .h and the depfile satasset writes for model, byte for byte (model.c's header gives their shape)."""
	upper = symbol.upper()
	obj_name = _basename(obj_arg)
	header_name = _basename(out_h_arg)
	points = model["points"]
	normals = model["normals"]
	polygons = model["polygons"]
	colors = model["colors"]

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
	for polygon in polygons:
		c.append("\t{ .flags = { .sort_type = SORT_TYPE_CENTER, .plane_type = PLANE_TYPE_SINGLE, .use_texture = false }, .indices = { .p = { %d, %d, %d, %d } } }," % polygon)
	c.append("};")
	c.append("")
	c.append("const attribute_t %s_attributes[%s_POLYGONS] __attribute__((aligned(4))) = {" % (symbol, upper))
	for color in colors:
		c.append("\t{ .control = { .raw = 0x%04X }, .draw_mode = { .raw = 0x%04X }, .palette_data = { .raw = 0x%04X }, .texture_slot = %d, .shading_slot = %d }," % (CONTROL_RAW, DRAW_MODE_RAW, color, TEXTURE_SLOT, SHADING_SLOT))
	c.append("};")
	c.append("")
	c.append("const mesh_t %s = {" % symbol)
	c.append("\t.points = %s_points," % symbol)
	c.append("\t.points_count = %s_POINTS," % upper)
	c.append("\t.normals = %s," % ("%s_normals" % symbol if normals is not None else "NULL"))
	c.append("\t.polygons = %s_polygons," % symbol)
	c.append("\t.attributes = %s_attributes," % symbol)
	c.append("\t.polygons_count = %s_POLYGONS," % upper)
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
	h.append("extern const attribute_t %s_attributes[%s_POLYGONS];" % (symbol, upper))
	h.append("extern const mesh_t %s;" % symbol)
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


def _convert(run, tmp, name, obj, extra, fails):
	"""Runs one converting case and compares the three files satasset writes."""
	_put(os.path.join(tmp, name + ".obj"), obj)
	for path, text in extra.items():
		_put(os.path.join(tmp, path), text)
	r = run("mesh", name + ".obj", name + ".c", name + ".h", name, "--depfile", name + ".d")
	if r.returncode:
		fails.append(f"{name} (mesh): exit {r.returncode}: {r.stderr.strip()}")
		return
	model = read_model(os.path.join(tmp, name + ".obj"))
	model["deps"] = [_relative(tmp, dep) for dep in model["deps"]]
	for ext, want in zip((".c", ".h", ".d"),
			expected_files(model, name + ".obj", name + ".c", name + ".h", name)):
		got = _get(os.path.join(tmp, name + ext))
		if got != want:
			fails.append(f"{name}{ext} (mesh) differs:\n--- got\n{got}--- want\n{want}")


def _refuse(run, tmp, name, what, obj, extra, fails, reference=True):
	"""Runs one refusing case: satasset must exit 1, and the reference must refuse it too."""
	_put(os.path.join(tmp, name + ".obj"), obj)
	for path, text in extra.items():
		_put(os.path.join(tmp, path), text)
	r = run("mesh", name + ".obj", name + ".c", name + ".h", name)
	if r.returncode != 1:
		fails.append(f"mesh {what}: exit {r.returncode}, expected 1")
	if reference:
		try:
			read_model(os.path.join(tmp, name + ".obj"))
		except Refused:
			pass
		else:
			fails.append(f"mesh {what}: this test's reference accepts it")


def check(run, tmp):
	"""satasset_test.py's hook: run(*args) runs satasset in tmp; returns the failures, empty when all pass."""
	fails = []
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
	_refuse(run, tmp, "rmap", "map_Kd in the MTL",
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

	# An input that is not there: exit 1, the reference need not be asked.
	r = run("mesh", "nope.obj", "nope.c", "nope.h", "nope")
	if r.returncode != 1:
		fails.append(f"mesh a missing input: exit {r.returncode}, expected 1")

	# Usage, exit 2: mesh takes no --frame, and a symbol must be a C identifier.
	_put(os.path.join(tmp, "use.obj"), "v 0 0 0\nv 1 0 0\nv 0 1 0\nf 1 2 3\n")
	for args, what in ((("mesh", "use.obj", "use.c", "use.h", "use", "--frame", "8x8"), "a --frame given to mesh"),
			(("mesh", "use.obj", "use.c", "use.h", "1x"), "a symbol that is not a C identifier")):
		r = run(*args)
		if r.returncode != 2:
			fails.append(f"mesh {what}: exit {r.returncode}, expected 2")

	return fails
