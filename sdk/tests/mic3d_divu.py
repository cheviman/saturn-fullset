#!/usr/bin/env python3
"""
Name:         mic3d_divu.py
Description:  Runs mic3d_divu's disc (mic3d_divu/main.c, #1168) on the native emulator and reads its lines from the
              master's SCI: with two copies of libmic3d in two overlays, a division by 0 on the slave after the second
              one drew split must stop the second one's next frame on libmic3d's assert. Before it, with no DIVU level raised, a
              frame with points on the camera's plane must be drawn and stop nothing, though both CPUs' divisions
              overflow (#1192).
Version:      0.1.0
Created:      29-12-2026
Modified:     29-12-2026
Author:       Sebastian Toyos

    py sdk/tests/mic3d_divu.py BUILD_DIR [--control] [framecheck's emulator options]

BUILD_DIR is the build of the sdk. --control expects what a libmic3d from before #1168 does: the second copy goes on,
and the first one's next frame stops, its handler having taken the overflow.
"""

import argparse
import sys
import tempfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import framecheck
from sci_out import parse_sci_out

# From power on: the program starts about 855 (#832), and then reads two overlays.
FRAMES = 1800


def main():
	parser = argparse.ArgumentParser(description="The slave's DIVU handler with two copies of libmic3d (#1168).")
	parser.add_argument("build", type=Path, help="the build of the sdk, with the tests/mic3d_divu disc")
	parser.add_argument("--control", action="store_true", help="expect the run of a libmic3d without #1168")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()
	run = framecheck.resolve_run(args)

	with tempfile.TemporaryDirectory(prefix="janus-mic3d-divu-") as base:
		out = Path(base) / "sci.txt"
		code, lines, stderr = framecheck.run_emulator(run, args.build.resolve() / "tests" / "mic3d_divu" /
			"mic3d_divu.cue", FRAMES, Path(base) / "frame.png", extra_args=["--sci-out", out])
		if code not in (0, 1) or not out.is_file():
			print("FAIL: exit %d\n%s\n%s" % (code, "\n".join(lines), stderr[-2000:]))
			return 1
		text = bytes(byte for _, cpu, _, byte in parse_sci_out(out) if cpu == "master").decode("latin-1")

	print(text)
	values = {}
	for line in text.splitlines():
		if line.startswith("divu: "):
			name, value = line[len("divu: "):].rsplit(" ", 1)
			values[name] = int(value)

	failures = []

	def check(ok, name):
		print("%s: %s" % ("ok" if ok else "FAIL", name))
		if not ok:
			failures.append(name)

	check(values.get("load a") == 0 and values.get("load b") == 0, "both overlays loaded")
	check(values.get("a split", 0) > 0 and values.get("b split", 0) > 0, "both copies drew split")
	front = values.get("front commands")
	check(front is not None and values.get("plane commands") == front, "the frame on the camera's plane was drawn")
	check(values.get("master overflowed") == 1 and values.get("slave overflowed") == 1,
		"its divisions overflowed on both CPUs, and nothing stopped")
	check("slave level" in values, "the slave divided by 0")
	check("_slave_overflow" in text, "libmic3d's assert on the slave's overflow")
	check("a not stopped" not in values, "the program stopped")
	if args.control:
		check("b not stopped" in values, "control: the second copy went on, and the first one's frame stopped")
	else:
		check("b not stopped" not in values, "the second copy's next frame stopped")

	if failures:
		print("mic3d_divu: %d checks failed" % len(failures))
		return 1
	print("mic3d_divu: every check passed")
	return 0


if __name__ == "__main__":
	sys.exit(main())
