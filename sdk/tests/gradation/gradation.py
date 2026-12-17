# Name:         gradation.py
# Description:  The gradation test (#308): works out each scene of scenes.h's frame by the VDP2 manual's rules
#               (ST-058-R2: priority 11.1, colour calculation 12.1, the gradation calculation 12.2, pp. 238-239) and
#               checks the frame each scene's disc leaves on the emulator, dot by dot, 8 bits a channel. The dots
#               whose result the manual leaves open (the shaded dot where one of its two dots to the left is off the
#               line or transparent, p. 239) are not compared, and are counted in the output.
# Version:      0.1.1
# Created:      29-11-2026
# Modified:     16-12-2026 (0.1.1: frames counted from power on with the console drive's boot, #832),
#               29-11-2026
# Author:       Sebastian Toyos

import argparse
import os
import pathlib
import sys

sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
import chipcheck
import framecheck

FRAMES = 1380  # frames run: an SDK disc leaves the BIOS near frame 855
CHANNEL_MAX = 0xFF  # the add saturates at FFH (p. 235)
RGB5_SHIFT = 3  # mode 0 adds three 0 bits below the 5 (p. 43)
TV_W = 320  # the display's dots (scenes.h SCENE_TV_WIDTH)
TV_H = 224  # the display's lines (scenes.h SCENE_TV_HEIGHT)
PALETTE_WORDS = 16  # a 16-colour palette is 16 colour RAM words
TRANSPARENT_DOT = 0  # dot 0 of a palette screen is transparent (p. 57)
QUARTER_SHIFT = 2  # each dot's RGB data in quarters (p. 238)
# "(2 dots left ...) : (1 dot left ...) : (display coordinates ...) = 1:1:2" (p. 238)
WEIGHT_LEFT2 = 1
WEIGHT_LEFT1 = 1
WEIGHT_SELF = 2
# An RGB555 word, 0BBBBBGGGGGRRRRR: red in bits 4-0, green 9-5, blue 14-10.
RGB5_MASK = 0x1F
RGB5_G_SHIFT = 5
RGB5_B_SHIFT = 10
NAMES = [
	"NBG2 shaded, Figure 12.4",
	"control, gradation off",
	"control, NBG1 shaded instead",
]


def load_scenes(path):
	"""Reads scenes.h and checks its shape. Returns the scene dict."""
	scene = chipcheck.read_scene(path)
	fields = scene["FIELDS"]
	count = scene["COUNT"]
	if len(scene["rows"]) != fields * count:
		raise ValueError("scenes.h: rows has %d values, expected %d (FIELDS %d x COUNT %d)" % (
			len(scene["rows"]), fields * count, fields, count))
	if len(scene["palette"]) != PALETTE_WORDS:
		raise ValueError("scenes.h: palette has %d entries, expected %d" % (len(scene["palette"]), PALETTE_WORDS))
	for table in ("priority", "char_a", "char_b", "right"):
		if len(scene[table]) != scene["SCREENS"]:
			raise ValueError("scenes.h: %s has %d entries, expected %d" % (table, len(scene[table]), scene["SCREENS"]))
	if scene["TV_WIDTH"] != TV_W or scene["TV_HEIGHT"] != TV_H:
		raise ValueError("scenes.h: display is %dx%d, expected %dx%d" % (
			scene["TV_WIDTH"], scene["TV_HEIGHT"], TV_W, TV_H))
	if len(NAMES) != count:
		raise ValueError("gradation.py: %d names for %d scenes" % (len(NAMES), count))
	return scene


def _rgb5_to_rgb8(word):
	"""A 5-bit RGB555 word to an 8-bit (r, g, b) tuple, three 0 bits below each 5 (p. 43)."""
	r = (word & RGB5_MASK) << RGB5_SHIFT
	g = ((word >> RGB5_G_SHIFT) & RGB5_MASK) << RGB5_SHIFT
	b = ((word >> RGB5_B_SHIFT) & RGB5_MASK) << RGB5_SHIFT
	return r, g, b


