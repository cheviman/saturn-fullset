# Name:         runs.py
# Description:  Checks a disc of runs of the program's commands (#1145, runs.c; the scene and the record in runs.h). It
#               paints the picture runs.h's rectangles make (background, far face, figure, near face, HUD; in a portal,
#               cut to its opening) and compares every dot of the frame further than EDGE from a rectangle's side;
#               reads the command list's colours in the order the VDP1 reads them; and, of the record, the sort lists,
#               the frame's command count and, of the disc with no mesh, the ticks of a command each way. --case 1 is
#               the control: the runs given in the other order, and the picture must differ.
#
#                   py sdk/tests/mic3d/runs.py <build>/tests/mic3d/mic3d_runs<N>.cue --case N [emulator options]
# Version:      0.1.0
# Created:      29-12-2026
# Modified:     29-12-2026
# Author:       Sebastian Toyos

import argparse
import json
import os
import pathlib
import re
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
import chipcheck
import framecheck
import projection

# As mic3d.py, its FRAMES.
FRAMES = 1080

# Dots this near a rectangle's side aren't compared: which of them a polygon covers is the rasteriser's.
EDGE = 1
BACK = 0x8000
CASE_ORDER, CASE_CONTROL, CASE_ALONE, CASE_PORTAL = 0, 1, 2, 3


def read_header(path):
	"""runs.h's whole numbers by name, and its scene_ tables by the rest of theirs."""
	text = path.read_text(encoding="utf-8")
	s = {n: int(v, 0) for n, v in re.findall(r"#define\s+(RUNS_\w+)\s+(0x[0-9A-Fa-f]+|\d+)", text)}
	for name, body in re.findall(r"scene_(\w+)\[\] = \{(.*?)\};", text, re.S):
		s[name] = [int(v, 0) for v in re.findall(r"-?\w+", body)]
	return s


def rects(s, table):
	return [tuple(table[i:i + s["RUNS_RECT_FIELDS"]]) for i in range(0, len(table), s["RUNS_RECT_FIELDS"])]


def scene_rects(s, case):
	"""The rectangles in the order they are drawn: (left, top, right, bottom, colour), in dots from the middle."""
	far, near = [(-s["RUNS_%s_X" % n], -s["RUNS_%s_Y" % n], s["RUNS_%s_X" % n], s["RUNS_%s_Y" % n],
		s["RUNS_%s_COLOR" % n]) for n in ("FAR", "NEAR")]
	if case == CASE_ALONE:
		return rects(s, s["back"]) + rects(s, s["figure"]) + rects(s, s["hud"])
	drawn = rects(s, s["back"]) + [far] + rects(s, s["figure"]) + [near] + rects(s, s["hud"])
	if case != CASE_PORTAL:
		return drawn
	x, y = s["RUNS_PORTAL_X"], s["RUNS_PORTAL_Y"]
	return [(max(l, -x), max(t, -y), min(r, x), min(b, y), c) for l, t, r, b, c in drawn
		if r >= -x and l <= x and b >= -y and t <= y]


def paint(s, drawn):
	"""The screen's colour words, None within EDGE of a side."""
	w, h = s["RUNS_WIDTH"], s["RUNS_HEIGHT"]
	rows = [[BACK] * w for _ in range(h)]
	for left, top, right, bottom, colour in drawn:
		left, right = left + w // 2, right + w // 2
		top, bottom = top + h // 2, bottom + h // 2
		for y in range(max(top - EDGE, 0), min(bottom + EDGE + 1, h)):
			for x in range(max(left - EDGE, 0), min(right + EDGE + 1, w)):
				inside = left + EDGE < x < right - EDGE and top + EDGE < y < bottom - EDGE
				rows[y][x] = colour if inside else None
	return rows


def compare(s, png, rows):
	"""(dots that differ, the first as (x, y, got, expected))."""
	w, h, rgba = framecheck.read_rgba(png)
	if (w, h) != (s["RUNS_WIDTH"], s["RUNS_HEIGHT"]):
		raise SystemExit("runs: the frame is %dx%d" % (w, h))
	differ, first = 0, None
	for y in range(h):
		for x in range(w):
			want = rows[y][x]
			if want is None:
				continue
			want = tuple((want >> (c * projection.CHANNEL_BITS)) & projection.CHANNEL_MASK for c in range(3))
			i = (y * w + x) * 4
			got = tuple(v >> chipcheck.WIDEN_5 for v in rgba[i:i + 3])
			if got != want:
				differ += 1
				first = first or (x, y, got, want)
	return differ, first


