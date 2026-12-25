#!/usr/bin/env python3
"""
Name:         mic3d_model.py
Description:  libmic3d's model_draw (#586), each of its options on the PC: the points turned and moved by the matrix
              and projected by perspective (the distance whole or not) or by a shift, a face's back by its normal's z
              or by its normal times its corner A, its depth the least, the greatest or the mean of its corners or
              the key before it, the near and far limits on its key with the near shifted for a near-clip face, and
              its command's words (the attribute's, the texture's, the light's colour, the depth cue's), read from
              records where their layout says. Each run's output is compared with what this script works out from
              mic3d/model_draw.h's arithmetic, line by line.
Version:      0.7.0
Created:      09-12-2026
Modified:     25-12-2026 (0.7.0: each model drawn again in parts and rows, model_points_place's return, #1044)
              25-12-2026 (0.6.0: a lit face with a texture, runs lit_texture and lit_texture_dark, #508, and a depth
              cue's last key, run last_key, #626, a point's least z, run least_z, #386, and their controls)
              24-12-2026 (0.5.0: the points' levels and the faces' Gouraud tables, runs gouraud and
              gouraud_transposed and their controls, #933; over sdk/host and gamemath's own sources, #960)
              22-12-2026 (0.4.0: the rotation given transposed, runs transposed and transposed_shift and their
              controls, #670)
              21-12-2026 (0.3.1: the controls' texts of the points and of the depths, #928)
              15-12-2026 (0.3.0: a lit face by its normal turned as the front test turns it, negated from the back,
              times the light negated, and its control without the light's sign, #820)
              15-12-2026 (0.2.0: the near limit's whole part, a near-clip face's key with its fraction and its
              corners against a window, run limits_options, #543, #545)
              09-12-2026
Author:       Sebastian Toyos

    py sdk/tests/mic3d_model.py [--cc gcc] [--keep DIR]
    py sdk/tests/mic3d_model.py --controls [--cc gcc]

mic3d_model/host.c is the program: it reads the models below, draws each with model_draw and prints each point
placed and each command written. What this script expects is worked out from what mic3d/model_draw.h says, in Python's
exact integers, not from a run:

- a point after the matrix: each component a row of the rotation dotted with the point, the 64-bit sum rounded
  down by 2^16 and kept to 32 bits, plus the translation's; given transposed (rotation_transposed), the rows are
  the given matrix's columns;
- with least_z, a point's z after the matrix at least that, with perspective;
- with perspective: the scale the distance (its low 16 bits cleared if whole) times 2^16 over z, cut towards zero,
  and x and y times it, rounded down by 2^32, their low 16 bits; with the shift: x and y rounded down by 2^16;
- a face's back: its normal turned as a point is, without the translation, then its z at 0 or more, or its 64-bit
  product with corner A at 0 or more; a one-sided face whose back is seen is left out;
- a face's depth: the least, the greatest, or the four's sum shifted right by 2; its key the depth's whole part,
  rounded down, 16 bits; or the last drawn face's key, and none drawn, the face left out;
- kept when key * 2^16 >= near, or > near >> shift with the near-clip bit, and <= far; with near_whole near's
  whole part, with near_clip_fraction a near-clip face's key with its depth's fraction under it, and with a
  near-clip window a near-clip face with all four corners outside it (edges inside) left out;
- the command: the attribute's CMDCTRL, CMDPMOD, CMDCOLR, CMDGRDA; the texture's CMDSRCA and CMDSIZE; a lit face's
  colour by mic3d/shade_rules.h's light_level_turned_color, the normal turned as the side test turns it, negated if
  its back is seen, times the light negated; a cued face's Gouraud bit and level by the shift; corners A to D; put once after; the other words as
  the list gave them.

- a lit face with a texture keeps its CMDCOLR; with light_tables, in CMDPMOD's colour modes 1 and 5, it gets
  light_tables plus the light's level in CMDGRDA and the Gouraud bit, over the depth cue's;
- a depth cue with last_key_top: with fewer keys than levels, the last level from the range's last key on;
- with a model_gouraud_t, a point's level: the light turned by the rotation's transpose, times the point's normal,
  each floored by 2^16, and (10000H less that) / 1000H, floored, kept from 0 to 31; a drawn face with the bit has its
  corners' colours in the table its CMDGRDA numbers from the first one, and none below it; the count the last one
  written, plus 1.

Each model is drawn twice: with take, and in parts of 5 faces and 7 points with a row of places for each (model_list_t's
next and row), which must give the same words, keys and tables. F is model_points_place's return, whether a point is
MODEL_PLACED_REACH dots out.

The models are random, from a fixed seed, with runs that put keys on the limits. Each run prints how many faces
took each path, so a path no model takes shows.

--controls breaks one rule at a time in a copy of libmic3d's model_draw.c or mic3d/model_draw.h (CONTROLS) and checks that
the run then differs, and that the copy's object isn't the original's (a control that changed nothing proves
nothing).
"""

import argparse
import math
import os
import random
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

import host_gamemath

HERE = Path(__file__).resolve().parent
ROOT = HERE.parent.parent
MIC3D = ROOT / "sdk" / "janus" / "libmic3d"
HOST = HERE / "mic3d_model" / "host.c"

# mic3d/model_draw.h's.
PROJECTION_PERSPECTIVE = 0
PROJECTION_SHIFT = 1
CULL_NORMAL_POINT = 0
CULL_NORMAL_Z = 1
DEPTH_PREVIOUS = 0
DEPTH_LEAST = 1
DEPTH_GREATEST = 2
DEPTH_MEAN = 3
FIX16_SHIFT = 16
FIX16_ONE = 1 << FIX16_SHIFT
FRACTION = 0xFFFF
# mic3d/model_draw.h's MODEL_PLACED_REACH.
PLACED_REACH = 512
WORD_CTRL = 0
WORD_PMOD = 2
WORD_COLR = 3
WORD_SRCA = 4
WORD_SIZE = 5
WORD_XA = 6
WORD_GRDA = 14
PMOD_GOURAUD = 0x0004
PMOD_MODE_SHIFT = 3
PMOD_MODE_MASK = 0x7
# The colour modes whose dots are RGB codes (ST-013-R3, 6.3): a 16-colour lookup table and 32,768 colours.
PMOD_MODES_RGB = (1, 5)
# mic3d/shade_rules.h's.
LEVEL_SHIFT = 12
CHANNEL_BITS = 5
CHANNEL_MAX = 0x1F
ENTRY_NEUTRAL = 0x10
RGB_CODE = 0x8000

