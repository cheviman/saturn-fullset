# Name:         cue_colors.py
# Description:  libmic3d's depth cue from a table of colours (#1141). Runs cue_colors.c's discs, one CPU, split,
#               render_meshes_xform and split with a texture's pieces set, and checks that the command lists they leave in VDP1 VRAM are the same,
#               that the slave did work in all but the first, and, from cue_colors.h alone and mic3d.h's arithmetic, each
#               face's words: the table's colour of its row and level with no Gouraud bit, its face left out when the
#               entry is 0000H, a textured face as the mesh has it, the Gouraud cue back after it, and the floors cut by
#               the near plane (B's quads all left out), and two textured faces with Gouraud cut by the near plane and past
#               the guard, each quad with its table of the pool and the same as with no render flag. With --control it runs the disc linked with a copy of
#               libmic3d's shade.c that gives every face the first row, which must fail the check.
#
#               --costs prints what a face costs the master with each cue, cue_costs.c's report.
#
#                   py sdk/tests/mic3d/cue_colors.py <build> [--control | --costs] [emulator options]
# Version:      0.1.0
# Created:      28-12-2026
# Author:       Sebastian Toyos

import argparse
import os
import pathlib
import sys

sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import chipcheck
import face_shade
import framecheck
import projection

HERE = pathlib.Path(__file__).resolve().parent
FRAMES = 1380
COSTS = "mic3d_cue_costs"
# cue_costs.c's report in VDP1 VRAM and its modes, and the faces each frame draws.
COSTS_VRAM = 0x1A000
COSTS_MAGIC = 0x1141
COSTS_MODES = ("no render flag", "Gouraud cue, even", "Gouraud cue, shift", "lit flat, one level",
	"colour table, even", "colour table, shift")
COSTS_FACES = 4 * 210
ONE = face_shade.FIX16_ONE
DISCS = ("mic3d_cue_colors", "mic3d_cue_colors_two_cpus", "mic3d_cue_colors_batch", "mic3d_cue_colors_pieces")
CONTROL = "mic3d_cue_colors_control"
# A command table's words the list is compared by: all of it but its last one (CMDGRDA is at 1CH, the end at 1EH).
WORDS = 15


def run_disc(args, build, disc, out):
	run = framecheck.resolve_run(args)
	out.mkdir(parents=True, exist_ok=True)
	code, _, stderr = framecheck.run_emulator(run, str(build / (disc + ".cue")), FRAMES, out / "frame.png", None,
		out / "dump", extra_args=[])
	if code not in (0, 1):
		print("cue_colors: %s on %s, exit %d\n%s" % (run.kind, disc, code, stderr))
		sys.exit(2)
	return chipcheck.read_dump("cue_colors", out, stderr)["vdp1-vram"]


def commands(vram):
	"""The list's drawing commands from libmic3d's first table on, each its words, in the order the VDP1 reads them."""
	walked, broken = chipcheck.walk_list(vram)
	if broken:
		raise SystemExit("cue_colors: VDP1 list: %s" % broken)
	return [tuple(int.from_bytes(vram[t * 32 + 2 * w:t * 32 + 2 * w + 2], "big") for w in range(WORDS))
		for t, drawn in walked if drawn and t >= projection.FIRST_TABLE]


def scene_depth(s, near, far, count):
	d = dict(s)
	d.update({"CUE_NEAR": near, "CUE_FAR": far, "CUE_COUNT": count, "CUE_VRAM": s["CUE_VRAM"]})
	return face_shade.Depth(d)


def table_entry(s, row, level):
	if level == (1 << s["LEVELS_LOG2"]) - 1 or (row == s["HOLE_ROW"] and level >= s["HOLE_LEVEL"]):
		return 0
	return 0x8000 | (row << 8) | level


