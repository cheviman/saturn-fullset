#!/usr/bin/env python3
"""
Name:         gst_wait.py
Description:  Checks gst_put_wait (#113) in htmlsaturn's headless: the back screen colour says whether
              gst_put_wait returned (gst_wait.c sets it to RETURNED only after the call returns), and, in the
              "after" case, VDP1 VRAM holds the Gouraud tables gst_put moved from low work RAM.
Version:      0.1.0
Created:      21-11-2026
Modified:     21-11-2026
Author:       Sebastian Toyos

    py sdk/tests/mic3d/gst_wait.py <htmlsaturn folder> <build>/tests/mic3d/mic3d_gst_wait0.cue --case 0
        [--bios us|eur|jp|<path>] [--out DIR]
    py sdk/tests/mic3d/gst_wait.py <htmlsaturn folder> <build>/tests/mic3d/mic3d_gst_wait1.cue --case 1
        [--bios us|eur|jp|<path>] [--out DIR]

Why it reads the back screen colour: frame.mjs --dump gives the chips' memories, not work RAM or the SH-2's
registers, so gst_wait.c says with the colour how far it got. WAITING is set before the call and RETURNED only
after it returns; a black frame means the program never reached the call. In the "after" case VDP1 VRAM holds
the tables too, which says gst_put's transfer ran before gst_put_wait was called.

The case is passed on the command line and compared with gst_wait.h's SCENE_CASE_BEFORE and SCENE_CASE_AFTER,
the values the discs are built with (tests/mic3d/CMakeLists.txt, GST_WAIT_CASE).
"""

import argparse
import json
import os
import pathlib
import struct
import sys

# chipcheck.py is in sdk/tests/, the parent of this file's folder (sdk/tests/mic3d/).
sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
import chipcheck

# The disc's frames: the BIOS boot takes most of them (as pcm_sample.py's 900).
FRAMES = 900
# gst_wait.c sets VDP2_TVMD_HORZ_NORMAL_A and VDP2_TVMD_VERT_224.
SCREEN_W, SCREEN_H = 320, 224

# The scene values and the Gouraud tables, shared with gst_wait.c: beside this file.
SCENE_H = pathlib.Path(__file__).resolve().parent / "gst_wait.h"
# frame.mjs is shared by the tests and lives in sdk/tests/, the parent of this file's folder, as in
# pcm_sample.py.
FRAME_MJS = pathlib.Path(__file__).resolve().parent.parent / "frame.mjs"


def main(argv):
	scene = chipcheck.read_scene(SCENE_H)

	parser = argparse.ArgumentParser(description="Check gst_put_wait's test (#113).")
	parser.add_argument("htmlsaturn", help="htmlsaturn checkout directory")
	parser.add_argument("cue", help="the disc image (.cue)")
	parser.add_argument("--case", type=int, required=True,
		choices=[scene["CASE_BEFORE"], scene["CASE_AFTER"]],
		help="which case the disc runs: %d before any gst_put, %d after a gst_put from low work RAM"
			% (scene["CASE_BEFORE"], scene["CASE_AFTER"]))
	parser.add_argument("--bios", help="us, eur, jp or a BIOS path")
	parser.add_argument("--out", help="output directory (default: <disc folder>/<disc stem>.gst_wait)")
	args = parser.parse_args(argv)

	disc = pathlib.Path(args.cue)
	out = pathlib.Path(args.out) if args.out else disc.resolve().parent / (disc.stem + ".gst_wait")
	out.mkdir(parents=True, exist_ok=True)

	# What the case expects, as gst_wait.h writes it: BEFORE must return (RETURNED), AFTER must wait
	# (WAITING). The colour is the whole check frame.mjs runs on the frame.
	if args.case == scene["CASE_AFTER"]:
		rgb555 = [scene["WAITING_R"], scene["WAITING_G"], scene["WAITING_B"]]
		print("case %d (after a gst_put from low work RAM): gst_put_wait must wait on CPU DMAC channel 0, "
			"back screen WAITING" % scene["CASE_AFTER"])
	else:
		rgb555 = [scene["RETURNED_R"], scene["RETURNED_G"], scene["RETURNED_B"]]
		print("case %d (before any gst_put): gst_put_wait must return, back screen RETURNED"
			% scene["CASE_BEFORE"])
	region = {"name": "back", "x": 0, "y": 0, "w": SCREEN_W, "h": SCREEN_H, "rgb555": rgb555}
	(out / "expected.json").write_text(json.dumps({"frames": FRAMES, "regions": [region]}))

	code, frame_fail_lines, stderr = chipcheck.run_frame_mjs("gst_wait", args.htmlsaturn, str(disc), out,
		args.bios, FRAME_MJS)

	fail_lines = list(frame_fail_lines)
	# A frame that is not the expected colour is the answer to the question the case asks, so say what it
	# means, not just which words differ.
	if frame_fail_lines:
		line = ("FAIL gst_put_wait did not return before any gst_put"
			if args.case == scene["CASE_BEFORE"]
			else "FAIL gst_put_wait returned after a gst_put although channel 0 was busy")
		print(line)
		fail_lines.append(line)

	dump = chipcheck.read_dump("gst_wait", out, stderr)

	# The tables gst_put moved: only the AFTER case puts any, so only it can check them.
	if args.case == scene["CASE_AFTER"]:
		words = scene["gouraud"][:scene["GST_COUNT"] * 4]
		expected = struct.pack(">%dH" % len(words), *words)
		check = {
			"name": "gouraud tables in VDP1 VRAM",
			"space": "vdp1-vram",
			"offset": scene["GST_VRAM"],
			"expected": expected,
			"mask": b"\xff" * len(expected)
		}
		_, cmp_lines = chipcheck.compare_memory(dump, [check])
		fail_lines += cmp_lines

	failed = code == 1 or bool(fail_lines)
	print("gst_wait: passed" if not failed else "gst_wait: failed")
	return 1 if failed else 0


if __name__ == "__main__":
	sys.exit(main(sys.argv[1:]))
