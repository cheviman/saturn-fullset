# Name:         planes_shared.py
# Description:  The check of two screens that read the same characters (#1057): runs planes_shared, whose NBG0 and NBG1
#               are over the same 256 KB of 256-colour tiles as plane_banks_set planned them, and checks the cycle
#               patterns by plane_banks.py's rules and every dot of the frame, worked out from scene.h. Then the
#               controls: the same set with nothing shared must stop on plane_banks_set's assert, and the frame with
#               NBG1's character reads left out must fail.
# Version:      0.1.0
# Created:      26-12-2026
# Modified:     26-12-2026
# Author:       Sebastian Toyos

import argparse
import json
import pathlib
import sys

HERE = pathlib.Path(__file__).resolve().parent
sys.path[:0] = [str(HERE.parent), str(HERE.parent / "layer2d")]

import chipcheck
import plane_banks

# Counted from power on: the program starts near frame 855 (framecheck.py) and takes some frames to make the tiles.
FRAMES = 1300
WIDTH, HEIGHT = 320, 224
TILE_DOTS = 16
PAGE_BYTES = 0x1000
TILE_BYTES = 0x100
# The VDP2's cycle pattern registers, A0's to B1's, from CYCA0L (10H, p. 38).
CYCP = 0x10
APART_SAYS = "plane_banks: NBG1's data fits in no bank"


def frame(scene):
	"""scene.h's frame in 5 bits a channel: NBG0's tile, and NBG1's where that one is transparent."""
	def code(t, x, y):
		return 1 + (t * scene["CODE_T"] + x * scene["CODE_X"] + y * scene["CODE_Y"]) % scene["CODES"]

	def dot(x, y):
		mx, my = x // TILE_DOTS, y // TILE_DOTS
		k = (mx + my) & 1
		t = 1 + (mx * scene["NBG%d_X" % k] + my * scene["NBG%d_Y" % k] + scene["NBG%d_FIRST" % k]) % (scene["TILES"] - 1)
		c = code(t, x % TILE_DOTS, y % TILE_DOTS)
		return c % 32, c * scene["GREEN_NUM"] // scene["GREEN_DEN"] % 32, 31 - c // scene["BLUE_DEN"]

	return [[dot(x, y) for x in range(WIDTH)] for y in range(HEIGHT)]


def cycles(scene, regs):
	"""The cycle patterns against plane_banks.py's rules, with the data in the plan's banks. Returns the faults."""
	size = scene["TILES"] * TILE_BYTES
	sc = plane_banks.screens([plane_banks.screen(colours=256, pn_size=PAGE_BYTES, cg_size=size),
		plane_banks.screen(colours=256, pn_size=PAGE_BYTES, cg_size=size, cg_shared=0), plane_banks.OFF, plane_banks.OFF])
	words = [int.from_bytes(regs[CYCP + 4 * b:CYCP + 4 * b + 4], "big") for b in range(plane_banks.BANKS)]
	plan = plane_banks.plan_for(sc)
	print("cycle patterns %s, the characters in %s, the names in %s" % (" ".join("%08X" % w for w in words),
		plane_banks.BANK_NAMES[plan["bank"][("cg", 0)]], " and ".join(plane_banks.BANK_NAMES[plan["bank"][("pn", n)]]
		for n in (0, 1))))
	return plane_banks.check(sc, {"bank": plan["bank"], "slots": plane_banks.slots_of(words)})


def run(args, scene, name, out):
	"""One disc: (its FAIL lines, the screen's text, the VDP2's registers)."""
	out.mkdir(parents=True, exist_ok=True)
	(out / "expected.json").write_text(json.dumps({"frames": FRAMES, "png": "expected.png"}))
	chipcheck.write_png(out / "expected.png", frame(scene))
	_, lines, stderr = chipcheck.run_frame("planes_shared", args, str(pathlib.Path(args.build) / (name + ".cue")), out)
	dump = chipcheck.read_dump("planes_shared", out, stderr)
	text = "".join("".join(line.split()) for line in chipcheck.dbgio_text(dump["vdp2-vram"]))
	return lines, text, dump["vdp2-regs"]


def main(argv):
	parser = argparse.ArgumentParser(description="Two screens that read the same characters (#1057).")
	parser.add_argument("build", help="the folder with the discs (<build>/tests/planes_shared)")
	parser.add_argument("--out", default=None)
	chipcheck.add_emulator_args(parser)
	args = parser.parse_args(argv)
	scene = chipcheck.read_scene(str(HERE / "scene.h"))
	out = pathlib.Path(args.out) if args.out else pathlib.Path(args.build) / "planes_shared_out"
	bad = 0

	lines, _, regs = run(args, scene, "planes_shared", out / "planes_shared")
	faults = cycles(scene, regs)
	for fault in faults:
		print("FAIL the cycle patterns: %s" % fault)
	bad += bool(lines or faults)

	lines, text, _ = run(args, scene, "planes_shared_control_apart", out / "control_apart")
	stopped = "".join(APART_SAYS.split()) in text
	print("%s control apart: %s" % (("ok  ", "stopped, saying: " + APART_SAYS) if stopped else
		("FAIL", "nothing shared, and no assert says: " + APART_SAYS)))
	bad += not stopped

	lines, _, regs = run(args, scene, "planes_shared_control_unread", out / "control_unread")
	faults = cycles(scene, regs)
	caught = bool(lines) and bool(faults)
	print("%s control unread: the frame and the rules %s" % (("ok  ", "fail, as they must") if caught else
		("FAIL", "let through a screen with no character reads")))
	bad += not caught

	print("planes_shared: %s" % ("failed" if bad else "passed"))
	return 1 if bad else 0


if __name__ == "__main__":
	sys.exit(main(sys.argv[1:]))
