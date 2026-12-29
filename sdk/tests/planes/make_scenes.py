#!/usr/bin/env python3
# -*- coding: utf-8 -*-
# Name:         make_scenes.py
# Description:  Writes scenes.h, the scroll planes test's scenes (#122), from the table below: each tile, map,
#               palette and picture made by a fixed rule, so main.c and planes.py read the same numbers.
# Version:      0.2.0
# Created:      23-11-2026
# Modified:     28-12-2026 (0.2.0: planes of two pages across, #1143); 29-11-2026
# Author:       Sebastian Toyos

import argparse
import math
import os
import sys

# The banks of each screen's pattern names and characters (or bit map), (pn, cg), 255 for none: the plan
# plane_banks.py's search makes for the scene, fixed so the layer and planes_rules.py place the data alike.
BANKS = {0: [(0, 0), (0, 0), (0, 0), (0, 1)], 1: [(0, 0), (0, 0), (0, 0), (1, 1)], 2: [(0, 0), (0, 1)], 3: [(0, 0), (0, 1)], 4: [(255, 0)], 5: [(255, 0), (255, 1), (2, 2), (2, 2)], 6: [(0, 0), (0, 0)]}

# Scene definitions
SCENES = [
	{
		"covers": "16 and 256 colours on the four screens, 8x8 and 16x16 tiles, one- and two-word pattern names, flips, two maps larger than the plane streamed past its edge both ways",
		"nbg": [
			{"kind": 1, "colours": 0, "big": 0, "tile_count": 6, "palette_count": 2, "cells_len": 37, "flags": "FLIPS", "map_w": 72, "map_h": 68, "map_step_x": 1, "map_step_y": 5, "priority": 6, "path": (700, 600), "scroll": (-301, -77)},
			{"kind": 1, "colours": 1, "big": 1, "tile_count": 5, "palette_count": 2, "cells_len": 23, "flags": "FLIPS,PR", "map_w": 40, "map_h": 36, "map_step_x": 1, "map_step_y": 7, "priority": 5, "path": (-650, 300), "scroll": (130, -45)},
			{"kind": 1, "colours": 0, "big": 1, "tile_count": 4, "palette_count": 3, "cells_len": 24, "flags": "FLIPS", "map_w": 6, "map_h": 4, "map_step_x": 1, "map_step_y": 6, "priority": 4, "opaque": 1, "scroll": (21, 13)},
			{"kind": 1, "colours": 1, "big": 0, "tile_count": 4, "palette_count": 1, "cells_len": 15, "flags": "", "map_w": 5, "map_h": 3, "map_step_x": 1, "map_step_y": 5, "priority": 3, "scroll": (-7, 250)},
		]
	},
	{
		"covers": "the other colour of each screen's pair, 2-word names by the colour calculation bit",
		"nbg": [
			{"kind": 1, "colours": 1, "big": 1, "tile_count": 4, "palette_count": 2, "cells_len": 19, "flags": "FLIPS,CC", "map_w": 9, "map_h": 7, "map_step_x": 1, "map_step_y": 9, "priority": 3, "scroll": (5, 9)},
			{"kind": 1, "colours": 0, "big": 0, "tile_count": 7, "palette_count": 4, "cells_len": 29, "flags": "FLIPS", "map_w": 70, "map_h": 66, "map_step_x": 1, "map_step_y": 3, "priority": 4, "path": (-600, -620), "scroll": (37, 400)},
			{"kind": 1, "colours": 1, "big": 0, "tile_count": 3, "palette_count": 1, "cells_len": 10, "flags": "", "map_w": 10, "map_h": 1, "map_step_x": 1, "map_step_y": 0, "priority": 2, "scroll": (0, 0)},
			{"kind": 1, "colours": 0, "big": 1, "tile_count": 3, "palette_count": 2, "cells_len": 12, "flags": "FLIPS", "map_w": 4, "map_h": 3, "map_step_x": 1, "map_step_y": 4, "priority": 1, "opaque": 1, "scroll": (-3, 2)},
		]
	},
	{
		"covers": "2048 colours on NBG0, 32,768 on NBG1 (NBG2 and NBG3 off, p. 61)",
		"nbg": [
			{"kind": 1, "colours": 2, "big": 0, "tile_count": 4, "palette_count": 1, "cells_len": 17, "flags": "FLIPS", "map_w": 17, "map_h": 1, "map_step_x": 1, "map_step_y": 3, "priority": 2, "scroll": (11, 3)},
			{"kind": 1, "colours": 3, "big": 1, "tile_count": 3, "palette_count": 0, "cells_len": 11, "flags": "FLIPS", "map_w": 11, "map_h": 1, "map_step_x": 1, "map_step_y": 4, "priority": 3, "scroll": (-20, 6)},
			{"kind": 0},
			{"kind": 0},
		]
	},
	{
		"covers": "32,768 colours on NBG0, 2048 on NBG1",
		"nbg": [
			{"kind": 1, "colours": 3, "big": 0, "tile_count": 5, "palette_count": 0, "cells_len": 13, "flags": "FLIPS", "map_w": 13, "map_h": 1, "map_step_x": 1, "map_step_y": 5, "priority": 3, "scroll": (2, -5)},
			{"kind": 1, "colours": 2, "big": 1, "tile_count": 3, "palette_count": 1, "cells_len": 7, "flags": "", "map_w": 7, "map_h": 1, "map_step_x": 1, "map_step_y": 2, "priority": 2, "scroll": (9, 1)},
			{"kind": 0},
			{"kind": 0},
		]
	},
	{
		"covers": "16,770,000 colours on NBG0, a bit map: all of VRAM, so no bytes kept for dbgio (NBG1 to NBG3 off, p. 61; as cells its 8 reads a cycle, Table 3.3, fit in no range of Table 3.4)", "reserved_b1": 0,
		"nbg": [
			{"kind": 2, "colours": 4, "pic_w": 64, "pic_h": 48, "palette_count": 0, "priority": 1, "scroll": (-4, 4)},
			{"kind": 0},
			{"kind": 0},
			{"kind": 0},
		]
	},
	{
		"covers": "bit maps on NBG0 (256 colours) and NBG1 (16 colours), scrolled past their edges, over cells on NBG2 and NBG3",
		"nbg": [
			{"kind": 2, "colours": 1, "pic_w": 64, "pic_h": 48, "palette_count": 1, "priority": 5, "scroll": (480, 230)},
			{"kind": 2, "colours": 0, "pic_w": 40, "pic_h": 24, "palette_count": 1, "priority": 4, "scroll": (-100, -60)},
			{"kind": 1, "colours": 0, "big": 0, "tile_count": 3, "palette_count": 2, "cells_len": 9, "flags": "FLIPS", "map_w": 3, "map_h": 3, "map_step_x": 1, "map_step_y": 3, "priority": 3, "scroll": (1, 1)},
			{"kind": 1, "colours": 1, "big": 0, "tile_count": 2, "palette_count": 1, "cells_len": 4, "flags": "", "map_w": 2, "map_h": 2, "map_step_x": 1, "map_step_y": 2, "priority": 2, "opaque": 1, "scroll": (0, 0)},
		]
	},
	{
		"covers": "fractional scroll on NBG0 and NBG1",
		"nbg": [
			{"kind": 1, "colours": 0, "big": 0, "tile_count": 4, "palette_count": 2, "cells_len": 11, "flags": "FLIPS", "map_w": 11, "map_h": 5, "map_step_x": 1, "map_step_y": 11, "priority": 4, "scroll": (10.5, 3.25), "flat": True},
			{"kind": 1, "colours": 1, "big": 1, "tile_count": 3, "palette_count": 1, "cells_len": 9, "flags": "", "map_w": 3, "map_h": 3, "map_step_x": 1, "map_step_y": 3, "priority": 3, "scroll": (-20.75, 7.5), "flat": True},
			{"kind": 0},
			{"kind": 0},
		]
	},
	# #125: the per-line effects. Every map fills its page (64 x 64 8x8 tiles, 32 x 32 16x16 ones), as the layer asks
	# of a plane with a line scroll, a cell scroll or a reduction.
	{
		"covers": "line scroll: NBG0 horizontal every line, NBG1 horizontal and vertical every 2 lines (the vertical increment between, p. 137), whole dots",
		"nbg": [
			{"kind": 1, "colours": 0, "big": 0, "tile_count": 6, "palette_count": 2, "cells_len": 23, "flags": "FLIPS", "map_w": 64, "map_h": 64, "map_step_x": 1, "map_step_y": 5, "priority": 5, "scroll": (40, 16),
				"lines": {"interval": 0, "x": ("wave", 24, 0.11, 0)}},
			{"kind": 1, "colours": 1, "big": 1, "tile_count": 4, "palette_count": 2, "cells_len": 19, "flags": "FLIPS", "map_w": 32, "map_h": 32, "map_step_x": 1, "map_step_y": 3, "priority": 4, "scroll": (-8, 300),
				"lines": {"interval": 1, "x": ("wave", -40, 0.05, 3), "y": ("ramp", 0, 3)}},
			{"kind": 0},
			{"kind": 0},
		]
	},
	{
		"covers": "a horizontal increment a line on NBG0 (reduction up to 1/2, 16 colours, every 4 lines, by regions) with a horizontal line scroll; the vertical cell scroll on NBG1",
		"nbg": [
			{"kind": 1, "colours": 0, "big": 0, "tile_count": 5, "palette_count": 1, "cells_len": 17, "flags": "FLIPS", "map_w": 64, "map_h": 64, "map_step_x": 1, "map_step_y": 7, "priority": 3, "scroll": (12, 5), "reduction": 2,
				"lines": {"interval": 2, "x": ("ramp", 0, -2), "zoom": ("zoom", 0.5, 2.0)}},
			{"kind": 1, "colours": 0, "big": 0, "tile_count": 4, "palette_count": 2, "cells_len": 13, "flags": "FLIPS", "map_w": 32, "map_h": 64, "map_step_x": 1, "map_step_y": 4, "priority": 4, "scroll": (64, 7),
				"columns": ("wave", 30, 0.4, 2)},
			{"kind": 0},
			{"kind": 0},
		]
	},
	{
		"covers": "fixed increments: NBG0 at 1.5 x 0.75 (up to 1/2 at 256 colours, which takes NBG2 off, Table 5.2), NBG1 at 0.5 x 1.75",
		"nbg": [
			{"kind": 1, "colours": 1, "big": 0, "tile_count": 4, "palette_count": 1, "cells_len": 11, "flags": "FLIPS", "map_w": 64, "map_h": 64, "map_step_x": 1, "map_step_y": 3, "priority": 3, "scroll": (3, 9), "reduction": 2,
				"zoom": (1.5, 0.75)},
			{"kind": 1, "colours": 0, "big": 1, "tile_count": 3, "palette_count": 1, "cells_len": 9, "flags": "FLIPS", "map_w": 16, "map_h": 16, "map_step_x": 1, "map_step_y": 5, "priority": 4, "scroll": (-30, 2), "reduction": 1,
				"zoom": (0.5, 1.75)},
			{"kind": 0},
			{"kind": 1, "colours": 0, "big": 0, "tile_count": 3, "palette_count": 1, "cells_len": 7, "flags": "", "map_w": 7, "map_h": 3, "map_step_x": 1, "map_step_y": 2, "priority": 1, "opaque": 1, "scroll": (0, 0)},
		]
	},
	{
		"covers": "the mosaic, 3 x 5, on NBG0 (with a line scroll every 8 lines) and NBG2",
		"mosaic": (0x05, 3, 5),
		"nbg": [
			{"kind": 1, "colours": 0, "big": 0, "tile_count": 5, "palette_count": 2, "cells_len": 17, "flags": "FLIPS", "map_w": 64, "map_h": 64, "map_step_x": 1, "map_step_y": 3, "priority": 4, "scroll": (5, 11),
				"lines": {"interval": 3, "x": ("ramp", 0, 7)}},
			{"kind": 0},
			{"kind": 1, "colours": 1, "big": 0, "tile_count": 3, "palette_count": 1, "cells_len": 9, "flags": "FLIPS", "map_w": 9, "map_h": 4, "map_step_x": 1, "map_step_y": 2, "priority": 2, "opaque": 1, "scroll": (17, -3)},
			{"kind": 0},
		]
	},
	{
		"covers": "the mosaic at its largest, 16 x 16, and 1 x 16 / 16 x 1 by screens: 16 x 16 on NBG1 and NBG3",
		"mosaic": (0x0A, 16, 16),
		"nbg": [
			{"kind": 1, "colours": 0, "big": 0, "tile_count": 4, "palette_count": 1, "cells_len": 13, "flags": "FLIPS", "map_w": 8, "map_h": 6, "map_step_x": 1, "map_step_y": 3, "priority": 5, "scroll": (1, 2)},
			{"kind": 1, "colours": 1, "big": 1, "tile_count": 3, "palette_count": 1, "cells_len": 7, "flags": "FLIPS", "map_w": 7, "map_h": 5, "map_step_x": 1, "map_step_y": 2, "priority": 3, "scroll": (9, -4)},
			{"kind": 0},
			{"kind": 1, "colours": 0, "big": 0, "tile_count": 3, "palette_count": 1, "cells_len": 5, "flags": "", "map_w": 5, "map_h": 4, "map_step_x": 1, "map_step_y": 3, "priority": 1, "opaque": 1, "scroll": (0, 0)},
		]
	},
	{
		"covers": "single-density interlace: a line scroll interval of 1 reads every 4 lines (NxLSS, p. 137)", "interlace": 1,
		"nbg": [
			{"kind": 1, "colours": 0, "big": 0, "tile_count": 5, "palette_count": 2, "cells_len": 17, "flags": "FLIPS", "map_w": 64, "map_h": 64, "map_step_x": 1, "map_step_y": 3, "priority": 4, "scroll": (6, 3),
				"lines": {"interval": 1, "x": ("wave", 30, 0.3, 1), "y": ("ramp", 4, 2)}},
			{"kind": 0},
			{"kind": 0},
			{"kind": 0},
		]
	},
	{
		"covers": "double-density interlace, 448 lines: a line scroll every line on NBG0, the vertical cell scroll on NBG1", "interlace": 2,
		"nbg": [
			{"kind": 1, "colours": 0, "big": 0, "tile_count": 5, "palette_count": 2, "cells_len": 17, "flags": "FLIPS", "map_w": 64, "map_h": 64, "map_step_x": 1, "map_step_y": 3, "priority": 4, "scroll": (2, 1),
				"lines": {"interval": 0, "x": ("wave", 20, 0.05, 0), "y": ("ramp", 0, 1)}},
			{"kind": 1, "colours": 0, "big": 0, "tile_count": 3, "palette_count": 1, "cells_len": 7, "flags": "FLIPS", "map_w": 64, "map_h": 64, "map_step_x": 1, "map_step_y": 2, "priority": 3, "opaque": 1, "scroll": (0, 0),
				"columns": ("wave", 50, 0.3, 0)},
			{"kind": 0},
			{"kind": 0},
		]
	},
	{
		"covers": "reduction up to 1/4 (16 colours) on NBG0 at 3.5, which takes NBG2 off, and a horizontal increment a line up to 4 on NBG1, which takes NBG3 off (Table 5.2)",
		"nbg": [
			{"kind": 1, "colours": 0, "big": 0, "tile_count": 4, "palette_count": 1, "cells_len": 11, "flags": "FLIPS", "map_w": 64, "map_h": 64, "map_step_x": 1, "map_step_y": 5, "priority": 4, "scroll": (0, 0), "reduction": 4,
				"zoom": (3.5, 1.0)},
			{"kind": 1, "colours": 0, "big": 1, "tile_count": 3, "palette_count": 1, "cells_len": 7, "flags": "FLIPS", "map_w": 32, "map_h": 32, "map_step_x": 1, "map_step_y": 3, "priority": 3, "scroll": (0, 0), "reduction": 4,
				"lines": {"interval": 0, "zoom": ("zoom", 1.0, 4.0)}},
			{"kind": 0},
			{"kind": 0},
		]
	},
	{
		"covers": "a bit map in VRAM-B1 beside dbgio's 4000H kept at its end, with NBG1's page and tiles after it in that bank (#214: a bit map of 10000H, counted as its own bytes, not as the whole bank that held no room beside the bytes kept)",
		"nbg": [
			{"kind": 2, "colours": 0, "pic_w": 40, "pic_h": 24, "palette_count": 1, "priority": 4, "scroll": (-100, -60)},
			{"kind": 1, "colours": 0, "big": 0, "tile_count": 3, "palette_count": 2, "cells_len": 9, "flags": "FLIPS", "map_w": 3, "map_h": 3, "map_step_x": 1, "map_step_y": 3, "priority": 3, "scroll": (1, 1)},
			{"kind": 0},
			{"kind": 0},
		]
	},
]

