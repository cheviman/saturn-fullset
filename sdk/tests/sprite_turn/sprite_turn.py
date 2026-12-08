#!/usr/bin/env python3
"""
Name:         sprite_turn.py
Description:  Checks liblayer2d's turned sprite (#573) on the native: the corners sprite_turn_corners gave over
              scene.h's grid (every 256th angle, the nine zoom points, four scale pairs, two sizes), the command
              tables sprite_turn_add put in the list, and the frame's dots at the drawn sprites' corners, all
              against what this script works out from scene.h and sprite_turn.h's rounding alone.
Version:      0.2.0
Created:      08-12-2026
Modified:     08-12-2026 (0.2.0: the three choices of sprite_turn_fine.h, a disc each, #577)
Author:       Sebastian Toyos

The judges, none of them the native's output:

- The header's rule, in Python's whole numbers: the corner dots' offsets from the zoom dot (ST-013-R3 6.1,
  Figure 6.2, p. 75, with the display width the size less 1), times the scales, turned by fix16_sincos's sine and
  cosine (read from gamemath's fix16_sin.inc, and its index worked out as fix16_trig.c's _convert does), each
  sum of two products rounded once to the nearest dot, a half up. Every grid corner must be it exactly.
- The true rotation: the same offsets turned by math.sin and math.cos of the angle. The grid's angles are
  multiples of 64 (the table's step), so only the table's own rounding (2^-17 at most) and the final rounding
  stand between them: every grid corner must be within 0.5 dot of it, plus that.
- The VDP1's drawing: a distorted sprite draws its four vertices, its first line from A to B and its last from D
  to C (ST-013-R3 7.6, p. 124), and nothing outside them, so each drawn sprite's corner dots hold the sprite's
  colour and its dots reach no further than its corners, any way.

The choices (#577): sprite_turn_floor, sprite_turn_exclusive and sprite_turn_half turn the grid and the sprites
with one of sprite_turn_fine.h's choices each, and each is judged as the default disc is, by corners_rule: that
header's arithmetic for the choice in Python's whole numbers (the products rounded down each and the corners walked
from A; the far corner at the whole size; a middle zoom point at half the scaled side), and the true rotation of that
choice's corners, within a dot for the rounding down and half a dot for the others. corners_rule with the defaults
must be corners_header on every grid entry: the two ways of writing the default rule agree.

The controls must fail, each naming what it moved: sprite_turn_apart rounds each product on its own (the grid
fails), sprite_turn_moved draws each sprite a dot right (the frame and the tables fail, the grid passes), and
--controls also runs the apart rule here against the real disc's dump (the grid fails). nm says each control disc
is what it claims: the apart disc has its own _control_corners and no sprite_turn_corners_sincos. Each choice's
control is its disc's dump against the default rule, the choice put back: it must fail in exactly the entries where
this script's two rules differ.

    py sdk/tests/sprite_turn/sprite_turn.py <build> [--controls] [--emulator ...]
"""

import argparse
import math
import os
import pathlib
import re
import subprocess
import sys

HERE = pathlib.Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent))
import chipcheck
import framecheck

# SDK discs are still in the BIOS at 600 frames (the program starts near 664): 1200 is past it.
FRAMES = 1200

# gamemath's sine table (fix16_trig.c): 1024 entries a turn, the angle_t's top 10 bits; the cosine is the entry a
# quarter turn on.
SINE_TABLE = HERE.parent.parent / "janus" / "libjanus" / "gamemath" / "fix16" / "fix16_sin.inc"
SINE_COUNT = 1024
SINE_SHIFT = 16 - 10
SINE_QUARTER = SINE_COUNT // 4
ANGLE_TURN = 65536

# fix16_t: 16.16.
FIX16_ONE = 1 << 16
INT32_MIN, INT32_MAX = -(1 << 31), (1 << 31) - 1
# The header's rounding: a product of two fix16_t is 32.32; a half is 2^31.
PRODUCT_SHIFT = 32
PRODUCT_HALF = 1 << (PRODUCT_SHIFT - 1)
# The table's entries are the true sine rounded to 2^-16, so a product is off by at most |offset| * 2^-17.
TABLE_ERROR = 2.0 ** -17

