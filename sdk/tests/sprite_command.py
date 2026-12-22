#!/usr/bin/env python3
"""
Name:         sprite_command.py
Description:  liblayer2d's sprite_command (#587) on the PC: a sprite's character from an entry of the program's
              texture table, a 16.16 position's dot, a scaled size, the limits a corner must be inside, and the
              table, four-corner, scaled and turned sprites' words, each compared with what this script works out
              from sprite_command.h's arithmetic, line by line; each control must differ.
Version:      0.1.1
Created:      09-12-2026
Modified:     22-12-2026 (0.1.1: the four corners' controls follow #929's limits, with one of their own; the
              controls run in threads), 09-12-2026
Author:       Sebastian Toyos

    py sdk/tests/sprite_command.py [--cc gcc] [--keep DIR]
    py sdk/tests/sprite_command.py --controls [--cc gcc]

sprite_command/host.c is the program: it reads the operations below, calls sprite_command.h for each and prints
what it gave, a command's 16 words over a pattern (word w PATTERN + w before the call), so a word a call shouldn't
write shows. What this script expects is worked out from the header's rules, not from a run:

- a dot is floor(p / 2^16), its low 16 bits;
- a scaled size is floor(size * |scale| / 2^16) - 1, 0 when that is below 0, its low 16 bits (ST-013-R3 Figure 6.2,
  p. 75; p. 74);
- a point is inside when (left - local_x - margin_x) * 2^16 <= x <= (right + 1 - local_x + margin_x) * 2^16, and y
  the same with top, bottom, local_y and margin_y;
- a zoom point is a code whose column (bits 1-0) and row (bits 3-2) are each 1 to 3 (Figure 6.1, p. 73), and
  another code is the one given in its place;
- the table's 15 words go as they are, the 16th isn't written (p. 24);
- the character is CMDPMOD, CMDCOLR and CMDGRDA as given, CMDSRCA and CMDSIZE the entry's address and size;
- a four-corner sprite's CMDCTRL is the ctrl given, its corners the dots;
- a scaled sprite's CMDCTRL is the ctrl's low byte with its command 0001B and the zoom point in bits 11-8, Dir's bit
  4 turned over for a negative scale across and bit 5 for one down; CMDXA and CMDYA the dots, CMDXB and CMDYB the
  texture's width and height scaled;
- a turned sprite's CMDCTRL is the ctrl's low byte with the zoom point in bits 11-8, its corners' dots
  floor(v / 2^16 + 1/2) for the exact rule and floor(v / 2^16) for the walked one; started on the zoom point's
  side, B for a zoom point on the right (the corners B A D C), D at the bottom (D C B A), C for both (C D A B),
  CMDCTRL's bit 4 and bit 5 turned over with each.

--controls breaks one rule at a time in a copy of liblayer2d (CONTROLS) and checks that the run then differs, and
that the copy's objects aren't the original's (a control that changed nothing proves nothing).
"""

import argparse
import os
import random
import shutil
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parent.parent
# Janus's VDP headers: vdp1/corners.h, plain C.
JANUS_VDP = ROOT / "sdk" / "janus" / "libjanus" / "scu" / "bus" / "b" / "vdp"
LIBLAYER2D = ROOT / "sdk" / "janus" / "liblayer2d"
HOST = HERE / "sprite_command" / "host.c"

# host.c's: word w of a command is PATTERN + w before the call, and the source's 16th word in "table".
PATTERN = 0xA500
SOURCE_16TH = 0x5A5A
WORDS = 16
READ_WORDS = 15
ONE = 1 << 16
HALF = 1 << 15
# The table's entries: (width, height, address, size); CMDSIZE is width / 8 in bits 13-8 and height in 7-0 (6.6).
TEXTURES = [(16, 16, 0x4000, 0x0210), (32, 8, 0x4040, 0x0408), (8, 24, 0x4080, 0x0118), (64, 32, 0x40C0, 0x0820),
	(504, 255, 0x7FFE, 0x3FFF), (8, 1, 0x0001, 0x0101), (0, 0, 0x0000, 0x0000), (65535, 65535, 0xFFFF, 0xFFFF)]
