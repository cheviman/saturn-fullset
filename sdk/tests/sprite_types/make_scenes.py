# Name:         make_scenes.py
# Description:  Writes scenes.h, the sprites-over-planes test's scenes (#126): two cell planes with holes (NBG0 at
#               priority 3, NBG1 at 5, in the planes test's keys so planes_rules.py lays them out), a sprite character
#               and a shadow one, and a scene a sprite type (0 to 7 at 320 x 224 with a 16-bit frame buffer, 8 to F at
#               640 x 224 with an 8-bit one), plus RGB beside palette and colour RAM mode 0. Each scene draws a sprite
#               at each priority level the type holds, over and under the planes, and shadows where the type has
#               them. The MSB shadow's scenes (#307) draw sprite shadows and transparent shadows over the planes on
#               types 2 and 7, with their controls. Run it after a change here; scenes.h is checked in.
# Version:      0.1.1
# Created:      26-11-2026
# Modified:     29-11-2026
# Author:       Sebastian Toyos

import os

HERE = os.path.dirname(os.path.abspath(__file__))

# The sprite types' priority and ratio bits and whether they have the shadow bit (ST-058-R2 Figure 9.1, pp. 200-202),
# for the scene's request; sprite_format.c picks or takes the type.
PR_BITS = [2, 3, 1, 2, 2, 3, 3, 3, 1, 1, 2, 0, 1, 1, 2, 0]
CC_BITS = [3, 2, 3, 2, 3, 1, 2, 3, 0, 1, 0, 2, 0, 1, 0, 2]
HAS_SD = [False, False, True, True, True, True, True, True] + [False] * 8
# The priority numbers of the levels, in this order: under both planes (2), between them (4), under everything
# again (1), over both (6). A type with fewer levels takes the first ones; one level is over both. The top level is
# the shadow's: over both planes with four levels, between them with two.
NUMBERS = [2, 4, 1, 6]
NBG0_PRIORITY, NBG1_PRIORITY = 3, 5
# The sprites' colour RAM region (SPCAOS 2): past the planes' regions at 0 and 256 (scroll_plane.h).
SPRITE_CRAM = 512
# A sprite is 16 x 16 dots of 16 colours (colour mode 0, VDP1 manual): dot (u, v) is code 1 + (u / 4 + 3 (v / 4))
# mod 14, so no dot is 0 (transparent) or 15.
CHAR_W, CHAR_H = 16, 16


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


def rgb555(i, salt):
	return (((i * 7 + salt) % 31) + 1) | ((((i * 13 + salt) % 31) + 1) << 5) | ((((i * 19 + salt) % 31) + 1) << 10)


# A sprite's kind: a plain one, a normal shadow (Figure 14.3, p. 257), a sprite shadow (its colour word's SD bit, the
# MSB of types 2 to 7) and a transparent shadow (the word 8000H), Figure 14.5, p. 259.
PLAIN, NORMAL_SHADOW, SPRITE_SHADOW, TRANSPARENT_SHADOW = 0, 1, 2, 3
# The screens a scene's shadows darken, in the scene's own bits (main.c and the rules turn them into SDCTL's): NBG0,
# NBG1, the back screen.
SHADOW_NBG0, SHADOW_NBG1, SHADOW_BACK = 1, 2, 4
SHADOW_ALL = SHADOW_NBG0 | SHADOW_NBG1 | SHADOW_BACK
# The MSB scenes' priority numbers: level 0 over both planes, since a transparent shadow's priority bits are 0 and it
# takes level 0's number; then under both, between them, under everything.
MSB_NUMBERS = [6, 2, 4, 1]


