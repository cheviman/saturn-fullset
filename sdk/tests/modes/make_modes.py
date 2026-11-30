# Name:         make_modes.py
# Description:  Writes scenes.h, the display modes test's scenes (#128): one a display mode the VDP2 manual allows
#               (ST-058-R2 TVMD, pp. 16-17): 320, 352, 640 and 704 dots by 224 and 240 lines on an NTSC console and
#               224, 240 and 256 on a PAL one, each non-interlaced, single- and double-density interlaced, and the
#               exclusive monitor's four 480-line modes. Each draws two planes with holes and, but on the exclusive
#               monitor (no VDP1 mode, VDP1 Table 4.2), sprites, a polygon and a line at the display's corners, edges
#               and centre, with an RGB sprite where the frame buffer is 16 bits. Run it after a change here.
# Version:      0.1.1
# Created:      26-11-2026
# Modified:     29-11-2026
# Author:       Sebastian Toyos

import os

HERE = os.path.dirname(os.path.abspath(__file__))

# TVMD HRESO (p. 16): 320, 352, 640, 704 dots; 4 to 7 the exclusive monitor's, 480 lines. VRESO (p. 17): 224, 240,
# 256 lines (256 a PAL TV's). LSMD (p. 17): 0 none, 2 single-density, 3 double-density (twice the lines).
WIDTHS = {0: 320, 1: 352, 2: 640, 3: 704, 4: 320, 5: 352, 6: 640, 7: 704}
LINES = {0: 224, 1: 240, 2: 256}
EXCLUSIVE_LINES = 480
NBG0_PRIORITY, NBG1_PRIORITY = 3, 5
# The sprites' two levels: over both planes (6) and under both (2), in sprite_format's level order.
NUMBERS = [6, 2]
SPRITE_CRAM = 512
# Colour RAM mode 1, 2048 RGB555 colours (ST-058-R2 3.4, p. 43): planes_rules.py reads each scene's (#309).
CRAM_MODE = 1
CHAR_W, CHAR_H = 16, 16
# An item: kind (0 sprite, 1 polygon, 2 line, 3 RGB sprite), x0, y0, x1, y1, level, bank or colour.
SPRITE, POLYGON, LINE, RGB_SPRITE = 0, 1, 2, 3


def rgb555(i, salt):
	return (((i * 7 + salt) % 31) + 1) | ((((i * 13 + salt) % 31) + 1) << 5) | ((((i * 19 + salt) % 31) + 1) << 10)


def modes():
	out = []
	for pal in (0, 1):
		for hreso in range(4):
			for vreso in ((0, 1, 2) if pal else (0, 1)):
				for lsmd in (0, 2, 3):
					h = LINES[vreso] * (2 if lsmd == 3 else 1)
					out.append({"pal": pal, "hreso": hreso, "vreso": vreso, "lsmd": lsmd, "w": WIDTHS[hreso], "h": h,
						"byte": hreso >= 2, "sprites": 1})
	for hreso in range(4, 8):
		out.append({"pal": 0, "hreso": hreso, "vreso": 0, "lsmd": 0, "w": WIDTHS[hreso], "h": EXCLUSIVE_LINES,
			"byte": False, "sprites": 0})
	return out