# Command words: CMDCTRL, CMDPMOD, CMDCOLR, CMDSRCA, CMDSIZE, CMDXA, CMDGRDA (ST-013-R3 chapter 6).
CTRL, PMOD, COLR, SRCA, SIZE, XA, XB, YB, GRDA = 0, 2, 3, 4, 5, 6, 8, 9, 14
DIR_ACROSS, DIR_DOWN = 0x0010, 0x0020
RULE_EXACT, RULE_SIDES = 0, 1
START_A, START_ZOOM_SIDE = 0, 1
INT32 = (-(1 << 31), (1 << 31) - 1)
SEED = 587


def s16(v):
	return v & 0xFFFF


def dot(p):
	return (p >> 16) & 0xFFFF


def valid(code):
	return code <= 0xF and (code & 3) != 0 and ((code >> 2) & 3) != 0


def zoom(ctrl, otherwise):
	code = (ctrl >> 8) & 0xF
	return code if valid(code) else otherwise


def size(texture_size, scale):
	dots = (texture_size * abs(scale)) >> 16
	return ((dots - 1) & 0xFFFF) if dots > 0 else 0


def inside(limits, x, y):
	left, top, right, bottom, lx, ly, mx, my = limits
	return ((left - lx - mx) * ONE <= x <= (right + 1 - lx + mx) * ONE
		and (top - ly - my) * ONE <= y <= (bottom + 1 - ly + my) * ONE)


def pattern():
	return [PATTERN + w for w in range(WORDS)]


def character(words, look):
	texture, draw_mode, color, gouraud, _ctrl = look
	_w, _h, address, sz = TEXTURES[texture]
	words[PMOD], words[COLR], words[SRCA], words[SIZE], words[GRDA] = draw_mode, color, address, sz, gouraud


def start_at(words, code):
	"""sprite_command.h: on the zoom point's side, the corners in the order the header gives, Dir turned over."""
	corners = [(words[XA + 2 * k], words[XA + 2 * k + 1]) for k in range(4)]
	if (code & 3) == 3:
		corners = [corners[1], corners[0], corners[3], corners[2]]
		words[CTRL] ^= DIR_ACROSS
	if ((code >> 2) & 3) == 3:
		corners = [corners[3], corners[2], corners[1], corners[0]]
		words[CTRL] ^= DIR_DOWN
	for k, (x, y) in enumerate(corners):
		words[XA + 2 * k], words[XA + 2 * k + 1] = x, y


def expected(line):
	op, *a = line.split()
	a = [int(x) for x in a]
	if op == "texture":
		return None
	if op == "dot":
		return f"dot {dot(a[0]):04X}"
	if op == "valid":
		return f"valid {int(valid(a[0]))}"
	if op == "zoom":
		return f"zoom {zoom(a[0], a[1]):X}"
	if op == "size":
		return f"size {size(a[0], a[1]):04X}"
	if op == "inside":
		return f"inside {int(inside(a[:8], a[8], a[9]))}"
	if op in ("corners_inside", "turned_inside"):
		return f"inside {int(all(inside(a[:8], a[8 + 2 * k], a[9 + 2 * k]) for k in range(4)))}"
	words = pattern()
	if op == "table":
		words[:READ_WORDS] = a[:READ_WORDS]
	elif op == "character":
		character(words, a[:5])
	elif op == "corners":
		words[CTRL] = a[4]
		character(words, a[:5])
		for k in range(8):
			words[XA + k] = dot(a[5 + k])
	elif op == "scaled":
		look, (x, y, sx, sy, otherwise) = a[:5], a[5:]
		ctrl = (look[4] & 0xF0) | 0x01 | ((zoom(look[4], otherwise) << 8) & 0xF00)
		if sx < 0:
			ctrl ^= DIR_ACROSS
		if sy < 0:
			ctrl ^= DIR_DOWN
		width, height, _a, _s = TEXTURES[look[0]]
		words[CTRL] = ctrl
		character(words, look)
		words[XA], words[XA + 1], words[XB], words[YB] = dot(x), dot(y), size(width, sx), size(height, sy)
	elif op == "turned":
		look, (rule, code, start), corners = a[:5], a[5:8], a[8:]
		words[CTRL] = (look[4] & 0xFF) | ((code << 8) & 0xF00)
		character(words, look)
		for k in range(8):
			words[XA + k] = (((corners[k] + HALF) >> 16) if rule == RULE_EXACT else (corners[k] >> 16)) & 0xFFFF
		if start == START_ZOOM_SIDE:
			start_at(words, code)
	elif op == "zoom_start":
		words = a[1:1 + WORDS]
		start_at(words, a[0])
	return "words " + " ".join(f"{w & 0xFFFF:04X}" for w in words)