# host.c's.
COMMAND_WORDS = 16
COMMAND_BASE = 0xA000
COMMAND_STEP = 0x10
BITS_DEPTH = 0x03
BIT_TEXTURE = 0x10
BIT_LIGHT = 0x20
BIT_CUE = 0x40
BIT_NEAR_CLIP = 0x80
BIT_GOURAUD = 0x08
BIT_DOUBLE = 0x02
GOURAUD_TABLES = 16
GOURAUD_COLOR = 0xC000
GOURAUD_FILL = 0x5A5A
# Bits no mask of host.c's layout holds: set at random, they must change nothing.
NOISE_OPTIONS = 0x04
NOISE_PLANE = 0x81
POINTS_MAX = 64
FACES_MAX = 64

SEED = 586

# A rule broken in a copy: (what it is, the file in libmic3d's folder, the text, what it becomes).
CONTROLS = [
	("the translation", "model_draw.c", "_row_place((const fix16_vec3_t *)(const void *)&rows[4], rows[7], from)",
		"_row_place((const fix16_vec3_t *)(const void *)&rows[4], 0, from)"),
	("the translation with the shift", "model_draw.c", "fix16_mat43_pos3_mul(matrix, from, &point->view);",
		"fix16_mat43_vec3_mul(matrix, from, &point->view);"),
	("the perspective's scale cut to 16.16", "model_draw.c", "point->x = (int16_t)fix16_high_mul(scale, point->view.x);",
		"point->x = (int16_t)((int64_t)point->view.x * distance / z >> MODEL_FIX16_SHIFT);"),
	("the distance's fraction cleared", "model_draw.c", "view->distance_whole ?\n\t\t    (fix16_t)", "false ?\n\t\t    (fix16_t)"),
	("a point's least z", "model_draw.c", "\t\t\tz = least_z;\n", "\t\t\tz = z;\n"),
	("the shift rounded down", "mic3d/model_draw.h", "return (int16_t)(v >> MODEL_FIX16_SHIFT);",
		"return (int16_t)((v + 0x8000) >> MODEL_FIX16_SHIFT);"),
	("the normal against corner A", "mic3d/model_draw.h", "return (dot >= 0);", "(void)dot;\n\treturn (normal->z >= 0);"),
	("the normal's z", "mic3d/model_draw.h", "if (cull == MODEL_CULL_NORMAL_Z) {", "if (false) {"),
	("the normal turned by the rotation", "model_draw.c",
		"fix16_mat33_vec3_mul(rotation, normal, turned);", "(void)rotation;\n\t*turned = *normal;"),
	("the light's normal of a face drawn from both sides", "model_draw.c",
		"fix16_mat33_vec3_mul(rotation, &face->normal, &normal);", "(void)rotation;\n\tnormal = face->normal;"),
	("the rotation given transposed", "model_draw.c", "if (!view->rotation_transposed) {", "if (true) {"),
	("the normal turned by the rotation turned back", "model_draw.c",
		".rotation = &matrix->rotation,\n\t\t.points", ".rotation = &view->matrix->rotation,\n\t\t.points"),
	("corner A", "model_draw.c", "&points[face->corners[0] & corner_mask].view",
		"&points[face->corners[1] & corner_mask].view"),
	("the least", "mic3d/model_draw.h", "\t\treturn least;", "\t\treturn depths[0];"),
	("the greatest", "mic3d/model_draw.h", "\t\treturn greatest;", "\t\treturn depths[0];"),
	("the mean of the four", "model_draw.c", "return (fix16_t)((uint32_t)(a + b + c + d) >> 2);",
		"return (fix16_t)((uint32_t)(a + c) >> 1);"),
	("the mean past 32 bits", "model_draw.c", "return (fix16_t)(((int64_t)a + b + c + d) >> 2);",
		"return (fix16_t)((int32_t)((uint32_t)a + (uint32_t)b + (uint32_t)c + (uint32_t)d) >> 2);"),
	("the key rounded down", "mic3d/model_draw.h", "return (uint16_t)(depth >> MODEL_FIX16_SHIFT);",
		"return (uint16_t)((depth + 0x8000) >> MODEL_FIX16_SHIFT);"),
	("the key before", "model_draw.c", "depth = before[-1].depth;", "depth = (fix16_t)(before[-1].depth + MODEL_FIX16_FRACTION + 1);"),
	("the key before, of a part before", "model_draw.c", "\t\t\t*depth = own;\n", "\t\t\t*depth = own + MODEL_FIX16_FRACTION + 1;\n"),
	("the key before, of a face left out by its limits", "model_draw.c", "(before[-1].attribute == NULL)", "false"),
	("no key before, not drawn", "model_draw.c", "\t}\n\n\treturn false;\n}\n\n// The mean", "\t}\n\t*depth = (fix16_t)(walk->view->near + MODEL_FIX16_FRACTION + 1);\n\n\treturn true;\n}\n\n// The mean"),
	("at least the near limit", "model_draw.c", "(near + MODEL_FIX16_FRACTION)", "(near + MODEL_FIX16_FRACTION + 1)"),
	("the far limit's key kept", "model_draw.c", "((uint32_t)(to - from) + 1)", "((uint32_t)(to - from))"),
	("the near limit shifted for a near-clip face", "mic3d/model_draw.h", "return near_clip ? (near >> view->near_clip_shift) : near;",
		"return near;"),
	("the far limit kept", "mic3d/model_draw.h", "return (at <= view->far);", "return (at < view->far);"),
	("the near limit's whole part", "mic3d/model_draw.h", "view->near_whole ? (int64_t)(view->near",
		"false ? (int64_t)(view->near"),
	("the whole part shifted in 16.16", "mic3d/model_draw.h", "return near_clip ? (near >> view->near_clip_shift) : near;",
		"return near_clip ? (((near >> MODEL_FIX16_SHIFT) >> view->near_clip_shift) << MODEL_FIX16_SHIFT) : near;"),
	("a near-clip face's fraction", "mic3d/model_draw.h",
		"(near_clip && view->near_clip_fraction) ?", "false ?"),
	("a near-clip face's corners", "model_draw.c", "(view->near_clip_window == NULL) ||", "true ||"),
	("the window's edges inside", "mic3d/model_draw.h", "(corners[c]->x <= window->right)", "(corners[c]->x < window->right)"),
	("the near-clip bit", "model_draw.c", "near_clip = layout->near_clip;", "near_clip = 0;"),
	("the face's record size", "model_draw.c", "face_bytes = model->face_bytes;", "face_bytes = sizeof(model_face_t);"),
	("each face's own attribute", "model_draw.c", "attribute_bytes = model->attribute_bytes;", "attribute_bytes = 0;"),
	("the plane's bits", "model_draw.c", "plane_double = model->layout->plane_double;", "plane_double = 1;"),
	("the attribute's CMDCTRL", "model_draw.c", "command[MODEL_WORD_CTRL] = _word(attribute, layout->ctrl_at);",
		"command[MODEL_WORD_CTRL] = _word(attribute, layout->pmod_at);"),
	("the texture's CMDSRCA", "model_draw.c", "command[MODEL_WORD_SRCA] = _word(texture, model->texture_words_at);", ""),
	("the texture's CMDSIZE after CMDSRCA", "model_draw.c", "model->texture_words_at + sizeof(uint16_t));",
		"model->texture_words_at);"),
	("the light from the back", "model_draw.c", "return light_level_turned(&normal, view->light, model_face_back(view->cull, &normal,\n\t    &view->placed[face->corners[0]].view));",
		"return light_level_turned(&normal, view->light, false);"),
	("the light not negated, from the front", "model_draw.c", "fix16_vec3_inline_dot(&next->normal, &toward), true)",
		"fix16_vec3_inline_dot(&next->normal, &toward), false)"),
	# #386's light (the light turned into the model's axes times the normal) parts from this one only where a product
	# has a fraction on the edge of a level, which these random models don't reach: sgl_list.py's control on
	# records/list_light_turned.txt, quads chosen there, is the one that tells them apart (197 of 960, #820).
	("the light not negated", "mic3d/shade_rules.h",
		"\tconst fix16_vec3_t toward = { (fix16_t)((uint32_t)0 - (uint32_t)dir->x),\n"
		"\t\t(fix16_t)((uint32_t)0 - (uint32_t)dir->y), (fix16_t)((uint32_t)0 - (uint32_t)dir->z) };",
		"\tconst fix16_vec3_t toward = *dir;"),
	("the depth cue's Gouraud bit", "model_draw.c", "pmod |= MODEL_PMOD_GOURAUD;\n\t\t\t\t\tgrda = _cue_grda(", "grda = _cue_grda("),
	("the depth cue's level from the key", "model_draw.c", "render_depth_shift_grda(key, cue->near,",
		"render_depth_shift_grda((uint16_t)(key + 1), cue->near,"),
	("the range's last key", "model_draw.c", "((INT64_C(1) << cue->range_log2) - 1)", "(INT64_C(1) << cue->range_log2)"),
	("the last level only with last_key_top", "model_draw.c", "if (cue->last_key_top && ", "if ("),
	("a lit texture's CMDCOLR", "model_draw.c", "if ((options & layout->texture) == 0) {\n\t\t\t\t\t\tcolor =",
		"color = light_level_color((uint16_t)color, level);\n\t\t\t\t\tif ((options & layout->texture) == 0) {\n\t\t\t\t\t\tcolor ="),
	("a lit texture's Gouraud bit", "model_draw.c", "pmod |= MODEL_PMOD_GOURAUD;\n\t\t\t\t\t\tgrda = view", "grda = view"),
	("a lit texture's RGB dots alone", "model_draw.c", "(mode == MODEL_PMOD_MODE_LOOKUP) || (mode == MODEL_PMOD_MODE_RGB)",
		"(mode == MODEL_PMOD_MODE_RGB)"),
	("the points' light not turned back", "model_draw.c",
		"fix16_mat33_vec3_mul(turn, gouraud->light, &light);", "(void)turn;\n\tlight = *gouraud->light;"),
	("the points' light turned as the points", "model_draw.c",
		"fix16_mat33_transpose(&matrix->rotation, &back);", "back = matrix->rotation;"),
	("a transposed view's light", "model_draw.c",
		"const fix16_mat33_t *turn = &view->matrix->rotation;", "const fix16_mat33_t *turn = &matrix->rotation;"),
	("a level's side", "model_draw.c", "normal++), false);", "normal++), true);"),
	("the gouraud bit", "model_draw.c", "if ((options & shaded) != 0) {", "if (shaded != 0) {"),
	("a corner's own colour", "model_draw.c", "colors[levels[face->corners[1]]]", "colors[levels[face->corners[0]]]"),
	("the first table's number", "model_draw.c", "if (table < gouraud->first) {",
		"if (table <= gouraud->first) {"),
	("the tables counted", "model_draw.c", "if (place >= gouraud->count) {", "if (true) {"),
	("put after the words", "model_draw.c", "\t\t\t\tlist->put(list->list, command);\n", ""),
	("put only with corner A outside", "model_draw.c", "(x > window->right)", "false"),
	("the parts' points", "model_draw.c", "_points_light(model, view, matrix, part.points_first, part.points_count);",
		"_points_light(model, view, matrix, 0, part.points_count);"),
	("a row's key", "model_draw.c", "command[row->key_word] = key;", "command[row->key_word] = (uint16_t)(key + 1);"),
	("a row's numbers", "model_draw.c", "(uint16_t)++row->number", "(uint16_t)row->number++"),
	("the commands a row has", "model_draw.c", "\t\tseen->attribute = NULL;\n\t\tkept--;\n\t}", "\t\tseen->attribute = NULL;\n\t}"),
	("the points' reach", "model_draw.c", "return (far & _FAR_MASK) != 0;", "(void)far;\n\treturn false;"),
	("only the words it says", "model_draw.c", "\t\t\tuint32_t color = _word(attribute, layout->colr_at);\n",
		"\t\t\tuint32_t color = _word(attribute, layout->colr_at);\n\n\t\t\tcommand[1] = 0;\n"),
]


