#!/usr/bin/env python3
"""
Name:         mic3d_view_distance.py
Description:  The view distance (#1210): runs sdk/tests/mic3d_view_distance's disc and its control on an emulator. It
              checks that math3d_view_distance_calc is, for every angle from 20 to 120 degrees and both widths, within
              ERROR dots of (width / 2) / tan(angle / 2), that 90 degrees is half the width exactly, that the angles whose
              half is on a sine table entry give what they gave before, and that render_view_distance_set puts a point
              where its distance says, held to the angles' ends. The control, which takes the table's entry below, must
              fail the error.
Version:      0.1.0
Created:      29-12-2026
Author:       Sebastian Toyos

    py sdk/tests/mic3d_view_distance.py build/sdk/tests/mic3d_view_distance [--out FOLDER] [emulator options]
"""

import argparse
import math
import pathlib
import re
import sys

import framecheck

# The program starts near frame 855 (#832) and works out its distances in a few fields
FRAMES = 1100
VDP2_VRAM_SIZE = 0x80000
# The errors math3d.c states, in dots
ERROR = {320: 0.080, 352: 0.088}
FIX16_ONE = 65536
SINE = (pathlib.Path(__file__).resolve().parents[1] / "janus" / "libjanus" / "gamemath" / "fix16" / "fix16_sin.inc")


def parse_header(path):
	"""The numbers view_distance.h defines."""
	text = pathlib.Path(path).read_text(encoding="utf-8")
	return {m.group(1): int(m.group(2), 0)
		for m in re.finditer(r"^#define\s+(VD_\w+)\s+(0x[0-9A-Fa-f]+|\d+)\b", text, re.M)}


def before(table, width, angle):
	"""math3d_view_distance_calc before #1210: the entry below half the angle."""
	at = (angle >> 1) >> 6
	sine, cosine = table[at], table[(at + 256) % 1024]
	scale = (width * FIX16_ONE) >> 1
	return (((scale * cosine) >> 16) * FIX16_ONE) // sine


def run_disc(run, build, out, name, d):
	"""The disc's words and distances, or None when it failed or never finished."""
	dump = out / name
	code, _lines, stderr = framecheck.run_emulator(run, str(build / ("%s.cue" % name)), FRAMES,
		str(out / (name + ".png")), dump_dir=str(dump))
	if code != 0:
		print("FAIL %s: the run failed %s" % (name, stderr.strip()[-300:]))
		return None
	vram = (dump / "vdp2-vram.bin").read_bytes()
	if len(vram) != VDP2_VRAM_SIZE:
		return None

	def words(at, count):
		return [int.from_bytes(vram[at + 4 * i:at + 4 * i + 4], "big", signed=True) for i in range(count)]

	cases = d["VD_CASES"]
	done = 1 + 2 * cases
	record = words(d["VD_RECORD_OFFSET"], done + 1)
	if record[0] != d["VD_MAGIC"] or record[done] != d["VD_DONE"]:
		return None
	angles = d["VD_ANGLE_LAST"] - d["VD_ANGLE_FIRST"] + 1
	table = words(d["VD_TABLE_OFFSET"], 2 * angles)
	points = [(record[1 + 2 * n], record[2 + 2 * n]) for n in range(cases)]
	return points, [table[:angles], table[angles:]]


def errors(distances, width, d):
	"""The largest error in dots and its angle."""
	worst = (0.0, 0)
	for i, value in enumerate(distances):
		angle = d["VD_ANGLE_FIRST"] + i
		exact = (width / 2.0) / math.tan(math.pi * angle / 65536.0)
		worst = max(worst, (abs(value / FIX16_ONE - exact), angle))
	return worst