def scene(n, t, rgb=False, cram_mode=1, msb=None, base=-1):
	"""A scene of type t. msb: the MSB shadow's scene, {"screens", "transparent", "sprite", "levels_from"}: sprite
	shadows (one a level, levels from levels_from up) and transparent shadows, with SDCTL's screens and TPSDSL; base: the
	scene a control is the variation of."""
	hires = t >= 8
	levels = 1 if PR_BITS[t] == 0 else min(1 << (PR_BITS[t] - (1 if (rgb and t in (0, 1)) else 0)), len(NUMBERS))
	ordered = MSB_NUMBERS if msb else NUMBERS
	numbers = ordered[:levels] if levels > 1 else [6]
	sprites = []
	for i in range(levels):
		# Two sprites a level, one above the other, across the planes' holes; each a 16-colour bank of its own.
		for j in range(2):
			sprites.append({"x": 24 + 48 * i, "y": 40 + 56 * j, "level": i,
				"ratio": (i + j) % (1 << CC_BITS[t]), "bank": 0x10 * (1 + (2 * i + j) % 3), "shadow": 0})
	if not rgb:
		# A normal shadow (Figure 14.3, p. 257) at the top level, over both planes and the back screen. The MSB
		# shadow is left out: whether a transparent shadow's priority bits (0, Figure 14.5) decide which screens it
		# darkens is not in our copy of p. 258.
		sprites.append({"x": 230, "y": 40, "level": 0 if msb else levels - 1, "ratio": 0, "bank": 0, "shadow": NORMAL_SHADOW})
	if rgb:
		sprites.append({"x": 200, "y": 150, "level": 0, "ratio": 0, "bank": 0, "shadow": 0, "rgb": rgb555(5, 9) | 0x8000})
	if msb:
		# The sprite shadows: a sprite a level below the others, each over or under the planes by its number.
		for i in range(msb["levels_from"], levels):
			sprites.append({"x": 24 + 48 * (i - msb["levels_from"]), "y": 152, "level": i,
				"ratio": i % (1 << CC_BITS[t]), "bank": 0x10 * (1 + i % 3), "shadow": SPRITE_SHADOW})
		# The transparent shadows, at level 0 (their priority bits are 0), across plane dots and holes.
		if msb["transparent_sprites"]:
			for x, y in ((230, 96), (270, 40), (200, 152)):
				sprites.append({"x": x, "y": y, "level": 0, "ratio": 0, "bank": 0, "shadow": TRANSPARENT_SHADOW})
	shadows = msb["screens"] if msb else (SHADOW_ALL if not rgb else 0)
	return {"type": t, "hires": hires, "rgb": rgb, "cram_mode": cram_mode, "numbers": numbers, "levels": levels,
		"ratios": 1 << CC_BITS[t], "sprites": sprites, "shadows": shadows,
		"transparent": int(bool(msb and msb["transparent"])), "msb": int(bool(msb and msb["sprite"])), "base": base}


SCENES = [scene(n, t) for n, t in enumerate(range(16))]
# 16: RGB beside palette on type 1; 17: colour RAM mode 0 on type 3.
SCENES.append(scene(16, 1, rgb=True))
SCENES.append(scene(17, 3, cram_mode=0))
# 18 and 19: the MSB shadow on types 2 and 7, every screen in SDCTL and TPSDSL 1.
MSB_ON = {"screens": SHADOW_ALL, "transparent": True, "sprite": True, "levels_from": 0, "transparent_sprites": True}
SCENES.append(scene(18, 2, msb=MSB_ON))
SCENES.append(scene(19, 7, msb=MSB_ON))
# The MSB's controls on scene 18: 20, TPSDSL 0 (the transparent shadows leave the screens whole, the sprite shadows
# don't change); 21, NBG1's SDCTL bit off (the transparent and normal shadows leave NBG1 whole); 22, a type without
# the shadow bit, type 0, whose MSB is a priority bit (Figure 9.1, p. 201): the sprite shadows' sprites at levels 2
# and 3, whose words have the MSB at 1, are drawn whole.
SCENES.append(scene(20, 2, msb=dict(MSB_ON, transparent=False), base=18))
SCENES.append(scene(21, 2, msb=dict(MSB_ON, screens=SHADOW_NBG0 | SHADOW_BACK), base=18))
SCENES.append(scene(22, 0, msb={"screens": SHADOW_ALL, "transparent": True, "sprite": False, "levels_from": 2,
	"transparent_sprites": False}))
# The control: scene CONTROL_SCENE's first sprite of level CONTROL_LEVEL drawn one level higher (its priority bits
# + 1), over the plane it was under.
CONTROL_SCENE, CONTROL_SPRITE = 3, 0
MAX_SPRITES = 16


def table(name, kind, values, per_line=12, fmt="0x%08X"):
	lines = ["static const %s scene_%s[] = {" % (kind, name)]
	for i in range(0, len(values), per_line):
		lines.append("\t" + ", ".join(fmt % v for v in values[i:i + per_line]) + ",")
	lines.append("};")
	return "\n".join(lines)


