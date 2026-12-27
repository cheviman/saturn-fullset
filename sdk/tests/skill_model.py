#!/usr/bin/env python3
"""
Name:         skill_model.py
Description:  The steps of the template's agent skill for a 3D model (#1051), .claude/skills/janus/reference/models.md, done as
              the page says them on projects that an installed Janus's janus new makes: the sheet, the build's line, the
              page's own program and the disc, whose frame must be the sheet's picture of the converted model.
Version:      0.2.0
Created:      27-12-2026
Modified:     27-12-2026 (0.2.0: a model with decisions, #1049)
Author:       Sebastian Toyos

    py sdk/tests/skill_model.py <installed Janus> [--keep <folder>] [--control] [emulator options]

Three models: the viewer sample's crate, with a picture, drawn the usual way; two frames of the walker sample from their lists; and
the crate with a decisions file beside it (#1049), its lid in another colour and raised, which nothing else of the project names.
Only what is in the project is read once its model is copied there. The frame's dots that aren't the sheet's are the edges of a
face or of a colour in its picture, whose place in it satasset works out and the VDP1 steps (tools/asset/mesh_sheet.c): a few of
a hundred. The control compares each with another's sheet, the
decided crate with the crate as its file has it, which must not pass. The toolchain is found as new_project.py finds
it, and CMAKE in the environment picks the cmake.
"""

import argparse
import os
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

import buildlog
import framecheck

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools" / "tests"))
from satasset_mesh_sheet import BEHIND, Sheet  # noqa: E402

PAGE = Path(".claude/skills/janus/reference/models.md")
SAMPLES = ROOT / "sdk" / "samples"
FRAMES = 1300           # The disc's program starts at about 680 with this BIOS, and at 860 with a slower drive
APART_MOST = 8.0        # Of a hundred of the model's dots
WALK_VIEW = "distance 120\nheight 40\nturn 30\ntarget 0 30 0\nfov 90 352\nlight 0.48 -0.6 -0.64 24 23 20\n"
CRATE_VIEW = "distance 150\nheight 70\nturn 35\ntarget 0 0 0\nfov 90 352\nlight 0.48 -0.6 -0.64 24 23 20\n"
DECISIONS = """janus-model-decisions 1
# The lid in one colour, and raised 16.
point 1 -31.5 31.5 32
point 2 31.5 31.5 32
point 3 31.5 31.5 -32
point 4 -31.5 31.5 -32
color 1 2 3 4 to 200 40 160
extrude 1 2 3 4 by 0 16 0 as 5 6 7 8
"""
# Its files, its view, the words of saturn_add_asset, satasset's options, and the sheet's rows and the column of the way drawn
CRATE = [SAMPLES / "viewer" / n for n in ("model.obj", "model.mtl", "model.png")]
MODELS = {
	"crate": (CRATE, CRATE_VIEW, "", [], 1, 1),
	"walker": ([SAMPLES / "walker" / n for n in ("walk_0.dae", "walk_1.dae", "visor.png")], WALK_VIEW,
		" FRAMES models/walk_1.dae FIXED", ["--frame", "models/walk_1.dae", "--fixed"], 2, 2),
	"decided": (CRATE, CRATE_VIEW, "", [], 1, 1),
}


def run(cmd, cwd):
	r = subprocess.run([str(c) for c in cmd], cwd=cwd, capture_output=True, text=True, encoding="utf-8", errors="replace")
	if r.returncode:
		raise SystemExit(buildlog.command_failure(cmd, r))