def expected(s):
	"""Face i's words, or None for one left out."""
	levels = 1 << s["LEVELS_LOG2"]
	even = scene_depth(s, s["EVEN_NEAR"], s["EVEN_FAR"], levels)
	gouraud = scene_depth(s, s["CUE_NEAR"], s["CUE_FAR"], s["CUE_COUNT"])
	out = []
	for i in range(s["MESHES"] * s["MESH_FACES"]):
		mesh = i // s["MESH_FACES"]
		z = -(s["DEPTH_FIRST"] + s["DEPTH_STEP"] * i) * ONE
		row = i % s["GRID_ROWS_USED"]
		key = even.key(z)
		ctrl, pmod, colr, grda = s["CTRL_POLYGON"], s["PMOD"], s["COLOR"] | i, None
		if mesh >= s["MESH_GOURAUD_FIRST"]:
			pmod |= s["PMOD_GOURAUD"]
			grda = gouraud.grda(key)
		elif i == s["FACE_TEXTURED"]:
			ctrl, pmod, colr = s["CTRL_SPRITE"], s["PMOD_TEXTURE"], 0
		else:
			if mesh >= s["MESH_SHIFT_FIRST"]:
				k0 = even.key(-s["SHIFT_NEAR"] * ONE)
				shift = s["SHIFT_RANGE_LOG2"] - s["LEVELS_LOG2"]
				over = key - k0
				level = 0 if over <= 0 else min(over << -shift if shift < 0 else over >> shift, levels - 1)
			else:
				level = even.level(key)
			colr = table_entry(s, row, level)
		centre = (s["GRID_LEFT"] + s["GRID_DX"] * (i % s["GRID_COLUMNS"]),
			s["GRID_TOP"] + s["GRID_DY"] * (i // s["GRID_COLUMNS"]))
		out.append(None if colr == 0 and i != s["FACE_TEXTURED"] else
			{"centre": centre, "CTRL": ctrl, "PMOD": pmod | projection.PMOD_PRECLIP_DISABLE, "COLR": colr,
			"GRDA": grda})
	return out


def is_floor(s, colr):
	return colr >> 8 in (0x80 | s["FLOOR_A_ROW"], 0x80 | s["FLOOR_B_ROW"])


def check_cuts(s, cuts, vram):
	"""The textured faces with Gouraud: cuts holds, for each, its quads of both draws, with the table's cue and with no
	render flag. Each quad's table is one of the pool's, and every quad, its table's entries for its address and its
	link aside, is in the list an even number of times."""
	fails, oks = [], []
	first = s["POOL_VRAM"] >> 3
	for name, quads in cuts.items():
		if not quads:
			fails.append("FAIL the textured face cut %s has no quad in the list" % name)
			continue
		times = {}
		for c in quads:
			grda = c[14]
			if not first <= grda < first + s["POOL_COUNT"]:
				fails.append("FAIL the textured face cut %s: CMDGRDA 0x%04X is not one of the pool's" % (name, grda))
				continue
			table = vram[grda * 8:grda * 8 + 8]
			key = (c[0] & ~projection.CTRL_JP_MASK,) + c[2:14] + (table,)
			times[key] = times.get(key, 0) + 1
		odd = sum(1 for n in times.values() if n % 2)
		if odd:
			fails.append("FAIL the textured face cut %s: %d quads differ from the draw with no render flag" % (name, odd))
		else:
			oks.append("ok   the textured face cut %s: %d quads, as with no render flag" % (name, len(quads)))
	return fails, oks


def check(s, lst, vram):
	fails, oks = [], []
	cuts = {"by the near plane": [], "by the guard": []}
	textures = {s["CUT_NEAR_TEXTURE_VRAM"] >> 3: "by the near plane", s["CUT_GUARD_TEXTURE_VRAM"] >> 3: "by the guard"}
	faces = expected(s)
	found = [[] for _ in faces]
	floor_a, floor_b = [], []
	words = {"CTRL": 0, "PMOD": 2, "COLR": 3, "GRDA": 14}
	for c in lst:
		colr = c[words["COLR"]]
		if c[words["PMOD"]] & s["PMOD_GOURAUD"] and c[4] in textures:
			cuts[textures[c[4]]].append(c)
			continue
		if is_floor(s, colr):
			(floor_a if colr >> 8 == 0x80 | s["FLOOR_A_ROW"] else floor_b).append(c)
			continue
		v = [(c[6 + 2 * k], c[7 + 2 * k]) for k in range(4)]
		v = [tuple(x - 0x10000 if x & 0x8000 else x for x in p) for p in v]
		mx, my = sum(p[0] for p in v) / 4, sum(p[1] for p in v) / 4
		near = [i for i in range(len(faces)) if abs(s["GRID_LEFT"] + s["GRID_DX"] * (i % s["GRID_COLUMNS"]) - mx) <= 12
			and abs(s["GRID_TOP"] + s["GRID_DY"] * (i // s["GRID_COLUMNS"]) - my) <= 12]
		if len(near) != 1:
			fails.append("FAIL a command at (%.1f, %.1f), CMDCOLR 0x%04X, is no face" % (mx, my, colr))
			continue
		found[near[0]].append(c)
	left_out = 0
	for i, (face, got) in enumerate(zip(faces, found)):
		if face is None:
			left_out += 1
			if got:
				fails.append("FAIL face %d: in the list, CMDCOLR 0x%04X, and its entry is 0000H" % (i, got[0][3]))
			continue
		if len(got) != 1:
			fails.append("FAIL face %d is in the list %d times" % (i, len(got)))
			continue
		bad = []
		for field, at in words.items():
			value = face[field]
			if value is None:
				continue
			mask = 0xFFFF & ~(projection.CTRL_JP_MASK if field == "CTRL" else 0)
			if got[0][at] & mask != value & mask:
				bad.append("CMD%s 0x%04X, expected 0x%04X" % (field, got[0][at] & mask, value & mask))
		if bad:
			fails.append("FAIL face %d: %s" % (i, "; ".join(bad)))
	if not fails:
		oks.append("ok   %d faces drawn, %d left out" % (len(faces) - left_out, left_out))
	if not floor_a:
		fails.append("FAIL floor A, cut by the near plane, has no quad in the list")
	for c in floor_a:
		if c[2] & s["PMOD_GOURAUD"] or c[3] == 0:
			fails.append("FAIL floor A's quad: CMDPMOD 0x%04X, CMDCOLR 0x%04X" % (c[2], c[3]))
	if floor_b:
		fails.append("FAIL floor B is past the cue and has %d quads in the list" % len(floor_b))
	oks.append("ok   floor A: %d quads, CMDCOLR %s; floor B left out" % (len(floor_a),
		" ".join(sorted("0x%04X" % c[3] for c in floor_a))))
	cut_fails, cut_oks = check_cuts(s, cuts, vram)
	return fails + cut_fails, oks + cut_oks


def costs(args, discs, out):
	vram = run_disc(args, discs, COSTS, out / "costs")
	if int.from_bytes(vram[COSTS_VRAM:COSTS_VRAM + 2], "big") != COSTS_MAGIC:
		print("cue_colors: %s wrote no report" % COSTS)
		return 1
	none = None
	for i, name in enumerate(COSTS_MODES):
		at = COSTS_VRAM + 2 + 4 * i
		cycles = int.from_bytes(vram[at:at + 4], "big")
		if cycles == 0:
			continue
		none = cycles if none is None else none
		print("%-22s %7d cycles a frame, %6.1f a face, %+6.1f over no render flag" % (name, cycles,
			cycles / COSTS_FACES, (cycles - none) / COSTS_FACES))
	return 0


def main(argv):
	parser = argparse.ArgumentParser(description="Check libmic3d's depth cue from a table of colours (#1141).")
	parser.add_argument("build", help="the sdk's build folder")
	parser.add_argument("--control", action="store_true", help="run the control, which must fail")
	parser.add_argument("--costs", action="store_true", help="print what a face costs the master with each cue")
	chipcheck.add_emulator_args(parser)
	parser.add_argument("--out", help="output folder (default: <build>/tests/mic3d/cue_colors[_control])")
	args = parser.parse_args(argv)

	s = chipcheck.read_scene(str(HERE / "cue_colors.h"))
	discs = pathlib.Path(args.build) / "tests" / "mic3d"
	out = pathlib.Path(args.out) if args.out else discs / ("cue_colors_control" if args.control else "cue_colors")

	if args.costs:
		return costs(args, discs, out)

	if args.control:
		vram = run_disc(args, discs, CONTROL, out / "control")
		fails, _ = check(s, commands(vram), vram)
		for line in fails[:8]:
			print("       " + line)
		print("cue_colors: the control failed as it must (%d places)" % len(fails) if fails else
			"cue_colors: FAIL the control passes the check")
		return 0 if fails else 1

	fails = []
	lists = {}
	for disc in DISCS:
		vram = run_disc(args, discs, disc, out / disc)
		lists[disc] = commands(vram)
		at = s["TICKS_VRAM"]
		ticks = int.from_bytes(vram[at:at + 4], "big")
		print("%s: %d commands, slave ticks %d" % (disc, len(lists[disc]), ticks))
		if (ticks == 0) != (disc == DISCS[0]):
			fails.append("FAIL %s: the slave's ticks are %d" % (disc, ticks))
		f, oks = check(s, lists[disc], vram)
		fails += ["%s: %s" % (disc, line) for line in f]
		for line in oks:
			print(line)
	for disc in DISCS[1:]:
		a, b = lists[DISCS[0]], lists[disc]
		differ = [i for i, (x, y) in enumerate(zip(a, b)) if x != y]
		if len(a) != len(b) or differ:
			fails.append("FAIL %s: %d commands against %d on one CPU, first different %s" % (disc, len(b), len(a),
				differ[:1]))
		else:
			print("ok   %s: the same %d commands as on one CPU" % (disc, len(b)))
	for line in fails[:12]:
		print(line)
	if len(fails) > 12:
		print("FAIL ... %d places in all" % len(fails))
	print("cue_colors: failed" if fails else "cue_colors: passed")
	return 1 if fails else 0


if __name__ == "__main__":
	sys.exit(main(sys.argv[1:]))
