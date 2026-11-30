# Name:         modes_rules.py
# Description:  The display modes test's rules (#128). From scenes.h alone works out each mode's frame: its size from
#               TVMD (ST-058-R2 pp. 16-17: the dots, the lines, twice them in double-density interlace, 480 on the
#               exclusive monitor), the planes by the planes test's rules, and the VDP1's frame buffer of the scene's
#               sprites, polygon and line in the frame buffer the width takes (VDP1 User's Manual Table 4.2: 16 bits at
#               320 and 352, 8 at 640 and 704, the word's low byte), read by the sprite type sprite_format picks
#               (Figure 9.1, sprite_types_rules.py's table), over and under the planes.
# Version:      0.1.1
# Created:      26-11-2026
# Modified:     29-11-2026
# Author:       Sebastian Toyos

import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.dirname(HERE))
sys.path.insert(0, os.path.join(os.path.dirname(HERE), "planes"))
sys.path.insert(0, os.path.join(os.path.dirname(HERE), "layer2d"))
sys.path.insert(0, os.path.join(os.path.dirname(HERE), "sprite_types"))
from chipcheck import read_scene
import planes
import planes_rules
import sprite_types_rules

ITEM_FIELDS = 7
SPRITE, POLYGON, LINE, RGB_SPRITE = 0, 1, 2, 3
WORD_MSB = 0x8000
CRAM_ENTRIES = 2048


def parse_scenes(path):
	"""scenes.h, with each scene's plane tables under the names planes_rules reads (they share one set)."""
	scene = read_scene(path)
	for n in range(scene["COUNT"]):
		for k in (0, 1):
			scene["s%d_nbg%d_tiles" % (n, k)] = scene["tiles"]
			scene["s%d_nbg%d_cells" % (n, k)] = scene["cells"]
			scene["s%d_nbg%d_palettes" % (n, k)] = scene["nbg%d_palette" % k]
	return scene


def _get(scene, n, key):
	return scene["S%d_%s" % (n, key)]


def size(scene, n):
	"""TVMD (pp. 16-17): HRESO's dots; VRESO's lines, twice in double-density interlace (LSMD 3), 480 on the exclusive
	monitor (HRESO 4 to 7)."""
	hreso, vreso, lsmd = _get(scene, n, "HRESO"), _get(scene, n, "VRESO"), _get(scene, n, "LSMD")
	width = {0: 320, 1: 352, 2: 640, 3: 704}[hreso & 3]
	if hreso >= 4:
		return width, 480
	return width, {0: 224, 1: 240, 2: 256}[vreso] * (2 if lsmd == 3 else 1)


def sprite_type(scene, n):
	"""The type sprite_format.h picks (its header's rule, worked out here apart): the first of 0 to 7, or 8 to F for an
	8-bit frame buffer, holding 2 priority levels, 1 ratio and 16 colours, with RGB beside palette at 16 bits."""
	byte = bool(_get(scene, n, "BYTE"))
	for t in (range(8, 16) if byte else range(8)):
		pr, prs, cc, ccs, sd, dc = sprite_types_rules.layout(t, not byte)
		if (1 << pr) >= 2 and (1 << cc) >= 1 and dc >= 4:
			return t
	raise ValueError("no type")


def items(scene, n):
	f = scene["s%d_items" % n]
	return [f[i * ITEM_FIELDS:(i + 1) * ITEM_FIELDS] for i in range(_get(scene, n, "ITEMS"))]


def colour_word(scene, n, level, bank):
	t = sprite_type(scene, n)
	pr, prs, cc, ccs, sd, dc = sprite_types_rules.layout(t, not _get(scene, n, "BYTE"))
	return (level << prs) | bank


def framebuffer(scene, n):
	"""{(x, y): word}: the items drawn deepest first (draw_list.h: depth i + 1), clipped to the display (the system
	clip draw_list_begin takes from it); an 8-bit frame buffer keeps the word's low byte."""
	w, h = size(scene, n)
	byte = bool(_get(scene, n, "BYTE"))
	fb = {}

	def put(x, y, word):
		if 0 <= x < w and 0 <= y < h:
			fb[(x, y)] = (word & 0xFF) if byte else word

	for kind, x0, y0, x1, y1, level, bank in reversed(items(scene, n)):
		cw, ch = scene["CHAR_W"], scene["CHAR_H"]
		if kind == SPRITE:
			word = colour_word(scene, n, level, bank)
			for v in range(ch):
				for u in range(cw):
					put(x0 + u, y0 + v, word | (1 + (u // 4 + 3 * (v // 4)) % 14))
		elif kind == RGB_SPRITE:
			for v in range(ch):
				for u in range(cw):
					put(x0 + u, y0 + v, scene["rgb_char"][v * cw + u])
		elif kind == POLYGON:
			word = colour_word(scene, n, level, bank)
			for y in range(y0, y1 + 1):
				for x in range(x0, x1 + 1):
					put(x, y, word)
		else:
			word = colour_word(scene, n, level, bank)
			for x in range(x0, x1 + 1):
				put(x, y0, word)
	return fb


def _rgb555(word):
	return (word & 0x1F, (word >> 5) & 0x1F, (word >> 10) & 0x1F)


def decode(scene, n, word):
	"""A frame buffer dot: (colour, priority number). RGB at 16 bits beside palette reads priority register 0."""
	byte = bool(_get(scene, n, "BYTE"))
	numbers = [scene["NUMBER0"], scene["NUMBER1"]]
	if not byte and word & WORD_MSB:
		return _rgb555(word), numbers[0]
	pr, prs, cc, ccs, sd, dc = sprite_types_rules.layout(sprite_type(scene, n), not byte)
	level = (word >> prs) & ((1 << pr) - 1)
	code = word & ((1 << dc) - 1)
	pal = scene["sprite_palette"]
	return _rgb555(pal[(scene["SPRITE_CRAM"] + code) % CRAM_ENTRIES - scene["SPRITE_CRAM"]]), numbers[level]


def frame(scene, n):
	"""The frame: the planes, and each sprite dot over or under them by its priority number."""
	ps = planes_rules.planes(scene, n)
	lay = planes_rules.layout(scene, n)["nbg"]
	order = sorted((k for k in range(4) if ps[k] is not None), key=lambda k: -ps[k]["priority"])
	back = (scene["BACK_R"], scene["BACK_G"], scene["BACK_B"])
	fb = framebuffer(scene, n) if _get(scene, n, "SPRITES") else {}
	w, h = size(scene, n)
	rows = []
	for y in range(h):
		row = []
		for x in range(w):
			under, under_prio = back, 0
			for k in order:
				c = planes.dot_five(ps[k], lay[k], x, y)
				if c is not None:
					under, under_prio = c, ps[k]["priority"]
					break
			colour = under
			word = fb.get((x, y))
			if word is not None:
				c, number = decode(scene, n, word)
				if number > under_prio:
					colour = c
			row.append(colour)
		rows.append(row)
	return rows
