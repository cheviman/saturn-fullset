#!/usr/bin/env python3
"""
Name:         portal.py
Description:  Runs the test disc of what a portal does with the faces that cross its sides (#1016,
              sdk/tests/mic3d/portal.c; the scene and the record in portal.h) and prints what each way costs the master
              and the VDP1: whole, in the VDP1's user clipping, and cut. Checks that the clipped faces show the same
              dots inside the opening as the whole ones and none outside, with the master alone and with the work split,
              and that the user clipping is still the cheaper of the two.
Version:      0.2.0
Created:      24-12-2026
Modified:     24-12-2026 (0.2.0: a portal all of whose faces are left out, and a command in one, #1021)
Author:       Sebastian Toyos

A cut's cost isn't measured whole, since libmic3d has none: the VDP1's is that of the squares already cut by the
program, and the master's what libmic3d takes to cut as many at the near plane, one of the four planes an opening has.
Both are the least a cut would take.

    py sdk/tests/mic3d/portal.py <mic3d_portal.cue> [--frames N] [--out FOLDER] [emulator options]
"""

import argparse
import re
import struct
import sys
import tempfile
from pathlib import Path

# framecheck and frt_perf are in sdk/tests, one folder up from this script.
sys.path.insert(0, str(Path(__file__).resolve().parent.parent))

import framecheck
from frt_perf import CLOCK_HZ

# The program starts near frame 855 with the US BIOS (#832), and draws 70 frames, reading 14 of them.
FRAMES = 2000
WAYS = ("whole", "clipped", "cut by the program", "floor ahead", "floor across the near plane", "all left out",
	"a command of the program's")
CPUS = ("alone", "split")


def read_header(path):
	"""portal.h's whole numbers."""
	defines = {}
	for name, value in re.findall(r"^#define\s+(PORTAL_\w+)\s+(0x[0-9A-Fa-f]+|\d+)(?:UL)?(?=\s|$)",
			path.read_text(encoding="utf-8"), re.M):
		defines[name] = int(value, 0)
	return defines


def main():
	parser = argparse.ArgumentParser(description="A portal's faces: whole, in the VDP1's user clipping and cut.")
	parser.add_argument("cue", help="the mic3d_portal.cue")
	parser.add_argument("--frames", type=int, default=FRAMES)
	parser.add_argument("--out", metavar="FOLDER", help="run in this folder and keep it")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()
	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(f"portal: {e}")
		return 2
	print(f"emulator: {run}")
	h = read_header(Path(__file__).resolve().parent / "portal.h")

	with tempfile.TemporaryDirectory(prefix="janus-portal-") as tmp:
		folder = Path(args.out).resolve() if args.out else Path(tmp)
		dump = folder / "dump"
		dump.mkdir(parents=True, exist_ok=True)
		code, lines, stderr = framecheck.run_emulator(run, Path(args.cue).resolve(), args.frames, folder / "portal.png",
			None, dump)
		if code not in (0, 1):
			print(f"FAIL: {run.kind}: exit {code}\n" + "\n".join(lines) + stderr[-2000:])
			return 1
		vram = (dump / "vdp2-vram.bin").read_bytes()

	ways, words = h["PORTAL_WAYS"], h["PORTAL_ROW_WORDS"]
	w = struct.unpack_from(f">{h['PORTAL_W_ROWS'] + ways * h['PORTAL_CPUS'] * words}I", vram, h["PORTAL_RECORD_OFFSET"])
	if w[h["PORTAL_W_DONE"]] != h["PORTAL_DONE"]:
		print(f"FAIL: not done in {args.frames} frames")
		return 1
	us = (8 << (2 * w[h["PORTAL_W_CLOCK_DIV"]])) * 1e6 / CLOCK_HZ[w[h["PORTAL_W_CLOCK"]]]

	fails = []
	pictures = []
	for c, cpus in enumerate(CPUS):
		rows = [w[h["PORTAL_W_ROWS"] + (c * ways + way) * words:][:words] for way in range(ways)]
		master = [r[h["PORTAL_ROW_MASTER"]] * us for r in rows]
		vdp1 = [(r[h["PORTAL_ROW_VDP1"]] & ((1 << h["PORTAL_MARK_SHIFT"]) - 1)) * us for r in rows]
		commands = [r[h["PORTAL_ROW_COMMANDS"]] for r in rows]
		inside = [r[h["PORTAL_ROW_INSIDE"]] for r in rows]
		outside = [r[h["PORTAL_ROW_OUTSIDE"]] for r in rows]
		for way, name in enumerate(WAYS):
			print(f"{cpus:5s} {name:28s} {commands[way]:3d} commands, master {master[way]:7.0f} us, "
				f"VDP1 {vdp1[way]:7.0f} us, {outside[way]} dots outside, inside {inside[way]:08X}")
		whole, clip, cut, ahead, near, out, command = range(ways)
		pictures.append((inside[clip], commands[:]))

		if inside[clip] != inside[whole]:
			fails.append(f"{cpus}: the clipped faces show other dots in the opening")
		if outside[clip] != 0 or outside[whole] == 0:
			fails.append(f"{cpus}: dots outside the opening: {outside[clip]} clipped, {outside[whole]} whole")
		# One command sets the clipping coordinates
		if commands[clip] != h["PORTAL_SEEN"] + 1 or commands[cut] != h["PORTAL_SEEN"]:
			fails.append(f"{cpus}: {commands[clip]} commands clipped and {commands[cut]} cut, of "
				f"{h['PORTAL_SEEN']} squares seen")
		# The one that sets the clipping coordinates is left alone, as a list has one command at least
		if commands[out] != 1 or commands[command] != 2:
			fails.append(f"{cpus}: {commands[out]} commands with every face left out and {commands[command]} with "
				"one more")
		if outside[out] != 0 or outside[command] != 0 or len({inside[out], inside[command], inside[clip]}) != 3:
			fails.append(f"{cpus}: a command in a portal isn't drawn inside it alone")
		clipping = vdp1[clip] - vdp1[cut]
		cutting = master[near] - master[ahead]
		print(f"      over the cut squares, the clipped ones take the VDP1 {clipping:.0f} us more; to cut "
			f"{h['PORTAL_CROSSING']} at one plane takes the master {cutting:.0f} us")
		if clipping >= cutting:
			fails.append(f"{cpus}: the user clipping isn't the cheaper one")
	if pictures[0] != pictures[1]:
		fails.append("the split draws another picture or list")
	for fail in fails:
		print(f"FAIL: {fail}")
	print("portal: " + ("failed" if fails else "passed"))
	return 1 if fails else 0


if __name__ == "__main__":
	sys.exit(main())
