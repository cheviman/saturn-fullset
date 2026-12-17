"""
Name:         rotated.py
Description:  Checks drawSpriteRotated (#719) on rotated.c's discs: the four distorted sprites' corners in VDP1 VRAM
              against the geometry of the VDP1 manual worked out here in floating point (ST-013-R3 6.1, Figures 6.1
              and 6.2, pp. 73-75: the side is scale * (size - 1), the centre zoom dot (size - 1) // 2 times the
              scale), a turn clockwise on the screen, each corner rounded once to the nearest dot; the off-screen case
              adds no command; the first case's frame shows logo.png dot by dot. The control, game2d_rotated_control,
              turns every case 1024 steps more and must fail the corners.
Version:      0.1.1
Created:      12-12-2026
Modified:     16-12-2026 (0.1.1: frames counted from power on with the console drive's boot, #832),
              12-12-2026
Author:       Sebastian Toyos

    py -3.14t sdk/tests/game2d/rotated.py <build of the sdk>/tests/game2d [--out DIR] [the emulator's options]
"""

import argparse
import math
import pathlib
import sys

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[1]))
import chipcheck
import framecheck

FRAMES = 1580  # SDK discs leave the BIOS near frame 855.

LOGO_WIDTH = 144  # logo.png's width, rotated.c's sprite.
LOGO_HEIGHT = 96  # logo.png's height, rotated.c's sprite.

GAME_TURN = 65536  # game2d.h's Turn: a whole turn.
GAME_SCALE_ONE = 256  # game2d.h's Scale: scale one.

FLIP_NONE = 0  # game2d.h's Flip: no flip.
FLIP_HORIZONTAL = 1  # game2d.h's Flip: flipped across.

DISTORTED_SPRITE = 2  # ST-013-R3 6.4, p. 99: the distorted sprite's code in CTRL's command.

DIR_ACROSS = 0x0010  # ST-013-R3 6.4, p. 99, Dir bit 4: a sprite turned over across.

