"""
    Name:         satasset_mesh_texture.py
    Description:  Reference for satasset's textured mesh faces (#140): the rectangle of whole pixels a
                  face's four texture coordinates name, the character words cut from it and the VDP1
                  command that draws it. Independent of satasset's C code, written from model.c's spec.
                  check() runs satasset_mesh_colors.py's cases, the characters of 16 and 256 colours (#704).
    Version:      0.2.0
    Created:      21-11-2026
    Modified:     24-12-2026 (0.2.0: check, #704)
    Author:       Sebastian Toyos
"""

import math

from satasset_mesh import Refused

# CMDCTRL (ST-013-R3, appendix CMDCTRL p. 143, and Table 6.1 p. 71): JP bits 14-12 = 001 jump assign, the
# link libmic3d's sort writes into CMDLINK; Comm bits 3-0 = 0010 the distorted sprite draw command.
CTRL_JUMP_ASSIGN = 0x1000
CTRL_DISTORTED = 0x0002
# Dir bits 5-4 of CMDCTRL: bit 4 flips the character horizontally, bit 5 vertically (Janus's vdp1/cmdt.h,
# VDP1_CMDT_CHAR_FLIP_H and _V; projection.py's CTRL_FLIP_H and _V).
CTRL_FLIP_H = 0x0010
CTRL_FLIP_V = 0x0020

# CMDPMOD of a textured face (6.3, p. 89): ECD 1 and SPD 0, colour mode bits 5-3 = 101, RGB, 16 bits a
# dot (Mode 5, p. 91), so the colour comes from the character and the RGB mode's transparent code shows
# what is behind the face.
PMOD_TEXTURED = 0x00A8
# CMDCOLR of a textured face: the RGB mode reads neither a colour bank nor a lookup table (Mode 5, p. 91),
# so the colour is 0.
COLR_TEXTURED = 0x0000

# CMDSIZE (6.6, p. 104) holds a character's width / 8 in bits 13-8 and its height in bits 7-0; the width is
# a multiple of 8 dots (p. 124), so it runs to 504, and the height to 255.
CHAR_WIDTH_STEP = 8
CHAR_WIDTH_MAX = 504
CHAR_HEIGHT_MAX = 255
# CMDSRCA holds the character's address / 8 (p. 124): SRCA_UNIT. A character starts on 20H bytes (6.5,
# p. 103), so each is padded to the next.
CHAR_ALIGN = 0x20
SRCA_UNIT = 8

# How far a mapped coordinate may sit from a whole pixel: the converter's MESH_TEXEL_SLACK, 1/64 of a
# pixel, so a coordinate a modelling tool wrote as a rounded float still names a whole pixel.
TEXEL_SLACK = 1.0 / 64.0

# pixel.h gives a pixel under this alpha the word 0x0000, which the RGB mode draws as transparent (Mode 5,
# p. 91): a character's see-through pixels stay see-through.
ALPHA_OPAQUE = 128

# The character corner each of the face's vertices A..D shows, per flip: index 0 none, 1 horizontal, 2
# vertical, 3 both. A distorted sprite maps the whole character onto the face's four vertices, its upper
# left at A, upper right at B, lower right at C and lower left at D, flipped as Dir says (ST-013-R3 7.6,
# p. 124).
_SHOWS = [
	[0, 1, 2, 3],
	[1, 0, 3, 2],
	[3, 2, 1, 0],
	[2, 3, 0, 1],
]
_FLIPS = [0, CTRL_FLIP_H, CTRL_FLIP_V, CTRL_FLIP_H | CTRL_FLIP_V]


def rgb1555(r, g, b, a):
	"""An 8-bit RGBA pixel as the 16-bit word a VDP1 character holds (pixel.h).

	A pixel under ALPHA_OPAQUE is 0x0000, the RGB mode's transparent code (Mode 5, p. 91); any other is an
	RGB code, its MSB set (p. 91), then blue, green and red from bit 14 down, five bits each.
	"""
	if a < ALPHA_OPAQUE:
		return 0x0000
	return 0x8000 | ((b >> 3) << 10) | ((g >> 3) << 5) | (r >> 3)


