#!/usr/bin/env python3
"""
Name:         mic3d_link.py
Description:  Faces drawn in the sort's order whatever their attribute's link_type says (#1174): runs
              sdk/tests/mic3d_link's discs on an emulator and checks what each says by the SCI. With link_type left at
              0 the faces go out from the furthest to the nearest (BYRG: blue, yellow, red, green), every one of their
              tables a jump assign, and the walk reaches the list's end, with the same words as with the assign set.
              With a skip in the red square, and that square alone is not drawn. A Janus without the fix draws the
              first disc's faces in the pool's order, which is not BYRG: that is the control, run on the build before.
Version:      0.1.0
Created:      29-12-2026
Author:       Sebastian Toyos

    py sdk/tests/mic3d_link.py build/sdk/tests/mic3d_link [--out FOLDER] [emulator options]
"""

import argparse
import re
import sys
import tempfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import framecheck

# The program starts near frame 855 (#832) and draws two frames.
FRAMES = 1200
REPORT = re.compile(r"^order ([RBGY]*) modes (\d+) end (\d) drawn ([0-9A-F]{8})$", re.M)
# Disc: the faces from the first drawn to the last.
ORDERS = {"mic3d_link": "BYRG", "mic3d_link_assign": "BYRG", "mic3d_link_skip": "BYG"}


def run_disc(run, cue, out):
	out.mkdir(parents=True, exist_ok=True)
	sci = out / "sci.txt"
	code, lines, err = framecheck.run_emulator(run, cue, FRAMES, out / "frame.png",
		extra_args=["--sci-out", str(sci), "--sci-until", "done"])
	if code != 0:
		sys.exit("%s: exit %d\n%s\n%s" % (cue.name, code, "\n".join(lines[-5:]), err[-2000:]))
	text = bytes(int(l.split()[3], 16) for l in sci.read_text().splitlines() if l).decode("ascii", "replace")
	report = REPORT.search(text.replace("\r", ""))
	if not report:
		sys.exit("%s: no report in %d frames:\n%s" % (cue.name, FRAMES, text[-1000:]))
	print("%-18s %s" % (cue.stem, report[0]))
	return report[1], int(report[2]), int(report[3]), report[4]


def main():
	parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
	parser.add_argument("build", type=Path, help="the folder with the discs")
	parser.add_argument("--out", type=Path, help="where the frames go (default: a new temporary folder)")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()
	run = framecheck.resolve_run(args)
	out = args.out or Path(tempfile.mkdtemp(prefix="mic3d_link_"))
	failures = []
	drawn = {}

	for disc, want in ORDERS.items():
		order, modes, end, drawn[disc] = run_disc(run, args.build / (disc + ".cue"), out / disc)
		if order != want:
			failures.append("%s: drawn %s, not %s" % (disc, order, want))
		if modes:
			failures.append("%s: %d face tables without a jump assign" % (disc, modes))
		if not end:
			failures.append("%s: the walk doesn't reach the list's end" % disc)
	if drawn["mic3d_link"] != drawn["mic3d_link_assign"]:
		failures.append("mic3d_link: not the words of mic3d_link_assign")

	print("frames in %s" % out)
	for f in failures:
		print("FAIL " + f)
	print("FAILED: %d" % len(failures) if failures else "OK")
	return 1 if failures else 0


if __name__ == "__main__":
	sys.exit(main())
