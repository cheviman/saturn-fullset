# Name:         sprite_types_rules.py
# Description:  The sprites-over-planes test's rules (#126). From scenes.h alone and the VDP2 manual's sprite types
#               (ST-058-R2 chapter 9) works out the registers sprite_format.h writes, each sprite's colour word in
#               its command table, and the frame: the VDP1's frame buffer of the scene's sprites (normal sprites
#               at whole dots, no scaling), each dot read by the scene's sprite type into its priority number,
#               colour and shadow, over and under the two planes (the planes test's rules lay them out). The MSB
#               shadow (#307, Figure 14.5 and SDCTL, p. 259): the sprite shadow, drawn and darkened itself, and the
#               transparent shadow, which darkens the screens SDCTL names when TPSDSL is 1.
# Version:      0.1.2
# Created:      26-11-2026
# Modified:     29-11-2026
# Author:       Sebastian Toyos

import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.dirname(HERE))
sys.path.insert(0, os.path.join(os.path.dirname(HERE), "planes"))
sys.path.insert(0, os.path.join(os.path.dirname(HERE), "layer2d"))
from chipcheck import read_scene, TABLE_SIZE, CMD
import planes
import planes_rules

# The sprite types (Figure 9.1, pp. 200-202): (priority bits, their lowest bit, ratio bits, theirs, shadow bit or
# None, dot colour bits); types C to F's priority and ratio bits are also the colour RAM address's (SP, SC), so the
# address is the whole byte.
TYPES = [(2, 14, 3, 11, None, 11), (3, 13, 2, 11, None, 11), (1, 14, 3, 11, 15, 11), (2, 13, 2, 11, 15, 11),
	(2, 13, 3, 10, 15, 10), (3, 12, 1, 11, 15, 11), (3, 12, 2, 10, 15, 10), (3, 12, 3, 9, 15, 9),
	(1, 7, 0, 0, None, 7), (1, 7, 1, 6, None, 6), (2, 6, 0, 0, None, 6), (0, 0, 2, 6, None, 6),
	(1, 7, 0, 0, None, 8), (1, 7, 1, 6, None, 8), (2, 6, 0, 0, None, 8), (0, 0, 2, 6, None, 8)]
SHARED_FROM = 0xC
BYTE_FROM = 0x8
WORD_MSB = 0x8000
# VDP2 registers (byte offsets): SPCTL, SDCTL, CRAOFB, PRISA to PRISD.
REG = {"SPCTL": 0xE0, "SDCTL": 0xE2, "CRAOFB": 0xE6, "PRISA": 0xF0, "PRISB": 0xF2, "PRISC": 0xF4, "PRISD": 0xF6}
# SDCTL (p. 259): N0SDEN bit 0, N1SDEN bit 1, BKSDEN bit 5, TPSDSL bit 8; the scene's own shadow bits (scenes.h's
# SHADOW_NBG0, SHADOW_NBG1, SHADOW_BACK) name the screens.
SDCTL_N0SDEN, SDCTL_N1SDEN, SDCTL_BKSDEN, SDCTL_TPSDSL = 0x0001, 0x0002, 0x0020, 0x0100
SDCTL_MASK = 0x013F
# A sprite's kind (scenes.h): plain, normal shadow, sprite shadow, transparent shadow.
PLAIN, NORMAL_SHADOW, SPRITE_SHADOW, TRANSPARENT_SHADOW = 0, 1, 2, 3
# The transparent shadow's word: the MSB alone (Figure 14.5, p. 259).
TRANSPARENT_WORD = 0x8000
# The screen under a dot: NBG0, NBG1 (planes_rules' 0 and 1) or the back screen.
BACK = "back"
# Colour RAM: 1024 entries in mode 0 (the address's top bit ignored), 2048 in mode 1 (p. 43).
CRAM_ENTRIES = {0: 1024, 1: 2048}
# The draw list's preamble: three tables before the program's (draw_list.h).
PREAMBLE = 3
SPRITE_FIELDS = 7
SHADOW_DOT = 0xE


def parse_scenes(path):
	return read_scene(path)


def _get(scene, n, key):
	return scene["S%d_%s" % (n, key)]


def layout(t, rgb):
	"""The type's fields as sprite_format.c reads them: with RGB beside palette the word's top bit is the format's
	(Figure 9.2, p. 203), so the field holding it loses that bit."""
	pr, prs, cc, ccs, sd, dc = TYPES[t]
	if rgb:
		if sd == 15:
			sd = None
		elif pr and prs + pr - 1 == 15:
			pr -= 1
	return pr, prs, cc, ccs, sd, dc


