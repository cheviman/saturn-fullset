"""
Name:         rotmap.py
Description:  Checks libgame2d's rotation map (#720) on rotmap.c's discs: each dot worked out apart, not read from a
              frame of ours: the checker on RBG0 by rotation_plane.h's formula (sdk/tests/rotation/rotation_rules.py's
              matrix and plane point, the table's fields cut to Figure 6.2's bits), the band's colour on the top
              lines, the back colour where RBG0 is transparent; dots nearer a block's edge than the formula's error
              aren't judged. The native's --vdp2-reads must name no screen left without its reads. The controls:
              game2d_rotmap_reads (VRAM-B1 marked RBG0's) must be reported by --vdp2-reads, game2d_rotmap_turn (2
              degrees more) must fail the frame. game2d_rotmap_hide and _hide_field stop drawing the map: their frame
              must have the band and the back colour, no RBG0. game2d_rotmap_far and _far_floor drift past 8192 dots by
              whole maps (#862): their frame must be the formula's and, dot by dot, the one of the disc that stays.
              The game2d_rotmap_out discs pass the map's sides (#857): transparent past them, the back colour must show
              there (both syncs, a floor, a 2048 x 2048 map), with no RBG0 at all when the point drifts far; the
              control game2d_rotmap_out_repeat repeats and must fail that; and game2d_rotmap_out_back, transparent
              and then repeating again, must end as the control.
Version:      0.3.0
Created:      12-12-2026
Modified:     22-12-2026 (0.3.0: the map transparent past its sides, #857),
              21-12-2026 (0.2.0: the point past 8192 dots, #862),
              16-12-2026 (0.1.1: frames counted from power on with the console drive's boot, #832),
              12-12-2026
Author:       Sebastian Toyos

    py -3.14t sdk/tests/game2d/rotmap.py <build of the sdk>/tests/game2d [--out DIR] [the emulator's options]
"""

import argparse
import pathlib
import sys

HERE = pathlib.Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent))
sys.path.insert(0, str(HERE.parent / "rotation"))
sys.path.insert(0, str(HERE))
import framecheck
import make_rotmap_assets as assets
import rotation_rules as rules

FRAMES = 1580  # frames to run before the frame is written
CHANNEL_SHIFT = 3  # 8-bit channel to the VDP2's 5-bit
READS_FRAMES = 60  # the last frames whose --vdp2-reads lines are judged

SCREEN_W = 320  # the frame's width
SCREEN_H = 224  # the frame's height
CENTRE_X = 160  # the screen's centre, libgame2d's view point
CENTRE_Y = 112  # the screen's centre, libgame2d's view point
BACK = (2, 4, 6)  # rotmap.c's back colour, 5-bit

VIEW_X = 256  # the map dot at the screen's centre, x
VIEW_Y = 256  # the map dot at the screen's centre, y
ANGLE = 65536 // 12  # the map's turn, 30 degrees, clockwise on the screen
ANGLE_MORE = 65536 * 2 // 360  # the turn control's extra angle: 2 degrees
SCALE = 384  # the view's scale: the map at 1.5 times its size
SCALE_ONE = 256  # libgame2d's GAME_SCALE_ONE

FLOOR_X = 256  # the map point under the eye, x
FLOOR_Y = 256  # the map point under the eye, y
FLOOR_HEADING = 65536 // 8  # the floor's heading
FLOOR_HEIGHT = 24  # the eye's height over the floor, map dots
FLOOR_HORIZON = 80  # the floor's horizon line
FLOOR_FOCAL = 160  # libgame2d's GAME_FLOOR_FOCAL

OVR_512_SIDE = 512  # the area RxOVR 11B cuts at
OUT_INSET = 64  # the OUTSIDE discs' point, inside the map's bottom-right corner; their scale is SCALE_ONE

MIN_JUDGED = 5000  # fewer judged RBG0 dots than this fails: the check would prove nothing

# The discs whose frame must be another's: the point drifted by whole maps (#862), and transparent then repeating
# again (#857).
SAME = {"game2d_rotmap_far": "game2d_rotmap", "game2d_rotmap_far_floor": "game2d_rotmap_floor",
	"game2d_rotmap_out_back": "game2d_rotmap_out_repeat"}

# The discs that pass the map's sides (#857): (the map's side, whether it is transparent past it).
OUTSIDE = {
	"game2d_rotmap_out": (assets.CHECKER_SIDE, True),
	"game2d_rotmap_out_field": (assets.CHECKER_SIDE, True),
	"game2d_rotmap_out_floor": (assets.CHECKER_SIDE, True),
	"game2d_rotmap_out_big": (assets.CHECKER_BIG_SIDE, True),
	"game2d_rotmap_out_back": (assets.CHECKER_SIDE, False),
	# The control's model is the transparent one: its repeats must fail it.
	"game2d_rotmap_out_repeat": (assets.CHECKER_SIDE, True),
}