def s32(v):
	v &= 0xFFFFFFFF
	return v - (1 << 32) if v & 0x80000000 else v


def s16(v):
	v &= 0xFFFF
	return v - 0x10000 if v & 0x8000 else v


def dot_floor(a, b):
	"""fix16_vec3_dot: the 64-bit sum of the three products, rounded down by 2^16, kept to 32 bits."""
	return s32((a[0] * b[0] + a[1] * b[1] + a[2] * b[2]) >> FIX16_SHIFT)


def toward_zero(a, b):
	q = abs(a) // abs(b)
	return q if (a < 0) == (b < 0) else -q


def light_level(turned, light, back):
	"""mic3d/shade_rules.h's light_level_turned (polygon.md 0.3.5, "The rule", #546): the normal turned as the
	side test turns it, each component negated in 32 bits from the back, times the light negated, floored."""
	normal = [s32(-v) for v in turned] if back else turned
	d = dot_floor(normal, [s32(-v) for v in light])
	level = (FIX16_ONE + d) >> LEVEL_SHIFT
	return min(max(level, 0), CHANNEL_MAX)


def light_color(turned, light, back, color):
	"""light_level_turned_color: the colour moved by light_level_turned's level."""
	level = light_level(turned, light, back)
	out = RGB_CODE
	for c in range(3):
		shift = c * CHANNEL_BITS
		channel = (color >> shift) & CHANNEL_MAX
		out |= min(max(channel + level - ENTRY_NEUTRAL, 0), CHANNEL_MAX) << shift
	return out


