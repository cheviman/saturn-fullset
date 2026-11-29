# Name:         model.py
# Description:  #85's check: the disc model_house (main.c) draws house.obj, which satasset's mesh format
#               converted, with libmic3d. This script reads house.obj, house.mtl and view.h itself, projects
#               the model in floating point (projection.py) and checks the command list libmic3d left in
#               VDP1 VRAM the way #109's check sdk/tests/mic3d/mic3d.py does: the link order, each table's
#               CMDCTRL, CMDPMOD, CMDCOLR and CMDGRDA, the vertices within one pixel, and the inside of each
#               untextured face in the frame. It says which faces each cull removed. --control moves one
#               vertex or swaps two faces in the dumped list, and the check must fail naming the table.
#               #140's disc model_house_textured draws house_textured.obj the same way, and this script
#               checks its textured faces too: the character each face's picture gives (CMDSRCA and CMDSIZE
#               against satasset's own reference), the words in VDP1 VRAM, and a region of the character's
#               colour inside the face. #141's disc model_house_gltf draws house_tri.glb, a glTF 2.0 model
#               of the same house in triangles, and --gltf reads it with this script's own glTF reader.
# Version:      0.3.0
# Created:      21-11-2026
# Modified:     29-11-2026
# Author:       Sebastian Toyos
#
#               The reference is this script's own: it reads the source files (house.obj, house.mtl,
#               view.h), never satasset's converted output, and projects them with projection.py. That is
#               what makes the check independent: satasset is what is checked, so the expected list cannot
#               come from it.

import argparse
import json
import math
import pathlib
import struct
import sys

_HERE = pathlib.Path(__file__).resolve().parent
_TESTS = _HERE.parent
sys.path.insert(0, str(_TESTS))
sys.path.insert(0, str(_TESTS / "mic3d"))
# satasset's own textured-face reference (tools/tests/satasset_mesh_texture.py) and the picture reader the
# asset samples use; satasset_mesh_texture imports Refused from satasset_mesh, which sits beside it.
sys.path.insert(0, str(_TESTS.parent.parent / "tools" / "tests"))
sys.path.insert(0, str(_TESTS.parent / "samples" / "asset"))

import chipcheck
import projection
import mic3d
import satasset_mesh_texture
import make_expected

# The VDP1 words satasset's mesh format gives a polygon (tools/asset/model.c: one attribute a face, "a VDP1
# polygon in its material's colour"). CMDCTRL and CMDPMOD are the VDP1 User's Manual ST-013-R3 words
# (CMDCTRL p. 143 / Table 6.1 p. 71, CMDPMOD p. 126 / p. 89): 0x1004 is the jump-assign field (bits 14-12)
# with the polygon draw mode (COMM 4, bits 3-0), 0x00C0 the polygon's colour mode with the colour
# calculation off (CC 0, bits 2-0), so the face is drawn flat in its CMDCOLR.
CMDCTRL_POLYGON = 0x1004
CMDPMOD_POLYGON = 0x00C0

# scene_of's polygon fields: the centre depth sort (neither the minimum nor the maximum corner, so
# projection.py's _depth_center_calculate), a single-sided plane (0, so the back face cull applies),
# untextured, and the mesh format's CMDCTRL and CMDPMOD above.
SORT_CENTER = 3
PLANE_SINGLE = 0
TEXTURED_NONE = 0

# A face's CMDCOLR when it has no material or its material has no Kd: white, satasset's mesh format's own
# choice (tools/asset/model.c, MESH_DEFAULT_COLOR), since the file names no colour.
NO_COLOR = 0xFFFF

# --control's own faults: one step of CMDSRCA (a whole 8-byte unit, the smallest the field counts), the
# horizontal flip bit of CMDCTRL, and the lowest bit of a character's first word (a colour change of one
# step in red).
CONTROL_SRCA_STEP = 1
CONTROL_TEXEL_BIT = 0x0001

# textured_regions: how far in from each side of the character a face's region is read. A quarter leaves
# the picture's border and its upper-left corner marker out of the region, and is symmetric, so a face's
# flips do not move it.
FILL_INSET = 4


def _statements(path):
	"""The whitespace-separated statements of a Wavefront file: "#" to the end of the line is a comment,
	blank lines are skipped."""
	out = []
	with open(path, "r", encoding="utf-8") as f:
		for line in f:
			cut = line.find("#")
			if cut >= 0:
				line = line[:cut]
			line = line.strip()
			if line:
				out.append(line.split())
	return out


