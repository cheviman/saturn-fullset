#!/usr/bin/env python3
"""
Name:         cull.py
Description:  Runs libmic3d's cull test discs (#870, sdk/tests/mic3d/cull.c; the steps and the record in cull.h) and
              checks the record: every step's command list with the cull of whole meshes the same as without it,
              meshes left out of every kind of matrix, fewer points transformed, every sphere holding its points.
Version:      0.1.0
Created:      24-12-2026
Author:       Sebastian Toyos

The cull is judged by the program's own list without it: a mesh out of view draws nothing, so leaving it out must not
move a word of the list. What makes the test say something is what it finds when the cull is wrong: --control runs
mic3d_cull_control (spheres of three quarters of the radius) or mic3d_cull_unstretched (a matrix's stretch ignored),
which pass only when some list differs.

    py sdk/tests/mic3d/cull.py <mic3d_cull.cue> [...] [--control] [--frames N] [--out FOLDER] [emulator options]
"""

import argparse
import re
import struct
import sys
import tempfile
from pathlib import Path

# framecheck is in sdk/tests, one folder up from this script.
sys.path.insert(0, str(Path(__file__).resolve().parent.parent))

import framecheck

# The program starts near frame 855 with the US BIOS (#832); two frames a step, each of the fields its list takes.
FRAMES = 6000


def read_header(path):
	"""cull.h's whole numbers."""
	defines = {}
	for name, value in re.findall(r"^#define\s+(CULL_\w+)\s+(0x[0-9A-Fa-f]+|\d+)(?:UL)?\b", path.read_text(encoding="utf-8"),
			re.M):
		defines[name] = int(value, 0)
	return defines


def check(run, cue, h, frames, folder, control):
	dump = folder / (cue.stem + "-dump")
	dump.mkdir(parents=True, exist_ok=True)
	code, lines, stderr = framecheck.run_emulator(run, cue, frames, folder / (cue.stem + ".png"), None, dump)
	if code not in (0, 1):
		return [f"{run.kind}: exit {code}\n" + "\n".join(lines) + stderr[-2000:]], ""
	vram = (dump / "vdp2-vram.bin").read_bytes()
	w = struct.unpack_from(f">{h['CULL_RECORD_WORDS']}I", vram, h["CULL_RECORD_OFFSET"])
	if w[h["CULL_W_DONE"]] != h["CULL_DONE"]:
		return [f"not done in {frames} frames: {w[h['CULL_W_STEPS']]} steps of {h['CULL_STEPS']}"], ""

	kinds = w[h["CULL_W_KIND_CULLED"]:h["CULL_W_KIND_CULLED"] + h["CULL_KINDS"]]
	text = (f"{w[h['CULL_W_STEPS']]} steps, {w[h['CULL_W_COMMANDS']]} commands; left out {w[h['CULL_W_CULLED']]} of "
		f"{w[h['CULL_W_MESHES']]} meshes (by matrix {', '.join(str(k) for k in kinds)}); points {w[h['CULL_W_POINTS']]} "
		f"of {w[h['CULL_W_POINTS_NONE']]}; lists that differ: {w[h['CULL_W_DIFFERENT']]}")
	fails = []
	if w[h["CULL_W_STEPS"]] != h["CULL_STEPS"]:
		fails.append(f"{w[h['CULL_W_STEPS']]} steps, not {h['CULL_STEPS']}")
	if w[h["CULL_W_BOUND_WRONG"]] != 0:
		fails.append(f"{w[h['CULL_W_BOUND_WRONG']]} spheres leave out a point of their mesh")
	if w[h["CULL_W_CULLED_NONE"]] != 0:
		fails.append(f"RENDER_CULL_NONE left out {w[h['CULL_W_CULLED_NONE']]} meshes")
	if w[h["CULL_W_COMMANDS"]] == 0:
		fails.append("nothing was drawn")
	if 0 in kinds:
		fails.append(f"a kind of matrix with no mesh left out: {kinds}")
	if w[h["CULL_W_POINTS"]] >= w[h["CULL_W_POINTS_NONE"]]:
		fails.append("no fewer points")
	if control:
		if w[h["CULL_W_DIFFERENT"]] == 0:
			fails.append("the control's lists are all the same: the test doesn't see a wrong cull")
	elif w[h["CULL_W_DIFFERENT"]] != 0:
		fails.append(f"{w[h['CULL_W_DIFFERENT']]} lists differ, the first at step {w[h['CULL_W_FIRST']]}")
	return fails, text


def main():
	parser = argparse.ArgumentParser(description="libmic3d's cull of a whole mesh: the lists with it and without it.")
	parser.add_argument("cues", nargs="+", help="the mic3d_cull discs' .cue files")
	parser.add_argument("--control", action="store_true", help="the discs are controls: some list must differ")
	parser.add_argument("--frames", type=int, default=FRAMES)
	parser.add_argument("--out", metavar="FOLDER", help="run in this folder and keep it")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()
	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(f"cull: {e}")
		return 2
	print(f"emulator: {run}")
	h = read_header(Path(__file__).resolve().parent / "cull.h")

	failed = False
	with tempfile.TemporaryDirectory(prefix="janus-cull-") as tmp:
		folder = Path(args.out).resolve() if args.out else Path(tmp)
		folder.mkdir(parents=True, exist_ok=True)
		for name in args.cues:
			cue = Path(name).resolve()
			if not cue.is_file():
				print(f"not found: {cue}")
				return 2
			fails, text = check(run, cue, h, args.frames, folder, args.control)
			print(f"{'FAIL' if fails else 'ok'} {cue.stem}{' (control)' if args.control else ''}: {text}")
			for fail in fails:
				print(f"     {fail}")
			failed = failed or bool(fails)
	return 1 if failed else 0


if __name__ == "__main__":
	sys.exit(main())
