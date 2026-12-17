"""
Name:         effects.py
Description:  Checks #718's calls on effects.c's discs. Each dot of the frame is worked out from the calls' rules and
              the maps' colours, not read from a frame of ours: inside the beam's line window the beam's colour,
              inside the panel's rectangle window the panel's, elsewhere the fog blended over the back gradient by
              ST-058-R2's colour calculation (top : second = (31 - n) : (n + 1), pp. 243-244, n = 31 - the fog's
              share), the gradient's line y being top + (bottom - top) * y / 223 a channel, truncated toward 0. The
              blend may be a level off either way (the manual's table doesn't say how it rounds). The controls must
              each fail the part they change.
Version:      0.1.1
Created:      12-12-2026
Modified:     16-12-2026 (0.1.1: frames counted from power on with the console drive's boot, #832),
              12-12-2026
Author:       Sebastian Toyos

    py -3.14t sdk/tests/game2d/effects.py <build of the sdk>/tests/game2d [--out DIR] [the emulator's options]
"""

import argparse
import pathlib
import sys

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[1]))
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
import framecheck
import make_effects_maps

# the disc's frames, enough for the effects to settle
FRAMES = 1580
# 8-bit channels to 5-bit
CHANNEL_SHIFT = 3
# the display's lines; the gradient's count
LINES = 224
# effects.c's sky gradient, red, green, blue
SKY_TOP = (0, 0, 8)
SKY_BOTTOM = (24, 16, 0)
# the fog's share in 32nds
FOG_SHARE = 12
# x, y, width, height of the panel's rectangle window
PANEL_RECT = (200, 20, 80, 80)
# line BEAM_Y + i of the beam spans dots BEAM_X + i // 2 to BEAM_X + i // 2 + i // 2 (its width i // 2 + 1)
BEAM_Y = 120
BEAM_LINES = 80
BEAM_X = 40
# the blend may be this many levels off a channel
BLEND_SLACK = 1
# (name, part): part is None for a disc that must pass, else the part its control breaks
DISCS = [
	("game2d_effects", None),
	("game2d_effects_field", None),
	("game2d_effects_blend", "fog"),
	("game2d_effects_rect", "panel"),
	("game2d_effects_lines", "beam"),
	("game2d_effects_sky", "fog"),
]


def five(rgb8):
	"""the 5-bit tuple of an 8-bit (r, g, b)."""
	return tuple(c >> CHANNEL_SHIFT for c in rgb8)


def sky(y):
	"""the gradient's colour on line y, each channel truncated toward 0."""
	out = []
	for t, b in zip(SKY_TOP, SKY_BOTTOM):
		d = (b - t) * y
		q = abs(d) // (LINES - 1)
		out.append(t + (q if d >= 0 else -q))
	return tuple(out)


def blend(top, second, share):
	"""Each channel of top and second mixed share : 32 - share, the manual's (31 - n) : (n + 1), as floats."""
	return tuple((a * share + b * (32 - share)) / 32 for a, b in zip(top, second))


def in_beam(x, y):
	"""whether dot (x, y) is inside the beam's line window."""
	if not (BEAM_Y <= y < BEAM_Y + BEAM_LINES):
		return False
	i = y - BEAM_Y
	return BEAM_X + i // 2 <= x <= BEAM_X + i // 2 + i // 2


def in_panel(x, y):
	"""whether dot (x, y) is inside the panel's rectangle window."""
	px, py, pw, ph = PANEL_RECT
	return px <= x < px + pw and py <= y < py + ph


def expected(x, y):
	"""(part, value) of dot (x, y) as the calls' rules make it; the fog's value is a float tuple."""
	if in_beam(x, y):
		return "beam", five(make_effects_maps.BEAM)
	if in_panel(x, y):
		return "panel", five(make_effects_maps.PANEL)
	return "fog", blend(five(make_effects_maps.FOG), sky(y), FOG_SHARE)


def check_frame(path):
	"""part -> failure string for each part whose dots differ from the calls' rules."""
	w, h, rgba = framecheck.read_rgba(path)
	counts = {}
	first = {}
	for y in range(h):
		for x in range(w):
			part, value = expected(x, y)
			i = (y * w + x) * 4
			got = tuple(rgba[i + c] >> CHANNEL_SHIFT for c in range(3))
			if part == "fog":
				bad = any(abs(g - v) > BLEND_SLACK for g, v in zip(got, value))
			else:
				bad = got != value
			if not bad:
				continue
			counts[part] = counts.get(part, 0) + 1
			if part not in first:
				first[part] = (x, y, got, value)
	found = {}
	for part in counts:
		x, y, got, value = first[part]
		if part == "fog":
			value = tuple(round(c, 1) for c in value)
		found[part] = (
			"%s: %d dots differ; first at (%d, %d): frame %s, expected %s"
			% (part, counts[part], x, y, got, value)
		)
	return found


def main(argv=None):
	parser = argparse.ArgumentParser(
		description=__doc__,
		formatter_class=argparse.RawDescriptionHelpFormatter,
	)
	parser.add_argument("build", type=pathlib.Path, help="the build of the sdk's tests/game2d")
	parser.add_argument("--out", type=pathlib.Path, default=None, help="where the frames are written")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args(argv)

	build = args.build.resolve()
	out_dir = args.out.resolve() if args.out else build / "effects.check"
	out_dir.mkdir(parents=True, exist_ok=True)
	run = framecheck.resolve_run(args)

	failed = 0
	for name, part in DISCS:
		cue = build / (name + ".cue")
		if not cue.is_file():
			print("FAIL %s: no disc %s" % (name, cue))
			failed += 1
			continue
		png = out_dir / (name + ".png")
		code, lines, stderr = framecheck.run_emulator(run, cue, FRAMES, png)
		if code != 0:
			print("FAIL %s: the emulator ended with %d: %s" % (name, code, stderr[-300:]))
			failed += 1
			continue
		found = check_frame(png)
		if part is None:
			if not found:
				print("ok %s: every dot as the calls' rules make it" % name)
			else:
				for text in found.values():
					print("FAIL %s: %s" % (name, text))
				failed += 1
		else:
			if part in found:
				print("ok %s: caught (%s)" % (name, found[part]))
			else:
				print("FAIL %s: the control passed the %s part" % (name, part))
				failed += 1

	if failed:
		print("FAIL %d of %d" % (failed, len(DISCS)))
		return 1
	print("PASS")
	return 0


if __name__ == "__main__":
	sys.exit(main())