def operations():
	"""The runs' lines: each function's edges, then cases at random (a fixed seed)."""
	rng = random.Random(SEED)
	lines = [f"texture {i} {w} {h} {a} {s}" for i, (w, h, a, s) in enumerate(TEXTURES)]

	def r32():
		return rng.randint(*INT32)

	def near(v):
		return v + rng.choice((-ONE, -1, 0, 1, ONE - 1, ONE, rng.randint(-4 * ONE, 4 * ONE)))

	edges32 = [0, 1, -1, HALF - 1, HALF, -HALF, ONE - 1, ONE, ONE + 1, -ONE, -ONE - 1, *INT32, INT32[0] + 1,
		0x7FFF0000, 0x7FFFFFFF - ONE, 0x01E0FFFF, 0xFE200000, 0x0270FFFF]
	lines += [f"dot {p}" for p in edges32 + [r32() for _ in range(2000)]]
	lines += [f"valid {c}" for c in range(16)]
	lines += [f"zoom {(c << 8) | low | (high << 12)} {other}" for c in range(16) for low in (0x02, 0xFF)
		for high in (0, 0xF) for other in (0xA, 0x5, 0xF)]

	sizes = [0, 1, 7, 8, 16, 24, 64, 255, 504, 4096, 65535]
	scales = [0, 1, -1, HALF, -HALF, ONE - 1, ONE, ONE + 1, -ONE, -ONE + 1, 0x18000, 0x20000, 0x7FFFFFFF, *INT32,
		0x00011112, 0x000FFFFF, 0x00100000, 0x01000000]
	lines += [f"size {s} {k}" for s in sizes for k in scales]
	lines += [f"size {rng.choice(sizes + [rng.randint(0, 65535)])} {rng.choice((r32(), rng.randint(-8 * ONE, 8 * ONE)))}"
		for _ in range(3000)]

	windows = [(0, 0, 319, 223, 160, 112), (40, 30, 279, 193, 100, 80), (0, 0, 703, 479, 352, 240),
		(-1024, -1024, 1023, 511, 0, 0), (100, 100, 100, 100, 100, 100)]
	margins = [(320, 512), (0, 0), (1, 2), (65535, 65535)]
	limits_list = [w + m for w in windows for m in margins]
	for _ in range(16):
		left, top = rng.randint(-1024, 1023), rng.randint(-512, 511)
		limits_list.append((left, top, rng.randint(left, 1023), rng.randint(top, 511), rng.randint(-1024, 1023),
			rng.randint(-512, 511), rng.randint(0, 65535), rng.randint(0, 65535)))

	def bounds(limits):
		left, top, right, bottom, lx, ly, mx, my = limits
		return ((left - lx - mx) * ONE, (right + 1 - lx + mx) * ONE, (top - ly - my) * ONE, (bottom + 1 - ly + my) * ONE)

	for limits in limits_list:
		x0, x1, y0, y1 = bounds(limits)
		lim = " ".join(str(v) for v in limits)
		for x in (x0 - 1, x0, x0 + 1, x1 - 1, x1, x1 + 1):
			for y in (y0 - 1, y0, y1, y1 + 1, (y0 + y1) // 2):
				lines.append(f"inside {lim} {x} {y}")
		for _ in range(40):
			lines.append(f"inside {lim} {rng.randint(x0 - 4 * ONE, x1 + 4 * ONE)} {rng.randint(y0 - 4 * ONE, y1 + 4 * ONE)}")
		for kind in ("corners_inside", "turned_inside"):
			for _ in range(30):
				corners = []
				for _k in range(4):
					corners += [rng.randint(x0 + 1, x1 - 1), rng.randint(y0 + 1, y1 - 1)]
				# Most with one coordinate on or past an edge, so each corner's comparison counts.
				if rng.random() < 0.8:
					i = rng.randrange(8)
					edge = rng.choice((x0, x1) if i % 2 == 0 else (y0, y1))
					corners[i] = edge + rng.choice((-1, 0, 1))
				if kind == "corners_inside":
					corners = [max(INT32[0], min(INT32[1], c)) for c in corners]
				lines.append(f"{kind} {lim} " + " ".join(str(c) for c in corners))

	def look():
		return [rng.randrange(len(TEXTURES)), rng.randint(0, 65535), rng.randint(0, 65535), rng.randint(0, 65535),
			rng.choice((0x0002, 0x0012, 0x0022, 0x0032, (rng.randint(0, 15) << 8) | 0x0002, rng.randint(0, 65535)))]

	words16 = [rng.randint(0, 65535) for _ in range(READ_WORDS)]
	lines += ["table " + " ".join(str(w) for w in words16)]
	lines += ["table " + " ".join(str(rng.randint(0, 65535)) for _ in range(READ_WORDS)) for _ in range(50)]
	lines += ["character " + " ".join(str(v) for v in look()) for _ in range(200)]
	lines += ["corners " + " ".join(str(v) for v in look() + [rng.choice((r32(), near(rng.randint(-600, 600) * ONE)))
		for _ in range(8)]) for _ in range(500)]
	for _ in range(1500):
		lk = look()
		sx = rng.choice((ONE, -ONE, HALF, -HALF, 0, rng.randint(-8 * ONE, 8 * ONE), r32()))
		sy = rng.choice((ONE, -ONE, HALF, -HALF, 0, rng.randint(-8 * ONE, 8 * ONE), r32()))
		lines.append("scaled " + " ".join(str(v) for v in lk + [rng.choice((r32(), near(rng.randint(-600, 600) * ONE))),
			rng.choice((r32(), near(rng.randint(-600, 600) * ONE))), sx, sy, rng.choice((0xA, 0x5, 0xF))]))
	for code in range(16):
		for low in (0x02, 0x12, 0x22, 0x32, 0xFF, 0x00):
			lines.append(f"scaled 0 4660 22136 1383 {(code << 8) | low} {20 * ONE} {-10 * ONE} {ONE} {-ONE} 10")
	for _ in range(1500):
		lk = look()
		code = rng.choice([c for c in range(16) if valid(c)])
		corners = [rng.choice((rng.randint(-(1 << 40), 1 << 40), near(rng.randint(-600, 600) * ONE),
			rng.randint(-600 * ONE, 600 * ONE))) for _ in range(8)]
		lines.append("turned " + " ".join(str(v) for v in lk + [rng.choice((RULE_EXACT, RULE_SIDES)), code,
			rng.choice((START_A, START_ZOOM_SIDE))] + corners))
	for code in range(16):
		lines.append(f"zoom_start {code} " + " ".join(str(0x1000 * (w % 4) + w) for w in range(WORDS)))
		lines.append(f"zoom_start {code} " + " ".join(str(rng.randint(0, 65535)) for _ in range(WORDS)))
	return lines


# One rule broken at a time: (the rule, the file, the text, what it becomes).
CONTROLS = (
	("the dot rounded down", "sprite_command.h",
		"return (uint16_t)((uint32_t)position >> SPRITE_TURN_FINE_SHIFT);",
		"return (uint16_t)((uint32_t)(position + 0x8000) >> SPRITE_TURN_FINE_SHIFT);"),
	("a zoom point's column 1 to 3", "sprite_command.h", "(column != 0) && (row != 0)",
		"(column <= SPRITE_COMMAND_ZOOM_FAR) && (row != 0)"),
	("another code is the one given", "sprite_command.h", "sprite_command_zoom_point_valid(code) ? code : otherwise",
		"(code != 0) ? code : otherwise"),
	("the far edge right + 1", "sprite_command.h", "(int64_t)limits->right + 1 - limits->local_x",
		"(int64_t)limits->right - limits->local_x"),
	("the margin across, first edge", "sprite_command.h",
		"(int64_t)limits->left - limits->local_x - limits->margin_x;", "(int64_t)limits->left - limits->local_x;"),
	("the margin down, its own", "sprite_command.h", "(int64_t)limits->bottom + 1 - limits->local_y + limits->margin_y;",
		"(int64_t)limits->bottom + 1 - limits->local_y + limits->margin_x;"),
	("the far edge included", "sprite_command.h", "&& (x <= last_x *", "&& (x < last_x *"),
	("from the local coordinates", "sprite_command.h", "(int64_t)limits->top - limits->local_y - limits->margin_y;",
		"(int64_t)limits->top - limits->margin_y;"),
	("every corner inside", "sprite_command.c",
		"\tfor (uint32_t k = VDP1_CORNERS_A; k < VDP1_CORNERS_COUNT; k++) {\n"
		"\t\tconst int32_t x = corners[k * VDP1_CORNERS_WORDS];",
		"\tfor (uint32_t k = VDP1_CORNERS_A; k < VDP1_CORNERS_COUNT - 1; k++) {\n"
		"\t\tconst int32_t x = corners[k * VDP1_CORNERS_WORDS];"),
	("the four corners' far edge", "sprite_command.c", "= to + 1 - local + margin;", "= to - local + margin;"),
	("every turned corner inside", "sprite_command.c",
		"\tfor (uint32_t k = VDP1_CORNERS_A; k < VDP1_CORNERS_COUNT; k++) {\n"
		"\t\tif (!sprite_command_inside(limits, corners[k].x, corners[k].y)) {",
		"\tfor (uint32_t k = VDP1_CORNERS_B; k < VDP1_CORNERS_COUNT; k++) {\n"
		"\t\tif (!sprite_command_inside(limits, corners[k].x, corners[k].y)) {"),
	("the scale's size", "sprite_command.c", "(scale < 0) ? -(int64_t)scale : (int64_t)scale", "(int64_t)scale"),
	("a scaled size less 1", "sprite_command.c", "(uint16_t)(dots - 1) : 0", "(uint16_t)dots : 0"),
	("a display width not negative", "sprite_command.c", "return (dots > 0) ? (uint16_t)(dots - 1) : 0;",
		"return (uint16_t)(dots - 1);"),
	("the 16th word not written", "sprite_command.c", "w < SPRITE_COMMAND_READ_WORDS; w++) {\n\t\tcommand[w] = table[w];",
		"w <= SPRITE_COMMAND_READ_WORDS; w++) {\n\t\tcommand[w] = table[w];"),
	("the table's CMDLINK as given", "sprite_command.c", "\t\tcommand[w] = table[w];",
		"\t\tcommand[w] = (w == SPRITE_COMMAND_LINK_WORD) ? command[w] : table[w];"),
	("the entry the look names", "sprite_command.c",
		"&table[look->texture];\n\n\tcommand[SPRITE_COMMAND_PMOD_WORD]", "&table[0];\n\n\tcommand[SPRITE_COMMAND_PMOD_WORD]"),
	("CMDSRCA the entry's address", "sprite_command.c", "command[SPRITE_COMMAND_SRCA_WORD] = texture->address;",
		"command[SPRITE_COMMAND_SRCA_WORD] = texture->size;"),
	("CMDGRDA the look's", "sprite_command.c", "command[SPRITE_COMMAND_GRDA_WORD] = look->gouraud;", ""),
	("the four-corner CMDCTRL as it is", "sprite_command.c", "command[VDP1_CORNERS_CTRL_WORD] = look->ctrl;",
		"command[VDP1_CORNERS_CTRL_WORD] = look->ctrl & SPRITE_COMMAND_LOW_BYTE;"),
	("the scaled sprite's command 0001B (SGL's XOR 3)", "sprite_command.c",
		"(look->ctrl & SPRITE_COMMAND_LOW_BYTE & ~SPRITE_COMMAND_COMM_MASK)\n\t    | SPRITE_COMMAND_COMM_SCALED",
		"((look->ctrl & SPRITE_COMMAND_LOW_BYTE) ^ 3)\n\t    | 0"),
	("a negative scale across turns Dir over", "sprite_command.c", "\t\tctrl ^= VDP1_CORNERS_DIR_ACROSS;\n", ""),
	("a negative scale down turns Dir over", "sprite_command.c", "\t\tctrl ^= VDP1_CORNERS_DIR_DOWN;\n", ""),
	("the scaled height from the height", "sprite_command.c", "sprite_command_scaled_size(texture->height,",
		"sprite_command_scaled_size(texture->width,"),
	("the turned CMDCTRL's low byte", "sprite_command.c",
		"(uint16_t)((look->ctrl & SPRITE_COMMAND_LOW_BYTE)\n\t    | SPRITE_COMMAND_ZP(zoom_point));",
		"(uint16_t)(look->ctrl\n\t    | SPRITE_COMMAND_ZP(zoom_point));"),
	("the turned corners' dot by the rule", "sprite_command.c", "sprite_turn_fine_dot(rule, corners[k].x)",
		"sprite_turn_fine_dot(SPRITE_TURN_CORNERS_EXACT, corners[k].x)"),
	("the start the program chooses", "sprite_command.c", "if (start == SPRITE_COMMAND_START_ZOOM_SIDE) {", "if (0) {"),
	("the zoom point on the right turns across", "sprite_command.c", "if (column == SPRITE_COMMAND_ZOOM_FAR) {",
		"if (column > SPRITE_COMMAND_ZOOM_FAR) {"),
	("the zoom point at the bottom turns down", "sprite_command.c", "if (row == SPRITE_COMMAND_ZOOM_FAR) {",
		"if (row > SPRITE_COMMAND_ZOOM_FAR) {"),
)


def build(cc, folder, layer2d, name):
	"""host.c and sprite_command.c from layer2d: the program and the two objects."""
	exe = os.path.join(folder, name + (".exe" if os.name == "nt" else ""))
	objects = [os.path.join(folder, f"{name}_host.o"), os.path.join(folder, f"{name}_command.o")]
	flags = ["-std=c11", "-Wall", "-Werror", "-O1", "-I", str(layer2d), "-I", str(JANUS_VDP)]
	for source, obj in zip((str(HOST), str(Path(layer2d) / "sprite_command.c")), objects):
		r = subprocess.run([cc] + flags + ["-c", "-o", obj, source], capture_output=True, text=True)
		if r.returncode:
			return None, None, (r.stdout + r.stderr)[-3000:]
	r = subprocess.run([cc, "-o", exe, *objects], capture_output=True, text=True)
	if r.returncode:
		return None, None, (r.stdout + r.stderr)[-3000:]
	return exe, b"".join(open(o, "rb").read() for o in objects), ""


def check(exe, lines, errors=20):
	"""The run's differences: [(line number, operation, got, expected)], and the lines compared by operation."""
	r = subprocess.run([exe], input="\n".join(lines) + "\n", capture_output=True, text=True)
	got = r.stdout.splitlines()
	want = [(i, line.split()[0], e) for i, line in enumerate(lines, 1) if (e := expected(line)) is not None]
	found = []
	if r.returncode:
		found.append((0, "exit", f"exit {r.returncode}", "exit 0"))
	for k in range(max(len(got), len(want))):
		g = got[k] if k < len(got) else "(nothing)"
		i, op, w = want[k] if k < len(want) else (0, "?", "(nothing)")
		if g != w:
			found.append((i, op, g, w))
	counts = {}
	for _i, op, _w in want:
		counts[op] = counts.get(op, 0) + 1
	for i, op, g, w in found[:errors]:
		print(f"  line {i} ({op}): got '{g}', expected '{w}'")
	return found, counts


def main():
	parser = argparse.ArgumentParser(description=__doc__.split("\n")[3].strip(), formatter_class=argparse.RawDescriptionHelpFormatter)
	parser.add_argument("--cc", default=os.environ.get("CC", "cc"))
	parser.add_argument("--layer2d", default=str(LIBLAYER2D), help="this copy of liblayer2d (a control's)")
	parser.add_argument("--keep", help="work in this folder and keep it")
	parser.add_argument("--controls", action="store_true", help="break each rule in a copy: each run must differ")
	args = parser.parse_args()

	folder = os.path.abspath(args.keep or tempfile.mkdtemp(prefix="sprite_command_"))
	os.makedirs(folder, exist_ok=True)
	lines = operations()
	try:
		exe, objects, log = build(args.cc, folder, args.layer2d, "t")
		if exe is None:
			print(log)
			print("FAIL sprite_command: doesn't build")
			return 2
		if not args.controls:
			found, counts = check(exe, lines)
			for op, n in counts.items():
				print(f"{op}: {n} lines, {sum(1 for f in found if f[1] == op)} differences")
			print(f"FAIL sprite_command: {len(found)} differences" if found else
				f"ok sprite_command: {sum(counts.values())} lines")
			return 1 if found else 0

		# Each control in its own folder and thread; the lines come out in CONTROLS' order.
		def control(i):
			name, file, old, new = CONTROLS[i]
			source = (Path(args.layer2d) / file).read_text(encoding="utf-8")
			if source.count(old) != 1:
				return False, f"FAIL control {name}: its text is in {file} {source.count(old)} times"
			copy = Path(folder) / f"control{i}"
			shutil.copytree(args.layer2d, copy, dirs_exist_ok=True)
			(copy / file).write_text(source.replace(old, new), encoding="utf-8", newline="\n")
			exe_c, objects_c, log = build(args.cc, str(copy), copy, "c")
			if exe_c is None:
				return False, f"{log}\nFAIL control {name}: doesn't build"
			if objects_c == objects:
				return False, f"FAIL control {name}: its objects are the original's, it changed nothing"
			found, _counts = check(exe_c, lines, errors=0)
			if not found:
				return False, f"FAIL control {name}: no difference"
			return True, f"ok control {name}: {len(found)} differences ({', '.join(sorted({f[1] for f in found}))})"

		failed = 0
		with ThreadPoolExecutor(min(16, os.cpu_count() or 1)) as pool:
			for ok, text in pool.map(control, range(len(CONTROLS))):
				print(text, flush=True)
				failed += not ok
		print("FAIL sprite_command controls" if failed else f"ok sprite_command controls: {len(CONTROLS)}")
		return 1 if failed else 0
	finally:
		if not args.keep:
			shutil.rmtree(folder, ignore_errors=True)


if __name__ == "__main__":
	sys.exit(main())
