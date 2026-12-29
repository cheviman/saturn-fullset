"""
Name:         make_expected.py
Description:  Writes the buttons sample's three frame checks (#1191, #1216) in check/: none.json and none.png, with nothing
              held; held.json and held.png, with the buttons that input-held.json holds; and pad3d.json and pad3d.png, with
              the 3D Control Pad that input-pad3d.json plugs in where the pad was. It writes the two inputs too. Every dot of
              the screen is worked out from the sheets' PNGs and from what make_buttons.py says each button is, not from
              button_art.h, which is what the program goes by.
Version:      0.2.0
Created:      29-12-2026
Modified:     29-12-2026 (0.2.0: the two controllers, #1216)
Author:       Sebastian Toyos

    python3 sdk/samples/buttons/make_expected.py

It needs Pillow.
"""

import json
import sys
from pathlib import Path

from PIL import Image

HERE = Path(__file__).resolve().parent
ART = HERE.parent.parent / "art" / "buttons"
sys.path.insert(0, str(ART))
import make_buttons  # noqa: E402

# The screen, and the places of main.c: change one, change the other.
SCREEN = (320, 224)
BACK = tuple(v << 3 | v >> 2 for v in (4, 5, 10))
PAD_AT = (20, 1)
PICTURES_AT = (16, 188)
PICTURES_ACROSS, PICTURES_STEP, PICTURE = 17, 17, 16
# The frame that is checked, from the program's start (#1017), and the one the buttons are held from.
FRAMES, HELD_FROM = 120, 60
HELD = ("a", "x", "start", "up", "l")
# The bytes of a pad in the emulator's input, a bit 0 when its button is held (ST-169-R1, "Standard Pad").
PAD_BYTES = {"pad1a": ("right", "left", "down", "up", "start", "a", "c", "b"), "pad1b": ("r", "x", "y", "z", "l")}
# The pictures that are lit beside a button's own.
ALSO = {"up": ("dpad", "dpad_up", "dpad_vertical"), "l": ("trigger_l",)}
# The checks: what is held, and the picture of the controller on port 1, a pad unless the input changes it.
CHECKS = (("none", (), "pad"), ("held", HELD, "pad"), ("pad3d", (), "pad_3d"))
# A 3D Control Pad in the emulator's input, with nothing pressed and its stick and triggers at rest, as the console's (#683).
PAD_3D_INPUT = {"peripheral1": "pad3d", "pad1a": 255, "pad1b": 255, "an1x": 128, "an1y": 128, "an1r": 0, "an1l": 0}


def sheet(name):
	"""A sheet's dots: (red, green, blue), or None where it is clear."""
	image = Image.open(ART / name).convert("RGBA")
	dots = image.tobytes()
	return image.width, [None if dots[i + 3] == 0 else tuple(dots[i:i + 3]) for i in range(0, len(dots), 4)]


def paste(screen, picture, frame, size, at):
	"""A frame of a sheet on the screen, but its clear dots."""
	width, dots = picture
	across = width // size[0]
	left, top = frame % across * size[0], frame // across * size[1]
	for y in range(size[1]):
		for x in range(size[0]):
			dot = dots[(top + y) * width + left + x]
			if dot is not None:
				screen[at[1] + y][at[0] + x] = dot


def screen_draw(held, plugged):
	"""The screen's rows with those buttons held, on the controller of that picture."""
	screen = [[BACK] * SCREEN[0] for _ in range(SCREEN[1])]
	paste(screen, sheet("pad.png"), 0, make_buttons.PAD, PAD_AT)
	for kind, (width, height, names) in make_buttons.PIECES.items():
		for name in held:
			if name in names:
				x, y = make_buttons.piece_box(name)[:2]
				paste(screen, sheet("pad_%s.png" % kind), names.index(name), (width, height), (PAD_AT[0] + x, PAD_AT[1] + y))
	lit = {plugged} | {n for name in held for n in (name, *ALSO.get(name, ()))}
	styles = {style: sheet("%s_%d.png" % (style, PICTURE)) for style in make_buttons.STYLES}
	for i, name in enumerate(make_buttons.NAMES):
		paste(screen, styles["fill" if name in lit else "outline"], i, (PICTURE, PICTURE),
			(PICTURES_AT[0] + i % PICTURES_ACROSS * PICTURES_STEP, PICTURES_AT[1] + i // PICTURES_ACROSS * PICTURES_STEP))
	return screen


def main():
	check = HERE / "check"
	check.mkdir(exist_ok=True)
	for name, held, plugged in CHECKS:
		image = Image.new("RGB", SCREEN)
		image.putdata([dot for row in screen_draw(held, plugged) for dot in row])
		image.save(check / (name + ".png"))
		(check / (name + ".json")).write_text('{\n\t"frames": %d,\n\t"from": "program",\n\t"png": "%s.png"\n}\n' % (FRAMES, name),
			encoding="utf-8", newline="\n")
	pad = {"peripheral1": "pad"}
	for byte, names in PAD_BYTES.items():
		pad[byte] = 255 - sum(128 >> i for i, n in enumerate(names) if n in HELD)
	for name, what in (("held", pad), ("pad3d", PAD_3D_INPUT)):
		(HERE / ("input-%s.json" % name)).write_text(json.dumps([{"frame": HELD_FROM, "set": what}]) + "\n", encoding="utf-8", newline="\n")


if __name__ == "__main__":
	main()
