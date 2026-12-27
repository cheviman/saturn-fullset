#!/usr/bin/env python3
"""
Name:         walker.py
Description:  Checks the walker sample (#1047): that the models in this folder are make_model.py's, and that the command list
              the disc leaves in VDP1 VRAM is the robot of a moment of its walk.
Version:      0.2.0
Created:      26-12-2026
Modified:     26-12-2026 (0.2.0: the robot from its list, #1048)
Author:       Sebastian Toyos

The reference is make_model.py's points, put on the screen here in floating point: what satasset wrote and libmic3d worked
out is never read back. Every command must be a face of the robot within a dot, one that looks at the camera, and every face
that plainly does must have its command. The disc is run with START pressed, which stops the walk at the first file, and
walking, where a sixtieth of the walk must be found whose points, on the line between two files', are the picture's. Then
stopped again with A pressed: the robot from its list (#1048) must be a face's in each command, and the same picture but for
a share of its dots, LIST_DOTS_SHARE; and with the camera taken out of the list's side, the usual commands again.
The control asks the stopped robot to be another file's, and the list's picture to be another moment's.

    py sdk/samples/walker/walker.py --files                       the models alone, with no emulator
    py sdk/samples/walker/walker.py <walker.cue> [--control] [--out FOLDER] [emulator options]
"""

import argparse
import json
import math
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
sys.path.insert(0, str(HERE.parent.parent / "tests"))

import chipcheck
import framecheck
import make_model

SCREEN_WIDTH = 352
# The program starts near frame 855 (#832).
START_FRAME = 1000
PRESS_FRAMES = 6
FRAMES = 1100
# A command's corner is libmic3d's, floored, and the matrices are of fix16: a dot and a bit of it.
CORNER_DOTS = 1.3
# A face this near to being on edge, in dots of area, may have its command or not.
EDGE_AREA = 12.0
# The pad (SMPC User's Manual ST-169-R1 p. 49): START is bit 3 of the first byte, 0 when it is pressed.
PAD_NONE = {"peripheral1": "pad", "pad1a": 0xFF, "pad1b": 0xFF}
PAD_START = {"peripheral1": "pad", "pad1a": 0xF7, "pad1b": 0xFF}
PAD_A = {"peripheral1": "pad", "pad1a": 0xFB, "pad1b": 0xFF}
PAD_LEFT = {"peripheral1": "pad", "pad1a": 0xBF, "pad1b": 0xFF}
# How much of the robot's picture its list may have otherwise than the usual way. Neither is exact: that one sorts whole faces
# by their middle, and no order of the list is right for all of its side (0.37 % of its dots, satasset says of walk.view).
LIST_DOTS_SHARE = 0.05
# Presses of Left that take the camera from 30 degrees to 15 before walk.view's first.
AWAY_STEPS = 9


def check_files():
	"""The script's files against the folder's. Windows checks a text file out with the repository's line ends, LF."""
	wrong = [name for name, data in make_model.files().items()
		if not (HERE / name).is_file() or (HERE / name).read_bytes() != data]
	print("ok   the models are make_model.py's" if not wrong else f"FAIL not make_model.py's: {', '.join(wrong)}")
	return not wrong


def robot_points(frame):
	"""A file's points as satasset turns them, Z up to Y up, and its faces."""
	r = make_model.robot(frame / make_model.WALK_FRAMES)
	grid, unit = make_model.GRID, make_model.UNIT
	points = [tuple(round(x * unit / grid) * grid for x in p) for p in r.points]
	return [(x, z, -y) for x, y, z in points], [corners for _, corners, _ in r.faces]


def dot(a, b):
	return sum(x * y for x, y in zip(a, b))


def screen_points(points, view):
	"""Each point's dot from the middle of the screen, y down, by view.h's camera."""
	turn = math.radians(view["CAMERA_TURN"])
	at = (math.sin(turn) * view["CAMERA_DISTANCE"], view["CAMERA_HEIGHT"], math.cos(turn) * view["CAMERA_DISTANCE"])
	ahead = [t - a for t, a in zip((0.0, view["TARGET_HEIGHT"], 0.0), at)]
	length = math.sqrt(dot(ahead, ahead))
	ahead = [x / length for x in ahead]
	flat = math.hypot(ahead[0], ahead[2])
	right = (-ahead[2] / flat, 0.0, ahead[0] / flat)
	up = (right[1] * ahead[2] - right[2] * ahead[1], right[2] * ahead[0] - right[0] * ahead[2],
		right[0] * ahead[1] - right[1] * ahead[0])
	distance = SCREEN_WIDTH / 2 / math.tan(math.radians(view["FOV_ANGLE"] * 360 / 65536) / 2)
	out = []
	for p in points:
		v = [x - a for x, a in zip(p, at)]
		depth = dot(v, ahead)
		out.append((dot(v, right) * distance / depth, -dot(v, up) * distance / depth))
	return out


