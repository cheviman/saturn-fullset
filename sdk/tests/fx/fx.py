# Name:         fx.py
# Description:  The fades and windows test (#127): works out each scene of scenes.h's frame by the VDP2 manual's
#               rules (ST-058-R2) and checks the frame each scene's disc leaves on the emulator, dot by dot, 8 bits
#               a channel. The control disc draws scene SCENE_CONTROL_SCENE with W0 one dot wider, and must fail on
#               that column only.
# Version:      0.1.1
# Created:      23-11-2026
# Modified:     16-12-2026 (0.1.1: frames counted from power on with the console drive's boot, #832),
#               23-11-2026
# Author:       Sebastian Toyos

import argparse
import os
import pathlib
import sys

sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
import chipcheck
import framecheck

FRAMES = 1080  # frames run: the BIOS boot and the program's setup are over by then (layer2d.py's)
CHANNEL_MAX = 0xFF  # an 8-bit channel
RGB5_SHIFT = 3  # modes 0 and 1 add three 0 bits below the 5 (p. 43)
TV_W = 320  # the display's dots (scenes.h SCENE_TV_WIDTH)
TV_H = 224  # the display's lines (scenes.h SCENE_TV_HEIGHT)
FADE_TO_BLACK = -255  # fade.h FADE_TO_BLACK
FADE_TO_WHITE = 255  # fade.h FADE_TO_WHITE
SPRITE_PR0_BIT = 0x4000  # bit 14 of the sprite word (PR0)
SPRITE_SD_BIT = 0x8000  # bit 15 of the sprite word (SD)
TRANSPARENT_PRIORITY = 0  # a priority of 0 is transparent (p. 224)
PALETTE_WORDS = 16  # a 16-colour palette is 16 colour RAM words
# An RGB555 word, 0BBBBBGGGGGRRRRR: red in bits 4-0, green 9-5, blue 14-10.
RGB5_MASK = 0x1F
RGB5_G_SHIFT = 5
RGB5_B_SHIFT = 10
NAMES = [
	"plain",
	"fade to black, step 1 of 4",
	"step 2",
	"step 3",
	"step 4, the end",
	"fade to white, step 1 of 4",
	"step 2",
	"step 3",
	"step 4, the end",
	"NBG0 hidden inside W0",
	"NBG0 hidden outside W0",
	"NBG0 hidden inside W1",
	"NBG0 hidden outside W1",
	"NBG0 hidden inside the sprite window",
	"NBG0 hidden outside the sprite window",
	"NBG0 hidden inside W0 OR inside W1",
	"NBG0 hidden inside W0 AND inside W1",
	"NBG0 hidden outside W0 AND inside the sprite window",
	"NBG0 hidden inside W0 OR outside the sprite window",
	"NBG0 hidden inside the line window",
	"NBG0 hidden outside the line window",
	"the sprite hidden inside W0",
	"the sprite hidden outside W1",
	"the sprite hidden inside the sprite window",
	"the sprite hidden outside the sprite window",
	"the sprite hidden inside W0 OR inside W1",
	"the sprite hidden inside W0 AND inside W1",
	"the sprite hidden inside the line window",
	"the back screen a colour a line",
]


def _div_trunc(a, b):
	"""Integer division truncating toward 0, C99's: the rule fade.c and back_lines.c compute with."""
	q = abs(a) // abs(b)
	return q if (a >= 0) == (b >= 0) else -q


def load_scenes(path):
	"""Reads scenes.h and checks its shape. Returns the scene dict."""
	scene = chipcheck.read_scene(path)
	fields = scene["FIELDS"]
	count = scene["COUNT"]
	if len(scene["rows"]) != fields * count:
		raise ValueError("scenes.h: rows has %d values, expected %d (FIELDS %d x COUNT %d)" % (
			len(scene["rows"]), fields * count, fields, count))
	if len(scene["nbg0_palette"]) != PALETTE_WORDS:
		raise ValueError("scenes.h: nbg0_palette has %d entries, expected %d" % (len(scene["nbg0_palette"]),
			PALETTE_WORDS))
	if scene["TV_WIDTH"] != TV_W or scene["TV_HEIGHT"] != TV_H:
		raise ValueError("scenes.h: display is %dx%d, expected %dx%d" % (
			scene["TV_WIDTH"], scene["TV_HEIGHT"], TV_W, TV_H))
	return scene