# A zoom point's code (Figure 6.1, p. 73): bits 1-0 its column, 3-2 its row; 1 near, 2 middle, 3 far.
ZOOM_PLACE_MASK = 0x3
ZOOM_ROW_SHIFT = 2
ZOOM_NEAR, ZOOM_MIDDLE, ZOOM_FAR = 1, 2, 3

# sprite_turn_fine.h's choices, (rounding, extent, center), each 0 for the default.
ROUND_ONCE, ROUND_FLOOR_EACH = 0, 1
EXTENT_INCLUSIVE, EXTENT_EXCLUSIVE = 0, 1
CENTER_DOT, CENTER_HALF = 0, 1
DEFAULTS = (ROUND_ONCE, EXTENT_INCLUSIVE, CENTER_DOT)
# The option discs and their choice.
OPTION_DISCS = (
	("sprite_turn_floor", (ROUND_FLOOR_EACH, EXTENT_INCLUSIVE, CENTER_DOT)),
	("sprite_turn_exclusive", (ROUND_ONCE, EXTENT_EXCLUSIVE, CENTER_DOT)),
	("sprite_turn_half", (ROUND_ONCE, EXTENT_INCLUSIVE, CENTER_HALF)),
)
# A fine value's fraction (fix16_t's), and half a dot in it.
FINE_SHIFT = 16
FINE_HALF = 1 << (FINE_SHIFT - 1)
# The rounding down of a product to a fine unit, and of the half: at most this many fine units in a coordinate.
FINE_SLACK = 8.0 / FIX16_ONE

CORNERS = "ABCD"
# The distorted sprite's Comm (CMDCTRL bits 3-0, ST-013-R3 7.6, p. 124).
COMM_DISTORTED = 0x2
COMM_MASK = 0x000F

_HEX = re.compile(r"\*/\s*(0x[0-9A-Fa-f]{8})")


def read_sine(path):
	"""fix16_sin.inc's 1024 entries as signed numbers."""
	values = [int(m.group(1), 16) for m in _HEX.finditer(path.read_text(encoding="utf-8"))]
	if len(values) != SINE_COUNT:
		raise ValueError("%s: %d entries, expected %d" % (path, len(values), SINE_COUNT))
	return [v - (1 << 32) if v & 0x80000000 else v for v in values]


def sincos(table, angle):
	"""fix16_sincos: _convert takes the angle as int16_t widened to 32 bits and shifted by 6, the table index its
	low 10 bits, which are the 16-bit angle's top 10 whatever its sign."""
	index = ((angle & 0xFFFF) >> SINE_SHIFT) & (SINE_COUNT - 1)
	return table[index], table[(index + SINE_QUARTER) & (SINE_COUNT - 1)]


def zoom_dot(place, size):
	"""Figure 6.2, p. 75, with the display width size - 1: the center drops its fraction."""
	if place == ZOOM_NEAR:
		return 0
	if place == ZOOM_MIDDLE:
		return (size - 1) // 2
	if place == ZOOM_FAR:
		return size - 1
	raise ValueError("zoom point place %d" % place)


def offsets(zoom, width, height):
	"""The corner dots' offsets from the zoom dot, A B C D."""
	zx = zoom_dot(zoom & ZOOM_PLACE_MASK, width)
	zy = zoom_dot((zoom >> ZOOM_ROW_SHIFT) & ZOOM_PLACE_MASK, height)
	left, right, top, bottom = -zx, width - 1 - zx, -zy, height - 1 - zy
	return [(left, top), (right, top), (right, bottom), (left, bottom)]


def scaled(scale, offset):
	value = scale * offset
	if not INT32_MIN <= value <= INT32_MAX:
		raise ValueError("a scaled offset past fix16_t")
	return value