def main(argv):
	parser = argparse.ArgumentParser(description="Check runs of the program's commands at one depth.")
	parser.add_argument("cue", help="the disc image (.cue)")
	parser.add_argument("--case", type=int, required=True, help="runs.h's RUNS_CASE_ of the disc")
	chipcheck.add_emulator_args(parser)
	parser.add_argument("--out", help="output directory (default: <disc folder>/<disc stem>.runs)")
	args = parser.parse_args(argv)

	s = read_header(pathlib.Path(__file__).resolve().parent / "runs.h")
	case = args.case
	disc = pathlib.Path(args.cue)
	out = pathlib.Path(args.out) if args.out else disc.resolve().parent / (disc.stem + ".runs")
	out.mkdir(parents=True, exist_ok=True)
	# A corner no rectangle reaches: the whole frame is compared below.
	(out / "expected.json").write_text(json.dumps({"frames": FRAMES, "regions": [
		{"name": "frame: the corner", "x": 0, "y": 0, "w": 4, "h": 4, "rgb555": [0, 0, 0]}]}))
	code, _, stderr = chipcheck.run_frame("runs", args, str(disc), out)
	dump = chipcheck.read_dump("runs", out, stderr)

	fails = [] if code == 0 else ["the frame's corner"]
	record = struct.unpack_from(">6I", dump["vdp2-vram"], s["RUNS_RECORD_OFFSET"])
	if record[s["RUNS_W_DONE"]] != s["RUNS_DONE"]:
		raise SystemExit("runs: the program drew no frame")

	differ, first = compare(s, str(out / "frame.png"), paint(s, scene_rects(s, CASE_ORDER if case == CASE_CONTROL else
		case)))
	if case == CASE_CONTROL:
		if differ == 0:
			fails.append("the control's picture is the one expected of the right order")
		else:
			print("ok   the control differs: %d dots, the first (%d, %d) %s, expected %s" % ((differ,) + first))
	elif differ:
		fails.append("%d dots differ, the first (%d, %d) %s, expected %s" % ((differ,) + first))
	else:
		print("ok   the frame")

	# The far face's list and the background's are the last, the near face's and the HUD's the first, and the figure's
	# between them: 100 of 320 units of 7 lists.
	lists = (1 << (s["RUNS_SORT_LISTS"] - 1)) | (1 << 2) | 1
	if record[s["RUNS_W_LISTS"]] != lists:
		fails.append("sort lists 0x%02X, expected 0x%02X" % (record[s["RUNS_W_LISTS"]], lists))
	else:
		print("ok   sort lists 0x%02X" % lists)

	if case != CASE_CONTROL:
		walked, broken = chipcheck.walk_list(dump["vdp1-vram"])
		if broken:
			fails.append(broken)
		colours = [chipcheck.table_word(dump["vdp1-vram"], t, "COLR") for t, drawn in walked
			if drawn and t >= projection.FIRST_TABLE
			and (chipcheck.table_word(dump["vdp1-vram"], t, "CTRL") & 0xF) == 4]
		want = [r[4] for r in scene_rects(s, case)]
		if colours != want:
			fails.append("the list's polygons are %s, expected %s" % (["%04X" % c for c in colours],
				["%04X" % c for c in want]))
		else:
			print("ok   the list: %d polygons in their order" % len(colours))
		# In a portal the faces' window has its own command.
		count = len(want) + (1 if case == CASE_PORTAL else 0)
		if record[s["RUNS_W_COMMANDS"]] != count:
			fails.append("render_cmdt_count_get %d, expected %d" % (record[s["RUNS_W_COMMANDS"]], count))
		else:
			print("ok   render_cmdt_count_get %d" % count)

	if case == CASE_ALONE:
		print("cost: %d commands, render_cmdt_nocheck_insert %d ticks, render_cmdts_insert %d, render_cmdts_take and a "
			"copy %d" % (s["RUNS_COST_COUNT"], record[s["RUNS_W_SINGLE_TICKS"]], record[s["RUNS_W_INSERT_TICKS"]],
			record[s["RUNS_W_TAKE_TICKS"]]))

	for line in fails:
		print("FAIL " + line)
	print("runs: failed" if fails else "runs: passed")
	return 1 if fails else 0


if __name__ == "__main__":
	sys.exit(main(sys.argv[1:]))
