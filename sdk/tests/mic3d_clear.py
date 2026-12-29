#!/usr/bin/env python3
"""
Name:         mic3d_clear.py
Description:  render_clear_end_set's script (#1177): runs sdk/tests/mic3d_clear's discs on an emulator, with one list and
              with two. It checks:
              - the clear polygon, the VDP1's command 2, goes from the erase's last row to the screen's bottom with no
                call, and to the row before the one given with it; a row the erase reaches leaves it out (CMDCTRL's skip);
              - the V blank erases in the three: the box that goes across the top is on the picture once;
              - the three pictures are the same dot by dot, the floor covering what the polygon leaves;
              - with --reference, the disc with no call leaves VDP1 VRAM byte for byte as one built with another libmic3d.
              --control asks the disc with no call for the row of the one that has it: it must fail.
Version:      0.1.0
Created:      29-12-2026
Author:       Sebastian Toyos

    py sdk/tests/mic3d_clear.py build/sdk/tests/mic3d_clear [--control] [--reference FOLDER] [--out FOLDER]
        [emulator options]

--reference is the folder of the discs built with the libmic3d to compare with, one before render_clear_end_set: only its
"whole" discs are run, which don't call it.
"""

import argparse
import struct
import sys
import tempfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import framecheck

# The program starts near frame 855 (#832), and its 30 frames take under 100 fields.
FRAMES = 1100
# The screen, and main.c's box.
WIDTH = 320
HEIGHT = 224
BOX_SIDE = 16
# vdp1_sync_erase_rows_get()'s at 320x224 on NTSC (vdp1.h).
ERASED = 179
# The last row of the polygon in each disc, None where there is none.
LAST = {"whole": HEIGHT - 1, "ended": 199, "out": None}
# The command that clears and calls the list, and CMDCTRL's bit that skips a command (VDP1 User's Manual ST-013-R3, 6.2).
CLEAR_COMMAND = 2
SKIP = 0x4000


def run_disc(run, cue, out):
	"""The picture's dots and the VDP1's memory."""
	out.mkdir(parents=True, exist_ok=True)
	png = out / "frame.png"
	code, lines, err = framecheck.run_emulator(run, cue, FRAMES, png, dump_dir=out / "dump")
	if code != 0:
		sys.exit("%s: exit %d\n%s\n%s" % (cue.name, code, "\n".join(lines[-5:]), err[-2000:]))
	w, h, rgba = framecheck.read_rgba(png)
	return [tuple(rgba[i * 4:i * 4 + 3]) for i in range(w * h)], (out / "dump" / "vdp1-vram.bin").read_bytes()


def clear_rows(vram):
	"""The clear polygon's first and last rows on the screen, or None where the VDP1 skips it."""
	ctrl, *corners = struct.unpack_from(">H10x8h", vram, CLEAR_COMMAND * 32)
	if ctrl & SKIP:
		return None
	rows = [y + HEIGHT // 2 for y in corners[1::2]]
	return min(rows), max(rows)


def main():
	parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
	parser.add_argument("build", type=Path, help="the folder with the discs")
	parser.add_argument("--out", type=Path, help="where the frames and dumps go (default: a new temporary folder)")
	parser.add_argument("--control", action="store_true", help="ask the disc with no call for the other's row: must fail")
	parser.add_argument("--reference", type=Path, help="the folder of the discs built with another libmic3d")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()
	run = framecheck.resolve_run(args)
	out = args.out or Path(tempfile.mkdtemp(prefix="mic3d_clear_"))
	last = dict(LAST, whole=LAST["ended"]) if args.control else LAST
	failures = []

	for lists in (1, 2):
		whole = None
		for name in LAST:
			disc = "%s%d" % (name, lists)
			dots, vram = run_disc(run, args.build / ("mic3d_clear_%s.cue" % disc), out / disc)
			rows = clear_rows(vram)
			asked = None if last[name] is None else (ERASED, last[name])
			red = sum(r > 200 and g < 50 and b < 50 for r, g, b in dots)
			print("%s: the clear polygon %s, the box %d dots" % (disc, "left out" if rows is None else "rows %d to %d" % rows,
				red))
			if rows != asked:
				failures.append("%s: the clear polygon is %s, not %s" % (disc, rows, asked))
			if red != BOX_SIDE * BOX_SIDE:
				failures.append("%s: the box is %d dots, not %d: the rows above aren't erased" % (disc, red,
					BOX_SIDE * BOX_SIDE))
			if whole is None:
				whole = dots
				if args.reference:
					_, before = run_disc(run, args.reference / ("mic3d_clear_%s.cue" % disc), out / ("ref_" + disc))
					print("%s against the reference: VDP1 VRAM %s" % (disc, "the same" if before == vram else "differs"))
					if before != vram:
						failures.append("%s: with no call, VDP1 VRAM differs from the reference's" % disc)
			elif dots != whole:
				failures.append("%s: %d dots differ from the picture with the whole polygon" % (disc,
					sum(a != b for a, b in zip(dots, whole))))

	print("frames and dumps in %s" % out)
	for f in failures:
		print("FAIL " + f)
	print("FAILED: %d" % len(failures) if failures else "OK")
	return 1 if failures else 0


if __name__ == "__main__":
	sys.exit(main())