# (name, kind, control): the model always uses ANGLE, angle_more is documentation only
DISCS = [
	("game2d_rotmap", "view", None),
	("game2d_rotmap_field", "view", None),
	("game2d_rotmap_floor", "floor", None),
	("game2d_rotmap_far", "view", None),
	("game2d_rotmap_far_floor", "floor", None),
	("game2d_rotmap_reads", "view", "reads"),
	("game2d_rotmap_turn", "view", "frame"),
	("game2d_rotmap_hide", "hidden", None),
	("game2d_rotmap_hide_field", "hidden", None),
	("game2d_rotmap_out", "view", None),
	("game2d_rotmap_out_field", "view", None),
	("game2d_rotmap_out_floor", "floor", None),
	("game2d_rotmap_out_big", "view", None),
	("game2d_rotmap_out_far", "hidden", None),
	("game2d_rotmap_out_repeat", "view", "outside"),
	("game2d_rotmap_out_back", "view", "same"),
]


def five(rgb8):
	"""8-bit colour to the 5-bit the map holds."""
	return tuple(c >> CHANNEL_SHIFT for c in rgb8)


def cut(f):
	"""Cut each field to Figure 6.2's bits, as the table holds it."""
	for name, off, mask in rules.FIELDS:
		word = rules._field(f[name], mask)
		f[name] = (word & mask) / rules.ONE if name == "KAst" else rules._signed(word, mask) / rules.ONE
	return f


def view_fields(view_x=VIEW_X, view_y=VIEW_Y, scale=SCALE):
	"""The view's table fields, cut as the hardware would hold them."""
	m = rules.matrix(0, 0, (-ANGLE) & 0xFFFF)
	f = {"Xst": 0.0, "Yst": 0.0, "Zst": 0.0, "dXst": 0.0, "dYst": 1.0, "dX": 1.0, "dY": 0.0,
		"A": m[0], "B": m[1], "C": m[2], "D": m[3], "E": m[4], "F": m[5],
		"Mx": float(view_x - CENTRE_X), "My": float(view_y - CENTRE_Y),
		"kx": SCALE_ONE / scale, "ky": SCALE_ONE / scale, "KAst": 0.0, "dKAst": 0.0, "dKAx": 0.0}
	cut(f)
	f.update(Px=CENTRE_X, Py=CENTRE_Y, Pz=0, Cx=CENTRE_X, Cy=CENTRE_Y, Cz=0)
	return f