def _vertex_index(token, count):
	"""The 0-based vertex index of an OBJ corner reference: v, v/vt, v//vn or v/vt/vn; 1-based, negative
	counts back from the last vertex read."""
	index = int(token.split("/")[0])
	return count + index if index < 0 else index - 1


def _texture_index(token, count):
	"""The 0-based texture coordinate index of an OBJ corner reference, or None when it names none: the
	part between the first and second "/", 1-based, negative counts back from the last vt read."""
	parts = token.split("/")
	if len(parts) < 2 or parts[1] == "":
		return None
	index = int(parts[1])
	return count + index if index < 0 else index - 1


def _color_word(kd):
	"""The CMDCOLR word of a material's Kd: each channel to 8 bits (floor(c * 255 + 0.5)) then to 5 (>> 3),
	packed RGB1555 with the MSB set; no Kd is 0xFFFF."""
	if kd is None:
		return NO_COLOR
	r, g, b = kd
	r5 = int(math.floor(r * 255 + 0.5)) >> 3
	g5 = int(math.floor(g * 255 + 0.5)) >> 3
	b5 = int(math.floor(b * 255 + 0.5)) >> 3
	return 0x8000 | (b5 << 10) | (g5 << 5) | r5


def _read_mtl(path, materials):
	"""The Kd and the map_Kd picture of every material of an MTL file, into materials
	(name -> {"kd": (r, g, b) or None, "picture": pathlib.Path or None})."""
	material = None
	for parts in _statements(path):
		kind = parts[0]
		if kind == "newmtl":
			material = parts[1]
			materials.setdefault(material, {"kd": None, "picture": None})
		elif kind == "Kd" and material is not None:
			materials[material]["kd"] = (float(parts[1]), float(parts[2]), float(parts[3]))
		elif kind == "map_Kd" and material is not None:
			# model.c: the picture is beside the MTL unless the name is absolute.
			name = pathlib.Path(parts[1])
			materials[material]["picture"] = name if name.is_absolute() else path.parent / parts[1]


def read_model(obj_path):
	"""house.obj or house_textured.obj and its materials, read independently of satasset (which is what the
	test checks): the points (every v, in file order), the faces (every f, in file order), each face
	{"indices": four 0-based vertex indices, a triangle repeating its third, "colr": its CMDCOLR, "ctrl",
	"pmod", "textured" and "texture_slot"}, and the characters the textured faces' pictures give, in the
	order the faces first use them, each {"words", "rect", "offset"}.

	A face of a material with map_Kd is textured: its four corners' vt must name the corners of a rectangle
	of whole pixels (satasset_mesh_texture.texture_face), whose words are its character, and the face's
	corners are turned to the character's (turn_corners). Reads v, vt, f, mtllib and usemtl of the OBJ,
	newmtl, Kd and map_Kd of the MTL files and the pictures map_Kd names; every other statement is skipped,
	since none of them reaches the VDP1.
	"""
	obj_path = pathlib.Path(obj_path)
	materials = {}
	points = []
	texcoords = []
	faces = []
	characters = []
	character_slots = {}
	pictures = {}
	offset = 0
	material = None
	for parts in _statements(obj_path):
		kind = parts[0]
		if kind == "v":
			points.append((float(parts[1]), float(parts[2]), float(parts[3])))
		elif kind == "vt":
			u = float(parts[1])
			v = float(parts[2]) if len(parts) > 2 else 0.0
			texcoords.append((u, v))
		elif kind == "f":
			indices = [_vertex_index(t, len(points)) for t in parts[1:]]
			uvs = [_texture_index(t, len(texcoords)) for t in parts[1:]]
			mat = materials.get(material)
			picture = mat["picture"] if mat else None
			if picture is not None:
				# model.c: a textured face has four corners, each with a vt; a textured triangle would
				# squash the character's whole bottom edge, so it is refused.
				if len(indices) != 4 or any(u is None for u in uvs):
					raise ValueError("%s: a textured face of %d corners" % (obj_path, len(indices)))
				if picture not in pictures:
					pictures[picture] = make_expected.read_png(str(picture))
				width, height, rows = pictures[picture]
				turn, flip, rect = satasset_mesh_texture.texture_face(
					[texcoords[i] for i in uvs], width, height)
				indices = list(satasset_mesh_texture.turn_corners(indices, turn))
				key = (str(picture), rect)
				slot = character_slots.get(key)
				if slot is None:
					slot = len(characters)
					character_slots[key] = slot
					words = satasset_mesh_texture.character_words(rows, *rect)
					characters.append({"words": words, "rect": rect, "offset": offset})
					offset += 2 * len(words)
				faces.append({"indices": indices, "colr": satasset_mesh_texture.COLR_TEXTURED,
					"textured": 1, "ctrl": satasset_mesh_texture.ctrl_of(flip),
					"pmod": satasset_mesh_texture.PMOD_TEXTURED, "texture_slot": slot})
			else:
				if len(indices) == 3:
					indices.append(indices[2])
				elif len(indices) != 4:
					raise ValueError("%s: a face of %d corners" % (obj_path, len(indices)))
				faces.append({"indices": indices, "colr": _color_word(mat["kd"] if mat else None),
					"textured": TEXTURED_NONE, "ctrl": CMDCTRL_POLYGON, "pmod": CMDPMOD_POLYGON,
					"texture_slot": 0})
		elif kind == "mtllib":
			for name in parts[1:]:
				path = pathlib.Path(name)
				_read_mtl(path if path.is_absolute() else obj_path.parent / name, materials)
		elif kind == "usemtl":
			material = parts[1]
	return points, faces, characters


