#!/usr/bin/env python3
"""
Name:         make_buttons.py
Description:  Draws the Saturn's buttons (#1191): from the glyphs of Kenney's Input Prompts in kenney/ and a pad of our own, the
              pictures of fill/ and outline/ (SVG), their sheets of 16 colours at 16x16, 24x24 and 32x32, the pad with the
              pieces that light on it, and button_art.h, with each picture's number and each piece's place.
Version:      0.1.0
Created:      29-12-2026
Author:       Sebastian Toyos

Kenney's pack has no Saturn. What each picture is made of: the disc, A, B, X, Y, START and the shoulders are the Xbox set's; C, Z,
L and R, the keyboard's, whose letters are the same ones; the arrows, the cross and the stick, the Steam Controller's. The
pad is drawn here from its own lines.

A sheet's colours are greys, from the ink to white, and one that is clear: a button of another colour is the same picture with
another palette (button_art_colors_set()). What isn't white is ink and not clear, so a letter reads over any background.

    python3 sdk/art/buttons/make_buttons.py                          writes everything beside this script
    python3 sdk/art/buttons/make_buttons.py --check [--control]      draws it again and compares it with what is there
    python3 sdk/art/buttons/make_buttons.py --size 40x38 --out DIR   the two sheets at another size

It needs Pillow, for its polygons only. The PNG files are written here, stored and not packed, so that zlib's version changes no
byte of them.
"""

import argparse
import math
import re
import struct
import sys
import zlib
from pathlib import Path

from PIL import Image, ImageChops, ImageDraw

HERE = Path(__file__).resolve().parent
KENNEY = HERE / "kenney"
STYLES = ("fill", "outline")
SIZES = ((16, 16), (24, 24), (32, 32))
# A sheet is this many pictures across, which leaves no empty one at its end.
ACROSS = 11
# Kenney's glyphs are drawn in 64 by 64, and keep 8 clear on each side; the mouse with arrows around it, 6.
SIDE, GLYPH, WITH_ARROWS = 64, 48, 52
MIDDLE = SIDE / 2
# The least width of a glyph's body and of its outline's ring, of 48 and 42: what is on it is 40 at most, the white cross.
BODY_LEAST = 41
# How high a letter is, of the 64.
LETTER_SIDE = 20
# Half a letter's height goes up to the next whole dot from this much past one, so that 5.0 dots don't become 6.
LETTER_SLACK = 0.2
# How far to the right of the middle the arrow is, as on Kenney's own button: most of a triangle is behind its middle.
ARROW_AHEAD = 1
# How far from the middle a trigger's letter is: above it, as Kenney's are.
TRIGGER_LETTER = -2
# How much of a dot is sampled, each way, and how much of it has to be covered for it to be there.
OVER = 16
COVERED = 0.35
# A dot that is covered whole, and a channel's largest level, of the 8 bits of Pillow's pictures and of a PNG's palette.
FULL = 255
# From the middle to where an outline's ring begins; an edge nearer than that by WELL_NEAR isn't the ring's but the stick's
# thumb's, which is closed with an arc of the ring, of so many lines.
WELL_SIDE, WELL_NEAR, WELL_LINES = 21, 0.3, 12
# An arm of the cross that isn't pressed, beside one that is.
DIM = 0.4
# How thick the edge that a pressed button of the white mouse keeps is, of the 64.
MOUSE_EDGE = 2
# The mouse with arrows around it, beside the mouse alone.
MOUSE_MOVED = 0.65
# START twice as wide: how much its ends grow, how far apart each goes, and how much its word grows.
WIDE_GROW, WIDE_APART, WIDE_WORD = 1.25, 18, 1.9
# The ramp's ends, in the 5 bits a colour has on the Saturn.
INK, WHITE, SHADES = 2, 31, 15
# The most bytes that a stored block of deflate holds (RFC 1951, 3.2.4).
STORED_MOST = 65535
# A VDP1 character's width is a multiple of this (ST-013-R3, 6.6, p. 104).
CHARACTER_STEP = 8
# The dot of the smallest white sheet that the control changes.
CONTROL_DOT = (8, 8)

# The buttons first, by the order of the pad's pieces.
BUTTONS = ("a", "b", "c", "x", "y", "z", "start", "up", "right", "down", "left", "l", "r")
CROSS = ("up", "right", "down", "left", "horizontal", "vertical")
NAMES = BUTTONS + ("trigger_l", "trigger_r", "dpad") + tuple("dpad_" + d for d in CROSS) + ("stick",) + tuple("stick_" + d for d in CROSS[:4]) + (
	"mouse", "mouse_left", "mouse_middle", "mouse_right", "mouse_move", "pad")
# What each picture is lit for: any of these bits.
INPUTS = {"a": "INPUT_A", "b": "INPUT_B", "c": "INPUT_C", "x": "INPUT_X", "y": "INPUT_Y", "z": "INPUT_Z", "start": "INPUT_START",
	"up": "INPUT_UP", "right": "INPUT_RIGHT", "down": "INPUT_DOWN", "left": "INPUT_LEFT", "l": "INPUT_L", "r": "INPUT_R",
	"trigger_l": "INPUT_L", "trigger_r": "INPUT_R", "dpad": "INPUT_UP | INPUT_RIGHT | INPUT_DOWN | INPUT_LEFT", "dpad_up": "INPUT_UP",
	"dpad_right": "INPUT_RIGHT", "dpad_down": "INPUT_DOWN", "dpad_left": "INPUT_LEFT", "dpad_horizontal": "INPUT_LEFT | INPUT_RIGHT",
	"dpad_vertical": "INPUT_UP | INPUT_DOWN", "mouse_left": "INPUT_MOUSE_LEFT", "mouse_middle": "INPUT_MOUSE_MIDDLE", "mouse_right": "INPUT_MOUSE_RIGHT"}


