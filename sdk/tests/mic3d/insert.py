# Name:         insert.py
# Description:  render_cmdt_insert's test (#335). Reads insert.h's commands, works out from the VDP1 User's Manual
#               (ST-013-R3, Table 6.6, page 105, Figure 6.2, page 75, and 8.4, pages 152 to 155) the part of the
#               screen each one draws on, and from it what render_cmdt_insert must do with it: cull it when that is
#               all past one side, turn its pre-clipping off when it is all on the screen, and leave everything
#               else of a normal sprite, a scaled sprite or a line as the program has it; a command with four
#               vertices is turned as a face is (projection.py). Runs the disc and checks each command's whole
#               table in VDP1 VRAM, that no culled command is in the list, that light_gst_set's pool is untouched,
#               and the frame: each command's colours where the manual puts them, and nothing in the box the
#               misleading vertices point into. It knows a command in the list by its CMDCOLR, insert.h's own for
#               each.
#
#                   py sdk/tests/mic3d/insert.py <build>/tests/mic3d/mic3d_insert.cue [emulator options]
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

# As mic3d.py, its FRAMES.
FRAMES = 1080

# CMDCTRL's Comm bits (Table 8.3, page 145).
NORMAL_SPRITE, SCALED_SPRITE, DISTORTED_SPRITE, POLYGON, POLYLINE, LINE = 0, 1, 2, 4, 5, 6
SPRITES = (NORMAL_SPRITE, SCALED_SPRITE, DISTORTED_SPRITE)
FOUR_VERTICES = (DISTORTED_SPRITE, POLYGON, POLYLINE)
NAMES = {NORMAL_SPRITE: "normal sprite", SCALED_SPRITE: "scaled sprite", DISTORTED_SPRITE: "distorted sprite",
	POLYGON: "polygon", POLYLINE: "polyline", LINE: "line"}
CTRL_COMM = 0x000F
# A scaled sprite's zoom point, CMDCTRL bits 11-8 (6.1, page 73, Figure 6.1): the column's number (1 left, 2
# centre, 3 right) plus the row's (4 upper, 8 centre, 12 lower).
CTRL_ZOOM_SHIFT, CTRL_ZOOM_MASK = 8, 0xF
ZOOM_COLUMN_MASK, ZOOM_ROW_SHIFT = 3, 2
NEAR_END, CENTRE, FAR_END = 1, 2, 3

# insert.h's columns.
CTRL, COLR, GOURAUD, DRAWN, VERTICES = 0, 1, 2, 3, 4
CORNERS = 4
WORD_BYTES = 2
GST_TABLE_BYTES = 8

HALF_W, HALF_H = projection.SCREEN_WIDTH // 2, projection.SCREEN_HEIGHT // 2
# A region of one colour is this far inside the part it is in, so a scaled sprite's steps at its quarters'
# edges don't decide it, and at least REGION_MIN wide and high. A line is one dot across.
REGION_MARGIN = 2
REGION_MIN = 2


def span(zoom, at, size):
	"""Figure 6.2 (page 75): the side a sprite with a zoom point takes in one direction, from its first dot to its
	last, where zoom says which of its near end, centre and far end is at `at`. The fraction is dropped, as #273
	settled for the emulator."""
	if zoom == NEAR_END:
		return at, at + size
	if zoom == CENTRE:
		return at - size // 2, at + (size + 1) // 2
	if zoom == FAR_END:
		return at - size, at
	raise SystemExit("insert: a zoom point the manual prohibits (page 73)")