def round_sum(total):
	"""The header's rounding: floor(sum / 2^32 + 1/2); Python's >> is the floor."""
	return (total + PRODUCT_HALF) >> PRODUCT_SHIFT


def corners_header(table, x, y, zoom, sx, sy, angle, width, height):
	sine, cosine = sincos(table, angle)
	out = []
	for ox, oy in offsets(zoom, width, height):
		ax, ay = scaled(sx, ox), scaled(sy, oy)
		out.append((x + round_sum(ax * cosine - ay * sine), y + round_sum(ax * sine + ay * cosine)))
	return out


def corners_apart(table, x, y, zoom, sx, sy, angle, width, height):
	"""The control's rule: each product to the nearest dot on its own, then added."""
	sine, cosine = sincos(table, angle)
	out = []
	for ox, oy in offsets(zoom, width, height):
		ax, ay = scaled(sx, ox), scaled(sy, oy)
		out.append((x + round_sum(ax * cosine) + round_sum(-ay * sine),
			y + round_sum(ax * sine) + round_sum(ay * cosine)))
	return out


def toward_zero_half(value):
	"""C's division by 2: towards 0."""
	return -((-value) // 2) if value < 0 else value // 2


def axis(place, size, scale, extent, center):
	"""sprite_turn_fine.h's side S and zoom offset Z of one axis, in fine units."""
	side = scale * (size if extent == EXTENT_EXCLUSIVE else size - 1)
	if place == ZOOM_NEAR:
		return side, 0
	if place == ZOOM_MIDDLE:
		return side, toward_zero_half(side) if center == CENTER_HALF else scale * ((size - 1) // 2)
	if place == ZOOM_FAR:
		return side, side
	raise ValueError("zoom point place %d" % place)


def corners_rule(options):
	"""sprite_turn_fine.h's rule for a choice, in whole dots: the fine corners, then each one's dot."""
	rounding, extent, center = options

	def rule(table, x, y, zoom, sx, sy, angle, width, height):
		sine, cosine = sincos(table, angle)
		side_x, zoom_x = axis(zoom & ZOOM_PLACE_MASK, width, sx, extent, center)
		side_y, zoom_y = axis((zoom >> ZOOM_ROW_SHIFT) & ZOOM_PLACE_MASK, height, sy, extent, center)
		px, py = x << FINE_SHIFT, y << FINE_SHIFT
		if rounding == ROUND_ONCE:
			fine = [(px + ((ox * cosine - oy * sine) >> FINE_SHIFT), py + ((ox * sine + oy * cosine) >> FINE_SHIFT))
				for ox, oy in ((-zoom_x, -zoom_y), (side_x - zoom_x, -zoom_y), (side_x - zoom_x, side_y - zoom_y),
				(-zoom_x, side_y - zoom_y))]
			half = FINE_HALF
		else:
			def floor(a, b):
				return (a * b) >> FINE_SHIFT
			a = (px - floor(zoom_x, cosine) + floor(zoom_y, sine), py - floor(zoom_x, sine) - floor(zoom_y, cosine))
			across = (floor(side_x, cosine), floor(side_x, sine))
			down = (-floor(side_y, sine), floor(side_y, cosine))
			b = (a[0] + across[0], a[1] + across[1])
			fine = [a, b, (b[0] + down[0], b[1] + down[1]), (a[0] + down[0], a[1] + down[1])]
			half = 0
		return [((fx + half) >> FINE_SHIFT, (fy + half) >> FINE_SHIFT) for fx, fy in fine]

	rule.__name__ = "corners_rule%s" % (options,)
	return rule


def true_rule(options):
	"""The true rotation of a choice's corners, and the bound a corner must be within: half a dot (a whole one for
	the rounding down), the table's error on every offset the corner's coordinate takes, and the fine units."""
	rounding, extent, center = options

	def truth(x, y, zoom, sx, sy, angle, width, height):
		turn = 2.0 * math.pi * (angle & 0xFFFF) / ANGLE_TURN
		sine, cosine = math.sin(turn), math.cos(turn)
		side_x, zoom_x = axis(zoom & ZOOM_PLACE_MASK, width, sx, extent, center)
		side_y, zoom_y = axis((zoom >> ZOOM_ROW_SHIFT) & ZOOM_PLACE_MASK, height, sy, extent, center)
		bound = (1.0 if rounding == ROUND_FLOOR_EACH else 0.5) + FINE_SLACK + \
			(abs(side_x) + abs(zoom_x) + abs(side_y) + abs(zoom_y)) / FIX16_ONE * TABLE_ERROR
		out = []
		for ox, oy in ((-zoom_x, -zoom_y), (side_x - zoom_x, -zoom_y), (side_x - zoom_x, side_y - zoom_y),
				(-zoom_x, side_y - zoom_y)):
			ax, ay = ox / FIX16_ONE, oy / FIX16_ONE
			out.append((x + ax * cosine - ay * sine, y + ax * sine + ay * cosine, bound))
		return out

	return truth


def corners_true(x, y, zoom, sx, sy, angle, width, height):
	"""The true rotation, in floating point, and the bound a corner must be within."""
	turn = 2.0 * math.pi * (angle & 0xFFFF) / ANGLE_TURN
	sine, cosine = math.sin(turn), math.cos(turn)
	out = []
	for ox, oy in offsets(zoom, width, height):
		ax, ay = sx * ox / FIX16_ONE, sy * oy / FIX16_ONE
		bound = 0.5 + (abs(ax) + abs(ay)) * TABLE_ERROR
		out.append((x + ax * cosine - ay * sine, y + ax * sine + ay * cosine, bound))
	return out


def grid_entries(scene):
	"""The grid's entries in main.c's order: (width, height, scale x, scale y, zoom, angle)."""
	sizes, scales = scene["grid_sizes"], scene["grid_scales"]
	for s in range(0, len(sizes), 2):
		for c in range(0, len(scales), 2):
			for zoom in scene["grid_zooms"]:
				for a in range(scene["GRID_ANGLES"]):
					yield sizes[s], sizes[s + 1], scales[c], scales[c + 1], zoom, a * scene["GRID_ANGLE_STEP"]


def sword(data, off):
	w = int.from_bytes(data[off:off + 2], "big")
	return w - 0x10000 if w & 0x8000 else w


def check_grid(scene, vram, rule, table, truth=corners_true):
	"""The grid the disc wrote against rule (and the true rotation). Returns FAIL lines."""
	magic = scene["GRID_MAGIC"].to_bytes(4, "big")
	at = vram.find(magic)
	while at >= 0 and at % 8 != 0:
		at = vram.find(magic, at + 1)
	if at < 0:
		line = "FAIL grid: no grid in VDP1 VRAM (magic %08X)" % scene["GRID_MAGIC"]
		print(line)
		return [line]
	entries = list(grid_entries(scene))
	count = int.from_bytes(vram[at + 4:at + 8], "big")
	if count != len(entries):
		line = "FAIL grid: %d entries, expected %d" % (count, len(entries))
		print(line)
		return [line]
	base = at + 8
	wrong, far, first = 0, 0, []
	for i, (w, h, sx, sy, zoom, angle) in enumerate(entries):
		got = [(sword(vram, base + i * 16 + k * 4), sword(vram, base + i * 16 + k * 4 + 2)) for k in range(4)]
		want = rule(table, scene["GRID_X"], scene["GRID_Y"], zoom, sx, sy, angle, w, h)
		if got != want:
			wrong += 1
			if len(first) < 6:
				k = next(k for k in range(4) if got[k] != want[k])
				first.append("     %dx%d scale %X,%X zoom %X angle %04X corner %s: got %s, expected %s" % (
					w, h, sx & 0xFFFFFFFF, sy & 0xFFFFFFFF, zoom, angle, CORNERS[k], got[k], want[k]))
		for (gx, gy), (tx, ty, bound) in zip(got, truth(scene["GRID_X"], scene["GRID_Y"], zoom, sx, sy,
				angle, w, h)):
			if abs(gx - tx) > bound or abs(gy - ty) > bound:
				far += 1
	lines = []
	if wrong:
		lines.append("FAIL grid: %d of %d entries' corners are not %s's" % (wrong, len(entries), rule.__name__))
		print(lines[-1])
		for line in first:
			print(line)
	else:
		print("ok   grid: %d entries, every corner %s's" % (len(entries), rule.__name__))
	if far:
		lines.append("FAIL grid: %d corners farther than half a dot (and the table's error) from the true rotation" % far)
		print(lines[-1])
	else:
		print("ok   grid: every corner within half a dot of the true rotation")
	return lines


def sprites(scene, table, rule=corners_header):
	"""Each drawn sprite's corners by the header's rule (or a choice's)."""
	f = scene["sprites"]
	n = scene["SPRITE_FIELDS"]
	return [rule(table, f[i], f[i + 1], f[i + 2], f[i + 3], f[i + 4], f[i + 5], scene["CHAR_W"],
		scene["CHAR_H"]) for i in range(0, len(f), n)]


def check_tables(vram, expected):
	"""The list's distorted sprites hold the expected corners, each sprite once. Returns FAIL lines."""
	order, broken = chipcheck.walk_list(vram)
	if broken:
		line = "FAIL tables: %s" % broken
		print(line)
		return [line]
	found = []
	for index, drawn in order:
		if drawn and (chipcheck.table_word(vram, index, "CTRL") & COMM_MASK) == COMM_DISTORTED:
			found.append([(chipcheck.table_sword(vram, index, "X" + c), chipcheck.table_sword(vram, index, "Y" + c))
				for c in CORNERS])
	lines = []
	for n, want in enumerate(expected):
		if want in found:
			print("ok   tables: sprite %d's corners %s" % (n + 1, want))
		else:
			lines.append("FAIL tables: no distorted sprite with sprite %d's corners %s" % (n + 1, want))
			print(lines[-1])
	if len(found) != len(expected):
		lines.append("FAIL tables: %d distorted sprites in the list, expected %d" % (len(found), len(expected)))
		print(lines[-1])
	return lines


def rgb5(word):
	"""RGB1555 (bit 15, then blue, green, red from bit 14 down) as 5-bit (r, g, b)."""
	return (word & 0x1F, (word >> 5) & 0x1F, (word >> 10) & 0x1F)


def expected_rows(scene, expected):
	"""The frame: the back screen outside every sprite's corners' box, the sprite's colour at its corners, the rest
	undecided (how the VDP1 fills a quad is its own, and isn't what this test judges)."""
	back, colour = rgb5(scene["BACK_COLOR"]), rgb5(scene["SPRITE_COLOR"])
	rows = [[back] * scene["WIDTH"] for _ in range(scene["HEIGHT"])]
	for corners in expected:
		xs, ys = [c[0] for c in corners], [c[1] for c in corners]
		for y in range(min(ys), max(ys) + 1):
			for x in range(min(xs), max(xs) + 1):
				rows[y][x] = None
		for x, y in corners:
			rows[y][x] = colour
	return rows


def check_frame_corners(scene, png, expected):
	"""Each sprite's corner dots in its colour and its dots' box its corners' box, named. Returns FAIL lines."""
	w, h, rgba = framecheck.read_rgba(str(png))
	colour = rgb5(scene["SPRITE_COLOR"])

	def lit(x, y):
		i = (y * w + x) * 4
		return (rgba[i] >> 3, rgba[i + 1] >> 3, rgba[i + 2] >> 3) == colour

	lines = []
	for n, corners in enumerate(expected):
		xs, ys = [c[0] for c in corners], [c[1] for c in corners]
		for k, (x, y) in enumerate(corners):
			if not lit(x, y):
				lines.append("FAIL frame: sprite %d corner %s (%d, %d) is not the sprite's colour" % (n + 1, CORNERS[k], x, y))
				print(lines[-1])
		# The sprite's dots, looked for in a margin around its box: the cells keep the sprites apart.
		margin = 8
		dots = [(x, y) for y in range(max(0, min(ys) - margin), min(h, max(ys) + margin + 1))
			for x in range(max(0, min(xs) - margin), min(w, max(xs) + margin + 1)) if lit(x, y)]
		box = (min(xs), min(ys), max(xs), max(ys))
		got = (min(d[0] for d in dots), min(d[1] for d in dots), max(d[0] for d in dots), max(d[1] for d in dots)) \
			if dots else None
		if got != box:
			lines.append("FAIL frame: sprite %d's dots cover %s, its corners %s" % (n + 1, got, box))
			print(lines[-1])
		else:
			print("ok   frame: sprite %d's corners drawn, its dots within them %s" % (n + 1, box))
	return lines


def run_disc(args, build, name, scene, table, rule, truth=corners_true):
	"""Runs one disc and every check. Returns its FAIL lines."""
	cue = build / (name + ".cue")
	out = pathlib.Path(args.out) / name if args.out else build / (name + ".sprite_turn")
	out.mkdir(parents=True, exist_ok=True)
	expected = sprites(scene, table, rule)
	chipcheck.write_png(str(out / "expected.png"), expected_rows(scene, expected))
	(out / "expected.json").write_text('{"frames": %d, "png": "expected.png"}\n' % FRAMES, encoding="utf-8")
	print("== %s (%s)" % (name, rule.__name__))
	code, fail_lines, stderr = chipcheck.run_frame("sprite_turn", args, cue, out)
	fail_lines = list(fail_lines)
	dump = chipcheck.read_dump("sprite_turn", out, stderr)
	fail_lines += check_grid(scene, dump["vdp1-vram"], rule, table, truth)
	fail_lines += check_tables(dump["vdp1-vram"], expected)
	fail_lines += check_frame_corners(scene, out / "frame.png", expected)
	return fail_lines


def symbols(nm, elf):
	result = subprocess.run([nm, str(elf)], capture_output=True, text=True)
	if result.returncode != 0:
		raise RuntimeError("%s %s: %s" % (nm, elf, result.stderr.strip()))
	return {line.split()[-1] for line in result.stdout.splitlines() if line.split()}


def read_cache(path):
	cache = {}
	for line in path.read_text(encoding="utf-8").splitlines():
		m = re.match(r"^([A-Za-z_0-9]+):[A-Z]+=(.*)$", line)
		if m:
			cache[m.group(1)] = m.group(2)
	return cache


def expect(name, fail_lines, texts):
	"""A control: it must fail, a FAIL line naming each text. Returns True when it does."""
	if not fail_lines:
		print("FAIL control %s passed" % name)
		return False
	ok = True
	for text in texts:
		if not any(text in line for line in fail_lines):
			print("FAIL control %s failed, but no FAIL line names '%s'" % (name, text))
			ok = False
	if ok:
		print("ok   control %s failed, naming %s" % (name, ", ".join(texts)))
	return ok


def main(argv):
	parser = argparse.ArgumentParser(description="The turned sprite test (#573).")
	parser.add_argument("build", help="the SDK's build folder (its CMakeCache.txt and tests/sprite_turn)")
	parser.add_argument("--controls", action="store_true", help="also run the controls, which must fail")
	parser.add_argument("--out", help="output folder (default: beside each disc)")
	chipcheck.add_emulator_args(parser)
	args = parser.parse_args(argv)

	root = pathlib.Path(args.build).resolve()
	build = root / "tests" / "sprite_turn"
	scene = chipcheck.read_scene(str(HERE / "scene.h"))
	table = read_sine(SINE_TABLE)
	# The table's own facts the header leans on: a quarter turn's cosine is 1.0 at angle 0, its sine 0.
	if sincos(table, 0) != (0, FIX16_ONE):
		print("FAIL fix16_sin.inc: angle 0 gives %s, not (0, 1.0)" % (sincos(table, 0),))
		return 1

	# The two ways of writing the default rule agree on every grid entry.
	default_rule = corners_rule(DEFAULTS)
	apart = sum(1 for w, h, sx, sy, zoom, angle in grid_entries(scene) if default_rule(table, scene["GRID_X"],
		scene["GRID_Y"], zoom, sx, sy, angle, w, h) != corners_header(table, scene["GRID_X"], scene["GRID_Y"], zoom, sx,
		sy, angle, w, h))
	print("%s corners_rule with the defaults against corners_header: %d entries differ" % ("FAIL" if apart else "ok  ",
		apart))
	failed = bool(apart)
	failed |= bool(run_disc(args, build, "sprite_turn", scene, table, corners_header))
	for name, options in OPTION_DISCS:
		failed |= bool(run_disc(args, build, name, scene, table, corners_rule(options), true_rule(options)))
	if not args.controls:
		print("FAIL" if failed else "ok   sprite_turn")
		return 1 if failed else 0

	ok = not failed
	nm = read_cache(root / "CMakeCache.txt")["CMAKE_NM"]
	have = {name: symbols(nm, build / (name + ".elf")) for name in ("sprite_turn", "sprite_turn_apart",
		"sprite_turn_moved") + tuple(name for name, _options in OPTION_DISCS)}
	for name, present, absent in (("sprite_turn", "_sprite_turn_corners_sincos", "__control_corners"),
			("sprite_turn_moved", "_sprite_turn_corners_sincos", "__control_corners"),
			("sprite_turn_apart", "__control_corners", "_sprite_turn_corners_sincos")) + tuple(
			# LTO puts sprite_turn_fine_corners inside sprite_turn_corners_sincos: the library's is that one.
			(name, "_sprite_turn_corners_sincos", "__control_corners") for name, _options in OPTION_DISCS):
		if present in have[name] and absent not in have[name]:
			print("ok   nm %s: %s, no %s" % (name, present, absent))
		else:
			print("FAIL nm %s: expected %s and no %s" % (name, present, absent))
			ok = False

	ok &= expect("sprite_turn_apart", run_disc(args, build, "sprite_turn_apart", scene, table, corners_header),
		["grid"])
	moved = run_disc(args, build, "sprite_turn_moved", scene, table, corners_header)
	ok &= expect("sprite_turn_moved", moved, ["frame", "tables"])
	if any("grid" in line for line in moved):
		print("FAIL control sprite_turn_moved: its grid failed too, but it moves only the drawn sprites")
		ok = False
	# The apart rule here, against the real disc: the test must tell the two rules apart from this side too.
	print("== sprite_turn's dump against corners_apart")
	dump = chipcheck.read_dump("sprite_turn", (pathlib.Path(args.out) / "sprite_turn") if args.out
		else build / "sprite_turn.sprite_turn", "")
	ok &= expect("corners_apart", check_grid(scene, dump["vdp1-vram"], corners_apart, table), ["grid"])
	# Each choice put back: its disc's dump against the default rule fails in exactly the entries the two rules
	# give apart here.
	for name, options in OPTION_DISCS:
		rule = corners_rule(options)
		differ = sum(1 for w, h, sx, sy, zoom, angle in grid_entries(scene) if rule(table, scene["GRID_X"],
			scene["GRID_Y"], zoom, sx, sy, angle, w, h) != corners_header(table, scene["GRID_X"], scene["GRID_Y"],
			zoom, sx, sy, angle, w, h))
		print("== %s's dump against corners_header (%d entries predicted)" % (name, differ))
		dump = chipcheck.read_dump(name, (pathlib.Path(args.out) / name) if args.out
			else build / (name + ".sprite_turn"), "")
		lines = check_grid(scene, dump["vdp1-vram"], corners_header, table, true_rule(options))
		ok &= expect("%s without its choice" % name, lines, ["FAIL grid: %d of " % differ])
	print("ok   sprite_turn and its controls" if ok else "FAIL")
	return 0 if ok else 1


if __name__ == "__main__":
	sys.exit(main(sys.argv[1:]))
