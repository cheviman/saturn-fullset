# Name:         subdivide.py
# Description:  libmic3d's subdivision test (#147). For each row of subdivide.h's scene_subdivide_cases, or the one
#               --case picks, projects the floor (projection.py), whole or as the pieces the case asks for, runs its
#               disc and checks, as mic3d.py does, the command list libmic3d left in VDP1 VRAM: the link order, each
#               table's fields (a piece's CMDSRCA and CMDSIZE its own character's), the vertices within one pixel
#               and libmic3d's Gouraud tables; and besides, the pieces' characters, each the part of the whole one
#               it must be. In the frame, whose pixels say which texel of the character they show, it measures how
#               far each is from the perspective-correct picture (near_texture.py's), asks the quads drawn as
#               pieces to be closer than the same ones in the frame of the case that draws them whole, and asks
#               for no pixel of the floor to be left out, where two quads meet or inside one. A case whose quads are all beyond its distance must
#               leave the same VDP1 VRAM and frame as one that never subdivides. --control swaps two pieces'
#               characters in the dumped list, and the check must fail naming one.
#
#                   py sdk/tests/mic3d/subdivide.py <build>/tests/mic3d [--case N] [--control] [emulator options]
# Version:      0.1.0
# Created:      30-11-2026
# Modified:     30-11-2026
# Author:       Sebastian Toyos

import argparse
import math
import os
import pathlib
import sys

sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
import chipcheck
import framecheck
import projection

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import mic3d
import near_texture

# subdivide.h's scene_subdivide_cases columns.
CASE_X, CASE_Y, CASE_Z, CASE_LIT, CASE_COLUMNS, CASE_ROWS, CASE_DISTANCE, CASE_ORTHO, CASE_PIECES = range(9)
# scene_polygons's columns, mic3d.py's.
CORNERS = projection.CORNERS
DOT_BYTES = 2
WORD_BYTES = 2
CHANNEL_WIDEN = 3
MESH = "floor"

SW, SH = projection.SCREEN_WIDTH, projection.SCREEN_HEIGHT
# A pixel counts when it is this many pixels inside its quad, since the quad drawn last covers the side it shares
# with another: one pixel for where libmic3d puts a vertex (#109), one for that side, which the VDP1 draws whole,
# and one for the dot more it draws where a line steps both ways. At 2, eight pixels of case 4's quad 5 are its
# neighbour's, the plain quad 4 drawn over it.
INSIDE = 3
# libmic3d puts a vertex within one pixel of the projection (#109's tolerance, mic3d.py's VERTEX_TOLERANCE), so
# what a pixel shows may be what perspective puts up to this many pixels away, which on a small quad is several
# texels. The same is allowed to the quads drawn whole.
PIXEL_SLACK = 1
# The pixel libmic3d's floor can take off a vertex, and what its fix16 can be off before the floor
# (projection.py): a point close to the eye is far off the screen, where the second shows, in a quad drawn whole
# too (1.01 pixels at (532, 297) in case 0 at z 198), and the pieces have many more points than mic3d.py's scene.
VERTEX_TOLERANCE = mic3d.VERTEX_TOLERANCE + projection.VERTEX_SLACK


def case_row(s, case):
	return s["subdivide_cases"][case * s["SUBDIVIDE_CASE_FIELDS"]:(case + 1) * s["SUBDIVIDE_CASE_FIELDS"]]


def character(s):
	"""Slot 0's character, the words subdivide.c puts: each texel's place in its red and green."""
	return [0x8000 | x | y << 5 | s["PLACE_BLUE"] << 10 for y in range(s["TEXTURE_HEIGHT"])
		for x in range(s["TEXTURE_WIDTH"])]


def pieces_of(s, row):
	"""Slot 0's pieces as projection.py takes them (tlist.c tlist_pieces_make): the character's own rows with one
	column, and with more a copy of it at SCENE_PIECES_VRAM, column by column."""
	columns, rows = row[CASE_COLUMNS], row[CASE_ROWS]
	width, height = s["TEXTURE_WIDTH"] // columns, s["TEXTURE_HEIGHT"] // rows
	return {"columns": columns, "rows": rows, "width": width, "height": height,
		"bytes": width * height * DOT_BYTES,
		"offset": s["PIECES_VRAM"] if columns > 1 else s["TEXTURE_VRAM"]}