def floor_fields():
	"""The floor's table fields, cut as the hardware would hold them."""
	m = rules.matrix((-rules.TURN // 4) & 0xFFFF, 0, FLOOR_HEADING)
	f = {"Xst": 0.0, "Yst": 0.0, "Zst": 0.0, "dXst": 0.0, "dYst": 1.0, "dX": 1.0, "dY": 0.0,
		"A": m[0], "B": m[1], "C": m[2], "D": m[3], "E": m[4], "F": m[5],
		"Mx": float(FLOOR_X - CENTRE_X), "My": float(FLOOR_Y - FLOOR_HORIZON),
		"kx": 1.0, "ky": 1.0, "KAst": 0.0, "dKAst": 0.0, "dKAx": 0.0}
	cut(f)
	f.update(Px=CENTRE_X, Py=FLOOR_HORIZON, Pz=-FLOOR_FOCAL, Cx=CENTRE_X, Cy=FLOOR_HORIZON, Cz=-FLOOR_FOCAL)
	return f


def floor_k(V):
	"""The floor's K for a line, cut to the table's bits."""
	w = rules._field(FLOOR_HEIGHT / (V - FLOOR_HORIZON), rules.COEF_K_MASK)
	return rules._signed(w, rules.COEF_K_MASK) / rules.ONE


def expected(kind, f, H, V, side=assets.CHECKER_SIDE, clear=False):
	"""What a map of side dots must put at (H, V), transparent past it when clear; None when the dot isn't judged."""
	if V < assets.BAND_LINES:
		return ("band", five(assets.BAND), 0)
	if kind == "hidden" or (kind == "floor" and V <= FLOOR_HORIZON):
		return ("back", BACK, 0)
	k = floor_k(V) if kind == "floor" else f["kx"]
	X, Y, err = rules._plane_point(f, k, k, H, V)
	if rules._edge_distance(X, assets.BLOCK) <= err or rules._edge_distance(Y, assets.BLOCK) <= err:
		return None
	# //? RxOVR 11B's area: 0 <= X < 512 (4.10, p. 115), but the register's description (p. 81) says <= 512, and the
	# //? native follows that one: a dot whose X or Y is past 512 by less than 1 isn't judged until a console says.
	if (clear and side == OVR_512_SIDE and max(X, Y) >= side - err and max(X, Y) < side + 1 + err
			and min(X, Y) > -err):
		return None
	if clear and not (0 <= X < side and 0 <= Y < side):
		return ("back", BACK, 0)
	bx = int(X // assets.BLOCK) % (side // assets.BLOCK)
	by = int(Y // assets.BLOCK) % (side // assets.BLOCK)
	return ("rbg0", five(assets.block_colour(bx, by)), 0)


def check_frame(path, kind, outside=None):
	"""Judge every dot of the frame against the formula; outside is OUTSIDE's entry. Returns (faults, judged)."""
	side, clear = outside if outside is not None else (assets.CHECKER_SIDE, False)
	if kind == "floor":
		f = floor_fields()
	elif outside is not None:
		f = view_fields(side - OUT_INSET, side - OUT_INSET, SCALE_ONE)
	else:
		f = view_fields()
	w, h, rgba = framecheck.read_rgba(path)
	judged = {"band": 0, "back": 0, "rbg0": 0}
	differ = {}
	for V in range(h):
		for H in range(w):
			e = expected(kind, f, H, V, side, clear)
			if e is None:
				continue
			part, value, _ = e
			i = (V * w + H) * 4
			got = five((rgba[i], rgba[i + 1], rgba[i + 2]))
			judged[part] += 1
			if got != value:
				if part not in differ:
					differ[part] = [0, H, V, got, value]
				differ[part][0] += 1
	faults = []
	for part in ("band", "back", "rbg0"):
		if part in differ:
			n, H, V, got, value = differ[part]
			faults.append("%s: %d dots differ; first at (%d, %d): frame (%d, %d, %d), expected (%d, %d, %d)"
				% (part, n, H, V, got[0], got[1], got[2], value[0], value[1], value[2]))
	if kind != "hidden" and judged["rbg0"] < MIN_JUDGED:
		faults.append("rbg0: only %d dots judged" % judged["rbg0"])
	return faults, judged


def left_out(reads_path):
	"""The --vdp2-reads lines of the last frames that name a screen left out."""
	if not reads_path.exists():
		return []
	lines = []
	for line in reads_path.read_text().splitlines():
		parts = line.split(None, 1)
		if len(parts) < 2:
			continue
		try:
			frame = int(parts[0])
		except ValueError:
			continue
		if frame >= FRAMES - READS_FRAMES and "left-out" in parts[1]:
			lines.append(line.strip())
	return lines


def main(argv=None):
	parser = argparse.ArgumentParser(description=__doc__)
	parser.add_argument("build", type=pathlib.Path, help="the build of the sdk")
	parser.add_argument("--out", type=pathlib.Path, default=None, help="where to write the frames")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args(argv)

	out_dir = args.out if args.out is not None else args.build / "rotmap.check"
	out_dir.mkdir(parents=True, exist_ok=True)
	run = framecheck.resolve_run(args)

	failed = 0
	for name, kind, control in DISCS:
		cue = args.build / (name + ".cue")
		if not cue.exists():
			print("FAIL %s: no disc %s" % (name, cue))
			failed += 1
			continue
		png = out_dir / (name + ".png")
		reads = out_dir / (name + ".reads.txt")
		if reads.exists():
			reads.unlink()
		extra = ["--vdp2-reads", str(reads)] if run.kind == "native" else None
		code, lines, stderr = framecheck.run_emulator(run, cue, FRAMES, png, extra_args=extra)
		if code != 0:
			print("FAIL %s: the emulator ended with %d: %s" % (name, code, stderr[-300:]))
			failed += 1
			continue
		faults, judged = check_frame(png, kind, OUTSIDE.get(name))
		if name in SAME:
			if framecheck.read_rgba(png) != framecheck.read_rgba(out_dir / (SAME[name] + ".png")):
				faults.append("the frame isn't %s's" % SAME[name])
		gaps = left_out(reads) if run.kind == "native" else []
		if control is None:
			if not faults and not gaps:
				if kind == "hidden":
					print("ok %s: no RBG0 on the screen (%d back dots), no screen left without its reads"
						% (name, judged["back"]))
				else:
					print("ok %s: every judged dot as the formula makes it (%d RBG0 dots), no screen left without its reads"
						% (name, judged["rbg0"]))
			else:
				for fault in faults:
					print("FAIL %s: %s" % (name, fault))
				for gap in gaps[:3]:
					print("FAIL %s: --vdp2-reads: %s" % (name, gap))
				failed += 1
		elif control == "same":
			if name in SAME and not [fault for fault in faults if fault.startswith("the frame isn't")]:
				print("ok %s: %s's frame" % (name, SAME[name]))
			else:
				print("FAIL %s: %s" % (name, faults[-1]))
				failed += 1
		elif control == "outside":
			caught = [fault for fault in faults if fault.startswith("back:")]
			if caught:
				print("ok %s: caught (%s)" % (name, caught[0]))
			else:
				print("FAIL %s: the control passed the frame" % name)
				failed += 1
		elif control == "reads":
			if gaps:
				print("ok %s: caught by --vdp2-reads (%s)" % (name, gaps[0]))
			elif run.kind != "native":
				print("ok %s: skipped, --vdp2-reads is the native's" % name)
			else:
				print("FAIL %s: --vdp2-reads named no screen" % name)
				failed += 1
		else:
			caught = [fault for fault in faults if fault.startswith("rbg0:")]
			if caught:
				print("ok %s: caught (%s)" % (name, caught[0]))
			else:
				print("FAIL %s: the control passed the frame" % name)
				failed += 1

	if failed:
		print("FAIL %d of %d" % (failed, len(DISCS)))
		return 1
	print("PASS")
	return 0


if __name__ == "__main__":
	sys.exit(main())