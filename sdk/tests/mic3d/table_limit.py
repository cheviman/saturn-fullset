# Name:         table_limit.py
# Description:  The command table limit's test (#372). For each row of table_limit.h's scene_limit_cases, or the one
#               --case picks, works out from the region's size the most commands libmic3d's list has room for, runs
#               the row's disc and checks: with as many as fit, that the first texture, right after the last table,
#               is byte for byte as the program put it, that the list is the preamble, every command and the end, and
#               every command's table and dots in the frame; with one more, that the program stopped on the assert
#               that names the limit, and that the texture and the tables are as they were before it. --control
#               checks a row that fits as one that doesn't, and the other way around, and each must fail naming it.
#
#                   py sdk/tests/mic3d/table_limit.py <build>/tests/mic3d [--case N] [--control] [emulator options]
# Version:      0.1.1
# Created:      30-11-2026
# Modified:     16-12-2026 (0.1.1: frames counted from power on with the console drive's boot, #832),
#               30-11-2026
# Author:       Sebastian Toyos

import argparse
import json
import os
import pathlib
import sys

sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
import chipcheck
import projection

# The frames mic3d.py runs.
FRAMES = 1080
# libmic3d's 352x224 (table_limit.c's mode).
WIDTH, HEIGHT = 352, 224
# table_limit.h's scene_limit_cases columns.
CASE_TABLES, CASE_AFTER_INIT, CASE_COMMANDS = 0, 1, 2
# VDP1 User's Manual (ST-013-R3): a command table is 20H bytes, and the VDP1 reads them from address 0. Janus's
# region starts at table 1 (vdp1_vram_partitions_set keeps table 0), so a region of N holds tables 1 to N.
REGION_FIRST_TABLE = 1
# libmic3d's commands start at the table after its preamble (README, "libmic3d's test").
FIRST_TABLE = projection.FIRST_TABLE
POLYGON, NORMAL_SPRITE = 0x4, 0x0
WORD = 2
CHANNEL = 0x1F
GREEN_SHIFT, BLUE_SHIFT = 5, 10
ASSERTION = "Assertion"


def limits(s, row):
	"""(The most commands that fit, the message of the assert one more must stop on): the fewer of what the
	program's region holds after the preamble and what libmic3d's work area does."""
	tables = row[CASE_TABLES] if row[CASE_TABLES] != s["REGION_DEFAULT"] else s["DEFAULT_TABLES"]
	region = REGION_FIRST_TABLE + tables - FIRST_TABLE
	workarea = s["WORKAREA_COUNT"] - 1
	if region <= workarea:
		return region, "vdp1_vram_partitions_set's %d command tables hold %d commands, %d asked" % (
			tables, region, region + 1)
	return workarea, "CONFIG_MIC3D_CMDT_COUNT %d holds %d commands, %d asked" % (
		s["WORKAREA_COUNT"], workarea, workarea + 1)


def texture_bytes(s):
	return b"".join((s["TEXTURE_WORD"] + i).to_bytes(WORD, "big")
		for i in range(s["TEXTURE_WIDTH"] * s["TEXTURE_HEIGHT"]))


def expected_frame(s, count):
	"""The frame: the back colour, a polygon a command but the last, and the texture for the last one."""
	def rgb(word):
		# chipcheck.write_png takes channels of 5 bits.
		return tuple((word >> shift) & CHANNEL for shift in (0, GREEN_SHIFT, BLUE_SHIFT))
	rows = [[rgb(s["BACK_COLOR"])] * WIDTH for _ in range(HEIGHT)]
	for i in range(count - 1):
		x0, y0 = cell(s, i)
		for y in range(y0, y0 + s["POLYGON_SIDE"]):
			for x in range(x0, x0 + s["POLYGON_SIDE"]):
				rows[y][x] = rgb(i + s["COLOR_FIRST"])
	for v in range(s["TEXTURE_HEIGHT"]):
		for u in range(s["TEXTURE_WIDTH"]):
			rows[s["TEXTURE_Y"] + v][s["TEXTURE_X"] + u] = rgb(s["TEXTURE_WORD"] + v * s["TEXTURE_WIDTH"] + u)
	return rows


