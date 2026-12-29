#!/usr/bin/env python3
"""
Name:         page_plane_late.py
Description:  The test of the third place (#1189), late.c: page_plane.h's screens written each field while the registers
              go with a list, one V blank after the one vdp2_sync_wait() returns at. Every picture is worked out here
              from late.h's numbers, and from the first frame that is one of them on, every frame the emulator composes
              (--frame-hashes) must be the next step's picture: one single step from the first line to the last, 60 a
              second. --control takes the discs with two copies, two line tables or two column tables, each of which
              must show frames that are no step's picture.
Version:      0.1.0
Created:      29-12-2026
Modified:     29-12-2026
Author:       Sebastian Toyos

    py sdk/tests/page_planes/page_plane_late.py <build>/tests/page_planes [--control copies|lines|columns]
"""

import argparse
import pathlib
import sys

# framecheck and chipcheck live in sdk/tests, the parent of this script's folder.
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent.parent))

import chipcheck
import framecheck

# SDK discs reach main() around frame 855; late.c counts its steps by 140 frames after that.
FRAMES = 1150
# The fewest frames the judged run has.
JUDGED_MIN = 150
FNV_OFFSET = 0x811C9DC5
FNV_PRIME = 0x01000193
RESULT_NAMES = ("magic", "steps", "fields")

# late.c's colours, 5-bit red, green, blue: NBG0's and the sprite's by step % SCENE_COLOURS, and the two bars'.
PLANE = ((8, 0, 0), (0, 8, 0), (0, 0, 8), (8, 8, 0), (0, 8, 8), (8, 0, 8))
SPRITE = ((31, 31, 31), (31, 31, 0), (0, 31, 31), (31, 0, 31), (31, 16, 0), (16, 31, 16))
VERTICAL = (24, 24, 24)
HORIZONTAL = (16, 16, 16)


def rgba(colour):
	return bytes((colour[0] << 3, colour[1] << 3, colour[2] << 3, 255))


def picture(scene, step):
	"""The RGBA of a step: NBG0 whole, over it NBG1's two bars (the vertical one's code is at their crossing), over them
	the sprite's rectangle."""
	width, height, cell = scene["WIDTH"], scene["HEIGHT"], scene["CELL"]
	x = (step % scene["BAR_COLUMNS"]) * cell
	y = (step % scene["BAR_ROWS"]) * cell
	ground = rgba(PLANE[step % scene["COLOURS"]])
	sprite = rgba(SPRITE[step % scene["COLOURS"]])
	plain = bytearray(ground * width)
	bar = bytearray(rgba(HORIZONTAL) * width)
	for row in (plain, bar):
		row[x * 4:(x + cell) * 4] = rgba(VERTICAL) * cell
	left, wide = scene["SPRITE_X"], scene["SPRITE_WIDTH"]
	out = bytearray()
	for v in range(height):
		row = bytearray(bar if y <= v < y + cell else plain)
		if scene["SPRITE_Y"] <= v < scene["SPRITE_Y"] + scene["SPRITE_HEIGHT"]:
			row[left * 4:(left + wide) * 4] = sprite * wide
		out += row
	return bytes(out)


def fnv1a(data):
	h = FNV_OFFSET
	for byte in data:
		h = ((h ^ byte) * FNV_PRIME) & 0xFFFFFFFF
	return h


def judge(frames, steps):
	"""frames: (number, hash) in order. steps: hash -> step. From the first frame that is a step's picture on: the
	frames judged, those that are no picture, and those that aren't the step after the one before."""
	start = next((i for i, (_, h) in enumerate(frames) if h in steps), None)
	if start is None:
		return 0, [n for n, _ in frames], []
	strange, jumps, last = [], [], None
	for number, h in frames[start:]:
		step = steps.get(h)
		if step is None:
			strange.append(number)
		elif last is not None and step != (last + 1) % len(steps):
			jumps.append(number)
		last = step
	return len(frames) - start, strange, jumps


def main(argv=None):
	parser = argparse.ArgumentParser(description="The third place with registers that go with a list (#1189).")
	parser.add_argument("build", help="the folder with the discs (build/<sdk>/tests/page_planes)")
	parser.add_argument("--control", choices=["copies", "lines", "columns"], default=None, help="run that control disc")
	parser.add_argument("--out", default=None, help="output folder (default: <build>/page_plane_late_out)")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args(argv)

	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(str(e), file=sys.stderr)
		return 2

	scene = chipcheck.read_scene(str(pathlib.Path(__file__).resolve().parent / "late.h"))
	steps = {}
	for step in range(scene["STEPS"]):
		steps[fnv1a(picture(scene, step))] = step
	if len(steps) != scene["STEPS"]:
		print("FAIL two steps have the same picture")
		return 1

	name = "page_plane_late" if args.control is None else "page_plane_late_control_" + args.control
	build = pathlib.Path(args.build)
	out = (pathlib.Path(args.out) if args.out else build / "page_plane_late_out") / name
	out.mkdir(parents=True, exist_ok=True)
	png, hashes = out / "frame.png", out / "hashes.txt"
	hashes.unlink(missing_ok=True)
	code, fail_lines, stderr = framecheck.run_emulator(run, str(build / (name + ".cue")), FRAMES, str(png), None,
		str(out / "dump"), ["--frame-hashes", hashes])
	if code != 0:
		print(stderr, fail_lines, file=sys.stderr)
		return 2

	vram = (out / "dump" / "vdp1-vram.bin").read_bytes()
	at = scene["RESULT_VRAM"]
	results = {n: int.from_bytes(vram[at + 2 * i:at + 2 * i + 2], "big") for i, n in enumerate(RESULT_NAMES)}
	if results["magic"] != scene["RESULT_MAGIC"]:
		print("FAIL the disc didn't count its steps: it stopped")
		return 1

	frames = [(int(f[0]), int(f[1], 16)) for f in (line.split() for line in hashes.read_text().splitlines()) if f]
	judged, strange, jumps = judge(frames, steps)
	print("%d frames judged, %d no step's picture %s, %d not the next step %s; %d steps in %d fields" % (
		judged, len(strange), strange[:8], len(jumps), jumps[:8], results["steps"], results["fields"]))

	if args.control is not None:
		if strange:
			print("page_plane_late: control %s failed as it must" % args.control)
			return 0
		print("page_plane_late: CONTROL %s: every frame was one step's picture" % args.control)
		return 1

	fails = []
	if judged < JUDGED_MIN:
		fails.append("only %d frames from the first step's picture on" % judged)
	if strange:
		fails.append("frames that are no step's picture")
	if jumps:
		fails.append("steps skipped or repeated")
	if results["fields"] != results["steps"]:
		fails.append("%d steps took %d fields" % (results["steps"], results["fields"]))
	for what in fails:
		print("FAIL " + what)
	print("page_plane_late: %s" % ("failed" if fails else "passed"))
	return 1 if fails else 0


if __name__ == "__main__":
	sys.exit(main())