# #309: colour RAM mode 2, 32-bit colours of 8 bits a channel (ST-058-R2 3.4, Figure 3.9), and each scene again in
# mode 0 as its control (RGB555, the same 1024 entries and regions). The cells: 16 colours over 8x8 tiles streamed
# past the page's edge, 256 colours over 16x16 tiles, and 16 colours whose maps use palettes 16 and 17 only, so the
# one-word names' supplement holds palette bits 6-4 = 1 (Figure 4.10), which Janus reads from the palette base in the
# mode's own layout. The bit maps: 256 and 16 colours.
SCENES_CRAM = [
	{
		"covers": "cells in colour RAM mode %d: 16 colours over 8x8 tiles streamed past the page, 256 colours over 16x16 tiles, and 16 colours on palettes 16 and 17 (the supplement's palette bits 6-4)",
		"nbg": [
			{"kind": 1, "colours": 0, "big": 0, "tile_count": 5, "palette_count": 3, "cells_len": 19, "flags": "FLIPS", "map_w": 70, "map_h": 66, "map_step_x": 1, "map_step_y": 7, "priority": 5, "path": (420, -360), "scroll": (37, -11)},
			{"kind": 1, "colours": 1, "big": 1, "tile_count": 4, "palette_count": 1, "cells_len": 13, "flags": "FLIPS", "map_w": 9, "map_h": 7, "map_step_x": 1, "map_step_y": 4, "priority": 4, "scroll": (-5, 20)},
			{"kind": 1, "colours": 0, "big": 1, "tile_count": 3, "palette_count": 18, "palette_first": 16, "cells_len": 11, "flags": "", "map_w": 7, "map_h": 5, "map_step_x": 1, "map_step_y": 3, "priority": 3, "opaque": 1, "scroll": (3, -2)},
			{"kind": 0},
		]
	},
	{
		"covers": "bit maps in colour RAM mode %d: 256 colours on NBG0, 16 colours on NBG1",
		"nbg": [
			{"kind": 2, "colours": 1, "pic_w": 64, "pic_h": 48, "palette_count": 1, "priority": 5, "scroll": (-30, -20)},
			{"kind": 2, "colours": 0, "pic_w": 40, "pic_h": 24, "palette_count": 1, "priority": 4, "opaque": 1, "scroll": (-100, -60)},
			{"kind": 0},
			{"kind": 0},
		]
	},
]
SCENE_CRAM_FIRST = len(SCENES)
for _mode in (2, 0):
	for _scene in SCENES_CRAM:
		SCENES.append(dict(_scene, covers=_scene["covers"] % _mode, cram_mode=_mode))
