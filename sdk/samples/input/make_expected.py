# Name:         make_expected.py
# Description:  Writes the input sample's frame checks: for each case, the input the emulator injects
#               (input-<case>.json) and the cells the sample must draw (expected-<case>.json).
# Version:      0.3.0
# Created:      18-11-2026
# Modified:     31-12-2026 (0.3.0: the typed character, and the case typing, #1260),
#               16-12-2026 (0.2.1: frames counted from power on with the console drive's boot, #832),
#               25-11-2026
# Author:       Sebastian Toyos

import json
import os

# The input goes in after the BIOS has booted the program, so it boots with nothing pressed.
FRAMES = 1080
INPUT_FRAME = 780
# A case whose reports must be read one by one (typing) sends them once the program runs: it starts near frame 855.
TYPING_FRAME = 900

# Layout constants, the same as main.c.
CELL_SIZE = 4
CELL_PITCH = 6
GRID_TOP = 6
PANELS = 7
PANEL_ROWS = 4
PANEL_PITCH = 5

# The kinds, IDs and button bits are input.h's (input_kind_t, the ID_* of smpc/peripheral.h, the INPUT_* buttons).
KIND_NONE = 0
KIND_PAD = 1
KIND_MD_PAD = 2
KIND_ANALOG = 3
KIND_WHEEL = 4
KIND_MOUSE = 5
KIND_KEYBOARD = 6
KIND_GUN = 7
KIND_UNKNOWN = 8

ID_DIGITAL = 0x02
ID_RACING = 0x13
ID_ANALOG = 0x16
ID_MOUSE = 0xE3
ID_KEYBOARD = 0x34
ID_MISSION = 0x15
ID_MISSION6 = 0x19
ID_MD3 = 0xE1
ID_MD6 = 0xE2
ID_GUN = 0xA0

INPUT_RIGHT = 0x8000
INPUT_LEFT = 0x4000
INPUT_DOWN = 0x2000
INPUT_UP = 0x1000
INPUT_START = 0x0800
INPUT_A = 0x0400
INPUT_C = 0x0200
INPUT_B = 0x0100
INPUT_R = 0x0080
INPUT_X = 0x0040
INPUT_Y = 0x0020
INPUT_Z = 0x0010
INPUT_L = 0x0008
INPUT_MD_MODE = 0x10000
INPUT_MOUSE_LEFT = 0x20000
INPUT_MOUSE_RIGHT = 0x40000
INPUT_MOUSE_MIDDLE = 0x80000
INPUT_TRIGGER = 0x100000

LOCK_CAPS = 1
LOCK_NUM = 2
LOCK_SCROLL = 4

MOUSE_MAX = 255
AXIS_BITS = 8   # a magnitude's cells after the sign cell

# The grid's fields, as main.c draws them.
FIELDS = [
	("port", 0, 0, 2),
	("connector", 0, 3, 3),
	("kind", 0, 7, 4),
	("id", 0, 12, 8),
	("held", 0, 21, 21),
	("locks", 0, 43, 3),
	("make", 0, 47, 1),
	("break", 0, 49, 1),
	("x", 1, 0, 8),
	("y", 1, 9, 8),
	("z", 1, 18, 8),
	("r", 1, 27, 8),
	("l", 1, 36, 8),
	("key", 1, 45, 8),
	("x2", 2, 0, 8),
	("y2", 2, 9, 8),
	("z2", 2, 18, 8),
	("mouse_x", 2, 27, 9),
	("mouse_y", 2, 37, 9),
	("x_over", 2, 47, 1),
	("y_over", 2, 49, 1),
	("gun_latched", 3, 0, 1),
	("gun_h", 3, 2, 10),
	("gun_v", 3, 13, 10),
	("text", 3, 24, 8),
]

# 5-bit RGB, what framecheck.py compares.
COLOR_ON = [31, 31, 31]
COLOR_OFF = [0, 0, 12]

# A device with nothing pressed and no axes: each case lists only what differs.
NEUTRAL = {
	"held": 0,
	"x": 0,
	"y": 0,
	"z": 0,
	"r": 0,
	"l": 0,
	"key": 0,
	"x2": 0,
	"y2": 0,
	"z2": 0,
	"mouse_x": 0,
	"mouse_y": 0,
	"locks": 0,
	"make": 0,
	"break": 0,
	"x_over": 0,
	"y_over": 0,
	"gun_latched": 0,
	"gun_h": 0,
	"gun_v": 0,
	"text": 0,
}