def depth_grda(key, near, range_log2, levels_log2, table, last_key_top):
	"""mic3d/shade_rules.h's render_depth_shift_grda, and model_depth_cue_t's last_key_top."""
	top = (1 << levels_log2) - 1 if levels_log2 < 32 else 0xFFFFFFFF
	shift = range_log2 - levels_log2
	over = key - near
	if last_key_top and range_log2 < levels_log2 and over >= (1 << range_log2) - 1:
		level = top
	elif over <= 0:
		level = 0
	elif shift >= 0:
		level = 0 if shift > 63 else over >> shift
	else:
		level = top if -shift > 31 else over << -shift
	return (table + min(level, top)) & 0xFFFF


def expected(model, counts):
	"""What model_draw gives for a model, as mic3d/model_draw.h states it: host.c's lines."""
	rotation, translation = model["rotation"], model["translation"]
	out = []
	placed = []
	for k, p in enumerate(model["points"]):
		view = [s32(dot_floor(rotation[j], p) + translation[j]) for j in range(3)]
		if model["projection"] == PROJECTION_PERSPECTIVE:
			if model["least_z"] and view[2] < model["least_z"]:
				view[2] = model["least_z"]
				counts["points at the least z"] += 1
			d = s32(model["distance"] & ~FRACTION) if model["whole"] else model["distance"]
			scale = toward_zero(d * FIX16_ONE, view[2])
			assert -(1 << 31) <= scale < (1 << 31), "a scale past the divider's 32 bits: no rule (#519)"
			x, y = s16((view[0] * scale) >> 32), s16((view[1] * scale) >> 32)
		else:
			x, y = s16(view[0] >> FIX16_SHIFT), s16(view[1] >> FIX16_SHIFT)
		placed.append((view, x, y))
		out.append(f"P {k} {view[0] & 0xFFFFFFFF:08X} {view[1] & 0xFFFFFFFF:08X} {view[2] & 0xFFFFFFFF:08X} "
			f"{x & 0xFFFF:04X} {y & 0xFFFF:04X}")

	shade = model["gouraud"]
	tables = [GOURAUD_FILL] * (GOURAUD_TABLES * 4)
	tables_count = 0
	levels = []
	if shade is not None:
		light = [dot_floor([rotation[j][i] for j in range(3)], shade["light"]) for i in range(3)]
		levels = [min(max((FIX16_ONE - dot_floor(light, n)) >> LEVEL_SHIFT, 0), CHANNEL_MAX) for n in shade["normals"]]

	drawn = False
	key = 0
	depth_before = 0
	commands = 0
	for k, face in enumerate(model["faces"]):
		attribute = model["attributes"][k if model["own"] else 0]
		options = attribute["options"]
		rule = options & BITS_DEPTH
		if rule == DEPTH_PREVIOUS and not drawn:
			counts["previous, none before"] += 1
			continue
		depths = [placed[c][0][2] for c in face["corners"]]
		if rule == DEPTH_PREVIOUS:
			depth = depth_before
			counts["previous"] += 1
		else:
			depth = {DEPTH_LEAST: min(depths), DEPTH_GREATEST: max(depths)}.get(rule, sum(depths) >> 2)
		face_key = (depth >> FIX16_SHIFT) & 0xFFFF
		near_clip = (options & BIT_NEAR_CLIP) != 0
		at = (face_key << FIX16_SHIFT) | ((depth & FRACTION) if near_clip and model["near_clip_fraction"] else 0)
		near = (model["near"] & ~FRACTION) if model["near_whole"] else model["near"]
		if near_clip:
			near_ok = at > (near >> model["near_clip_shift"])
		else:
			near_ok = at >= near
		if not near_ok:
			counts["near clip, left out" if near_clip else "near, left out"] += 1
			continue
		if at > model["far"]:
			counts["far, left out"] += 1
			continue
		if near_clip and model["window"] is not None:
			left, top, right, bottom = model["window"]
			if not any(left <= placed[c][1] <= right and top <= placed[c][2] <= bottom for c in face["corners"]):
				counts["four corners outside, left out"] += 1
				continue
		if at == model["far"]:
			counts["key at the far limit, kept"] += 1
		if (not near_clip) and at == near:
			counts["key at the near limit, kept"] += 1
		if near_clip and model["near_clip_fraction"] and (depth & FRACTION):
			counts["near clip with a fraction, kept"] += 1
		both = (attribute["plane"] & BIT_DOUBLE) != 0
		lit = (options & BIT_LIGHT) != 0 and model["light"] is not None
		back = False
		if (not both) or lit:
			normal = [dot_floor(rotation[j], face["normal"]) for j in range(3)]
			if model["cull"] == CULL_NORMAL_Z:
				back = normal[2] >= 0
			else:
				a = placed[face["corners"][0]][0]
				back = (normal[0] * a[0] + normal[1] * a[1] + normal[2] * a[2]) >= 0
		if back and not both:
			counts["back, left out"] += 1
			continue
		key = face_key
		depth_before = depth
		drawn = True
		words = [(COMMAND_BASE + COMMAND_STEP * commands + w) & 0xFFFF for w in range(COMMAND_WORDS)]
		words[WORD_CTRL] = attribute["ctrl"]
		words[WORD_PMOD] = attribute["pmod"]
		words[WORD_COLR] = attribute["colr"]
		textured = (options & BIT_TEXTURE) != 0
		if lit and not textured:
			words[WORD_COLR] = light_color(normal, model["light"], back, attribute["colr"])
			counts["lit from the back" if back else "lit from the front"] += 1
		words[WORD_GRDA] = attribute["grda"]
		if textured:
			words[WORD_SRCA], words[WORD_SIZE] = model["textures"][attribute["texture"]]
			counts["textured"] += 1
		if (options & BIT_GOURAUD) and shade is not None:
			place = attribute["grda"] - shade["first"]
			if place >= 0:
				tables[4 * place:4 * place + 4] = [GOURAUD_COLOR + levels[c] for c in face["corners"]]
				tables_count = max(tables_count, place + 1)
				counts["shaded"] += 1
			else:
				counts["shaded below the first table"] += 1
		if (options & BIT_CUE) and model["cue"] is not None:
			cue = model["cue"]
			words[WORD_PMOD] |= PMOD_GOURAUD
			words[WORD_GRDA] = depth_grda(key, cue["near"], cue["range"], cue["levels"], cue["table"],
				cue.get("last", False))
			counts["depth cue"] += 1
			if cue.get("last") and cue["range"] < cue["levels"] and key - cue["near"] == (1 << cue["range"]) - 1:
				counts["the range's last key"] += 1
		if lit and textured and model["light_tables"]:
			if attribute["pmod"] >> PMOD_MODE_SHIFT & PMOD_MODE_MASK in PMOD_MODES_RGB:
				words[WORD_PMOD] |= PMOD_GOURAUD
				words[WORD_GRDA] = (model["light_tables"] + light_level(normal, model["light"], back)) & 0xFFFF
				counts["a lit texture's grey"] += 1
			else:
				counts["a lit texture's palette code"] += 1
		for c, corner in enumerate(face["corners"]):
			words[WORD_XA + 2 * c] = placed[corner][1] & 0xFFFF
			words[WORD_XA + 2 * c + 1] = placed[corner][2] & 0xFFFF
		out.append(f"C {key:04X} " + " ".join(f"{w:04X}" for w in words) + " 1")
		counts["drawn"] += 1
		commands += 1
	if shade is not None:
		out.append(f"G {tables_count} " + " ".join(f"{w:04X}" for w in tables))
	out.append(f"F {int(any(not -PLACED_REACH <= c < PLACED_REACH for p in placed for c in (s16(p[1]), s16(p[2]))))}")
	out.append("S 0")
	out.append("end")
	return out