# ---------------------------------------------------------------- paths
# A path is a list of loops, and a loop a list of points: (x, y), or (cx, cy, x, y) for a curve's control and its end.

def path_read(text):
	"""An SVG path's loops, of the commands that Kenney's have: M, L, Q and Z."""
	words = re.findall(r"[A-Za-z]|-?\d*\.?\d+", text)
	loops, kind, at = [], None, 0
	while at < len(words):
		if words[at].isalpha():
			kind = words[at]
			at += 1
		count = {"M": 2, "L": 2, "Q": 4}[kind]
		point = tuple(float(w) for w in words[at:at + count])
		at += count
		if kind == "M":
			loops.append([point])
			kind = "L"
		else:
			loops[-1].append(point)
	return loops


def glyph(name):
	"""The paths of one of Kenney's: the white ones as one, and the red one of what is pressed, or none."""
	white, red = [], []
	for tag in re.findall(r"<path[^>]*>", (KENNEY / (name + ".svg")).read_text(encoding="utf-8")):
		into = white if 'fill="#FFFFFF"' in tag else red
		into += path_read(re.search(r' d="([^"]*)"', tag).group(1))
	return white, red


def path_text(loops):
	"""The loops as an SVG path."""
	def number(v):
		return ("%.2f" % v).rstrip("0").rstrip(".")
	words = []
	for loop in loops:
		words.append("M" + " ".join(number(v) for v in loop[0]))
		words += [("Q" if len(p) == 4 else "L") + " ".join(number(v) for v in p) for p in loop[1:]]
	return " ".join(words) + " Z"


def flat(loop, steps=8):
	"""A loop's points with each curve as so many lines."""
	points = [loop[0]]
	for p in loop[1:]:
		if len(p) == 2:
			points.append(p)
			continue
		x, y = points[-1]
		for k in range(1, steps + 1):
			t = k / steps
			points.append(tuple((1 - t) ** 2 * a + 2 * t * (1 - t) * b + t * t * c for a, b, c in ((x, p[0], p[2]), (y, p[1], p[3]))))
	return points


def bounds(loops):
	"""The box around the loops: left, top, right and bottom."""
	points = [p for loop in loops for p in flat(loop)]
	return min(p[0] for p in points), min(p[1] for p in points), max(p[0] for p in points), max(p[1] for p in points)


def moved(loops, place):
	"""The loops with each point, a curve's control too, where place puts it."""
	return [[tuple(v for k in range(0, len(p), 2) for v in place(p[k], p[k + 1])) for p in loop] for loop in loops]


def inner(loops, by):
	"""A shape made smaller by as much on each of its sides, for what is nearly a rectangle."""
	x0, y0, x1, y1 = bounds(loops)
	across, down = 1 - 2 * by / (x1 - x0), 1 - 2 * by / (y1 - y0)
	x, y = (x0 + x1) / 2, (y0 + y1) / 2
	return moved(loops, lambda px, py: (x + (px - x) * across, y + (py - y) * down))


def wide(loops, least):
	"""A glyph's loops, apart: the ones as wide as its body, and what is on it."""
	body = [loop for loop in loops if bounds([loop])[2] - bounds([loop])[0] >= least]
	return body, [loop for loop in loops if loop not in body]


# ---------------------------------------------------------------- the pictures
# A picture is a list of (loops, how white): each is filled by the even-odd rule.

def letter(name):
	"""A letter's loops, without the button it is on."""
	source = "keyboard_" + name if name in "czlr" else "xbox_button_" + name
	return wide(glyph(source)[0], BODY_LEAST)[1]


def to_dots(v, size):
	"""Where one of a glyph's 64 is in a picture of so many dots."""
	return (v - MIDDLE) / GLYPH * size + size / 2


def from_dots(v, size):
	return (v - size / 2) * GLYPH / size + MIDDLE


def nearest(v):
	"""The nearest whole number, a half up: round() takes a half to the even one, and two sides of a body would differ."""
	return math.floor(v + 0.5)


def between(box, size, ends):
	"""What takes a box to other bounds, in dots, for moved()."""
	x0, y0, x1, y1 = box
	left, top, right, bottom = (from_dots(v, size[i % 2]) for i, v in enumerate(ends))
	return lambda x, y: (left + (x - x0) * (right - left) / (x1 - x0), top + (y - y0) * (bottom - top) / (y1 - y0))


def on_dots(box, size):
	"""What takes a box's sides to whole dots: between two of them, a side is a grey line."""
	return between(box, size, [nearest(to_dots(v, size[i % 2])) for i, v in enumerate(box)])


def body_fitted(loops, size):
	"""A body with its sides on whole dots."""
	return moved(loops, on_dots(bounds(loops), size))


