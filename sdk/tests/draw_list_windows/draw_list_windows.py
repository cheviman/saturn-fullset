#!/usr/bin/env python3
"""
Name:         draw_list_windows.py
Description:  Checks the draw_list windows test (#572): it runs draw_list_windows, reads the command tables the
              list wrote and the calls' results from VDP1 VRAM and the frame from the png, and checks all three
              against what scene.h and the VDP1 User's Manual (ST-013-R3) say the disc must leave.
Version:      0.1.2
Created:      08-12-2026
Modified:     21-12-2026 (0.1.2: a refused shape, and the discs without asserts, --ndebug, #929),
              16-12-2026 (0.1.1: frames counted from power on with the console drive's boot, #832),
              08-12-2026
Author:       Sebastian Toyos

Why it is built this way: draw_list_window_open writes the window's clip and its local coordinates as two command
tables (ST-013-R3 §7.2, p. 112 and §7.3, p. 116) and draw_list_sprite_add writes one per sprite, so the tables in
VDP1 VRAM are the whole of what the list did: their order shows the sort (the deepest sprite first, equal depths
keeping the order they were added) and the fill's place after the last window's sprites. The script works the
tables, the frame and the result words out of scene.h and the manual alone, so a table in the wrong place, a
sprite drawn under another or a call that should have been refused shows up as a FAIL line naming the word or the
dot. The control disc is the same program over a draw_list.c whose second window writes a local coordinate set
where its user clip goes (CMakeLists.txt), so its sprites are clipped by the first window's clip: the run must
fail on table 6 and on the frame.

--ndebug runs the same program over a draw_list.c compiled without its asserts (LIBJANUS_DEBUG_RELEASE 0's build),
which must refuse and count the same: the refusing mode is no assert's. Its control leaves the refused sprites'
check out, as one written inside an assert was, and must fail on the calls refused.

    py sdk/tests/draw_list_windows/draw_list_windows.py <build>/tests/draw_list_windows [--ndebug] [--control]
        [--emulator ...]
"""

import argparse
import pathlib
import sys

# framecheck and chipcheck live in sdk/tests, the parent of this script's folder.
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent.parent))

import chipcheck
import framecheck

# Janus discs reach main() around frame 855 with the US BIOS; 1380 leaves room for the flush.
FRAMES = 1380

# VDP1 command table field names, by word index.
WORD_NAMES = ("CTRL", "LINK", "PMOD", "COLR", "SRCA", "SIZE",
	"XA", "YA", "XB", "YB", "XC", "YC", "XD", "YD", "GRDA", "RESERVED")

# The result words at RESULT_VRAM, by index.
RESULT_NAMES = ("magic", "mask", "fill", "refused", "count", "capacity")

# The calls the scene must refuse: the sprite and the line past the vertex's -1024..1023, the window whose clip ends
# outside the system clip, and the fill's last call, when the list is full (scene.h's SCENE_BAD_X, SCENE_BAD_CLIP_X
# and the fill).
REFUSED_CALLS = 4


def rgb_of(word):
	"""An RGB colour word (0BBBBBGGGGGRRRRR, the MSB set for RGB, ST-013-R3 Table 6.3, p. 98) as the png's 8-bit
	RGB, each 5-bit colour shifted up 3, as draw_list_heap.py reads it."""
	return ((word & 31) << 3, ((word >> 5) & 31) << 3, ((word >> 10) & 31) << 3)


def window_rows(scene):
	"""The windows as rows of WINDOW_FIELDS fields: the clip's corners, the local coordinates and the far limit."""
	w = scene["windows"]
	f = scene["WINDOW_FIELDS"]
	return [w[i:i + f] for i in range(0, len(w), f)]


def sprite_rows(scene):
	"""The sprites as rows of SPRITE_FIELDS fields, in the order they are added: window, corner, colour, depth."""
	s = scene["sprites"]
	f = scene["SPRITE_FIELDS"]
	return [s[i:i + f] for i in range(0, len(s), f)]


