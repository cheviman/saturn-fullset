#!/usr/bin/env python3
"""
Name:         mic3d_divu.py
Description:  Runs mic3d_divu's discs (mic3d_divu/main.c, #1168, #1198) on the native emulator and reads its lines from the
              master's SCI: with two copies of libmic3d in two overlays, a division by 0 on the slave after the second
              one drew split must stop the second one's next frame on libmic3d's assert. Before it, with no DIVU level raised, a
              frame with points on the camera's plane must be drawn and stop nothing, though both CPUs' divisions
              overflow (#1192); their quotients, a program's fix16_div() and render_points_xform() on both CPUs must be
              the saturated ones, and a handler of the program's must stay (#1198). mic3d_divu_master raises the
              master's level and must stop on libmic3d's assert.
Version:      0.2.0
Created:      29-12-2026
Modified:     29-12-2026
Author:       Sebastian Toyos

    py sdk/tests/mic3d_divu.py BUILD_DIR [--control] [framecheck's emulator options]

BUILD_DIR is the build of the sdk. --control expects what a libmic3d with slave.c from before #1168 does: the second
copy goes on, and the first one's next frame stops, its handler having taken the overflow. It checks that alone.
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
# mic3d_divu/lib_a.c's values where the DIVU saturates: the depth_value and screen x of (3, z 0), (-3, z 0) and
# (3, z -1 raw), then fix16_div() up and down, all as uint32.
SATURATED = {"right depth": 0x7FFFFFFF, "right x": 32767, "left depth": 0x7FFFFFFF, "left x": 0x100000000 - 32768,
	"front depth": 0x80000000, "front x": 0x100000000 - 32768, "div up": 0x7FFFFFFF, "div down": 0x80000000}


def main():
	parser = argparse.ArgumentParser(description="The slave's DIVU handler with two copies of libmic3d (#1168).")
	parser.add_argument("build", type=Path, help="the build of the sdk, with the tests/mic3d_divu disc")
	parser.add_argument("--control", action="store_true", help="expect the run of a libmic3d without #1168")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()
	run = framecheck.resolve_run(args)

	def lines_of(disc):
		with tempfile.TemporaryDirectory(prefix="janus-mic3d-divu-") as base:
			out = Path(base) / "sci.txt"
			code, lines, stderr = framecheck.run_emulator(run, args.build.resolve() / "tests" / "mic3d_divu" /
				(disc + ".cue"), FRAMES, Path(base) / "frame.png", extra_args=["--sci-out", out])
			if code not in (0, 1) or not out.is_file():
				sys.exit("FAIL: %s: exit %d\n%s\n%s" % (disc, code, "\n".join(lines), stderr[-2000:]))
			text = bytes(byte for _, cpu, _, byte in parse_sci_out(out) if cpu == "master").decode("latin-1")
		print(text)
		values = {}
		for line in text.splitlines():
			if line.startswith("divu: "):
				name, value = line[len("divu: "):].rsplit(" ", 1)
				values[name] = int(value)
		return text, values

	text, values = lines_of("mic3d_divu")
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
	if not args.control:
		for cpu in ("master", "slave"):
			wrong = {n: values.get(cpu + " " + n) for n, v in SATURATED.items() if values.get(cpu + " " + n) != v}
			check(not wrong, "%s: the overflows saturate%s" % (cpu, ", not %s" % wrong if wrong else ""))
		check(values.get("plane split", 0) > 0, "the frame before the slave's values was split")
		check(values.get("own handler") == 1, "the program's handler stayed, and took its overflow")
	check(values.get("slave level") == 0, "the slave's level was 0")
	check("_slave_overflow" in text, "libmic3d's assert on the slave's overflow")
	check("a not stopped" not in values, "the program stopped")
	if args.control:
		check("b not stopped" in values, "control: the second copy went on, and the first one's frame stopped")
	else:
		check("b not stopped" not in values, "the second copy's next frame stopped")
		text, values = lines_of("mic3d_divu_master")
		check('Assertion "false" failed' in text and "front commands" in values and "master not stopped" not in values,
			"master's level raised: libmic3d's assert stops it")

	if failures:
		print("mic3d_divu: %d checks failed" % len(failures))
		return 1
	print("mic3d_divu: every check passed")
	return 0


if __name__ == "__main__":
	sys.exit(main())