def drawn_box(s, command, zoom, v):
	"""The dots the command draws on, as (x of its character's left, its top, its right, its bottom); a scaled
	sprite given by two vertices may have its right to the left of its left, which turns it (7.5, page 121).
	Only the words Table 6.6 (page 105) gives the command are read."""
	(xa, ya), (xb, yb), (xc, yc), (xd, yd) = v
	if command == NORMAL_SPRITE:
		# 7.4: A is the character's upper left, and its size is CMDSIZE's.
		return xa, ya, xa + s["CHARACTER_WIDTH"] - 1, ya + s["CHARACTER_HEIGHT"] - 1
	if command == SCALED_SPRITE:
		if zoom == 0:
			return xa, ya, xc, yc
		x0, x1 = span(zoom & ZOOM_COLUMN_MASK, xa, xb)
		y0, y1 = span(zoom >> ZOOM_ROW_SHIFT, ya, yb)
		return x0, y0, x1, y1
	if command == LINE:
		return xa, ya, xb, yb
	# insert.h's commands with four vertices are rectangles, A their upper left and C their lower right.
	if not (xa == xd and xb == xc and ya == yb and yc == yd):
		raise SystemExit("insert: %s %s is not the rectangle A B C D this reads it as" % (NAMES[command], v))
	return xa, ya, xc, yc


