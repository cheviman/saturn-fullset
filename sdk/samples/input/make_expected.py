# Name:         make_expected.py
# Description:  Writes the input sample's frame checks: for each case, the input frame.mjs injects into
#               htmlsaturn (input-<case>.json) and the cells the sample must draw (expected-<case>.json).
# Version:      0.1.0
# Created:      18-11-2026
# Modified:     18-11-2026
# Author:       Sebastian Toyos

import json
import os

# The input goes in after the BIOS has booted the program, so it boots with nothing pressed.
FRAMES = 900
INPUT_FRAME = 600

# Layout constants, the same as main.c.
CELL_SIZE = 12
CELL_PITCH = 16
GRID_TOP = 16
ROW_PITCH = 32

# The kinds, IDs and button bits are input.h's (input_kind_t, the ID_* of smpc/peripheral.h, the INPUT_* buttons).
KIND_NONE = 0
KIND_PAD = 1
KIND_MD_PAD = 2
KIND_ANALOG = 3
KIND_WHEEL = 4
KIND_MOUSE = 5
KIND_KEYBOARD = 6
KIND_UNKNOWN = 7
KIND_COUNT = 8
ID_DIGITAL = 0x02
ID_RACING = 0x13
ID_ANALOG = 0x16
ID_MOUSE = 0xE3
INPUT_UP = 0x1000
INPUT_A = 0x0400
INPUT_R = 0x0080
INPUT_X = 0x0040
INPUT_L = 0x0008
INPUT_MOUSE_LEFT = 0x00020000
INPUT_MOUSE_MIDDLE = 0x00080000
BUTTON_BITS = 20
AXIS_BITS = 8
MOUSE_MAX = 255
HALF_COLUMN = 10

# The grid's rows, as main.c draws them.
ROW_KIND = 0
ROW_BUTTONS = 1
ROW_XY = 2
ROW_RL = 3
ROW_Z_ID = 4
ROW_MOUSE = 5

# 5-bit RGB, what frame.mjs compares.
COLOR_ON = [31, 31, 31]
COLOR_OFF = [0, 0, 12]

# A device with nothing pressed and no axes: each case lists only what differs.
NEUTRAL = {"held": 0, "x": 0, "y": 0, "r": 0, "l": 0, "z": 0, "mouse_x": 0, "mouse_y": 0}

CASES = [
	# Nothing injected: htmlsaturn's default, a SATURN standard pad with nothing pressed.
	dict(NEUTRAL, name="none", set=None, kind=KIND_PAD, id=ID_DIGITAL),
	# htmlsaturn's pad bytes are the manual's, 0 = pressed: pad1a 0xFB clears bit 2 (A), pad1b 0x7F clears
	# bit 7 (R) (ST-169 table 3.18).
	dict(NEUTRAL, name="pad", set={"peripheral1": "pad", "pad1a": 0xFB, "pad1b": 0x7F},
		kind=KIND_PAD, id=ID_DIGITAL, held=INPUT_A | INPUT_R),
	# pad1b 0xF7 clears bit 3 (L); the four axis bytes go as they are, unsigned.
	dict(NEUTRAL, name="pad3d", set={"peripheral1": "pad3d", "pad1a": 0xFF, "pad1b": 0xF7, "an1x": 0x20,
		"an1y": 0xC0, "an1r": 0xFF, "an1l": 0x10},
		kind=KIND_ANALOG, id=ID_ANALOG, held=INPUT_L, x=0x20, y=0xC0, r=0xFF, l=0x10),
	# pad1a 0xEF clears bit 4 (Up: the shifter, Arcade Racer bulletin), pad1b 0xBF clears bit 6 (X); the
	# wheel byte goes as it is.
	dict(NEUTRAL, name="wheel", set={"peripheral1": "wheel", "pad1a": 0xEF, "pad1b": 0xBF, "wheel1": 0x30},
		kind=KIND_WHEEL, id=ID_RACING, held=INPUT_UP | INPUT_X, x=0x30),
	# The mouse's buttons are 1 = pressed (ST-169 table 3.16): 0x05 is Left (bit 0) and Middle (bit 2).
	# htmlsaturn repeats the injected movement in every report while its field is set
	# (bus.js _reportMouse1), and the sample shows the last report's movement.
	dict(NEUTRAL, name="mouse", set={"peripheral1": "mouse", "mouse1btn": 0x05, "mouse1dx": -20, "mouse1dy": 7},
		kind=KIND_MOUSE, id=ID_MOUSE, held=INPUT_MOUSE_LEFT | INPUT_MOUSE_MIDDLE, mouse_x=-20, mouse_y=7),
]