def cell(s, i):
	return (i % s["CELL_COLUMNS"]) * s["CELL"], (i // s["CELL_COLUMNS"]) * s["CELL"]


def check_list(s, vram, count, texture_at):
	"""The list, from table 0, and each command's table. Returns FAIL lines."""
	fails = []
	walked, broken = chipcheck.walk_list(vram)
	got = [t for t, _ in walked]
	# One sort list for all: the last command inserted is read first (sort.c, README).
	want = ([projection.TABLE_SYSTEM_CLIP, projection.TABLE_LOCAL, projection.TABLE_SUBR]
		+ [FIRST_TABLE + i for i in range(count - 1, -1, -1)] + [projection.TABLE_END])
	if broken or got != want:
		at = next((k for k, (g, w) in enumerate(zip(got, want)) if g != w), min(len(got), len(want)))
		fails.append("FAIL VDP1 list: %d tables read, %d expected, the first that differs the %dth%s" % (
			len(got), len(want), at, (": " + broken) if broken else ""))
	bad = []
	for i in range(count):
		t = FIRST_TABLE + i
		comm = chipcheck.table_word(vram, t, "CTRL") & 0xF
		x, y = chipcheck.table_sword(vram, t, "XA"), chipcheck.table_sword(vram, t, "YA")
		if i < count - 1:
			x0, y0 = cell(s, i)
			ok = (comm == POLYGON and chipcheck.table_word(vram, t, "COLR") == 0x8000 | (i + s["COLOR_FIRST"])
				and (x, y) == (x0 - WIDTH // 2, y0 - HEIGHT // 2))
		else:
			ok = (comm == NORMAL_SPRITE
				and chipcheck.table_word(vram, t, "SRCA") == texture_at // projection.ADDRESS_UNIT
				and (x, y) == (s["TEXTURE_X"] - WIDTH // 2, s["TEXTURE_Y"] - HEIGHT // 2))
		if not ok:
			bad.append(t)
	if bad:
		fails.append("FAIL VDP1 tables: %d of %d aren't the program's commands, the first table %d" % (
			len(bad), count, bad[0]))
	if not fails:
		print("ok   VDP1 list: the preamble, %d commands in tables %d to %d, and the end" % (
			count, FIRST_TABLE, FIRST_TABLE + count - 1))
	return fails


def run_case(args, s, case, build, out, control=False):
	"""Returns (the FAIL lines, the text one of them must hold when control swaps what is asked)."""
	row = s["limit_cases"][case * s["LIMIT_CASE_FIELDS"]:(case + 1) * s["LIMIT_CASE_FIELDS"]]
	fit, message = limits(s, row)
	count = row[CASE_COMMANDS]
	if count not in (fit, fit + 1):
		sys.exit("table_limit: case %d inserts %d commands, neither the most that fit, %d, nor one more" % (
			case, count, fit))
	tables = row[CASE_TABLES] if row[CASE_TABLES] != s["REGION_DEFAULT"] else s["DEFAULT_TABLES"]
	texture_at = (REGION_FIRST_TABLE + tables) * projection.TABLE_SIZE
	stops = (count > fit) != control
	print("case %d: %d command tables%s (1 to %d), the texture at 0x%05X, %d commands: %s" % (case, tables,
		"" if row[CASE_TABLES] == s["REGION_DEFAULT"] else ", the program's, set %s mic3d_init" % (
			"after" if row[CASE_AFTER_INIT] else "before"),
		tables, texture_at, count, "libmic3d must stop" if stops else "all must be drawn"))
	out.mkdir(parents=True, exist_ok=True)
	if stops:
		# The frame is dbgio's assert screen: framecheck.py needs a region, and this one takes any colour.
		expected = {"frames": FRAMES, "regions": [{"name": "frame: any", "x": 0, "y": 0, "w": 1, "h": 1,
			"allowed": [[r, g, b] for r in range(32) for g in range(32) for b in range(32)]}]}
	else:
		chipcheck.write_png(out / "expected.png", expected_frame(s, count))
		expected = {"frames": FRAMES, "png": "expected.png"}
	(out / "expected.json").write_text(json.dumps(expected))
	_, fails, stderr = chipcheck.run_frame("table_limit", args, str(build / ("mic3d_table_limit%d.cue" % case)), out)
	dump = chipcheck.read_dump("table_limit", out, stderr)
	vram = dump["vdp1-vram"]

	_, lines = chipcheck.compare_memory(dump, [{"name": "VDP1 VRAM first texture", "space": "vdp1-vram",
		"offset": texture_at, "expected": texture_bytes(s), "mask": b"\xff" * len(texture_bytes(s))}])
	fails += lines
	screen = "".join("".join(line.split()) for line in chipcheck.dbgio_text(dump["vdp2-vram"]))
	if stops:
		if message.replace(" ", "") in screen:
			print("ok   libmic3d stopped on its assert: %s" % message)
		else:
			fails.append('FAIL no assert naming the limit: expected "%s"' % message)
			print(fails[-1])
	else:
		lines = check_list(s, vram, count, texture_at)
		if ASSERTION in screen:
			lines.append("FAIL assertion on the screen: %s" % screen)
		for line in lines:
			print(line)
		fails += lines
	return fails, ("no assert naming the limit" if stops else "assertion on the screen")


def main(argv):
	parser = argparse.ArgumentParser(description="The command table limit's test (#372).")
	parser.add_argument("build", help="the folder with the discs (build/<sdk>/tests/mic3d)")
	parser.add_argument("--case", type=int, default=None, help="the row of scene_limit_cases (default: all)")
	parser.add_argument("--control", action="store_true",
		help="ask each row for the other row's result; each must fail naming what is missing")
	parser.add_argument("--out", default=None)
	chipcheck.add_emulator_args(parser)
	args = parser.parse_args(argv)

	s = chipcheck.read_scene(str(pathlib.Path(__file__).resolve().parent / "table_limit.h"))
	build = pathlib.Path(args.build)
	out = pathlib.Path(args.out) if args.out else build / "table_limit_out"
	cases = range(len(s["limit_cases"]) // s["LIMIT_CASE_FIELDS"]) if args.case is None else [args.case]
	bad = 0
	for case in cases:
		fails, must_name = run_case(args, s, case, build, out / ("case%d" % case), args.control)
		if args.control:
			if any(must_name in line for line in fails):
				print("control: case %d failed as it must, naming: %s" % (case, must_name))
			else:
				print("control: case %d: no FAIL line names: %s" % (case, must_name))
				bad += 1
		elif fails:
			bad += 1
	print("table_limit: %d of %d cases fail%s" % (bad, len(cases), " as a control" if args.control else "") if bad
		else "table_limit: passed")
	return 1 if bad else 0


if __name__ == "__main__":
	sys.exit(main(sys.argv[1:]))
