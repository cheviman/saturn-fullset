#!/usr/bin/env python3
"""
Name:         width.py
Description:  Checks liblayer2d's text_width (#1150) from the text_width disc: in every case it must give where
              text_vdp1_draw put a glyph after the string. Its control is text_width_control, that glyph a dot right,
              where every case must fail (--control).
Version:      0.1.0
Created:      29-12-2026
Modified:     29-12-2026
Author:       Sebastian Toyos

    py sdk/tests/text/width.py <build of the sdk>/tests/text/text_width.cue [the emulator's options, framecheck.py's]
    py sdk/tests/text/width.py <build of the sdk>/tests/text/text_width_control.cue --control
"""

import argparse
import pathlib
import shutil
import struct
import sys

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[1]))
import framecheck

# width.c's results: in VDP2 VRAM's bank A1, 0x20000 bytes in. MAGIC, the cases, and two longwords a case.
RESULTS = 0x20000
MAGIC = 0x57494454
CASES = 9
A_CASE = 8
# SDK discs leave the BIOS near frame 855; a case takes two frames a line.
FRAMES = 1680


def main(argv):
	parser = argparse.ArgumentParser(description="Check text_width against text_vdp1_draw.")
	parser.add_argument("cue", help="the text_width disc (.cue)")
	parser.add_argument("--control", action="store_true", help="the control disc: every case must fail")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args(argv)
	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		sys.stderr.write("width: %s\n" % e)
		return 2
	print("emulator: %s" % run)

	cue = pathlib.Path(args.cue).resolve()
	out = cue.parent / (cue.stem + ".check")
	out.mkdir(exist_ok=True)
	# What an earlier run left goes first: a run that writes nothing can't be judged by it (#374).
	(out / "frame.png").unlink(missing_ok=True)
	shutil.rmtree(out / "dump", ignore_errors=True)
	code, lines, stderr = framecheck.run_emulator(run, cue, FRAMES, out / "frame.png", None, out / "dump")
	if code != 0 or not (out / "dump" / "vdp2-vram.bin").is_file():
		sys.stderr.write("\n".join(lines) + "\n" + stderr + "\nwidth: the emulator ended with %d\n" % code)
		return 2
	vram = (out / "dump" / "vdp2-vram.bin").read_bytes()
	magic, cases = struct.unpack_from(">II", vram, RESULTS)
	if magic != MAGIC or cases != CASES:
		print("FAIL width: no results (%08X, %d cases, expected %d)" % (magic, cases, CASES))
		return 1

	passed = []
	for i in range(CASES):
		drawn, given = struct.unpack_from(">II", vram, RESULTS + 8 + A_CASE * i)
		if drawn == given:
			print("ok   case %d: %d dots" % (i + 1, given))
			passed.append(i + 1)
		else:
			print("FAIL case %d: %d dots drawn, %d given" % (i + 1, drawn, given))

	if args.control:
		if passed:
			print("FAIL control: case %s passed with the glyph a dot off" % ", ".join(map(str, passed)))
			return 1
		print("ok   control: every case failed")
		return 0
	ok = len(passed) == CASES
	print("width: %s" % ("passed" if ok else "failed"))
	return 0 if ok else 1


if __name__ == "__main__":
	sys.exit(main(sys.argv[1:]))
