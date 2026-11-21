# Name:         sprites.py
# Description:  The 2D layer test's VDP1 rules (#120): from scene.h alone, where the layer places the
#               characters, lookup tables and Gouraud tables, the command list it must write (sorted by depth,
#               every table byte for byte), and the VDP1 frame buffer that list draws: exact where the
#               VDP1 User's Manual (ST-013-R3) makes it exact (unscaled sprites, whole pixels, axis-aligned
#               edges), undecided elsewhere, with regions inside what is undecided whose colour is known.
#               rules.py turns the frame buffer into the frame. It never looks at any emulator output.
# Version:      0.1.0
# Created:      21-11-2026
# Modified:     21-11-2026
# Author:       Sebastian Toyos

import os
import sys

sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
from chipcheck import CMD, TABLE_SIZE

# scene.h's SCENE_KIND_*: draw_list's forms, then its shapes.
NORMAL, SCALED_ZOOM, SCALED_CORNERS, DISTORTED, POLYGON, POLYLINE, LINE = range(7)
SHAPES = (POLYGON, POLYLINE, LINE)

# VDP1 User's Manual (ST-013-R3), Table 6.1, p. 71: CMDCTRL Comm (bits 3-0) of each kind. A scaled sprite
# is one command whichever way it is placed; CMDCTRL ZP (bits 11-8) tells them apart (§6.1, p. 73).
COMM = {NORMAL: 0x0, SCALED_ZOOM: 0x1, SCALED_CORNERS: 0x1, DISTORTED: 0x2, POLYGON: 0x4, POLYLINE: 0x5,
	LINE: 0x6}
CTRL_ZP_SHIFT = 8
# CMDCTRL ZP (Figure 6.1, p. 73): the zoom point's column (left, centre, right) and row (upper, centre, lower).
ZP_LEFT, ZP_CENTRE_X, ZP_RIGHT = (0x5, 0x9, 0xD), (0x6, 0xA, 0xE), (0x7, 0xB, 0xF)
ZP_UPPER, ZP_CENTRE_Y, ZP_LOWER = (0x5, 0x6, 0x7), (0x9, 0xA, 0xB), (0xD, 0xE, 0xF)
# CMDCTRL Dir (bits 5-4): horizontal inversion bit 4, vertical bit 5 (Figure 5.5, p. 66).
CTRL_DIR_H = 0x0010
CTRL_DIR_V = 0x0020
# CMDCTRL END (bit 15): the draw end command (Table 6.1, p. 71).
CTRL_END = 0x8000

# CMDPMOD (§6.3, p. 79): MON bit 15, HSS bit 12, Pclp bit 11, Clip bit 10, Cmod bit 9, Mesh bit 8, ECD bit 7,
# SPD bit 6, colour mode bits 5-3, colour calculation bits 2-0.
PMOD_MON = 0x8000
PMOD_PCLP = 0x0800
PMOD_MESH = 0x0100
PMOD_ECD = 0x0080
PMOD_SPD = 0x0040
PMOD_CM_SHIFT = 3
# A polygon, polyline or line has ECD and SPD 1 and colour mode 0 in its CMDPMOD (§7.7, p. 126; §7.8, p.
# 128; §7.9, p. 130: the command table figures show bits 7-6 as 1 and bits 5-3 as 0).
PMOD_SHAPE = PMOD_ECD | PMOD_SPD

# The transparent code with SPD 0: dot 0 in every colour mode (see _sprite_word's //?).
TRANSPARENT_DOT = 0

# scene.h's SCENE_FLAG_*.
FLAG_SPD, FLAG_ECD, FLAG_MESH, FLAG_MON, FLAG_PCLP = 1, 2, 4, 8, 16

# Colour calculation (§6.3, pp. 93-95).
CC_REPLACE, CC_SHADOW, CC_HALF_LUMINANCE, CC_HALF_TRANSPARENT, CC_GOURAUD = 0, 1, 2, 3, 4
CC_GOURAUD_HALF_LUMINANCE, CC_GOURAUD_HALF_TRANSPARENT = 6, 7
CC_GOURAUD_ANY = (CC_GOURAUD, CC_GOURAUD_HALF_LUMINANCE, CC_GOURAUD_HALF_TRANSPARENT)

# CMDSRCA, CMDCOLR (mode 1) and CMDGRDA hold a VDP1 VRAM address divided by 8 (Figure 8.3, p. 142).
ADDR_UNIT = 8
# CMDSIZE: the width / 8 in bits 13-8, the height in bits 7-0 (Table 8.5, p. 149).
SIZE_X_UNIT = 8
SIZE_MASK = 0x3FFF
# The vertex fields are 16-bit two's complement (§6.7, p. 105).
WORD = 0xFFFF

