#!/usr/bin/env python3
"""
Name:         hide.py
Description:  Runs libmic3d's occluder and portal test discs (#702, sdk/tests/mic3d/hide.c; the steps and the record in
              hide.h) and checks the record: every step's picture with the tests the same dot for dot as without them,
              meshes left out in every kind of step, none of them with a point before its occluder, fewer points
              transformed, and not a dot outside the rectangle a portal takes.
Version:      0.2.0
Created:      24-12-2026
Modified:     24-12-2026 (0.2.0: the dots outside the portals' rectangles, #1016)
Author:       Sebastian Toyos

The tests are judged by the picture without them, read from the VDP1's frame buffer: a mesh an occluder hides, or out of
its portal, must not have a dot in it. --control runs mic3d_hide_control (occluders a quarter larger than they are drawn,
portals a quarter smaller and their faces not clipped), which passes only when a picture differs of an occluder's steps
and one of a portal's, and dots show outside the portals.

    py sdk/tests/mic3d/hide.py <mic3d_hide.cue> [--control] [--frames N] [--out FOLDER] [emulator options]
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

# The program starts near frame 855 with the US BIOS (#832), and a step is two or three drawings whose dots the CPU reads.
FRAMES = 12000
KINDS = ("occluders square to the view", "an occluder at a slant", "a portal", "a portal in a portal")


def read_header(path):
	"""hide.h's whole numbers."""
	defines = {}
	for name, value in re.findall(r"^#define\s+(HIDE_\w+)\s+(0x[0-9A-Fa-f]+|\d+)(?:UL)?(?=\s|$)",
			path.read_text(encoding="utf-8"), re.M):
		defines[name] = int(value, 0)
	return defines


def check(run, cue, h, frames, folder, control):
	dump = folder / (cue.stem + "-dump")
	dump.mkdir(parents=True, exist_ok=True)
	code, lines, stderr = framecheck.run_emulator(run, cue, frames, folder / (cue.stem + ".png"), None, dump)
	if code not in (0, 1):
		return [f"{run.kind}: exit {code}\n" + "\n".join(lines) + stderr[-2000:]], ""
	vram = (dump / "vdp2-vram.bin").read_bytes()
	w = struct.unpack_from(f">{h['HIDE_RECORD_WORDS']}I", vram, h["HIDE_RECORD_OFFSET"])
	if w[h["HIDE_W_DONE"]] != h["HIDE_DONE"]:
		return [f"not done in {frames} frames: {w[h['HIDE_W_STEPS']]} steps of {h['HIDE_STEPS']}"], ""

	def kinds(at):
		return w[h[at]:h[at] + h["HIDE_KINDS"]]

	left, dots, different = kinds("HIDE_W_KIND_LEFT"), kinds("HIDE_W_KIND_DOTS"), kinds("HIDE_W_KIND_DIFFERENT")
	text = (f"{w[h['HIDE_W_STEPS']]} steps; points {w[h['HIDE_W_POINTS']]} of {w[h['HIDE_W_POINTS_OFF']]}; before the occluder "
		f"{w[h['HIDE_W_FRONT']]} meshes, {w[h['HIDE_W_FRONT_LEFT']]} left out; {w[h['HIDE_W_REFUSED']]} occluders not taken, "
		f"{w[h['HIDE_W_CLOSED']]} portals closed; pictures that differ: {sum(different)}")
	for k, name in enumerate(KINDS):
		text += f"\n     {name}: {left[k]} meshes left out, {dots[k]} dots drawn, {different[k]} pictures differ"
	outside, outside_off = w[h["HIDE_W_OUTSIDE"]], w[h["HIDE_W_OUTSIDE_OFF"]]
	text += f"\n     outside the portals' rectangles: {outside} dots, {outside_off} with the tests off"
	fails = []
	if outside_off == 0:
		fails.append("no dot outside a portal with the tests off")
	if w[h["HIDE_W_STEPS"]] != h["HIDE_STEPS"]:
		fails.append(f"{w[h['HIDE_W_STEPS']]} steps, not {h['HIDE_STEPS']}")
	if w[h["HIDE_W_OFF_COUNTED"]] != 0:
		fails.append(f"{w[h['HIDE_W_OFF_COUNTED']]} meshes left out with the tests off")
	if 0 in left:
		fails.append(f"a kind of step with no mesh left out: {left}")
	if 0 in dots:
		fails.append(f"a kind of step that draws nothing: {dots}")
	if w[h["HIDE_W_FRONT"]] == 0:
		fails.append("no mesh before an occluder")
	if w[h["HIDE_W_POINTS"]] >= w[h["HIDE_W_POINTS_OFF"]]:
		fails.append("no fewer points")
	if control:
		if not (different[0] + different[1]) or not (different[2] + different[3]):
			fails.append(f"the control's pictures are the same: {different}")
		if outside == 0:
			fails.append("the control draws nothing outside its portals")
	else:
		if sum(different):
			fails.append(f"{sum(different)} pictures differ, the first at step {w[h['HIDE_W_FIRST']]}")
		if outside != 0:
			fails.append(f"{outside} dots outside the portals' rectangles")
		if w[h["HIDE_W_FRONT_LEFT"]] != 0:
			fails.append(f"{w[h['HIDE_W_FRONT_LEFT']]} meshes left out before their occluder")
	return fails, text


def main():
	parser = argparse.ArgumentParser(description="libmic3d's occluders and portals: the pictures with them and without them.")
	parser.add_argument("cues", nargs="+", help="the mic3d_hide discs' .cue files")
	parser.add_argument("--control", action="store_true", help="the discs are controls: some pictures must differ")
	parser.add_argument("--frames", type=int, default=FRAMES)
	parser.add_argument("--out", metavar="FOLDER", help="run in this folder and keep it")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()
	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(f"hide: {e}")
		return 2
	print(f"emulator: {run}")
	h = read_header(Path(__file__).resolve().parent / "hide.h")

	failed = False
	with tempfile.TemporaryDirectory(prefix="janus-hide-") as tmp:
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
