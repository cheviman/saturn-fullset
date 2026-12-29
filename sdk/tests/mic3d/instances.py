#!/usr/bin/env python3
"""
Name:         instances.py
Description:  Runs the test disc of a list with animated models and fixed lists in it (#1156, sdk/tests/mic3d/instances.c)
              and checks what it counted: render_meshes_post and render_meshes_xform, with one CPU and with two, leave the
              command tables and the Gouraud tables the four calls leave on the master, word by word.
Version:      0.1.0
Created:      29-12-2026
Author:       Sebastian Toyos

With --control the disc is mic3d_instances_control, whose lists hold the next frame of the animated models: every row must
differ from the calls'. With --refused it is mic3d_instances_refused, which posts a fixed model the camera is out of the
range of and must stop on the assert.

    py sdk/tests/mic3d/instances.py <mic3d_instances.cue> [--control | --refused] [--frames N] [--out FOLDER] [emulator options]
"""

import argparse
import re
import struct
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
# framecheck and chipcheck are in sdk/tests, one folder up from this script.
sys.path.insert(0, str(HERE.parent))

import chipcheck
import framecheck

# The program starts near frame 855 (#832), and draws 128 lists, one or two frames each.
FRAMES = 1900
FRAMES_REFUSED = 1100
ASSERTION = "mesh_fixed_camera_test("
# The least commands a list of the eight models takes.
COMMANDS_LEAST = 100


def read_header():
	text = (HERE / "instances.h").read_text(encoding="utf-8")
	h = {name: int(value.removesuffix("UL"), 0) for name, value in
		re.findall(r"^#define\s+INSTANCES_(\w+)\s+((?:0x[0-9A-Fa-f]+|\d+)(?:UL)?)\s*$", text, re.M)}
	h["names"] = re.findall(r'"([^"]+)"', re.search(r"INSTANCES_ROW_NAMES ([^}]*)\}", text)[1])
	return h


def check(run, cue, frames, folder, control):
	h = read_header()
	dump = folder / "dump"
	dump.mkdir(parents=True, exist_ok=True)
	code, lines, stderr = framecheck.run_emulator(run, cue, frames, folder / "frame.png", None, dump)
	if code != 0:
		return [f"{run.kind}: exit {code}\n" + "\n".join(lines) + stderr[-2000:]]
	rows, words = h["ROWS"], h["ROW_WORDS"]
	record = struct.unpack_from(f">{1 + rows * words}I", (dump / "vdp2-vram.bin").read_bytes(), h["RECORD_OFFSET"])
	if record[0] != h["DONE"]:
		return [f"not done in {frames} frames"]
	fails = []
	for r, name in enumerate(h["names"]):
		lists, commands, other, cmdt_words, table_words = record[1 + r * words:][:words]
		print(f"  {name:16} {lists} compared, {commands:5} commands, {other} of another length, {cmdt_words} words of the "
			f"command tables and {table_words} of the Gouraud tables differ")
		if lists != h["LISTS"] or commands < h["LISTS"] * COMMANDS_LEAST:
			fails.append(f"{name}: {lists} lists of {commands} commands")
		differs = bool(other or cmdt_words or table_words)
		if differs != control:
			fails.append(f"{name}: the list is " + ("the calls' own: the check can't see the change" if control else
				"not the calls'"))
	return fails


def check_refused(run, cue, folder):
	dump = folder / "dump"
	dump.mkdir(parents=True, exist_ok=True)
	code, lines, stderr = framecheck.run_emulator(run, cue, FRAMES_REFUSED, folder / "frame.png", None, dump)
	if code != 0:
		return [f"{run.kind}: exit {code}\n" + "\n".join(lines) + stderr[-2000:]]
	screen = "".join("".join(line.split()) for line in chipcheck.dbgio_text((dump / "vdp2-vram.bin").read_bytes()))
	return [] if ASSERTION in screen else [f"no assert with {ASSERTION}: {screen[:300]}"]


def main():
	parser = argparse.ArgumentParser(description="A list with animated models and fixed lists against the calls.")
	parser.add_argument("cue", help="mic3d_instances's .cue file")
	parser.add_argument("--control", action="store_true", help="the disc is the control: every row must differ")
	parser.add_argument("--refused", action="store_true", help="the disc must stop on its assert")
	parser.add_argument("--frames", type=int, default=FRAMES)
	parser.add_argument("--out", metavar="FOLDER", help="run in this folder and keep it")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()
	cue = Path(args.cue).resolve()
	if not cue.is_file():
		parser.error(f"no such file: {cue}")
	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(f"instances: {e}")
		return 2
	print(f"emulator: {run}")
	with tempfile.TemporaryDirectory(prefix="janus-instances-") as tmp:
		folder = Path(args.out).resolve() if args.out else Path(tmp)
		folder.mkdir(parents=True, exist_ok=True)
		if args.refused:
			fails = check_refused(run, cue, folder)
		else:
			fails = check(run, cue, args.frames, folder, args.control)
	what = " (control)" if args.control else (" (it must stop)" if args.refused else "")
	print(f"{'FAIL' if fails else 'ok'} {cue.stem}{what}")
	for fail in fails:
		print(f"     {fail}")
	return 1 if fails else 0


if __name__ == "__main__":
	sys.exit(main())