def fix16(v):
	return int(math.floor(v * FIX16_ONE + 0.5))


def rotation_matrix(rng, scale=1.0):
	a, b, c = (rng.uniform(-math.pi, math.pi) for _ in range(3))
	ca, sa, cb, sb, cc, sc = math.cos(a), math.sin(a), math.cos(b), math.sin(b), math.cos(c), math.sin(c)
	r = [[cb * cc, -cb * sc, sb],
		[sa * sb * cc + ca * sc, -sa * sb * sc + ca * cc, -sa * cb],
		[-ca * sb * cc + sa * sc, ca * sb * sc + sa * cc, ca * cb]]
	return [[fix16(x * scale) for x in row] for row in r]


def unit(rng):
	while True:
		v = [rng.uniform(-1, 1) for _ in range(3)]
		n = math.sqrt(sum(x * x for x in v))
		if 0.2 < n <= 1:
			return [fix16(x / n) for x in v]


def model_random(rng, run):
	"""A model for a run: its kind says which options it takes."""
	kind = run["kind"]
	identity = kind == "limits"
	rotation = [[FIX16_ONE if i == j else 0 for j in range(3)] for i in range(3)] if identity else \
		rotation_matrix(rng, rng.choice((1.0, 1.0, 0.5, 1.75)))
	projection = run.get("projection", PROJECTION_PERSPECTIVE)
	near_units = rng.randint(8, 90)
	near = (near_units << FIX16_SHIFT) + (0 if (identity and rng.random() < 0.6) else rng.randint(0, FRACTION))
	far_units = near_units + rng.randint(40, 260)
	far = (far_units << FIX16_SHIFT) + (0 if (identity and rng.random() < 0.6) else rng.randint(0, FRACTION))
	if identity:
		translation = [rng.randint(-30, 30) << FIX16_SHIFT, rng.randint(-30, 30) << FIX16_SHIFT, 0]
	else:
		translation = [rng.randint(-40 * FIX16_ONE, 40 * FIX16_ONE), rng.randint(-40 * FIX16_ONE, 40 * FIX16_ONE),
			rng.randint(40 * FIX16_ONE, 320 * FIX16_ONE)]
	points = []
	count = rng.randint(4, 10)
	while len(points) < count:
		if identity:
			# whole units around the limits, so keys fall on them
			z = rng.choice((near_units - 1, near_units, near_units + 1, (near_units >> 1), (near_units >> 1) + 1,
				(near_units >> 2), (near_units >> 2) + 1, far_units - 1, far_units, far_units + 1,
				rng.randint(near_units, far_units)))
			p = [rng.randint(-40, 40) << FIX16_SHIFT, rng.randint(-40, 40) << FIX16_SHIFT, max(z, 1) << FIX16_SHIFT]
			if run.get("fractions") and rng.random() < 0.6:
				# a fraction on either side of the whole unit, so a key with its fraction falls by the limits
				p[2] = max(p[2] + rng.choice((-1, 1, rng.randint(-FRACTION, FRACTION))), 1)
			elif run.get("fractions") and rng.random() < 0.3:
				# about the near limit's whole part halved in 16.16, which an odd one puts at a half
				p[2] = max((((near_units << FIX16_SHIFT) >> 1) + rng.choice((-1, 0, 1, 0x2000))), 1)
		else:
			p = [rng.randint(-40 * FIX16_ONE, 40 * FIX16_ONE) for _ in range(3)]
		view_z = dot_floor(rotation[2], p) + translation[2]
		if projection == PROJECTION_PERSPECTIVE and abs(view_z) < FIX16_ONE and not run.get("least_z"):
			continue
		points.append(p)
	faces = []
	for _ in range(rng.randint(3, 8)):
		corners = rng.sample(range(count), 4) if identity is False or rng.random() < 0.5 else [rng.randrange(count)] * 4
		faces.append({"normal": unit(rng), "corners": corners})
	textures = [(rng.randrange(0x10000), rng.randrange(0x10000)) for _ in range(rng.randint(2, 6))]
	attributes = []
	for _ in faces:
		options = rng.randrange(4)
		for bit, share in ((BIT_TEXTURE, 0.4), (BIT_LIGHT, 0.5), (BIT_CUE, 0.4), (BIT_NEAR_CLIP, 0.35)):
			if rng.random() < share:
				options |= bit
		options |= rng.randrange(0x100) & NOISE_OPTIONS
		attributes.append({
			"plane": (BIT_DOUBLE if rng.random() < 0.4 else 0) | (rng.randrange(0x100) & NOISE_PLANE),
			"options": options,
			"texture": rng.randrange(len(textures)),
			"pmod": rng.randrange(0x10000), "colr": rng.randrange(0x10000), "grda": rng.randrange(0x10000),
			"ctrl": rng.randrange(0x10000)})
	levels = rng.randint(2, 6)
	model = {
		"rotation": rotation, "translation": translation, "transposed": run.get("transposed", False),
		"projection": projection,
		"distance": rng.randint(100 * FIX16_ONE, 300 * FIX16_ONE),
		"whole": run.get("whole", True), "least_z": 0,
		"cull": run.get("cull", CULL_NORMAL_POINT),
		"near": near, "near_clip_shift": run.get("near_clip_shift", 1), "far": far,
		"near_whole": run.get("near_whole", False), "near_clip_fraction": run.get("near_clip_fraction", False),
		"window": None,
		"light": None if run.get("dark") else unit(rng), "light_tables": 0,
		"cue": None if run.get("dark") else {"near": rng.randint(0, 120), "range": rng.randint(levels - 2, levels + 6),
			"levels": levels, "table": rng.randrange(0x2000)},
		"gouraud": None,
		"own": run.get("own", True),
		"points": points, "faces": faces, "attributes": attributes, "textures": textures}
	if run.get("window"):
		model["window"] = window_random(rng, model)
	return model