def scene_row(scene, n):
	"""Row n of scenes.h's scene_rows as a dict."""
	fields = scene["FIELDS"]
	raw = scene["rows"][n * fields : (n + 1) * fields]
	return {
		"kind": raw[0],
		"target": raw[1],
		"w0": raw[2],
		"w0_area": raw[3],
		"w1": raw[4],
		"w1_area": raw[5],
		"sw": raw[6],
		"sw_area": raw[7],
		"logic": raw[8],
		"lines": raw[9],
		"fade_to": raw[10],
		"fade_run": raw[11],
	}


def _rgb5_to_rgb8(word):
	"""A 5-bit RGB555 word to an 8-bit (r, g, b) tuple, three 0 bits below each 5 (p. 43)."""
	r = (word & RGB5_MASK) << RGB5_SHIFT
	g = ((word >> RGB5_G_SHIFT) & RGB5_MASK) << RGB5_SHIFT
	b = ((word >> RGB5_B_SHIFT) & RGB5_MASK) << RGB5_SHIFT
	return r, g, b


def _back_color(scene, y):
	"""The back screen's 8-bit colour at line y: top + trunc((bottom - top) * y / (TV_H - 1)) per channel."""
	span = TV_H - 1
	r = scene["BACK_TOP_R"] + _div_trunc((scene["BACK_BOTTOM_R"] - scene["BACK_TOP_R"]) * y, span)
	g = scene["BACK_TOP_G"] + _div_trunc((scene["BACK_BOTTOM_G"] - scene["BACK_TOP_G"]) * y, span)
	b = scene["BACK_TOP_B"] + _div_trunc((scene["BACK_BOTTOM_B"] - scene["BACK_TOP_B"]) * y, span)
	return r << RGB5_SHIFT, g << RGB5_SHIFT, b << RGB5_SHIFT


def _back_color_single(scene):
	"""The back screen's one 8-bit colour (kinds 0 and 1)."""
	return (scene["BACK_R"] << RGB5_SHIFT, scene["BACK_G"] << RGB5_SHIFT, scene["BACK_B"] << RGB5_SHIFT)