def scene_of(s, row):
	"""projection.project's scene for one case."""
	points = [tuple(s["points"][i:i + s["POINT_FIELDS"]]) for i in range(0, len(s["points"]), s["POINT_FIELDS"])]
	normals = [tuple(v / projection.FIX16_ONE for v in s["normals"][i:i + s["POINT_FIELDS"]])
		for i in range(0, len(s["normals"]), s["POINT_FIELDS"])]
	polygons = []
	for p in range(len(s["polygons"]) // s["POLYGON_FIELDS"]):
		r = s["polygons"][p * s["POLYGON_FIELDS"]:(p + 1) * s["POLYGON_FIELDS"]]
		polygons.append({"name": "quad %d" % p, "indices": r[mic3d.POLYGON_P0:mic3d.POLYGON_P0 + CORNERS],
			"sort": r[mic3d.POLYGON_SORT], "plane": r[mic3d.POLYGON_PLANE],
			"textured": r[mic3d.POLYGON_TEXTURED], "ctrl": r[mic3d.POLYGON_CTRL], "pmod": r[mic3d.POLYGON_PMOD],
			"colr": r[mic3d.POLYGON_COLR], "texture_slot": r[mic3d.POLYGON_TEXTURE_SLOT],
			"shading_slot": r[mic3d.POLYGON_SHADING_SLOT]})
	lighting = None
	if row[CASE_LIT]:
		w = s["LIGHT_COLOR"]
		lighting = {"vram": s["LIGHT_GST_VRAM"], "lights": [{
			"dir": tuple(v / projection.FIX16_ONE for v in s["light_dir"]),
			"color": tuple((w >> (c * projection.CHANNEL_BITS)) & projection.CHANNEL_MASK for c in range(3))}]}
	scene = {"fov": s["FOV_ANGLE"], "near_level": s["NEAR_LEVEL"], "far_level": s["FAR_LEVEL"],
		"sort_count": s["SORT_LIST_COUNT"], "gst_vram": s["GST_VRAM"],
		"camera": ((s["CAMERA_X"], s["CAMERA_Y"], s["CAMERA_Z"]), (s["TARGET_X"], s["TARGET_Y"], s["TARGET_Z"]),
			(s["UP_X"], s["UP_Y"], s["UP_Z"])),
		"textures": [(s["TEXTURE_VRAM"], s["TEXTURE_WIDTH"], s["TEXTURE_HEIGHT"]),
			(s["PLAIN_VRAM"], s["PLAIN_WIDTH"], s["PLAIN_HEIGHT"])],
		"meshes": [{"name": MESH, "points": points, "normals": normals,
			"rotation": projection.rot_y(s["FLOOR_TURN"]),
			"translation": (row[CASE_X], row[CASE_Y], row[CASE_Z]), "polygons": polygons}],
		"lighting": lighting, "gouraud_tables": [tuple(s["gouraud"])], "light_vram": s["LIGHT_GST_VRAM"],
		"pieces": {s["TEXTURE_SLOT_PIECES"]: pieces_of(s, row)},
		"subdivide": math.inf if row[CASE_DISTANCE] == s["SUBDIVIDE_ALWAYS"] else row[CASE_DISTANCE]}
	if row[CASE_ORTHO]:
		scene["ortho_scale"] = row[CASE_ORTHO]
	return scene


def quad_views(scene, poly):
	"""A quad's corners in view space."""
	mesh = scene["meshes"][0]
	view_r, view_t = near_texture.view_transform(scene, mesh)
	return [near_texture.vec_add(projection.mat_vec(view_r, mesh["points"][i]), view_t) for i in poly["indices"]]


def is_pieces(scene, poly):
	"""Whether a quad is drawn as pieces, from its distance alone (projection.py decides it with its slack)."""
	return bool(poly["textured"]) and poly["texture_slot"] in scene["pieces"] and scene["subdivide"] != 0 and (
		min(-v[2] for v in quad_views(scene, poly)) < scene["subdivide"])


def memory_checks(s, row, proj):
	"""mic3d.py's words of VDP1 VRAM, and the pieces' characters: each one's words from the whole character."""
	words = character(s)
	out = mic3d.memory_checks(dict(s, texture=words), proj)
	p = pieces_of(s, row)
	for column in range(p["columns"]):
		for r in range(p["rows"]):
			expected = b"".join(words[(r * p["height"] + y) * s["TEXTURE_WIDTH"] + column * p["width"] + x]
				.to_bytes(WORD_BYTES, "big") for y in range(p["height"]) for x in range(p["width"]))
			out.append({"name": "VDP1 VRAM piece, row %d column %d" % (r, column), "space": "vdp1-vram",
				"offset": p["offset"] + (column * p["rows"] + r) * p["bytes"], "expected": expected,
				"mask": b"\xff" * len(expected)})
	return out


def inside(mask):
	"""The pixels of a screen's mask that are INSIDE pixels from any that isn't in it, the screen's edges not
	counting as out of it."""
	for _ in range(INSIDE):
		mask = [m and all(not (0 <= x < SW and 0 <= y < SH) or mask[y * SW + x]
				for x, y in ((i % SW - 1, i // SW), (i % SW + 1, i // SW), (i % SW, i // SW - 1), (i % SW, i // SW + 1)))
			for i, m in enumerate(mask)]
	return mask


def frame_texels(s, rgba):
	"""Each pixel's texel of slot 0's character, (x, y), by its colour, None for any other colour."""
	out = []
	for i in range(0, len(rgba), 4):
		r, g, b = rgba[i] >> CHANNEL_WIDEN, rgba[i + 1] >> CHANNEL_WIDEN, rgba[i + 2] >> CHANNEL_WIDEN
		out.append((r, g) if b == s["PLACE_BLUE"] else None)
	return out


def texels_off(s, poly, reference, shown, pixels):
	"""How far, in texels and the greater of the two directions, the texel each pixel shows is from the place
	perspective puts there or in a pixel within PIXEL_SLACK of it, the nearest, the texel's own half taken off:
	the mean over the pixels, the share of them within one texel, and how many show no texel of the character.
	shown is (x, y) a pixel, whole texels; the quad's own control may flip its character."""
	off, missing = [], 0
	w, h = s["TEXTURE_WIDTH"], s["TEXTURE_HEIGHT"]
	for i in pixels:
		if shown[i] is None:
			missing += 1
			continue
		nearest = math.inf
		for y in range(max(i // SW - PIXEL_SLACK, 0), min(i // SW + PIXEL_SLACK, SH - 1) + 1):
			for x in range(max(i % SW - PIXEL_SLACK, 0), min(i % SW + PIXEL_SLACK, SW - 1) + 1):
				if reference[y * SW + x] is None:
					continue
				u, v = reference[y * SW + x]
				u = 1.0 - u if poly["ctrl"] & projection.CTRL_FLIP_H else u
				v = 1.0 - v if poly["ctrl"] & projection.CTRL_FLIP_V else v
				nearest = min(nearest, max(0.0, abs(u * w - (shown[i][0] + 0.5)) - 0.5,
					abs(v * h - (shown[i][1] + 0.5)) - 0.5))
		off.append(nearest)
	return sum(off) / max(len(off), 1), sum(1 for d in off if d <= 1.0) / max(len(pixels), 1), missing


def frame_checks(s, row, scene, png):
	"""The frame against the perspective-correct picture: how far each quad with slot 0's character and no shading
	is from it; and the whole floor, no pixel of it the back screen's. Returns FAIL lines and, by quad, whether
	it is drawn as pieces and how many texels it is off (main compares the cases')."""
	width, height, rgba = framecheck.read_rgba(str(png))
	if (width, height) != (SW, SH):
		return ["FAIL frame: %dx%d, expected %dx%d" % (width, height, SW, SH)], {}
	shown = frame_texels(s, rgba)
	mesh = scene["meshes"][0]
	distance = projection.view_distance(scene["fov"])
	near = projection.near_far(distance, scene["near_level"], scene["far_level"])[0]
	fails, measured, covered = [], {}, [False] * (SW * SH)
	for poly in mesh["polygons"]:
		reference = near_texture.reference_picture(scene, mesh, poly, near, distance)
		covered = [c or r is not None for c, r in zip(covered, reference)]
		if (not poly["textured"] or poly["texture_slot"] != s["TEXTURE_SLOT_PIECES"]
				or poly["pmod"] & projection.PMOD_GOURAUD):
			continue
		pixels = [i for i, m in enumerate(inside([r is not None for r in reference])) if m]
		if not pixels:
			continue
		divided = is_pieces(scene, poly)
		got = texels_off(s, poly, reference, shown, pixels)
		measured[poly["name"]] = (divided, got[0])
		text = "frame: %s, %s: %d pixels, %.2f texels from perspective, %.1f %% within one" % (poly["name"],
			"%dx%d pieces" % (row[CASE_COLUMNS], row[CASE_ROWS]) if divided else "whole", len(pixels), got[0],
			100 * got[1])
		if got[2]:
			fails.append("FAIL %s: %d pixels show no texel of the character" % (text, got[2]))
		else:
			print("ok   %s" % text)
	back = [(s["BACK_COLOR"] >> (c * projection.CHANNEL_BITS)) & projection.CHANNEL_MASK for c in range(3)]
	left = [i for i, m in enumerate(inside(covered))
		if m and [rgba[4 * i + c] >> CHANNEL_WIDEN for c in range(3)] == back]
	if left:
		fails.append("FAIL frame: %d pixels of the floor are left out, the first (%d, %d)" % (len(left),
			left[0] % SW, left[0] // SW))
	else:
		print("ok   frame: no pixel of the floor is left out")
	return fails, measured


def swap_control(vram, proj):
	"""vram with the characters of two pieces swapped, and the text the FAIL must hold."""
	parts = [f for f in proj["faces"] if f["part"]]
	a = parts[0]
	b = next(f for f in parts if f["srca"] != a["srca"])
	vram = bytearray(vram)
	at = [f["table"] * projection.TABLE_SIZE + chipcheck.CMD["SRCA"] for f in (a, b)]
	words = [vram[o:o + WORD_BYTES] for o in at]
	for o, word in zip(at, reversed(words)):
		vram[o:o + WORD_BYTES] = word
	return bytes(vram), "VDP1 table %d (%s) CMDSRCA" % (a["table"], a["name"])


def run_case(run, control, s, case, build, out):
	"""One case: 0 when it passes, 1 when it fails, 2 when it can't be decided; and its VDP1 VRAM, its frame and
	what frame_checks measured in it."""
	row = case_row(s, case)
	print("case %d: floor at (%d, %d, %d)%s%s, %dx%d pieces, distance %s" % (case, row[CASE_X], row[CASE_Y],
		row[CASE_Z], ", lit" if row[CASE_LIT] else "", ", orthographic" if row[CASE_ORTHO] else "",
		row[CASE_COLUMNS], row[CASE_ROWS],
		"always" if row[CASE_DISTANCE] == s["SUBDIVIDE_ALWAYS"] else row[CASE_DISTANCE]))
	scene = scene_of(s, row)
	try:
		proj = projection.project(scene)
	except projection.Undecidable as e:
		print("subdivide: case %d can't be decided: %s" % (case, e))
		return 2, None
	polygons = scene["meshes"][0]["polygons"]
	print("nearest corners: %s" % ", ".join("%.2f" % min(-v[2] for v in quad_views(scene, p)) for p in polygons))
	divided = [p["name"] for p in polygons if is_pieces(scene, p)]
	parts = [f for f in proj["faces"] if f["part"]]
	cut = sum(1 for f in parts if f["piece"] is not None)
	print("as pieces: %s; %d quads drawn, %d of pieces, %d of those cut; culled %s" % (
		", ".join(divided) or "none", len(proj["faces"]), len(parts), cut,
		", ".join("%d %s" % (len(v), k) for k, v in proj["culled"].items() if v) or "none"))
	if len(divided) != row[CASE_PIECES]:
		print("subdivide: case %d says %d quads are drawn as pieces, the projection %d" % (case, row[CASE_PIECES],
			len(divided)))
		return 2, None
	tables = sum(1 for f in proj["faces"] if f["light_slot"] is not None)
	if tables > s["LIGHT_GST_COUNT"]:
		print("subdivide: case %d takes %d Gouraud tables, the pool holds %d" % (case, tables, s["LIGHT_GST_COUNT"]))
		return 2, None

	out = out / ("case%d" % case)
	out.mkdir(parents=True, exist_ok=True)
	png, cue = out / "frame.png", build / ("mic3d_subdivide%d.cue" % case)
	# As split.py runs its discs: frame_checks reads the whole frame, so there are no regions for framecheck.py.
	code, _, stderr = framecheck.run_emulator(run, cue, mic3d.FRAMES, png, None, out / "dump", extra_args=[])
	if code not in (0, 1):
		print("FAIL case %d: %s on %s, exit %d" % (case, run.kind, cue.name, code))
		return 1, None
	dump = chipcheck.read_dump("subdivide", out, stderr)
	vram, must_name = dump["vdp1-vram"], None
	if control:
		if not parts:
			print("subdivide: --control needs a case drawn as pieces")
			return 2, None
		vram, must_name = swap_control(vram, proj)
		dump["vdp1-vram"] = vram
		print("control: %s" % must_name)
	_, lines = chipcheck.compare_memory(dump, memory_checks(s, row, proj))
	fails = list(lines)
	time_line, time_fail = mic3d.frame_time(dump["vdp2-vram"])
	if time_line:
		print(time_line)
	# The frame says nothing of the texels when it is lit, and the model is the perspective camera's.
	frame_fails, measured = ([], {}) if row[CASE_LIT] or row[CASE_ORTHO] else frame_checks(s, row, scene,
		png)
	for line in ([time_fail] if time_fail else []) + mic3d.check_order(vram, proj) + mic3d.check_vertices(vram,
			proj, VERTEX_TOLERANCE) + mic3d.light_checks(vram, s, proj) + frame_fails:
		print(line)
		fails.append(line)
	if must_name:
		caught = any(must_name in line for line in fails)
		print("control: %s" % ("failed as it must, naming %s" % must_name if caught else
			"no FAIL line names %s" % must_name))
		return 0 if caught else 1, None
	failed = bool(fails)
	print("case %d: %s\n" % (case, "failed" if failed else "passed"))
	return 1 if failed else 0, (vram, png.read_bytes(), measured)


def main(argv):
	parser = argparse.ArgumentParser(description="Check libmic3d's textured quads drawn as pieces of their character.")
	parser.add_argument("build", help="the folder with the mic3d_subdivide discs (<build>/tests/mic3d)")
	parser.add_argument("--case", type=int, help="only this row of scene_subdivide_cases")
	chipcheck.add_emulator_args(parser)
	parser.add_argument("--out", help="output directory (default: <build>/subdivide.out)")
	parser.add_argument("--control", action="store_true",
		help="swap two pieces' characters in the dumped list (with --case, default 1); the check must fail")
	args = parser.parse_args(argv)

	s = chipcheck.read_scene(str(pathlib.Path(__file__).resolve().parent / "subdivide.h"))
	build = pathlib.Path(args.build).resolve()
	out = pathlib.Path(args.out).resolve() if args.out else build / "subdivide.out"
	count = len(s["subdivide_cases"]) // s["SUBDIVIDE_CASE_FIELDS"]
	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print("subdivide: %s" % e)
		return 2
	print("emulator: %s" % run)
	if args.control:
		return run_case(run, True, s, 1 if args.case is None else args.case, build, out)[0]
	if args.case is not None:
		return run_case(run, False, s, args.case, build, out)[0]

	results = {case: run_case(run, False, s, case, build, out) for case in range(count)}
	worst = max(code for code, _ in results.values())
	# The cases that draw nothing as pieces, each where another's floor is and with the same characters: a
	# distance no quad is within leaves what never subdividing does.
	never = {}
	for case in range(count):
		row = case_row(s, case)
		if row[CASE_PIECES] == 0 and results[case][1] is not None:
			never.setdefault(tuple(row[:CASE_DISTANCE]) + (row[CASE_ORTHO],), []).append(case)
	pairs = [(cases[0], other) for cases in never.values() for other in cases[1:]]
	if not pairs:
		print("subdivide: no two cases to compare that draw nothing as pieces")
		return 2
	for a, b in pairs:
		same = results[a][1][:2] == results[b][1][:2]
		print("%s cases %d and %d, distances %d and %d, leave the same VDP1 VRAM and frame" % (
			"ok  " if same else "FAIL", a, b, case_row(s, a)[CASE_DISTANCE], case_row(s, b)[CASE_DISTANCE]))
		worst = max(worst, 0 if same else 1)
	# Each quad drawn as pieces must be closer to perspective than the same quad in the frame of the case that
	# draws the same floor whole. Pieces of one column don't cut the side these quads' depth changes the most
	# along, and near_texture.py's model gives them almost the whole quad's distance: they are not compared.
	compared = 0
	for cases in never.values():
		whole_row, whole = case_row(s, cases[0]), results[cases[0]][1][2]
		for case in range(count):
			row = case_row(s, case)
			if (row[:CASE_COLUMNS] != whole_row[:CASE_COLUMNS] or row[CASE_ORTHO] != whole_row[CASE_ORTHO]
					or row[CASE_COLUMNS] < 2 or results[case][1] is None):
				continue
			for quad, (divided, off) in sorted(results[case][1][2].items()):
				if not divided:
					continue
				compared += 1
				closer = off < whole[quad][1]
				print("%s case %d, %s: %.2f texels from perspective as pieces, %.2f whole (case %d)" % (
					"ok  " if closer else "FAIL", case, quad, off, whole[quad][1], cases[0]))
				worst = max(worst, 0 if closer else 1)
	if not compared:
		print("subdivide: no quad drawn as pieces to compare with a whole one")
		return 2
	print("subdivide: passed" if worst == 0 else "subdivide: failed")
	return worst


if __name__ == "__main__":
	sys.exit(main(sys.argv[1:]))
