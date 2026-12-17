# Name:         points.py
# Description:  render_point_xform's and render_points_xform's test (#396). Runs each disc of points.h's
#               scene_points_cases, both cameras, with square dots and with dots half as tall as wide (#111), and
#               checks the command list each leaves in VDP1 VRAM: the mesh's two faces give each point's vertex, and
#               each mark of the program's, from either function, must have its four vertices within one dot of its
#               point's vertex (mic3d.py's VERTEX_TOLERANCE, #109); the line to the far point must end at int16_t's
#               end on the far point's side, held as a mesh's vertex is (#142). Then the control, a disc with every
#               mark's y negated, which must fail.
#
#                   py sdk/tests/mic3d/points.py <build>/tests/mic3d [--case N] [emulator options]
# Version:      0.1.1
# Created:      02-12-2026
# Modified:     16-12-2026 (0.1.1: frames counted from power on with the console drive's boot, #832),
#               02-12-2026
# Author:       Sebastian Toyos
#
# The first draft was the local worker's (cranker-llm), from a spec of this session's; reviewed.

import argparse
import os
import pathlib
import sys

sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
import chipcheck
import framecheck
import projection

HERE = pathlib.Path(__file__).resolve().parent

# As mic3d.py's FRAMES.
FRAMES = 1080
# mic3d.py's VERTEX_TOLERANCE (#109): one dot.
VERTEX_TOLERANCE = 1
# The ends of int16_t (#142).
INT16_MAX, INT16_MIN = 32767, -32768
# A command's four vertices.
CORNERS = 4
LETTERS = "ABCD"
# The control disc (points.h, SCENE_POINTS_CONTROL_CASE).
CONTROL_DISC = "mic3d_points_control"


def run_disc(args, cue, out):
	"""A disc on the emulator, for the checks that don't need mic3d.py's. Returns its dump."""
	run = framecheck.resolve_run(args)
	out.mkdir(parents=True, exist_ok=True)
	code, _, stderr = framecheck.run_emulator(run, str(cue), FRAMES, out / "frame.png", None, out / "dump", extra_args=[])
	if code not in (0, 1):
		print("points: %s on %s, exit %d\n%s" % (run.kind, cue, code, stderr))
		sys.exit(2)
	return chipcheck.read_dump("points", out, stderr)


def tables_by_colr(vram):
	"""The VDP1 list's tables by their CMDCOLR: a dict CMDCOLR -> list of table indices, of every walked table t with
	t >= projection.FIRST_TABLE. Returns (dict, broken)."""
	walked, broken = chipcheck.walk_list(vram)
	tables = {}
	for t, _ in walked:
		if t >= projection.FIRST_TABLE:
			tables.setdefault(chipcheck.table_word(vram, t, "COLR"), []).append(t)
	return tables, broken


def corners(vram, t):
	"""A table's four vertices, A to D, as (x, y) pairs."""
	return [(chipcheck.table_sword(vram, t, "X" + l), chipcheck.table_sword(vram, t, "Y" + l)) for l in LETTERS]