def expected_commands(s):
	"""Each row of scene_commands with what must come of it: {"name", "colr", "command", "box", "drawn", "turned",
	"words": the whole table's words by field, CMDLINK and the jump mode left out}."""
	out = []
	rows = s["commands"]
	for n in range(len(rows) // s["COMMAND_FIELDS"]):
		row = rows[n * s["COMMAND_FIELDS"]:(n + 1) * s["COMMAND_FIELDS"]]
		command, zoom = row[CTRL] & CTRL_COMM, (row[CTRL] >> CTRL_ZOOM_SHIFT) & CTRL_ZOOM_MASK
		v = [tuple(row[VERTICES + 2 * k:VERTICES + 2 * k + 2]) for k in range(CORNERS)]
		name = "command %d (%s%s, CMDCOLR 0x%04X)" % (n, NAMES[command], ", zoom point %X" % zoom if zoom else "",
			row[COLR])
		box = drawn_box(s, command, zoom, v)
		# render.c's clip flags (_clip_flags_lrtb_calculate) of the box's corners: it is culled when all are
		# past one side, and its pre-clipping goes off when none is past any.
		sides = [(x < -HALF_W, x > HALF_W, y < -HALF_H, y > HALF_H)
			for x, y in ((box[0], box[1]), (box[2], box[1]), (box[2], box[3]), (box[0], box[3]))]
		drawn = not any(all(side[j] for side in sides) for j in range(len(sides[0])))
		if drawn != bool(row[DRAWN]):
			raise SystemExit("insert: insert.h says %s is %s, the manual's box %s says %s" % (name,
				"drawn" if row[DRAWN] else "culled", box, "drawn" if drawn else "culled"))
		inside = not any(any(side) for side in sides)
		ctrl, order = row[CTRL], list(range(CORNERS))
		if command in FOUR_VERTICES and not inside:
			order, ctrl = projection._orient(sides, ctrl)
		sprite = command in SPRITES
		pmod = s["SPRITE_PMOD"] if sprite else s["PLAIN_PMOD"]
		pmod |= s["GOURAUD_PMOD"] if row[GOURAUD] else 0
		pmod |= projection.PMOD_PRECLIP_DISABLE if inside else 0
		words = {"CTRL": ctrl, "PMOD": pmod, "COLR": row[COLR],
			"SRCA": s["CHARACTER_VRAM"] // projection.ADDRESS_UNIT if sprite else 0,
			"SIZE": (s["CHARACTER_WIDTH"] // 8) << 8 | s["CHARACTER_HEIGHT"] if sprite else 0,
			"GRDA": s["GST_VRAM"] // projection.ADDRESS_UNIT if row[GOURAUD] else 0}
		for letter, k in zip("ABCD", order):
			words["X" + letter], words["Y" + letter] = v[k]
		out.append({"name": name, "colr": row[COLR], "command": command, "box": box, "drawn": drawn,
			"turned": order != list(range(CORNERS)), "words": words})
	return out


def rgb555(word):
	return [(word >> (c * projection.CHANNEL_BITS)) & projection.CHANNEL_MASK for c in range(3)]


def on_screen(x0, y0, x1, y1):
	"""A box of local coordinates, its ends included, as what the screen shows of it: x, y, w, h, or None."""
	x0, x1 = max(min(x0, x1) + HALF_W, 0), min(max(x0, x1) + HALF_W, projection.SCREEN_WIDTH - 1)
	y0, y1 = max(min(y0, y1) + HALF_H, 0), min(max(y0, y1) + HALF_H, projection.SCREEN_HEIGHT - 1)
	return (x0, y0, x1 - x0 + 1, y1 - y0 + 1) if x1 >= x0 and y1 >= y0 else None


def half(first, last, far):
	"""One half of a side from its first dot to its last, which may be before it, less REGION_MARGIN at each end."""
	if first > last:
		first, last, far = last, first, not far
	middle = first + (last - first + 1) // 2
	if far:
		return middle + REGION_MARGIN, last - REGION_MARGIN
	return first + REGION_MARGIN, middle - 1 - REGION_MARGIN


def regions(s, commands):
	"""The frame's regions (framecheck.py): a sprite's quarters, as many as the screen shows, each in its colour;
	a polygon's inside; a line, and a polyline's side from B to C; and the box no command is in."""
	out = []
	for c in commands:
		if not c["drawn"]:
			continue
		x0, y0, x1, y1 = c["box"]
		thin = c["command"] in (LINE, POLYLINE)
		if c["command"] in SPRITES:
			found = [("quarter %d" % q, half(x0, x1, q % 2 == 1), half(y0, y1, q >= 2), colour)
				for q, colour in enumerate(s["quarters"])]
		elif c["command"] == POLYGON:
			found = [("inside", (x0 + REGION_MARGIN, x1 - REGION_MARGIN), (y0 + REGION_MARGIN, y1 - REGION_MARGIN),
				c["colr"])]
		elif c["command"] == POLYLINE:
			found = [("side B to C", (x1, x1), (y0, y1), c["colr"])]
		else:
			found = [("its dots", (x0, x1), (y0, y1), c["colr"])]
		shown = 0
		for what, (rx0, rx1), (ry0, ry1), colour in found:
			box = on_screen(rx0, ry0, rx1, ry1) if rx1 >= rx0 and ry1 >= ry0 else None
			if box is None or (not thin and min(box[2:]) < REGION_MIN):
				continue
			shown += 1
			out.append({"name": "frame: %s, %s" % (c["name"], what), "x": box[0], "y": box[1], "w": box[2],
				"h": box[3], "rgb555": rgb555(colour)})
		seen = on_screen(*c["box"])
		if not shown:
			# Only the normal sprite with one column on the screen: its dots show its character's right end.
			if c["command"] != NORMAL_SPRITE or seen[2] != 1:
				raise SystemExit("insert: %s shows %s of the screen and no region in it" % (c["name"], seen))
			for q, (ry0, ry1) in ((1, half(y0, y1, False)), (3, half(y0, y1, True))):
				box = on_screen(x1, ry0, x1, ry1)
				if box is not None:
					out.append({"name": "frame: %s, its last column, quarter %d" % (c["name"], q), "x": box[0],
						"y": box[1], "w": box[2], "h": box[3], "rgb555": rgb555(s["quarters"][q])})
	out.append({"name": "frame: the box the misleading vertices point into", "x": s["DECOY_X"] + HALF_W,
		"y": s["DECOY_Y"] + HALF_H, "w": s["DECOY_WIDTH"], "h": s["DECOY_HEIGHT"],
		"rgb555": rgb555(s["BACK_COLOR"])})
	return out


def check_overlaps(s, commands):
	"""No two drawn commands share a dot, nor does one with the box, so each region is one command's alone."""
	boxes = [(c["name"], on_screen(*c["box"])) for c in commands if c["drawn"]]
	boxes.append(("the box", (s["DECOY_X"] + HALF_W, s["DECOY_Y"] + HALF_H, s["DECOY_WIDTH"], s["DECOY_HEIGHT"])))
	for i, (name, a) in enumerate(boxes):
		for other, b in boxes[i + 1:]:
			if a[0] < b[0] + b[2] and b[0] < a[0] + a[2] and a[1] < b[1] + b[3] and b[1] < a[1] + a[3]:
				raise SystemExit("insert: %s and %s overlap on the screen" % (name, other))


def check_commands(vram, commands):
	"""Each command's whole table against what it must hold, but for the link and the jump mode, which are the
	sort's, and that the list holds no other. Returns FAIL lines."""
	walked, broken = chipcheck.walk_list(vram)
	fails = ["FAIL VDP1 list: %s" % broken] if broken else []
	tables = {}
	for t, _ in walked:
		if t >= projection.FIRST_TABLE:
			tables.setdefault(chipcheck.table_word(vram, t, "COLR"), []).append(t)
	for c in commands:
		found = tables.pop(c["colr"], [])
		if not c["drawn"]:
			if found:
				fails.append("FAIL %s is off the screen and is in the list, table %d" % (c["name"], found[0]))
			else:
				print("ok   %s: culled" % c["name"])
			continue
		if len(found) != 1:
			fails.append("FAIL %s draws on the screen and is in the list %d times" % (c["name"], len(found)))
			continue
		bad = []
		for field, value in c["words"].items():
			mask = 0xFFFF & ~(projection.CTRL_JP_MASK if field == "CTRL" else 0)
			got = chipcheck.table_word(vram, found[0], field)
			if got & mask != value & mask:
				bad.append("CMD%s 0x%04X, expected 0x%04X" % (field, got & mask, value & mask))
		if bad:
			fails.append("FAIL %s, table %d: %s" % (c["name"], found[0], "; ".join(bad)))
		else:
			print("ok   %s: table %d, %s%s" % (c["name"], found[0],
				"turned (a control)" if c["turned"] else "the program's",
				", pre-clipping off" if c["words"]["PMOD"] & projection.PMOD_PRECLIP_DISABLE else ""))
	for colr, found in tables.items():
		fails.append("FAIL VDP1 list: table %d, CMDCOLR 0x%04X, is no command of insert.h" % (found[0], colr))
	return fails


def main(argv):
	parser = argparse.ArgumentParser(description="Check what render_cmdt_insert does with the commands of insert.h.")
	parser.add_argument("cue", help="the disc image (.cue)")
	chipcheck.add_emulator_args(parser)
	parser.add_argument("--out", help="output directory (default: <disc folder>/<disc stem>.insert)")
	args = parser.parse_args(argv)

	here = pathlib.Path(__file__).resolve().parent
	s = chipcheck.read_scene(str(here / "insert.h"))
	commands = expected_commands(s)
	check_overlaps(s, commands)

	disc = pathlib.Path(args.cue)
	out = pathlib.Path(args.out) if args.out else disc.resolve().parent / (disc.stem + ".insert")
	out.mkdir(parents=True, exist_ok=True)
	(out / "expected.json").write_text(json.dumps({"frames": FRAMES, "regions": regions(s, commands)}, indent=1))
	code, _, stderr = chipcheck.run_frame("insert", args, str(disc), out)
	dump = chipcheck.read_dump("insert", out, stderr)

	fails = check_commands(dump["vdp1-vram"], commands)
	for line in fails:
		print(line)
	pool = s["POOL_FILL"].to_bytes(WORD_BYTES, "big") * (s["POOL_COUNT"] * GST_TABLE_BYTES // WORD_BYTES)
	failed, _ = chipcheck.compare_memory(dump, [
		{"name": "VDP1 VRAM light_gst_set's pool, untouched", "space": "vdp1-vram", "offset": s["POOL_VRAM"],
			"expected": pool, "mask": b"\xff" * len(pool)}])
	failed = failed or bool(fails) or code != 0
	print("insert: failed" if failed else "insert: passed")
	return 1 if failed else 0


if __name__ == "__main__":
	sys.exit(main(sys.argv[1:]))
