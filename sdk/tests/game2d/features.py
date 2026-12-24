#!/usr/bin/env python3
"""
Name:         features.py
Description:  Checks what libgame2d has besides its primitives (#46): the tile maps, cameras and animations
              (world.c), the scenes, actions and collisions (logic.c), the layers under it beside it (mixed.c), and
              the music beside the sounds (music.c), and the text at the screen's edges (text_edges.c, #373).
Version:      0.3.0
Created:      30-11-2026
Modified:     24-12-2026 (0.3.0: the text with a font drawn from a cache, #1009),
              16-12-2026 (0.2.1: frames counted from power on with the console drive's boot, #832),
              30-11-2026
Author:       Sebastian Toyos

Nothing expected here comes from a run:

world   every dot of the frame, from drawScene's calls (reference.py) and the pictures the maps were made of: a map
        shows its picture over and over, and the camera ends where the program's constants leave it, two pages of
        tiles on.
logic   the whole screen again. The scenes' order is the one game2d.h gives; the actions' counts come from the
        input this script feeds, frame by frame; each collision is worked out from the dots the two things have (the
        two circles', from their centres' distance, as game2d.h says).
mixed   every dot again: liblayer2d's shapes go under, between and over the library's by their depth, and a colour
        offset in the VDP2's registers shows with no vdp2_sync of the program's.
music   the SCSP's keys (the native's --scsp-keys): the song keys on its own slots only, the last ones, as many as
        the voices satasset gave it; the sound keys on slot 0, once; and nothing keys on after the music stops, though
        it did before. The screen is green for the frames isSoundPlaying counts. Native only.
text    every dot, A up and A down (the parts past -1024..1023), and the commands each part of drawScene adds, which
        the program shows as bars: one for each glyph with a dot of its box on the screen (game2d.h), counted from the
        same calls by reference.py. An assert's message on the screen is named. text_cache is the same with the font
        with widths drawn from a cache of the characters on the screen (loadFontCache): not one dot or command changes.

The control discs change one value of the program, and the check must fail on them.

    py sdk/tests/game2d/features.py <build of the sdk>/tests/game2d [--only world|logic|mixed|music|text|text_cache]...
        [the emulator's options, framecheck.py's]
"""

import argparse
import itertools
import json
import pathlib
import re
import shutil
import sys

HERE = pathlib.Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import reference
import chipcheck
import framecheck

SAMPLES = pathlib.Path(reference.SDK) / "samples"
TILES = SAMPLES / "tiles"
# The sheet's frames (CMakeLists.txt).
FRAME_WIDTH, FRAME_HEIGHT = 12, 10

# The programs start near frame 855 on the native (BIOS 1.01a (U)); by these frames they have settled.
WORLD_FRAMES = 1480
LOGIC_FRAMES = 1180
MIXED_FRAMES = 1080
MUSIC_FRAMES = 1480

# A pad's data bytes, 0 pressed (ST-169, Table 3.10): the first has Right, Left, Down, Up, Start, A, C and B from bit
# 7 down.
PAD_NONE = 0xFF
START, A, C, B = 0x08, 0x04, 0x02, 0x01

SLOTS = 32

# text_edges.c: the font with widths of the text test (the primitives sample's), and the frame A goes down at.
LETTERS = pathlib.Path(reference.TESTS) / "text"
LETTERS_WIDTH, LETTERS_HEIGHT = 8, 16
TEXT_FRAMES = 1180
TEXT_PRESS = 1060
# map_load.c's discs stop on the frame of the load, long before this one.
LOAD_FRAMES = 1180
# What its control's far map, a dot to the right, moves.
LOAD_CONTROL = "FAIL frame: 12234 dots differ, from (0, 0) to (319, 223)"
# What Janus's _assert writes first (libc/exit/assert.c).
ASSERTION = "Assertion"

# game2d.h's isSoundPlaying: a frame is 1/60 of a second, and its slot is free up to 5 frames after the sound's end.
FRAMES_SECOND = 60
FRAMES_LATE_MAX = 5


class Stopped(Exception):
	"""A disc that ended on an assert: its message."""