def window_sprites(scene, index, row):
	"""The window's sprites in the order their tables come: the ones inside the far limit, deepest first, equal
	depths keeping their order in the table (a stable sort on -depth, as the list's sort is)."""
	far = row[6]
	mine = [s for s in sprite_rows(scene) if s[0] == index and s[4] <= far]
	mine.sort(key=lambda s: -s[4])
	return mine


def fill_sprite(scene, index):
	"""One sprite of the fill: the corner that puts it at the frame buffer's (0, 0), at the smallest depth so it
	comes last of the window's sprites."""
	return (index, scene["FILL_X"], scene["FILL_Y"], scene["FILL_COLOR"], scene["FILL_DEPTH"])


def fill_count(scene):
	"""How many sprites the fill adds: enough to bring the list to its capacity, so the tables so far plus the
	fill plus the end table are the capacity."""
	capacity = 1 + scene["CMDT_COUNT"]
	n = 1  # the system clip's table
	for index, row in enumerate(window_rows(scene)):
		n += 2  # the window's clip and its local coordinates
		n += len(window_sprites(scene, index, row))
	return capacity - 1 - n


def sprite_table(scene, sprite):
	"""One sprite's command table: a normal sprite of the whole character, its texture at the character's address
	and its corner in local coordinates (§6.3, p. 79 and §7.4, p. 118)."""
	_, x, y, color, _ = sprite
	t = [0] * 16
	t[0] = 0x0000  # CTRL
	t[1] = 0  # LINK
	t[2] = scene["PMOD"]  # PMOD
	t[3] = 0  # COLR
	t[4] = (scene["TEXTURE_VRAM"] + color * scene["CHAR_BYTES"]) >> 3  # SRCA
	t[5] = ((scene["CHAR_WIDTH"] >> 3) << 8) | scene["CHAR_HEIGHT"]  # SIZE
	t[6] = x & 0xFFFF  # XA
	t[7] = y & 0xFFFF  # YA
	return t


def expected_tables(scene):
	"""The expected VDP1 command tables (lists of 16 ints) and a note per table, in the order the list writes
	them: the system clip, each window's clip and local coordinates and its sprites, the fill after the last
	window's, and the end table."""
	width = scene["WIDTH"]
	height = scene["HEIGHT"]
	capacity = 1 + scene["CMDT_COUNT"]
	tables = []
	notes = []

	# Table 0: the system clip, at the display's last dot.
	t = [0] * 16
	t[0] = 0x0009  # CTRL
	t[10] = width - 1  # XC
	t[11] = height - 1  # YC
	tables.append(t)
	notes.append("system clip")

	windows = window_rows(scene)
	for index, row in enumerate(windows):
		ulx, uly, lrx, lry, localx, localy, far = row

		# The window's user clip.
		t = [0] * 16
		t[0] = 0x0008  # CTRL
		t[6] = ulx  # XA
		t[7] = uly  # YA
		t[10] = lrx  # XC
		t[11] = lry  # YC
		tables.append(t)
		notes.append("window %d clip" % index)

		# The window's local coordinates.
		t = [0] * 16
		t[0] = 0x000A  # CTRL
		t[6] = localx & 0xFFFF  # XA
		t[7] = localy & 0xFFFF  # YA
		tables.append(t)
		notes.append("window %d local coordinates" % index)

		# The window's sprites, deepest first.
		for s in window_sprites(scene, index, row):
			tables.append(sprite_table(scene, s))
			notes.append("window %d sprite at (%d, %d), depth %d" % (index, s[1], s[2], s[4]))

		if index == len(windows) - 1:
			# The fill: sprites until the list refuses them, after the last window's sprites.
			for _ in range(fill_count(scene)):
				tables.append(sprite_table(scene, fill_sprite(scene, index)))
				notes.append("fill sprite")

	# The end table.
	t = [0] * 16
	t[0] = 0x8000  # CTRL
	tables.append(t)
	notes.append("end")

	assert len(tables) == capacity, "expected_tables: %d tables, the list holds %d" % (len(tables), capacity)
	return tables, notes