def normal_shadow(t):
	"""Figure 14.3 (p. 257): the dot colour data all 1 but its lowest bit; types C to F judge the whole byte."""
	return ((1 << TYPES[t][5]) - 1) & ~1


def sprites(scene, n, control_level=None):
	"""The scene's sprites: x, y, level, ratio, bank, shadow, rgb."""
	f = scene["s%d_sprites" % n]
	out = []
	for i in range(_get(scene, n, "SPRITES")):
		x, y, level, ratio, bank, shadow, rgb = f[i * SPRITE_FIELDS:(i + 1) * SPRITE_FIELDS]
		if control_level is not None and i == control_level:
			level += 1
		out.append({"x": x, "y": y, "level": level, "ratio": ratio, "bank": bank, "shadow": shadow, "rgb": rgb})
	return out


def colour_word(scene, n, sp):
	"""The sprite's CMDCOLR as sprite_format_colour builds it (or the shadow's, main.c): a sprite shadow's has the SD
	bit where the type has one, a transparent shadow's is 8000H (its dots are code 0)."""
	t = _get(scene, n, "TYPE")
	pr, prs, cc, ccs, sd, dc = layout(t, bool(_get(scene, n, "RGB")))
	if sp["rgb"]:
		return sp["rgb"]
	if sp["shadow"] == TRANSPARENT_SHADOW:
		return TRANSPARENT_WORD
	if sp["shadow"] == NORMAL_SHADOW:
		code = normal_shadow(t) & ~0xF
		if t >= SHARED_FROM:
			return code
		return (sp["level"] << prs) | code
	sd_bit = (1 << sd) if (sp["shadow"] == SPRITE_SHADOW and sd is not None) else 0
	return sd_bit | (sp["level"] << prs) | (sp["ratio"] << ccs) | sp["bank"]