def main():
	out = ["""/**
 *    Name:         scenes.h
 *    Description:  The sprites-over-planes test's scenes (#126), written by make_scenes.py: the planes (in the
 *                  planes test's keys), the sprite characters and palettes, and a scene a sprite type. main.c draws
 *                  one scene a disc; sprite_types_rules.py works out each scene's registers, command tables and frame
 *                  from this file alone.
 *    Version:      0.1.0
 *    Created:      26-11-2026
 *    Modified:     26-11-2026
 *    Author:       Sebastian Toyos
 */

#ifndef _SPRITE_TYPES_SCENES_H_
#define _SPRITE_TYPES_SCENES_H_

#include <stdint.h>
"""]
	defs = [("COUNT", len(SCENES)), ("SHADOW_NBG0", SHADOW_NBG0), ("SHADOW_NBG1", SHADOW_NBG1),
		("SHADOW_BACK", SHADOW_BACK), ("KIND_NORMAL_SHADOW", NORMAL_SHADOW), ("KIND_SPRITE_SHADOW", SPRITE_SHADOW),
		("KIND_TRANSPARENT_SHADOW", TRANSPARENT_SHADOW), ("CONTROL_SCENE", CONTROL_SCENE), ("CONTROL_SPRITE", CONTROL_SPRITE),
		("TV_WIDTH", 320), ("TV_HEIGHT", 224), ("BACK_R", 4), ("BACK_G", 6), ("BACK_B", 10), ("BACK_VRAM", 0x7FFFE),
		("CHAR_W", CHAR_W), ("CHAR_H", CHAR_H), ("SPRITE_CRAM", SPRITE_CRAM), ("MAX_SPRITES", MAX_SPRITES)]
	for n, s in enumerate(SCENES):
		p = "S%d_" % n
		defs += [(p + "TYPE", s["type"]), (p + "HIRES", int(s["hires"])), (p + "RGB", int(s["rgb"])),
			(p + "CRAM_MODE", s["cram_mode"]), (p + "LEVELS", s["levels"]), (p + "RATIOS", s["ratios"]),
			(p + "SPRITES", len(s["sprites"])), (p + "SHADOWS", s["shadows"]), (p + "TRANSPARENT", s["transparent"]),
			(p + "MSB", s["msb"]), (p + "BASE", s["base"])]
		for i in range(4):
			defs.append((p + "NUMBER%d" % i, s["numbers"][i] if i < len(s["numbers"]) else 0))
		# The planes, in the planes test's keys (planes_rules.planes): NBG0 and NBG1, 16 colours, 8x8 tiles, maps
		# of 8 x 8 that fill their page.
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
	# Plane tiles: tile 0 the transparent code, tiles 1 and 2 all code 1 and 2. Cells: five of seven transparent, so a
	# plane has holes.
	tiles = [0] * 8 + [0x11111111] * 8 + [0x22222222] * 8
	cells = [0, 1, 0, 0, 2, 0, 0]
	for n in range(len(SCENES)):
		for k in (0, 1):
			out.append(table("s%d_nbg%d_tiles" % (n, k), "uint32_t", tiles))
			out.append(table("s%d_nbg%d_cells" % (n, k), "uint32_t", cells))
			out.append(table("s%d_nbg%d_palettes" % (n, k), "uint16_t", [rgb555(i, 3 + 8 * k) for i in range(16)], 16,
				"0x%04X"))
		s = SCENES[n]
		fields = []
		for sp in s["sprites"]:
			fields += [sp["x"], sp["y"], sp["level"], sp["ratio"], sp["bank"], sp["shadow"], sp.get("rgb", 0)]
		out.append(table("s%d_sprites" % n, "int32_t", fields, 7, "%d"))
	out.append(table("char", "uint32_t", char_dots(), 8))
	# The sprites' palette: 256 entries from SPRITE_CRAM, dim enough to tell a halved plane from a sprite.
	out.append(table("sprite_palette", "uint16_t", [rgb555(i, 17) for i in range(256)], 16, "0x%04X"))
	out.append("\n#endif /* !_SPRITE_TYPES_SCENES_H_ */\n")
	with open(os.path.join(HERE, "scenes.h"), "w", encoding="utf-8", newline="\n") as f:
		f.write("\n".join(out))


if __name__ == "__main__":
	main()