# glTF 2.0 (Khronos specification): the GLB container's magic and chunk types (4.4), the float component type
# of POSITION (5.1), and mode 4, triangles, a primitive's default (5.24).
GLB_MAGIC = b"glTF"
GLB_HEADER = 12
GLB_CHUNK_HEADER = 8
GLB_CHUNK_JSON = 0x4E4F534A
GLB_CHUNK_BIN = 0x004E4942
GLTF_FLOAT = 5126
GLTF_INDEX_FORMATS = {5121: "<B", 5123: "<H", 5125: "<I"}
GLTF_TRIANGLES = 4


def _mat_mul(a, b):
	"""4x4 product a * b, row-major lists of rows."""
	return [[sum(a[i][k] * b[k][j] for k in range(4)) for j in range(4)] for i in range(4)]


def _node_matrix(node):
	"""A node's local matrix, row-major: its column-major "matrix", or T * R * S."""
	if "matrix" in node:
		m = node["matrix"]
		return [[m[c * 4 + r] for c in range(4)] for r in range(4)]
	tx, ty, tz = node.get("translation", (0.0, 0.0, 0.0))
	x, y, z, w = node.get("rotation", (0.0, 0.0, 0.0, 1.0))
	sx, sy, sz = node.get("scale", (1.0, 1.0, 1.0))
	r = [[1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w)],
		[2 * (x * y + z * w), 1 - 2 * (x * x + z * z), 2 * (y * z - x * w)],
		[2 * (x * z - y * w), 2 * (y * z + x * w), 1 - 2 * (x * x + y * y)]]
	return [[r[0][0] * sx, r[0][1] * sy, r[0][2] * sz, tx], [r[1][0] * sx, r[1][1] * sy, r[1][2] * sz, ty],
		[r[2][0] * sx, r[2][1] * sy, r[2][2] * sz, tz], [0.0, 0.0, 0.0, 1.0]]