def run_disc(run, folder, disc, frames, steps=None, extra=(), name="frame"):
	"""Runs a disc; its out folder, with <name>.png and the chips' memories in <name>.dump. What an earlier run left
	there is deleted first, so a run that writes nothing can't be judged by it (#374). Raises RuntimeError when the
	emulator fails, and Stopped when the program stopped on an assert."""
	out = folder / (disc + ".check")
	out.mkdir(exist_ok=True)
	png, dump = out / (name + ".png"), out / (name + ".dump")
	outputs = [out / e for e in extra if e.startswith("out.")]
	for old in [png] + outputs:
		old.unlink(missing_ok=True)
	shutil.rmtree(dump, ignore_errors=True)
	path = None
	if steps is not None:
		path = out / (name + ".json")
		path.write_text(json.dumps(steps))
	code, lines, stderr = framecheck.run_emulator(run, folder / (disc + ".cue"), frames, png, path, dump,
		[str(out / e) if e.startswith("out.") else e for e in extra])
	if code != 0:
		raise RuntimeError("the emulator ended with %d: %s %s" % (code, " ".join(lines), stderr.strip()))
	if not png.is_file() or not (dump / "vdp2-vram.bin").is_file():
		raise RuntimeError("the emulator wrote no frame or no dump")
	message = stopped(dump)
	if message:
		raise Stopped("stopped by \"%s\"" % message)
	return out


def stopped(dump):
	"""The assert's message on dbgio's page (libc/exit/assert.c), from VDP2 VRAM (chipcheck.py), or None."""
	text = " ".join(line.strip() for line in chipcheck.dbgio_text((dump / "vdp2-vram.bin").read_bytes()))
	return " ".join(text.split()) if ASSERTION in text else None