def area(corners):
	"""Twice the area, more than none when the face looks at the camera: its corners go against the clock, y up."""
	return sum(b[0] * a[1] - a[0] * b[1] for a, b in zip(corners, corners[1:] + corners[:1]))


def read_quads(vram):
	"""The corners of every polygon and sprite the VDP1 draws, in its order, but libjanus's polygon of the erase's colour, 0,
	over the rows the erase doesn't reach (vdp1_erase.c): no face of the robot has that colour."""
	order, broken = chipcheck.walk_list(vram)
	if broken:
		return None, broken
	quads = []
	for index, drawn in order:
		# 2 is a distorted sprite and 4 a polygon (VDP1 User's Manual ST-013-R3, CMDCTRL's Comm)
		kind = chipcheck.table_word(vram, index, "CTRL") & chipcheck.CTRL_COMM
		if drawn and (kind == 2 or (kind == 4 and chipcheck.table_word(vram, index, "COLR") != 0)):
			quads.append([(chipcheck.table_sword(vram, index, "X" + c), chipcheck.table_sword(vram, index, "Y" + c)) for c in "ABCD"])
	return quads, None


def apart(quad, corners):
	"""How far a command is from a face's corners, whichever of them it starts at."""
	return min(max(max(abs(x + 0.5 - cx), abs(y + 0.5 - cy)) for (x, y), (cx, cy) in zip(quad, corners[k:] + corners[:k]))
		for k in range(4))


def compare(quads, points, faces, view):
	"""What is wrong with the list as a picture of these points."""
	screen = screen_points(points, view)
	shapes = [[screen[c] for c in corners] for corners in faces]
	left = {f for f, shape in enumerate(shapes) if area(shape) > -EDGE_AREA}
	wrong = []
	for q, quad in enumerate(quads):
		f = min(left, key=lambda g: apart(quad, shapes[g]), default=None)
		if f is None or apart(quad, shapes[f]) > CORNER_DOTS + 0.5:
			wrong.append(f"command {q} {quad} is no face of the robot's")
			continue
		left.discard(f)
	wrong += [f"face {f} looks at the camera and has no command" for f in sorted(left) if area(shapes[f]) > EDGE_AREA]
	return wrong


def compare_list(quads, points, faces, view):
	"""What is wrong with the list of a side as a picture of these points: a command that is no face, either way it looks."""
	screen = screen_points(points, view)
	shapes = [[screen[c] for c in corners] for corners in faces]
	return [f"command {q} {quad} is no face of the robot's" for q, quad in enumerate(quads)
		if min(apart(quad, shape) for shape in shapes) > CORNER_DOTS + 0.5]


def pictures_apart(a, b):
	"""The dots of two frames that differ, as a share of the ones that aren't the back's colour in the first."""
	w, h, one = framecheck.read_rgba(a)
	_, _, two = framecheck.read_rgba(b)
	if len(one) != len(two):
		return 1.0
	back = one[:3]
	dots = [(one[i:i + 3], two[i:i + 3]) for i in range(0, w * h * 4, 4)]
	return sum(1 for x, y in dots if x != y) / max(1, sum(1 for x, _ in dots if x != back))


def between(a, b, part):
	return [tuple(x + (y - x) * part for x, y in zip(p, q)) for p, q in zip(a, b)]


def run_disc(run, cue, steps, folder, name, frames=FRAMES):
	folder = folder / name
	(folder / "dump").mkdir(parents=True, exist_ok=True)
	(folder / "input.json").write_text(json.dumps(steps), encoding="utf-8")
	code, lines, stderr = framecheck.run_emulator(run, cue, frames, folder / "frame.png", str(folder / "input.json"), folder / "dump")
	if code != 0:
		return None, f"{run.kind}: exit {code}\n" + "\n".join(lines) + stderr[-2000:]
	return read_quads((folder / "dump" / "vdp1-vram.bin").read_bytes())