def marks_fitted(marks, size):
	"""A letter on whole dots too, and as high as an even number of them, which is what leaves the same room above and below:
	at 16 dots it is 8 high and not 6.7, and its strokes are a dot and a half."""
	high = LETTER_SIDE / GLYPH * size[1]
	grow = 2 * math.ceil(high / 2 - LETTER_SLACK) / high
	x0, y0, x1, y1 = (to_dots(v, size[i % 2]) for i, v in enumerate(bounds(marks)))
	across, down = max(1, nearest((x1 - x0) * grow)), max(1, nearest((y1 - y0) * grow))
	left, top = nearest((x0 + x1 - across) / 2), nearest((y0 + y1 - down) / 2)
	return moved(marks, between(bounds(marks), size, (left, top, left + across, top + down)))


def on_body(source, style, marks, size, down=0):
	"""A picture of a letter or an arrow on the body of one of Kenney's buttons."""
	body = wide(glyph(source + ("_outline" if style == "outline" else ""))[0], BODY_LEAST)[0]
	marks = moved(marks, lambda x, y: (x, y + down))
	return [((body_fitted(body, size) + marks_fitted(marks, size)) if size else body + marks, 1)]


def whole(loops, size):
	"""A picture that is one of Kenney's as it is."""
	return [(body_fitted(loops, size) if size else loops, 1)]


def arrow(turns):
	"""The Steam Controller's arrow at the size of a letter: to the right, and a quarter of a turn more for each of turns."""
	marks = wide(glyph("steam_button_start_icon")[0], BODY_LEAST)[1]
	x0, y0, x1, y1 = bounds(marks)
	size = LETTER_SIDE / (y1 - y0)
	marks = moved(marks, lambda x, y: ((x - (x0 + x1) / 2) * size + ARROW_AHEAD, (y - (y0 + y1) / 2) * size))
	for _ in range(turns):
		marks = moved(marks, lambda x, y: (-y, x))
	return moved(marks, lambda x, y: (x + MIDDLE, y + MIDDLE))


def dpad(style, pressed):
	"""The cross, with the arms that aren't pressed dim when one is."""
	if not pressed:
		return [(glyph("steam_dpad" if style == "fill" else "steam_dpad_none")[0], 1)]
	white, arms = glyph("steam_dpad_" + pressed + ("_outline" if style == "outline" else ""))
	disc, rest = wide(white, BODY_LEAST)
	# The outline's cross is already without the arm that is pressed; the other one is whole.
	if style == "outline":
		return [(disc, 1), (rest, DIM), (arms, 1)]
	return [(white, 1), (rest + arms, DIM)]


def stick(style, part):
	"""The 3D Control Pad's stick from above: the Steam Controller's round pad, whose thumb is in the middle or on a side."""
	loops = glyph("steam_pad_" + (part or "center"))[0]
	if style == "outline":
		return [(loops, 1)]
	disc = wide(glyph("xbox_button_a")[0], BODY_LEAST)[0]
	if not part:
		return [(disc + [min(loops, key=lambda loop: bounds([loop])[2])], 1)]
	# The glyph has the well without the thumb, so the thumb is the edge that isn't the well's own, closed by an arc of it.
	well = flat(min(loops, key=lambda loop: bounds([loop])[2] - bounds([loop])[0] + bounds([loop])[3] - bounds([loop])[1]))
	inside = [math.hypot(x - MIDDLE, y - MIDDLE) < WELL_SIDE - WELL_NEAR for x, y in well]
	first = next(i for i in range(len(well)) if inside[i] and not inside[i - 1])
	edge = [p for p, i in zip(well[first:] + well[:first], inside[first:] + inside[:first]) if i]
	begin, end = (math.atan2(y - MIDDLE, x - MIDDLE) for x, y in (edge[-1], edge[0]))
	turn = (end - begin + math.pi) % (2 * math.pi) - math.pi
	angles = [begin + turn * i / WELL_LINES for i in range(WELL_LINES + 1)]
	arc = [(MIDDLE + WELL_SIDE * math.cos(angle), MIDDLE + WELL_SIDE * math.sin(angle)) for angle in angles]
	return [(disc + [edge + arc], 1)]


def mouse(style, pressed, size):
	"""The mouse, with a button pressed or none."""
	white, red = glyph(("mouse_" + pressed if pressed else "mouse") + ("_outline" if style == "outline" else ""))
	if style == "outline":
		return whole(white, size)
	# The white mouse is in parts, with nothing between them: behind it goes the outline's whole shape, which is a little larger.
	# The button that is pressed keeps its edge; the middle one is too small for one.
	parts = [behind("mouse_outline"), (white, 1)] + ([(red + inner(red, MOUSE_EDGE), 1)] if red and pressed != "scroll" else [])
	if size:
		# All of its parts by the whole shape's sides, or they would come apart.
		place = on_dots(bounds(parts[0][0]), size)
		parts = [(moved(loops, place), how) for loops, how in parts]
	return parts


def behind(source, across=1.0):
	"""The outside of a glyph as ink, for one whose parts have nothing between them. Only for the dots: an SVG is clear there."""
	loops = glyph(source)[0]
	outside = max(loops, key=lambda loop: (bounds([loop])[2] - bounds([loop])[0]) * (bounds([loop])[3] - bounds([loop])[1]))
	return moved([outside], lambda x, y: (MIDDLE + (x - MIDDLE) * across, MIDDLE + (y - MIDDLE) * across)), 0


