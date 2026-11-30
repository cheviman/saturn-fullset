# Name:         make_scenes.py
# Description:  Writes scenes.h, the rotation planes test's scenes (#124): two tile sets (8x8 tiles of 16 colours
#               with two palettes, 16x16 tiles of 256 colours), their cell tables, a bit map's pattern, and each
#               scene's screens, rotation parameter mode, maps, screen-over processes and views or floors. Every
#               tile is one colour code, so a dot's colour says which tile is under it. Run it after a change here;
#               scenes.h is checked in. #309: tile sets 3 and 4, tile sets 0's and 1's tiles with 32-bit palettes
#               for colour RAM mode 2, and the scenes that draw them in that mode.
# Version:      0.1.1
# Created:      24-11-2026
# Modified:     29-11-2026
# Author:       Sebastian Toyos

import os

HERE = os.path.dirname(os.path.abspath(__file__))

# angle_t is 65536 a turn (gamemath/angle.h); fix16_t is 16.16 (gamemath/fix16.h).
TURN = 65536
ONE = 0x10000

# scroll_plane.h's plane_cell_t: tile bits 15-0, palette 23-16, flags 31-24 (flip H 1, flip V 2, special colour 8).
FLIP_H, FLIP_V, SPECIAL_COLOR = 0x01, 0x02, 0x08


def cell(tile, palette=0, flags=0):
	return (flags << 24) | ((palette & 0xFF) << 16) | (tile & 0xFFFF)


def angle(deg):
	return int(round(deg * TURN / 360.0)) & 0xFFFF


def fix(v):
	return int(round(v * ONE))


def rgb555(i, salt):
	return ((((i * 7 + salt) % 31) + 1) | ((((i * 13 + salt * 3) % 31) + 1) << 5) | ((((i * 19 + salt * 5) % 31) + 1) << 10))


# Tile set 0: 8x8 tiles of 16 colours, tile t all code t (tile 0 all the transparent code), two palettes.
TILES0 = 8
tiles0 = []
for t in range(TILES0):
	tiles0 += [int(("%X" % t) * 8, 16)] * 8  # 8 rows of 8 four-bit dots: one 32-bit word a row
