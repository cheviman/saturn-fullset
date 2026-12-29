#!/usr/bin/env python3
# Name:         update.py
# Description:  What plane_map_update costs (#1143) on the native: runs the planes_update disc (update.c) and prints its
#               lines: the CPU cycles a call of a box of 4 x 2 cells takes, beside the loop a port writes by hand, and
#               the names of the window that aren't the map's, which must be 0 (the check of the writes).
# Version:      0.1.0
# Created:      28-12-2026
# Modified:     28-12-2026
# Author:       Sebastian Toyos

import argparse
import os
import pathlib
import re
import sys

sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
import framecheck
from sci_out import parse_sci_out

# SDK discs reach their program near frame 855; the four batches end well before.
FRAMES = 1500
LINE = re.compile(r"^update (once|twice|four|walk) cycles (\d+) hand (\d+) wrong (\d+)$")
BATCHES = 4


def main(argv):
	parser = argparse.ArgumentParser(description="What plane_map_update costs (#1143).")
	parser.add_argument("cue", help="the planes_update disc (.cue)")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args(argv)
	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		sys.stderr.write("update: %s\n" % e)
		return 2
	if run.kind != "native":
		sys.stderr.write("update: --sci-out is the native emulator's (#149)\n")
		return 2
	print("emulator: %s" % run)
	cue = pathlib.Path(args.cue).resolve()
	out = cue.parent / (cue.stem + ".check")
	out.mkdir(exist_ok=True)
	sci = out / "sci-out.txt"
	sci.unlink(missing_ok=True)
	code, _lines, stderr = framecheck.run_emulator(run, cue, FRAMES, out / "frame.png", extra_args=["--sci-out", str(sci)])
	if code != 0:
		print("FAIL update: the emulator ended with %d: %s" % (code, stderr[-500:]))
		return 2
	text = bytes(b for _frame, cpu, _cycle, b in parse_sci_out(sci) if cpu == "master").decode("ascii", "replace")
	seen, failed = 0, 0
	for line in text.splitlines():
		line = line.strip()
		if not line.startswith("update "):
			continue
		print(line)
		m = LINE.match(line)
		if m:
			seen += 1
			failed += int(m.group(4)) != 0
	if seen != BATCHES or "update end" not in text:
		print("FAIL update: %d of %d batches seen: %r" % (seen, BATCHES, text[-300:]))
		return 1
	if failed:
		print("FAIL update: the window's names aren't the map's in %d batches" % failed)
		return 1
	print("ok   update")
	return 0


if __name__ == "__main__":
	sys.exit(main(sys.argv[1:]))