def start_wide(style, size=None):
	"""START in a picture twice as wide, 128 by 64: at 16 dots the word doesn't fit in the others' width."""
	body, word = wide(glyph("xbox_button_start" + ("_outline" if style == "outline" else ""))[0], BODY_LEAST)
	# The body is a half circle at each end of a rectangle: the two halves go apart, so its ends stay round, and its outline as
	# thick at them as above and below. The middle of 128 is SIDE.
	def longer(x, y):
		return SIDE + (x - MIDDLE) * WIDE_GROW + math.copysign(WIDE_APART, x - MIDDLE), MIDDLE + (y - MIDDLE) * WIDE_GROW
	body = moved(body, longer)
	word = moved(word, lambda x, y: (SIDE + (x - MIDDLE) * WIDE_WORD, MIDDLE + (y - MIDDLE) * WIDE_WORD))
	if size:
		# As marks_fitted's: an even number of dots high.
		_, y0, _, y1 = bounds(word)
		high = 2 * nearest((y1 - y0) / GLYPH * size[1] / 2) * GLYPH / size[1]
		word = moved(word, lambda x, y: (x, MIDDLE + (y - MIDDLE) * high / (y1 - y0)))
	return [(body + word, 1)]


def picture(name, style, size=None):
	"""A picture's layers; for a size in dots, with its sides and its letter on whole ones."""
	base, _, part = name.partition("_")
	if name == "start":
		return whole(glyph("xbox_button_start" + ("_outline" if style == "outline" else ""))[0], size)
	if name in ("up", "right", "down", "left"):
		return on_body("xbox_button_a", style, arrow(("right", "down", "left", "up").index(name)), size)
	if name in ("l", "r"):
		return on_body("xbox_%sb" % name, style, letter(name), size)
	if base == "trigger":
		return on_body("xbox_%st" % part, style, letter(part), size, TRIGGER_LETTER)
	if base == "dpad":
		return dpad(style, part)
	if base == "stick":
		return stick(style, part)
	if name == "mouse_move":
		return [behind("mouse_outline", MOUSE_MOVED), (glyph(name)[0], 1)]
	if base == "mouse":
		return mouse(style, "scroll" if part == "middle" else part, size)
	if name == "pad":
		return pad_glyph(style)
	return on_body("xbox_button_a", style, letter(name), size)


def svg(layers, width=SIDE, height=SIDE):
	"""A picture's layers as an SVG file, white on clear."""
	paths = "".join('\t<path fill="#FFFFFF" fill-rule="evenodd"%s d="%s"/>\n' % ("" if white == 1 else ' fill-opacity="%g"' % white,
	    path_text(loops)) for loops, white in layers if white)
	return '<svg width="%d" height="%d" viewBox="0 0 %d %d" xmlns="http://www.w3.org/2000/svg">\n%s</svg>\n' % (width, height, width, height, paths)


# ---------------------------------------------------------------- the pad
# In dots of a picture of 224 rows over 4:3, where a circle is 15/14 as wide as it is high.

PAD = (280, 184)
WIDER = 15 / 14
BODY, FACE, FACE_EDGE, EDGE, WELL, WELL_EDGE, KEY, WORDS = 44, 58, 92, 176, 26, 120, 84, 236
LIT, LIT_EDGE = 200, 255
# The buttons' middles and half their heights, and how high their letters are.
KEYS = {"a": (188, 119, 9), "b": (211, 108, 9), "c": (235, 98, 9), "x": (179, 96, 7), "y": (199, 86, 7), "z": (220, 77, 7)}
SHOULDERS = {"l": (76, 27), "r": (204, 27)}
START = (140, 100)
CROSS_AT, ARM, REACH = (74, 98), 6.5, 19
LETTER, SMALL_LETTER = 9, 7.5
# How much more a letter counts than the dots it covers, so that the edges of its strokes aren't too grey to read.
LETTER_GAIN = 1.3
# The well around the cross, half its height.
CROSS_WELL = 26
# The pad as a glyph: how much of its picture is as wide as the glyph, which is the shell and its edge, and the row that goes
# to the glyph's middle; how much larger its buttons are than the pad's own, and START, to show at 16 dots; and its
# outline's thickness.
GLYPH_PAD, GLYPH_ROW = 266, 97
GLYPH_KEY_MORE, GLYPH_START = 1, (5, 2)
GLYPH_LINE = 2
# The sheets the lit pieces come in: every button but the shoulders in one of 32x24, and the shoulders in one of 80x40.
PIECES = {"keys": (32, 24, BUTTONS[:11]), "shoulders": (80, 40, BUTTONS[11:])}


def curve(points, steps=16):
	"""A closed line through the points (Catmull-Rom's)."""
	out, n = [], len(points)
	for i in range(n):
		p = [points[(i + k - 1) % n] for k in range(4)]
		for s in range(steps):
			t = s / steps
			out.append(tuple(0.5 * (2 * p[1][k] + (p[2][k] - p[0][k]) * t + (2 * p[0][k] - 5 * p[1][k] + 4 * p[2][k] - p[3][k]) * t * t
			    + (3 * p[1][k] - p[0][k] - 3 * p[2][k] + p[3][k]) * t ** 3) for k in (0, 1)))
	return out


def mirrored(half):
	"""A line down one half of the pad, and back up the other."""
	return half + [(PAD[0] - x, y) for x, y in half[::-1] if x != PAD[0] / 2]