def texture_face(uvs, width, height):
	"""The rectangle of whole pixels a face's four texture coordinates name.

	uvs are the face's corners A, B, C, D in the OBJ's order, as (u, v) pairs; width and height are the
	picture's size in pixels. Returns (turn, flip, (x0, y0, w, h)): the corners turn times round the
	face's order are the character's corners A, B, C, D as flipped, and (x0, y0, w, h) is the rectangle
	in the picture, x from its left and y from its top.

	A distorted sprite maps the whole character onto the four vertices, its upper left at A, upper right
	at B, lower right at C and lower left at D, flipped horizontally, vertically or both (ST-013-R3 7.6,
	p. 124), so the coordinates must be the corners of a rectangle of whole pixels, gone round as a
	character's corners are in one of the four flips, from corner A or, turning the face's corners, from
	B, C or D (the first that fits, A first, and unflipped, H, V, HV).
	"""
	xs = []
	ys = []
	for u, v in uvs:
		if u < 0.0 or u > 1.0 or v < 0.0 or v > 1.0:
			raise Refused("a texture coordinate is outside its picture")
		# vt v is up from the picture's bottom, a character's y is down from its top.
		px = u * width
		py = (1.0 - v) * height
		x = math.floor(px + 0.5)
		y = math.floor(py + 0.5)
		if abs(px - x) > TEXEL_SLACK or abs(py - y) > TEXEL_SLACK:
			raise Refused("a texture coordinate falls inside a pixel")
		xs.append(x)
		ys.append(y)

	x0 = min(xs)
	x1 = max(xs)
	y0 = min(ys)
	y1 = max(ys)

	# The place each corner takes on the rectangle: 0 upper left, 1 upper right, 2 lower right, 3 lower
	# left, and -1 when it is not a corner of the rectangle at all.
	places = []
	for x, y in zip(xs, ys):
		if (x, y) == (x0, y0):
			place = 0
		elif (x, y) == (x1, y0):
			place = 1
		elif (x, y) == (x1, y1):
			place = 2
		elif (x, y) == (x0, y1):
			place = 3
		else:
			place = -1
		places.append(place)

	# A rectangle with no width or no height is no character the VDP1 draws.
	if x1 > x0 and y1 > y0:
		for turn in range(4):
			for f in range(4):
				if all(places[(i + turn) % 4] == _SHOWS[f][i] for i in range(4)):
					w = x1 - x0
					h = y1 - y0
					# CMDSIZE: the width is a multiple of 8 up to 504 and the height up to 255 (p. 104, p. 124).
					if w % CHAR_WIDTH_STEP != 0 or w > CHAR_WIDTH_MAX or h > CHAR_HEIGHT_MAX:
						raise Refused("the texture's rectangle is %dx%d pixels" % (w, h))
					return turn, _FLIPS[f], (x0, y0, w, h)

	raise Refused("the texture coordinates map no rectangle the VDP1 draws")


def turn_corners(corners, turn):
	"""The face's point indices A, B, C, D turned turn times round its order."""
	return tuple(corners[(i + turn) % 4] for i in range(4))


def character_words(rows, x0, y0, w, h):
	"""The character cut from the picture at (x0, y0) w by h pixels, as 16-bit words.

	rows is the picture with its top row first, each a list of (r, g, b, a) 8-bit channels. The words run
	along each row and then down; 0x0000 words follow until the character is a multiple of CHAR_ALIGN
	bytes, so the next character starts on 20H bytes (6.5, p. 103).
	"""
	words = []
	for y in range(y0, y0 + h):
		for x in range(x0, x0 + w):
			words.append(rgb1555(*rows[y][x]))
	while len(words) * 2 % CHAR_ALIGN != 0:
		words.append(0x0000)
	return words


def texture_entry(offset_words, w, h):
	"""The texture_t one character gets: (vram_index, size).

	offset_words is the character's place in the character table in 16-bit words, so its byte address is
	offset_words * 2, counted in SRCA_UNIT-sized units as CMDSRCA has it (p. 124). size is CMDSIZE: the
	width / CHAR_WIDTH_STEP in bits 13-8 and the height in bits 7-0 (p. 104).
	"""
	return offset_words * 2 // SRCA_UNIT, ((w // CHAR_WIDTH_STEP) << 8) | h


def ctrl_of(flip):
	"""CMDCTRL of a textured face: jump assign and distorted sprite, with the character's flips."""
	return CTRL_JUMP_ASSIGN | CTRL_DISTORTED | flip


def check(run, tmp):
	"""satasset_mesh.py's hook, for what this reference doesn't say byte for byte: the colour modes with a table (#704)."""
	import satasset_mesh_colors
	return satasset_mesh_colors.check(run, tmp)
