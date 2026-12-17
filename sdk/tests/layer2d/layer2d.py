# Name:         layer2d.py
# Description:  Checks what the layer2d disc leaves in the chips (VDP1 VRAM, VDP2 VRAM, colour RAM and the
#               VDP2 registers) and its frame against what rules.py works out from scene.h alone; the
#               control discs must fail it. No expectation here comes from a frame that was looked at. The
#               screen must hold no assert's message (#120: the overflow control must, naming the layer's), and
#               an assert's screen must leave dbgio's reads only in the cycle patterns (#344).
# Version:      0.2.2
# Created:      21-11-2026
# Modified:     16-12-2026 (0.2.2: frames counted from power on with the console drive's boot, #832),
#               29-11-2026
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
FRAMES = 1080


# What Janus's _assert writes first (libc/exit/assert.c).
ASSERTION = "Assertion"


def compare(out_dir, scene, stderr, fill):
	"""Runs every check rules.py names against the dumps the emulator wrote. Returns (failed, FAIL lines),
	the lines the control run has to name."""
	dump = chipcheck.read_dump("layer2d", out_dir, stderr)
	failed, fail_lines = chipcheck.compare_memory(dump, rules.memory_checks(scene, fill))
	# An assert stops the program with its message on dbgio's page (chipcheck.dbgio_text); the message wraps
	# at the screen's width, so it is read as one line.
	screen = " ".join(line.strip() for line in chipcheck.dbgio_text(dump["vdp2-vram"]) if line.strip())
	if ASSERTION in screen:
		line = "FAIL assertion on the screen: %s" % screen
		print(line)
		fail_lines.append(line)
		# #344: the assert's screen holds dbgio's reads only, whatever the program's planes had set.
		fail_lines += chipcheck.check_dbgio_reads(dump["vdp2-regs"])
		failed = True
	else:
		print("ok   no assertion on the screen")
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
	parser.add_argument("cue", help="the disc image (.cue)")
	chipcheck.add_emulator_args(parser)
	parser.add_argument("--out", help="output directory (default: <disc folder>/<disc stem>.layer2d)")
	parser.add_argument("--scene", help="scene.h (default: beside this script)")
	parser.add_argument("--expect-fail", action="append", default=[], metavar="TEXT",
		help="a control disc: the run must fail and a FAIL line must name TEXT (spaces in it and in the line "
			"don't count: an assert's message wraps on the screen)")
	parser.add_argument("--fill", type=int, default=0, metavar="N",
		help="the FILL control's disc: N filler tables before the end")
	args = parser.parse_args(argv)

	here = pathlib.Path(__file__).resolve().parent
	scene_path = pathlib.Path(args.scene) if args.scene else here / "scene.h"
	disc = pathlib.Path(args.cue)
	out = pathlib.Path(args.out) if args.out else disc.resolve().parent / (disc.stem + ".layer2d")
	out.mkdir(parents=True, exist_ok=True)

	scene = rules.parse_scene(str(scene_path))
	rows, regions = rules.frame(scene, args.fill)
	expected = {"frames": FRAMES, "png": "expected.png"}
	if regions:
		expected["regions"] = regions
	(out / "expected.json").write_text(json.dumps(expected))
	chipcheck.write_png(out / "expected.png", rows)

	code, fail_lines, stderr = chipcheck.run_frame("layer2d", args, str(disc), out)
	checks_failed, lines = compare(out, scene, stderr, args.fill)
	fail_lines += lines
	failed = code == 1 or checks_failed

	if args.expect_fail:
		if not failed:
			print("control: the run passed, it must fail")
			return 1
		squeeze = lambda text: "".join(text.split())
		missing = [t for t in args.expect_fail if not any(squeeze(t) in squeeze(line) for line in fail_lines)]
		if missing:
			print("control: no FAIL line names %s" % ", ".join(missing))
			return 1
		if chipcheck.dbgio_reads_failed(fail_lines):
			return 1
		print("control: failed as it must, naming %s" % "; ".join(args.expect_fail))
		return 0

	print("layer2d: passed" if not failed else "layer2d: failed")
	return 1 if failed else 0


if __name__ == "__main__":
	sys.exit(main(sys.argv[1:]))