def window_random(rng, model):
	"""A near-clip window for a model: a small one, one every corner is inside (the limits alone decide), or one
	whose right and bottom edges go through a corner of the model, which is inside."""
	choice = rng.random()
	if choice < 0.35:
		w = rng.randint(20, 160)
		return (-w, -w * 3 // 4, w - 1, w * 3 // 4 - 1)
	if choice < 0.65:
		return (-0x7FFF, -0x7FFF, 0x7FFF, 0x7FFF)
	p = rng.choice(model["points"])
	view = [s32(dot_floor(model["rotation"][j], p) + model["translation"][j]) for j in range(3)]
	d = s32(model["distance"] & ~FRACTION) if model["whole"] else model["distance"]
	scale = toward_zero(d * FIX16_ONE, view[2])
	x, y = s16((view[0] * scale) >> 32), s16((view[1] * scale) >> 32)
	return (max(x - 200, -0x8000), max(y - 200, -0x8000), x, y)


def gouraud_random(rng, model):
	"""The points' normals, a light and the faces' tables, from a generator of their own: the model stays as it was."""
	first = rng.randrange(1, 0x1000)
	for attribute in model["attributes"]:
		if rng.random() < 0.6:
			attribute["options"] |= BIT_GOURAUD
			attribute["grda"] = first + rng.randrange(-1, GOURAUD_TABLES)
	return {"light": unit(rng), "first": first, "normals": [unit(rng) for _ in model["points"]]}


def lit_texture_random(rng, model):
	"""Most faces with a texture and light, in every colour mode, and the greys' first table."""
	model["light_tables"] = rng.choice((0xFFE0, rng.randrange(1, 0x10000)))
	for attribute in model["attributes"]:
		if rng.random() < 0.8:
			attribute["options"] |= BIT_TEXTURE | BIT_LIGHT


def last_key_random(rng, model):
	"""A cue with fewer keys than levels, its range ending about the key of one of the model's points."""
	bits = rng.randint(0, 4)
	view_z = [s32(dot_floor(model["rotation"][2], p) + model["translation"][2]) for p in model["points"]]
	model["cue"] = {"near": max((rng.choice(view_z) >> FIX16_SHIFT) - (1 << bits) + 1 + rng.randint(-1, 1), 0), "range": bits,
		"levels": bits + rng.randint(0, 5), "table": rng.randrange(0x2000), "last": rng.random() < 0.8}
	for attribute in model["attributes"]:
		attribute["options"] |= BIT_CUE


def least_z_random(rng, model):
	"""A least z past some of the model's points, one of them exactly at it."""
	view_z = sorted(s32(dot_floor(model["rotation"][2], p) + model["translation"][2]) for p in model["points"])
	model["least_z"] = max(view_z[rng.randrange(len(view_z))] + rng.choice((-1, 0, 1)), 0x4000)
	model["near"] = min(model["near"], model["least_z"])


def model_lines(m):
	# The rotation as the view is given it: with rotation_transposed, its columns as the matrix's rows.
	r = [list(c) for c in zip(*m["rotation"])] if m["transposed"] else m["rotation"]
	lines = ["matrix " + " ".join(str(v) for v in (*r[0], *r[1], *r[2], *m["translation"])),
		f"transposed {int(m['transposed'])}",
		f"view {m['projection']} {m['distance']} {int(m['whole'])} {m['cull']} {m['near']} {m['near_clip_shift']} {m['far']}"
		f" {m['least_z']}",
		f"limits {int(m['near_whole'])} {int(m['near_clip_fraction'])} "
		+ ("0 0 0 0 0" if m["window"] is None else "1 " + " ".join(str(v) for v in m["window"])),
		"light " + ("0 0 0 0" if m["light"] is None else "1 " + " ".join(str(v) for v in m["light"])) + f" {m['light_tables']}",
		"cue " + ("0 0 0 0 0 0" if m["cue"] is None else
			f"1 {m['cue']['near']} {m['cue']['range']} {m['cue']['levels']} {m['cue']['table']} {int(m['cue'].get('last', False))}"),
		"gouraud " + ("0 0 0 0 0" if m["gouraud"] is None else
			"1 " + " ".join(str(v) for v in (*m["gouraud"]["light"], m["gouraud"]["first"]))),
		f"stride {int(m['own'])}",
		f"points {len(m['points'])}",
		*(" ".join(str(v) for v in (*p, *(m["gouraud"]["normals"][k] if m["gouraud"] is not None else ())))
			for k, p in enumerate(m["points"])),
		f"faces {len(m['faces'])}", *(" ".join(str(v) for v in (*f["normal"], *f["corners"])) for f in m["faces"]),
		f"attributes {len(m['attributes'])}",
		*(" ".join(str(a[k]) for k in ("plane", "options", "texture", "pmod", "colr", "grda", "ctrl")) for a in m["attributes"]),
		f"textures {len(m['textures'])}", *(f"{s} {z}" for s, z in m["textures"]),
		"draw"]
	return lines


# Each run: its models' options, and how many models.
RUNS = {
	"perspective": ({"kind": "random"}, 60),
	"fraction": ({"kind": "random", "whole": False}, 30),
	"shift": ({"kind": "random", "projection": PROJECTION_SHIFT, "cull": CULL_NORMAL_Z}, 40),
	"crossed": ({"kind": "random", "cull": CULL_NORMAL_Z}, 20),
	"shift_point": ({"kind": "random", "projection": PROJECTION_SHIFT, "cull": CULL_NORMAL_POINT}, 20),
	"first": ({"kind": "random", "own": False}, 20),
	"limits": ({"kind": "limits"}, 80),
	"limits_quarter": ({"kind": "limits", "near_clip_shift": 2}, 40),
	"limits_options": ({"kind": "limits", "fractions": True, "near_whole": True, "near_clip_fraction": True,
		"window": True}, 120),
	"dark": ({"kind": "random", "dark": True}, 15),
	"transposed": ({"kind": "random", "transposed": True}, 30),
	"transposed_shift": ({"kind": "random", "transposed": True, "projection": PROJECTION_SHIFT,
		"cull": CULL_NORMAL_Z}, 20),
	"gouraud": ({"kind": "random", "gouraud": True}, 60),
	"gouraud_transposed": ({"kind": "random", "gouraud": True, "transposed": True}, 30),
	"lit_texture": ({"kind": "random", "lit_texture": True}, 60),
	"lit_texture_dark": ({"kind": "random", "lit_texture": True, "dark": True}, 10),
	"last_key": ({"kind": "limits", "last_key": True}, 120),
	"least_z": ({"kind": "random", "least_z": True}, 80),
	"deep": ({"kind": "random", "deep": True}, 40),
	"both_sides": ({"kind": "random", "cull": CULL_NORMAL_Z, "both_sides": True}, 20),
}


def runs():
	rng = random.Random(SEED)
	out = {}
	for name, (run, count) in RUNS.items():
		models = [model_random(rng, run) for _ in range(count)]
		if run.get("gouraud"):
			shades = random.Random(SEED + 1)
			for model in models:
				model["gouraud"] = gouraud_random(shades, model)
		if run.get("lit_texture"):
			lit = random.Random(SEED + 2)
			for model in models:
				lit_texture_random(lit, model)
		if run.get("last_key"):
			cues = random.Random(SEED + 3)
			for model in models:
				last_key_random(cues, model)
		if run.get("least_z"):
			least = random.Random(SEED + 4)
			for model in models:
				least_z_random(least, model)
		if run.get("deep"):
			# so far that a face's four depths don't add up in 32 bits
			for model in models:
				model["translation"][2] += rng.randint(8000, 31000) << FIX16_SHIFT
				model["far"] = 0x7FFF << FIX16_SHIFT
		if run.get("both_sides"):
			for model in models:
				for attribute in model["attributes"]:
					attribute["options"] = (attribute["options"] | BIT_LIGHT) & ~BIT_TEXTURE
					attribute["plane"] |= BIT_DOUBLE
		out[name] = models
	return out


def build(cc, folder, mic3d, name, objects):
	exe = os.path.join(folder, name + (".exe" if os.name == "nt" else ""))
	obj = os.path.join(folder, name + ".o")
	flags = ["-std=c11", "-Wall", "-Werror", "-O1", *host_gamemath.flags(), "-I", str(mic3d)]
	r = subprocess.run([cc] + flags + ["-c", "-o", obj, str(Path(mic3d) / "model_draw.c")], capture_output=True, text=True)
	if r.returncode:
		return None, None, (r.stdout + r.stderr)[-3000:]
	r = subprocess.run([cc] + flags + ["-o", exe, str(HOST), obj, *objects, *host_gamemath.libraries()],
		capture_output=True, text=True)
	if r.returncode:
		return None, None, (r.stdout + r.stderr)[-3000:]
	return exe, obj, ""


def check(exe, models_by_run, errors=20, quiet=False):
	"""The runs' differences: [(run, line, got, expected)]."""
	found = []
	for name, models in models_by_run.items():
		counts = {k: 0 for k in ("drawn", "back, left out", "near, left out", "near clip, left out", "far, left out",
			"key at the near limit, kept", "key at the far limit, kept", "previous", "previous, none before",
			"lit from the front", "lit from the back", "textured", "depth cue", "four corners outside, left out",
			"near clip with a fraction, kept", "shaded", "shaded below the first table", "a lit texture's grey",
			"a lit texture's palette code", "the range's last key",
			"points at the least z")}
		lines = [line for m in models for line in model_lines(m)]
		want = [line for m in models for line in expected(m, counts)]
		r = subprocess.run([exe], input="\n".join(lines) + "\n", capture_output=True, text=True)
		got = r.stdout.splitlines()
		if r.returncode:
			found.append((name, 0, f"exit {r.returncode}", "exit 0"))
		before = len(found)
		for i in range(max(len(got), len(want))):
			g = got[i] if i < len(got) else "(nothing)"
			w = want[i] if i < len(want) else "(nothing)"
			if g != w:
				found.append((name, i + 1, g, w))
		if not quiet:
			print(f"{name}: {len(models)} models, {len(want)} lines, {len(found) - before} differences; "
				+ ", ".join(f"{k} {v}" for k, v in counts.items()))
	if not quiet:
		for name, i, g, w in found[:errors]:
			print(f"  {name} line {i}: got '{g}', expected '{w}'")
	return found


def main():
	parser = argparse.ArgumentParser(description=__doc__.split("\n")[3].strip(), formatter_class=argparse.RawDescriptionHelpFormatter)
	parser.add_argument("--cc", default=os.environ.get("CC", "cc"))
	parser.add_argument("--mic3d", default=str(MIC3D), help="this copy of libmic3d's folder (a control's)")
	parser.add_argument("--keep", help="work in this folder and keep it")
	parser.add_argument("--controls", action="store_true", help="break each rule in a copy: each must differ")
	args = parser.parse_args()

	models = runs()
	folder = os.path.abspath(args.keep or tempfile.mkdtemp(prefix="mic3d_model_"))
	os.makedirs(folder, exist_ok=True)
	try:
		objects, log = host_gamemath.objects(args.cc, folder)
		if objects is None:
			print(log)
			print("FAIL mic3d_model: gamemath doesn't build")
			return 2
		exe, obj, log = build(args.cc, folder, args.mic3d, "t", objects)
		if exe is None:
			print(log)
			print("FAIL mic3d_model: doesn't build")
			return 2
		if not args.controls:
			found = check(exe, models)
			print("FAIL mic3d_model" if found else "ok mic3d_model")
			return 1 if found else 0

		failed = 0
		original = open(obj, "rb").read()
		for i, (name, file, old, new) in enumerate(CONTROLS):
			source = (Path(args.mic3d) / file).read_text(encoding="utf-8")
			if source.count(old) != 1:
				print(f"FAIL control {name}: its text is in {file} {source.count(old)} times")
				failed += 1
				continue
			copy = Path(folder) / f"control{i}"
			(copy / "mic3d").mkdir(parents=True, exist_ok=True)
			shutil.copy2(Path(args.mic3d) / "model_draw.c", copy / "model_draw.c")
			for header in ("model_draw.h", "shade_rules.h"):
				shutil.copy2(Path(args.mic3d) / "mic3d" / header, copy / "mic3d" / header)
			(copy / file).write_text(source.replace(old, new), encoding="utf-8", newline="\n")
			exe_c, obj_c, log = build(args.cc, str(copy), copy, "c", objects)
			if exe_c is None:
				print(log)
				print(f"FAIL control {name}: doesn't build")
				failed += 1
				continue
			if open(obj_c, "rb").read() == original:
				print(f"FAIL control {name}: its object is the original's, it changed nothing")
				failed += 1
				continue
			found = check(exe_c, models, quiet=True)
			runs_hit = sorted({f[0] for f in found})
			if found:
				print(f"ok control {name}: {len(found)} differences, in {', '.join(runs_hit)}")
			else:
				print(f"FAIL control {name}: no difference")
				failed += 1
		print("FAIL mic3d_model controls" if failed else f"ok mic3d_model controls: {len(CONTROLS)}")
		return 1 if failed else 0
	finally:
		if not args.keep:
			shutil.rmtree(folder, ignore_errors=True)


if __name__ == "__main__":
	sys.exit(main())