def expected_frame(scene):
	"""The frame the disc must leave: a HEIGHT x WIDTH grid of (r, g, b) tuples, the back colour everywhere and
	each sprite's dots over it, in the order their tables come."""
	width = scene["WIDTH"]
	height = scene["HEIGHT"]
	back = rgb_of(scene["BACK_COLOR"])
	frame = [[back] * width for _ in range(height)]
	colors = scene["colors"]
	cw = scene["CHAR_WIDTH"]
	ch = scene["CHAR_HEIGHT"]
	windows = window_rows(scene)

	for index, row in enumerate(windows):
		ulx, uly, lrx, lry, localx, localy, far = row
		sprites = window_sprites(scene, index, row)
		if index == len(windows) - 1:
			sprites = sprites + [fill_sprite(scene, index)] * fill_count(scene)
		for s in sprites:
			rgb = rgb_of(colors[s[3]])
			for dy in range(ch):
				for dx in range(cw):
					px = s[1] + localx + dx
					py = s[2] + localy + dy
					# Inside the window's clip and inside the screen.
					if ulx <= px <= lrx and uly <= py <= lry and 0 <= px < width and 0 <= py < height:
						frame[py][px] = rgb
	return frame


def expected_results(scene, fill):
	"""The six result words: the magic, the calls' returns as bits (bit n the n-th call), the fill's sprites
	added, the calls refused, the tables in the list and its capacity."""
	windows = window_rows(scene)
	sprites = sprite_rows(scene)
	mask = 0
	bit = 0

	def call(taken):
		nonlocal bit, mask
		if taken:
			mask |= 1 << bit
		bit += 1

	for index, row in enumerate(windows):
		call(True)  # the window's opening
		for s in sprites:
			if s[0] == index:
				call(s[4] <= row[6])  # the sprite, refused when it is past the far limit
		if index != len(windows) - 1:
			call(False)  # the sprite past the vertex's range
			call(False)  # the line past it
			call(False)  # the window outside the system clip

	capacity = 1 + scene["CMDT_COUNT"]
	return [scene["RESULT_MAGIC"], mask, fill, REFUSED_CALLS, capacity - 1, capacity]


def check_tables(name, vram, expected):
	"""Check each expected table's words against vram; print ok or FAIL lines. Returns FAIL lines."""
	fail_lines = []
	for i, exp_table in enumerate(expected):
		table_ok = True
		for w, exp_word in enumerate(exp_table):
			off = i * 0x20 + 2 * w
			got = int.from_bytes(vram[off:off + 2], "big")
			if got != exp_word:
				line = "FAIL %s: table %d %s: got 0x%04X, expected 0x%04X" % (
					name, i, WORD_NAMES[w], got, exp_word)
				print(line)
				fail_lines.append(line)
				table_ok = False
		if table_ok:
			print("ok   %s: table %d" % (name, i))
	return fail_lines


def check_frame(name, png, frame, width, height):
	"""Check the png against the expected frame; one FAIL line per differing colour pair region. Returns FAIL
	lines."""
	try:
		w, h, rgba = framecheck.read_rgba(str(png))
	except Exception as e:
		line = "FAIL %s: frame: could not read %s: %s" % (name, png, e)
		print(line)
		return [line]

	if (w, h) != (width, height):
		line = "FAIL %s: frame: the png is %dx%d, expected %dx%d" % (name, w, h, width, height)
		print(line)
		return [line]

	count = 0
	first = None
	min_x = min_y = max_x = max_y = 0
	for y in range(height):
		for x in range(width):
			idx = (y * w + x) * 4
			got = (rgba[idx], rgba[idx + 1], rgba[idx + 2])
			exp = frame[y][x]
			if got == exp:
				continue
			count += 1
			if first is None:
				first = (x, y, got, exp)
				min_x = max_x = x
				min_y = max_y = y
			else:
				min_x = min(min_x, x)
				max_x = max(max_x, x)
				max_y = max(max_y, y)

	if count:
		fx, fy, got, exp = first
		line = "FAIL %s: frame: %d dots differ, from (%d, %d) to (%d, %d), first at (%d, %d): got (%d, %d, %d), expected (%d, %d, %d)" % (
			name, count, min_x, min_y, max_x, max_y, fx, fy, got[0], got[1], got[2], exp[0], exp[1], exp[2])
		print(line)
		return [line]

	print("ok   %s: frame" % name)
	return []


