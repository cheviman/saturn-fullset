#!/usr/bin/env python3
"""
Name:         cost.py
Description:  Prints what libgame2d's calls cost the master SH-2 (#46), from the game2d_cost disc: the numbers of
              game2d.h. Its control, a loop whose cycles the SH7604's manual gives, must come out right.
Version:      0.2.2
Created:      30-11-2026
Modified:     21-12-2026 (0.2.2: drawTriangle and drawQuad, #872),
              16-12-2026 (0.2.1: frames counted from power on with the console drive's boot, #832),
              30-11-2026
Author:       Sebastian Toyos

Each row is the least of 8 passes, less the empty call's, and all of them with the code in the cache after the first
call. They are the emulator's cycles, as good as its model of the SH-2 and the bus is: //? the console hasn't run it.

    py sdk/tests/game2d/cost.py <build of the sdk>/tests/game2d/game2d_cost.cue
        [the emulator's options, framecheck.py's]
"""

import argparse
import pathlib
import shutil
import struct
import sys

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[1]))
import framecheck

# cost.c's results: in VDP2 VRAM's bank A1.
RESULTS = 0x20000
MAGIC = 0x434F5354
# The timer counts the SH-2's clock over 8 (CPU_FRT_CLOCK_DIV_8).
CLOCK_DIV = 8
# 37 rows of 8 passes, at up to two fields each, after the BIOS.
FRAMES = 1680

CONTROL = "control: 4,000 turns of DT and BF"
# DT is 1 cycle and a taken BF 3, 1 not taken (SH7604 Hardware Manual); and what is around the loop, the call and the
# two accesses to the timer, in CONTROL_EXTRA at most.
CONTROL_CYCLES = 4000 * 4 - 2
CONTROL_EXTRA = 150
NOTHING = "an empty call"
ROWS = [
	CONTROL, NOTHING, "drawRectangle", "drawRectangle, off the screen", "drawLine", "drawCircle, radius 0",
	"drawCircle, radius 4", "drawCircle, radius 8", "drawCircle, radius 16", "drawCircle, radius 30",
	"drawCircle, radius 64", "drawCircle, radius 111", "drawText, 10 characters", "measureText, 10 characters",
	"drawSprite", "drawSpriteScaled", "drawAnimation", "drawTileMap", "drawTileMap, a column of tiles in",
	"setTileMapFront", "isButtonDown", "isPlayerButtonDown, player 2", "isPlayerConnected", "isActionDown",
	"updateAnimation", "getAnimationFrame", "getTile", "checkCollisionRectangles", "checkCollisionCircles",
	"checkCollisionCircleRectangle", "checkCollisionPoint", "playSound", "isSoundPlaying",
	"drawText, 10 characters left of the screen", "drawText, 10 characters right of it",
	"drawTriangle", "drawQuad",
]


def main(argv):
	parser = argparse.ArgumentParser(description="Print the cost of libgame2d's calls.")
	parser.add_argument("cue", help="the game2d_cost disc (.cue)")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args(argv)
	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		sys.stderr.write("cost: %s\n" % e)
		return 2
	print("emulator: %s" % run)

	cue = pathlib.Path(args.cue).resolve()
	out = cue.parent / (cue.stem + ".check")
	out.mkdir(exist_ok=True)
	# What an earlier run left goes first: a run that writes nothing can't be judged by it (#374).
	(out / "frame.png").unlink(missing_ok=True)
	shutil.rmtree(out / "dump", ignore_errors=True)
	code, lines, stderr = framecheck.run_emulator(run, cue, FRAMES, out / "frame.png", None, out / "dump")
	if code != 0:
		sys.stderr.write("\n".join(lines) + "\n" + stderr)
		return 2
	vram = (out / "dump" / "vdp2-vram.bin").read_bytes()
	magic, rows = struct.unpack_from(">II", vram, RESULTS)
	if magic != MAGIC or rows != len(ROWS):
		print("FAIL cost: no results (%08X, %d rows, expected %d)" % (magic, rows, len(ROWS)))
		return 1
	cycles = {}
	for i, name in enumerate(ROWS):
		counts, calls = struct.unpack_from(">II", vram, RESULTS + 8 + 8 * i)
		cycles[name] = counts * CLOCK_DIV / calls
	if not CONTROL_CYCLES - CLOCK_DIV <= cycles[CONTROL] <= CONTROL_CYCLES + CONTROL_EXTRA:
		print("FAIL %s: %d cycles, expected %d, and up to %d around it" %
			(CONTROL, cycles[CONTROL], CONTROL_CYCLES, CONTROL_EXTRA))
		return 1
	print("ok   %s: %d cycles, %d of them the loop's" % (CONTROL, cycles[CONTROL], CONTROL_CYCLES))
	for name in ROWS[2:]:
		print("     %-36s %7.0f" % (name, cycles[name] - cycles[NOTHING]))
	return 0


if __name__ == "__main__":
	sys.exit(main(sys.argv[1:]))