def world(run, folder, disc):
	out = run_disc(run, folder, disc, WORLD_FRAMES)
	program = HERE / "world.c"
	constants, _ = reference.read_program(program, "drawScene")
	number = {name: int(value) for name, value in constants.items() if value.isdigit()}
	camera = (number["CAMERA_FRAMES"] * number["CAMERA_STEP_X"], number["CAMERA_FRAMES"] * number["CAMERA_STEP_Y"])

	# The animations of the program: three frames of 8 ticks over and over, and three of 5 once.
	walk = number["WALK_UPDATES"] % (3 * 8) // 8
	once = 2

	far = reference.read_picture(TILES / "plane.png")
	near = reference.read_picture(TILES / "big.png")
	front = reference.read_picture(TILES / "plane.png")
	screen = reference.Screen(reference.read_font(), (far, near), (front,))
	reference.run(program, screen, {
		"_far": far, "_near": near, "_front": front,
		"_camera": camera, "_far_camera": (camera[0] // 2, camera[1] // 2),
		"_ship": reference.read_sheet(TILES / "sheet.png", FRAME_WIDTH, FRAME_HEIGHT),
		"_walk_frame": walk, "_once_frame": once,
	})
	return reference.compare(screen, *framecheck.read_rgba(out / "frame.png"))


def read_table(text, name, fields):
	m = re.search(r"static const int %s\[\] = \{([^}]*)\};" % name, text)
	values = [int(v) for v in re.findall(r"-?\d+", m.group(1))]
	if len(values) % fields:
		raise ValueError("%s isn't whole rows of %d" % (name, fields))
	return [values[i:i + fields] for i in range(0, len(values), fields)]


def rectangle_dots(x, y, width, height):
	return {(i, j) for i in range(x, x + width) for j in range(y, y + height)}


def circle_dots(x, y, radius):
	return {(x + i, y + j) for i in range(-radius, radius + 1) for j in range(-radius, radius + 1)
		if i * i + j * j <= radius * radius + radius}


# logic.c's input: the buttons each pad has down from a frame on. Player 1's action is A or B, which overlap, so the
# first three changes are one press; player 2's is C. Each one lasts a few fields, more than a frame of the game, and
# at the end player 1's is down.
LOGIC_STEPS = ((1060, 0, 0), (1080, A, 0), (1090, A | B, C), (1095, A | B, 0), (1100, B, 0), (1110, 0, C),
	(1120, A | C, C), (1125, C, 0), (1140, B, 0))


def logic_counts():
	"""(pressed, released, down at the end) of player 1's action, and player 2's presses."""
	held = []
	for frame in range(LOGIC_FRAMES):
		pads = (0, 0)
		for start, first, second in LOGIC_STEPS:
			if frame >= start:
				pads = (first, second)
		held.append((bool(pads[0] & (A | B)), bool(pads[1] & C)))
	pairs = list(zip(held, held[1:]))
	return (sum(1 for a, b in pairs if b[0] and not a[0]), sum(1 for a, b in pairs if a[0] and not b[0]),
		held[-1][0]), sum(1 for a, b in pairs if b[1] and not a[1])


def logic(run, folder, disc):
	steps = [{"frame": frame, "set": {"peripheral1": "pad", "pad1a": PAD_NONE & ~first, "pad1b": PAD_NONE,
		"peripheral2": "pad", "pad2a": PAD_NONE & ~second, "pad2b": PAD_NONE}}
		for frame, first, second in LOGIC_STEPS]
	out = run_disc(run, folder, disc, LOGIC_FRAMES, steps)
	text = (HERE / "logic.c").read_text(encoding="utf-8")
	number = {m.group(1): int(m.group(2)) for m in re.finditer(r"^#define\s+(\w+)\s+(\d+)\s*$", text, re.M)}

	screen = reference.Screen(reference.read_font())
	white = reference.COLORS["COLOR_WHITE"]
	counts, second = logic_counts()
	# Each scene in turn, its leave before the next one's enter. The second asks for the third from its enter, so it
	# has no frame; of the first's two calls the last one counts.
	lines = ["1in 1out 2in 2out 3in", "frames %d" % number["SCENE_FRAMES"], "first %d %d %d" % counts,
		"second %d 0" % second, "tiles right"]
	for i, line in enumerate(lines):
		screen.drawText(line, number["LOG_X"], number["LOG_Y"] + i * number["LOG_STEP"], white)

	results = [
		[bool(rectangle_dots(*f[:4]) & rectangle_dots(*f[4:]))
			for f in read_table(text, "rectangles", number["RECTANGLES_FIELDS"])],
		[(f[3] - f[0]) ** 2 + (f[4] - f[1]) ** 2 < (f[2] + f[5] + 1) ** 2
			for f in read_table(text, "circles", number["CIRCLES_FIELDS"])],
		[bool(circle_dots(*f[:3]) & rectangle_dots(*f[3:]))
			for f in read_table(text, "mixed", number["MIXED_FIELDS"])],
		[tuple(f[:2]) in rectangle_dots(*f[2:])
			for f in read_table(text, "points", number["POINTS_FIELDS"])],
	]
	for row in results:
		if all(row) or not any(row):
			raise ValueError("a table of collisions with one answer only: it would prove nothing")
	for j, row in enumerate(results):
		for i, value in enumerate(row):
			screen.drawRectangle(number["CELL_X"] + i * number["CELL_STEP"], number["CELL_Y"] + j * number["CELL_STEP"],
				number["CELL_SIDE"], number["CELL_SIDE"], reference.COLORS["COLOR_GREEN" if value else "COLOR_RED"])
	return reference.compare(screen, *framecheck.read_rgba(out / "frame.png"))


def mixed(run, folder, disc):
	out = run_disc(run, folder, disc, MIXED_FRAMES)
	screen, color = reference.Screen(reference.read_font()), reference.COLORS
	# The background's (16, 8, 4) with mixed.c's offset, 64 of 255 a channel: 8 of 31 more red and 8 less green.
	screen.clearBackground((24, 0, 4))
	# Every rectangle in the order the depths give, whoever draws it.
	for x, y, width, height, name in (
			(10, 10, 60, 60, "COLOR_GREEN"),
			(20, 20, 40, 40, "COLOR_RED"), (100, 20, 40, 40, "COLOR_RED"), (120, 30, 40, 20, "COLOR_BLUE"),
			(110, 36, 60, 6, "COLOR_WHITE"), (200, 30, 40, 20, "COLOR_RED"),
			(180, 20, 40, 40, "COLOR_YELLOW")):
		screen.drawRectangle(x, y, width, height, color[name])
	return reference.compare(screen, *framecheck.read_rgba(out / "frame.png"))


def text(run, folder, disc):
	"""text_edges.c, twice: A up draws the parts inside -1024..1023, A down all of them. Its frame and its bars, the
	commands of each part: a glyph with a dot of its box on the screen takes one, and no other (game2d.h)."""
	program = HERE / "text_edges.c"
	constants, _ = reference.read_program(program, "drawScene")
	number = {name: int(value) for name, value in constants.items() if re.fullmatch(r"-?\d+", value)}
	letters = reference.read_letters(LETTERS / "font.png", LETTERS / "font.txt", LETTERS_WIDTH, LETTERS_HEIGHT,
		number["LETTERS_SPACING"])
	# The strings main builds.
	names = {"_letters": letters, "_right": "R" * number["RIGHT_CHARS"] + "\nBACK", "_left": "L" * number["LEFT_CHARS"],
		"_turn": "W" * number["TURN_CHARS"], "_down": "T\n" * number["DOWN_LINES"], "_up": "H\n" * number["UP_LINES"],
		"_wide": "Mi" * number["WIDE_PAIRS"]}
	fails = []
	for pressed in (False, True):
		name = "pressed" if pressed else "still"
		steps = [{"frame": TEXT_PRESS, "set": {"peripheral1": "pad", "pad1a": PAD_NONE & ~(A if pressed else 0),
			"pad1b": PAD_NONE}}]
		screen = reference.Screen(reference.read_font())
		reference.run(program, screen, names, ("BUTTON_A",) if pressed else ())
		for i, count in enumerate(screen.counts):
			screen.drawRectangle(number["COUNT_X"], number["COUNT_Y"] + i * number["COUNT_STEP"], count, 1,
				reference.COLORS["COLOR_WHITE"])
		try:
			out = run_disc(run, folder, disc, TEXT_FRAMES, steps, name=name)
			lines = reference.compare(screen, *framecheck.read_rgba(out / (name + ".png")))
		except (RuntimeError, Stopped) as e:
			lines = ["FAIL text: %s" % e]
		if not lines:
			print("ok   text, A %s: %d parts, %s commands" % ("down" if pressed else "up", len(screen.counts),
				" ".join(str(c) for c in screen.counts)))
		fails += ["%s (A %s)" % (line, "down" if pressed else "up") for line in lines]
	return fails


def load(run, folder, disc):
	"""map_load.c's frame of the load (#374): drawBefore's calls, the load, then drawAfter's. The map drawn before the
	load stays where it was drawn, and the new one goes over it; after unloadTileMaps (_unload) only the new one is
	shown."""
	program = HERE / "map_load.c"
	far = reference.read_picture(TILES / "plane.png")
	near = reference.read_picture(TILES / "big.png")
	names = {"_far": far, "_near": near}
	screen = reference.Screen(reference.read_font(), (far, near))
	reference.run(program, screen, names, function="drawBefore")
	if disc.endswith("_unload"):
		screen.maps = [m for m in screen.maps if m[0] is not far]
	reference.run(program, screen, names, function="drawAfter")
	out = run_disc(run, folder, disc, LOAD_FRAMES)
	return reference.compare(screen, *framecheck.read_rgba(out / "frame.png"))


def music(run, folder, disc):
	if run.kind != "native":
		print("the music isn't checked: --scsp-keys is the native's")
		return []
	sound_at, stop_at, stopped = 1180, 1280, 1285
	steps = [{"frame": frame, "set": {"peripheral1": "pad", "pad1a": PAD_NONE & ~buttons, "pad1b": PAD_NONE}}
		for frame, buttons in ((1060, 0), (sound_at, A), (stop_at, START))]
	out = run_disc(run, folder, disc, MUSIC_FRAMES, steps,
		("--scsp-keys", "out.keys", "--frame-hashes", "out.hashes"))

	# The song's voices and the sound's length, as satasset wrote them for the disc.
	headers = {path.name: path.read_text() for path in folder.glob("**/*.h")
		if path.name in ("song.h", "beep.h") and disc in str(path)}
	define = lambda name, key: int(re.search(r"#define %s (-?\d+)" % key, headers[name]).group(1))
	first = SLOTS - define("song.h", "SONG_VOICES")
	length = define("beep.h", "BEEP_SAMPLES") * FRAMES_SECOND / define("beep.h", "BEEP_RATE")

	# The BIOS's own sounds come before the program's driver starts: the first key on of the song's slots.
	keys = [line.split() for line in (out / "out.keys").read_text().splitlines()]
	on = [(int(k[0]), int(k[3])) for k in keys if k[2] == "on" and int(k[0]) >= 870]
	fails = []
	songs = [(frame, slot) for frame, slot in on if slot >= first]
	others = [(frame, slot) for frame, slot in on if slot < first]
	if not songs or min(slot for _, slot in songs) != first:
		fails.append("FAIL music: the song keys on slots %s, expected from %d on" %
			(sorted({slot for _, slot in songs}), first))
	if len(others) != 1 or others[0][1] != 0 or not sound_at <= others[0][0] <= sound_at + 5:
		fails.append("FAIL music: the sound's key ons, as (frame, slot), are %s; expected one on slot 0, at frame %d" %
			(others, sound_at))
	before = sum(1 for frame, _ in songs if stop_at - 100 <= frame < stop_at)
	after = sum(1 for frame, _ in songs if frame >= stopped)
	if not before or after:
		fails.append("FAIL music: %d key ons in the 100 frames before the stop and %d after, expected some and none" %
			(before, after))

	# The game's frames with a green screen: each one has another picture than the one before (music.c), so a run
	# of the same one is a frame, whatever fields it takes.
	greens = {}
	for color in ("COLOR_GREEN", "COLOR_BLUE"):
		for width in (1, 2):
			screen = reference.Screen([])
			screen.clearBackground(reference.COLORS[color])
			screen.drawRectangle(0, 0, width, 1, reference.COLORS["COLOR_RED"])
			greens[reference.frame_hash(screen)] = color == "COLOR_GREEN"
	shown = [value for frame, value in reference.read_hashes(out / "out.hashes") if frame >= sound_at - 50]
	if any(value not in greens for value in shown):
		fails.append("FAIL music: the screen showed %s, expected only %s" % (sorted(set(shown)), sorted(greens)))
	else:
		runs = [value for value, _ in itertools.groupby(shown)]
		green = sum(greens[value] for value in runs)
		if not length <= green <= length + FRAMES_LATE_MAX:
			fails.append("FAIL music: %d green frames, expected %.2f to %.2f" %
				(green, length, length + FRAMES_LATE_MAX))
	if not fails:
		print("ok   music: %d key ons on slots %d to %d, %d in the 100 frames before the stop and none after; the "
			"sound on slot 0, playing for %d frames (it lasts %.2f); %.2f fields a frame" %
			(len(songs), first, max(slot for _, slot in songs), before, green, length, len(shown) / len(runs)))
	return fails


# Each check: its function, its disc, and its control disc with the text a FAIL line of it must have (#374), or None.
# The text names what the control's one change moves, so a control that fails for another reason, an assert or a
# disc that doesn't start, makes the script fail too.
CHECKS = {
	"world": (world, "game2d_world", ("game2d_world_control", "FAIL frame: 22187 dots differ, from (0, 0) to (319, 223)")),
	"logic": (logic, "game2d_logic", ("game2d_logic_control", "FAIL frame: 27 dots differ, from (57, 32) to (94, 38)")),
	"mixed": (mixed, "game2d_mixed", ("game2d_mixed_control", "FAIL frame: 1600 dots differ, from (20, 20) to (59, 59)")),
	"music": (music, "game2d_music", None),
	"text": (text, "game2d_text", ("game2d_text_control",
		"FAIL frame: 154 dots differ, from (41, 100) to (96, 106); the first, (41, 100), is (2, 4, 8), expected (0, 31, 0) "
		"(A up)")),
	"text_cache": (text, "game2d_text_cache", None),
	"load": (load, "game2d_load", ("game2d_load_control", LOAD_CONTROL)),
	"load_enter": (load, "game2d_load_enter", None),
	"load_unload": (load, "game2d_load_unload", None),
}


def attempt(check, run, folder, disc):
	"""A check's FAIL lines, with a run the emulator ended on, an assert or a missing output among them."""
	try:
		return check(run, folder, disc)
	except (RuntimeError, Stopped, OSError) as e:
		return ["FAIL %s" % e]


def main(argv):
	parser = argparse.ArgumentParser(description="Check libgame2d's maps, scenes, actions, collisions, music and text.")
	parser.add_argument("folder", help="the build's folder with the discs (tests/game2d)")
	parser.add_argument("--only", action="append", choices=sorted(CHECKS), help="one check (default: all)")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args(argv)
	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		sys.stderr.write("features: %s\n" % e)
		return 2
	print("emulator: %s" % run)

	folder = pathlib.Path(args.folder).resolve()
	failed = False
	for name in args.only or CHECKS:
		check, disc, control = CHECKS[name]
		fails = attempt(check, run, folder, disc)
		for line in fails:
			print("%s (%s)" % (line, disc))
		print("%s %s" % ("FAIL" if fails else "ok  ", name))
		failed = failed or bool(fails)
		if control:
			disc, expected = control
			fails = attempt(check, run, folder, disc)
			named = [line for line in fails if expected in line]
			if named:
				print("ok   %s's control fails as it must: %s" % (name, named[0]))
			else:
				print("FAIL %s's control: no FAIL line has \"%s\"%s" % (name, expected,
					(": " + " | ".join(fails)) if fails else "; it passes"))
				failed = True
	print("features: %s" % ("failed" if failed else "passed"))
	return 1 if failed else 0


if __name__ == "__main__":
	sys.exit(main(sys.argv[1:]))
