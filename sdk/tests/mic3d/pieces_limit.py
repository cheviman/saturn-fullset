# Name:         pieces_limit.py
# Description:  The pieces' limit's test (#375). For each row of subdivide.h's scene_pieces_limit_cases, or the one
#               --case picks, runs its disc, which gives its texture's pieces that many columns, by hand or with
#               tlist_pieces_make. Past the most libmic3d draws, the program must have stopped on the assert that
#               names the limit, with no command in the list; at the most, the command list must be the one
#               projection.py works out, each textured quad as that many pieces, and no assert. --control asks each
#               row for the other result, and each must fail naming it.
#
#                   py sdk/tests/mic3d/pieces_limit.py <build>/tests/mic3d [--case N] [--control] [emulator options]
# Version:      0.1.0
# Created:      30-11-2026
# Modified:     30-11-2026
# Author:       Sebastian Toyos

import argparse
import os
import pathlib
import sys

sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
import chipcheck
import framecheck
import projection

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import mic3d
import subdivide

# scene_pieces_limit_cases's columns.
COLUMNS, HOW = 0, 1
ASSERTION = "Assertion"
NO_ASSERT = "no assert naming the limit"
ASSERTED = "assertion on the screen"


def scene_of(s, columns):
	"""projection.project's scene of the limit discs: the floor's, with slot 0 cut in columns pieces that all take
	slot 1's character (subdivide.c _pieces_limit_set)."""
	scene = subdivide.scene_of(s, subdivide.case_row(s, s["PIECES_LIMIT_FLOOR"]))
	scene["pieces"] = {s["TEXTURE_SLOT_PIECES"]: {"columns": columns, "rows": 1, "offset": s["PLAIN_VRAM"],
		"width": s["PLAIN_WIDTH"], "height": s["PLAIN_HEIGHT"], "bytes": 0}}
	return scene


def run_case(run, s, case, build, out, control):
	"""Returns (the FAIL lines, the text one of them must hold when control asks for the other result)."""
	columns, how = s["pieces_limit_cases"][case * s["PIECES_LIMIT_CASE_FIELDS"]:
		(case + 1) * s["PIECES_LIMIT_CASE_FIELDS"]]
	stops = (columns > s["PIECES_COLUMNS_MAX"]) != control
	print("case %d: %d columns %s: %s" % (case, columns,
		"by hand" if how == s["PIECES_BY_HAND"] else "made", "libmic3d must stop" if stops else "all must be drawn"))
	out.mkdir(parents=True, exist_ok=True)
	cue = build / ("mic3d_pieces_limit%d.cue" % case)
	code, _, stderr = framecheck.run_emulator(run, cue, mic3d.FRAMES, out / "frame.png", None, out / "dump",
		extra_args=[])
	if code not in (0, 1):
		line = "FAIL case %d: %s on %s, exit %d" % (case, run.kind, cue.name, code)
		print(line)
		return [line], ""
	dump = chipcheck.read_dump("pieces_limit", out, stderr)
	vram = dump["vdp1-vram"]
	screen = "".join("".join(line.split()) for line in chipcheck.dbgio_text(dump["vdp2-vram"]))
	if stops:
		message = "%d columns of pieces asked, TEXTURE_PIECES_COLUMNS_MAX is %d" % (columns, s["PIECES_COLUMNS_MAX"])
		fails = []
		if message.replace(" ", "") in screen:
			print("ok   libmic3d stopped on its assert: %s" % message)
		else:
			fails.append('FAIL %s: expected "%s"' % (NO_ASSERT, message))
		# The program stopped before it put its first list: the preamble's end is all the VDP1 could read.
		walked, _ = chipcheck.walk_list(vram)
		drawn = [t for t, _ in walked if t >= projection.FIRST_TABLE]
		if drawn:
			fails.append("FAIL VDP1 list: %d commands, the first in table %d, after an assert on the first frame"
				% (len(drawn), drawn[0]))
		for line in fails:
			print(line)
		return fails, NO_ASSERT
	fails = []
	if ASSERTION in screen:
		fails.append("FAIL %s: %s" % (ASSERTED, screen[:160]))
		print(fails[-1])
	if columns <= s["PIECES_COLUMNS_MAX"]:
		try:
			proj = projection.project(scene_of(s, columns))
		except projection.Undecidable as e:
			print("pieces_limit: case %d can't be decided: %s" % (case, e))
			sys.exit(2)
		parts = [f for f in proj["faces"] if f["part"]]
		print("the projection: %d quads, %d of them pieces" % (len(proj["faces"]), len(parts)))
		if len(parts) < columns:
			print("pieces_limit: case %d draws no quad as %d pieces" % (case, columns))
			sys.exit(2)
		_, lines = chipcheck.compare_memory(dump, mic3d.memory_checks(dict(s, texture=subdivide.character(s)), proj))
		fails += lines
		for line in (mic3d.check_order(vram, proj) + mic3d.check_vertices(vram, proj, subdivide.VERTEX_TOLERANCE)
				+ mic3d.light_checks(vram, s, proj)):
			print(line)
			fails.append(line)
	return fails, ASSERTED


def main(argv):
	parser = argparse.ArgumentParser(description="The pieces' limit's test (#375).")
	parser.add_argument("build", help="the folder with the mic3d_pieces_limit discs (<build>/tests/mic3d)")
	parser.add_argument("--case", type=int, help="only this row of scene_pieces_limit_cases")
	parser.add_argument("--control", action="store_true",
		help="ask each row for the other row's result; each must fail naming what is missing")
	chipcheck.add_emulator_args(parser)
	parser.add_argument("--out", help="output directory (default: <build>/pieces_limit.out)")
	args = parser.parse_args(argv)

	s = chipcheck.read_scene(str(pathlib.Path(__file__).resolve().parent / "subdivide.h"))
	build = pathlib.Path(args.build).resolve()
	out = pathlib.Path(args.out).resolve() if args.out else build / "pieces_limit.out"
	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print("pieces_limit: %s" % e)
		return 2
	print("emulator: %s" % run)
	cases = (range(len(s["pieces_limit_cases"]) // s["PIECES_LIMIT_CASE_FIELDS"]) if args.case is None
		else [args.case])
	bad = 0
	for case in cases:
		fails, must_name = run_case(run, s, case, build, out / ("case%d" % case), args.control)
		if not args.control:
			bad += bool(fails)
		elif any(must_name in line for line in fails):
			print("control: case %d failed as it must, naming: %s" % (case, must_name))
		else:
			print("control: case %d: no FAIL line names: %s" % (case, must_name))
			bad += 1
	print("pieces_limit: %d of %d cases fail%s" % (bad, len(cases), " as a control" if args.control else "") if bad
		else "pieces_limit: passed")
	return 1 if bad else 0


if __name__ == "__main__":
	sys.exit(main(sys.argv[1:]))