def _nbg0_index(x, scene):
	"""NBG0's colour index at dot x, or 0 for transparent."""
	return (x // scene["NBG0_STRIPE_DOTS"]) % scene["NBG0_STRIPES"]


def _sprite_word(x, y, row, scene):
	"""The sprite frame buffer's word at (x, y), or None."""
	if scene["SPRITE_X0"] <= x <= scene["SPRITE_X1"] and scene["SPRITE_Y0"] <= y <= scene["SPRITE_Y1"]:
		return scene["SPRITE_WORD"]
	if row["sw"] and scene["MASK_X0"] <= x <= scene["MASK_X1"] and scene["MASK_Y0"] <= y <= scene["MASK_Y1"]:
		return scene["MASK_WORD"]
	return None


def _sprite_priority(word, scene):
	"""The sprite word's priority: 0 for transparent, else the register's."""
	if (word & SPRITE_PR0_BIT) == 0:
		return scene["SPRITE_PRIORITY"]
	return scene["MASK_PRIORITY"]


def _sprite_window_inside(word):
	"""Whether the sprite word's SD bit (15) is set (inside the sprite window)."""
	return (word & SPRITE_SD_BIT) != 0


def _in_w0_rect(x, y, scene):
	return scene["W0_X0"] <= x <= scene["W0_X1"] and scene["W0_Y0"] <= y <= scene["W0_Y1"]


def _in_w0_line(x, y, scene):
	lw_y0 = scene["LW_Y0"]
	lw_count = scene["LW_COUNT"]
	lw_x0 = scene["LW_X0"]
	lw_x1 = scene["LW_X1"]
	if not (lw_y0 <= y <= lw_y0 + lw_count - 1):
		return False
	dy = y - lw_y0
	xs = lw_x0 + (dy >> 1)
	xe = lw_x1 - (dy >> 2)
	return xs <= x <= xe


def _in_w1_rect(x, y, scene):
	return scene["W1_X0"] <= x <= scene["W1_X1"] and scene["W1_Y0"] <= y <= scene["W1_Y1"]


def _window_hidden(row, x, y, scene, sprite_word):
	"""Whether the target screen is hidden at (x, y) by the windows."""
	areas = []
	if row["w0"]:
		if row["lines"]:
			inside = _in_w0_line(x, y, scene)
		else:
			inside = _in_w0_rect(x, y, scene)
		areas.append(inside if row["w0_area"] == 0 else not inside)
	if row["w1"]:
		inside = _in_w1_rect(x, y, scene)
		areas.append(inside if row["w1_area"] == 0 else not inside)
	if row["sw"]:
		inside = _sprite_window_inside(sprite_word) if sprite_word is not None else False
		areas.append(inside if row["sw_area"] == 0 else not inside)
	if not areas:
		return False
	if row["logic"] == 0:
		return any(areas)
	return all(areas)


def _format_ranges(values):
	"""Sorted distinct integers as ranges joined by commas: '5,7-9,200'."""
	if not values:
		return ""
	sorted_vals = sorted(set(values))
	parts = []
	start = sorted_vals[0]
	end = sorted_vals[0]
	for v in sorted_vals[1:]:
		if v == end + 1:
			end = v
		else:
			parts.append(str(start) if start == end else "%d-%d" % (start, end))
			start = v
			end = v
	parts.append(str(start) if start == end else "%d-%d" % (start, end))
	return ",".join(parts)


def compare(expected, rgba, w, h):
	"""Compares the expected frame to the emulator's. Returns a list of FAIL texts."""
	if w != TV_W or h != TV_H:
		return ["frame: %dx%d, expected %dx%d" % (w, h, TV_W, TV_H)]
	diffs = []
	for y in range(TV_H):
		for x in range(TV_W):
			i = (y * TV_W + x) * 4
			r, g, b = rgba[i], rgba[i + 1], rgba[i + 2]
			ei = (y * TV_W + x) * 3
			er, eg, eb = expected[ei], expected[ei + 1], expected[ei + 2]
			if r != er or g != eg or b != eb:
				diffs.append((x, y, r, g, b, er, eg, eb))
	if not diffs:
		return []
	xs = sorted(set(d[0] for d in diffs))
	ys = sorted(set(d[1] for d in diffs))
	lines = ["frame: %d dots differ, columns %s, lines %s" % (len(diffs), _format_ranges(xs), _format_ranges(ys))]
	for d in diffs[:5]:
		lines.append("frame: dot (%d, %d) is (%d, %d, %d), expected (%d, %d, %d)" % d)
	return lines


def expected_rgb(scene, n):
	"""The frame of scene n as bytes of TV_W * TV_H * 3, R G B a dot, row after row."""
	row = scene_row(scene, n)
	kind = row["kind"]
	palette = scene["nbg0_palette"]
	sprite_color = _rgb5_to_rgb8(scene["SPRITE_COLOR"])
	mask_color = _rgb5_to_rgb8(scene["MASK_COLOR"])
	back_single = _back_color_single(scene)
	fade_to = row["fade_to"]
	fade_run = row["fade_run"]
	fade_steps = scene["FADE_STEPS"]
	fade_offset = 0
	if kind == 1:
		t = FADE_TO_BLACK if fade_to == 1 else FADE_TO_WHITE
		fade_offset = _div_trunc(t * fade_run, fade_steps)

	buf = bytearray(TV_W * TV_H * 3)
	for y in range(TV_H):
		if kind == 2:
			# Kind 2: no NBG0, no sprite; every dot is the line's back colour.
			back = _back_color(scene, y)
			for x in range(TV_W):
				r, g, b = back
				i = (y * TV_W + x) * 3
				buf[i] = r
				buf[i + 1] = g
				buf[i + 2] = b
			continue
		back = back_single
		for x in range(TV_W):
			# NBG0
			nbg0_idx = _nbg0_index(x, scene)
			nbg0_color = _rgb5_to_rgb8(palette[nbg0_idx]) if nbg0_idx != 0 else None
			# Sprite
			sword = _sprite_word(x, y, row, scene)
			sprite_color_val = None
			sprite_priority = None
			if sword is not None:
				sprite_priority = _sprite_priority(sword, scene)
				if (sword & SPRITE_PR0_BIT) == 0:
					sprite_color_val = sprite_color
				else:
					sprite_color_val = mask_color
			# Windows
			nbg0_hidden = False
			sprite_hidden = False
			if kind == 0:
				if row["target"] == 0:
					nbg0_hidden = _window_hidden(row, x, y, scene, sword)
				else:
					sprite_hidden = _window_hidden(row, x, y, scene, sword)
			# Top image
			top = None
			if sprite_color_val is not None and sprite_priority != TRANSPARENT_PRIORITY and not sprite_hidden:
				top = sprite_color_val
			elif nbg0_color is not None and not nbg0_hidden:
				top = nbg0_color
			else:
				top = back
			# The fade: the offset after the colour calculation, on the top image (CLOFEN's note, p. 251); NBG0, the
			# sprite and the back screen all have offset A on.
			#? Each channel kept in 0..FFH: the manual's p. 250, where the result's range would be, is a figure our copy
			#? lost; 0..FFH is the 8-bit output's range (p. 43), not read from a page.
			if kind == 1:
				r = min(max(top[0] + fade_offset, 0), CHANNEL_MAX)
				g = min(max(top[1] + fade_offset, 0), CHANNEL_MAX)
				b = min(max(top[2] + fade_offset, 0), CHANNEL_MAX)
			else:
				r, g, b = top
			i = (y * TV_W + x) * 3
			buf[i] = r
			buf[i + 1] = g
			buf[i + 2] = b
	return bytes(buf)


def main(argv=None):
	parser = argparse.ArgumentParser(description="The fades and windows test (#127).")
	parser.add_argument("build", help="the folder with the discs")
	parser.add_argument("--scene", type=int, action="append", default=None, metavar="N",
		help="only these scenes (default: all)")
	parser.add_argument("--control", choices=["wider"], default=None,
		help="run only the control disc")
	parser.add_argument("--expect-fail", action="append", default=[], metavar="TEXT",
		help="the run must fail and each TEXT must be in some FAIL line")
	parser.add_argument("--out", default=None, help="output directory (default: <build>/fx_out)")
	parser.add_argument("--scenes-h", default=None, help="scenes.h path (default: beside fx.py)")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args(argv)

	here = pathlib.Path(__file__).resolve().parent
	scenes_path = pathlib.Path(args.scenes_h) if args.scenes_h else here / "scenes.h"
	scene = load_scenes(str(scenes_path))
	count = scene["COUNT"]
	control_scene = scene["CONTROL_SCENE"]

	if args.control == "wider":
		scene_nums = []
		run_control = True
	else:
		scene_nums = args.scene if args.scene is not None else list(range(count))
		run_control = False

	build = pathlib.Path(args.build)
	out_dir = pathlib.Path(args.out) if args.out else build / "fx_out"
	out_dir.mkdir(parents=True, exist_ok=True)

	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(str(e), file=sys.stderr)
		return 2

	failed = 0
	total = 0
	fail_lines = []

	if run_control:
		total += 1
		cue = build / "fx_control_wider.cue"
		png = out_dir / "control_wider.png"
		expected = expected_rgb(scene, control_scene)
		code, stdout_lines, stderr = framecheck.run_emulator(run, str(cue), FRAMES, str(png))
		if code != 0:
			print(stderr, file=sys.stderr)
			return 2
		w, h, rgba = framecheck.read_rgba(str(png))
		fails = compare(expected, rgba, w, h)
		if fails:
			failed += 1
			for text in fails:
				line = "FAIL control wider: %s" % text
				print(line)
				fail_lines.append(line)
		else:
			print("ok   control wider")

	for n in scene_nums:
		total += 1
		cue = build / ("fx_%d.cue" % n)
		png = out_dir / ("scene_%d.png" % n)
		expected = expected_rgb(scene, n)
		code, stdout_lines, stderr = framecheck.run_emulator(run, str(cue), FRAMES, str(png))
		if code != 0:
			print(stderr, file=sys.stderr)
			return 2
		w, h, rgba = framecheck.read_rgba(str(png))
		fails = compare(expected, rgba, w, h)
		if fails:
			failed += 1
			for text in fails:
				line = "FAIL scene %d: %s: %s" % (n, NAMES[n], text)
				print(line)
				fail_lines.append(line)
		else:
			print("ok   scene %d: %s" % (n, NAMES[n]))

	if args.expect_fail:
		if failed == 0:
			print("fx: CONTROL: no failures, expected failures")
			return 1
		missing = [t for t in args.expect_fail if not any(t in line for line in fail_lines)]
		if missing:
			print("fx: CONTROL: no FAIL line names %s" % ", ".join(missing))
			return 1
		print("fx: failed as expected")
		return 0

	if failed:
		print("fx: %d of %d failed" % (failed, total))
		return 1
	print("fx: passed")
	return 0


if __name__ == "__main__":
	sys.exit(main())