# The colour RAM mode 2 control: scene SCENE_CRAM_FIRST with NBG0 at 2048 colours, which 3.4 takes off in mode 2.
CONTROL_CRAM2_SCENE = SCENE_CRAM_FIRST
# The banks of the #125 and #309 scenes: all the plan's.
for _n in range(7, len(SCENES)):
	BANKS[_n] = [(255, 255)] * 4
# #214's scene, the last before #309's: NBG0's bit map and NBG1's page and tiles fixed in VRAM-B1, where dbgio keeps
# its last 4000H.
SCENE_BITMAP_KEPT = SCENE_CRAM_FIRST - 1
BANKS[SCENE_BITMAP_KEPT] = [(255, 3), (3, 3), (255, 255), (255, 255)]

# The #125 controls: scene 7's NBG0 line scroll table with line CONTROL_LINE_ROW's entry one dot further; a zoom
# past ZMCTL's designation; NBG0 at 256 colours reduced up to 1/2 beside NBG2 (Table 5.2).
CONTROL_LINE = {"scene": 7, "nbg": 0, "row": 100}

# #1143: planes of two pages across, on screens of 640 and 704 dots (HRESO 010B and 011B, p. 16) in double-density
# interlace. Each map is larger than the screen, scrolled past both pages' edges, and boxes of its entries are changed
# after the path and written with plane_map_update: a new palette and the horizontal flip toggled. The first is a
# port's case: a 88 x 60 map of 256 colours, a tile a place of the map, 337,920 bytes of tiles the program writes
# itself (the table's tiles repeat), two-word names beside the tiles' end in VRAM-B0.
WIDE_FIRST = len(SCENES)
SCENES += [
	{
		"covers": "640 x 448, a plane of two pages across: 256 colours, 88 x 60 cells of two-word names streamed past both pages' edges, a tile set of 337,920 bytes the program writes, boxes of 4 x 2 written with plane_map_update",
		"interlace": 2, "hreso": 2, "tv_width": 640, "cpu_banks": 0x8,
		"nbg": [
			{"kind": 1, "colours": 1, "big": 0, "tile_count": 5280, "tile_repeat": 16, "tile_by_place": 1, "palette_count": 3, "cells_len": 23, "flags": "FLIPS,PR", "map_w": 88, "map_h": 60, "map_step_x": 1, "map_step_y": 5, "priority": 6, "path": (1900, 700), "scroll": (1100, -77),
				"updates": [(28, 48, 4, 2), (0, 0, 4, 2), (84, 58, 4, 2), (10, 30, 4, 2), (64, 10, 4, 2), (2, 40, 4, 2), (0, 20, 88, 1)]},
			{"kind": 0},
			{"kind": 0},
			{"kind": 0},
		]
	},
	{
		"covers": "704 x 448, a plane of two pages across: 16 colours, 50 x 30 tiles of 16x16 dots in one-word names streamed past both pages' edges, boxes written with plane_map_update",
		"interlace": 2, "hreso": 3, "tv_width": 704,
		"nbg": [
			{"kind": 1, "colours": 0, "big": 1, "tile_count": 6, "palette_count": 3, "cells_len": 17, "flags": "FLIPS", "map_w": 50, "map_h": 30, "map_step_x": 1, "map_step_y": 3, "priority": 5, "path": (1500, 500), "scroll": (-301, 77),
				"updates": [(0, 0, 4, 2), (46, 28, 4, 2), (20, 10, 4, 2), (0, 15, 50, 1)]},
			{"kind": 0},
			{"kind": 0},
			{"kind": 0},
		]
	},
]
BANKS[WIDE_FIRST] = [(2, 0), (255, 255), (255, 255), (255, 255)]
BANKS[WIDE_FIRST + 1] = [(255, 255)] * 4
# The #1143 control: the port's scene with the plane_map_update of one box skipped, the map changed all the same.
CONTROL_WIDE = {"scene": WIDE_FIRST, "box": 3}