def model_of(dots, wide, behind):
	"""The dots that aren't the back's, by their place from the first column and the first line that have one, in 5 bits a
	channel, as the VDP1 has them."""
	places = [(i % wide, i // wide, dot) for i, dot in enumerate(dots) if dot != behind]
	left, top = min(p[0] for p in places), min(p[1] for p in places)
	return {(x - left, y - top): tuple(c >> 3 for c in dot) for x, y, dot in places}


def project_make(prefix, base, name):
	"""The page's steps. Returns the project's folder and the sheet's pictures of the way the disc draws."""
	files, view, words, options, rows, column = MODELS[name]
	exe = ".exe" if os.name == "nt" else ""
	janus, satasset = prefix / "bin" / f"janus{exe}", prefix / "bin" / f"satasset{exe}"
	cmake = os.environ.get("CMAKE", "cmake")
	run([janus, "new", name], base)
	project = base / name
	(project / "models").mkdir()
	(project / "build").mkdir()
	for file in files:
		shutil.copy(file, project / "models")
	(project / "models" / "model.view").write_text(view, encoding="ascii")
	source = f"models/{files[0].name}"
	if name == "decided":
		(project / f"{source}.decisions").write_text(DECISIONS, encoding="ascii")
	run([satasset, "mesh", source, "build/look.c", "build/look.h", "model", "--view", "models/model.view", "--costs",
		"build/look.json", "--sheet", "build/look.png", *options], project)
	run([janus, "add", "mic3d"], project)
	lists = project / "CMakeLists.txt"
	lists.write_text(lists.read_text(encoding="utf-8")
		+ f"\nsaturn_add_asset({name} {source} FORMAT mesh NAME model VIEW models/model.view{words})\n", encoding="utf-8")
	page = (project / PAGE).read_text(encoding="utf-8")
	(project / "main.c").write_text(re.search(r"^```c\n(.*?)^```$", page, re.M | re.S)[1], encoding="utf-8")
	run([cmake, "--preset", "saturn"], project)
	run([cmake, "--build", "--preset", "saturn"], project)
	costs = project / "build" / "saturn" / f"{name}.assets" / "model.costs.json"
	if not costs.is_file():
		raise SystemExit(f"{name}: the build left no {costs.name}, where the page says it is")
	sheet = Sheet(project / "build" / "look.png", 3 if "--fixed" in options else 2, rows)
	return project, [model_of(sheet.picture(column, r), sheet.w, BEHIND) for r in range(rows)]


def apart(one, other):
	"""How many dots of a hundred aren't the same in both."""
	places = one.keys() | other.keys()
	return 100.0 * sum(one.get(p) != other.get(p) for p in places) / len(places)


def main():
	parser = argparse.ArgumentParser(description="The agent skill's steps for a model, done on an installed Janus (#1051).")
	parser.add_argument("janus", type=Path)
	parser.add_argument("--keep", type=Path)
	parser.add_argument("--control", action="store_true", help="each disc against the other's sheet: it must fail")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()
	emulator = framecheck.resolve_run(args)
	base = args.keep.resolve() if args.keep else Path(tempfile.mkdtemp(prefix="janus-model-"))
	base.mkdir(parents=True, exist_ok=True)
	failed = 0
	try:
		sheets, frames = {}, {}
		for name in MODELS:
			project, sheets[name] = project_make(args.janus.resolve(), base, name)
			frame = base / f"{name}.png"
			code, lines, errors = framecheck.run_emulator(emulator, project / "build" / "saturn" / f"{name}.cue", FRAMES, frame)
			if code:
				raise SystemExit(f"the emulator ended with {code}\n" + "\n".join(lines[-5:]) + errors[-500:])
			wide, _, rgba = framecheck.read_rgba(frame)
			dots = [tuple(rgba[i:i + 3]) for i in range(0, len(rgba), 4)]
			frames[name] = model_of(dots, wide, dots[0])
		for name in MODELS:
			against = {"crate": "walker", "walker": "decided", "decided": "crate"}[name] if args.control else name
			off = min(apart(frames[name], picture) for picture in sheets[against])
			failed += off > APART_MOST
			print(f"{'FAIL' if off > APART_MOST else 'ok  '} {name}: {len(frames[name])} dots on the disc's frame, {off:.1f} % not the "
				f"{against}'s of the sheet")
	finally:
		if not args.keep:
			shutil.rmtree(base, ignore_errors=True)
	if args.control:
		print("ok   the control failed, as it must" if failed == len(MODELS) else "FAIL the control passed")
		return failed != len(MODELS)
	return failed > 0


if __name__ == "__main__":
	sys.exit(main())
