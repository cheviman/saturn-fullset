# Name:         model.py
# Description:  #85's check: the disc model_house (main.c) draws house.obj, which satasset's mesh format
#               converted, with libmic3d. This script reads house.obj, house.mtl and view.h itself, projects
#               the model in floating point (projection.py) and checks the command list libmic3d left in
#               VDP1 VRAM the way #109's check sdk/tests/mic3d/mic3d.py does: the link order, each table's
#               CMDCTRL, CMDPMOD, CMDCOLR and CMDGRDA, the vertices within one pixel, and the inside of each
#               untextured face in the frame. It says which faces each cull removed. --control moves one
#               vertex or swaps two faces in the dumped list, and the check must fail naming the table.
# Version:      0.1.0
# Created:      21-11-2026
# Modified:     21-11-2026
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
import sys

_HERE = pathlib.Path(__file__).resolve().parent
_TESTS = _HERE.parent
sys.path.insert(0, str(_TESTS))
sys.path.insert(0, str(_TESTS / "mic3d"))

import chipcheck
import projection
import mic3d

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
	"""The Kd of every material of an MTL file, into materials (name -> (r, g, b) or None)."""
	material = None
	for parts in _statements(path):
		kind = parts[0]
		if kind == "newmtl":
			material = parts[1]
			materials.setdefault(material, None)
		elif kind == "Kd" and material is not None:
			materials[material] = (float(parts[1]), float(parts[2]), float(parts[3]))


def read_model(obj_path):
	"""house.obj and its materials, read independently of satasset (which is what the test checks): the
	points (every v, in file order) and the faces (every f, in file order), each face {"indices": four
	0-based vertex indices, a triangle repeating its third, "colr": its material's CMDCOLR}.

	Reads v, f, mtllib and usemtl of the OBJ, newmtl and Kd of the MTL files; every other statement is
	skipped, since none of them reaches the VDP1.
	"""
	obj_path = pathlib.Path(obj_path)
	materials = {}
	points = []
	faces = []
	material = None
	for parts in _statements(obj_path):
		kind = parts[0]
		if kind == "v":
			points.append((float(parts[1]), float(parts[2]), float(parts[3])))
		elif kind == "f":
			indices = [_vertex_index(t, len(points)) for t in parts[1:]]
			if len(indices) == 3:
				indices.append(indices[2])
			elif len(indices) != 4:
				raise ValueError("%s: a face of %d corners" % (obj_path, len(indices)))
			faces.append({"indices": indices, "colr": _color_word(materials.get(material))})
		elif kind == "mtllib":
			for name in parts[1:]:
				path = pathlib.Path(name)
				_read_mtl(path if path.is_absolute() else obj_path.parent / name, materials)
		elif kind == "usemtl":
			material = parts[1]
	return points, faces


def scene_of(view, points, faces):
	"""projection.project's scene (its docstring) from view.h's values and the model: one mesh "house", its
	points, the turn about Y and the translation, and a polygon a face, named "face N" in the OBJ's order."""
	polygons = []
	for i, face in enumerate(faces):
		polygons.append({"name": "face %d" % i, "indices": face["indices"],
			"sort": SORT_CENTER, "plane": PLANE_SINGLE, "textured": TEXTURED_NONE,
			"ctrl": CMDCTRL_POLYGON, "pmod": CMDPMOD_POLYGON, "colr": face["colr"],
			"texture_slot": 0, "shading_slot": 0})
	mesh = {"name": "house", "points": points, "rotation": projection.rot_y(view["TURN"]),
		"translation": (view["TRANSLATION_X"], view["TRANSLATION_Y"], view["TRANSLATION_Z"]),
		"polygons": polygons}
	camera = ((view["CAMERA_X"], view["CAMERA_Y"], view["CAMERA_Z"]),
		(view["TARGET_X"], view["TARGET_Y"], view["TARGET_Z"]),
		(view["UP_X"], view["UP_Y"], view["UP_Z"]))
	return {"fov": view["FOV_ANGLE"], "near_level": view["NEAR_LEVEL"], "far_level": view["FAR_LEVEL"],
		"sort_count": view["SORT_LIST_COUNT"], "camera": camera, "gst_vram": view["GST_VRAM"],
		"textures": [], "meshes": [mesh]}


def memory_checks(proj):
	"""The words of VDP1 VRAM that hold one value: the preamble's tables and every drawn face's fields but
	its vertices. mic3d.py's memory_checks without the texture and the Gouraud tables, which this disc
	loads neither of."""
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
		if f["link"] is not None:
			# The last face returns (jump return), so its CMDLINK is not read and not checked.
			out.append(mic3d._chk("VDP1 table %d (%s) CMDLINK" % (t, n), mic3d._field(t, "LINK"),
				f["link"] * mic3d.LINK_UNIT_TABLES))
	return out


def main(argv):
	parser = argparse.ArgumentParser(description="Check the model_house disc's VDP1 command list and frame "
		"against a float projection of house.obj.")
	parser.add_argument("htmlsaturn", help="htmlsaturn checkout directory")
	parser.add_argument("cue", help="the disc image (.cue)")
	parser.add_argument("--bios", help="us, eur, jp or a BIOS path")
	parser.add_argument("--out", help="output directory (default: <disc folder>/<disc stem>.model)")
	parser.add_argument("--control", choices=mic3d.CONTROLS,
		help="put a fault in the dumped list; the check must fail and name the table")
	parser.add_argument("--obj", help="house.obj (default: beside this script)")
	parser.add_argument("--view", help="view.h (default: beside this script)")
	args = parser.parse_args(argv)

	here = pathlib.Path(__file__).resolve().parent
	view = chipcheck.read_scene(str(pathlib.Path(args.view) if args.view else here / "view.h"))
	points, faces = read_model(pathlib.Path(args.obj) if args.obj else here / "house.obj")
	try:
		proj = projection.project(scene_of(view, points, faces))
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
	if not regions:
		print("model: no untextured face shows a region of its own colour")
		return 2
	(out / "expected.json").write_text(json.dumps({"frames": mic3d.FRAMES, "regions": regions}, indent=1))

	code, fail_lines, stderr = chipcheck.run_frame_mjs("model", args.htmlsaturn, str(disc), out, args.bios,
		here.parent / "frame.mjs")
	dump = chipcheck.read_dump("model", out, stderr)
	must_name = None
	if args.control:
		dump["vdp1-vram"], must_name = mic3d.apply_control(dump["vdp1-vram"], proj, args.control)
		print("control %s: %s" % (args.control, must_name))
	failed, lines = chipcheck.compare_memory(dump, memory_checks(proj))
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
