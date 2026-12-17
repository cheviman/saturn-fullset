# Name:         sprite_types.py
# Description:  The sprites-over-planes test (#126): runs each sprite_types disc and checks the registers
#               sprite_format.h writes, each sprite's command table colour word, the sprites' palette and the frame
#               against what sprite_types_rules.py works out from scenes.h alone. The controls: one sprite a level
#               higher must fail on its own dots and colour word only; a request no type holds must stop with the
#               layer's assert. The MSB shadow's controls (#307, scenes 20 and 21) are scenes of their own, each
#               checked against its own frame, and that frame must differ from its base scene's (18), or the control
#               would prove nothing. #344: an assert's screen must leave dbgio's reads only in the cycle patterns.
# Version:      0.1.3
# Created:      26-11-2026
# Modified:     16-12-2026 (0.1.3: frames counted from power on with the console drive's boot, #832),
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
import framecheck
import sprite_types_rules as rules

# SDK discs leave the BIOS near frame 855; the scene is set at once and held.
FRAMES = 1380
ASSERTION = "Assertion"


def run_scene(args, scene, n, cue, out):
	out.mkdir(parents=True, exist_ok=True)
	rows = rules.frame(scene, n)
	(out / "expected.json").write_text(json.dumps({"frames": FRAMES, "png": "expected.png"}))
	chipcheck.write_png(out / "expected.png", rows)
	code, fail_lines, stderr = chipcheck.run_frame("sprite_types", args, str(cue), out)
	dump = chipcheck.read_dump("sprite_types", out, stderr)
	failed, lines = chipcheck.compare_memory(dump, rules.memory_checks(scene, n))
	screen = " ".join(l.strip() for l in chipcheck.dbgio_text(dump["vdp2-vram"]) if l.strip())
	if ASSERTION in screen:
		line = "FAIL assertion on the screen: %s" % screen
		print(line)
		lines.append(line)
		# #344: the assert's screen holds dbgio's reads only, whatever the program's planes had set.
		lines += chipcheck.check_dbgio_reads(dump["vdp2-regs"])
		failed = True
	return (code == 1 or failed), fail_lines + lines, rows


def control_level(scene, out, fail_lines):
	"""The level control's verdict: every dot that differs is inside the raised sprite, at least one does, and the
	only memory that differs is its colour word."""
	n, i = scene["CONTROL_SCENE"], scene["CONTROL_SPRITE"]
	sp = rules.sprites(scene, n)[i]
	w, h, rgba = framecheck.read_rgba(str(out / "frame.png"))
	_, _, exp = framecheck.read_rgba(str(out / "expected.png"))
	differ, outside = 0, None
	for y in range(h):
		for x in range(w):
			k = (y * w + x) * 4
			if (rgba[k] >> 3, rgba[k + 1] >> 3, rgba[k + 2] >> 3) == (exp[k] >> 3, exp[k + 1] >> 3, exp[k + 2] >> 3):
				continue
			differ += 1
			inside = sp["x"] <= x < sp["x"] + scene["CHAR_W"] and sp["y"] <= y < sp["y"] + scene["CHAR_H"]
			if not inside and outside is None:
				outside = (x, y)
	memory = [l for l in fail_lines if l.startswith("FAIL VDP") or l.startswith("FAIL colour RAM")]
	others = [l for l in memory if "(sprite %d) CMDCOLR" % i not in l]
	if differ == 0 or outside is not None:
		print("control level: %d dots differ, first outside the sprite at %s" % (differ, outside))
		return 1
	if others or not memory:
		print("control level: the memory that differs is not the sprite's colour word only: %s" % (others or "none"))
		return 1
	print("control level: %d dots differ, all inside sprite %d; only its colour word differs" % (differ, i))
	return 0


def main(argv):
	parser = argparse.ArgumentParser(description="The sprites-over-planes test (#126).")
	parser.add_argument("build", help="the folder with the discs (build/<sdk>/tests/sprite_types)")
	parser.add_argument("--scene", type=int, action="append", default=None, metavar="N")
	parser.add_argument("--control", choices=["level", "none_fits"], default=None)
	parser.add_argument("--expect-fail", action="append", default=[], metavar="TEXT")
	parser.add_argument("--out", default=None)
	chipcheck.add_emulator_args(parser)
	args = parser.parse_args(argv)

	here = pathlib.Path(__file__).resolve().parent
	scene = rules.parse_scenes(str(here / "scenes.h"))
	build = pathlib.Path(args.build)
	out_dir = pathlib.Path(args.out) if args.out else build / "sprite_types_out"

	if args.control == "level":
		n = scene["CONTROL_SCENE"]
		failed, lines, _ = run_scene(args, scene, n, build / "sprite_types_control_level.cue", out_dir / "control_level")
		if not failed:
			print("control level: the run passed, it must fail")
			return 1
		return control_level(scene, out_dir / "control_level", lines)
	if args.control == "none_fits":
		failed, lines, _ = run_scene(args, scene, scene["CONTROL_SCENE"], build / "sprite_types_control_none_fits.cue",
			out_dir / "control_none_fits")
	else:
		failed, lines = False, []
		for n in (args.scene if args.scene is not None else range(scene["COUNT"])):
			f, l, rows = run_scene(args, scene, n, build / ("sprite_types_%d.cue" % n), out_dir / ("scene_%d" % n))
			base = scene["S%d_BASE" % n]
			if base >= 0:
				differ = sum(1 for a, b in zip(rows, rules.frame(scene, base)) for p, q in zip(a, b) if p != q)
				if differ == 0:
					l.append("FAIL control scene %d: its frame is scene %d's, it proves nothing" % (n, base))
					f = True
				else:
					print("     scene %d is scene %d's control: %d dots differ between their frames" % (n, base, differ))
			print(("FAIL scene %d (type %X)" % (n, scene["S%d_TYPE" % n])) if f else
				("ok   scene %d (type %X)" % (n, scene["S%d_TYPE" % n])))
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
		if chipcheck.dbgio_reads_failed(lines):
			return 1
		print("control: failed as it must, naming %s" % "; ".join(args.expect_fail))
		return 0
	print("sprite_types: passed" if not failed else "sprite_types: failed")
	return 1 if failed else 0


if __name__ == "__main__":
	sys.exit(main(sys.argv[1:]))