def circle(x, y, r, across=WIDER, steps=48):
	"""A circle on the television, of half a height r, or an oval that is across times as wide as it is high."""
	return [(x + r * across * math.cos(2 * math.pi * i / steps), y + r * math.sin(2 * math.pi * i / steps)) for i in range(steps)]


def shoulder(name):
	"""L or R, whose lower part is behind the shell."""
	half = [(44, 48), (48, 32), (60, 22), (82, 19), (100, 22), (108, 34), (108, 48)]
	return curve(half if name == "l" else [(PAD[0] - x, y) for x, y in half])


def shell():
	"""The pad's outside."""
	return curve(mirrored([(140, 37), (112, 38), (86, 33), (56, 38), (30, 60), (13, 96), (8, 136), (17, 165), (39, 176), (64, 168),
	    (92, 147), (118, 137), (140, 135)]))


def face():
	"""The raised part that the buttons are on."""
	return curve(mirrored([(140, 47), (100, 47), (62, 50), (38, 70), (25, 102), (24, 128), (40, 146), (68, 144), (96, 131), (120, 124),
	    (140, 123)]))


def cross(arms=("up", "right", "down", "left")):
	"""The cross with its four arms, or one arm of it down to the middle."""
	a, b = ARM, REACH
	quarter = {"up": [(-a, -a), (-a, -b), (a, -b), (a, -a)], "right": [(a, -a), (b, -a), (b, a), (a, a)], "down": [(a, a), (a, b), (-a, b), (-a, a)],
		"left": [(-a, a), (-b, a), (-b, -a), (-a, -a)]}
	x, y = CROSS_AT
	return [(x + px * WIDER, y + py) for arm in arms for px, py in quarter[arm]]


def start():
	return circle(*START, 4, 11 / 4)


def key_shape(name):
	"""The points of a button of the pad, by its name in BUTTONS."""
	if name in KEYS:
		return circle(*KEYS[name])
	if name in SHOULDERS:
		return shoulder(name)
	return start() if name == "start" else cross((name,))


def pad_letter(name):
	"""A letter of the pad, as the glyphs' own, over its button."""
	x, y = KEYS[name][:2] if name in KEYS else SHOULDERS[name]
	marks = letter(name)
	x0, y0, x1, y1 = bounds(marks)
	size = (SMALL_LETTER if name in "xyz" else LETTER) / (y1 - y0)
	return moved(marks, lambda px, py: (x + (px - (x0 + x1) / 2) * size * WIDER, y + (py - (y0 + y1) / 2) * size))


def pad_shapes():
	"""What the pad is made of, from the back to the front: the points, how bright it is, its edge, and how thick that is."""
	out = [([(136, 0), (144, 0), (144, 22), (149, 40), (131, 40), (136, 22)], BODY, EDGE, 1.2)]
	out += [(shoulder(name), KEY, EDGE, 1.6) for name in SHOULDERS]
	out += [(shell(), BODY, EDGE, 2), (face(), FACE, FACE_EDGE, 1), (circle(*CROSS_AT, CROSS_WELL), WELL, WELL_EDGE, 1.2), (cross(), KEY, EDGE, 1.4),
		(start(), KEY, EDGE, 1.2)]
	return out + [(circle(*KEYS[name]), KEY, EDGE, 1.6) for name in KEYS]


def pad_glyph(style):
	"""The pad as one more picture of the set, 52 across: its outline, with its buttons as holes or as dots."""
	size = WITH_ARROWS / GLYPH_PAD
	def small(points, by=0.0):
		x0, y0, x1, y1 = bounds([points])
		across, down = 1 - 2 * by / size / (x1 - x0), 1 - 2 * by / size / (y1 - y0)
		x, y = (x0 + x1) / 2, (y0 + y1) / 2
		return [(MIDDLE + (x + (px - x) * across - PAD[0] / 2) * size, MIDDLE + (y + (py - y) * down - GLYPH_ROW) * size) for px, py in points]
	marks = [small(cross())] + [small(circle(x, y, r + GLYPH_KEY_MORE)) for x, y, r in KEYS.values()] + [small(circle(*START, *GLYPH_START))]
	return [([small(shell())] + ([small(shell(), GLYPH_LINE)] if style == "outline" else []) + marks, 1)]


# ---------------------------------------------------------------- dots

def covered(loops, place, size, rule="evenodd"):
	"""How much of each dot the loops cover, 0 to 255."""
	whole = (size[0] * OVER, size[1] * OVER)
	mask = Image.new("1", whole)
	for loop in loops:
		one = Image.new("1", whole)
		ImageDraw.Draw(one).polygon([tuple(v * OVER for v in place(x, y)) for x, y in flat(loop)], fill=1)
		mask = ImageChops.logical_xor(mask, one) if rule == "evenodd" else ImageChops.logical_or(mask, one)
	return list(mask.convert("L").resize(size, Image.BOX).tobytes())


def shade(value):
	"""1 to 15 for 0.0 to 1.0."""
	return 1 + min(SHADES - 1, max(0, int(value * (SHADES - 1) + 0.5)))


def dots(layers, size, place):
	"""A picture's dots at a size: place gives where one of its points goes, in dots."""
	light = [0.0] * (size[0] * size[1])
	for loops, white in layers:
		light = [v + (white - v) * c / FULL for v, c in zip(light, covered(loops, place, size))]
	there = covered([loop for loops, _ in layers for loop in loops], place, size, "all")
	return [shade(v) if c >= COVERED * FULL else 0 for v, c in zip(light, there)]