def effect_values(spec, count):
	"""A table of fix16 values from its spec: ("wave", amplitude, frequency, phase) whole dots, ("ramp", first,
	step) whole dots, ("zoom", low, high) increments in steps of 1/256 across the range."""
	kind = spec[0]
	out = []
	for i in range(count):
		if kind == "wave":
			v = int(round(spec[1] * math.sin(spec[2] * i + spec[3]))) * 65536
		elif kind == "ramp":
			v = (spec[1] + spec[2] * i) * 65536
		else:
			lo, hi = spec[1], spec[2]
			v = int(round((lo + (hi - lo) * ((i * 7) % count) / max(1, count - 1)) * 256)) * 256
		out.append(v)
	return out


def get_colour_code(colours):
	if colours == 0:
		return 16
	elif colours == 1:
		return 256
	elif colours == 2:
		return 2048
	elif colours == 3:
		return 32768
	elif colours == 4:
		return 16770000
	else:
		raise ValueError("Invalid colours code")

def get_bits_per_dot(colours):
	if colours == 0:
		return 4
	elif colours == 1:
		return 8
	elif colours == 2:
		return 16
	elif colours == 3:
		return 16
	elif colours == 4:
		return 32
	else:
		raise ValueError("Invalid colours code")

def get_tile_size(big):
	return 16 if big else 8

def get_tile_bytes(colours, big):
	bits = get_bits_per_dot(colours)
	size = get_tile_size(big)
	return (size * size * bits) // 8