def check_list(s, vram):
	"""The command list against points.h's expectations. Returns a list of FAIL lines and prints an ok line for each
	thing that passes."""
	fails = []
	tables, broken = tables_by_colr(vram)
	if broken:
		fails.append("FAIL VDP1 list: %s" % broken)

	# The mesh's faces give each point's vertex.
	faces = s["polygons"]
	n_faces = len(faces) // s["POLYGON_FIELDS"]
	vertex = {}
	for f in range(n_faces):
		colr = s["MESH_COLR"] + f + 1
		found = tables.get(colr, [])
		if len(found) != 1:
			fails.append("FAIL face %d (CMDCOLR 0x%04X) is in the list %d times" % (f, colr, len(found)))
			continue
		t = found[0]
		pts = faces[f * s["POLYGON_FIELDS"]:(f + 1) * s["POLYGON_FIELDS"]]
		cor = corners(vram, t)
		for k in range(CORNERS):
			i = pts[k]
			if i in vertex and vertex[i] != cor[k]:
				fails.append("FAIL point %d: face %d puts it at %s, another face at %s" % (i, f, cor[k], vertex[i]))
			else:
				vertex[i] = cor[k]
		print("ok   face %d: table %d, points %d %d %d %d" % (f, t, pts[0], pts[1], pts[2], pts[3]))

	# The marks of the program's, from each function, must be on the mesh's vertex.
	n_points = len(s["points"]) // s["POINT_FIELDS"]
	for i in range(n_points):
		if i not in vertex:
			continue
		vx, vy = vertex[i]
		for func, base in (("render_point_xform", s["POINT_COLR"]), ("render_points_xform", s["POINTS_COLR"])):
			colr = base + i + 1
			found = tables.get(colr, [])
			if len(found) != 1:
				fails.append("FAIL point %d, %s's mark (CMDCOLR 0x%04X) is in the list %d times" % (i, func, colr, len(found)))
				continue
			t = found[0]
			cor = corners(vram, t)
			if all(abs(x - vx) <= VERTEX_TOLERANCE and abs(y - vy) <= VERTEX_TOLERANCE for x, y in cor):
				print("ok   point %d, %s: %s, the mesh's %s" % (i, func, cor[0], (vx, vy)))
			else:
				fails.append("FAIL point %d, %s's mark at %s is not on the mesh's vertex %s" % (i, func, cor, (vx, vy)))

	# The far line: A on point 0's vertex, B at int16_t's end on the far point's side.
	far_colr = s["FAR_COLR"]
	found = tables.get(far_colr, [])
	if len(found) != 1:
		fails.append("FAIL the far line (CMDCOLR 0x%04X) is in the list %d times" % (far_colr, len(found)))
	else:
		t = found[0]
		cor = corners(vram, t)
		ax, ay = cor[0]
		bx, by = cor[1]
		if 0 not in vertex:
			fails.append("FAIL the far line's A has no vertex to check against")
		else:
			v0x, v0y = vertex[0]
			if abs(ax - v0x) <= VERTEX_TOLERANCE and abs(ay - v0y) <= VERTEX_TOLERANCE:
				print("ok   the far line's A at %s, the mesh's %s" % ((ax, ay), (v0x, v0y)))
			else:
				fails.append("FAIL the far line's A at %s is not on the mesh's vertex %s" % ((ax, ay), (v0x, v0y)))
		if 0 not in vertex or 2 not in vertex:
			fails.append("FAIL the far line's B has no points 0 and 2 to tell the far point's side")
		else:
			expected = INT16_MAX if vertex[2][0] > vertex[0][0] else INT16_MIN
			if bx == expected:
				print("ok   the far point's x held at %d" % expected)
			else:
				fails.append("FAIL the far point's x is %d, not held at %d" % (bx, expected))

	# Every other CMDCOLR in the list.
	known = set()
	for f in range(n_faces):
		known.add(s["MESH_COLR"] + f + 1)
	for i in range(n_points):
		known.add(s["POINT_COLR"] + i + 1)
		known.add(s["POINTS_COLR"] + i + 1)
	known.add(far_colr)
	for colr, found in tables.items():
		if colr not in known:
			fails.append("FAIL VDP1 list: table %d, CMDCOLR 0x%04X, is none of points.h's" % (found[0], colr))

	return fails


def check_disc(args, s, name, cue, out):
	"""One disc: run it and check its list. Returns its FAIL lines."""
	dump = run_disc(args, cue, out)
	return check_list(s, dump["vdp1-vram"])


def main(argv):
	parser = argparse.ArgumentParser(description="render_point_xform's and render_points_xform's test (#396).")
	parser.add_argument("build", help="the folder with the discs (<build>/tests/mic3d)")
	parser.add_argument("--case", type=int, action="append", help="only this row of scene_points_cases, and no control")
	chipcheck.add_emulator_args(parser)
	parser.add_argument("--out", help="output directory (default: <build>/points.out)")
	args = parser.parse_args(argv)

	s = chipcheck.read_scene(str(HERE / "points.h"))
	build = pathlib.Path(args.build).resolve()
	out = pathlib.Path(args.out).resolve() if args.out else build / "points.out"

	count = len(s["points_cases"]) // s["POINTS_CASE_FIELDS"]
	bad = 0
	for c in args.case if args.case is not None else range(count):
		row = s["points_cases"][c * s["POINTS_CASE_FIELDS"]:(c + 1) * s["POINTS_CASE_FIELDS"]]
		name = "mic3d_points%d" % c
		camera = "perspective" if row[0] == s["CAMERA_PERSPECTIVE"] else "orthographic"
		print("points: %s, %s, HRESO %d, LSMD %d" % (name, camera, row[1], row[2]), flush=True)
		fails = check_disc(args, s, name, build / (name + ".cue"), out / name)
		if fails:
			bad += len(fails)
			for line in fails:
				print(line)
			print("FAIL %s: %d checks failed" % (name, len(fails)))
		else:
			print("ok   %s" % name)

	if args.case is None:
		name = CONTROL_DISC
		fails = check_disc(args, s, name, build / (name + ".cue"), out / name)
		if not fails:
			print("FAIL %s: not caught" % name)
			bad += 1
		else:
			other = [l for l in fails if not l.startswith("FAIL point ")]
			if other:
				for line in fails:
					print(line)
				print("FAIL %s: failed for another reason" % name)
				bad += len(fails)
			else:
				for line in fails:
					print(line)
				print("ok   %s: caught, %d marks off their vertices" % (name, len(fails)))

	print("points: passed" if not bad else "points: %d checks failed" % bad)
	return 0 if not bad else 1


if __name__ == "__main__":
	sys.exit(main(sys.argv[1:]))