# Colour modes (§6.3, Colour Mode, p. 89): the bits of the dot a colour bank keeps, modes 0, 2, 3 and 4 (mode 2
# and 3 ignore the dot's upper 2 and 1 bits, p. 90).
DOT_MASK = {0: 0x0F, 2: 0x3F, 3: 0x7F, 4: 0xFF}
CM_LUT, CM_RGB = 1, 5
# An RGB word: MSB 1, then 5 bits of blue, green and red (§6.3, Mode 5, p. 90).
RGB_MSB = 0x8000
# A Gouraud table entry's channel of 10H changes nothing; the correction is the entry less 10H, the result
# clamped to 00H-1FH (§5.3, Table 5.3, p. 65).
GOURAUD_ZERO = 0x10
CHANNEL_MAX = 0x1F
# An RGB word's channels: red bits 4-0, green 9-5, blue 14-10.
CHANNEL_BITS = 5
# A lookup table is 16 words, 20H bytes on 20H-byte boundaries; a Gouraud table 4 words, 8 bytes on 8 (§3.3,
# Figure 3.2, p. 31).
LUT_SIZE = 0x20
GOURAUD_SIZE = 8

# The filler of the two list controls (main.c): a line at a point outside the system clip, depth 0.
FILLER_POINT = -1000
FILLER_DEPTH = 0
FILLER_COLOR = 0x8000

# How far from an edge the VDP1's own rasterisation is left undecided, and the side of a region box. The
# manual gives the drawing area of a scaled sprite (§6.1, p. 75) but not which dot of the character each
# frame buffer pixel takes, nor which pixels on a slanted edge are drawn.
EDGE_MARGIN = 1
REGION_INSET = 2
REGION_SIDE = 3
# How far a Gouraud corner region's colour may be from the corner's own, per channel: the scene's gradient
# changes a channel by at most 15 over 30 pixels, so 3 covers a box REGION_INSET + REGION_SIDE in.
GOURAUD_NEAR = 3


