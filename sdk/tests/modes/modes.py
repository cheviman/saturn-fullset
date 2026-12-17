# Name:         modes.py
# Description:  The display modes test (#128): runs each modes disc, a PAL scene on a PAL console (--bios eur) and
#               the others on an NTSC one, and checks its frame against what modes_rules.py works out from scenes.h
#               alone, dot for dot. The controls must stop with an assert: the layer's for the RGB sprite in an 8-bit
#               frame buffer and the list on the exclusive monitor, Janus's for 256 lines on an NTSC console; its
#               screen must leave dbgio's reads only in the cycle patterns (#344). The scenes run in threads, each
#               in its own folder, and print in their order (#612).
# Version:      0.2.1
# Created:      26-11-2026
# Modified:     16-12-2026 (0.2.1: frames counted from power on with the console drive's boot, #832),
#               09-12-2026 (0.2.0: the scenes in threads, --jobs, #612)
# Author:       Sebastian Toyos

import argparse
import copy
import json
import os
import pathlib
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
import chipcheck
import modes_rules as rules
import pieces

# SDK discs leave the BIOS near frame 855; the scene is set at once and held.
FRAMES = 1380
ASSERTION = "Assertion"
CONTROLS = {"rgb": ("CONTROL_RGB", "RGB colour mode in an 8-bit frame buffer"),
	"exclusive": ("CONTROL_EXCLUSIVE", "no VDP1 TV mode for the exclusive monitor"),
	"pal256": ("CONTROL_PAL256", "vdp2_tvmd_tv_standard_get() == VDP2_TVMD_TV_STANDARD_PAL")}


def run_scene(args, scene, n, cue, out, ntsc=False):
	out.mkdir(parents=True, exist_ok=True)
	rows = rules.frame(scene, n)
	(out / "expected.json").write_text(json.dumps({"frames": FRAMES, "png": "expected.png"}))
	chipcheck.write_png(out / "expected.png", rows)
	run_args = copy.copy(args)
	if scene["S%d_PAL" % n] and not ntsc and not args.bios:
		run_args.bios = "eur"
	code, fail_lines, stderr = chipcheck.run_frame("modes", run_args, str(cue), out)
	dump = chipcheck.read_dump("modes", out, stderr)
	lines = []
	screen = " ".join(l.strip() for l in chipcheck.dbgio_text(dump["vdp2-vram"]) if l.strip())
	if ASSERTION in screen:
		line = "FAIL assertion on the screen: %s" % screen
		print(line)
		lines.append(line)
		# #344: the assert's screen holds dbgio's reads only, whatever the program's planes had set.
		lines += chipcheck.check_dbgio_reads(dump["vdp2-regs"])
	return (code == 1 or bool(lines)), fail_lines + lines


def describe(scene, n):
	w, h = rules.size(scene, n)
	lsmd = {0: "", 2: " single-density interlace", 3: " double-density interlace"}[scene["S%d_LSMD" % n]]
	return "%s %dx%d%s" % ("PAL" if scene["S%d_PAL" % n] else "NTSC", w, h, lsmd)


def main(argv):
	parser = argparse.ArgumentParser(description="The display modes test (#128).")
	parser.add_argument("build", help="the folder with the discs (build/<sdk>/tests/modes)")
	parser.add_argument("--scene", type=int, action="append", default=None, metavar="N")
	parser.add_argument("--control", choices=sorted(CONTROLS), default=None)
	parser.add_argument("--out", default=None)
	chipcheck.add_emulator_args(parser)
	pieces.add_jobs_arg(parser)
	args = parser.parse_args(argv)

	here = pathlib.Path(__file__).resolve().parent
	scene = rules.parse_scenes(str(here / "scenes.h"))
	build = pathlib.Path(args.build)
	out_dir = pathlib.Path(args.out) if args.out else build / "modes_out"

	if args.control:
		key, text = CONTROLS[args.control]
		n = scene[key]
		failed, lines = run_scene(args, scene, n, build / ("modes_control_%s.cue" % args.control),
			out_dir / ("control_" + args.control), ntsc=(args.control == "pal256"))
		squeeze = lambda t: "".join(t.split())
		if any(squeeze(text) in squeeze(l) for l in lines):
			if chipcheck.dbgio_reads_failed(lines):
				return 1
			print("control %s: failed as it must, naming %s" % (args.control, text))
			return 0
		print("control %s: no assert naming %s" % (args.control, text))
		return 1

	# A scene is a piece (#612): its disc, its own folder, its lines printed together in the scenes' order.
	def one(n):
		f, l = run_scene(args, scene, n, build / ("modes_%d.cue" % n), out_dir / ("scene_%d" % n))
		print(("FAIL scene %d (%s)" % (n, describe(scene, n))) if f else ("ok   scene %d (%s)" % (n, describe(scene, n))))
		for line in l:
			if line.startswith("FAIL"):
				print("     " + line[:160])
		return f

	scenes = args.scene if args.scene is not None else range(scene["COUNT"])
	failed = any(pieces.run("modes scenes", scenes, one, args.jobs))
	print("modes: passed" if not failed else "modes: failed")
	return 1 if failed else 0


if __name__ == "__main__":
	sys.exit(main(sys.argv[1:]))