def _dot(u, v):
	"""The sprite character's dot (make_scenes.py): 1 + (u / 4 + 3 (v / 4)) mod 14."""
	return 1 + (u // 4 + 3 * (v // 4)) % 14


def framebuffer(scene, n, control_level=None):
	"""{(x, y): word}: what the VDP1 writes, the sprites drawn deepest first (draw_list.h: depth i + 1, so the first
	sprite last); an 8-bit frame buffer keeps the word's low byte."""
	fb = {}
	byte = _get(scene, n, "TYPE") >= BYTE_FROM
	for sp in reversed(sprites(scene, n, control_level)):
		word = colour_word(scene, n, sp)
		for v in range(scene["CHAR_H"]):
			for u in range(scene["CHAR_W"]):
				if sp["rgb"] or sp["shadow"] == TRANSPARENT_SHADOW:
					w = word
				else:
					w = word | (SHADOW_DOT if sp["shadow"] == NORMAL_SHADOW else _dot(u, v))
				fb[(sp["x"] + u, sp["y"] + v)] = (w & 0xFF) if byte else w
	return fb


def _rgb555(word):
	return (word & 0x1F, (word >> 5) & 0x1F, (word >> 10) & 0x1F)


def decode(scene, n, word):
	"""A frame buffer dot by the scene's type: ("rgb", colour, number), ("shadow", None, number), ("transparent", None,
	number), ("sprite_shadow", colour, number) or ("palette", colour, number). The priority number is the priority
	register the dot's priority bits name (p. 204); an RGB dot takes register 0. The normal shadow's code comes first:
	a sprite shadow's other bits are its own, provided the dot color data is not a Normal Shadow's code
	(Figure 14.5, p. 259).
	//? That an RGB dot reads S0PRIN is not in our copy's p. 204 text; it is the priority bits' value 0."""
	t = _get(scene, n, "TYPE")
	rgb = bool(_get(scene, n, "RGB"))
	numbers = [_get(scene, n, "NUMBER%d" % i) for i in range(4)]
	if rgb and word & WORD_MSB:
		return "rgb", _rgb555(word), numbers[0]
	pr, prs, cc, ccs, sd, dc = layout(t, rgb)
	level = (word >> prs) & ((1 << pr) - 1) if pr else 0
	number = numbers[level]
	code = word & ((1 << dc) - 1)
	if code == normal_shadow(t):
		return "shadow", None, number
	if sd is not None and word == TRANSPARENT_WORD:
		return "transparent", None, number
	cram = scene["sprite_palette"]
	address = (scene["SPRITE_CRAM"] + code) % CRAM_ENTRIES[_get(scene, n, "CRAM_MODE")]
	kind = "sprite_shadow" if (sd is not None and word & (1 << sd)) else "palette"
	return kind, _rgb555(cram[address - scene["SPRITE_CRAM"]]), number


def sdctl(scene, n):
	"""SDCTL as the scene asks it (p. 259)."""
	s = _get(scene, n, "SHADOWS")
	return ((SDCTL_N0SDEN if s & scene["SHADOW_NBG0"] else 0) | (SDCTL_N1SDEN if s & scene["SHADOW_NBG1"] else 0) |
		(SDCTL_BKSDEN if s & scene["SHADOW_BACK"] else 0) | (SDCTL_TPSDSL if _get(scene, n, "TRANSPARENT") else 0))


def frame(scene, n, control_level=None):
	"""The frame, 5-bit RGB: the planes (planes_rules), each sprite dot over or under them by its priority number
	(a sprite over a plane of the same number does not happen in the scenes); a normal shadow, and a transparent shadow
	when TPSDSL is 1, halving what is under it in the screens SDCTL names; a sprite shadow halving itself, whatever
	SDCTL holds (a sprite shadow sprite is darkened by the shadow function itself in every case, p. 259).
	//? That a shadow halves each channel is the emulators' reading: p. 256's text is a picture our copy lost.
	//? That a transparent shadow, like the normal one, darkens only what its priority is over is p. 258's Figure 14.4,
	//? also lost; the native takes the normal shadow's rule (#292)."""
	ps = planes_rules.planes(scene, n)
	lay = planes_rules.layout(scene, n)["nbg"]
	order = sorted((k for k in range(4) if ps[k] is not None), key=lambda k: -ps[k]["priority"])
	back = (scene["BACK_R"], scene["BACK_G"], scene["BACK_B"])
	fb = framebuffer(scene, n, control_level)
	width = 640 if _get(scene, n, "HIRES") else scene["TV_WIDTH"]
	reg = sdctl(scene, n)
	sden = {0: reg & SDCTL_N0SDEN, 1: reg & SDCTL_N1SDEN, BACK: reg & SDCTL_BKSDEN}
	rows = []
	for y in range(scene["TV_HEIGHT"]):
		row = []
		for x in range(width):
			under, under_prio, screen = back, 0, BACK
			for k in order:
				c = planes.dot_five(ps[k], lay[k], x, y)
				if c is not None:
					under, under_prio, screen = c, ps[k]["priority"], k
					break
			colour = under
			word = fb.get((x, y))
			if word is not None:
				kind, c, number = decode(scene, n, word)
				if number > under_prio:
					if kind == "shadow" or (kind == "transparent" and reg & SDCTL_TPSDSL):
						colour = tuple(ch >> 1 for ch in under) if sden[screen] else under
					elif kind == "transparent":
						colour = under
					elif kind == "sprite_shadow":
						colour = tuple(ch >> 1 for ch in c)
					else:
						colour = c
			row.append(colour)
		rows.append(row)
	return rows


def register_checks(scene, n):
	t = _get(scene, n, "TYPE")
	out = [("SPCTL", REG["SPCTL"], t | (0x20 if _get(scene, n, "RGB") else 0), 0x002F),
		("CRAOFB", REG["CRAOFB"], (scene["SPRITE_CRAM"] // 256) << 4, 0x0070)]
	levels = _get(scene, n, "LEVELS")
	for i in range(levels):
		reg = ("PRISA", "PRISB", "PRISC", "PRISD")[i // 2]
		out.append(("%s S%dPRIN" % (reg, i), REG[reg], _get(scene, n, "NUMBER%d" % i) << (8 * (i % 2)),
			0x7 << (8 * (i % 2))))
	out.append(("SDCTL", REG["SDCTL"], sdctl(scene, n), SDCTL_MASK))
	return out


def memory_checks(scene, n, control_level=None):
	out = []
	for name, offset, value, mask in register_checks(scene, n):
		out.append({"name": "VDP2 " + name, "space": "vdp2-regs", "offset": offset,
			"expected": (value & mask).to_bytes(2, "big"), "mask": mask.to_bytes(2, "big")})
	sps = sprites(scene, n)
	for i, sp in enumerate(sps):
		table = PREAMBLE + (len(sps) - 1 - i)
		out.append({"name": "VDP1 table %d (sprite %d) CMDCOLR" % (table, i), "space": "vdp1-vram",
			"offset": table * TABLE_SIZE + CMD["COLR"], "expected": colour_word(scene, n, sp).to_bytes(2, "big"),
			"mask": b"\xff\xff"})
	pal = scene["sprite_palette"]
	data = b"".join((w & 0x7FFF).to_bytes(2, "big") for w in pal)
	out.append({"name": "colour RAM sprite palette", "space": "cram", "offset": scene["SPRITE_CRAM"] * 2,
		"expected": data, "mask": b"\x7f\xff" * len(pal)})
	return out
