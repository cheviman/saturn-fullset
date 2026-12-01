# Name:         mic3d.py
# Description:  libmic3d's test (#109). Reads the scene from scene.h, projects it in floating point
#               (projection.py) at the frame the disc holds, runs the disc on the emulator and
#               checks the command list libmic3d left in VDP1 VRAM: the link order, each table's CMDCTRL,
#               CMDPMOD, CMDCOLR, CMDSRCA, CMDSIZE, CMDGRDA and CMDLINK, the vertices within one pixel, and
#               the inside of each untextured face in the frame. It says which faces each cull removed.
#               --control moves one vertex or swaps two faces in the dumped list, and the check must fail
#               naming the table. --light-case (#110) checks a lit disc: each face's Gouraud table libmic3d
#               worked out, against the lights and normals of scene.h; --control gouraud_wrapped puts a
#               wrapped channel where a vertex faces away from every light. --near-case (#112) checks a near
#               disc: the near floor of scene.h cut by the near plane, each cut face's quads, and the Gouraud
#               tables libmic3d works out for a cut Gouraud face, and (#142) the floor in front with a corner
#               past the VDP1's coordinates, cut by the guard planes. --pool-case (#144) checks a pool disc:
#               a pool of Gouraud tables one short of the lit faces must stop libmic3d on its pool's assert, naming
#               the pool's size and what was asked, with nothing written past the pool; a pool of exactly
#               their count must pass as a lit disc does, with no assert; a disc with no light_gst_set call
#               (#148, SCENE_POOL_UNSET) lights the scene with __light_init's empty pool and must stop on the
#               same assert, "1 Gouraud tables asked, 0 held", with none of the program's tables written. It
#               reports the master's and the slave's time for the held frame, which the disc leaves in VDP2
#               VRAM (frame_time.h, #114). --fov-case (#137) checks a field of view disc: the scene drawn
#               with its row's field of view and far level, so the view distance and the near and far planes
#               taken from it are the textbook ones at angles other than 90 degrees. --turn-case (#143) checks a
#               turn disc: an unlit Gouraud face of four colours that libmic3d turns, each colour at the corner
#               the model gives it, in the frame (a region near each corner on the screen) and in the table the
#               face's CMDGRDA points at; the controls, the face unturned; --control gouraud_unturned puts the
#               face's table back in the model's order and the check must fail naming it. --ortho-case (#145)
#               checks an orthographic disc: the near floor alone, drawn with the orthographic camera, cut by
#               the near plane and by the orthographic camera's own guard planes. --cmdt-case (#312) checks a
#               command disc: a Gouraud polygon of the program's own, inserted with render_cmdt_insert, which turns
#               it, each colour at the corner the program gave it, in the frame and in the table its CMDGRDA points
#               at, as --turn-case checks the turn face; the controls, the command unturned; for every row, the
#               command's whole table in VDP1 VRAM is the program's but for the words libmic3d sets (its jump mode
#               and link, the pre-clipping bit, the flips, the corners' order and CMDGRDA when it turns it), and
#               the program's own Gouraud table is as it put it.
#               --mode-case (#111) checks a mode disc: the near disc's scene, or with --mode-ortho the
#               orthographic one's, in its display mode, everything worked out from the mode's figures
#               (projection.py display_mode): besides what a near disc checks, the clear polygon's corners, each
#               line of the frame's regions on its own in double-density interlace, and the colours through
#               colour RAM where the frame buffer has 8 bits a dot.
# Version:      0.11.0
# Created:      21-11-2026
# Modified:     30-11-2026
# Author:       Sebastian Toyos

import argparse
import json
import math
import os
import pathlib
import re
import sys

sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
import chipcheck
import framecheck
import projection

# The samples' count; the BIOS boot takes most of it, and the program reaches its frame long before.
FRAMES = 900
# The issue's tolerance: a vertex within one pixel of the float projection (fix16 against float).
VERTEX_TOLERANCE = 1.0
# A control's move of one vertex: two pixels, past the tolerance.
CONTROL_MOVE = 2

# libmic3d's preamble (render.c _vdp1_init): system clip at (SCREEN_WIDTH - 1, SCREEN_HEIGHT - 1), local
# coordinates at the screen's centre. CMDCTRL Comm bits 3-0 (VDP1 User's Manual): 0x9 system clip, 0xA
# local coordinates, 0x4 polygon; END bit 15.
COMM_SYSTEM_CLIP = 0x9
COMM_LOCAL = 0xA
COMM_POLYGON = 0x4
CTRL_COMM_JP_MASK = 0xF00F
CTRL_END = 0x8000
LINK_UNIT_TABLES = projection.TABLE_SIZE // projection.ADDRESS_UNIT

# scene.h's table columns (its comments name them).
MESH_FIRST_POINT, MESH_POINT_COUNT, MESH_FIRST_POLYGON, MESH_POLYGON_COUNT = 0, 1, 2, 3
MESH_TX, MESH_TY, MESH_TZ, MESH_TILT, MESH_TURN = 4, 5, 6, 7, 8
POLYGON_P0, POLYGON_SORT, POLYGON_PLANE, POLYGON_TEXTURED = 0, 4, 5, 6
POLYGON_CTRL, POLYGON_PMOD, POLYGON_COLR, POLYGON_TEXTURE_SLOT, POLYGON_SHADING_SLOT = 7, 8, 9, 10, 11
POINT_FIELDS = 3
CORNERS = 4
GST_TABLE_WORDS = 4

CONTROLS = ("vertex_moved", "faces_swapped", "gouraud_wrapped", "gouraud_unturned")
# scene.h's scene_light_cases columns, and its directions as fix16 (65536 is 1.0).
LIGHT_CASE_LIGHTING, LIGHT_CASE_MASK = 0, 1
# scene.h's scene_near_cases columns (#112): the near floor's z, the light case or SCENE_NEAR_UNLIT, and
# (#142) the near floor's x.
NEAR_CASE_Z, NEAR_CASE_LIGHT_CASE, NEAR_CASE_X = 0, 1, 2
# scene.h's scene_pool_cases columns (#144): the light case, the size of light_gst_set's pool in tables.
POOL_CASE_LIGHT_CASE, POOL_CASE_COUNT = 0, 1
# scene.h's scene_fov_cases columns (#137): the field of view, the far level, the culls the scene can't reach
# at that angle (SCENE_FOV_NO_FAR and SCENE_FOV_NO_OFF_SCREEN or'ed).
FOV_CASE_ANGLE, FOV_CASE_FAR_LEVEL, FOV_CASE_NO_CULLS = 0, 1, 2
# scene.h's scene_turn_cases columns (#143): the turn face's x, y and z, how libmic3d turns it (SCENE_TURN_LR and
# SCENE_TURN_TB or'ed).
TURN_CASE_X, TURN_CASE_Y, TURN_CASE_Z, TURN_CASE_TURNED = 0, 1, 2, 3
# scene.h's scene_cmdt_cases columns (#312): corner k's x at CMDT_CASE_CORNERS + 2 k and its y after it, how
# render_cmdt_insert turns the command (SCENE_TURN_LR and SCENE_TURN_TB or'ed).
CMDT_CASE_CORNERS, CMDT_CASE_TURNED = 0, 8
# scene.h's scene_ortho_cases columns (#145): the scale (a raw fix16), the near floor's z, y and x.
ORTHO_CASE_SCALE, ORTHO_CASE_Z, ORTHO_CASE_Y, ORTHO_CASE_X = 0, 1, 2, 3
FIX16_ONE = 65536
# scene.h's scene_mode_cases columns (#111): a PAL console's, and TVMD's HRESO, VRESO and LSMD.
MODE_PAL, MODE_HRESO, MODE_VRESO, MODE_LSMD = 0, 1, 2, 3
# VDP1 User's Manual (ST-013-R3), CMDCTRL's JP bits: 6, skip call: the clear polygon isn't drawn and the sorted
# list is called all the same.
CTRL_JP_SKIP_CALL = 0x6000
# The clear polygon at 352x224, whatever the TV (#381): the row libmic3d always had there, not the manual's.
CLEAR_KNOWN_SCREEN, CLEAR_KNOWN_ROW, CLEAR_KNOWN_ISSUE = (352, 224), 182, "#381"
# The emulators don't draw a shape with an edge longer than this, across or down (#146, emu/src/vdp1/vdp1.cpp
# _iterateLine): its region in the frame is checked apart, and one it leaves out is known.
DRAWN_EDGE_MAX, DRAWN_EDGE_ISSUE = 999, "#146"
# A vertex of a mode disc: one libmic3d's floor takes off, and what its fix16 can be off before it, as
# subdivide.py's, since a corner the guard planes make is far off the screen.
MODE_VERTEX_TOLERANCE = VERTEX_TOLERANCE + projection.VERTEX_SLACK
# A mode disc's frames: a PAL console's BIOS takes longer in frames than an NTSC one's (tests/modes/modes.py).
MODE_FRAMES = 1200


def scene_mode(s, mode_case):
	"""projection.display_mode's mode for a row of scene_mode_cases (#111), which must be one the manuals allow."""
	row = s["mode_cases"][mode_case * s["MODE_CASE_FIELDS"]:(mode_case + 1) * s["MODE_CASE_FIELDS"]]
	mode = projection.display_mode(row[MODE_PAL], row[MODE_HRESO], row[MODE_VRESO], row[MODE_LSMD])
	if mode is None:
		raise SystemExit("mic3d: mode case %d is a combination the manuals don't allow: %s" % (mode_case, row))
	return mode


def mode_name(mode):
	"""A mode in words: its console, the frame's size and its interlace."""
	tv = "exclusive" if mode["hdtv"] else "PAL" if mode["pal"] else "NTSC"
	return "%s %dx%d%s" % ((tv,) + mode["display"] + (mode["interlace"],))


