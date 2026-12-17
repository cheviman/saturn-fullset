"""
Name:         blend.py
Description:  Checks drawSpriteBlend (#721) on blend.c's discs: each dot of the four sprites' boxes and of the screen
              around them worked out from the calls and the colours, not read from a frame of ours: a blended
              sprite's dot is ST-058-R2's colour calculation of the sprite and what is under it (top : second =
              (31 - n) : (n + 1), pp. 243-244, n = 31 - share), a level either way; a sprite drawn whole is its own
              colour; elsewhere the map on the left half and the back colour on the right. The control,
              game2d_blend_control, blends the first sprite 8 32nds more and must fail it.
Version:      0.1.1
Created:      12-12-2026
Modified:     16-12-2026 (0.1.1: frames counted from power on with the console drive's boot, #832),
              12-12-2026
Author:       Sebastian Toyos

	py -3.14t sdk/tests/game2d/blend.py <build of the sdk>/tests/game2d [--out DIR] [the emulator's options]
"""

import argparse
import pathlib
import sys

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[1]))
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))

import framecheck
import make_blend_assets

FRAMES = 1580  # frames to run before the frame is written
CHANNEL_SHIFT = 3  # 8-bit channel to the Saturn's 5-bit 0..31

BACK = (4, 24, 8)  # blend.c's back colour, red, green, blue

SHARE_MAP = 12  # 32nds of the map under the first blended sprite
SHARE_BACK = 20  # 32nds of the back colour under the second blended sprite
LEFT_X = 40  # blend.c's left sprite column
RIGHT_X = 240  # blend.c's right sprite column
BLEND_Y = 40  # blend.c's blended row
WHOLE_Y = 140  # blend.c's whole row

BLEND_SLACK = 1.  # a level either way: the manual's table doesn't say how the VDP2 rounds the blend

DISCS = (  # (disc name, control: the control's first sprite blends 8 32nds more)
	("game2d_blend", False),
	("game2d_blend_field", False),
	("game2d_blend_four", False),
	("game2d_blend_control", True),
)


def five(rgb8):
	# 8-bit (r, g, b) to the 5-bit channels the hardware works in
	return tuple(c >> CHANNEL_SHIFT for c in rgb8)


def under(x):
	# what is under the sprite at x: the map's colour left, the back colour right
	return five(make_blend_assets.GROUND) if x < make_blend_assets.GROUND_WIDTH else BACK


def blend(top, second, share):
	# ST-058-R2 pp. 243-244: top : second = (31 - n) : (n + 1), n = 31 - share
	return tuple((top[c] * share + second[c] * (32 - share)) / 32.0 for c in range(3))


def boxes():
	# the four sprites' boxes: (name, x0, y0, share or None), each GLOW_SIZE x GLOW_SIZE dots
	return [
		("blend_map", LEFT_X, BLEND_Y, SHARE_MAP),
		("blend_back", RIGHT_X, BLEND_Y, SHARE_BACK),
		("whole_map", LEFT_X, WHOLE_Y, None),
		("whole_back", RIGHT_X, WHOLE_Y, None),
	]


def expected(x, y):
	# (part, value, slack) for the dot (x, y)
	for name, x0, y0, share in boxes():
		if x0 <= x < x0 + make_blend_assets.GLOW_SIZE and y0 <= y < y0 + make_blend_assets.GLOW_SIZE:
			if share is not None:
				return name, blend(five(make_blend_assets.GLOW), under(x), share), BLEND_SLACK
			return name, five(make_blend_assets.GLOW), 0.0
	return "screen", under(x), 0.0


def check_frame(path):
	# every dot of the frame against expected(); part -> the first dot that differs and how many
	w, h, rgba = framecheck.read_rgba(path)
	found = {}
	for y in range(h):
		for x in range(w):
			i = (y * w + x) * 4
			got = tuple(rgba[i + c] >> CHANNEL_SHIFT for c in range(3))
			part, value, slack = expected(x, y)
			if any(abs(got[c] - value[c]) > slack for c in range(3)):
				if part not in found:
					found[part] = (1, x, y, got, value)
				else:
					n, fx, fy, fg, fv = found[part]
					found[part] = (n + 1, fx, fy, fg, fv)
	return {
		part: f"{part}: {n} dots differ; first at ({x}, {y}): frame "
			f"({fg[0]}, {fg[1]}, {fg[2]}), expected ({fv[0]:.1f}, {fv[1]:.1f}, {fv[2]:.1f})"
		for part, (n, x, y, fg, fv) in found.items()
	}


def main(argv=None):
	parser = argparse.ArgumentParser(description=__doc__)
	parser.add_argument("build", type=pathlib.Path, help="build of the sdk")
	parser.add_argument("--out", type=pathlib.Path, default=None, help="where the frames go")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args(argv)
	run = framecheck.resolve_run(args)

	build = args.build
	out_dir = args.out if args.out is not None else build / "blend.check"
	out_dir.mkdir(parents=True, exist_ok=True)

	failed = 0
	for name, control in DISCS:
		cue = build / (name + ".cue")
		if not cue.exists():
			print(f"FAIL {name}: no disc {cue}")
			failed += 1
			continue
		png = out_dir / (name + ".png")
		code, lines, stderr = framecheck.run_emulator(run, cue, FRAMES, png)
		if code != 0:
			print(f"FAIL {name}: the emulator ended with {code}: {stderr[-300:]}")
			failed += 1
			continue
		found = check_frame(png)
		if not control:
			if not found:
				print(f"ok {name}: every dot as the formula and the colours make it")
			else:
				for text in found.values():
					print(f"FAIL {name}: {text}")
				failed += 1
		else:
			if "blend_map" in found:
				print(f"ok {name}: caught ({found['blend_map']})")
			else:
				print(f"FAIL {name}: the control passed the blended sprite")
				failed += 1

	if failed:
		print(f"FAIL {failed} of 4")
		return 1
	print("PASS")
	return 0


if __name__ == "__main__":
	sys.exit(main())