def check_results(name, vram, scene, fill):
	"""Check the six result words at RESULT_VRAM against the expected ones. Returns FAIL lines."""
	fail_lines = []
	expected = expected_results(scene, fill)
	got_words = []
	for i in range(len(RESULT_NAMES)):
		off = scene["RESULT_VRAM"] + 2 * i
		got_words.append(int.from_bytes(vram[off:off + 2], "big"))

	results_ok = True
	for i, result_name in enumerate(RESULT_NAMES):
		if got_words[i] != expected[i]:
			line = "FAIL %s: result %s: got 0x%04X, expected 0x%04X" % (
				name, result_name, got_words[i], expected[i])
			print(line)
			fail_lines.append(line)
			results_ok = False
	if results_ok:
		print("ok   %s: results" % name)
	return fail_lines


def main(argv=None):
	parser = argparse.ArgumentParser(description="The draw_list windows test (#572).")
	parser.add_argument("build", nargs="?", default=None, help="the folder with the discs")
	parser.add_argument("--scene-h", default=None, help="scene.h path (default: beside the script)")
	parser.add_argument("--control", action="store_true", help="run the control disc")
	parser.add_argument("--ndebug", action="store_true", help="run the disc whose draw_list.c has no asserts")
	parser.add_argument("--out", default=None, help="output directory (default: <build>/draw_list_windows_out)")
	parser.add_argument("--list", action="store_true", help="list the expected tables and exit")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args(argv)

	here = pathlib.Path(__file__).resolve().parent
	scene_path = pathlib.Path(args.scene_h) if args.scene_h else here / "scene.h"
	scene = chipcheck.read_scene(str(scene_path))

	if args.list:
		tables, notes = expected_tables(scene)
		assert len(notes) == len(tables), "expected_tables: a note per table"
		for i, table in enumerate(tables):
			words = " ".join("%04X" % w for w in table)
			print("table %d: %s" % (i, words))
		return 0

	if args.build is None:
		parser.error("build is required unless --list")

	build = pathlib.Path(args.build)
	disc = "draw_list_windows" + ("_ndebug" if args.ndebug else "") + ("_control" if args.control else "")
	out_dir = pathlib.Path(args.out) if args.out else build / "draw_list_windows_out"
	out_dir.mkdir(parents=True, exist_ok=True)

	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(str(e), file=sys.stderr)
		return 2

	cue = build / (disc + ".cue")
	png = out_dir / (disc + ".png")
	dump = out_dir / ("dump_" + disc)

	code, stdout_lines, stderr = framecheck.run_emulator(run, str(cue), FRAMES, str(png), dump_dir=str(dump))
	if code != 0:
		print(stderr, file=sys.stderr)
		return 2

	vram_path = dump / "vdp1-vram.bin"
	if not vram_path.exists():
		print("draw_list_windows: FAIL: %s not found" % vram_path)
		return 1
	vram = vram_path.read_bytes()

	fail_lines = []

	tables, notes = expected_tables(scene)
	fail_lines.extend(check_tables(disc, vram, tables))

	frame = expected_frame(scene)
	fail_lines.extend(check_frame(disc, png, frame, scene["WIDTH"], scene["HEIGHT"]))

	fail_lines.extend(check_results(disc, vram, scene, fill_count(scene)))

	if args.control:
		if args.ndebug:
			# The sprites refused, not counted.
			if not any("result refused" in line for line in fail_lines):
				print("draw_list_windows: CONTROL: no FAIL line names the calls refused")
				return 1
			print("draw_list_windows: control failed as it must")
			return 0
		# The control disc leaves window 1's clip wrong, so it must fail on that table and on the frame.
		if not fail_lines:
			print("draw_list_windows: CONTROL: no failures, expected failures")
			return 1
		if not any("table 6 " in line for line in fail_lines) or not any("frame:" in line for line in fail_lines):
			print("draw_list_windows: CONTROL: no FAIL line names table 6 and frame:")
			return 1
		print("draw_list_windows: control failed as it must")
		return 0

	if fail_lines:
		print("draw_list_windows: %d FAIL lines" % len(fail_lines))
		return 1
	print("draw_list_windows: passed")
	return 0


if __name__ == "__main__":
	sys.exit(main())