def read_gltf_model(path):
	"""A glTF 2.0 model (.glb, or .gltf with its .bin beside it), read independently of satasset (#141): the
	points (every vertex of every primitive of the default scene, its POSITION turned by its node's world
	matrix), and the faces, a triangle each with its third corner repeated as satasset gives a triangle, in
	CMDCOLR the material's baseColorFactor as an OBJ's Kd (no material: white). No characters: satasset refuses
	a textured glTF material."""
	path = pathlib.Path(path)
	data = path.read_bytes()
	binary = None
	if data[:4] == GLB_MAGIC:
		at = GLB_HEADER
		length, kind = struct.unpack_from("<II", data, at)
		doc = json.loads(data[at + GLB_CHUNK_HEADER:at + GLB_CHUNK_HEADER + length].decode("utf-8"))
		at += GLB_CHUNK_HEADER + length
		if at < len(data):
			length, kind = struct.unpack_from("<II", data, at)
			if kind == GLB_CHUNK_BIN:
				binary = data[at + GLB_CHUNK_HEADER:at + GLB_CHUNK_HEADER + length]
	else:
		doc = json.loads(data.decode("utf-8"))
	buffers = [(path.parent / b["uri"]).read_bytes() if "uri" in b else binary for b in doc["buffers"]]

	def read(accessor_index, fmt, size):
		a = doc["accessors"][accessor_index]
		view = doc["bufferViews"][a["bufferView"]]
		stride = view.get("byteStride", size)
		base = view.get("byteOffset", 0) + a.get("byteOffset", 0)
		buf = buffers[view["buffer"]]
		return [struct.unpack_from(fmt, buf, base + i * stride) for i in range(a["count"])]

	points, faces = [], []

	def walk(node_index, parent):
		node = doc["nodes"][node_index]
		world = _mat_mul(parent, _node_matrix(node))
		if "mesh" in node:
			for prim in doc["meshes"][node["mesh"]]["primitives"]:
				if prim.get("mode", GLTF_TRIANGLES) != GLTF_TRIANGLES:
					raise ValueError("%s: a primitive of mode %d" % (path, prim["mode"]))
				first = len(points)
				for (x, y, z) in read(prim["attributes"]["POSITION"], "<3f", 12):
					points.append(tuple(world[r][0] * x + world[r][1] * y + world[r][2] * z + world[r][3]
						for r in range(3)))
				count = len(points) - first
				if "indices" in prim:
					a = doc["accessors"][prim["indices"]]
					fmt = GLTF_INDEX_FORMATS[a["componentType"]]
					indices = [i[0] for i in read(prim["indices"], fmt, struct.calcsize(fmt))]
				else:
					indices = list(range(count))
				material = doc["materials"][prim["material"]] if "material" in prim else None
				kd = (tuple(material.get("pbrMetallicRoughness", {}).get("baseColorFactor", (1.0, 1.0, 1.0))[:3])
					if material is not None else None)
				for i in range(0, len(indices), 3):
					tri = [first + j for j in indices[i:i + 3]]
					faces.append({"indices": tri + [tri[2]], "colr": _color_word(kd), "textured": TEXTURED_NONE,
						"ctrl": CMDCTRL_POLYGON, "pmod": CMDPMOD_POLYGON, "texture_slot": 0})
		for child in node.get("children", []):
			walk(child, world)

	identity = [[1.0 if r == c else 0.0 for c in range(4)] for r in range(4)]
	for n in doc["scenes"][doc.get("scene", 0)]["nodes"]:
		walk(n, identity)
	return points, faces, []


def scene_of(view, points, faces, characters):
	"""projection.project's scene (its docstring) from view.h's values and the model: one mesh "house", its
	points, the turn about Y and the translation, and a polygon a face, named "face N" in the OBJ's order,
	taking the face's own textured flag, CMDCTRL, CMDPMOD, CMDCOLR and texture slot; the characters are the
	scene's textures, each at its VRAM byte address, so projection.project fills every textured face's
	"srca" and "size"."""
	polygons = []
	for i, face in enumerate(faces):
		polygons.append({"name": "face %d" % i, "indices": face["indices"],
			"sort": SORT_CENTER, "plane": PLANE_SINGLE, "textured": face["textured"],
			"ctrl": face["ctrl"], "pmod": face["pmod"], "colr": face["colr"],
			"texture_slot": face["texture_slot"], "shading_slot": 0})
	mesh = {"name": "house", "points": points, "rotation": projection.rot_y(view["TURN"]),
		"translation": (view["TRANSLATION_X"], view["TRANSLATION_Y"], view["TRANSLATION_Z"]),
		"polygons": polygons}
	camera = ((view["CAMERA_X"], view["CAMERA_Y"], view["CAMERA_Z"]),
		(view["TARGET_X"], view["TARGET_Y"], view["TARGET_Z"]),
		(view["UP_X"], view["UP_Y"], view["UP_Z"]))
	textures = [(view["TEXTURE_VRAM"] + c["offset"], c["rect"][2], c["rect"][3]) for c in characters]
	return {"fov": view["FOV_ANGLE"], "near_level": view["NEAR_LEVEL"], "far_level": view["FAR_LEVEL"],
		"sort_count": view["SORT_LIST_COUNT"], "camera": camera, "gst_vram": view["GST_VRAM"],
		"textures": textures, "meshes": [mesh]}