def cell(region_row, column, on):
	"""The whole 12x12 square for one cell."""
	return {
		"x": column * CELL_PITCH,
		"y": GRID_TOP + region_row * ROW_PITCH,
		"w": CELL_SIZE,
		"h": CELL_SIZE,
		"rgb555": COLOR_ON if on else COLOR_OFF,
	}


def bit_cells(regions, field, row, first_column, value, count):
	"""Appends the cells of `count` bits of `value`, most significant first, named "<field>-c<column>"."""
	for b in range(count):
		column = first_column + b
		regions.append({
			"name": "%s-c%d" % (field, column),
			**cell(row, column, (value >> (count - 1 - b)) & 1),
		})


def make_regions(case):
	regions = []

	# Row 0: KIND, 8 cells, cell k on when kind == k.
	for k in range(KIND_COUNT):
		regions.append({
			"name": "kind-c%d" % k,
			**cell(ROW_KIND, k, case["kind"] == k),
		})

	# Row 1: BUTTONS, 20 cells, column c = bit 19 - c of held.
	bit_cells(regions, "buttons", ROW_BUTTONS, 0, case["held"], BUTTON_BITS)

	# Row 2: X at columns 0-7 and Y at 10-17, bit 7 first.
	bit_cells(regions, "x", ROW_XY, 0, case["x"], AXIS_BITS)
	bit_cells(regions, "y", ROW_XY, HALF_COLUMN, case["y"], AXIS_BITS)

	# Row 3: R at 0-7 and L at 10-17.
	bit_cells(regions, "r", ROW_RL, 0, case["r"], AXIS_BITS)
	bit_cells(regions, "l", ROW_RL, HALF_COLUMN, case["l"], AXIS_BITS)

	# Row 4: Z at 0-7 and the ID at 10-17.
	bit_cells(regions, "z", ROW_Z_ID, 0, case["z"], AXIS_BITS)
	bit_cells(regions, "id", ROW_Z_ID, HALF_COLUMN, case["id"], AXIS_BITS)

	# Row 5: MOUSE.
	# Column 0: sign of the X movement, on when negative.
	regions.append({
		"name": "mouse-c0",
		**cell(ROW_MOUSE, 0, case["mouse_x"] < 0),
	})
	# Columns 1-8: magnitude of the X movement, bits 7..0, clamped to 255.
	bit_cells(regions, "mouse", ROW_MOUSE, 1, min(abs(case["mouse_x"]), MOUSE_MAX), AXIS_BITS)
	# Column 10: sign of the Y movement.
	regions.append({
		"name": "mouse-c%d" % HALF_COLUMN,
		**cell(ROW_MOUSE, HALF_COLUMN, case["mouse_y"] < 0),
	})
	# Columns 11-18: magnitude of the Y movement.
	bit_cells(regions, "mouse", ROW_MOUSE, HALF_COLUMN + 1, min(abs(case["mouse_y"]), MOUSE_MAX), AXIS_BITS)

	return regions


def write_json(path, data):
	# LF on every platform, as .gitattributes stores text: the files come out the same on Windows, Linux
	# and macOS.
	with open(path, "w", newline="\n") as f:
		json.dump(data, f, indent=1)
		f.write("\n")
	print("wrote %s" % path)


def main():
	base = os.path.dirname(__file__)

	for case in CASES:
		name = case["name"]
		write_json(os.path.join(base, "expected-%s.json" % name), {"frames": FRAMES, "regions": make_regions(case)})
		if case["set"] is not None:
			write_json(os.path.join(base, "input-%s.json" % name), [{"frame": INPUT_FRAME, "set": case["set"]}])


if __name__ == "__main__":
	main()
