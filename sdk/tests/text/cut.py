#!/usr/bin/env python3
"""
Name:         cut.py
Description:  Checks liblayer2d's text_vdp1_draw_cut (#379) from the text_cut disc: in every case the cut list must
              be the whole list's tables with a dot in the box, the same commands in the same order. Its control is
              text_cut_control, the cut string a dot right, where every case must fail (--control).
Version:      0.1.1
Created:      01-12-2026
Modified:     16-12-2026 (0.1.1: frames counted from power on with the console drive's boot, #832),
              01-12-2026
Author:       Sebastian Toyos

    py sdk/tests/text/cut.py <build of the sdk>/tests/text/text_cut.cue [the emulator's options, framecheck.py's]
    py sdk/tests/text/cut.py <build of the sdk>/tests/text/text_cut_control.cue --control
"""

import argparse
import pathlib
import shutil
import struct
import sys

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[1]))
import framecheck

# cut.c's results: in VDP2 VRAM's bank A1, 0x20000 bytes in. MAGIC, the cases, and three longwords a case.
RESULTS = 0x20000
MAGIC = 0x43555454
CASES = 7
A_CASE = 12
NO_DIFFERENCE = 0xFFFFFFFF
# SDK discs leave the BIOS near frame 855; the cases take two frames each.
FRAMES = 1680


def main(argv):
	parser = argparse.ArgumentParser(description="Check text_vdp1_draw_cut against text_vdp1_draw.")
	parser.add_argument("cue", help="the text_cut disc (.cue)")
	parser.add_argument("--control", action="store_true", help="the control disc: every case must fail")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args(argv)
	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		sys.stderr.write("cut: %s\n" % e)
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
		sys.stderr.write("\n".join(lines) + "\n" + stderr + "\ncut: the emulator ended with %d\n" % code)
		return 2
	vram = (out / "dump" / "vdp2-vram.bin").read_bytes()
	magic, cases = struct.unpack_from(">II", vram, RESULTS)
	if magic != MAGIC or cases != CASES:
		print("FAIL cut: no results (%08X, %d cases, expected %d)" % (magic, cases, CASES))
		return 1

	passed = []
	for i in range(CASES):
		kept, cut, differs = struct.unpack_from(">III", vram, RESULTS + 8 + A_CASE * i)
		if kept == cut and differs == NO_DIFFERENCE:
			print("ok   case %d: %d glyphs in the box, the same tables" % (i + 1, kept))
			passed.append(i + 1)
		elif differs != NO_DIFFERENCE:
			print("FAIL case %d: table %d of %d differs (%d cut)" % (i + 1, differs, kept, cut))
		else:
			print("FAIL case %d: %d glyphs in the box, %d cut" % (i + 1, kept, cut))

	if args.control:
		if passed:
			print("FAIL control: case %s passed with the string a dot off" % ", ".join(map(str, passed)))
			return 1
		print("ok   control: every case failed")
		return 0
	ok = len(passed) == CASES
	print("cut: %s" % ("passed" if ok else "failed"))
	return 0 if ok else 1


if __name__ == "__main__":
	sys.exit(main(sys.argv[1:]))