def sheet(style, size):
	"""The rows of a style's sheet at a size."""
	rows = [[0] * (size[0] * ACROSS) for _ in range(size[1] * -(-len(NAMES) // ACROSS))]
	for i, name in enumerate(NAMES):
		box = WITH_ARROWS if name in ("mouse_move", "pad") else GLYPH
		def place(x, y):
			return ((x - MIDDLE) / box + 0.5) * size[0], ((y - MIDDLE) / box + 0.5) * size[1]
		picked = dots(picture(name, style, size), size, place)
		for y in range(size[1]):
			x = i % ACROSS * size[0]
			rows[i // ACROSS * size[1] + y][x:x + size[0]] = picked[y * size[0]:(y + 1) * size[0]]
	return rows


def start_rows(style, size):
	"""START's wide picture, two of the others' across."""
	double = (2 * size[0], size[1])
	def place(x, y):
		return ((x - SIDE) / (2 * GLYPH) + 0.5) * double[0], ((y - MIDDLE) / GLYPH + 0.5) * double[1]
	picked = dots(start_wide(style, size), double, place)
	return [picked[y * double[0]:(y + 1) * double[0]] for y in range(double[1])]


def pad_draw(shapes, marks, box, least=FULL // 2 + 1):
	"""Shapes with an edge, and the letters over them, as the dots of a box of the pad's picture: the ones covered by least of
	FULL."""
	x0, y0, width, height = box
	whole = (width * OVER, height * OVER)
	light, there = Image.new("L", whole), Image.new("L", whole)
	pens = ImageDraw.Draw(light), ImageDraw.Draw(there)
	for points, bright, edge, thick in shapes:
		points = [((x - x0) * OVER, (y - y0) * OVER) for x, y in points]
		for pen, colours in zip(pens, ((bright, edge), (FULL, FULL))):
			pen.polygon(points, fill=colours[0])
			pen.line(points + points[:2], fill=colours[1], width=round(thick * OVER), joint="curve")
	values = [float(v) for v in light.resize((width, height), Image.BOX).tobytes()]
	for loops, bright in marks:
		over = covered(loops, lambda x, y: (x - x0, y - y0), (width, height))
		values = [v + (bright - v) * min(FULL, c * LETTER_GAIN) / FULL for v, c in zip(values, over)]
	there = there.resize((width, height), Image.BOX).tobytes()
	return [[shade(values[y * width + x] / FULL) if there[y * width + x] >= least else 0 for x in range(width)] for y in range(height)]


def pad_rows():
	"""The rows of the pad with nothing held."""
	return pad_draw(pad_shapes(), [(pad_letter(name), WORDS) for name in (*KEYS, *SHOULDERS)], (0, 0, *PAD))


def piece_box(name):
	"""Where a lit piece's picture goes on the pad: its button's middle is the picture's."""
	width, height = next(p[:2] for p in PIECES.values() if name in p[2])
	x0, y0, x1, y1 = bounds([key_shape(name)])
	return round((x0 + x1 - width) / 2), max(0, round((y0 + y1 - height) / 2)), width, height


def piece_rows(kind):
	"""The lit pieces of a sheet, side by side. A shoulder is behind the shell, which hides its lower part: the dots
	that the shell covers whole aren't in it, and the ones of its edge are."""
	width, height, names = PIECES[kind]
	rows = [[] for _ in range(height)]
	for name in names:
		box = piece_box(name)
		marks = [(pad_letter(name), 0)] if name in KEYS or name in SHOULDERS else []
		piece = pad_draw([(key_shape(name), LIT, LIT_EDGE, 2)] + ([(shell(), BODY, EDGE, 2)] if name in SHOULDERS else []), marks, box)
		if name in SHOULDERS:
			front = pad_draw([(shell(), FULL, FULL, 2)], [], box, FULL - 1)
			piece = [[0 if f else p for p, f in zip(*line)] for line in zip(piece, front)]
		for row, line in zip(rows, piece):
			row += line
	return rows


def pad_svg():
	"""The pad as an SVG file, in its greys."""
	def grey(v):
		return "#%02X%02X%02X" % ((v,) * 3)
	paths = ["\t<path fill=\"%s\" stroke=\"%s\" stroke-width=\"%g\" stroke-linejoin=\"round\" d=\"%s\"/>\n" % (grey(bright), grey(edge), thick,
	    path_text([points])) for points, bright, edge, thick in pad_shapes()]
	paths += ["\t<path fill=\"%s\" fill-rule=\"evenodd\" d=\"%s\"/>\n" % (grey(WORDS), path_text(pad_letter(name))) for name in (*KEYS, *SHOULDERS)]
	return '<svg width="%d" height="%d" viewBox="0 0 %d %d" xmlns="http://www.w3.org/2000/svg">\n%s</svg>\n' % (*PAD, *PAD, "".join(paths))


# ---------------------------------------------------------------- files

def png(rows):
	"""A PNG of 16 colours, 4 bits a dot, in stored blocks: packed, its bytes would be those of a version of zlib."""
	def chunk(kind, data):
		return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data) & 0xFFFFFFFF)
	ramp = [INK + (WHITE - INK) * i / (SHADES - 1) for i in range(SHADES)]
	colours = [(0, 0, 0)] + [(round(v) << 3 | round(v) >> 2,) * 3 for v in ramp]
	# Two dots a byte, the first in the high half.
	raw = b"".join(b"\0" + bytes(row[x] << 4 | row[x + 1] for x in range(0, len(row), 2)) for row in rows)
	blocks = [raw[i:i + STORED_MOST] for i in range(0, len(raw), STORED_MOST)]
	stored = b"\x78\x01" + b"".join(struct.pack("<BHH", i == len(blocks) - 1, len(b), len(b) ^ 0xFFFF) + b for i, b in enumerate(blocks))
	stored += struct.pack(">I", zlib.adler32(raw) & 0xFFFFFFFF)
	return b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", len(rows[0]), len(rows), 4, 3, 0, 0, 0)) + chunk(b"PLTE",
	    bytes(v for c in colours for v in c)) + chunk(b"tRNS", b"\0") + chunk(b"IDAT", stored) + chunk(b"IEND", b"")


def header():
	"""button_art.h."""
	lines = ["""/**
 *    Name:         button_art.h
 *    Description:  The Saturn's buttons as art (#1191), for the prompts and the controls page of a game: each picture's
 *                  number in the sheets that saturn_add_button_art() converts, the button that each one shows, where each
 *                  lit piece goes on the pad, and the sheets in other colours. Written by make_buttons.py, which draws
 *                  them: a change goes there.
 *    Version:      0.1.0
 *    Created:      29-12-2026
 *    Author:       Sebastian Toyos
 */

#ifndef BUTTON_ART_H
#define BUTTON_ART_H

#include <stdint.h>
#include <input.h>

/** The pictures, by their frame in a sheet of either style. The first BUTTON_ART_BUTTONS are the pad's buttons, in the
 * order of button_art_pieces too. START is also in a sheet of its own, twice as wide, for the sizes where its word doesn't
 * fit in the others' width. */
typedef enum button_art {"""]
	about = {"start": "START.", "l": "The pad's left shoulder button.", "r": "The pad's right shoulder button.",
		"trigger_l": "The 3D Control Pad's left trigger.", "trigger_r": "The 3D Control Pad's right trigger.",
		"dpad": "The cross, with nothing pressed.", "dpad_horizontal": "The cross, left and right.",
		"dpad_vertical": "The cross, up and down.", "stick": "The 3D Control Pad's stick, let go.",
		"mouse": "The mouse, with nothing pressed.", "mouse_move": "The mouse, moved.", "pad": "The whole pad."}
	sides = {"dpad": "The cross, with %s pressed.", "stick": "The stick, pushed %s.", "mouse": "The mouse's %s button."}
	for name in NAMES:
		base, _, part = name.partition("_")
		if name in about:
			text = about[name]
		elif base in sides:
			text = sides[base] % part
		else:
			text = "The button %s." % name.upper() if len(name) == 1 else "The cross's %s, as a button." % name
		lines += ["\t/** %s */" % text, "\tBUTTON_ART_%s," % name.upper()]
	lines += ["""\t/** How many pictures there are. */
	BUTTON_ART_COUNT
} button_art_t;

/** The pad's buttons: the first pictures, and the pieces that light on the pad. */
#define BUTTON_ART_BUTTONS %d

/** The bits of input_device_t's held and pressed that each picture shows, by button_art_t: any of them. 0 for the ones that
 * no button is, the stick's and the mouse's movement among them. */
static const uint32_t button_art_inputs[BUTTON_ART_COUNT] = {""" % len(BUTTONS)]
	# In their order and not by [BUTTON_ART_A] =, which C++ doesn't have.
	lines += ["\t/* %s */ %s," % (name, INPUTS.get(name, "0")) for name in NAMES]
	lines += ["""};

/** A piece of the pad when it is lit: its picture, and its place over button_art_pad, from the corner of each. */
typedef struct button_art_piece {
	/** 1 for a frame of button_art_pad_shoulders, 0 for one of button_art_pad_keys. */
	uint8_t shoulder;
	/** The frame of its sheet. */
	uint8_t frame;
	/** How far to the right of the pad's corner it goes, in dots. */
	uint8_t x;
	/** How far under it, in dots. */
	uint8_t y;
} button_art_piece_t;

/** The pad's lit pieces, by button_art_t's first BUTTON_ART_BUTTONS. */
static const button_art_piece_t button_art_pieces[BUTTON_ART_BUTTONS] = {"""]
	for name in BUTTONS:
		shoulders, names = next((i, p[2]) for i, p in enumerate(PIECES.values()) if name in p[2])
		lines += ["\t/* %s */ { %d, %d, %d, %d }," % (name, shoulders, names.index(name), *piece_box(name)[:2])]
	return "\n".join(lines) + """
};

/** How many colours a sheet's palette has. */
#define BUTTON_ART_COLORS %d
/** The level of a sheet's ink, of the 5 bits that a channel has. */
#define BUTTON_ART_INK %d
/** The level of its white. */
#define BUTTON_ART_WHITE %d
/** A channel's bits in a colour. */
#define BUTTON_ART_CHANNEL_BITS 5
/** A channel's largest level, which is its mask too. */
#define BUTTON_ART_CHANNEL_MAX ((1 << BUTTON_ART_CHANNEL_BITS) - 1)
/** Red, green and blue. */
#define BUTTON_ART_CHANNELS 3
/** The bit that says that a word is a colour, and not a number of one (VDP1 User's Manual ST-013-R3, 6.3, p. 91). */
#define BUTTON_ART_RGB 0x8000
/** A colour of a sheet's palette, each channel from 0 to 31. */
#define BUTTON_ART_COLOR(red, green, blue) ((uint16_t)(BUTTON_ART_RGB | ((blue) << (2 * BUTTON_ART_CHANNEL_BITS)) | \\
    ((green) << BUTTON_ART_CHANNEL_BITS) | (red)))

/**
 * Writes a sheet's palette in other colours, for a button that is lit, off, or of its own colour: the sheets are greys, and
 * each one becomes as much of the light colour as it is white. The clear colour stays clear.
 *
 * @code
 * uint16_t red[BUTTON_ART_COLORS];
 * button_art_colors_set(red, button_art_fill_palette, BUTTON_ART_COLOR(0, 0, 0), BUTTON_ART_COLOR(31, 6, 6));
 * @endcode
 *
 * @param to      The palette to write, BUTTON_ART_COLORS words.
 * @param palette A sheet's own: button_art_fill_palette, button_art_pad_palette and the rest.
 * @param dark    What the ink becomes, a BUTTON_ART_COLOR().
 * @param light   What the white becomes, another.
 */
static inline void
button_art_colors_set(uint16_t *to, const uint16_t *palette, uint16_t dark, uint16_t light)
{
	for (int i = 0; i < BUTTON_ART_COLORS; i++) {
		/* The three channels of a grey are the same, so red is its level. */
		const int level = (palette[i] & BUTTON_ART_CHANNEL_MAX) - BUTTON_ART_INK;
		int color = BUTTON_ART_RGB;

		for (int channel = 0; channel < BUTTON_ART_CHANNELS; channel++) {
			const int shift = channel * BUTTON_ART_CHANNEL_BITS;
			const int from = (dark >> shift) & BUTTON_ART_CHANNEL_MAX;
			const int into = (light >> shift) & BUTTON_ART_CHANNEL_MAX;

			color |= (from + (((into - from) * level) / (BUTTON_ART_WHITE - BUTTON_ART_INK))) << shift;
		}
		to[i] = (palette[i] == 0) ? 0 : (uint16_t)color;
	}
}

#endif
""" % (SHADES + 1, INK, WHITE)


def files():
	"""Every file this script writes: its name, and its bytes."""
	out = {}
	for style in STYLES:
		for name in NAMES:
			out["%s/%s.svg" % (style, name)] = svg(picture(name, style)).encode()
		for size in SIZES:
			out["%s_%d.png" % (style, size[0])] = png(sheet(style, size))
			out["%s_start_%d.png" % (style, size[0])] = png(start_rows(style, size))
		out["%s/start_wide.svg" % style] = svg(start_wide(style), 2 * SIDE).encode()
	out["pad.svg"] = pad_svg().encode()
	out["pad.png"] = png(pad_rows())
	for kind in PIECES:
		out["pad_%s.png" % kind] = png(piece_rows(kind))
	out["button_art.h"] = header().encode()
	return out


def check(control):
	"""0 if what is beside the script is what it draws. control: a dot of a sheet changed in memory, which has to be found."""
	drawn = files()
	if control:
		rows = sheet("fill", SIZES[0])
		rows[CONTROL_DOT[1]][CONTROL_DOT[0]] ^= 1
		drawn["fill_16.png"] = png(rows)
	wrong = [name for name, data in drawn.items() if not (HERE / name).is_file() or (HERE / name).read_bytes() != data]
	there = {p.relative_to(HERE).as_posix() for style in STYLES for p in (HERE / style).glob("*")} | {p.name for p in HERE.glob("*.png")}
	wrong += sorted(there - set(drawn))
	for name in wrong:
		print("differs: " + name)
	print("%s: %d files, %d differ" % ("FAIL" if wrong else "ok", len(drawn), len(wrong)))
	return 1 if wrong else 0


def main():
	parser = argparse.ArgumentParser(description="Draws the Saturn's buttons.")
	parser.add_argument("--check", action="store_true", help="compare what is beside the script with what it draws")
	parser.add_argument("--control", action="store_true", help="with --check: a dot changed, which has to fail")
	parser.add_argument("--size", help="WxH: only the two sheets, at this size")
	parser.add_argument("--out", type=Path, default=HERE, help="where to write")
	args = parser.parse_args()
	if args.check:
		return check(args.control)
	if args.size:
		size = tuple(int(v) for v in args.size.split("x"))
		if len(size) != 2 or min(size) < CHARACTER_STEP or size[0] % CHARACTER_STEP:
			parser.error("--size is WxH, each %d at least, and W a multiple of it, as a VDP1 character's width is" % CHARACTER_STEP)
		if args.out == HERE:
			parser.error("--size takes --out: the folder of the script holds only its own sizes")
		out = {"%s_%s.png" % (style, args.size): png(sheet(style, size)) for style in STYLES}
	else:
		out = files()
	for name, data in out.items():
		path = args.out / name
		path.parent.mkdir(parents=True, exist_ok=True)
		path.write_bytes(data)
	print("%d files in %s" % (len(out), args.out))
	return 0


if __name__ == "__main__":
	sys.exit(main())
