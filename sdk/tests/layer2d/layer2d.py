# Name:         layer2d.py
# Description:  Checks what the layer2d disc leaves in the chips (VDP1 VRAM, VDP2 VRAM, colour RAM and the
#               VDP2 registers) and its frame against what rules.py works out from scene.h alone; the
#               control discs must fail it. No expectation here comes from a frame that was looked at.
# Version:      0.1.1
# Created:      21-11-2026
# Modified:     21-11-2026
# Author:       Sebastian Toyos

import argparse
import json
import os
import pathlib
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
import chipcheck
import rules

# The samples' count; the BIOS boot takes most of it.
FRAMES = 900


def compare(out_dir, scene, stderr):
	"""Runs every check rules.py names against the dumps frame.mjs wrote. Returns (failed, FAIL lines),
	the lines the control run has to name."""
	dump = chipcheck.read_dump("layer2d", out_dir, stderr)
	failed, fail_lines = chipcheck.compare_memory(dump, rules.memory_checks(scene))
	for name, err in rules.cycle_pattern_checks(scene, dump["vdp2-regs"]):
		if err is None:
			print("ok   %s" % name)
			continue
		line = "FAIL %s: %s" % (name, err)
		print(line)
		fail_lines.append(line)
		failed = True
	return failed, fail_lines


def main(argv):
	parser = argparse.ArgumentParser(description="Check the layer2d disc's chips and frame against rules.py.")
	parser.add_argument("htmlsaturn", help="htmlsaturn checkout directory")
	parser.add_argument("cue", help="the disc image (.cue)")
	parser.add_argument("--bios", help="us, eur, jp or a BIOS path")
	parser.add_argument("--out", help="output directory (default: <disc folder>/<disc stem>.layer2d)")
	parser.add_argument("--scene", help="scene.h (default: beside this script)")
	parser.add_argument("--expect-fail", action="append", default=[], metavar="TEXT",
		help="a control disc: the run must fail and a FAIL line must name TEXT")
	args = parser.parse_args(argv)

	here = pathlib.Path(__file__).resolve().parent
	scene_path = pathlib.Path(args.scene) if args.scene else here / "scene.h"
	disc = pathlib.Path(args.cue)
	out = pathlib.Path(args.out) if args.out else disc.resolve().parent / (disc.stem + ".layer2d")
	out.mkdir(parents=True, exist_ok=True)

	scene = rules.parse_scene(str(scene_path))
	(out / "expected.json").write_text(json.dumps({"frames": FRAMES, "png": "expected.png"}))
	chipcheck.write_png(out / "expected.png", rules.frame(scene))

	code, fail_lines, stderr = chipcheck.run_frame_mjs("layer2d", args.htmlsaturn, str(disc), out, args.bios,
		here.parent / "frame.mjs")
	checks_failed, lines = compare(out, scene, stderr)
	fail_lines += lines
	failed = code == 1 or checks_failed

	if args.expect_fail:
		if not failed:
			print("control: the run passed, it must fail")
			return 1
		missing = [t for t in args.expect_fail if not any(t in line for line in fail_lines)]
		if missing:
			print("control: no FAIL line names %s" % ", ".join(missing))
			return 1
		print("control: failed as it must, naming %s" % "; ".join(args.expect_fail))
		return 0

	print("layer2d: passed" if not failed else "layer2d: failed")
	return 1 if failed else 0


if __name__ == "__main__":
	sys.exit(main(sys.argv[1:]))