def device_pad(slot):
	# The pad bytes are the manual's, 0 = pressed: pad a 0xFB clears bit 2 (A), pad b 0x7F clears
	# bit 7 (R) (ST-169 table 3.10).
	return {
		"peripheral" + slot: "pad",
		"pad" + slot + "a": 0xFB,
		"pad" + slot + "b": 0x7F,
	}, dict(NEUTRAL, kind=KIND_PAD, id=ID_DIGITAL, held=INPUT_A | INPUT_R)


def device_pad3d(slot):
	# pad b 0xF7 clears bit 3 (L); the four axis bytes go as they are, unsigned.
	return {
		"peripheral" + slot: "pad3d",
		"pad" + slot + "a": 0xFF,
		"pad" + slot + "b": 0xF7,
		"an" + slot + "x": 0x20,
		"an" + slot + "y": 0xC0,
		"an" + slot + "r": 0xFF,
		"an" + slot + "l": 0x10,
	}, dict(NEUTRAL, kind=KIND_ANALOG, id=ID_ANALOG, held=INPUT_L, x=0x20, y=0xC0, r=0xFF, l=0x10)


def device_wheel(slot):
	# pad a 0xEF clears bit 4 (Up: the shifter, Arcade Racer bulletin), pad b 0xBF clears bit 6 (X); the
	# wheel byte goes as it is.
	return {
		"peripheral" + slot: "wheel",
		"pad" + slot + "a": 0xEF,
		"pad" + slot + "b": 0xBF,
		"wheel" + slot: 0x30,
	}, dict(NEUTRAL, kind=KIND_WHEEL, id=ID_RACING, held=INPUT_UP | INPUT_X, x=0x30)


def device_mouse(slot):
	# The mouse's buttons are 1 = pressed (ST-169 table 3.16): 0x05 is Left (bit 0) and Middle (bit 2).
	# The emulator repeats the injected movement in every report while its field is set (system_bus.cpp
	# _reportMouse, as bus.js), and the sample shows the last report's movement.
	return {
		"peripheral" + slot: "mouse",
		"mouse" + slot + "btn": 0x05,
		"mouse" + slot + "dx": -20,
		"mouse" + slot + "dy": 7,
	}, dict(NEUTRAL, kind=KIND_MOUSE, id=ID_MOUSE, held=INPUT_MOUSE_LEFT | INPUT_MOUSE_MIDDLE, mouse_x=-20, mouse_y=7)


def device_keyboard(slot):
	# pad a 0xF7 clears bit 3 (Start), key 0x5A is KEY_ENTER, make and caps and scroll are set (table 3.20); Enter
	# types a carriage return.
	return {
		"peripheral" + slot: "keyboard",
		"pad" + slot + "a": 0xF7,
		"pad" + slot + "b": 0xFF,
		"key" + slot: 0x5A,
		"key" + slot + "make": True,
		"key" + slot + "caps": True,
		"key" + slot + "scroll": True,
	}, dict(NEUTRAL, kind=KIND_KEYBOARD, id=ID_KEYBOARD, held=INPUT_START, locks=LOCK_CAPS | LOCK_SCROLL, make=1, key=0x5A, text=0x0D)


def device_mission(slot):
	# pad a 0x7F clears bit 7 (Right), the axis bytes go as they are (Mission Stick bulletin, table 1.1).
	return {
		"peripheral" + slot: "mission",
		"pad" + slot + "a": 0x7F,
		"pad" + slot + "b": 0xFF,
		"an" + slot + "x": 200,
		"an" + slot + "y": 100,
		"an" + slot + "z": 30,
	}, dict(NEUTRAL, kind=KIND_ANALOG, id=ID_MISSION, held=INPUT_RIGHT, x=200, y=100, z=30)