def rows(scene):
	"""scene_items as a list of dicts, one a row, in scene order: 'row' (its index), 'kind', 'depth', 'char',
	'cm', 'color', 'flip', 'zoom', 'points' (four (x, y) tuples), 'flags', 'cc', 'gouraud', named by
	scene.h's SCENE_F_* indices (scene["F_KIND"] and so on) and SCENE_ITEM_FIELDS."""
	n = scene["ITEM_FIELDS"]
	items = scene["items"]
	x0 = scene["F_X0"]
	out = []
	for r in range(len(items) // n):
		v = items[r * n:(r + 1) * n]
		out.append({
			'row': r,
			'kind': v[scene["F_KIND"]],
			'depth': v[scene["F_DEPTH"]],
			'char': v[scene["F_CHAR"]],
			'cm': v[scene["F_CM"]],
			'color': v[scene["F_COLOR"]],
			'flip': v[scene["F_FLIP"]],
			'zoom': v[scene["F_ZOOM"]],
			'points': [(v[x0 + 2 * i], v[x0 + 2 * i + 1]) for i in range(4)],
			'flags': v[scene["F_FLAGS"]],
			'cc': v[scene["F_CC"]],
			'gouraud': v[scene["F_GOURAUD"]],
		})
	return out


def layout(scene):
	# Each character takes WIDTH * HEIGHT * BITS / 8 bytes, rounded up to whole CHAR_BLOCKs, in scene order
	# from the texture region's start.
	"""Where the layer places things in VDP1 VRAM (#121's sprite_vram): {'chars': [offset of scene_char<N>
	for N in 0..CHAR_COUNT-1], 'luts': [offset of lookup table i], 'gouraud': [offset of Gouraud table i]}.
	The characters in order from TEXTURE_VRAM, each taking its size (WIDTH * HEIGHT * BITS / 8 bytes)
	rounded up to whole CHAR_BLOCKs; the lookup tables LUT_SIZE apart from LUT_VRAM; the Gouraud tables
	GOURAUD_SIZE apart from GOURAUD_VRAM."""
	off = scene["TEXTURE_VRAM"]
	chars = []
	for i in range(scene["CHAR_COUNT"]):
		chars.append(off)
		size = scene["CHAR%d_WIDTH" % i] * scene["CHAR%d_HEIGHT" % i] * scene["CHAR%d_BITS" % i] // 8
		off += -(-size // scene["CHAR_BLOCK"]) * scene["CHAR_BLOCK"]
	# A lookup table is sixteen words (a bank and a dot's code, §6.3, pp. 89-90): 32 bytes, one table size.
	luts = [scene["LUT_VRAM"] + TABLE_SIZE * i for i in range(scene["LUT_COUNT"])]
	# A Gouraud table is four words, one a vertex (Table 8.2, p. 141): 8 bytes.
	gouraud = [scene["GOURAUD_VRAM"] + 8 * i for i in range(scene["GOURAUD_COUNT"])]
	return {'chars': chars, 'luts': luts, 'gouraud': gouraud}


def list_order(scene, fill=0, rows_=None):
	"""The rows in the order the list holds them: sorted by depth, larger first, equal depths in scene order
	(a stable sort); then `fill` filler rows (dicts with kind LINE, depth FILLER_DEPTH, color FILLER_COLOR,
	both points (FILLER_POINT, FILLER_POINT), flags 0, cc 0, gouraud -1, row None). rows_ defaults to
	rows(scene)."""
	if rows_ is None:
		rows_ = rows(scene)
	# Larger depth first, equal depths in scene order: the sort is stable and negating the key keeps it so.
	out = sorted(rows_, key=lambda r: -r['depth'])
	filler = {'row': None, 'kind': LINE, 'depth': FILLER_DEPTH, 'color': FILLER_COLOR,
		'points': [(FILLER_POINT, FILLER_POINT), (FILLER_POINT, FILLER_POINT)], 'flags': 0, 'cc': 0,
		'gouraud': -1}
	for _ in range(fill):
		out.append(dict(filler))
	return out


def table_checks(scene, check, fill=0):
	"""The memory checks of every table the layer writes after the preamble: check(index, what, field, value,
	mask=0xFFFF) is called once a field, with index the table's number (3 for the first row of list_order),
	what "item <row>" ("filler" for a filler), field a key of chipcheck.CMD. Only the fields the command
	reads, each under the mask of the bits the manual defines:
	- CTRL, mask 0xFFFF: END 0, JP 0 (jump next, the tables are in order), ZP << 8 for SCALED_ZOOM, Dir bits
	  from flip (bit 0 horizontal -> CTRL_DIR_H, bit 1 vertical -> CTRL_DIR_V) for sprites, 0 for shapes, Comm.
	- PMOD, mask 0xFFFF: PMOD_MON, PMOD_PCLP, PMOD_MESH, PMOD_ECD, PMOD_SPD from the flags, cm << 3, cc; a shape
	  has PMOD_SHAPE and colour mode 0 whatever its flags say of ECD and SPD.
	- COLR: modes 0, 2, 3, 4 the colour bank; mode 1 layout's lut offset / ADDR_UNIT; mode 5 not read (no
	  check); a shape its color.
	- SRCA (sprites): layout's char offset / ADDR_UNIT. SIZE (sprites): (WIDTH // SIZE_X_UNIT) << 8 | HEIGHT
	  under SIZE_MASK.
	- The vertices of Table 6.6 (p. 105), each & WORD: NORMAL XA YA; SCALED_ZOOM XA YA (the zoom point's place)
	  XB YB (the width and height drawn); SCALED_CORNERS XA YA XC YC; DISTORTED, POLYGON, POLYLINE XA..YD;
	  LINE XA YA XB YB. points[i] is (X?, Y?) of vertex A, B, C, D in that order, except SCALED_CORNERS whose
	  points[1] is vertex C.
	- GRDA when cc is in CC_GOURAUD_ANY: layout's gouraud offset / ADDR_UNIT.
	Then the end: check(end_index, "end", "CTRL", CTRL_END, CTRL_END). Returns the end table's index."""
	lay = layout(scene)
	out = list_order(scene, fill=fill)
	for i, r in enumerate(out):
		index = 3 + i
		kind = r['kind']
		shape = kind in SHAPES
		what = "filler" if r['row'] is None else "item %d" % r['row']

		ctrl = COMM[kind]
		if kind == SCALED_ZOOM:
			ctrl |= r['zoom'] << CTRL_ZP_SHIFT
		if not shape:
			if r['flip'] & 1:
				ctrl |= CTRL_DIR_H
			if r['flip'] & 2:
				ctrl |= CTRL_DIR_V
		check(index, what, "CTRL", ctrl)

		flags = r['flags']
		pmod = 0
		if flags & FLAG_MON:
			pmod |= PMOD_MON
		if flags & FLAG_PCLP:
			pmod |= PMOD_PCLP
		if flags & FLAG_MESH:
			pmod |= PMOD_MESH
		if shape:
			pmod |= PMOD_SHAPE
		else:
			if flags & FLAG_ECD:
				pmod |= PMOD_ECD
			if flags & FLAG_SPD:
				pmod |= PMOD_SPD
			pmod |= r['cm'] << PMOD_CM_SHIFT
		pmod |= r['cc']
		check(index, what, "PMOD", pmod)

		if shape:
			check(index, what, "COLR", r['color'])
		elif r['cm'] == CM_LUT:
			check(index, what, "COLR", lay['luts'][r['color']] // ADDR_UNIT)
		elif r['cm'] != CM_RGB:
			check(index, what, "COLR", r['color'])

		if not shape:
			char = r['char']
			check(index, what, "SRCA", lay['chars'][char] // ADDR_UNIT)
			w = scene["CHAR%d_WIDTH" % char]
			h = scene["CHAR%d_HEIGHT" % char]
			check(index, what, "SIZE", (w // SIZE_X_UNIT) << 8 | h, SIZE_MASK)

		p = r['points']
		if kind == NORMAL:
			check(index, what, "XA", p[0][0] & WORD)
			check(index, what, "YA", p[0][1] & WORD)
		elif kind == SCALED_ZOOM:
			check(index, what, "XA", p[0][0] & WORD)
			check(index, what, "YA", p[0][1] & WORD)
			check(index, what, "XB", p[1][0] & WORD)
			check(index, what, "YB", p[1][1] & WORD)
		elif kind == SCALED_CORNERS:
			check(index, what, "XA", p[0][0] & WORD)
			check(index, what, "YA", p[0][1] & WORD)
			check(index, what, "XC", p[1][0] & WORD)
			check(index, what, "YC", p[1][1] & WORD)
		elif kind in (DISTORTED, POLYGON, POLYLINE):
			check(index, what, "XA", p[0][0] & WORD)
			check(index, what, "YA", p[0][1] & WORD)
			check(index, what, "XB", p[1][0] & WORD)
			check(index, what, "YB", p[1][1] & WORD)
			check(index, what, "XC", p[2][0] & WORD)
			check(index, what, "YC", p[2][1] & WORD)
			check(index, what, "XD", p[3][0] & WORD)
			check(index, what, "YD", p[3][1] & WORD)
		elif kind == LINE:
			check(index, what, "XA", p[0][0] & WORD)
			check(index, what, "YA", p[0][1] & WORD)
			check(index, what, "XB", p[1][0] & WORD)
			check(index, what, "YB", p[1][1] & WORD)

		if r['cc'] in CC_GOURAUD_ANY:
			check(index, what, "GRDA", lay['gouraud'][r['gouraud']] // ADDR_UNIT)

	end = 3 + len(out)
	check(end, "end", "CTRL", CTRL_END, CTRL_END)
	return end


def _channels(word):
	"""An RGB word's red, green and blue."""
	return [(word >> (CHANNEL_BITS * i)) & CHANNEL_MAX for i in range(3)]


def _word(channels):
	"""An RGB word, MSB set, from red, green and blue."""
	return RGB_MSB | sum(c << (CHANNEL_BITS * i) for i, c in enumerate(channels))


def _halve(word):
	"""An RGB word with each of its three channels halved (half-luminance, shadow); MSB kept. None when a
	channel is odd: the manual does not say how a half is rounded (§6.3, p. 95)."""
	c = _channels(word)
	if any(x & 1 for x in c):
		return None
	return _word([x >> 1 for x in c])


def _average(a, b):
	"""Half-transparency of RGB words a (the part) and b (the frame buffer): each channel (a + b) / 2, MSB set.
	None when a channel's sum is odd (rounding not stated, §6.3, p. 95)."""
	sums = [x + y for x, y in zip(_channels(a), _channels(b))]
	if any(x & 1 for x in sums):
		return None
	return _word([x >> 1 for x in sums])


def _gouraud(word, table):
	"""word with the Gouraud correction of one table entry (an RGB1555 word) added to each channel: entry
	channel - GOURAUD_ZERO, the sum clamped to 0..CHANNEL_MAX (Table 5.3, p. 65). MSB kept."""
	return _word([max(0, min(CHANNEL_MAX, c + t - GOURAUD_ZERO)) for c, t in zip(_channels(word), _channels(table))])


def _plot(fb, scene, x, y, word, row):
	"""Writes one pixel of a part into fb (a list of rows of words or None) by the row's draw mode, at (x, y)
	already in frame buffer coordinates (local coordinates added). Does nothing outside the system clip
	(0..SYSTEM_CLIP_X, 0..SYSTEM_CLIP_Y, the lines included, §7.1, p. 111). Mesh (§6.3, p. 85): only when
	(x + y) is even. MSB on (§6.3, p. 97): fb |= RGB_MSB and nothing else is written (an undecided pixel
	stays undecided). Otherwise by cc, with bg = fb[y][x]:
	- CC_REPLACE: word.
	- CC_SHADOW: if bg has its MSB, _halve(bg); else bg unchanged (p. 94).
	- CC_HALF_LUMINANCE: _halve(word).
	- CC_HALF_TRANSPARENT: if bg has its MSB, _average(word, bg); else word (p. 95).
	- CC_GOURAUD: word as given (the caller has added the correction).
	- CC_GOURAUD_HALF_LUMINANCE: _halve(word).
	- CC_GOURAUD_HALF_TRANSPARENT: as CC_HALF_TRANSPARENT.
	A mode that reads the frame buffer's pixel (shadow, half-transparency, Gouraud with half-transparency)
	leaves the pixel None when that pixel is None; replace, half-luminance, Gouraud and Gouraud with
	half-luminance write their word over it whatever it was. A result None makes the pixel None."""
	if x < 0 or y < 0 or x > scene["SYSTEM_CLIP_X"] or y > scene["SYSTEM_CLIP_Y"]:
		return
	flags = row['flags']
	if (flags & FLAG_MESH) and ((x + y) & 1):
		return
	bg = fb[y][x]
	if flags & FLAG_MON:
		# The MSB is set on what is already there; an undecided pixel (None) stays undecided.
		if bg is not None:
			fb[y][x] = bg | RGB_MSB
		return
	cc = row['cc']
	if word is None and cc != CC_SHADOW:
		# A word the rules leave undecided (a Gouraud gradient on a sprite): so is the pixel. Shadow doesn't
		# write the part's word.
		fb[y][x] = None
		return
	if cc == CC_SHADOW:
		# Reads the pixel: an undecided one stays undecided.
		if bg is None:
			return
		fb[y][x] = _halve(bg) if (bg & RGB_MSB) else bg
	elif cc == CC_HALF_TRANSPARENT or cc == CC_GOURAUD_HALF_TRANSPARENT:
		# Reads the pixel: an undecided one stays undecided.
		if bg is None:
			return
		fb[y][x] = _average(word, bg) if (bg & RGB_MSB) else word
	elif cc == CC_HALF_LUMINANCE or cc == CC_GOURAUD_HALF_LUMINANCE:
		fb[y][x] = _halve(word)
	else:
		# CC_REPLACE, CC_GOURAUD (the caller has already added the correction) and any other code.
		fb[y][x] = word


def _dot(scene, char, u, v):
	"""The dot of scene_char<char> at column u, row v: 16 bits a dot a word of the table; 8 bits a byte; 4 bits
	half a byte, the left dot in the high nibble."""
	bits = scene["CHAR%d_BITS" % char]
	width = scene["CHAR%d_WIDTH" % char]
	table = scene["char%d" % char]
	if bits == 16 or bits == 8:
		return table[v * width + u]
	byte = table[v * (width // 2) + u // 2]
	return (byte >> 4) & 0x0F if (u & 1) == 0 else byte & 0x0F


def _sprite_word(scene, row, dot, lay):
	"""What a sprite dot writes (§6.3, Colour Mode, pp. 89-90): mode 5 the dot itself; mode 1 the lookup table
	entry scene_lut0[16 * color + dot]; modes 0, 2, 3, 4 color | (dot & DOT_MASK[cm]). None for a transparent
	dot: dot 0 when the SPD flag is clear.
	//? The transparent code is in the manual's pp. 86-88, figures our copy lost; 0 is what #119 measured for
	//? RGB (0x0000) and the scene uses no other. The end codes are left out: no character of the scene holds a
	//? word or dot that could be one (rules.py's consistency checks it)."""
	if dot == TRANSPARENT_DOT and not (row['flags'] & FLAG_SPD):
		return None
	cm = row['cm']
	if cm == CM_RGB:
		return dot
	if cm == CM_LUT:
		# The row's colour is the lookup table's number; the dot picks its entry.
		return scene["lut0"][16 * row['color'] + dot]
	return row['color'] | (dot & DOT_MASK[cm])


def _normal(fb, scene, row, lay):
	"""A normal sprite (§7.4, p. 118): character dot (u, v) at (x + u, y + v) for (x, y) = points[0] plus the
	local coordinates, read from column width-1-u when flip bit 0 is set and row height-1-v when bit 1 is.
	Each dot's word (_sprite_word) goes through the Gouraud correction when cc is in CC_GOURAUD_ANY (the
	row's table: scene_gouraud[4 * g .. 4 * g + 3]; only when its four entries are equal, else the pixel is
	None, since how the corners are interpolated is not exact here), then _plot."""
	char = row['char']
	width = scene["CHAR%d_WIDTH" % char]
	height = scene["CHAR%d_HEIGHT" % char]
	x0, y0 = row['points'][0]
	flip = row['flip']
	cc = row['cc']
	table = None
	equal = False
	if cc in CC_GOURAUD_ANY:
		# The row's Gouraud table: the four entries of its vertices (Table 8.2, p. 141). Only when they are
		# equal is the correction the same on every dot, which is all this exact frame can say.
		g = row['gouraud']
		table = scene["gouraud"][4 * g:4 * g + 4]
		equal = table[0] == table[1] == table[2] == table[3]
	for v in range(height):
		vv = height - 1 - v if (flip & 2) else v
		for u in range(width):
			uu = width - 1 - u if (flip & 1) else u
			dot = _dot(scene, char, uu, vv)
			word = _sprite_word(scene, row, dot, lay)
			if word is None:
				continue
			if cc in CC_GOURAUD_ANY:
				# The correction is added when the four entries agree; otherwise the pixel is undecided.
				word = _gouraud(word, table[0]) if equal else None
			_plot(fb, scene, x0 + u, y0 + v, word, row)


def _undecide(fb, x0, y0, x1, y1):
	"""Sets fb[y][x] = None over [x0, x1] x [y0, y1] widened by EDGE_MARGIN, clipped to the frame buffer."""
	if x0 > x1:
		x0, x1 = x1, x0
	if y0 > y1:
		y0, y1 = y1, y0
	x0 -= EDGE_MARGIN
	x1 += EDGE_MARGIN
	y0 -= EDGE_MARGIN
	y1 += EDGE_MARGIN
	height = len(fb)
	width = len(fb[0]) if height else 0
	if x0 < 0:
		x0 = 0
	if y0 < 0:
		y0 = 0
	if x1 > width - 1:
		x1 = width - 1
	if y1 > height - 1:
		y1 = height - 1
	for y in range(y0, y1 + 1):
		row = fb[y]
		for x in range(x0, x1 + 1):
			row[x] = None


def _quadrants(scene, char):
	"""For a character whose four quadrants are each one word (scene_char1), [(qu, qv, word)] for qu, qv in
	(0, 1) (the left/right and upper/lower half), qu first; None for a character that isn't."""
	if scene["CHAR%d_BITS" % char] != 16:
		return None
	width = scene["CHAR%d_WIDTH" % char]
	height = scene["CHAR%d_HEIGHT" % char]
	table = scene["char%d" % char]
	half_w = width // 2
	half_h = height // 2
	out = []
	for qu in (0, 1):
		for qv in (0, 1):
			word = table[qv * half_h * width + qu * half_w]
			for v in range(qv * half_h, qv * half_h + half_h):
				for u in range(qu * half_w, qu * half_w + half_w):
					if table[v * width + u] != word:
						return None
			out.append((qu, qv, word))
	return out


def _scaled(fb, regions, scene, row, lay):
	"""A scaled or distorted sprite: the pixels of its area are undecided, and for a character of four
	one-word quadrants (_quadrants) each quadrant gets a region of REGION_SIDE x REGION_SIDE pixels centred
	where the quadrant's centre lands, its word the quadrant's (the scene draws these with replace).
	- SCALED_ZOOM (§6.1, Drawing Area, p. 75): with (XA, YA) = points[0], (XB, YB) = points[1], the zoom
	  point's column picks the left and right sides: left XA and XA + XB; centre XA - XB // 2 and
	  XA + (XB + 1) // 2; right XA - XB and XA; its row likewise for the top and bottom with YA, YB.
	- SCALED_CORNERS (§7.5, p. 120): from A = points[0] to C = points[1]; A right of C inverts the character
	  horizontally, A below C vertically.
	- DISTORTED (§7.6, p. 124): vertices A, B, C, D = points[0..3]; the character's (u, v) in 0..1 lands at
	  the bilinear point (1-v)((1-u)A + uB) + v((1-u)D + uC).
	Flip bits invert the character too, and an inversion by vertices and one by flip cancel (§7.5, p. 120).
	A quadrant's centre is (u, v) = (0.25 or 0.75, 0.25 or 0.75) of the area; a region box's upper-left pixel
	is that point rounded down less REGION_SIDE // 2. The region: {'name': "item <row> quadrant <qu><qv>",
	'x', 'y', 'w', 'h', 'word'}. The area's bounding box goes through _undecide.
	//? Where a quadrant's centre lands is the area's proportion, not the VDP1's own stepping, which the
	//? manual doesn't give: the regions are small and in the middle of each quadrant for that."""
	kind = row['kind']
	p = row['points']
	flip = row['flip']
	inv_u = bool(flip & 1)
	inv_v = bool(flip & 2)
	A = B = C = D = None
	if kind == SCALED_ZOOM:
		xa, ya = p[0]
		xb, yb = p[1]
		zp = row['zoom']
		if zp in ZP_LEFT:
			left, right = xa, xa + xb
		elif zp in ZP_CENTRE_X:
			left, right = xa - xb // 2, xa + (xb + 1) // 2
		else:
			left, right = xa - xb, xa
		if zp in ZP_UPPER:
			top, bottom = ya, ya + yb
		elif zp in ZP_CENTRE_Y:
			top, bottom = ya - yb // 2, ya + (yb + 1) // 2
		else:
			top, bottom = ya - yb, ya
	elif kind == SCALED_CORNERS:
		A = p[0]
		C = p[1]
		left = min(A[0], C[0])
		right = max(A[0], C[0])
		top = min(A[1], C[1])
		bottom = max(A[1], C[1])
		if A[0] > C[0]:
			inv_u = not inv_u
		if A[1] > C[1]:
			inv_v = not inv_v
	else:
		A, B, C, D = p[0], p[1], p[2], p[3]
		xs = (A[0], B[0], C[0], D[0])
		ys = (A[1], B[1], C[1], D[1])
		left, right = min(xs), max(xs)
		top, bottom = min(ys), max(ys)

	_undecide(fb, left, top, right, bottom)

	quads = _quadrants(scene, row['char'])
	if quads is None:
		return

	for qu, qv, word in quads:
		u = 0.25 + 0.5 * qu
		v = 0.25 + 0.5 * qv
		if inv_u:
			u = 1.0 - u
		if inv_v:
			v = 1.0 - v
		if kind == DISTORTED:
			cx = (1 - v) * ((1 - u) * A[0] + u * B[0]) + v * ((1 - u) * D[0] + u * C[0])
			cy = (1 - v) * ((1 - u) * A[1] + u * B[1]) + v * ((1 - u) * D[1] + u * C[1])
		else:
			cx = left + u * (right - left)
			cy = top + v * (bottom - top)
		x0 = int(cx // 1) - REGION_SIDE // 2
		y0 = int(cy // 1) - REGION_SIDE // 2
		regions.append({
			'name': "item %d quadrant %d%d" % (row['row'], qu, qv),
			'x': x0,
			'y': y0,
			'w': REGION_SIDE,
			'h': REGION_SIDE,
			'word': word,
		})


def _shape(fb, regions, scene, row, lay):
	"""A polygon, polyline or line (§7.7-7.9, pp. 126-130), its word the row's color (through _gouraud when cc
	is in CC_GOURAUD_ANY and the table's four entries are equal).
	- POLYGON with vertices A, B, C, D an axis-aligned rectangle (A upper-left, B upper-right, C lower-right,
	  D lower-left): its outline (the rectangle's border pixels) undecided, every pixel strictly inside
	  plotted with _plot. A Gouraud polygon whose four table entries differ: the rectangle undecided, and a
	  region at each corner, REGION_SIDE pixels square, REGION_INSET in from the corner, 'name' "item <row>
	  corner <A|B|C|D>", 'words' the list of every RGB word whose channels are each within 3 of that corner's
	  colour with its own entry's correction (_gouraud(color, entry)), 'under': False.
	- POLYLINE an axis-aligned rectangle: its four edges plotted, their end pixels (the corners) undecided;
	  the inside left as it is.
	- LINE horizontal or vertical: plotted from one end to the other, the two end pixels undecided. Any other
	  line: its bounding box undecided, and one region over it: 'words' [the line's word after _plot's rules
	  on a pixel with nothing under it], 'under': True (what was there before may show), 'at_least': (the
	  word, the line's length in pixels along its longer axis less 2 * EDGE_MARGIN - 1).
	Anything else (a polygon or polyline that isn't an axis-aligned rectangle): its bounding box undecided."""
	kind = row['kind']
	color = row['color']
	cc = row['cc']
	g = row['gouraud']
	entries = None
	uniform = True
	if cc in CC_GOURAUD_ANY:
		entries = scene["gouraud"][4 * g:4 * g + 4]
		uniform = len(set(entries)) == 1
	word = _gouraud(color, entries[0]) if (cc in CC_GOURAUD_ANY and uniform) else color

	p = row['points']
	what = "item %d" % row['row']
	(ax, ay), (bx, by), (cx, cy), (dx, dy) = p
	rectangle = ay == by and cy == dy and ax == dx and bx == cx and ax < bx and ay < dy

	def _undecided_pixel(x, y):
		if x < 0 or y < 0 or x > scene["SYSTEM_CLIP_X"] or y > scene["SYSTEM_CLIP_Y"]:
			return
		fb[y][x] = None

	if kind == POLYGON and rectangle:
		x0, x1 = min(ax, dx), max(bx, cx)
		y0, y1 = min(ay, by), max(cy, dy)
		if cc in CC_GOURAUD_ANY and not uniform:
			_undecide(fb, x0, y0, x1, y1)
			corners = (
				("A", ax + REGION_INSET, ay + REGION_INSET, entries[0]),
				("B", bx - REGION_INSET - REGION_SIDE + 1, by + REGION_INSET, entries[1]),
				("C", cx - REGION_INSET - REGION_SIDE + 1, cy - REGION_INSET - REGION_SIDE + 1, entries[2]),
				("D", dx + REGION_INSET, dy - REGION_INSET - REGION_SIDE + 1, entries[3]),
			)
			for letter, rx, ry, entry in corners:
				near = [range(max(0, c - GOURAUD_NEAR), min(CHANNEL_MAX, c + GOURAUD_NEAR) + 1)
					for c in _channels(_gouraud(color, entry))]
				words = [_word((r, g, b)) for r in near[0] for g in near[1] for b in near[2]]
				regions.append({'name': "%s corner %s" % (what, letter), 'x': rx, 'y': ry, 'w': REGION_SIDE,
					'h': REGION_SIDE, 'words': words, 'under': False})
		else:
			for y in range(y0 + 1, y1):
				for x in range(x0 + 1, x1):
					_plot(fb, scene, x, y, word, row)
			for x in range(x0, x1 + 1):
				_undecided_pixel(x, y0)
				_undecided_pixel(x, y1)
			for y in range(y0 + 1, y1):
				_undecided_pixel(x0, y)
				_undecided_pixel(x1, y)
	elif kind == POLYLINE and rectangle:
		x0, x1 = min(ax, dx), max(bx, cx)
		y0, y1 = min(ay, by), max(cy, dy)
		for x in range(x0 + 1, x1):
			_plot(fb, scene, x, y0, word, row)
			_plot(fb, scene, x, y1, word, row)
		for y in range(y0 + 1, y1):
			_plot(fb, scene, x0, y, word, row)
			_plot(fb, scene, x1, y, word, row)
		for x, y in ((ax, ay), (bx, by), (cx, cy), (dx, dy)):
			_undecided_pixel(x, y)
	elif kind == LINE:
		if ay == by:
			lo, hi = (ax, bx) if ax <= bx else (bx, ax)
			for x in range(lo + 1, hi):
				_plot(fb, scene, x, ay, word, row)
			_undecided_pixel(lo, ay)
			_undecided_pixel(hi, ay)
		elif ax == bx:
			lo, hi = (ay, by) if ay <= by else (by, ay)
			for y in range(lo + 1, hi):
				_plot(fb, scene, ax, y, word, row)
			_undecided_pixel(ax, lo)
			_undecided_pixel(ax, hi)
		else:
			x0, x1 = min(ax, bx), max(ax, bx)
			y0, y1 = min(ay, by), max(ay, by)
			_undecide(fb, x0, y0, x1, y1)
			if cc == CC_SHADOW:
				lw = 0
			elif cc in (CC_HALF_LUMINANCE, CC_GOURAUD_HALF_LUMINANCE):
				lw = _halve(word)
			else:
				lw = word
			length = max(x1 - x0, y1 - y0) - 2 * EDGE_MARGIN - 1
			regions.append({'name': what, 'x': x0, 'y': y0, 'w': x1 - x0 + 1, 'h': y1 - y0 + 1,
				'words': [lw], 'under': True, 'at_least': (lw, length)})
	else:
		xs = [q[0] for q in p]
		ys = [q[1] for q in p]
		_undecide(fb, min(xs), min(ys), max(xs), max(ys))  # a slanted polygon or polyline


def framebuffer(scene, fill=0):
	"""The frame buffer the list draws: (fb, regions). fb is SYSTEM_CLIP_Y + 1 rows of SYSTEM_CLIP_X + 1 words
	(0 where nothing is drawn; the erase colour is Janus's default 0x0000), None where undecided. Each row of
	list_order in turn: NORMAL _normal; SCALED_ZOOM, SCALED_CORNERS, DISTORTED _scaled; shapes _shape. Fillers
	draw nothing (outside the system clip). Points have LOCAL_X, LOCAL_Y added (§7.3, p. 116)."""
	fb = [[0] * (scene["SYSTEM_CLIP_X"] + 1) for _ in range(scene["SYSTEM_CLIP_Y"] + 1)]
	regions = []
	lay = layout(scene)
	for row in list_order(scene, fill):
		if row["row"] is None:
			continue  # a filler: a point left of and above the system clip
		local = [(x + scene["LOCAL_X"], y + scene["LOCAL_Y"]) for x, y in row["points"]]
		if row["kind"] == SCALED_ZOOM:
			local[1] = row["points"][1]  # the width and height drawn, not a place
		row = dict(row, points=local)
		if row["kind"] == NORMAL:
			_normal(fb, scene, row, lay)
		elif row["kind"] in SHAPES:
			_shape(fb, regions, scene, row, lay)
		else:
			_scaled(fb, regions, scene, row, lay)
	return fb, regions