CASES = (
	(80, 60, 0, 256, FLIP_NONE),
	(240, 60, 65536 // 8, 128, FLIP_NONE),
	(80, 170, 65536 // 4 + 3 * 64, 192, FLIP_HORIZONTAL),
	(240, 170, -(65536 // 16), 320, FLIP_NONE),
	(900, 100, 65536 // 8, 256, FLIP_NONE),  # off the screen: no command
)

ON_SCREEN = 4  # the cases that add a command (the first four).

TOLERANCE = 1  # a corner may be one dot off the float model (the sine table's 16-bit values can move a corner across a half dot).

CHANNEL_SHIFT = 3  # the frame's 8-bit channels and logo.png's both compared on their top 5 bits (the VDP1's RGB word keeps 5 bits a channel).

# Both discs are read against rotated.c's cases as they are: the control turns them 1024 steps more and must miss.
DISCS = ("game2d_rotated", "game2d_rotated_control")


def model_corners(x, y, angle, scale):
	"""The four corners A, B, C, D of a sprite, in the geometry of ST-013-R3 6.1, as four (X, Y) int pairs."""
	t = 2 * math.pi * ((angle % GAME_TURN) / GAME_TURN)
	c = math.cos(t)
	s = math.sin(t)
	k = scale / GAME_SCALE_ONE
	sx = k * (LOGO_WIDTH - 1)  # the side, the manual's scale * (size - 1).
	sy = k * (LOGO_HEIGHT - 1)
	zx = k * ((LOGO_WIDTH - 1) // 2)  # the centre zoom dot.
	zy = k * ((LOGO_HEIGHT - 1) // 2)
	offsets = ((-zx, -zy), (sx - zx, -zy), (sx - zx, sy - zy), (-zx, sy - zy))  # A, B, C, D around the zoom dot.
	corners = []
	for ox, oy in offsets:
		X = x + ox * c - oy * s
		Y = y + ox * s + oy * c
		corners.append((math.floor(X + 0.5), math.floor(Y + 0.5)))  # each corner rounded once to the nearest dot.
	return corners


def read_commands(vram):
	"""Every drawn distorted sprite's CTRL and its four corners, in the order the VDP1 reads the list."""
	order, broken = chipcheck.walk_list(vram)
	if broken is not None:
		raise RuntimeError(broken)
	commands = []
	for index, drawn in order:
		if not drawn:
			continue
		ctrl = chipcheck.table_word(vram, index, "CTRL")
		if ctrl & chipcheck.CTRL_COMM != DISTORTED_SPRITE:
			continue
		corners = [
			(chipcheck.table_sword(vram, index, "XA"), chipcheck.table_sword(vram, index, "YA")),
			(chipcheck.table_sword(vram, index, "XB"), chipcheck.table_sword(vram, index, "YB")),
			(chipcheck.table_sword(vram, index, "XC"), chipcheck.table_sword(vram, index, "YC")),
			(chipcheck.table_sword(vram, index, "XD"), chipcheck.table_sword(vram, index, "YD")),
		]
		commands.append((ctrl, corners))
	return commands


def check_corners(commands, shift):
	"""The corners in VDP1 VRAM against the model, every case turned shift steps more."""
	failures = []
	if len(commands) != ON_SCREEN:
		failures.append("commands: %d distorted sprites, expected %d" % (len(commands), ON_SCREEN))
		return failures
	for i, case in enumerate(CASES[:ON_SCREEN]):
		x, y, angle, scale, flip = case
		expected = model_corners(x, y, angle + shift, scale)
		ctrl, got = commands[i]
		for j, name in enumerate("ABCD"):
			gx, gy = got[j]
			ex, ey = expected[j]
			if abs(gx - ex) > TOLERANCE or abs(gy - ey) > TOLERANCE:
				failures.append(
					"case %d corner %s: got (%d, %d), expected (%d, %d)" % (i, name, gx, gy, ex, ey))
		turned = (ctrl & DIR_ACROSS) != 0
		if turned != (flip == FLIP_HORIZONTAL):
			failures.append("case %d: turned over across is %d, expected %d" % (i, turned, flip == FLIP_HORIZONTAL))
	return failures


def check_logo(png, logo_path):
	"""The first case's box against logo.png dot by dot."""
	from PIL import Image

	w, h, rgba = framecheck.read_rgba(png)
	logo = Image.open(logo_path).convert("RGBA")
	lw, lh = logo.size
	if (lw, lh) != (LOGO_WIDTH, LOGO_HEIGHT):
		return ["logo: %dx%d, expected %dx%d" % (lw, lh, LOGO_WIDTH, LOGO_HEIGHT)]
	left = CASES[0][0] - (LOGO_WIDTH - 1) // 2  # the box's top-left on the screen.
	top = CASES[0][1] - (LOGO_HEIGHT - 1) // 2
	pixels = logo.load()
	differ = 0
	first = None
	total = 0
	for v in range(lh):
		for u in range(lw):
			if pixels[u, v][3] == 0:
				continue  # a dot the logo does not draw.
			total += 1
			sx = left + u
			sy = top + v
			if sx < 0 or sy < 0 or sx >= w or sy >= h:
				continue  # the dot is off the frame.
			at = (sy * w + sx) * 4
			frame = (rgba[at] >> CHANNEL_SHIFT, rgba[at + 1] >> CHANNEL_SHIFT, rgba[at + 2] >> CHANNEL_SHIFT)
			pixel = pixels[u, v]
			logo_dot = (pixel[0] >> CHANNEL_SHIFT, pixel[1] >> CHANNEL_SHIFT, pixel[2] >> CHANNEL_SHIFT)
			if frame != logo_dot:
				differ += 1
				if first is None:
					first = (u, v, frame, logo_dot)
	if differ:
		u, v, frame, logo_dot = first
		return ["logo: %d of %d dots differ; first at (%d, %d): frame (%d, %d, %d), logo (%d, %d, %d)" % (
			differ, total, u, v, frame[0], frame[1], frame[2], logo_dot[0], logo_dot[1], logo_dot[2])]
	return []


def main(argv=None):
	parser = argparse.ArgumentParser(description=__doc__)
	parser.add_argument("build", type=pathlib.Path, help="the folder with the .cue files")
	parser.add_argument("--out", type=pathlib.Path, default=None, help="where the frames and the dumps go")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args(argv)
	build = args.build
	out_dir = args.out if args.out is not None else build / "rotated.check"
	run = framecheck.resolve_run(args)
	failures = 0
	for name in DISCS:
		cue = build / (name + ".cue")
		if not cue.exists():
			print("FAIL %s: no disc %s" % (name, cue))
			failures += 1
			continue
		out = out_dir / name
		out.mkdir(parents=True, exist_ok=True)
		code, lines, stderr = framecheck.run_emulator(
			run, cue, FRAMES, out / "frame.png", dump_dir=str(out / "dump"))
		if code != 0:
			print("FAIL %s: the emulator ended with %d: %s" % (name, code, stderr[-300:]))
			failures += 1
			continue
		vram = (out / "dump" / "vdp1-vram.bin").read_bytes()
		corner_failures = check_corners(read_commands(vram), 0)
		if name == "game2d_rotated":
			corner_failures += check_logo(out / "frame.png", pathlib.Path(__file__).with_name("logo.png"))
			if corner_failures:
				for text in corner_failures:
					print("FAIL game2d_rotated: %s" % text)
				failures += 1
			else:
				print("ok game2d_rotated: 4 turned sprites at the model's corners, the logo as it is")
		else:
			caught = [text for text in corner_failures if text.startswith("case")]
			if caught:
				print("ok game2d_rotated_control: caught (%s)" % caught[0])
			else:
				print("FAIL game2d_rotated_control: the control passed the corners")
				failures += 1
	if failures:
		print("FAIL %d of %d" % (failures, len(DISCS)))
		return 1
	print("PASS")
	return 0


if __name__ == "__main__":
	sys.exit(main())