def items(m):
	"""The VDP1's items at the display's corners, edges and centre (coordinates in the display's dots, the
	double-density interlace's lines included); partly outside on the right and the bottom."""
	w, h = m["w"], m["h"]
	out = [
		(SPRITE, 8, 8, 0, 0, 0, 0x10),
		(SPRITE, w - 12, 8, 0, 0, 1, 0x20),
		(SPRITE, 8, h - 12, 0, 0, 0, 0x30),
		(SPRITE, w // 2 - 8, h // 2 - 8, 0, 0, 1, 0x10),
		(SPRITE, w - 12, h - 12, 0, 0, 0, 0x20),
		(POLYGON, w // 4, h // 4, w // 4 + 23, h // 4 + 11, 0, 0x45),
		(LINE, w // 4, (3 * h) // 4, (3 * w) // 4, (3 * h) // 4, 0, 0x57),
	]
	if not m["byte"]:
		out.append((RGB_SPRITE, (3 * w) // 4 - 16, h // 4, 0, 0, 0, 0))
	return out


def table(name, kind, values, per_line=12, fmt="0x%08X"):
	lines = ["static const %s scene_%s[] = {" % (kind, name)]
	for i in range(0, len(values), per_line):
		lines.append("\t" + ", ".join(fmt % v for v in values[i:i + per_line]) + ",")
	lines.append("};")
	return "\n".join(lines)


def char_dots():
	out = []
	for v in range(CHAR_H):
		row = 0
		for u in range(CHAR_W):
			row = (row << 4) | (1 + (u // 4 + 3 * (v // 4)) % 14)
			if u % 8 == 7:
				out.append(row)
				row = 0
	return out


def rgb_char():
	"""The RGB sprite's 16 x 16 words: MSB set, a colour a 4 x 4 block (colour mode 5, VDP1 manual)."""
	return [0x8000 | rgb555((u // 4) + 4 * (v // 4), 29) for v in range(CHAR_H) for u in range(CHAR_W)]


def main():
	ms = modes()
	# The controls: a 640-dot mode with the RGB sprite (the layer refuses RGB in an 8-bit frame buffer), the
	# exclusive monitor with sprites (no VDP1 mode), 256 lines on an NTSC console.
	control_rgb = next(n for n, m in enumerate(ms) if m["hreso"] == 2 and m["lsmd"] == 0 and m["vreso"] == 0 and not m["pal"])
	control_exclusive = next(n for n, m in enumerate(ms) if m["hreso"] == 4)
	control_pal256 = next(n for n, m in enumerate(ms) if m["vreso"] == 2)
	out = ["""/**
 *    Name:         scenes.h
 *    Description:  The display modes test's scenes (#128), written by make_modes.py: a scene a display mode, the
 *                  planes in the planes test's keys, the sprite characters and palettes. main.c draws one a disc;
 *                  modes_rules.py works out each one's frame from this file alone.
 *    Version:      0.1.1
 *    Created:      26-11-2026
 *    Modified:     29-11-2026
 *    Author:       Sebastian Toyos
 */

#ifndef _MODES_SCENES_H_
#define _MODES_SCENES_H_

#include <stdint.h>
"""]
	defs = [("COUNT", len(ms)), ("CONTROL_RGB", control_rgb), ("CONTROL_EXCLUSIVE", control_exclusive), ("CONTROL_PAL256", control_pal256),
		("TV_WIDTH", 320), ("TV_HEIGHT", 224), ("BACK_R", 4), ("BACK_G", 6), ("BACK_B", 10), ("BACK_VRAM", 0x7FFFE),
		("CHAR_W", CHAR_W), ("CHAR_H", CHAR_H), ("SPRITE_CRAM", SPRITE_CRAM), ("NUMBER0", NUMBERS[0]),
		("NUMBER1", NUMBERS[1]), ("ITEM_FIELDS", 7)]
	for n, m in enumerate(ms):
		p = "S%d_" % n
		its = items(m)
		defs += [(p + "CRAM_MODE", CRAM_MODE), (p + "PAL", m["pal"]), (p + "HRESO", m["hreso"]),
			(p + "VRESO", m["vreso"]), (p + "LSMD", m["lsmd"]),
			(p + "WIDTH", m["w"]), (p + "HEIGHT", m["h"]), (p + "BYTE", int(m["byte"])), (p + "SPRITES", m["sprites"]),
			(p + "ITEMS", len(its) if m["sprites"] else 0)]
		for k, (prio, step) in enumerate(((NBG0_PRIORITY, 3), (NBG1_PRIORITY, 5))):
			q = p + "NBG%d_" % k
			defs += [(q + "KIND", 1), (q + "COLOURS", 0), (q + "PRIORITY", prio), (q + "OPAQUE", 0),
				(q + "PN_BANK", 255), (q + "CG_BANK", 255), (q + "SCROLL_X", 0), (q + "SCROLL_Y", 0),
				(q + "PATH_X", 0), (q + "PATH_Y", 0), (q + "PALETTE_COUNT", 1), (q + "BIG", 0), (q + "TILE_COUNT", 3),
				(q + "MAP_WIDTH", 8), (q + "MAP_HEIGHT", 8), (q + "MAP_STEP_X", 1), (q + "MAP_STEP_Y", step)]
		for k in (2, 3):
			defs.append((p + "NBG%d_KIND" % k, 0))
	for name, value in defs:
		out.append("#define SCENE_%s %d" % (name, value))
	out.append("")
	tiles = [0] * 8 + [0x11111111] * 8 + [0x22222222] * 8
	cells = [0, 1, 0, 0, 2, 0, 0]
	out.append(table("tiles", "uint32_t", tiles))
	out.append(table("cells", "uint32_t", cells))
	for k in (0, 1):
		out.append(table("nbg%d_palette" % k, "uint16_t", [rgb555(i, 3 + 8 * k) for i in range(16)], 16, "0x%04X"))
	for n, m in enumerate(ms):
		fields = []
		for it in items(m):
			fields += list(it)
		out.append(table("s%d_items" % n, "int32_t", fields, 7, "%d"))
	out.append(table("char", "uint32_t", char_dots(), 8))
	out.append(table("rgb_char", "uint16_t", rgb_char(), 16, "0x%04X"))
	out.append(table("sprite_palette", "uint16_t", [rgb555(i, 17) for i in range(256)], 16, "0x%04X"))
	out.append("\n#endif /* !_MODES_SCENES_H_ */\n")
	with open(os.path.join(HERE, "scenes.h"), "w", encoding="utf-8", newline="\n") as f:
		f.write("\n".join(out))
	print("%d modes; controls: rgb %d, exclusive %d" % (len(ms), control_rgb, control_exclusive))


if __name__ == "__main__":
	main()