def main(argv=None):
	parser = argparse.ArgumentParser(description="The view distance (#1210).")
	parser.add_argument("build", help="the folder with the discs (build/sdk/tests/mic3d_view_distance)")
	parser.add_argument("--out", default=None, help="output folder (default: <build>/mic3d_view_distance_out)")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args(argv)

	d = parse_header(pathlib.Path(__file__).resolve().parent / "mic3d_view_distance" / "view_distance.h")
	build = pathlib.Path(args.build)
	out = pathlib.Path(args.out) if args.out else build / "mic3d_view_distance_out"
	out.mkdir(parents=True, exist_ok=True)
	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(str(e), file=sys.stderr)
		return 2
	print("emulator: %s" % run)

	failures = []

	def check(ok, line):
		if not ok:
			failures.append(line)
		print("%s %s" % ("ok  " if ok else "FAIL", line))

	widths = (d["VD_WIDTH_0"], d["VD_WIDTH_1"])
	sine = [int(x, 16) for x in re.findall(r"0x([0-9A-F]{8})", SINE.read_text(encoding="utf-8"))]
	sine = [v - (1 << 32) if v >= 1 << 31 else v for v in sine]
	got = run_disc(run, build, out, "mic3d_view_distance", d)
	control = run_disc(run, build, out, "mic3d_view_distance_step", d)
	if not got or not control:
		check(False, "a disc didn't finish")
	else:
		points, tables = got
		for width, table, control_table in zip(widths, tables, control[1]):
			worst, angle = errors(table, width, d)
			check(worst <= ERROR[width], "%d wide: every angle within %.3f dots: %.4f at 0x%04X" % (width,
				ERROR[width], worst, angle))
			control_worst, control_angle = errors(control_table, width, d)
			check(control_worst > 30.0, "control, %d wide: the table's entry below is over 30 dots out: %.3f at 0x%04X"
				% (width, control_worst, control_angle))
			at_90 = table[0x4000 - d["VD_ANGLE_FIRST"]]
			check(at_90 == (width // 2) * FIX16_ONE, "%d wide: 90 degrees is %d exactly: %.6f" % (width, width // 2,
				at_90 / FIX16_ONE))
			# The angles whose half is on an entry: the field of view a multiple of two entries
			same = [a for a in range(d["VD_ANGLE_FIRST"], d["VD_ANGLE_LAST"] + 1) if a % 128 == 0]
			moved = [a for a in same if table[a - d["VD_ANGLE_FIRST"]] != before(sine, width, a)]
			check(not moved, "%d wide: %d angles on the table's points give what they gave: %d differ" % (width,
				len(same), len(moved)))

		names = ("given", "angle", "90", "90 given", "nearest", "120", "farthest", "20", "back")
		print("points: " + ", ".join("%s (%d, %d)" % (n, x, y) for n, (x, y) in zip(names, points)))
		size = [(abs(x), abs(y)) for x, y in points]
		# A point as far ahead as the distance is drawn where it is, to a dot (the screen's dot is cut off)
		close = lambda a, b: abs(a[0] - b[0]) <= 1 and abs(a[1] - b[1]) <= 1
		check(close(size[d["VD_CASE_GIVEN"]], (d["VD_POINT_X"], d["VD_POINT_Y"])), "the given distance puts the point "
			"at its own place")
		check(close(size[d["VD_CASE_ANGLE"]], (d["VD_POINT_X"], d["VD_POINT_Y"])), "the angle of 73.0578 degrees "
			"puts it there too")
		check(points[d["VD_CASE_90_GIVEN"]] == points[d["VD_CASE_90"]], "90 degrees' distance given is 90 degrees")
		check(points[d["VD_CASE_NEAREST"]] == points[d["VD_CASE_120"]], "a distance under the angles' is 120 degrees'")
		check(points[d["VD_CASE_FARTHEST"]] == points[d["VD_CASE_20"]], "one over them is 20 degrees'")
		check(points[d["VD_CASE_BACK"]] == points[d["VD_CASE_90"]], "render_perspective_set takes the distance back")

	print("mic3d_view_distance: %s" % ("FAIL %d" % len(failures) if failures else "ok"))
	return 1 if failures else 0


if __name__ == "__main__":
	sys.exit(main())