def device_mission6(slot):
	# pad a 0xFD clears bit 1 (C), pad b 0xEF clears bit 4 (Z), the six axis bytes go as they are (table 2.1).
	return {
		"peripheral" + slot: "mission6",
		"pad" + slot + "a": 0xFD,
		"pad" + slot + "b": 0xEF,
		"an" + slot + "x": 0x11,
		"an" + slot + "y": 0x22,
		"an" + slot + "z": 0x33,
		"an" + slot + "x2": 0x44,
		"an" + slot + "y2": 0x55,
		"an" + slot + "z2": 0x66,
	}, dict(NEUTRAL, kind=KIND_ANALOG, id=ID_MISSION6, held=INPUT_C | INPUT_Z, x=0x11, y=0x22, z=0x33, x2=0x44, y2=0x55, z2=0x66)


def device_md3(slot):
	# pad a 0xFE clears bit 0 (B) (table 3.14).
	return {
		"peripheral" + slot: "md3",
		"pad" + slot + "a": 0xFE,
	}, dict(NEUTRAL, kind=KIND_MD_PAD, id=ID_MD3, held=INPUT_B)


def device_md6(slot):
	# pad b 0x3F clears bits 5 and 6 (MODE and X) (table 3.15).
	return {
		"peripheral" + slot: "md6",
		"pad" + slot + "a": 0xFF,
		"pad" + slot + "b": 0x3F,
	}, dict(NEUTRAL, kind=KIND_MD_PAD, id=ID_MD6, held=INPUT_MD_MODE | INPUT_X)


def device_gun(slot):
	# gun x 100, y 120, trigger and light set (Stunner bulletin; ST-058-R2 HCNT and VCNT).
	return {
		"peripheral" + slot: "gun",
		"gun" + slot + "x": 100,
		"gun" + slot + "y": 120,
		"gun" + slot + "trigger": True,
		"gun" + slot + "light": True,
	}, dict(NEUTRAL, kind=KIND_GUN, id=ID_GUN, held=INPUT_TRIGGER, gun_latched=1, gun_h=200, gun_v=120)


def device_none(slot):
	# The fresh emulator's port 1 with nothing injected: kind PAD, id 0x02, nothing held.
	return None, dict(NEUTRAL, kind=KIND_PAD, id=ID_DIGITAL)


DEVICES = {
	"pad": device_pad,
	"pad3d": device_pad3d,
	"wheel": device_wheel,
	"mouse": device_mouse,
	"keyboard": device_keyboard,
	"mission": device_mission,
	"mission6": device_mission6,
	"md3": device_md3,
	"md6": device_md6,
	"gun": device_gun,
	"none": device_none,
}


def cell(panel, row, column, on):
	"""The whole 4x4 square for one cell."""
	grid_row = panel * PANEL_PITCH + row
	return {
		"x": column * CELL_PITCH,
		"y": GRID_TOP + grid_row * CELL_PITCH,
		"w": CELL_SIZE,
		"h": CELL_SIZE,
		"rgb555": COLOR_ON if on else COLOR_OFF,
	}


def bit_cells(regions, panel, field, row, first_column, value, count):
	"""Appends the cells of `count` bits of `value`, most significant first, named "p<panel>-<field>-c<column>"."""
	for b in range(count):
		column = first_column + b
		regions.append({
			"name": "p%d-%s-c%d" % (panel, field, column),
			**cell(panel, row, column, (value >> (count - 1 - b)) & 1),
		})


def make_regions(devices):
	"""The cells of panels 0 to len(devices): each device's panel, then one empty panel (all off), so a stale
	panel after the last device would show; never past PANELS - 1."""
	regions = []
	empty = dict(NEUTRAL, port=0, connector=0, kind=KIND_NONE, id=0)
	for panel in range(min(len(devices) + 1, PANELS)):
		device = devices[panel] if panel < len(devices) else empty
		for field, row, first_column, bits in FIELDS:
			value = device[field]
			if field in ("mouse_x", "mouse_y"):
				# The sign cell, on when negative, then the magnitude clamped to 255.
				value = ((1 if value < 0 else 0) << AXIS_BITS) | min(abs(value), MOUSE_MAX)
			bit_cells(regions, panel, field, row, first_column, value, bits)
	return regions


