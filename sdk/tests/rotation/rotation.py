# Name:         rotation.py
# Description:  The rotation planes test (#124): runs each rotation disc and checks the VDP2 registers, VRAM (tiles,
#               pattern names, the rotation parameter tables within one step of each field's last bit, the
#               coefficient tables), colour RAM and the frame (by regions) it leaves against what rotation_rules.py
#               works out from scenes.h alone. The control: the transposed matrix's disc must fail on parameter A's
#               B and D and on the frame; #131's, scene 10 without RAXSTRE and scene 11 without RAKLCE, on their
#               register and the frame. #309: the frame is also checked at 8 bits a channel (colour RAM mode 2's
#               colours have 8, Figure 3.9).
# Version:      0.1.2
# Created:      24-11-2026
# Modified:     16-12-2026 (0.1.2: frames counted from power on with the console drive's boot, #832),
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
import rotation_rules

# SDK discs leave the BIOS near frame 855 (#88's measure); the scene is set at once and held.
FRAMES = 1380
# The display (main.c's user_init): 320 x 224.
HEIGHT = 224
# What Janus's _assert writes first (libc/exit/assert.c).
ASSERTION = "Assertion"


def run_scene(args, scene, n, cue, out):
	out.mkdir(parents=True, exist_ok=True)
	rows8 = rotation_rules.frame(scene, n)
	rows = chipcheck.rows_five(rows8)
	undecided = sum(1 for row in rows for p in row if p is None)
	print("scene %d: %d of %d dots undecided (tile and block edges)" % (n, undecided, len(rows) * len(rows[0])))
	(out / "expected.json").write_text(json.dumps({"frames": FRAMES, "png": "expected.png"}))
	chipcheck.write_png(out / "expected.png", rows)
	code, fail_lines, stderr = chipcheck.run_frame("rotation", args, str(cue), out)
	dump = chipcheck.read_dump("rotation", out, stderr)
	failed, lines = chipcheck.compare_memory(dump, rotation_rules.memory_checks(scene, n))
	for line in rotation_rules.table_checks(scene, n, dump["vdp2-vram"], HEIGHT):
		print(line)
		lines.append(line)
		failed = True
	screen = " ".join(line.strip() for line in chipcheck.dbgio_text(dump["vdp2-vram"]) if line.strip())
	if ASSERTION in screen:
		line = "FAIL assertion on the screen: %s" % screen
		print(line)
		lines.append(line)
		failed = True
	wide_failed, wide_lines = chipcheck.check_frame_8bits(out, rows8)
	return (code == 1 or failed or wide_failed), fail_lines + lines + wide_lines


def main(argv):
	parser = argparse.ArgumentParser(description="The rotation planes test (#124).")
	parser.add_argument("build", help="the folder with the discs (build/<sdk>/tests/rotation)")
	parser.add_argument("--scene", type=int, action="append", default=None, metavar="N",
		help="only these scenes (default: all)")
	parser.add_argument("--control", choices=["transposed", "reread_off", "lines_off"], default=None,
		help="run that control disc only")
	parser.add_argument("--expect-fail", action="append", default=[], metavar="TEXT",
		help="the run must fail and a FAIL line must name each TEXT (spaces don't count)")
	parser.add_argument("--out", default=None, help="output folder (default: <build>/rotation_out)")
	parser.add_argument("--scenes-h", default=None, help="scenes.h (default: beside this script)")
	chipcheck.add_emulator_args(parser)
	args = parser.parse_args(argv)

	here = pathlib.Path(__file__).resolve().parent
	scene = rotation_rules.parse_scenes(str(pathlib.Path(args.scenes_h) if args.scenes_h else here / "scenes.h"))
	build = pathlib.Path(args.build)
	out_dir = pathlib.Path(args.out) if args.out else build / "rotation_out"

	if args.control is not None:
		n = scene[{"transposed": "CONTROL_SCENE", "reread_off": "CONTROL_REREAD_SCENE",
			"lines_off": "CONTROL_LINES_SCENE"}[args.control]]
		failed, lines = run_scene(args, scene, n, build / ("rotation_control_%s.cue" % args.control),
			out_dir / ("control_" + args.control))
	else:
		failed, lines = False, []
		for n in (args.scene if args.scene is not None else range(scene["COUNT"])):
			f, l = run_scene(args, scene, n, build / ("rotation_%d.cue" % n), out_dir / ("scene_%d" % n))
			print(("FAIL scene %d" % n) if f else ("ok   scene %d" % n))
			failed = failed or f
			lines += ["scene %d: %s" % (n, x) for x in l]

	if args.expect_fail:
		squeeze = lambda text: "".join(text.split())
		if not failed:
			print("control: the run passed, it must fail")
			return 1
		missing = [t for t in args.expect_fail if not any(squeeze(t) in squeeze(x) for x in lines)]
		if missing:
			print("control: no FAIL line names %s" % ", ".join(missing))
			return 1
		print("control: failed as it must, naming %s" % "; ".join(args.expect_fail))
		return 0
	print("rotation: passed" if not failed else "rotation: failed")
	return 1 if failed else 0


if __name__ == "__main__":
	sys.exit(main(sys.argv[1:]))