def _dot(scene, n, x):
	"""Screen n's dot at x: its character's dot value (every dot of character k is k), 0 transparent."""
	if x < 0 or x >= scene["right"][n]:
		return TRANSPARENT_DOT
	return scene["char_a"][n] if (x // scene["STRIPE_DOTS"]) % 2 == 0 else scene["char_b"][n]


def _color(scene, dot):
	return _rgb5_to_rgb8(scene["palette"][dot])


def _shaded(scene, n, x):
	"""Screen n's shaded dot at x (p. 238), or None where one of the two dots to its left is off the line or
	transparent, which the manual leaves open (p. 239)."""
	if x < 2 or _dot(scene, n, x - 1) == TRANSPARENT_DOT or _dot(scene, n, x - 2) == TRANSPARENT_DOT:
		return None
	c2 = _color(scene, _dot(scene, n, x - 2))
	c1 = _color(scene, _dot(scene, n, x - 1))
	c0 = _color(scene, _dot(scene, n, x))
	return tuple((c2[k] >> QUARTER_SHIFT) * WEIGHT_LEFT2 + (c1[k] >> QUARTER_SHIFT) * WEIGHT_LEFT1 +
		(c0[k] >> QUARTER_SHIFT) * WEIGHT_SELF for k in range(3))


def expected_rgb(scene, n):
	"""The frame of scene n as a list of TV_W * TV_H (r, g, b) tuples, or None for a dot not compared. Every line
	is the same: the screens hold one picture on every line."""
	fields = scene["FIELDS"]
	row = scene["rows"][n * fields : (n + 1) * fields]
	shaded_screen = row[1] if row[0] != 0 else None
	back = (scene["BACK_R"] << RGB5_SHIFT, scene["BACK_G"] << RGB5_SHIFT, scene["BACK_B"] << RGB5_SHIFT)

	line = []
	for x in range(TV_W):
		# The images at x from the top down: the screens whose dot is not transparent, by priority (p. 224; the
		# scene's priorities all differ), then the back screen.
		images = [s for s in range(scene["SCREENS"]) if _dot(scene, s, x) != TRANSPARENT_DOT]
		images.sort(key=lambda s: -scene["priority"][s])
		top = _color(scene, _dot(scene, images[0], x))
		second = _color(scene, _dot(scene, images[1], x)) if len(images) > 1 else back
		# The gradation calculation: where the shaded screen is the top or the second image, its shaded dot is the
		# second image (p. 238, Figure 12.4)
		if shaded_screen is not None and shaded_screen in images[:2]:
			second = _shaded(scene, shaded_screen, x)
		if second is None:
			line.append(None)
			continue
		# The top image's colour calculation, every screen's on, in add mode (p. 235)
		line.append(tuple(min(top[k] + second[k], CHANNEL_MAX) for k in range(3)))
	return line * TV_H


def compare(expected, rgba, w, h):
	"""Compares the expected frame to the emulator's. Returns a list of FAIL texts."""
	if w != TV_W or h != TV_H:
		return ["frame: %dx%d, expected %dx%d" % (w, h, TV_W, TV_H)]
	diffs = []
	for y in range(TV_H):
		for x in range(TV_W):
			e = expected[y * TV_W + x]
			if e is None:
				continue
			i = (y * TV_W + x) * 4
			got = (rgba[i], rgba[i + 1], rgba[i + 2])
			if got != e:
				diffs.append((x, y) + got + e)
	if not diffs:
		return []
	xs = sorted(set(d[0] for d in diffs))
	lines = ["frame: %d dots differ, columns %s" % (len(diffs), ",".join(str(x) for x in xs[:20]))]
	for d in diffs[:5]:
		lines.append("frame: dot (%d, %d) is (%d, %d, %d), expected (%d, %d, %d)" % d)
	return lines


def main(argv=None):
	parser = argparse.ArgumentParser(description="The gradation test (#308).")
	parser.add_argument("build", help="the folder with the discs")
	parser.add_argument("--scene", type=int, action="append", default=None, metavar="N",
		help="only these scenes (default: all)")
	parser.add_argument("--out", default=None, help="output directory (default: <build>/gradation_out)")
	parser.add_argument("--scenes-h", default=None, help="scenes.h path (default: beside gradation.py)")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args(argv)

	here = pathlib.Path(__file__).resolve().parent
	scene = load_scenes(str(pathlib.Path(args.scenes_h) if args.scenes_h else here / "scenes.h"))
	scene_nums = args.scene if args.scene is not None else list(range(scene["COUNT"]))

	build = pathlib.Path(args.build)
	out_dir = pathlib.Path(args.out) if args.out else build / "gradation_out"
	out_dir.mkdir(parents=True, exist_ok=True)

	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(str(e), file=sys.stderr)
		return 2

	failed = 0
	frames = {}
	for n in scene_nums:
		cue = build / ("gradation_%d.cue" % n)
		png = out_dir / ("scene_%d.png" % n)
		expected = expected_rgb(scene, n)
		open_dots = sum(1 for e in expected if e is None)
		code, stdout_lines, stderr = framecheck.run_emulator(run, str(cue), FRAMES, str(png))
		if code != 0:
			print(stderr, file=sys.stderr)
			return 2
		w, h, rgba = framecheck.read_rgba(str(png))
		frames[n] = bytes(rgba)
		fails = compare(expected, rgba, w, h)
		if fails:
			failed += 1
			for text in fails:
				print("FAIL scene %d: %s: %s" % (n, NAMES[n], text))
		else:
			print("ok   scene %d: %s (%d dots open, not compared)" % (n, NAMES[n], open_dots))

	# The controls must change the frame: a scene drawn the same as scene 0 would make scene 0's pass say nothing
	for n in scene_nums:
		if n != 0 and 0 in frames and frames[n] == frames[0]:
			failed += 1
			print("FAIL scene %d: %s: the same frame as scene 0" % (n, NAMES[n]))

	if failed:
		print("gradation: %d failed" % failed)
		return 1
	print("gradation: passed")
	return 0


if __name__ == "__main__":
	sys.exit(main())