def get_tile_words(colours, big):
	bits = get_bits_per_dot(colours)
	size = get_tile_size(big)
	cells = (size // 8) * (size // 8)
	return (cells * 64 * bits) // 32

def get_cell_flags(flags_str, j):
	flags = 0
	if not flags_str:
		return 0
	parts = [p.strip() for p in flags_str.split(",")]
	if "FLIPS" in parts:
		if j % 3 == 1:
			flags |= 0x01
		if j % 4 == 2:
			flags |= 0x02
	if "PR" in parts:
		if j % 5 == 3:
			flags |= 0x04
	if "CC" in parts:
		if j % 6 == 4:
			flags |= 0x08
	return flags

def make_tile(colours, big, t, flat=False):
	bits = get_bits_per_dot(colours)
	size = get_tile_size(big)
	cells = (size // 8) * (size // 8)
	words = get_tile_words(colours, big)
	
	# Create a grid of dot values
	dots = [[0] * size for _ in range(size)]
	
	for v in range(size):
		for u in range(size):
			q = (u * (t + 1) + v * 3 + t * 5) % 7
			if flat:
				# The fraction scene's tiles: one code a tile and a transparent 4x4 corner, so a dot away from
				# the edges is the same at the scroll's whole dot and the next one, and the frame decides it.
				dot_val = 0 if (u < 4 and v < 4) else 1 + t
			elif q == 0 or u == v:
				dot_val = 0
			else:
				if colours == 0: # 16
					dot_val = 1 + (q + t) % 15
				elif colours == 1: # 256
					dot_val = 1 + (q * 37 + t * 11 + u) % 255
				elif colours == 2: # 2048
					dot_val = 1 + (q * 293 + t * 57 + u * 5) % 2047
				elif colours == 3: # 32768
					r = (q * 9 + t * 4) % 32
					g = (u * 4 + t * 7) % 32
					b = (v * 4 + q) % 32
					dot_val = 0x8000 | (r | g << 5 | b << 10)
				elif colours == 4: # 16770000
					r5 = (q * 9 + t * 4) % 32
					g5 = (u * 4 + t * 7) % 32
					b5 = (v * 4 + q) % 32
					r8 = r5 << 3
					g8 = g5 << 3
					b8 = b5 << 3
					dot_val = 0x80000000 | (r8 | g8 << 8 | b8 << 16)
				else:
					raise ValueError("Invalid colours code")
			dots[v][u] = dot_val
	
	# Pack into words
	# A tile is composed of cells. Each cell is 8x8 dots.
	# Words are big-endian, leftmost dot in most significant bits.
	# For 16x16, cells are TL, TR, BL, BR.
	
	words_out = [0] * words
	
	# We need to pack the dots into the words.
	# Total bits in a tile = size * size * bits
	# We will fill the words from MSB to LSB.
	
	total_bits = size * size * bits
	# We iterate through the bits of the tile, from the first bit (MSB of word 0) to the last.
	# The layout is:
	# For each cell (in order TL, TR, BL, BR for 16x16, or just TL for 8x8):
	#   For each row in the cell (0..7):
	#     For each dot in the row (0..7):
	#       The dot's bits.
	
	cell_order = []
	if size == 8:
		cell_order = [(0, 0)]
	else:
		cell_order = [(0, 0), (0, 1), (1, 0), (1, 1)] # TL, TR, BL, BR
	
	bit_pos = 0
	for cy, cx in cell_order:
		for row in range(8):
			for col in range(8):
				u = cx * 8 + col
				v = cy * 8 + row
				dot_val = dots[v][u]
				# Pack dot_val into bit_pos
				for b in range(bits - 1, -1, -1):
					word_idx = bit_pos // 32
					bit_in_word = 31 - (bit_pos % 32)
					if (dot_val >> b) & 1:
						words_out[word_idx] |= (1 << bit_in_word)
					bit_pos += 1
	
	return words_out

def make_palette(i, palette_size):
	pal = [0] * palette_size
	for e in range(palette_size):
		if e == 0:
			if i == 0:
				pal[e] = 0x0000
			else:
				pal[e] = 0x7C1F
		else:
			r = (e * 7 + i * 13) % 32
			g = (e * 3 + i * 5 + 1) % 32
			b = (e + i * 11 + 2) % 32
			pal[e] = r | g << 5 | b << 10
	return pal

def make_palette32(i, palette_size):
	"""#309: a palette of 32-bit colours for colour RAM mode 2 (Figure 3.9): red bits 7-0, green 15-8, blue 23-16,
	bits 31-24 0; every channel's three low bits vary, which RGB555 can't give."""
	pal = [0] * palette_size
	for e in range(palette_size):
		if e == 0:
			pal[e] = 0x00000000 if i == 0 else 0x00FF07F9
		else:
			r = (e * 37 + i * 53 + 3) & 0xFF
			g = (e * 11 + i * 29 + 6) & 0xFF
			b = (e * 5 + i * 71 + 1) & 0xFF
			pal[e] = r | g << 8 | b << 16
	return pal

def palette_lines(scene_idx, nbg_idx, nbg, cram_mode):
	"""The plane's palettes table: RGB555 words in colour RAM modes 0 and 1, 32-bit colours in mode 2 (#309)."""
	palette_count = nbg.get("palette_count", 0)
	if palette_count == 0:
		return []
	pal_size = get_colour_code(nbg["colours"])
	wide = (cram_mode == 2)
	pal_words = []
	for i in range(palette_count):
		pal_words.extend(make_palette32(i, pal_size) if wide else make_palette(i, pal_size))
	out = [f"static const {'uint32_t' if wide else 'uint16_t'} scene_s{scene_idx}_nbg{nbg_idx}_palettes[] = {{"]
	out.extend(format_words(pal_words, 12, "0x%08X" if wide else "0x%04X"))
	out.append("};")
	out.append("")
	return out

def make_cells_table(nbg, scene_idx, nbg_idx):
	length = nbg["cells_len"]
	tile_count = nbg["tile_count"]
	palette_count = nbg["palette_count"]
	# #309: the cells may use only the palettes from palette_first on.
	palette_first = nbg.get("palette_first", 0)
	flags_str = nbg.get("flags", "")
	
	cells = []
	for j in range(length):
		tile = (j * 5 + 1) % tile_count
		palette = palette_first + j % (palette_count - palette_first) if palette_count > 0 else 0
		flags = get_cell_flags(flags_str, j)
		
		# plane_cell_t: tile bits 15-0, palette bits 23-16, flags bits 31-24
		val = (flags << 24) | (palette << 16) | tile
		cells.append(val)
	return cells

def make_picture(nbg):
	colours = nbg["colours"]
	w = nbg["pic_w"]
	h = nbg["pic_h"]
	bits = get_bits_per_dot(colours)
	
	# Create grid
	dots = [[0] * w for _ in range(h)]
	
	for y in range(h):
		for x in range(w):
			u = x % 16
			v = y % 16
			t = 0
			q = (u * (t + 1) + v * 3 + t * 5) % 7
			
			is_border = (x == 0 or y == 0 or x == w - 1 or y == h - 1)
			
			if is_border and colours in [0, 1]: # 16, 256
				dot_val = 1
			else:
				if q == 0 or u == v:
					dot_val = 0
				else:
					if colours == 0: # 16
						dot_val = 1 + (q + t) % 15
					elif colours == 1: # 256
						dot_val = 1 + (q * 37 + t * 11 + u) % 255
					elif colours == 2: # 2048
						dot_val = 1 + (q * 293 + t * 57 + u * 5) % 2047
					elif colours == 3: # 32768
						r = (q * 9 + t * 4) % 32
						g = (u * 4 + t * 7) % 32
						b = (v * 4 + q) % 32
						dot_val = 0x8000 | (r | g << 5 | b << 10)
					elif colours == 4: # 16770000
						r5 = (q * 9 + t * 4) % 32
						g5 = (u * 4 + t * 7) % 32
						b5 = (v * 4 + q) % 32
						r8 = r5 << 3
						g8 = g5 << 3
						b8 = b5 << 3
						dot_val = 0x80000000 | (r8 | g8 << 8 | b8 << 16)
					else:
						raise ValueError("Invalid colours code")
			dots[y][x] = dot_val
	
	# Pack into words
	# Rows of w dots. w is a multiple of 8.
	# Each row is packed into words.
	words = []
	for y in range(h):
		row_words = []
		for x in range(0, w, 8):
			word = 0
			for i in range(8):
				dot_val = dots[y][x + i]
				# Pack 8 dots into a word. Leftmost dot in MSB.
				# dot_val is bits_per_dot bits wide.
				# We need to pack 8 * bits_per_dot bits.
				# If bits_per_dot is 4, 8 dots = 32 bits = 1 word.
				# If bits_per_dot is 8, 8 dots = 64 bits = 2 words.
				# If bits_per_dot is 16, 8 dots = 128 bits = 4 words.
				# If bits_per_dot is 32, 8 dots = 256 bits = 8 words.
				
				# The spec says: "PICTURE_WIDTH a multiple of 8".
				# "packed as the tiles' rows are (the leftmost dot of each 32-bit word in its top bits)"
				# This implies we just pack the dots sequentially into the stream of bits.
				
				# Let's do it bit by bit for simplicity, or word by word.
				# Since w is multiple of 8, and bits are 4, 8, 16, 32.
				# 8 dots * 4 bits = 32 bits = 1 word.
				# 8 dots * 8 bits = 64 bits = 2 words.
				# 8 dots * 16 bits = 128 bits = 4 words.
				# 8 dots * 32 bits = 256 bits = 8 words.
				
				# So each group of 8 dots fits exactly into (bits_per_dot) words.
				# We can process 8 dots at a time.
				pass
				
			# Let's just append the dots to a list and then pack.
			# Actually, let's just pack the whole row.
			pass
		
		# Simpler: pack the whole picture as a stream of bits.
		# But we need to output uint32_t words.
		# Let's collect all bits for the row.
		row_bits = []
		for x in range(w):
			dot_val = dots[y][x]
			for b in range(bits - 1, -1, -1):
				row_bits.append((dot_val >> b) & 1)
		
		# Pack row_bits into words
		for i in range(0, len(row_bits), 32):
			word = 0
			for j in range(32):
				if i + j < len(row_bits):
					if row_bits[i + j]:
						word |= (1 << (31 - j))
			row_words.append(word)
		
		words.extend(row_words)
		
	return words

def to_fix16(val):
	# val is a number (int or float) of dots.
	# Return integer fix16 (dots * 65536).
	# If val is float, it has a fraction.
	# The spec says: "write them as the integer dots * 65536 (+ the fraction * 65536 where a fraction is given), decimal, signed."
	# So we just compute int(val * 65536).
	# But we must be careful with floats.
	# 10.5 * 65536 = 688128.0
	# 3.25 * 65536 = 213056.0
	# -20.75 * 65536 = -1359872.0
	# 7.5 * 65536 = 491520.0
	# It seems exact.
	return int(round(val * 65536))

def format_words(words, width=12, fmt="0x%08X"):
	lines = []
	for i in range(0, len(words), width):
		chunk = words[i:i+width]
		line = "\t\t" + ", ".join(fmt % w for w in chunk)
		if i + width < len(words):
			line += ","
		lines.append(line)
	return lines

def main():
	parser = argparse.ArgumentParser(description="Writes scenes.h")
	parser.add_argument("--out", default=None, help="Output path (default: scenes.h beside the script)")
	args = parser.parse_args()
	
	if args.out is None:
		script_dir = os.path.dirname(os.path.abspath(__file__))
		out_path = os.path.join(script_dir, "scenes.h")
	else:
		out_path = args.out
	
	# Compute control values for Scene 0 NBG0
	# Scene 0 NBG0:
	# MAP 72 x 68, MAP_STEP_X 1, MAP_STEP_Y 5
	# SCROLL (-301, -77) dots
	# Screen dot (100, 100)
	# Plane dot = screen dot + floor(scroll / 65536)
	# scroll_x = -301, scroll_y = -77
	# floor(-301) = -301, floor(-77) = -77
	# plane_dot_x = 100 + (-301) = -201
	# plane_dot_y = 100 + (-77) = 23
	# map_entry_x = (plane_dot_x // 8) % MAP_WIDTH
	# map_entry_y = (plane_dot_y // 8) % MAP_HEIGHT
	# -201 // 8 = -26 (floor division)
	# 23 // 8 = 2
	# map_entry_x = -26 % 72 = 46
	# map_entry_y = 2 % 68 = 2
	# Map entry (46, 2)
	# Map entry index = (x * MAP_STEP_X + y * MAP_STEP_Y) % len(cells)
	# len(cells) = 37
	# index = (46 * 1 + 2 * 5) % 37 = (46 + 10) % 37 = 56 % 37 = 19
	# Cell entry 19:
	# tile = (19 * 5 + 1) % 6 = 96 % 6 = 0
	# palette = 19 % 2 = 1
	# So the entry has palette 1.
	# The other palette is 0.
	# SCENE_CONTROL_X = 46
	# SCENE_CONTROL_Y = 2
	# SCENE_CONTROL_PALETTE = 0
	
	control_x = 46
	control_y = 2
	control_palette = 0
	
	# Verify:
	# plane_dot_x = 100 + (-301) = -201
	# map_tile_x = -201 // 8 = -26
	# map_entry_x = -26 % 72 = 46
	# plane_dot_y = 100 + (-77) = 23
	# map_tile_y = 23 // 8 = 2
	# map_entry_y = 2 % 68 = 2
	# index = (46 * 1 + 2 * 5) % 37 = 56 % 37 = 19
	# palette = 19 % 2 = 1
	# Other palette = 0.
	
	lines = []
	lines.append("/**")
	lines.append(" *    Name:         scenes.h")
	lines.append(" *    Description:  Scenes for the scroll planes test.")
	lines.append(" *    Version:      0.2.0")
	lines.append(" *    Created:      23-11-2026")
	lines.append(" *    Modified:     28-12-2026")
	lines.append(" *    Author:       Sebastian Toyos")
	lines.append(" *")
	lines.append(" *    Written by make_scenes.py; do not edit by hand.")
	lines.append(" */")
	lines.append("#pragma GCC diagnostic ignored \"-Wunused-const-variable\"")
	lines.append("")
	lines.append("#define SCENE_COUNT %d" % len(SCENES))
	lines.append("#define SCENE_TV_WIDTH 320")
	lines.append("#define SCENE_TV_HEIGHT 224")
	lines.append("#define SCENE_BACK_VRAM 0x7FFFE")
	lines.append("#define SCENE_BACK_R 4")
	lines.append("#define SCENE_BACK_G 6")
	lines.append("#define SCENE_BACK_B 10")
	lines.append("#define SCENE_PATH_STEPS 40")
	lines.append("#define SCENE_CONTROL_SCENE 0")
	lines.append("#define SCENE_CONTROL_NBG 0")
	lines.append(f"#define SCENE_CONTROL_X {control_x}")
	lines.append(f"#define SCENE_CONTROL_Y {control_y}")
	lines.append(f"#define SCENE_CONTROL_PALETTE {control_palette}")
	lines.append("#define SCENE_CONTROL_LINE_SCENE %d" % CONTROL_LINE["scene"])
	lines.append("#define SCENE_CONTROL_LINE_NBG %d" % CONTROL_LINE["nbg"])
	lines.append("#define SCENE_CONTROL_LINE_ROW %d" % CONTROL_LINE["row"])
	lines.append("#define SCENE_CONTROL_CRAM2_SCENE %d" % CONTROL_CRAM2_SCENE)
	lines.append("#define SCENE_CONTROL_WIDE_SCENE %d" % CONTROL_WIDE["scene"])
	lines.append("#define SCENE_CONTROL_WIDE_BOX %d" % CONTROL_WIDE["box"])
	lines.append("")
	
	for scene_idx, scene in enumerate(SCENES):
		lines.append(f"// Scene {scene_idx}: {scene['covers']}")
		lines.append(f"#define SCENE_S{scene_idx}_RESERVED_B1 0x{scene.get('reserved_b1', 0x4000):X}")
		# #309: the colour RAM mode (RAMCTL CRMD, p. 45), 1 unless the scene names one.
		cram_mode = scene.get("cram_mode", 1)
		lines.append(f"#define SCENE_S{scene_idx}_CRAM_MODE {cram_mode}")
		# #125: the interlace (0 none, 1 single-density, 2 double-density: 448 lines) and the mosaic.
		interlace = scene.get("interlace", 0)
		tv_height = 448 if interlace == 2 else 224
		lines.append(f"#define SCENE_S{scene_idx}_INTERLACE {interlace}")
		lines.append(f"#define SCENE_S{scene_idx}_TV_HEIGHT {tv_height}")
		# #1143: the horizontal resolution (TVMD HRESO, p. 16), the dots it shows and the banks the CPU writes in the
		# display (plane_banks_screens_t.cpu_banks).
		lines.append(f"#define SCENE_S{scene_idx}_HRESO {scene.get('hreso', 0)}")
		lines.append(f"#define SCENE_S{scene_idx}_TV_WIDTH {scene.get('tv_width', 320)}")
		lines.append(f"#define SCENE_S{scene_idx}_CPU_BANKS {scene.get('cpu_banks', 0)}")
		mosaic = scene.get("mosaic", (0, 1, 1))
		lines.append(f"#define SCENE_S{scene_idx}_MOSAIC_MASK {mosaic[0]}")
		lines.append(f"#define SCENE_S{scene_idx}_MOSAIC_H {mosaic[1]}")
		lines.append(f"#define SCENE_S{scene_idx}_MOSAIC_V {mosaic[2]}")
		
		for nbg_idx, nbg in enumerate(scene["nbg"]):
			kind = nbg["kind"]
			lines.append(f"#define SCENE_S{scene_idx}_NBG{nbg_idx}_KIND {kind}")
			
			if kind == 0:
				continue
			
			colours = nbg["colours"]
			colours_code = get_colour_code(colours)
			lines.append(f"#define SCENE_S{scene_idx}_NBG{nbg_idx}_COLOURS {colours}")
			lines.append(f"#define SCENE_S{scene_idx}_NBG{nbg_idx}_PRIORITY {nbg['priority']}")
			lines.append(f"#define SCENE_S{scene_idx}_NBG{nbg_idx}_OPAQUE {nbg.get('opaque', 0)}")
			pn_bank, cg_bank = BANKS[scene_idx][nbg_idx]
			lines.append(f"#define SCENE_S{scene_idx}_NBG{nbg_idx}_PN_BANK {pn_bank}")
			lines.append(f"#define SCENE_S{scene_idx}_NBG{nbg_idx}_CG_BANK {cg_bank}")
			
			scroll = nbg["scroll"]
			scroll_x = to_fix16(scroll[0])
			scroll_y = to_fix16(scroll[1])
			lines.append(f"#define SCENE_S{scene_idx}_NBG{nbg_idx}_SCROLL_X {scroll_x}")
			lines.append(f"#define SCENE_S{scene_idx}_NBG{nbg_idx}_SCROLL_Y {scroll_y}")
			
			path = nbg.get("path", scroll)
			path_x = to_fix16(path[0])
			path_y = to_fix16(path[1])
			lines.append(f"#define SCENE_S{scene_idx}_NBG{nbg_idx}_PATH_X {path_x}")
			lines.append(f"#define SCENE_S{scene_idx}_NBG{nbg_idx}_PATH_Y {path_y}")
			
			palette_count = nbg.get("palette_count", 0)
			lines.append(f"#define SCENE_S{scene_idx}_NBG{nbg_idx}_PALETTE_COUNT {palette_count}")

			# #125: the reduction, the fixed increments, the line scroll table and the vertical cell scroll values.
			pre = f"SCENE_S{scene_idx}_NBG{nbg_idx}_"
			tab = f"scene_s{scene_idx}_nbg{nbg_idx}_"
			zoom = nbg.get("zoom", (1.0, 1.0))
			lines.append(f"#define {pre}REDUCTION {nbg.get('reduction', 0)}")
			lines.append(f"#define {pre}ZOOM_X {to_fix16(zoom[0])}")
			lines.append(f"#define {pre}ZOOM_Y {to_fix16(zoom[1])}")
			ls = nbg.get("lines")
			lines.append(f"#define {pre}LINES {1 if ls else 0}")
			if ls:
				per = (2 if interlace == 1 else 1) << ls["interval"]
				count = -(-tv_height // per)
				lines.append(f"#define {pre}LINES_INTERVAL {ls['interval']}")
				lines.append(f"#define {pre}LINES_COUNT {count}")
				for field in ("x", "y", "zoom"):
					on = field in ls
					lines.append(f"#define {pre}LINES_{field.upper()} {1 if on else 0}")
					if on:
						lines.append(f"static const int32_t {tab}lines_{field}[] = {{")
						lines.extend(format_words(effect_values(ls[field], count), 8, "%d"))
						lines.append("};")
			cs = nbg.get("columns")
			lines.append(f"#define {pre}COLUMNS {1 if cs else 0}")
			if cs:
				lines.append(f"static const int32_t {tab}columns[] = {{")
				lines.extend(format_words(effect_values(cs, 320 // 8 + 1), 8, "%d"))
				lines.append("};")
			
			if kind == 1: # cells
				big = nbg["big"]
				lines.append(f"#define SCENE_S{scene_idx}_NBG{nbg_idx}_BIG {big}")
				lines.append(f"#define SCENE_S{scene_idx}_NBG{nbg_idx}_TILE_COUNT {nbg['tile_count']}")
				lines.append(f"#define SCENE_S{scene_idx}_NBG{nbg_idx}_MAP_WIDTH {nbg['map_w']}")
				lines.append(f"#define SCENE_S{scene_idx}_NBG{nbg_idx}_MAP_HEIGHT {nbg['map_h']}")
				lines.append(f"#define SCENE_S{scene_idx}_NBG{nbg_idx}_MAP_STEP_X {nbg['map_step_x']}")
				lines.append(f"#define SCENE_S{scene_idx}_NBG{nbg_idx}_MAP_STEP_Y {nbg['map_step_y']}")
				# #1143: a tile set the program writes, its table's tiles repeated to TILE_COUNT; a tile a place of the
				# map; and the boxes of the map changed after the path.
				lines.append(f"#define SCENE_S{scene_idx}_NBG{nbg_idx}_TILE_REPEAT {nbg.get('tile_repeat', 0)}")
				lines.append(f"#define SCENE_S{scene_idx}_NBG{nbg_idx}_TILE_BY_PLACE {nbg.get('tile_by_place', 0)}")
				updates = nbg.get("updates", [])
				lines.append(f"#define SCENE_S{scene_idx}_NBG{nbg_idx}_UPDATE_COUNT {len(updates)}")
				if updates:
					lines.append(f"static const uint16_t scene_s{scene_idx}_nbg{nbg_idx}_updates[] = {{")
					lines.extend(format_words([v for box in updates for v in box], 4, "%d"))
					lines.append("};")
				
				# Tiles
				tile_words = []
				for t in range(nbg.get("tile_repeat", 0) or nbg["tile_count"]):
					tile_words.extend(make_tile(colours, big, t, nbg.get("flat", False)))
				
				lines.append(f"static const uint32_t scene_s{scene_idx}_nbg{nbg_idx}_tiles[] = {{")
				lines.extend(format_words(tile_words, 12, "0x%08X"))
				lines.append("};")
				lines.append("")
				
				# Cells
				cells = make_cells_table(nbg, scene_idx, nbg_idx)
				lines.append(f"static const uint32_t scene_s{scene_idx}_nbg{nbg_idx}_cells[] = {{")
				lines.extend(format_words(cells, 12, "0x%08X"))
				lines.append("};")
				lines.append("")
				
				# Palettes
				lines.extend(palette_lines(scene_idx, nbg_idx, nbg, cram_mode))
					
			elif kind == 2: # bit map
				lines.append(f"#define SCENE_S{scene_idx}_NBG{nbg_idx}_PICTURE_WIDTH {nbg['pic_w']}")
				lines.append(f"#define SCENE_S{scene_idx}_NBG{nbg_idx}_PICTURE_HEIGHT {nbg['pic_h']}")
				
				# Picture
				pic_words = make_picture(nbg)
				lines.append(f"static const uint32_t scene_s{scene_idx}_nbg{nbg_idx}_picture[] = {{")
				lines.extend(format_words(pic_words, 12, "0x%08X"))
				lines.append("};")
				lines.append("")
				
				# Palettes
				lines.extend(palette_lines(scene_idx, nbg_idx, nbg, cram_mode))
		
		lines.append("")
	
	with open(out_path, "w", newline="\n") as f:
		f.write("\n".join(lines))
		f.write("\n")

if __name__ == "__main__":
	main()
