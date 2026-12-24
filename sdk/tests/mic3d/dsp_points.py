#!/usr/bin/env python3
"""
Name:         dsp_points.py
Description:  Runs the disc that times libmic3d's points on the SCU DSP (mic3d_dsp_points, #701) on the native and checks
              that both ways leave the same points; or prints a console's record.
Version:      0.1.0
Created:      24-12-2026
Modified:     24-12-2026
Author:       Sebastian Toyos

    py sdk/tests/mic3d/dsp_points.py build/sdk/tests/mic3d/mic3d_dsp_points.cue
    py sdk/tests/mic3d/dsp_points.py build/sdk/tests/mic3d/mic3d_dsp_points_control.cue --control
    py sdk/tests/mic3d/dsp_points.py --record vdp2-vram.bin      # a dump of a console's VDP2 VRAM, from its start

The times are for the console. The native runs a DSP program whole in the write that starts it (#602), so there the DSP's
own time is nothing and its column is the least the SH-2 pays: what is left of the points, with the waits taken out. On
the console the SH-2 waits for each block it gets to before the DSP does.

The control's program has one command wrong: no mesh it does may be the SH-2's.
"""

import argparse
import struct
import sys
import tempfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent.parent))

import audio_codecs                                                                     # noqa: E402
import framecheck                                                                       # noqa: E402

HEADER = Path(__file__).resolve().parent / "dsp_points.h"
FRAMES = 1800
CYCLES_PER_TICK = 8


def main():
	parser = argparse.ArgumentParser(description="libmic3d's points on the SCU DSP against the SH-2's (#701).")
	parser.add_argument("cue", nargs="?", help="mic3d_dsp_points.cue")
	parser.add_argument("--control", action="store_true", help="the disc is the control: every comparison must fail")
	parser.add_argument("--record", metavar="FILE", help="print a console's record: a dump of VDP2 VRAM from its start")
	parser.add_argument("--png", metavar="FILE", help="keep the page")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()
	h = audio_codecs.read_header(HEADER, "DP")

	if args.record:
		vram = Path(args.record).read_bytes()
	elif args.cue:
		run = framecheck.resolve_run(args)
		with tempfile.TemporaryDirectory(prefix="janus-dsp-") as folder:
			folder = Path(folder)
			code, lines, errors = framecheck.run_emulator(run, args.cue, FRAMES, args.png or folder / "frame.png",
				dump_dir=folder / "dump")
			if code:
				print("\n".join(lines[-5:]) + errors)
				return 1
			vram = (folder / "dump" / "vdp2-vram.bin").read_bytes()
	else:
		parser.error("the disc's .cue, or --record")

	word = lambda at: struct.unpack_from(">I", vram, h["RECORD_OFFSET"] + at * 4)[0]
	if word(h["W_MAGIC"]) != h["MAGIC"] or word(h["W_DONE"]) != h["DONE"] or word(h["W_VERSION"]) != h["VERSION"]:
		print("FAIL: no finished record of this version of the disc")
		return 1

	runs = 2 * h["REPS"]
	print("SH-2 cycles a mesh      one CPU           both CPUs        the DSP's own, a point   the DSP faster")
	print("points           sh2      dsp       sh2      dsp")
	for s in range(h["SIZES"]):
		at = h["W_SIZES"] + s * h["SIZE_WORDS"]
		cycles = lambda field: word(at + h[field[0]] + field[1]) * CYCLES_PER_TICK / runs
		points = word(at + h["S_POINTS"])
		print(f"{points:6} {cycles(('S_ALONE', 0)):13.0f}{cycles(('S_ALONE', 1)):9.0f}{cycles(('S_SPLIT', 0)):10.0f}"
			f"{cycles(('S_SPLIT', 1)):9.0f}{cycles(('S_OWN', 0)) / points:20.1f}"
			f"{word(at + h['S_WINS']):16} of {h['REPS']}")

	equal, meshes = word(h["W_EQUAL"]), word(h["W_MESHES"])
	compared = h["SIZES"] * 2 * 2
	print(f"the same points: {equal} of {compared} comparisons; meshes the DSP did: {meshes}")
	if args.control:
		print(f"CONTROL {'OK' if meshes and equal == 0 else 'FAILED'}")
		return 0 if meshes and equal == 0 else 1
	print("PASS" if meshes and equal == compared else "FAIL")
	return 0 if meshes and equal == compared else 1


if __name__ == "__main__":
	sys.exit(main())
