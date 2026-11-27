# Name:         sprite_types_rules.py
# Description:  The sprites-over-planes test's rules (#126). From scenes.h alone and the VDP2 manual's sprite types
#               (ST-058-R2 chapter 9) works out the registers sprite_format.h writes, each sprite's colour word in
#               its command table, and the frame: the VDP1's frame buffer of the scene's sprites (normal sprites
#               at whole dots, no scaling), each dot read by the scene's sprite type into its priority number,
#               colour and shadow, over and under the two planes (the planes test's rules lay them out).
# Version:      0.1.0
# Created:      26-11-2026
# Modified:     26-11-2026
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
# SDCTL as main.c writes it: N0SDEN, N1SDEN, BKSDEN (p. 259).
SDCTL_SHADOWED = 0x0023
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
	"""The sprite's CMDCOLR as sprite_format_colour builds it (or the shadow's, main.c)."""
	t = _get(scene, n, "TYPE")
	pr, prs, cc, ccs, sd, dc = layout(t, bool(_get(scene, n, "RGB")))
	if sp["rgb"]:
		return sp["rgb"]
	if sp["shadow"]:
		code = normal_shadow(t) & ~0xF
		if t >= SHARED_FROM:
			return code
		return (sp["level"] << prs) | code
	return (sp["level"] << prs) | (sp["ratio"] << ccs) | sp["bank"]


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
				w = word if sp["rgb"] else (word | (SHADOW_DOT if sp["shadow"] else _dot(u, v)))
				fb[(sp["x"] + u, sp["y"] + v)] = (w & 0xFF) if byte else w
	return fb


def _rgb555(word):
	return (word & 0x1F, (word >> 5) & 0x1F, (word >> 10) & 0x1F)


def decode(scene, n, word):
	"""A frame buffer dot by the scene's type: ("rgb", colour, number), ("shadow", None, number) or ("palette",
	colour, number). The priority number is the priority register the dot's priority bits name (p. 204); an RGB dot
	takes register 0.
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
	cram = scene["sprite_palette"]
	address = (scene["SPRITE_CRAM"] + code) % CRAM_ENTRIES[_get(scene, n, "CRAM_MODE")]
	return "palette", _rgb555(cram[address - scene["SPRITE_CRAM"]]), number


def frame(scene, n, control_level=None):
	"""The frame, 5-bit RGB: the planes (planes_rules), each sprite dot over or under them by its priority number
	(a sprite over a plane of the same number does not happen in the scenes), a normal shadow halving what is under
	it in the screens SDCTL names (all here).
	//? That a shadow halves each channel is the emulators' reading: p. 256's text is a picture our copy lost."""
	ps = planes_rules.planes(scene, n)
	lay = planes_rules.layout(scene, n)["nbg"]
	order = sorted((k for k in range(4) if ps[k] is not None), key=lambda k: -ps[k]["priority"])
	back = (scene["BACK_R"], scene["BACK_G"], scene["BACK_B"])
	fb = framebuffer(scene, n, control_level)
	width = 640 if _get(scene, n, "HIRES") else scene["TV_WIDTH"]
	rows = []
	for y in range(scene["TV_HEIGHT"]):
		row = []
		for x in range(width):
			under, under_prio = back, 0
			for k in order:
				c = planes.dot(ps[k], lay[k], x, y)
				if c is not None:
					under, under_prio = c, ps[k]["priority"]
					break
			colour = under
			word = fb.get((x, y))
			if word is not None:
				kind, c, number = decode(scene, n, word)
				if number > under_prio:
					colour = tuple(ch >> 1 for ch in under) if kind == "shadow" else c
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
	if _get(scene, n, "SHADOW"):
		out.append(("SDCTL", REG["SDCTL"], SDCTL_SHADOWED, 0x003F))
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