pal0 = [rgb555(i, 3) for i in range(16)] + [rgb555(i, 11) for i in range(16)]
# Tile set 1: 16x16 tiles of 256 colours, tile t all code 16 + 9 t (four cells of 64 bytes each).
TILES1 = 8
tiles1 = []
for t in range(TILES1):
	code = 16 + 9 * t
	tiles1 += [code * 0x01010101] * (4 * 64 // 4)
pal1 = [rgb555(i, 7) for i in range(256)]
# Tile set 2 (#131): tile set 0's tiles with two dim palettes, every channel 1 to 15, and the line colours' palette
# (128 entries, channels 0 to 15): a dot and its line colour added as they are stay under 32.


def dim(i, salt):
	return (((i * 5 + salt) % 15) + 1) | ((((i * 11 + salt) % 15) + 1) << 5) | ((((i * 7 + salt) % 15) + 1) << 10)


pal2 = [dim(i, 2) for i in range(16)] + [dim(i, 9) for i in range(16)]
# Tile sets 3 and 4 (#309): tile sets 0's and 1's tiles with palettes of 32-bit colours for colour RAM mode 2, 8 bits
# a channel (ST-058-R2 Figure 3.9: red bits 7-0, green 15-8, blue 23-16), every channel's three low bits varying.


def rgb888(i, salt):
	return (((i * 29 + salt * 7) % 254) + 1) | ((((i * 53 + salt * 3) % 254) + 1) << 8) | ((((i * 97 + salt) % 254) + 1) << 16)


pal3 = [rgb888(i, 3) for i in range(16)] + [rgb888(i, 11) for i in range(16)]
pal4 = [rgb888(i, 7) for i in range(256)]
pal_lines = [((i * 3) % 16) | (((i * 7) % 16) << 5) | (((i * 13) % 16) << 10) for i in range(128)]
# Where the line colours' palette goes in colour RAM (past both tile sets' palettes of a 16-colour plane), and the
# line colour screen's one table entry (bits 10-7 of the colour RAM address, the coefficient giving 6-0).
LINE_CRAM = 128
LINE_TABLE_VRAM = 0x7FFFC

# Cell tables: map entry (x, y) is table[(x * STEP_X + y * STEP_Y) mod its length].
cells = {
	# one word: palettes 0 and 1 share bits 6-4; flips only
	"plain": [cell(1), cell(2, 1), cell(3, 0, FLIP_H), cell(4, 1), cell(5, 0, FLIP_V), cell(6, 1), cell(7), cell(2),
		cell(5, 1), cell(3)],
	# two words: the special colour calculation bit (no colour calculation is on, so it draws as plain)
	"special": [cell(7, 0, SPECIAL_COLOR), cell(6), cell(1, 1), cell(4, 0, SPECIAL_COLOR), cell(2, 1), cell(3),
		cell(5)],
	# holes: tile 0 is the transparent code
	"holes": [cell(1), cell(0), cell(4, 1), cell(0), cell(6), cell(3, 1), cell(0), cell(7)],
	# 256 colours: one palette
	"big": [cell(1), cell(5), cell(2), cell(7), cell(3), cell(0), cell(6), cell(4), cell(2)],
}
CELLS_ORDER = ["plain", "special", "holes", "big"]

# The bit map (RBG0, 256 colours, 512 x 256): dot (x, y) is code 1 + ((x / BLOCK) STEP_X + (y / BLOCK) STEP_Y) mod
# MOD, with tile set 1's palette.
BITMAP = {"BLOCK": 32, "STEP_X": 3, "STEP_Y": 5, "MOD": 15, "W": 512, "H": 256}

# Rotation parameter modes (RPMD) and screen-over processes (PLSZ RxOVR).
MODE_A, MODE_B, MODE_COEF, MODE_WINDOW = 0, 1, 2, 3
OVER_REPEAT, OVER_PATTERN, OVER_CLEAR, OVER_CLEAR_512 = 0, 1, 2, 3


def view(az=0.0, ax=0.0, ay=0.0, k=(1.0, 1.0), c=(160, 112, 0), p=None, m=(0.0, 0.0)):
	p = c if p is None else p
	return {"KIND": 1, "AX": angle(ax), "AY": angle(ay), "AZ": angle(az), "KX": fix(k[0]), "KY": fix(k[1]),
		"CX": c[0], "CY": c[1], "CZ": c[2], "PX": p[0], "PY": p[1], "PZ": p[2], "MX": fix(m[0]), "MY": fix(m[1])}


def floor(yaw, height, horizon, focal, centre, x, y):
	return {"KIND": 2, "YAW": angle(yaw), "HEIGHT": fix(height), "HORIZON": horizon, "FOCAL": focal,
		"FCENTRE": centre, "FX": fix(x), "FY": fix(y)}


def image(cells_name, w, h, sx, sy, over=OVER_REPEAT, over_cell=0):
	return {"CELLS": CELLS_ORDER.index(cells_name), "MAP_W": w, "MAP_H": h, "STEP_X": sx, "STEP_Y": sy,
		"OVER": over, "OVER_CELL": over_cell}


# Each scene: RBG0 (and RBG1), the parameters' images and views. tileset 0: 8x8 at 16 colours; 1: 16x16 at 256.
SCENES = [
	# 0: parameter A turned 30 degrees about the screen's centre, the map repeated.
	{"R0": {"TILESET": 0, "MODE": MODE_A, "PRIORITY": 3}, "A": image("plain", 64, 64, 3, 7), "VA": view(az=30)},
	# 1: A at -75 degrees about (80, 60), half the dots a plane dot, shifted; 16x16 tiles, 256 colours.
	{"R0": {"TILESET": 1, "MODE": MODE_A, "PRIORITY": 5}, "A": image("big", 32, 32, 2, 5),
		"VA": view(az=-75, k=(0.5, 0.5), c=(80, 60, 0), m=(37.5, -20.25))},
	# 2: A tilted 40 degrees about X and turned 160 about Z, two plane dots a screen dot, transparent outside; the
	# plane's corner under the screen. Two-word names (the special bit), a map of 2 x 2 pages.
	{"R0": {"TILESET": 0, "MODE": MODE_A, "PRIORITY": 3}, "A": image("special", 128, 128, 5, 3, OVER_CLEAR),
		"VA": view(az=160, ax=40, k=(2.0, 2.0), m=(-2048 + 40.0, -2048 + 120.0))},
	# 3: parameter B (mode 1), the screen-over pattern outside, a map of 2 x 1 pages.
	{"R0": {"TILESET": 0, "MODE": MODE_B, "PRIORITY": 2}, "B": image("plain", 128, 64, 1, 4, OVER_PATTERN, cell(6, 1)),
		"VB": view(az=10, k=(1.25, 1.25), m=(-160.0, -100.0))},
	# 4: A with the display area 0 <= X, Y < 512 and transparent outside, different scales on X and Y.
	{"R0": {"TILESET": 0, "MODE": MODE_A, "PRIORITY": 4}, "A": image("plain", 64, 64, 7, 2, OVER_CLEAR_512),
		"VA": view(az=-20, k=(1.5, 0.75), c=(100, 80, 0), m=(-60.0, -40.0))},
	# 5: a floor on A (mode 0): transparent on and above the horizon.
	{"R0": {"TILESET": 0, "MODE": MODE_A, "PRIORITY": 3}, "A": image("plain", 64, 64, 3, 5),
		"VA": floor(yaw=20, height=40.0, horizon=80, focal=160, centre=160, x=1000.0, y=1000.0)},
	# 6: the floor on A and a sky on B (mode 2): above the horizon, A's coefficient MSB shows B.
	{"R0": {"TILESET": 0, "MODE": MODE_COEF, "PRIORITY": 3}, "A": image("plain", 64, 64, 2, 9),
		"B": image("special", 64, 64, 1, 1), "VA": floor(yaw=-35, height=24.0, horizon=60, focal=200, centre=150,
		x=300.0, y=-500.0), "VB": view(az=0, m=(17.0, 9.0))},
	# 7: A and B by the rotation parameter window (mode 3): B inside W0.
	{"R0": {"TILESET": 0, "MODE": MODE_WINDOW, "PRIORITY": 3}, "A": image("plain", 64, 64, 3, 7),
		"B": image("special", 64, 64, 2, 3), "VA": view(az=15), "VB": view(az=-15, k=(0.8, 0.8)),
		"WINDOW": (100, 60, 219, 163)},
	# 8: RBG0 (parameter A, holes) over RBG1 (parameter B).
	{"R0": {"TILESET": 0, "MODE": MODE_A, "PRIORITY": 4}, "A": image("holes", 64, 64, 1, 3), "VA": view(az=45),
		"R1": {"TILESET": 0, "PRIORITY": 2}, "B": image("plain", 64, 64, 2, 5),
		"VB": view(az=-30, k=(1.5, 1.5), m=(11.0, 0.0))},
	# 9: RBG0's bit map (256 colours, 512 x 256) turned and scaled, repeated.
	{"R0": {"TILESET": 1, "MODE": MODE_A, "PRIORITY": 3, "BITMAP": 1}, "A": image("plain", 0, 0, 0, 0),
		"VA": view(az=-35, k=(1.5, 1.5), m=(5.0, 3.0))},
	# 10 (#131): parameter A reads Xst again on every line (RPRCTL RAXSTRE), and an interrupt at line 112 moves Xst:
	# the lines below move.
	{"R0": {"TILESET": 0, "MODE": MODE_A, "PRIORITY": 3}, "A": image("plain", 64, 64, 3, 7), "VA": view(az=25),
		"REREAD": {"LINE": 112, "XST": 37.0}},
	# 11 (#131): a floor whose coefficients carry a line colour a line (KTCTL RAKLCE), added as it is to the plane
	# (the line colour screen inserted under RBG0, colour calculation mode 1).
	{"R0": {"TILESET": 2, "MODE": MODE_A, "PRIORITY": 3}, "A": image("plain", 64, 64, 2, 5),
		"VA": floor(yaw=10, height=30.0, horizon=70, focal=180, centre=160, x=200.0, y=300.0),
		"LINES": {"STEP": 5}},
	# 12 (#309): scene 8 in colour RAM mode 2, tile set 3 on both screens.
	{"R0": {"TILESET": 3, "MODE": MODE_A, "PRIORITY": 4}, "A": image("holes", 64, 64, 1, 3), "VA": view(az=45),
		"R1": {"TILESET": 3, "PRIORITY": 2}, "B": image("plain", 64, 64, 2, 5),
		"VB": view(az=-30, k=(1.5, 1.5), m=(11.0, 0.0)), "CRAM_MODE": 2},
	# 13 (#309): scene 9 in colour RAM mode 2: the bit map of 256 colours with tile set 4's palette.
	{"R0": {"TILESET": 4, "MODE": MODE_A, "PRIORITY": 3, "BITMAP": 1}, "A": image("plain", 0, 0, 0, 0),
		"VA": view(az=-35, k=(1.5, 1.5), m=(5.0, 3.0)), "CRAM_MODE": 2},
	# 14 (#309): scene 1 in colour RAM mode 2: 16x16 tiles of 256 colours, tile set 4.
	{"R0": {"TILESET": 4, "MODE": MODE_A, "PRIORITY": 5}, "A": image("big", 32, 32, 2, 5),
		"VA": view(az=-75, k=(0.5, 0.5), c=(80, 60, 0), m=(37.5, -20.25)), "CRAM_MODE": 2},
]
# The #131 controls: scene 10 without RAXSTRE, scene 11 without RAKLCE.
CONTROL_REREAD_SCENE = 10
CONTROL_LINES_SCENE = 11
# The control disc: scene CONTROL_SCENE with the matrix's B and D swapped in VRAM (the transposed matrix of a turn
# about Z alone).
CONTROL_SCENE = 0


def table(name, kind, values, per_line=8):
	lines = ["static const %s scene_%s[] = {" % (kind, name)]
	for i in range(0, len(values), per_line):
		lines.append("\t" + ", ".join("0x%08X" % (v & 0xFFFFFFFF) if kind == "uint32_t" else "0x%04X" % v
			for v in values[i:i + per_line]) + ",")
	lines.append("};")
	return "\n".join(lines)


def main():
	out = []
	out.append("""/**
 *    Name:         scenes.h
 *    Description:  The rotation planes test's scenes (#124), written by make_scenes.py: the tile sets, palettes and
 *                  cell tables, the bit map's pattern and each scene's screens and views. main.c draws one scene a
 *                  disc; rotation_rules.py works out each scene's registers, VRAM, colour RAM and frame from this file
 *                  alone.
 *    Version:      0.1.0
 *    Created:      24-11-2026
 *    Modified:     24-11-2026
 *    Author:       Sebastian Toyos
 */

#ifndef _ROTATION_SCENES_H_
#define _ROTATION_SCENES_H_

#include <stdint.h>
""")
	defs = [("COUNT", len(SCENES)), ("CONTROL_SCENE", CONTROL_SCENE), ("CONTROL_REREAD_SCENE", CONTROL_REREAD_SCENE),
		("CONTROL_LINES_SCENE", CONTROL_LINES_SCENE), ("LINE_CRAM", LINE_CRAM), ("LINE_TABLE_VRAM", LINE_TABLE_VRAM),
		("TILES2_COUNT", TILES0), ("PAL2_COUNT", 2), ("LINE_COLOURS", len(pal_lines)), ("BACK_R", 4), ("BACK_G", 6), ("BACK_B", 10),
		("BACK_VRAM", 0x7FFFE), ("TILES0_COUNT", TILES0), ("TILES1_COUNT", TILES1), ("PAL0_COUNT", 2),
		("PAL1_COUNT", 1), ("PAL3_COUNT", 2), ("PAL4_COUNT", 1), ("TILES3_COUNT", TILES0), ("TILES4_COUNT", TILES1),
		("CELLS_COUNT", len(CELLS_ORDER))]
	defs += [("BITMAP_" + k, v) for k, v in BITMAP.items()]
	for i, name in enumerate(CELLS_ORDER):
		defs.append(("CELLS%d_LEN" % i, len(cells[name])))
	for n, s in enumerate(SCENES):
		pre = "S%d_" % n
		r0 = s["R0"]
		# #309: the colour RAM mode (RAMCTL CRMD, ST-058-R2 p. 45), 1 unless the scene names one.
		defs.append((pre + "CRAM_MODE", s.get("CRAM_MODE", 1)))
		defs += [(pre + "R0_TILESET", r0["TILESET"]), (pre + "R0_MODE", r0["MODE"]), (pre + "R0_PRIORITY", r0["PRIORITY"]),
			(pre + "R0_BITMAP", r0.get("BITMAP", 0))]
		r1 = s.get("R1")
		defs += [(pre + "R1_ON", 1 if r1 else 0), (pre + "R1_TILESET", r1["TILESET"] if r1 else 0),
			(pre + "R1_PRIORITY", r1["PRIORITY"] if r1 else 0)]
		for p in ("A", "B"):
			im = s.get(p)
			defs.append((pre + p + "_ON", 1 if im else 0))
			for k in ("CELLS", "MAP_W", "MAP_H", "STEP_X", "STEP_Y", "OVER", "OVER_CELL"):
				defs.append((pre + p + "_" + k, im[k] if im else 0))
			v = s.get("V" + p)
			defs.append((pre + "V" + p + "_KIND", v["KIND"] if v else 0))
			for k in ("AX", "AY", "AZ", "KX", "KY", "CX", "CY", "CZ", "PX", "PY", "PZ", "MX", "MY",
				"YAW", "HEIGHT", "HORIZON", "FOCAL", "FCENTRE", "FX", "FY"):
				defs.append((pre + "V" + p + "_" + k, (v or {}).get(k, 0)))
		rr = s.get("REREAD")
		defs += [(pre + "REREAD_X", 1 if rr else 0), (pre + "CHANGE_LINE", rr["LINE"] if rr else 0),
			(pre + "CHANGE_XST", fix(rr["XST"]) if rr else 0)]
		ln = s.get("LINES")
		defs += [(pre + "LINES_ON", 1 if ln else 0), (pre + "LINES_STEP", ln["STEP"] if ln else 0)]
		w = s.get("WINDOW")
		defs += [(pre + "WIN_ON", 1 if w else 0)] + [(pre + "WIN_" + k, (w[i] if w else 0)) for i, k in
			enumerate(("X0", "Y0", "X1", "Y1"))]
	for name, value in defs:
		out.append("#define SCENE_%s %d" % (name, value))
	out.append("")
	out.append(table("tiles0", "uint32_t", tiles0))
	out.append(table("tiles1", "uint32_t", tiles1))
	out.append(table("pal0", "uint16_t", pal0, 16))
	out.append(table("pal1", "uint16_t", pal1, 16))
	out.append(table("pal2", "uint16_t", pal2, 16))
	out.append(table("pal_lines", "uint16_t", pal_lines, 16))
	out.append(table("pal3", "uint32_t", pal3))
	out.append(table("pal4", "uint32_t", pal4))
	for i, name in enumerate(CELLS_ORDER):
		out.append("// %s" % name)
		out.append(table("cells%d" % i, "uint32_t", cells[name]))
	out.append("\n#endif /* !_ROTATION_SCENES_H_ */\n")
	with open(os.path.join(HERE, "scenes.h"), "w", encoding="utf-8", newline="\n") as f:
		f.write("\n".join(out))


if __name__ == "__main__":
	main()
