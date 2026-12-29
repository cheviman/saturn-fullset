# Name:         over.py
# Description:  Checks a disc of the program's commands over the scene and under it (#1145, over.c; the scene and the
#               record in over.h). It paints the picture over.h's rectangles make (background, far face, near face,
#               HUD) and compares every dot of the frame further than EDGE from a rectangle's side; reads the command
#               list's colours in the order the VDP1 reads them; and, of the record, the sort lists the faces went to,
#               the frame's command count and, of the disc with no mesh, the ticks of a command. --case 1 is the
#               control: the HUD by render_cmdt_nocheck_insert at the near face's depth, and the picture must differ.
#
#                   py sdk/tests/mic3d/over.py <build>/tests/mic3d/mic3d_over<N>.cue --case N [emulator options]
# Version:      0.1.0
# Created:      28-12-2026
# Modified:     28-12-2026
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
CASE_CALLS, CASE_CONTROL, CASE_ALONE, CASE_PORTAL = 0, 1, 2, 3


def read_header(path):
	"""over.h's whole numbers by name, and its scene_ tables by the rest of theirs."""
	text = path.read_text(encoding="utf-8")
	s = {n: int(v, 0) for n, v in re.findall(r"#define\s+(OVER_\w+)\s+(0x[0-9A-Fa-f]+|\d+)", text)}
	for name, body in re.findall(r"scene_(\w+)\[\] = \{(.*?)\};", text, re.S):
		s[name] = [int(v, 0) for v in re.findall(r"-?\w+", body)]
	return s


def rects(s, table):
	return [tuple(table[i:i + s["OVER_RECT_FIELDS"]]) for i in range(0, len(table), s["OVER_RECT_FIELDS"])]


def scene_rects(s, case):
	"""The rectangles in the order they are drawn: (left, top, right, bottom, colour), in dots from the middle."""
	faces = []
	if case != CASE_ALONE:
		for name in ("FAR", "NEAR"):
			x, y = s["OVER_%s_X" % name], s["OVER_%s_Y" % name]
			if case == CASE_PORTAL:
				x, y = min(x, s["OVER_PORTAL_X"]), min(y, s["OVER_PORTAL_Y"])
			faces.append((-x, -y, x, y, s["OVER_%s_COLOR" % name]))
	return rects(s, s["under"]) + faces + rects(s, s["hud"])


def paint(s, drawn):
	"""The screen's colour words, None within EDGE of a side."""
	w, h = s["OVER_WIDTH"], s["OVER_HEIGHT"]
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
	if (w, h) != (s["OVER_WIDTH"], s["OVER_HEIGHT"]):
		raise SystemExit("over: the frame is %dx%d" % (w, h))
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
	parser = argparse.ArgumentParser(description="Check the program's commands over the scene and under it.")
	parser.add_argument("cue", help="the disc image (.cue)")
	parser.add_argument("--case", type=int, required=True, help="over.h's OVER_CASE_ of the disc")
	chipcheck.add_emulator_args(parser)
	parser.add_argument("--out", help="output directory (default: <disc folder>/<disc stem>.over)")
	args = parser.parse_args(argv)

	s = read_header(pathlib.Path(__file__).resolve().parent / "over.h")
	case = args.case
	disc = pathlib.Path(args.cue)
	out = pathlib.Path(args.out) if args.out else disc.resolve().parent / (disc.stem + ".over")
	out.mkdir(parents=True, exist_ok=True)
	# A corner no rectangle reaches: the whole frame is compared below.
	(out / "expected.json").write_text(json.dumps({"frames": FRAMES, "regions": [
		{"name": "frame: the corner", "x": 0, "y": 0, "w": 4, "h": 4, "rgb555": [0, 0, 0]}]}))
	code, _, stderr = chipcheck.run_frame("over", args, str(disc), out)
	dump = chipcheck.read_dump("over", out, stderr)

	fails = [] if code == 0 else ["the frame's corner"]
	record = struct.unpack_from(">5I", dump["vdp2-vram"], s["OVER_RECORD_OFFSET"])
	if record[s["OVER_W_DONE"]] != s["OVER_DONE"]:
		raise SystemExit("over: the program drew no frame")

	differ, first = compare(s, str(out / "frame.png"), paint(s, scene_rects(s, CASE_CALLS if case == CASE_CONTROL else
		case)))
	if case == CASE_CONTROL:
		if differ == 0:
			fails.append("the control's picture is the one expected of the calls")
		else:
			print("ok   the control differs: %d dots, the first (%d, %d) %s, expected %s" % ((differ,) + first))
	elif differ:
		fails.append("%d dots differ, the first (%d, %d) %s, expected %s" % ((differ,) + first))
	else:
		print("ok   the frame")

	# The faces' lists: the far one's is the last, the near one's the first.
	lists = 0 if case == CASE_ALONE else (1 << (s["OVER_SORT_LISTS"] - 1)) | 1
	if record[s["OVER_W_LISTS"]] != lists:
		fails.append("sort lists 0x%02X, expected 0x%02X" % (record[s["OVER_W_LISTS"]], lists))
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
		if record[s["OVER_W_COMMANDS"]] != count:
			fails.append("render_cmdt_count_get %d, expected %d" % (record[s["OVER_W_COMMANDS"]], count))
		else:
			print("ok   render_cmdt_count_get %d" % count)

	if case == CASE_ALONE:
		print("cost: %d commands, render_cmdts_over_insert %d ticks, a copy of their tables %d ticks" % (
			s["OVER_COST_COUNT"], record[s["OVER_W_INSERT_TICKS"]], record[s["OVER_W_COPY_TICKS"]]))

	for line in fails:
		print("FAIL " + line)
	print("over: failed" if fails else "over: passed")
	return 1 if fails else 0


if __name__ == "__main__":
	sys.exit(main(sys.argv[1:]))