def memory_checks(proj, view, characters):
	"""The words of VDP1 VRAM that hold one value: the preamble's tables, every drawn face's fields but its
	vertices (CMDSRCA and CMDSIZE too when the face is textured) and every character's words.
	mic3d.py's memory_checks without the Gouraud tables, which this disc doesn't load."""
	out = []
	t = projection.TABLE_SYSTEM_CLIP
	out.append(mic3d._chk("VDP1 table %d (system clip) CMDCTRL" % t, mic3d._field(t, "CTRL"),
		mic3d.COMM_SYSTEM_CLIP, mic3d.CTRL_COMM_JP_MASK))
	out.append(mic3d._chk("VDP1 table %d (system clip) CMDXC" % t, mic3d._field(t, "XC"),
		projection.SCREEN_WIDTH - 1))
	out.append(mic3d._chk("VDP1 table %d (system clip) CMDYC" % t, mic3d._field(t, "YC"),
		projection.SCREEN_HEIGHT - 1))
	t = projection.TABLE_LOCAL
	out.append(mic3d._chk("VDP1 table %d (local coordinates) CMDCTRL" % t, mic3d._field(t, "CTRL"),
		mic3d.COMM_LOCAL, mic3d.CTRL_COMM_JP_MASK))
	out.append(mic3d._chk("VDP1 table %d (local coordinates) CMDXA" % t, mic3d._field(t, "XA"),
		projection.SCREEN_WIDTH // 2))
	out.append(mic3d._chk("VDP1 table %d (local coordinates) CMDYA" % t, mic3d._field(t, "YA"),
		projection.SCREEN_HEIGHT // 2))
	t = projection.TABLE_SUBR
	if proj["faces"]:
		# render_end: the clear polygon calls the sorted list (jump call), its link the first face.
		out.append(mic3d._chk("VDP1 table %d (clear polygon) CMDCTRL" % t, mic3d._field(t, "CTRL"),
			projection.CTRL_JP_CALL | mic3d.COMM_POLYGON, mic3d.CTRL_COMM_JP_MASK))
		out.append(mic3d._chk("VDP1 table %d (clear polygon) CMDLINK" % t, mic3d._field(t, "LINK"),
			proj["subr_link"] * mic3d.LINK_UNIT_TABLES))
	t = projection.TABLE_END
	out.append(mic3d._chk("VDP1 table %d (end) CMDCTRL" % t, mic3d._field(t, "CTRL"), mic3d.CTRL_END,
		mic3d.CTRL_END))
	for f in proj["faces"]:
		t, n = f["table"], f["name"]
		for field in ("CTRL", "PMOD", "COLR", "GRDA"):
			out.append(mic3d._chk("VDP1 table %d (%s) CMD%s" % (t, n, field), mic3d._field(t, field),
				f[field.lower()]))
		if f["srca"] is not None:
			out.append(mic3d._chk("VDP1 table %d (%s) CMDSRCA" % (t, n), mic3d._field(t, "SRCA"),
				f["srca"]))
			out.append(mic3d._chk("VDP1 table %d (%s) CMDSIZE" % (t, n), mic3d._field(t, "SIZE"),
				f["size"]))
		if f["link"] is not None:
			# The last face returns (jump return), so its CMDLINK is not read and not checked.
			out.append(mic3d._chk("VDP1 table %d (%s) CMDLINK" % (t, n), mic3d._field(t, "LINK"),
				f["link"] * mic3d.LINK_UNIT_TABLES))
	for i, c in enumerate(characters):
		out.append({"name": "VDP1 VRAM character %d" % i, "space": "vdp1-vram",
			"offset": view["TEXTURE_VRAM"] + c["offset"],
			"expected": b"".join(w.to_bytes(2, "big") for w in c["words"]),
			"mask": b"\xff" * (2 * len(c["words"]))})
	return out


def _sub_quad(vertices):
	"""The sub-quad of a face's screen vertices A, B, C, D at the parameters a = 1/FILL_INSET and
	b = 1 - a, its corners in the order P(a, a), P(b, a), P(b, b), P(a, b), where P(s, t) is the bilinear
	point (1-s)(1-t)A + s(1-t)B + s t C + (1-s) t D."""
	a = 1.0 / FILL_INSET
	b = 1.0 - a
	ax, ay = vertices[0]
	bx, by = vertices[1]
	cx, cy = vertices[2]
	dx, dy = vertices[3]

	def point(s, t):
		return ((1 - s) * (1 - t) * ax + s * (1 - t) * bx + s * t * cx + (1 - s) * t * dx,
			(1 - s) * (1 - t) * ay + s * (1 - t) * by + s * t * cy + (1 - s) * t * dy)

	return [point(a, a), point(b, a), point(b, b), point(a, b)]


def textured_regions(faces, characters, view):
	"""Regions of the frame whose colour a textured face's own character gives, one per such face that can
	pin one down.

	A textured face shows its whole character (a distorted sprite), so the inner FILL_INSET-th of the face
	in each direction shows the inner quarter of the character, which the flips do not move. When that
	quarter is one word, the region is that word's RGB555, inside the sub-quad of the face's screen
	vertices; mic3d._find_box then finds a box clear of the face's edges and of the faces drawn later, as
	mic3d.frame_regions does for an untextured face.
	"""
	srca_chars = {}
	for c in characters:
		srca_chars[(view["TEXTURE_VRAM"] + c["offset"]) // satasset_mesh_texture.SRCA_UNIT] = c
	regions = []
	for index, face in enumerate(faces):
		if face["srca"] is None:
			continue
		c = srca_chars.get(face["srca"])
		if c is None:
			continue
		w, h = c["rect"][2], c["rect"][3]
		word = None
		uniform = True
		for y in range(h // FILL_INSET, h - h // FILL_INSET):
			for x in range(w // FILL_INSET, w - w // FILL_INSET):
				value = c["words"][y * w + x]
				if word is None:
					word = value
				elif value != word:
					uniform = False
		if not uniform or word is None:
			continue
		topleft = mic3d._find_box(_sub_quad(face["vertices"]), faces[index + 1:])
		if topleft is None:
			continue
		px, py = topleft
		regions.append({"name": "frame: " + face["name"], "x": px, "y": py,
			"w": mic3d.REGION_SIZE, "h": mic3d.REGION_SIZE,
			"rgb555": [word & 31, (word >> 5) & 31, (word >> 10) & 31]})
	return regions


def apply_texture_control(vram, proj, view, characters, control):
	"""Put one fault in the dumped list for a textured face: the first drawn face with a character is the
	one moved. Returns the changed VRAM and the text a FAIL line must hold. A fault with no textured face
	drawn is refused, since it would check nothing."""
	face = None
	for f in proj["faces"]:
		if f["srca"] is not None:
			face = f
			break
	if face is None:
		raise SystemExit("model: --control %s needs a textured face drawn" % control)
	t, n = face["table"], face["name"]
	if control == "srca_moved":
		offset = mic3d._field(t, "SRCA")
		word = int.from_bytes(vram[offset:offset + 2], "big") + CONTROL_SRCA_STEP
		name = "VDP1 table %d (%s) CMDSRCA" % (t, n)
	elif control == "flip_toggled":
		offset = mic3d._field(t, "CTRL")
		word = int.from_bytes(vram[offset:offset + 2], "big") ^ projection.CTRL_FLIP_H
		name = "VDP1 table %d (%s) CMDCTRL" % (t, n)
	else:
		offset = view["TEXTURE_VRAM"] + characters[0]["offset"]
		word = int.from_bytes(vram[offset:offset + 2], "big") ^ CONTROL_TEXEL_BIT
		name = "VDP1 VRAM character 0"
	out = bytearray(vram)
	out[offset:offset + 2] = (word & 0xFFFF).to_bytes(2, "big")
	return bytes(out), name


def main(argv):
	parser = argparse.ArgumentParser(description="Check the model_house disc's VDP1 command list and frame "
		"against a float projection of house.obj.")
	parser.add_argument("cue", help="the disc image (.cue)")
	chipcheck.add_emulator_args(parser)
	parser.add_argument("--out", help="output directory (default: <disc folder>/<disc stem>.model)")
	parser.add_argument("--control",
		choices=tuple(mic3d.CONTROLS) + ("srca_moved", "flip_toggled", "texel_changed"),
		help="put a fault in the dumped list; the check must fail and name the table")
	which = parser.add_mutually_exclusive_group()
	which.add_argument("--obj", help="house.obj or house_textured.obj (default: beside this script)")
	which.add_argument("--gltf", help="a glTF 2.0 model, house_tri.glb or house_tri.gltf (#141), read with this "
		"script's own reader")
	parser.add_argument("--view", help="view.h (default: beside this script)")
	args = parser.parse_args(argv)

	here = pathlib.Path(__file__).resolve().parent
	view = chipcheck.read_scene(str(pathlib.Path(args.view) if args.view else here / "view.h"))
	if args.gltf:
		points, faces, characters = read_gltf_model(pathlib.Path(args.gltf))
	else:
		points, faces, characters = read_model(pathlib.Path(args.obj) if args.obj else here / "house.obj")
	try:
		proj = projection.project(scene_of(view, points, faces, characters))
	except projection.Undecidable as e:
		print("model: the house can't be decided: %s" % e)
		return 2

	for cull in ("back face", "near", "far", "off screen"):
		print("cull %-10s %s" % (cull + ":", ", ".join(proj["culled"][cull]) or "none"))
	print("drawn: %s" % ", ".join("%s (table %d, depth %s)" % (f["name"], f["table"], "/".join(map(str, f["depth"])))
		for f in proj["faces"]))
	# The winding is part of what the model must keep: the back face cull must take a face, and this view
	# puts the whole house in sight, so no other cull may take one.
	if not proj["culled"]["back face"]:
		print("model: the house is not drawn single-sided: no face is wound away from the camera, so the "
			"back face cull takes none")
		return 2
	# libmic3d floors each screen corner to a whole pixel from fix16; a float corner within the projection's
	# slack of a whole pixel could be floored to either side of it, a pixel and a little from the float
	# value, so such a view is refused rather than judged (#85: a corner at y -32.99 was drawn at -34).
	edges = ["%s corner %s (%.3f, %.3f)" % (f["name"], "ABCD"[k], x, y) for f in proj["faces"]
		for k, (x, y) in enumerate(f["vertices"])
		if min(abs(x - round(x)), abs(y - round(y))) < projection.VERTEX_SLACK]
	if edges:
		print("model: corners within %.2f of a whole pixel, where fix16's floor could go either way: %s" % (
			projection.VERTEX_SLACK, "; ".join(edges)))
		return 2
	seen = [c for c in ("near", "far", "off screen") if proj["culled"][c]]
	if seen:
		print("model: the house does not fit in sight: %s" % "; ".join(
			"the %s cull takes %s" % (c, ", ".join(proj["culled"][c])) for c in seen))
		return 2

	disc = pathlib.Path(args.cue)
	out = pathlib.Path(args.out) if args.out else disc.resolve().parent / (disc.stem + ".model")
	out.mkdir(parents=True, exist_ok=True)
	regions = mic3d.frame_regions(proj["faces"])
	textured = textured_regions(proj["faces"], characters, view)
	if characters and not textured:
		print("model: no textured face shows a region of its character's colour")
		return 2
	regions += textured
	if not regions:
		print("model: no untextured face shows a region of its own colour")
		return 2
	(out / "expected.json").write_text(json.dumps({"frames": mic3d.FRAMES, "regions": regions}, indent=1))

	code, fail_lines, stderr = chipcheck.run_frame("model", args, str(disc), out)
	dump = chipcheck.read_dump("model", out, stderr)
	must_name = None
	if args.control:
		if args.control in mic3d.CONTROLS:
			dump["vdp1-vram"], must_name = mic3d.apply_control(dump["vdp1-vram"], proj, args.control)
		else:
			dump["vdp1-vram"], must_name = apply_texture_control(dump["vdp1-vram"], proj, view, characters,
				args.control)
		print("control %s: %s" % (args.control, must_name))
	failed, lines = chipcheck.compare_memory(dump, memory_checks(proj, view, characters))
	fail_lines += lines
	for line in mic3d.check_order(dump["vdp1-vram"], proj) + mic3d.check_vertices(dump["vdp1-vram"], proj):
		print(line)
		fail_lines.append(line)
	failed = failed or code != 0 or bool(fail_lines)

	if must_name:
		if not any(must_name in line for line in fail_lines):
			print("control: no FAIL line names %s" % must_name)
			return 1
		print("control: failed as it must, naming %s" % must_name)
		return 0
	print("model: passed" if not failed else "model: failed")
	return 1 if failed else 0


if __name__ == "__main__":
	sys.exit(main(sys.argv[1:]))