def byte_scene(s, scene):
	"""The scene as the mode discs draw it with 8 bits a dot (#111, scene.h SCENE_BYTE_*, main.c _mode_byte_set):
	each untextured face's CMDCOLR its colour RAM entry, the textured ones in colour mode 4, no colour calculation.
	Returns the RGB word each entry of colour RAM holds."""
	colors = {}
	k = {}
	for p in range(len(s["polygons"]) // s["POLYGON_FIELDS"]):
		k[p] = s["polygons"][p * s["POLYGON_FIELDS"] + POLYGON_COLR]
		colors[s["BYTE_POLYGON_CODE"] + p] = k[p]
	for mesh in scene["meshes"]:
		for poly in mesh["polygons"]:
			poly["pmod"] = (poly["pmod"] & ~s["BYTE_PMOD_MASK"]) | (s["BYTE_PMOD_TEXTURE"] if poly["textured"]
				else s["BYTE_PMOD_POLYGON"])
			if not poly["textured"]:
				poly["colr"] = s["BYTE_POLYGON_CODE"] + poly["row"]
	return colors


def byte_texture(s):
	"""The texture's words with 8 bits a dot: dot i is colour RAM entry SCENE_BYTE_TEXEL_CODE + i, two a word."""
	codes = [s["BYTE_TEXEL_CODE"] + i for i in range(s["TEXTURE_WIDTH"] * s["TEXTURE_HEIGHT"])]
	return [a << 8 | b for a, b in zip(codes[::2], codes[1::2])]


def scene_at(s, frame, light_case=None, near_case=None, fov_case=None, turn_case=None, ortho_case=None,
		cmdt_case=None):
	"""projection.project's scene from scene.h's values at one frame; with light_case, a row of
	scene_light_cases, its lighting too; with near_case, a row of scene_near_cases (#112), the near floor
	too, at the row's z, as main.c draws it after the scene's own meshes; with fov_case, a row of
	scene_fov_cases (#137), the row's field of view and far level in place of the scene's; with turn_case, a
	row of scene_turn_cases (#143), the turn face too, at the row's place, after the scene's own meshes, and
	its Gouraud table among the program's; with ortho_case, a row of scene_ortho_cases (#145), the near floor
	alone at the row's z, y and x, drawn with the orthographic camera at the row's scale; with cmdt_case, a row
	of scene_cmdt_cases (#312), the program's command after the scene's own meshes, at the row's corners."""
	meshes = []
	if ortho_case is not None:
		ortho = s["ortho_cases"][ortho_case * s["ORTHO_CASE_FIELDS"]:(ortho_case + 1) * s["ORTHO_CASE_FIELDS"]]
		rows = [s["NEAR_MESH"]]
	else:
		ortho = None
		rows = (list(range(s["MESH_COUNT"])) + ([s["NEAR_MESH"]] if near_case is not None else [])
			+ ([s["TURN_MESH"]] if turn_case is not None else []))
	for m in rows:
		row = list(s["meshes"][m * s["MESH_FIELDS"]:(m + 1) * s["MESH_FIELDS"]])
		if ortho is not None:
			row[MESH_TZ], row[MESH_TY], row[MESH_TX] = (ortho[ORTHO_CASE_Z], ortho[ORTHO_CASE_Y],
				ortho[ORTHO_CASE_X])
		elif m == s["NEAR_MESH"]:
			row[MESH_TZ] = s["near_cases"][near_case * s["NEAR_CASE_FIELDS"] + NEAR_CASE_Z]
			row[MESH_TX] = s["near_cases"][near_case * s["NEAR_CASE_FIELDS"] + NEAR_CASE_X]
		if m == s["TURN_MESH"]:
			turn = s["turn_cases"][turn_case * s["TURN_CASE_FIELDS"]:(turn_case + 1) * s["TURN_CASE_FIELDS"]]
			row[MESH_TX], row[MESH_TY], row[MESH_TZ] = turn[TURN_CASE_X], turn[TURN_CASE_Y], turn[TURN_CASE_Z]
		first = row[MESH_FIRST_POINT]
		points = [tuple(s["points"][(first + i) * POINT_FIELDS:(first + i + 1) * POINT_FIELDS])
			for i in range(row[MESH_POINT_COUNT])]
		polygons = []
		for p in range(row[MESH_POLYGON_COUNT]):
			k = row[MESH_FIRST_POLYGON] + p
			r = s["polygons"][k * s["POLYGON_FIELDS"]:(k + 1) * s["POLYGON_FIELDS"]]
			polygons.append({"name": "polygon %d" % p, "row": k, "indices": r[POLYGON_P0:POLYGON_P0 + CORNERS],
				"sort": r[POLYGON_SORT], "plane": r[POLYGON_PLANE], "textured": r[POLYGON_TEXTURED],
				"ctrl": r[POLYGON_CTRL], "pmod": r[POLYGON_PMOD], "colr": r[POLYGON_COLR],
				"texture_slot": r[POLYGON_TEXTURE_SLOT], "shading_slot": r[POLYGON_SHADING_SLOT]})
		# main.c: fix16_mat33_x_rotate(tilt) then fix16_mat33_y_rotate(turn * frame) on the identity, each
		# a product on the right; the angle is an angle_t, so the turn wraps at a whole turn.
		rotation = projection.mat_mul(projection.rot_x(row[MESH_TILT]), projection.rot_y(row[MESH_TURN] * frame))
		meshes.append({"name": "mesh %d" % m, "points": points, "rotation": rotation,
			"translation": (row[MESH_TX], row[MESH_TY], row[MESH_TZ]), "polygons": polygons,
			"normals": mesh_normals(s, row)})
	camera = ((s["CAMERA_X"], s["CAMERA_Y"], s["CAMERA_Z"]), (s["TARGET_X"], s["TARGET_Y"], s["TARGET_Z"]),
		(s["UP_X"], s["UP_Y"], s["UP_Z"]))
	fov, far_level = s["FOV_ANGLE"], s["FAR_LEVEL"]
	if fov_case is not None:
		row = s["fov_cases"][fov_case * s["FOV_CASE_FIELDS"]:(fov_case + 1) * s["FOV_CASE_FIELDS"]]
		fov, far_level = row[FOV_CASE_ANGLE], row[FOV_CASE_FAR_LEVEL]
	# The program's Gouraud tables by slot: scene_gouraud's from slot 0, and a turn disc's (#143) the turn
	# face's at SCENE_TURN_GST_SLOT.
	tables = {t: tuple(s["gouraud"][t * GST_TABLE_WORDS:(t + 1) * GST_TABLE_WORDS]) for t in range(s["GST_COUNT"])}
	if turn_case is not None:
		tables[s["TURN_GST_SLOT"]] = tuple(s["turn_gouraud"])
	scene = {"fov": fov, "near_level": s["NEAR_LEVEL"], "far_level": far_level,
		"sort_count": s["SORT_LIST_COUNT"], "camera": camera, "gst_vram": s["GST_VRAM"],
		"textures": [(s["TEXTURE_VRAM"], s["TEXTURE_WIDTH"], s["TEXTURE_HEIGHT"])], "meshes": meshes,
		"lighting": scene_lighting(s, light_case),
		"gouraud_tables": tables,
		"light_vram": s["LIGHT_GST_VRAM"]}
	if ortho is not None:
		scene["ortho_scale"] = ortho[ORTHO_CASE_SCALE]
	if cmdt_case is not None:
		# main.c: the command's CMDGRDA is the turn face's table (vdp1_cmdt_gouraud_base_set: the address / 8,
		# its low 16 bits), the corners the row's, the depth a whole unit of view-space z.
		row = s["cmdt_cases"][cmdt_case * s["CMDT_CASE_FIELDS"]:(cmdt_case + 1) * s["CMDT_CASE_FIELDS"]]
		scene["cmdts"] = [{"name": CMDT_FACE,
			"vertices": [(row[CMDT_CASE_CORNERS + 2 * k], row[CMDT_CASE_CORNERS + 2 * k + 1]) for k in range(CORNERS)],
			"depth_z": s["CMDT_DEPTH_Z"], "ctrl": s["CMDT_CTRL"], "pmod": s["CMDT_PMOD"], "colr": s["CMDT_COLR"],
			"grda": (s["GST_VRAM"] // projection.ADDRESS_UNIT + s["TURN_GST_SLOT"]) & 0xFFFF,
			"gouraud": tuple(s["turn_gouraud"])}]
	return scene


def _chk(name, offset, value, mask=0xFFFF):
	return {"name": name, "space": "vdp1-vram", "offset": offset,
		"expected": (value & mask).to_bytes(2, "big"), "mask": mask.to_bytes(2, "big")}


def _field(table, field):
	return table * projection.TABLE_SIZE + chipcheck.CMD[field]


def memory_checks(s, proj):
	"""The words of VDP1 VRAM that hold one value: the preamble's tables, every drawn face's fields but its
	vertices, the texture and the Gouraud tables."""
	out = []
	mode = proj["mode"]
	t = projection.TABLE_SYSTEM_CLIP
	out.append(_chk("VDP1 table %d (system clip) CMDCTRL" % t, _field(t, "CTRL"), COMM_SYSTEM_CLIP, CTRL_COMM_JP_MASK))
	out.append(_chk("VDP1 table %d (system clip) CMDXC" % t, _field(t, "XC"), mode["width"] - 1))
	out.append(_chk("VDP1 table %d (system clip) CMDYC" % t, _field(t, "YC"), mode["height"] - 1))
	t = projection.TABLE_LOCAL
	out.append(_chk("VDP1 table %d (local coordinates) CMDCTRL" % t, _field(t, "CTRL"), COMM_LOCAL, CTRL_COMM_JP_MASK))
	out.append(_chk("VDP1 table %d (local coordinates) CMDXA" % t, _field(t, "XA"), mode["width"] // 2))
	out.append(_chk("VDP1 table %d (local coordinates) CMDYA" % t, _field(t, "YA"), mode["height"] // 2))
	t = projection.TABLE_SUBR
	if proj["faces"]:
		# render_end: the clear polygon calls the sorted list (jump call), its link the first face. Where the erase
		# reaches every row it isn't drawn (skip call, #111).
		out.append(_chk("VDP1 table %d (clear polygon) CMDCTRL" % t, _field(t, "CTRL"),
			(projection.CTRL_JP_CALL if clear_row(mode) < mode["height"] else CTRL_JP_SKIP_CALL) | COMM_POLYGON,
			CTRL_COMM_JP_MASK))
		out.append(_chk("VDP1 table %d (clear polygon) CMDLINK" % t, _field(t, "LINK"),
			proj["subr_link"] * LINK_UNIT_TABLES))
	t = projection.TABLE_END
	out.append(_chk("VDP1 table %d (end) CMDCTRL" % t, _field(t, "CTRL"), CTRL_END, CTRL_END))
	for f in proj["faces"]:
		t, n = f["table"], f["name"]
		for field in ("CTRL", "PMOD", "COLR", "GRDA"):
			out.append(_chk("VDP1 table %d (%s) CMD%s" % (t, n, field), _field(t, field), f[field.lower()]))
		if f["srca"] is not None:
			out.append(_chk("VDP1 table %d (%s) CMDSRCA" % (t, n), _field(t, "SRCA"), f["srca"]))
			out.append(_chk("VDP1 table %d (%s) CMDSIZE" % (t, n), _field(t, "SIZE"), f["size"]))
		if f["link"] is not None:
			# The last face returns (jump return), so its CMDLINK is not read and not checked.
			out.append(_chk("VDP1 table %d (%s) CMDLINK" % (t, n), _field(t, "LINK"), f["link"] * LINK_UNIT_TABLES))
	out.append({"name": "VDP1 VRAM texture", "space": "vdp1-vram", "offset": s["TEXTURE_VRAM"],
		"expected": b"".join(w.to_bytes(2, "big") for w in s["texture"]),
		"mask": b"\xff" * (2 * len(s["texture"]))})
	out.append({"name": "VDP1 VRAM Gouraud tables", "space": "vdp1-vram", "offset": s["GST_VRAM"],
		"expected": b"".join(w.to_bytes(2, "big") for w in s["gouraud"][:s["GST_COUNT"] * GST_TABLE_WORDS]),
		"mask": b"\xff" * (2 * s["GST_COUNT"] * GST_TABLE_WORDS)})
	return out


def clear_row(mode):
	"""The clear polygon's first row: the first the VDP1's erase isn't sure to reach, but for the one screen where
	libmic3d keeps another (#381)."""
	if (mode["width"], mode["height"]) == CLEAR_KNOWN_SCREEN:
		return CLEAR_KNOWN_ROW
	return mode["erased"]


def check_clear(vram, mode):
	"""The clear polygon's corners (#111): the whole width, from its first row to the screen's bottom, with the
	origin at the centre. Returns FAIL lines, and prints where libmic3d's row is known not to be the manual's."""
	row = clear_row(mode)
	name = "VDP1 table %d (clear polygon) corners" % projection.TABLE_SUBR
	if row >= mode["height"]:
		print("ok   %s: not drawn, the erase reaches every row" % name)
		return []
	half_w, half_h = mode["width"] // 2, mode["height"] // 2
	left, right, top, bottom = -half_w, half_w - 1, row - half_h, half_h - 1
	want = [(left, top), (right, top), (right, bottom), (left, bottom)]
	got = [(chipcheck.table_sword(vram, projection.TABLE_SUBR, "X" + c),
		chipcheck.table_sword(vram, projection.TABLE_SUBR, "Y" + c)) for c in "ABCD"]
	if got != want:
		return ["FAIL %s: got %s, expected %s (from row %d)" % (name, got, want, row)]
	print("ok   %s: from row %d of %d" % (name, row, mode["height"]))
	if row != mode["erased"]:
		print("known %s: the manual's erase is sure of rows 0 to %d, the polygon starts at %d (%s)" % (name,
			mode["erased"] - 1, row, CLEAR_KNOWN_ISSUE))
	return []


def check_order(vram, proj):
	"""The tables the VDP1 reads, from table 0, against the expected list: the preamble, the faces in the
	sort's order, the end. Returns FAIL lines."""
	fails = []
	walked, broken = chipcheck.walk_list(vram)
	if broken:
		fails.append("FAIL VDP1 list: %s (read so far: tables %s)" % (broken, " ".join(str(t) for t, _ in walked)))
	got = [t for t, _ in walked if t not in (projection.TABLE_SYSTEM_CLIP, projection.TABLE_LOCAL,
		projection.TABLE_SUBR, projection.TABLE_END)]
	exp = [f["table"] for f in proj["faces"]]
	names = {f["table"]: f["name"] for f in proj["faces"]}
	for i in range(max(len(got), len(exp))):
		g = got[i] if i < len(got) else None
		e = exp[i] if i < len(exp) else None
		if g == e:
			continue
		if e is None:
			fails.append("FAIL VDP1 link order: position %d is table %d (CMDCOLR 0x%04X), past the %d faces "
				"expected" % (i, g, chipcheck.table_word(vram, g, "COLR"), len(exp)))
		elif g is None:
			fails.append("FAIL VDP1 link order: position %d: the list ends, expected table %d (%s)" % (i, e, names[e]))
		elif g in names:
			fails.append("FAIL VDP1 link order: position %d is table %d, expected table %d (%s)" % (i, g, e, names[e]))
		else:
			# A table the projection has no face for: its colour says which face of scene.h it holds.
			fails.append("FAIL VDP1 link order: position %d is table %d (CMDCOLR 0x%04X), no face expected there; "
				"expected table %d (%s)" % (i, g, chipcheck.table_word(vram, g, "COLR"), e, names[e]))
	if not fails:
		print("ok   VDP1 link order: %s" % " ".join(str(t) for t in exp))
	return fails


def check_vertices(vram, proj, tolerance=VERTEX_TOLERANCE):
	"""Each face's four corners within tolerance of the projection. Returns FAIL lines."""
	fails = []
	for f in proj["faces"]:
		bad = []
		for k, (x, y) in enumerate(f["vertices"]):
			c = "ABCD"[k]
			gx, gy = chipcheck.table_sword(vram, f["table"], "X" + c), chipcheck.table_sword(vram, f["table"], "Y" + c)
			if abs(gx - x) > tolerance or abs(gy - y) > tolerance:
				bad.append("CMDX%s/CMDY%s got (%d, %d), expected (%.2f, %.2f)" % (c, c, gx, gy, x, y))
		if bad:
			fails.append("FAIL VDP1 table %d (%s) vertices: %s" % (f["table"], f["name"], "; ".join(bad)))
		else:
			print("ok   VDP1 table %d (%s) vertices" % (f["table"], f["name"]))
	return fails


def apply_control(vram, proj, control):
	"""The dumped list with one fault put in, and the text a FAIL line must hold to have caught it."""
	vram = bytearray(vram)
	faces = proj["faces"]
	if control == "vertex_moved":
		t = faces[0]["table"]
		off = _field(t, "XA")
		x = (int.from_bytes(vram[off:off + 2], "big") + CONTROL_MOVE) & 0xFFFF
		vram[off:off + 2] = x.to_bytes(2, "big")
		return bytes(vram), "VDP1 table %d (%s) vertices" % (t, faces[0]["name"])
	# faces_swapped: the first two faces read in the other order, by their links: the clear polygon calls
	# the second, the second links to the first, the first to the third.
	if len(faces) < 3:
		raise SystemExit("mic3d: --control faces_swapped needs three faces drawn, the scene has %d" % len(faces))
	a, b, c = faces[0]["table"], faces[1]["table"], faces[2]["table"]
	for table, to in ((projection.TABLE_SUBR, b), (b, a), (a, c)):
		off = _field(table, "LINK")
		vram[off:off + 2] = (to * LINK_UNIT_TABLES).to_bytes(2, "big")
	return bytes(vram), "VDP1 link order: position 0 is table %d, expected table %d" % (b, a)


# The frame regions (framecheck.py): a REGION_SIZE box inside each untextured, unshaded face, REGION_MARGIN pixels
# from its edges and from every face drawn after it, whose every pixel is the face's CMDCOLR. The VDP1 draws
# the pixels whose centre is inside the quad; the margin keeps the box clear of where fix16 and float
# could disagree on an edge (#109's one pixel).
SCREEN_WIDTH = projection.SCREEN_WIDTH
SCREEN_HEIGHT = projection.SCREEN_HEIGHT
REGION_SIZE = 3
REGION_MARGIN = 2


def set_screen(mode):
	"""The screen the frame's regions are looked for in: the VDP1's, in its own dots (#111)."""
	global SCREEN_WIDTH, SCREEN_HEIGHT
	SCREEN_WIDTH, SCREEN_HEIGHT = mode["width"], mode["height"]


def longest_edge(face):
	"""The longest of a face's edges, across or down, in the VDP1's dots."""
	v = face["vertices"]
	return max(max(abs(a[0] - b[0]), abs(a[1] - b[1])) for a, b in zip(v, v[1:] + v[:1]))


def check_long_faces(png, regions):
	"""The regions of the faces with an edge over DRAWN_EDGE_MAX (#146), checked apart from the others: each is as it
	must be or, when the emulator leaves the face out, known."""
	w, h, rgba = framecheck.read_rgba(str(png))
	for region in regions:
		_, lines = framecheck.check_frame(w, h, rgba, [region], None)
		print(lines[0] if lines[0].startswith("ok") else "known %s: an edge over %d dots (%s)" % (lines[0][5:],
			DRAWN_EDGE_MAX, DRAWN_EDGE_ISSUE))


def display_regions(regions, mode):
	"""The regions in the frame's dots (#111): on the exclusive monitor each of the VDP1's dots covers some of
	them, and in double-density interlace each line is a region of its own, named by its field, so both fields
	must hold the face."""
	across, down = mode["doubled"]
	out = []
	for r in regions:
		if mode["dots"][1] == 2:
			for line in range(r["h"]):
				y = r["y"] + line
				out.append(dict(r, name="%s, %s line %d" % (r["name"], "odd" if y % 2 else "even", y), y=y, h=1))
		else:
			out.append(dict(r, x=r["x"] * across, y=r["y"] * down, w=r["w"] * across, h=r["h"] * down))
	return out
# CMDPMOD colour calculation bits 2-0 (VDP1 User's Manual): 4 is Gouraud.
PMOD_CC_MASK = 0x0007
PMOD_CC_GOURAUD = 4
# RGB1555: red bits 4-0, green 9-5, blue 14-10.
MASK_5BIT = 0x1F
GREEN_SHIFT = 5
BLUE_SHIFT = 10
# A quad below one pixel of area may cover no pixel centre at all.
MIN_QUAD_AREA = 1.0
EPSILON = 1e-9


def frame_regions(faces):
	"""Regions of the frame whose colour is known from the face alone.

	Why: sdk/tests/framecheck.py asserts that every pixel of a named region has one
	RGB555 colour. A face only guarantees that colour when nothing modulates it
	(srca is None: untextured) and no Gouraud shading blends it (the pmod colour
	calculation is not PMOD_CC_GOURAUD), and when the pixels it covers are far
	enough from its own edges and from every face drawn later. This function
	finds, per face, a REGION_SIZE x REGION_SIZE pixel box with REGION_MARGIN
	pixels of clearance, so the frame can be checked without knowing the whole
	command list.

	faces is in the order the VDP1 draws them: a later face is drawn over an
	earlier one. The result holds at most one region per face, in that order;
	faces that cannot be pinned down are skipped.
	"""
	regions = []
	for index, face in enumerate(faces):
		region = _face_region(face, faces[index + 1:])
		if region is not None:
			regions.append(region)
	return regions


def _face_region(face, later_faces):
	"""The region for one face, or None when the face cannot pin a colour down.

	An untextured, non-Gouraud face has one known colour, but only where no later
	face is drawn over it and where the rasteriser cannot reach in from its edges.
	"""
	if face["srca"] is not None:
		return None
	if (face["pmod"] & PMOD_CC_MASK) == PMOD_CC_GOURAUD:
		return None

	vertices = face["vertices"]
	if abs(_quad_signed_area(vertices)) < MIN_QUAD_AREA:
		# Below one pixel of area the face may not cover a pixel centre at all.
		return None

	topleft = _find_box(vertices, later_faces)
	if topleft is None:
		return None

	px, py = topleft
	colr = face.get("rgb", face["colr"])
	return {
		"name": "frame: " + face["name"],
		"x": px,
		"y": py,
		"w": REGION_SIZE,
		"h": REGION_SIZE,
		"rgb555": [
			colr & MASK_5BIT,
			(colr >> GREEN_SHIFT) & MASK_5BIT,
			(colr >> BLUE_SHIFT) & MASK_5BIT,
		],
	}


def _find_box(vertices, later_faces):
	"""The first acceptable box, nearest the quad's centroid, or None.

	Candidates are the integer top-left pixels of the quad's bounding box that are
	also on screen, ordered by the distance from the box's centre to the quad's
	centroid. Taking the nearest first keeps the box as far from the quad's edges
	as the search can, which is what the margin test wants.
	"""
	centroid = _quad_centroid(vertices)
	candidates = _candidate_toplefts(vertices)
	candidates.sort(key=lambda point: (
		_centre_distance(point, centroid),
		point[1],
		point[0],
	))

	for px, py in candidates:
		corners = _box_corners(px, py)
		if not _box_inside_quad(corners, vertices, REGION_MARGIN):
			continue
		if not _clear_of_later_faces(corners, later_faces):
			continue
		return (px, py)
	return None


def _candidate_toplefts(vertices):
	"""Integer top-left pixels inside the quad's bounding box and inside the screen.

	The bounding box is widened to whole pixels; the tests reject anything that
	does not really fit, so a superset here only costs a little search time.
	"""
	xs = [vertex[0] for vertex in vertices]
	ys = [vertex[1] for vertex in vertices]

	first_px = max(0, math.floor(min(xs) + SCREEN_WIDTH / 2))
	last_px = min(
		SCREEN_WIDTH - REGION_SIZE,
		math.ceil(max(xs) + SCREEN_WIDTH / 2),
	)
	first_py = max(0, math.floor(min(ys) + SCREEN_HEIGHT / 2))
	last_py = min(
		SCREEN_HEIGHT - REGION_SIZE,
		math.ceil(max(ys) + SCREEN_HEIGHT / 2),
	)

	candidates = []
	for px in range(first_px, last_px + 1):
		for py in range(first_py, last_py + 1):
			candidates.append((px, py))
	return candidates


def _centre_distance(topleft, centroid):
	"""Squared distance from the box's centre to the centroid; squared is enough to sort."""
	px, py = topleft
	centre_x = px + REGION_SIZE / 2 - SCREEN_WIDTH / 2
	centre_y = py + REGION_SIZE / 2 - SCREEN_HEIGHT / 2
	dx = centre_x - centroid[0]
	dy = centre_y - centroid[1]
	return dx * dx + dy * dy


def _box_corners(px, py):
	"""Outer corners of the box, in screen-centred coordinates.

	Pixel (px, py) is the unit square [px, px + 1) x [py, py + 1), so its centre is
	(px + 0.5 - SCREEN_WIDTH / 2, py + 0.5 - SCREEN_HEIGHT / 2). The box covers
	REGION_SIZE pixels, hence its outer edges at px and px + REGION_SIZE.
	"""
	left = px - SCREEN_WIDTH / 2
	top = py - SCREEN_HEIGHT / 2
	right = left + REGION_SIZE
	bottom = top + REGION_SIZE
	return ((left, top), (right, top), (right, bottom), (left, bottom))


def _expanded_corners(corners, margin):
	"""The box grown by margin on every side; still axis-aligned, so still a box."""
	xs = [corner[0] for corner in corners]
	ys = [corner[1] for corner in corners]
	left = min(xs) - margin
	right = max(xs) + margin
	top = min(ys) - margin
	bottom = max(ys) + margin
	return ((left, top), (right, top), (right, bottom), (left, bottom))


def _box_inside_quad(corners, quad_vertices, margin):
	"""True when every box corner is at least margin inside every edge of the quad.

	The quad is convex, so its inset by margin is convex too, and a convex set that
	holds all four corners holds the whole box. That is the margin test: the
	rasteriser can only reach a pixel whose centre is inside the quad, and the box
	is REGION_SIZE x REGION_SIZE of them.
	"""
	orientation = _orientation(_quad_signed_area(quad_vertices))
	for edge in _quad_edges(quad_vertices):
		# A triangle's repeated corner (a near cut's quad, #112) is an edge of no length and no side:
		# its other three edges bound it. A quad with no area is refused before (MIN_QUAD_AREA).
		if edge[0] == edge[1]:
			continue
		for corner in corners:
			if _inward_distance(corner, edge, orientation) < margin:
				return False
	return True


def _clear_of_later_faces(corners, later_faces):
	"""True when the box grown by REGION_MARGIN misses every later face's quad.

	Every later face counts, textured or not: any of them drawn over the box would
	change the pixel colour the region asserts.
	"""
	for face in later_faces:
		if not _clear_of_quad(corners, face["vertices"], REGION_MARGIN):
			return False
	return True


def _clear_of_quad(corners, quad_vertices, margin):
	"""True when the box grown by margin does not intersect the quad.

	Both shapes are convex, so the separating axis theorem is exact: project them
	on the normals of every edge of both, and if any axis leaves a gap they do not
	overlap. Growing the box first is what turns "does not intersect" into "at
	least margin pixels away".
	"""
	expanded = _expanded_corners(corners, margin)
	axes = _edge_normals(quad_vertices)
	axes += [(1, 0), (0, 1)]  # the box's own edges: the screen axes
	return _separated(expanded, quad_vertices, axes)


def _separated(poly_a, poly_b, axes):
	"""True when some axis separates the two convex polygons."""
	for axis in axes:
		min_a, max_a = _project(poly_a, axis)
		min_b, max_b = _project(poly_b, axis)
		if max_a <= min_b + EPSILON or max_b <= min_a + EPSILON:
			return True
	return False


def _project(polygon, axis):
	"""The polygon's projection interval on the axis."""
	values = [point[0] * axis[0] + point[1] * axis[1] for point in polygon]
	return (min(values), max(values))


def _quad_edges(vertices):
	"""The quad's directed edges, in order; the quad may be wound either way."""
	edges = []
	count = len(vertices)
	for index in range(count):
		edges.append((vertices[index], vertices[(index + 1) % count]))
	return edges


def _edge_normals(vertices):
	"""One perpendicular per edge; these are the separating axes a quad contributes. An edge of no
	length, the repeated corner of a triangle (a near cut's quad, #112), gives none: its axis (0, 0)
	puts both shapes on one point, which _separated would take for a gap."""
	normals = []
	for start, end in _quad_edges(vertices):
		ex = end[0] - start[0]
		ey = end[1] - start[1]
		if ex == 0 and ey == 0:
			continue
		normals.append((-ey, ex))
	return normals


def _quad_signed_area(vertices):
	"""Signed area of the quad (shoelace); its sign is the winding."""
	total = 0.0
	count = len(vertices)
	for index in range(count):
		x1, y1 = vertices[index]
		x2, y2 = vertices[(index + 1) % count]
		total += x1 * y2 - x2 * y1
	return total / 2


def _orientation(signed_area):
	"""+1 for counter-clockwise winding, -1 for clockwise."""
	return 1 if signed_area > 0 else -1


def _quad_centroid(vertices):
	"""Vertex centroid; for a convex quad it lies inside, so it is a safe search origin."""
	total_x = 0.0
	total_y = 0.0
	for vertex in vertices:
		total_x += vertex[0]
		total_y += vertex[1]
	count = len(vertices)
	return (total_x / count, total_y / count)


def _inward_distance(point, edge, orientation):
	"""Distance from point to the edge's line, positive on the quad's inside.

	The edge is directed; the quad's orientation says which side is the inside. A
	zero-length edge has no inside, so the quad is degenerate and the caller's
	margin test fails, which is what a degenerate quad deserves.
	"""
	start, end = edge
	ex = end[0] - start[0]
	ey = end[1] - start[1]
	length = math.hypot(ex, ey)
	if length <= EPSILON:
		return -math.inf
	cross = ex * (point[1] - start[1]) - ey * (point[0] - start[0])
	return orientation * cross / length


# The Gouraud tables libmic3d works out when it lights the scene (#110): read from VDP1 VRAM at
# SCENE_LIGHT_GST_VRAM and checked against projection.vertex_colors.
GOURAUD_TOLERANCE = 1.0  # one step of a 5-bit channel, fix16 floored against float
GOURAUD_TABLE_BYTES = 8  # a Gouraud table is four 16-bit words, VDP1 User's Manual


def mesh_normals(s, row):
	"""The mesh's normals, [(x, y, z)] floats, from s["normals"] at the row's first point and count."""
	first = row[MESH_FIRST_POINT]
	return [tuple(v / FIX16_ONE for v in
		s["normals"][(first + i) * POINT_FIELDS:(first + i + 1) * POINT_FIELDS])
		for i in range(row[MESH_POINT_COUNT])]


def scene_lighting(s, light_case):
	"""None when the case lights nothing, else {"vram", "lights": [{"dir", "color"}]} for the bits set."""
	if light_case is None:
		return None
	row = s["light_cases"][light_case * s["LIGHT_CASE_FIELDS"]:(light_case + 1) * s["LIGHT_CASE_FIELDS"]]
	if row[LIGHT_CASE_LIGHTING] == 0:
		return None
	lights = []
	for l in range(3):
		if not (row[LIGHT_CASE_MASK] & (1 << l)):
			continue
		w = s["light_colors"][l]
		lights.append({"dir": tuple(v / FIX16_ONE for v in
				s["light_dirs"][l * POINT_FIELDS:(l + 1) * POINT_FIELDS]),
			"color": (w & MASK_5BIT, (w >> GREEN_SHIFT) & MASK_5BIT, (w >> BLUE_SHIFT) & MASK_5BIT)})
	return {"vram": s["LIGHT_GST_VRAM"], "lights": lights}


def light_case_refusal(s, proj, light_case):
	"""None when the scene exercises the lighting, else what the case does not test, "; "-joined."""
	if not proj["lit"]:
		return None
	entries = [e for f in proj["faces"] for e in f["gouraud"]]
	missing = []
	if not any(e["away"] for e in entries):
		missing.append("no drawn corner faces away from every light")
	mask = s["light_cases"][light_case * s["LIGHT_CASE_FIELDS"] + LIGHT_CASE_MASK]
	if bin(mask).count("1") >= 2 and not any(max(e["sum"]) > projection.CHANNEL_MAX for e in entries):
		missing.append("no drawn corner is lit past 31")
	tables = sum(1 for f in proj["faces"] if f["light_slot"] is not None)
	if tables > s["LIGHT_GST_COUNT"]:
		missing.append("%d tables of libmic3d's own, the Gouraud partition holds %d" % (tables, s["LIGHT_GST_COUNT"]))
	return "; ".join(missing) if missing else None


def light_checks(vram, s, proj):
	"""The Gouraud tables libmic3d left in VDP1 VRAM against the projection. Returns FAIL lines."""
	def channels(w):
		return (w & MASK_5BIT, (w >> GREEN_SHIFT) & MASK_5BIT, (w >> BLUE_SHIFT) & MASK_5BIT)
	def word(base, k):
		return int.from_bytes(vram[base + 2 * k:base + 2 * k + 2], "big")
	def fill_fail(slot):
		base = s["LIGHT_GST_VRAM"] + slot * GOURAUD_TABLE_BYTES
		words = [word(base, k) for k in range(4)]
		return None if all(w == s["LIGHT_GST_FILL"] for w in words) else words
	fails = []
	# The faces with a table of libmic3d's own: with lights on every drawn face, with lights off the quads
	# of a cut Gouraud face (#112).
	tabled = [f for f in proj["faces"] if f["light_slot"] is not None]
	if tabled:
		for f in tabled:
			slot = f["light_slot"]
			base = s["LIGHT_GST_VRAM"] + slot * GOURAUD_TABLE_BYTES
			bad = []
			for k, letter in enumerate("ABCD"):
				e = f["gouraud"][k]
				got = channels(word(base, k))
				if e["away"]:
					if any(c != 0 for c in got):
						bad.append("corner %s got (%d, %d, %d), expected (%.2f, %.2f, %.2f)"
							" (faces away from every light: 0)" % ((letter,) + got + e["rgb"]))
				elif any(abs(g - x) > GOURAUD_TOLERANCE for g, x in zip(got, e["rgb"])):
					bad.append("corner %s got (%d, %d, %d), expected (%.2f, %.2f, %.2f)"
						% ((letter,) + got + e["rgb"]))
			if bad:
				fails.append("FAIL VDP1 Gouraud table %d (%s) %s" % (slot, f["name"], "; ".join(bad)))
			else:
				print("ok   VDP1 Gouraud table %d (%s)" % (slot, f["name"]))
		used = set(f["light_slot"] for f in tabled)
		for slot in range(s["LIGHT_GST_COUNT"]):
			words = None if slot in used else fill_fail(slot)
			if words:
				fails.append("FAIL VDP1 Gouraud table %d: libmic3d wrote %s where no face is drawn"
					% (slot, " ".join("0x%04X" % w for w in words)))
	else:
		written = False
		for slot in range(s["LIGHT_GST_COUNT"]):
			words = fill_fail(slot)
			if words:
				written = True
				fails.append("FAIL VDP1 Gouraud table %d: libmic3d wrote %s where it lights nothing"
					% (slot, " ".join("0x%04X" % w for w in words)))
		if not written:
			print("ok   VDP1 Gouraud tables: libmic3d wrote none (lighting off or no light on, no cut Gouraud face)")
	return fails


def apply_gouraud_control(vram, s, proj):
	"""vram with a wrapped colour put in a corner that faces away, and the FAIL text it must trigger."""
	for f in proj["faces"]:
		if f["light_slot"] is None:
			continue
		slot = f["light_slot"]
		base = s["LIGHT_GST_VRAM"] + slot * GOURAUD_TABLE_BYTES
		for k, letter in enumerate("ABCD"):
			e = f["gouraud"][k]
			if e["away"] and e["wrapped"] != (0, 0, 0):
				r, g, b = e["wrapped"]
				w = 0x8000 | r | (g << GREEN_SHIFT) | (b << BLUE_SHIFT)
				vram = bytearray(vram)
				vram[base + 2 * k:base + 2 * k + 2] = w.to_bytes(2, "big")
				return bytes(vram), "VDP1 Gouraud table %d (%s) corner %s" % (slot, f["name"], letter)
	raise SystemExit("mic3d: --control gouraud_wrapped needs a drawn corner facing away from every light"
		" whose wrapped channels are not 0")


# The turn discs (#143). The turn face is the turn mesh's one polygon (scene_at names the meshes by row).
TURN_FACE = "mesh %d polygon 0"
# libmic3d's orientation (render.c _pipeline_polygon_orient, projection.py): which of the face's corners each of
# the VDP1's A, B, C and D is, for each way it turns the face, SCENE_TURN_LR and SCENE_TURN_TB or'ed.
TURN_ORDERS = {0: [0, 1, 2, 3], 1: [1, 0, 3, 2], 2: [3, 2, 1, 0], 3: [2, 3, 0, 1]}
# A region near a corner: on the line from the corner to the face's centroid, at the first of these fractions
# where the box fits (REGION_MARGIN inside the face, clear of later faces, on the screen).
TURN_REGION_FRACTIONS = [0.04 + 0.01 * i for i in range(27)]
# A pixel's Gouraud colour is the four corners' values interpolated to it (VDP1 User's Manual ST-013-R3, §5.3,
# Gouraud Shading Processing, page 64). Weighed as a bilinear map weighs them, at (s, t) from corner K the
# other corners weigh s + t - s t together, so no channel is farther than that share of 31 from K's colour.
# One step more for the VDP1's own stepping and rounding.
#? The manual does not say how the VDP1 weighs the corners between them: bilinearly is assumed (stepped along
#? two edges and then along the line between them); TURN_TOLERANCE_MAX leaves the regions far from the 31 that
#? tells two corners apart either way.
TURN_STEPPING = 1
# Every two of the turn face's colours are 31 apart in a channel (scene.h): a region whose tolerance is at most
# this cannot take another corner's colour for its own.
TURN_TOLERANCE_MAX = 12
NEWTON_STEPS = 50


def _bilinear_inverse(point, quad):
	"""(s, t) with quad[0] (1-s)(1-t) + quad[1] s(1-t) + quad[2] s t + quad[3] (1-s) t at point: Newton's
	method from the corner, which converges on a convex quad."""
	s_, t_ = 0.0, 0.0
	for _ in range(NEWTON_STEPS):
		fx = [(1 - s_) * (1 - t_), s_ * (1 - t_), s_ * t_, (1 - s_) * t_]
		x = sum(w * q[0] for w, q in zip(fx, quad)) - point[0]
		y = sum(w * q[1] for w, q in zip(fx, quad)) - point[1]
		ds = [-(1 - t_), (1 - t_), t_, -t_]
		dt = [-(1 - s_), -s_, s_, (1 - s_)]
		a = sum(w * q[0] for w, q in zip(ds, quad))
		b = sum(w * q[0] for w, q in zip(dt, quad))
		c = sum(w * q[1] for w, q in zip(ds, quad))
		d = sum(w * q[1] for w, q in zip(dt, quad))
		det = a * d - b * c
		s_ -= (d * x - b * y) / det
		t_ -= (-c * x + a * y) / det
	return s_, t_


def _rgb(word):
	return (word & MASK_5BIT, (word >> GREEN_SHIFT) & MASK_5BIT, (word >> BLUE_SHIFT) & MASK_5BIT)


def turn_regions(face, later_faces, table):
	"""A region near each of the face's corners that is on the screen, its allowed colours the model's colour
	for that corner within the tolerance where the box sits (TURN_STEPPING above); and the corners that got none.
	table is the face's Gouraud table as the model gives it, an entry a corner of the model. The face's CMDCOLR
	is 16 a channel, where an entry adds itself less 16 (VDP1 User's Manual ST-013-R3, Table 5.3, page 64), so
	a corner's colour is its entry's."""
	regions, missed = [], []
	vertices = face["vertices"]
	centroid = _quad_centroid(vertices)
	for k in range(CORNERS):
		model = face["order"][k]
		letter = "ABCD"[model]
		vx, vy = vertices[k]
		if not (-SCREEN_WIDTH / 2 <= vx <= SCREEN_WIDTH / 2 and -SCREEN_HEIGHT / 2 <= vy <= SCREEN_HEIGHT / 2):
			continue
		# The quad seen from this corner: it, its two neighbours, the opposite one.
		quad = [vertices[(k + i) % CORNERS] for i in range(CORNERS)]
		found = None
		for f in TURN_REGION_FRACTIONS:
			cx = vx + f * (centroid[0] - vx)
			cy = vy + f * (centroid[1] - vy)
			px = int(round(cx + SCREEN_WIDTH / 2 - REGION_SIZE / 2))
			py = int(round(cy + SCREEN_HEIGHT / 2 - REGION_SIZE / 2))
			if px < 0 or py < 0 or px + REGION_SIZE > SCREEN_WIDTH or py + REGION_SIZE > SCREEN_HEIGHT:
				continue
			corners = _box_corners(px, py)
			if not _box_inside_quad(corners, vertices, REGION_MARGIN):
				continue
			if not _clear_of_later_faces(corners, later_faces):
				continue
			share = 0.0
			for corner in corners:
				s_, t_ = _bilinear_inverse(corner, quad)
				share = max(share, s_ + t_ - s_ * t_)
			tolerance = math.ceil(share * projection.CHANNEL_MAX) + TURN_STEPPING
			if tolerance > TURN_TOLERANCE_MAX:
				break
			found = (px, py, tolerance)
			break
		if found is None:
			missed.append(letter)
			continue
		px, py, tolerance = found
		rgb = _rgb(table[model])
		ranges = [range(max(0, c - tolerance), min(projection.CHANNEL_MAX, c + tolerance) + 1) for c in rgb]
		regions.append({"name": "frame: %s corner %s (%d, %d, %d, within %d) at the VDP1's vertex %s" % (
			face["name"], letter, rgb[0], rgb[1], rgb[2], tolerance, "ABCD"[k]),
			"x": px, "y": py, "w": REGION_SIZE, "h": REGION_SIZE,
			"allowed": [[r, g, b] for r in ranges[0] for g in ranges[1] for b in ranges[2]]})
	return regions, missed


def turn_checks(vram, s, face):
	"""The table the turn face's CMDGRDA points at, word by word: entry N must be the model's entry for the
	corner the VDP1 is handed as N (Table 8.2). Returns FAIL lines."""
	table = s["turn_gouraud"]
	grda = chipcheck.table_word(vram, face["table"], "GRDA")
	base = grda * projection.ADDRESS_UNIT
	got = [int.from_bytes(vram[base + 2 * k:base + 2 * k + 2], "big") for k in range(CORNERS)]
	bad = []
	for k in range(CORNERS):
		model = face["order"][k]
		if got[k] != table[model]:
			bad.append("vertex %s got 0x%04X (%d, %d, %d), expected corner %s's 0x%04X (%d, %d, %d)" % ((
				"ABCD"[k], got[k]) + _rgb(got[k]) + ("ABCD"[model], table[model]) + _rgb(table[model])))
	if bad:
		return ["FAIL VDP1 turn Gouraud table at CMDGRDA 0x%04X (%s): %s" % (grda, face["name"], "; ".join(bad))]
	print("ok   VDP1 turn Gouraud table at CMDGRDA 0x%04X (%s): A B C D are corners %s" % (grda, face["name"],
		" ".join("ABCD"[k] for k in face["order"])))
	return []


def apply_unturned_control(vram, s, face):
	"""vram with the turn face's table, where its CMDGRDA points, in the model's order: the FAIL text it must
	trigger."""
	vram = bytearray(vram)
	base = chipcheck.table_word(vram, face["table"], "GRDA") * projection.ADDRESS_UNIT
	for k, w in enumerate(s["turn_gouraud"]):
		vram[base + 2 * k:base + 2 * k + 2] = w.to_bytes(2, "big")
	return bytes(vram), "VDP1 turn Gouraud table at CMDGRDA"


def turned_face(proj, s, name, turned, case):
	"""The turn face (#143) or the program's command (#312) of a disc: drawn, turned as its row says, with a region
	near each corner the screen holds. Returns (face, regions) or (None, the refusal)."""
	drawn = [f for f in proj["faces"] if f["name"] == name]
	if not drawn or drawn[0]["order"] != TURN_ORDERS[turned]:
		return None, "%s says libmic3d turns %s to A B C D = %s, the projection %s" % (case, name,
			" ".join("ABCD"[k] for k in TURN_ORDERS[turned]), "culls it" if not drawn else
			"turns it to %s" % " ".join("ABCD"[k] for k in drawn[0]["order"]))
	face = drawn[0]
	later = proj["faces"][proj["faces"].index(face) + 1:]
	regions, missed = turn_regions(face, later, s["turn_gouraud"])
	if missed:
		return None, "%s: no region near corner %s of %s, on the screen" % (case, ", ".join(missed), name)
	print("turn: %s goes out as A B C D = corners %s%s" % (name, " ".join("ABCD"[k] for k in face["order"]),
		" (the control: not turned)" if turned == 0 else ""))
	return face, regions


# The command discs (#312): the program's command, by the name scene_at gives it.
CMDT_FACE = "program command"


def cmdt_table_check(face):
	"""The command's whole table where render_cmdt_insert put it (#312), as a compare_memory check: the program's
	words (main.c: CMDSRCA, CMDSIZE and the dummy word after CMDGRDA 0) with libmic3d's own in their places,
	CMDCTRL's jump mode and flips, CMDLINK (not read after the last table, so not checked there), CMDPMOD's
	pre-clipping bit, the corners in the order they went out and CMDGRDA, the projection's. For a control,
	which libmic3d does not turn, that is the program's command byte for byte but for the jump mode, the link
	and the pre-clipping bit."""
	words = {"CTRL": face["ctrl"], "LINK": (face["link"] or 0) * LINK_UNIT_TABLES, "PMOD": face["pmod"],
		"COLR": face["colr"], "SRCA": 0, "SIZE": 0, "GRDA": face["grda"]}
	for k, (x, y) in enumerate(face["vertices"]):
		words["X" + "ABCD"[k]], words["Y" + "ABCD"[k]] = x, y
	expected, mask = bytearray(projection.TABLE_SIZE), bytearray(b"\xff" * projection.TABLE_SIZE)
	for field, value in words.items():
		off = chipcheck.CMD[field]
		expected[off:off + 2] = (value & 0xFFFF).to_bytes(2, "big")
	if face["link"] is None:
		off = chipcheck.CMD["LINK"]
		mask[off:off + 2] = b"\x00\x00"
	return {"name": "VDP1 table %d (%s), the whole command" % (face["table"], face["name"]), "space": "vdp1-vram",
		"offset": face["table"] * projection.TABLE_SIZE, "expected": bytes(expected), "mask": bytes(mask)}


# The pool discs (#144): light_gst_set's pool one short of the lit faces' tables, or exactly their count.
POOL_ASSERTION = "Assertion"  # what Janus's _assert writes first (libc/exit/assert.c)


def pool_message(pool):
	"""The message libmic3d's light.c puts in its pool's assert when a pool of `pool` tables is asked for
	one more."""
	return "light_gst_set's pool: %d Gouraud tables asked, %d held" % (pool + 1, pool)


def pool_checks(vdp1_vram, vdp2_vram, s, pool, tables, unset=False):
	"""A pool disc: a pool of `pool` Gouraud tables (light_gst_set) for lit faces that take `tables`. A short
	pool must stop libmic3d on its pool's assert and leave nothing past the pool; the control, a pool of
	exactly `tables`, must leave no assert. `unset` (#148) is a disc that never called light_gst_set, whose
	pool is __light_init's, of 0 tables: none of the program's tables may change. Prints the ok lines,
	returns the FAIL lines."""
	def squeezed(text):
		# The assert's message wraps at the screen's width, so spaces carry nothing.
		return text.replace(" ", "")

	screen = " ".join(line.strip() for line in chipcheck.dbgio_text(vdp2_vram) if line.strip())
	fails = []
	if pool < tables:
		message = pool_message(pool)
		if squeezed(message) in squeezed(screen):
			print("ok   libmic3d stopped on its pool's assert: %s" % message)
		else:
			fails.append('FAIL no assert naming the pool: expected "%s", the screen holds: %s'
				% (message, screen or "nothing"))
		written = []
		# The program filled every table of SCENE_LIGHT_GST_COUNT, the pool's and those past it, so a table
		# past the pool that changed is libmic3d writing past it.
		for slot in range(pool, s["LIGHT_GST_COUNT"]):
			base = s["LIGHT_GST_VRAM"] + slot * GOURAUD_TABLE_BYTES
			words = [int.from_bytes(vdp1_vram[base + 2 * i:base + 2 * i + 2], "big") for i in range(4)]
			if any(word != s["LIGHT_GST_FILL"] for word in words):
				written.append("FAIL VDP1 Gouraud table %d: libmic3d wrote %s past its pool of %d"
					% (slot, " ".join("0x%04X" % word for word in words), pool))
		if written:
			fails += written
		elif unset:
			print("ok   none of the program's %d tables written (light_gst_set never called)" % s["LIGHT_GST_COUNT"])
		else:
			print("ok   nothing written past the pool of %d" % pool)
	elif POOL_ASSERTION in screen:
		fails.append("FAIL assertion on the screen: %s" % screen)
	else:
		print("ok   no assertion on the screen")
	return fails


def frame_time(vdp2_vram):
	"""The master's and the slave's time for the held frame, as the disc left them (frame_time.h): a line to
	print, and a FAIL line when the record isn't there (a program that never reached its frame loop)."""
	d = {m.group(1): int(m.group(2), 0) for m in re.finditer(r"^#define\s+(FRAME_TIME_\w+)\s+(0x[0-9A-Fa-f]+|\d+)",
		(pathlib.Path(__file__).parent / "frame_time.h").read_text(), re.M)}
	off = d["FRAME_TIME_RECORD_OFFSET"]
	w = [int.from_bytes(vdp2_vram[off + 4 * i:off + 4 * i + 4], "big") for i in range(d["FRAME_TIME_WORDS"])]
	if w[d["FRAME_TIME_W_DONE"]] != d["FRAME_TIME_DONE"]:
		return None, "FAIL frame time: no record in VDP2 VRAM at 0x%X" % off
	# The time is reported, not checked: nothing outside libmic3d says what its frame should cost. The counters
	# themselves are checked against the SH7604 manual's cycles by sdk/tests/frt_perf.py.
	# render_cpus_t: 1 is RENDER_CPUS_SPLIT, each mesh's points split with the slave (#115).
	slave_part = ("its half of every mesh's points, #115" if w[d["FRAME_TIME_W_CPUS"]] == 1
		else "the master draws alone")
	return ("time per frame: master %d us (%d FRT ticks), slave %d us (%d ticks: %s)" % (w[d["FRAME_TIME_W_MASTER_US"]],
		w[d["FRAME_TIME_W_MASTER_TICKS"]], w[d["FRAME_TIME_W_SLAVE_US"]], w[d["FRAME_TIME_W_SLAVE_TICKS"]],
		slave_part)), None


def main(argv):
	parser = argparse.ArgumentParser(description="Check the mic3d disc's VDP1 command list and frame against "
		"a float projection of scene.h.")
	parser.add_argument("cue", help="the disc image (.cue)")
	which = parser.add_mutually_exclusive_group(required=True)
	which.add_argument("--frame-index", type=int,
		help="the row of scene_frames the disc was built with (its MIC3D_FRAME_INDEX)")
	which.add_argument("--light-case", type=int,
		help="a lit disc (#110): the row of scene_light_cases it was built with (its MIC3D_LIGHT_CASE); "
		"the frame is scene.h's SCENE_LIGHT_FRAME_INDEX")
	which.add_argument("--near-case", type=int,
		help="a near disc (#112): the row of scene_near_cases it was built with (its MIC3D_NEAR_CASE); the "
		"frame is scene.h's SCENE_NEAR_FRAME_INDEX, the light case the row's")
	which.add_argument("--pool-case", type=int,
		help="a pool disc (#144): the row of scene_pool_cases it was built with (its MIC3D_POOL_CASE); the "
		"frame is scene.h's SCENE_LIGHT_FRAME_INDEX, the light case and the pool's size the row's")
	which.add_argument("--fov-case", type=int,
		help="a field of view disc (#137): the row of scene_fov_cases it was built with (its MIC3D_FOV_CASE); "
		"the frame is scene.h's SCENE_FOV_FRAME_INDEX, the field of view and the far level the row's")
	which.add_argument("--turn-case", type=int,
		help="a turn disc (#143): the row of scene_turn_cases it was built with (its MIC3D_TURN_CASE); the frame "
		"is scene.h's SCENE_TURN_FRAME_INDEX, the turn face's place the row's")
	which.add_argument("--cmdt-case", type=int,
		help="a command disc (#312): the row of scene_cmdt_cases it was built with (its MIC3D_CMDT_CASE); the "
		"frame is scene.h's SCENE_TURN_FRAME_INDEX, the program's command's corners the row's")
	which.add_argument("--ortho-case", type=int,
		help="an orthographic disc (#145): the row of scene_ortho_cases it was built with (its MIC3D_ORTHO_CASE); "
		"the frame is scene.h's SCENE_NEAR_FRAME_INDEX, the near floor alone, the scale and the floor's place "
		"the row's")
	which.add_argument("--mode-case", type=int,
		help="a mode disc (#111): the row of scene_mode_cases it was built with (its MIC3D_MODE_CASE); a PAL row "
		"runs on the European BIOS unless --bios says otherwise")
	parser.add_argument("--mode-ortho", action="store_true",
		help="with --mode-case, the orthographic disc of that mode (its MIC3D_MODE_ORTHO)")
	chipcheck.add_emulator_args(parser)
	parser.add_argument("--out", help="output directory (default: <disc folder>/<disc stem>.mic3d)")
	parser.add_argument("--scene", help="scene.h (default: beside this script)")
	parser.add_argument("--control", choices=CONTROLS,
		help="put a fault in the dumped list; the check must fail and name the table")
	args = parser.parse_args(argv)

	here = pathlib.Path(__file__).resolve().parent
	s = chipcheck.read_scene(str(pathlib.Path(args.scene) if args.scene else here / "scene.h"))
	light_case = args.light_case
	mode = projection.DEFAULT_MODE
	frames = FRAMES
	if args.mode_case is not None:
		mode = scene_mode(s, args.mode_case)
		frames = MODE_FRAMES
		if mode["pal"] and not args.bios:
			args.bios = "eur"
		if args.mode_ortho:
			args.ortho_case = s["MODE_ORTHO_CASE"]
		else:
			args.near_case = s["MODE_NEAR_CASE"]
		print("mode %d: %s; the VDP1's screen %dx%d, %dx%d dots a unit, %d bits a dot, the erase sure of %d rows" % (
			args.mode_case, mode_name(mode), mode["width"], mode["height"], mode["dots"][0], mode["dots"][1],
			8 if mode["byte"] else 16, mode["erased"]))
	set_screen(mode)
	pool = None
	unset = False
	if args.pool_case is not None:
		row = s["pool_cases"][args.pool_case * s["POOL_CASE_FIELDS"]:(args.pool_case + 1) * s["POOL_CASE_FIELDS"]]
		light_case, pool = row[POOL_CASE_LIGHT_CASE], row[POOL_CASE_COUNT]
		# No light_gst_set call (#148): the pool libmic3d holds is the one __light_init sets, of no tables.
		unset = pool == s["POOL_UNSET"]
		if unset:
			pool = 0
		frame_index = s["LIGHT_FRAME_INDEX"]
	elif args.near_case is not None:
		frame_index = s["NEAR_FRAME_INDEX"]
		light_case = s["near_cases"][args.near_case * s["NEAR_CASE_FIELDS"] + NEAR_CASE_LIGHT_CASE]
		if light_case == s["NEAR_UNLIT"]:
			light_case = None
	elif args.fov_case is not None:
		frame_index = s["FOV_FRAME_INDEX"]
	elif args.turn_case is not None or args.cmdt_case is not None:
		frame_index = s["TURN_FRAME_INDEX"]
	elif args.ortho_case is not None:
		frame_index = s["NEAR_FRAME_INDEX"]
	elif light_case is not None:
		frame_index = s["LIGHT_FRAME_INDEX"]
	else:
		frame_index = args.frame_index
	frame = s["frames"][frame_index]
	try:
		scene = scene_at(s, frame, light_case, args.near_case, args.fov_case, args.turn_case, args.ortho_case,
			args.cmdt_case)
		scene["mode"] = mode
		if args.mode_ortho:
			scene["ortho_scale"] *= max(mode["dots"])
		colors = byte_scene(s, scene) if mode["byte"] else {}
		if mode["byte"]:
			s["texture"] = byte_texture(s)
		proj = projection.project(scene)
		for f in proj["faces"]:
			f["rgb"] = colors.get(f["colr"], f["colr"])
	except projection.Undecidable as e:
		print("mic3d: the scene can't be decided at frame %d: %s" % (frame, e))
		return 2

	print("frame %d (scene_frames[%d])" % (frame, frame_index))
	distance = proj["distance"]
	near, far = projection.near_far(distance, scene["near_level"], scene["far_level"])
	print("field of view 0x%04X (%.2f degrees): view distance %.2f, near %.3f (level %d), far %.1f (level %d)" % (
		scene["fov"], 360.0 * scene["fov"] / projection.ANGLE_TURN, distance, near, scene["near_level"], far,
		scene["far_level"]))
	if args.ortho_case is not None:
		size = projection.ortho_size(scene["ortho_scale"], mode)
		print("orthographic camera: scale %.4f, size %.4f, guard planes at |x|, |y| <= %.3f" % (
			scene["ortho_scale"] / projection.FIX16_ONE, size, projection.CLIP_GUARD / size))
	for cull in ("back face", "near", "far", "off screen"):
		print("cull %-10s %s" % (cull + ":", ", ".join(proj["culled"][cull]) or "none"))
	print("drawn: %s" % ", ".join("%s (table %d, depth %s)" % (f["name"], f["table"], "/".join(map(str, f["depth"])))
		for f in proj["faces"]))
	cut = sorted(set(f["name"].rsplit(" piece ", 1)[0] for f in proj["faces"] if f["piece"] is not None))
	print("cut by the near or the guard planes: %s" % (", ".join(cut) or "none"))
	# The scene must hit every cull it can be asked about, and outside a near disc no face may reach the
	# near plane or the guard planes: the near floor is what tests the cut (#112, #142).
	# A field of view disc (#137) names the culls its angle can't reach, and the projection must leave them
	# empty: a row whose angle reaches one again says so here, and the row has to change.
	no_culls = set()
	if args.fov_case is not None:
		bits = s["fov_cases"][args.fov_case * s["FOV_CASE_FIELDS"] + FOV_CASE_NO_CULLS]
		no_culls = {c for c, bit in (("far", s["FOV_NO_FAR"]), ("off screen", s["FOV_NO_OFF_SCREEN"])) if bits & bit}
		reached = [c for c in sorted(no_culls) if proj["culled"][c]]
		if reached:
			print("mic3d: fov case %d says the scene can't reach the %s cull, and the projection does: %s" % (
				args.fov_case, " and ".join(reached), "; ".join(", ".join(proj["culled"][c]) for c in reached)))
			return 2
		for c in sorted(no_culls):
			print("cull %-10s not reachable at this field of view (scene_fov_cases)" % (c + ":"))
	# An orthographic disc (#145) draws the near floor alone, which tests the cut and none of these culls: the
	# discs with the perspective camera test them.
	if args.ortho_case is not None:
		no_culls = {"back face", "far", "off screen"}
	missing = [c for c in ("back face", "far", "off screen") if not proj["culled"][c] and c not in no_culls]
	reaching = [] if args.near_case is not None or args.ortho_case is not None else proj["culled"]["near"] + cut
	if missing or reaching:
		print("mic3d: the scene does not test the culls at frame %d: %s" % (frame, "; ".join(
			["no face goes to the %s cull" % c for c in missing]
			+ ["%s is cut by the near or the guard planes, which only the near discs test (#112, #142)" % n
				for n in reaching])))
		return 2

	disc = pathlib.Path(args.cue)
	out = pathlib.Path(args.out) if args.out else disc.resolve().parent / (disc.stem + ".mic3d")
	out.mkdir(parents=True, exist_ok=True)
	if light_case is not None:
		refused = light_case_refusal(s, proj, light_case)
		if refused:
			print("mic3d: light case %d does not test the lighting: %s" % (light_case, refused))
			return 2
	tables = sum(1 for f in proj["faces"] if f["light_slot"] is not None)
	if pool is not None:
		# A pool case tests the bound: one short of the lit faces' tables, or exactly their count; the unset
		# case (#148), the empty pool, any lit scene.
		if not proj["lit"] or (pool not in (tables - 1, tables) if not unset else tables == 0):
			print("mic3d: pool case %d does not test the pool's bound: a pool of %d for %d tables (it must be"
				" one short, exactly their count or never set, with a light on)" % (args.pool_case, pool, tables))
			return 2
		if args.control:
			print("mic3d: --control does not go with --pool-case")
			return 2
		print("pool: %d Gouraud tables for %d lit faces%s" % (pool, tables,
			" (light_gst_set never called: __light_init's empty pool, libmic3d must stop on its assert)" if unset
			else " (one short: libmic3d must stop on its assert)" if pool < tables else " (the control)"))
	if args.control == "gouraud_wrapped" and not proj["lit"]:
		print("mic3d: --control gouraud_wrapped needs a lit disc (--light-case with lighting and a light on)")
		return 2
	regions = frame_regions(proj["faces"])
	if not regions:
		print("mic3d: no untextured face shows a region of its own colour at frame %d" % frame)
		return 2
	turn_face = None
	turned_case = None
	if args.turn_case is not None:
		# The turn face (#143) must be drawn whole and turned as its row says, and show a region near each
		# corner the screen holds.
		turned_case = (TURN_FACE % s["TURN_MESH"], s["turn_cases"][args.turn_case * s["TURN_CASE_FIELDS"] +
			TURN_CASE_TURNED], "turn case %d" % args.turn_case)
	elif args.cmdt_case is not None:
		# The program's command (#312), the same way.
		turned_case = (CMDT_FACE, s["cmdt_cases"][args.cmdt_case * s["CMDT_CASE_FIELDS"] + CMDT_CASE_TURNED],
			"cmdt case %d" % args.cmdt_case)
	if turned_case is not None:
		turn_face, corner_regions = turned_face(proj, s, *turned_case)
		if turn_face is None:
			print("mic3d: %s" % corner_regions)
			return 2
		regions += corner_regions
	if args.control == "gouraud_unturned" and (turn_face is None or turn_face["order"] == TURN_ORDERS[0]):
		print("mic3d: --control gouraud_unturned needs a turn or command disc whose face libmic3d turns")
		return 2
	long_regions = []
	if args.mode_case is not None:
		long_names = {"frame: " + f["name"] for f in proj["faces"] if longest_edge(f) > DRAWN_EDGE_MAX}
		shown = [r["name"] for r in regions]
		hidden = [f["name"] for f in proj["faces"] if f["srca"] is None
			and (f["pmod"] & PMOD_CC_MASK) != PMOD_CC_GOURAUD and "frame: " + f["name"] not in shown]
		print("faces with a region in the frame: %d; untextured ones with none (covered, off the screen or too "
			"small): %s" % (len(shown), ", ".join(hidden) or "none"))
		long_regions = display_regions([r for r in regions if r["name"] in long_names], mode)
		regions = display_regions([r for r in regions if r["name"] not in long_names], mode)
		if not regions:
			print("mic3d: no untextured face of %d dots or less shows a region of its own colour" % DRAWN_EDGE_MAX)
			return 2
	(out / "expected.json").write_text(json.dumps({"frames": frames, "regions": regions}, indent=1))

	code, fail_lines, stderr = chipcheck.run_frame("mic3d", args, str(disc), out)
	dump = chipcheck.read_dump("mic3d", out, stderr)
	if long_regions:
		check_long_faces(out / "frame.png", long_regions)
	if pool is not None and pool < tables:
		# A short pool stops the program on its first frame, before it draws: there is no command list or
		# frame to check (framecheck.py needs a region all the same, and its lines for them don't count), only
		# the assert and the tables past the pool.
		print("pool: the frame's lines above don't count, a short pool stops the program before it draws")
		lines = pool_checks(dump["vdp1-vram"], dump["vdp2-vram"], s, pool, tables, unset)
		for line in lines:
			print(line)
		print("mic3d: passed" if not lines else "mic3d: failed")
		return 1 if lines else 0
	must_name = None
	if args.control == "gouraud_wrapped":
		dump["vdp1-vram"], must_name = apply_gouraud_control(dump["vdp1-vram"], s, proj)
		print("control %s: %s" % (args.control, must_name))
	elif args.control == "gouraud_unturned":
		dump["vdp1-vram"], must_name = apply_unturned_control(dump["vdp1-vram"], s, turn_face)
		print("control %s: %s" % (args.control, must_name))
	elif args.control:
		dump["vdp1-vram"], must_name = apply_control(dump["vdp1-vram"], proj, args.control)
		print("control %s: %s" % (args.control, must_name))
	checks = memory_checks(s, proj)
	for f in proj["faces"]:
		if f["cmdt"]:
			checks.append(cmdt_table_check(f))
	if turn_face is not None:
		# The program's own table for the turn face or the command (#312), at its slot, as the disc put it:
		# libmic3d turns a copy, never the program's table, which it draws again the next frame.
		checks.append({"name": "VDP1 VRAM turn face's Gouraud table", "space": "vdp1-vram",
			"offset": s["GST_VRAM"] + s["TURN_GST_SLOT"] * GOURAUD_TABLE_BYTES,
			"expected": b"".join(w.to_bytes(2, "big") for w in s["turn_gouraud"]),
			"mask": b"\xff" * (2 * GST_TABLE_WORDS)})
	failed, lines = chipcheck.compare_memory(dump, checks)
	fail_lines += lines
	time_line, time_fail = frame_time(dump["vdp2-vram"])
	if time_line:
		print(time_line)
	if time_fail:
		print(time_fail)
		fail_lines.append(time_fail)
	for line in ((check_clear(dump["vdp1-vram"], mode) if args.mode_case is not None else [])
			+ check_order(dump["vdp1-vram"], proj) + check_vertices(dump["vdp1-vram"], proj,
				VERTEX_TOLERANCE if args.mode_case is None else MODE_VERTEX_TOLERANCE)
			+ light_checks(dump["vdp1-vram"], s, proj)
			+ (turn_checks(dump["vdp1-vram"], s, turn_face) if turn_face is not None else [])
			+ (pool_checks(dump["vdp1-vram"], dump["vdp2-vram"], s, pool, tables) if pool is not None else [])):
		print(line)
		fail_lines.append(line)
	failed = failed or code != 0 or bool(fail_lines)

	if must_name:
		if not any(must_name in line for line in fail_lines):
			print("control: no FAIL line names %s" % must_name)
			return 1
		print("control: failed as it must, naming %s" % must_name)
		return 0
	print("mic3d: passed" if not failed else "mic3d: failed")
	return 1 if failed else 0


if __name__ == "__main__":
	sys.exit(main(sys.argv[1:]))