def write_expected(path, regions):
	# LF on every platform, as .gitattributes stores text: the files come out the same on Windows, Linux
	# and macOS.
	with open(path, "w", newline="\n") as f:
		f.write("{\n")
		f.write(" \"frames\": %d,\n" % FRAMES)
		f.write(" \"regions\": [\n")
		for i, region in enumerate(regions):
			f.write("  " + json.dumps(region))
			if i < len(regions) - 1:
				f.write(",")
			f.write("\n")
		f.write(" ]\n")
		f.write("}\n")
	print("wrote %s" % path)


def write_steps(path, steps):
	# LF on every platform, as .gitattributes stores text: the files come out the same on Windows, Linux
	# and macOS.
	with open(path, "w", newline="\n") as f:
		json.dump([{"frame": frame, "set": set_} for frame, set_ in steps], f, indent=1)
		f.write("\n")
	print("wrote %s" % path)


def write_input(path, set_):
	write_steps(path, [(INPUT_FRAME, set_)])


def port_devices(port, what, set_, devices):
	"""Adds one port's input fields and panels: `what` is None (nothing injected), a device's name, or
	{"6p": {connector: device name}} for a 6P multitap; panels follow input_get()'s order, a 6P's by
	connector, empty connectors skipped."""
	if what is None:
		if port == 1:
			# Nothing injected: the fresh emulator's pad.
			devices.append(dict(device_none("1")[1], port=1, connector=0))
		return
	if isinstance(what, dict):
		set_["peripheral%d" % port] = "6p"
		for connector in sorted(what["6p"]):
			dev_set, shown = DEVICES[what["6p"][connector]]("%d_%d" % (port, connector))
			set_.update(dev_set)
			# The sample follows one keyboard, the one plugged into port 1 itself: no other shows a character.
			devices.append(dict(shown, port=port, connector=connector, text=0))
		return
	dev_set, shown = DEVICES[what](str(port))
	set_.update(dev_set)
	devices.append(dict(shown, port=port, connector=0, text=shown["text"] if port == 1 else 0))


def build_case(port1, port2):
	"""The case's input fields and its devices, in the order the sample draws them."""
	set_ = {}
	devices = []
	port_devices(1, port1, set_, devices)
	port_devices(2, port2, set_, devices)
	return set_, devices


def main():
	base = os.path.dirname(__file__)

	# The cases: name, port 1, port 2.
	# Port 1 or 2 can be: None (nothing), a string (device name), or {"6p": {c: device_name, ...}}.
	cases = [
		("none", None, None),
		("pad", "pad", "md6"),
		("pad3d", "pad3d", "keyboard"),
		("wheel", "wheel", "mission"),
		("mouse", "mouse", "mission6"),
		("keyboard", "keyboard", "md3"),
		("mission", "mission", "pad"),
		("mission6", "mission6", "mouse"),
		("md3", "md3", "wheel"),
		("md6", "md6", "pad3d"),
		("gun", "gun", None),
		("gun2", "pad", "gun"),
		("tap1", {"6p": {1: "pad", 2: "pad3d", 3: "wheel", 4: "mouse", 5: "keyboard"}}, None),
		("tap2", "md3", {"6p": {1: "mission", 2: "mission6", 3: "md3", 4: "md6", 6: "pad"}}),
	]

	for name, port1, port2 in cases:
		set_, devices = build_case(port1, port2)
		regions = make_regions(devices)
		write_expected(os.path.join(base, "expected-%s.json" % name), regions)
		if set_:
			write_input(os.path.join(base, "input-%s.json" % name), set_)

	# Typing (#1260): the left Shift goes down (key 0x12), then A (0x1C) while it is held, then A's make ends. The panel
	# must still show the 'A' typed, the last key number, and no make. The lower case 'a' here would mean the Shift was
	# lost between the two reports.
	steps = [
		(TYPING_FRAME, {"peripheral1": "keyboard", "key1": 0x12, "key1make": True}),
		(TYPING_FRAME + 30, {"key1": 0x1C}),
		(TYPING_FRAME + 60, {"key1make": False}),
	]
	typed = dict(NEUTRAL, kind=KIND_KEYBOARD, id=ID_KEYBOARD, key=0x1C, text=ord("A"), port=1, connector=0)
	write_expected(os.path.join(base, "expected-typing.json"), make_regions([typed]))
	write_steps(os.path.join(base, "input-typing.json"), steps)


if __name__ == "__main__":
	main()