def check_disc(run, cue, folder, control):
	view = chipcheck.read_scene(str(HERE / "view.h"))
	walk = [robot_points(f)[0] for f in range(make_model.WALK_FRAMES)]
	faces = robot_points(0)[1]
	steps = [{"frame": 1, "set": PAD_NONE}, {"frame": START_FRAME, "set": PAD_START},
		{"frame": START_FRAME + PRESS_FRAMES, "set": PAD_NONE}]
	quads, broken = run_disc(run, cue, steps, folder, "stopped")
	usual = quads
	if quads is None:
		print(f"FAIL {broken}")
		return False
	wrong = compare(quads, walk[make_model.WALK_FRAMES // 4 if control else 0], faces, view)
	print(f"{'FAIL' if wrong else 'ok  '} stopped at the first file: {len(quads)} commands" + "".join("\n     " + w for w in wrong[:6]))
	# The same moment from the list of its side, and then from out of it, a step at a time
	press = START_FRAME + 2 * PRESS_FRAMES
	listing = [*steps, {"frame": press, "set": PAD_A}, {"frame": press + PRESS_FRAMES, "set": PAD_NONE}]
	away = list(listing)
	for i in range(AWAY_STEPS):
		press += 2 * PRESS_FRAMES
		away += [{"frame": press, "set": PAD_LEFT}, {"frame": press + PRESS_FRAMES, "set": PAD_NONE}]
	quads, broken = run_disc(run, cue, listing if not control else listing[:1] + listing[3:], folder, "list")
	if quads is None:
		print(f"FAIL {broken}")
		return False
	share = pictures_apart(folder / "stopped" / "frame.png", folder / "list" / "frame.png")
	amiss = [] if control else compare_list(quads, walk[0], faces, view)
	if not control and quads == usual:
		amiss.append("they are the usual way's commands: A did nothing")
	if share > LIST_DOTS_SHARE:
		amiss.append(f"more than {LIST_DOTS_SHARE * 100:.0f} %")
	print(f"{'FAIL' if amiss else 'ok  '} from its list: {len(quads)} commands, {share * 100:.2f} % of the robot's dots not the same"
		+ "".join("\n     " + w for w in amiss[:6]))
	if control:
		print("ok   the control failed, as it must" if wrong and amiss else "FAIL the control passed")
		return bool(wrong and amiss)
	wrong += amiss
	view["CAMERA_TURN"] -= AWAY_STEPS * view["TURN_STEP"]
	quads, broken = run_disc(run, cue, away, folder, "away", FRAMES + AWAY_STEPS * 2 * PRESS_FRAMES)
	if quads is None:
		print(f"FAIL {broken}")
		return False
	amiss = compare(quads, walk[0], faces, view)
	view["CAMERA_TURN"] += AWAY_STEPS * view["TURN_STEP"]
	print(f"{'FAIL' if amiss else 'ok  '} out of the list's side: {len(quads)} commands, the usual way's" + "".join("\n     " + w for w in amiss[:6]))
	wrong += amiss
	quads, broken = run_disc(run, cue, steps[:1], folder, "walking")
	if quads is None:
		print(f"FAIL {broken}")
		return False
	fields = view["FRAME_FIELDS"]
	tries = {(f, p): compare(quads, between(walk[f], walk[(f + 1) % len(walk)], p / fields), faces, view)
		for f in range(len(walk)) for p in range(fields)}
	(frame, part), least = min(tries.items(), key=lambda item: len(item[1]))
	fits = sum(1 for t in tries.values() if not t)
	print(f"{'FAIL' if least else 'ok  '} walking: {len(quads)} commands, file {frame} and {part} of {fields} to the next"
		f" ({fits} of {len(tries)} moments fit)" + "".join("\n     " + w for w in least[:6]))
	return not wrong and not least


def main():
	parser = argparse.ArgumentParser(description="The walker sample against the points of make_model.py.")
	parser.add_argument("cue", nargs="?", help="walker's .cue file")
	parser.add_argument("--files", action="store_true", help="check the models of the folder and nothing else")
	parser.add_argument("--control", action="store_true", help="ask for another file's robot: the check must fail")
	parser.add_argument("--out", metavar="FOLDER", help="run in this folder and keep it")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()
	good = check_files()
	if args.files:
		return 0 if good else 1
	if args.cue is None or not Path(args.cue).is_file():
		parser.error("walker's .cue file, or --files")
	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(f"walker: {e}")
		return 2
	print(f"emulator: {run}")
	with tempfile.TemporaryDirectory(prefix="janus-walker-") as tmp:
		good = check_disc(run, Path(args.cue).resolve(), Path(args.out).resolve() if args.out else Path(tmp), args.control) and good
	return 0 if good else 1


if __name__ == "__main__":
	sys.exit(main())
