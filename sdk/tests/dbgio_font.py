"""
Name:         dbgio_font.py
Description:  The default font by its public name (#1028), on the native emulator: builds sdk/tests/dbgio_font from a
              reference build of the sdk, runs it and looks at every dot of the picture: its F and its L must have the
              shapes drawn below, and the whole line the bytes of libjanus/kernel/dbgio/font/default_font.c, read
              here from the source, with nothing else on the screen. The elf must hold the font's bytes once.
Version:      0.2.0
Created:      24-12-2026
Modified:     24-12-2026 (0.2.0: the letters' shapes and dbgio's own picture say which bit is the left dot)
Author:       Sebastian Toyos

Which bit of a row is the left dot can't come from the bytes: 0.1.0 read them from bit 7 in the disc and here, and passed
with every letter mirrored. It comes from outside: the shapes, and hello's expected frame (sdk/template/check), whose
text dbgio's VDP2 device drew.

The controls, which must all fail: the line with one character changed, a dot to the right, and with each row's bits
from the other end; and that last one against the shapes and against hello's frame.

    py sdk/tests/dbgio_font.py <repository's build of the sdk> [--keep FOLDER] [emulator options]
"""

import argparse
import re
import sys
from pathlib import Path

import framecheck
import sci_project

PROJECT = "dbgio_font"
# SDK discs reach their program near frame 855 with the US BIOS.
FRAMES = 960
SOURCE = Path("janus") / "libjanus" / "kernel" / "dbgio" / "font" / "default_font.c"
GLYPHS = 256
SIDE = 8
# main.c's line and where it is.
TEXT = b"FILING... don't turn off #1028 @~{}\x01\xDB\xFF"
TEXT_X = 16
TEXT_Y = 24
WIDTH, HEIGHT = 320, 224
# The letters as they are read: no mirror of an F or of an L is a letter of the font.
SHAPES = {
	"F": """
		.######.
		..#...#.
		..#.#...
		..###...
		..#.#...
		..#.....
		.###....
		........""",
	"L": """
		.###....
		..#.....
		..#.....
		..#.....
		..#.....
		..#...#.
		.######.
		........""",
}
# What dbgio's VDP2 device draws: the frame janus new's check expects of hello, and the first line of its text there.
HELLO = Path("template") / "check" / "expected.png"
HELLO_TEXT = b"Hello, world!"
HELLO_X = 104
HELLO_Y = 96


def font_bytes(sdk):
	body = (sdk / SOURCE).read_text(encoding="utf-8").split("_default_font_cg[FONT_1BPP_CPD_SIZE]", 1)[1].split("};", 1)[0]
	data = bytes(int(v, 16) for v in re.findall(r"0x([0-9A-Fa-f]{2})\b", body))
	if len(data) != GLYPHS * SIDE:
		raise sci_project.ProjectError(f"FAIL: {SOURCE} gives {len(data)} bytes, not {GLYPHS * SIDE}")
	return data


def ink_expected(font, text, left=TEXT_X, top=TEXT_Y, mirrored=False):
	"""The dots of the line, as a set of (x, y). mirrored takes each row from bit 7, for the controls."""
	return {(left + (n * SIDE) + x, top + y) for n, c in enumerate(text) for y in range(SIDE) for x in range(SIDE)
		if font[(c * SIDE) + y] & ((0x80 >> x) if mirrored else (1 << x))}


def shapes_wrong(ink):
	"""The letters of SHAPES that aren't in the line as drawn there."""
	wrong = []
	for letter, drawing in SHAPES.items():
		left = TEXT_X + (TEXT.index(letter.encode()) * SIDE)
		rows = ["".join("#" if (left + x, TEXT_Y + y) in ink else "." for x in range(SIDE)) for y in range(SIDE)]
		if rows != drawing.split():
			wrong.append(letter)
	return wrong


def hello_ink(sdk):
	"""The dots of hello's first line in its expected frame, in ink where they aren't the corner's colour."""
	w, _, rgba = framecheck.read_rgba(sdk / HELLO)
	return {(x, y) for y in range(HELLO_Y, HELLO_Y + SIDE) for x in range(w)
		if rgba[((y * w) + x) * 4:(((y * w) + x) * 4) + 3] != rgba[0:3]}


def ink_seen(path):
	w, h, rgba = framecheck.read_rgba(path)
	if (w, h) != (WIDTH, HEIGHT):
		raise sci_project.ProjectError(f"FAIL: the frame is {w}x{h}, not {WIDTH}x{HEIGHT}")
	return {(i % w, i // w) for i in range(w * h) if rgba[(i * 4) + 1] > 0x7F}


def main():
	parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
	parser.add_argument("reference", help="the repository's build of the sdk (its CMakeCache.txt)")
	parser.add_argument("--keep", metavar="FOLDER", help="build and run in this folder and keep it")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()
	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(f"dbgio_font.py: {e}")
		return 2

	base = sci_project.folder(args.keep, "janus-dbgio_font-")
	problems = []
	try:
		sdk, entries = sci_project.sdk_folder(args.reference)
		font = font_bytes(sdk)
		sci_project.build(entries, Path(__file__).resolve().parent / PROJECT, base)
		build = Path(base) / "build"
		png = Path(base) / "frame.png"
		code, lines, stderr = framecheck.run_emulator(run, build / f"{PROJECT}.cue", FRAMES, png)
		if code:
			print("\n".join(lines) + stderr)
			return 1
		seen = ink_seen(png)
		want = ink_expected(font, TEXT)
		if seen != want:
			problems.append(f"{len(want - seen)} dots of the line missing, {len(seen - want)} that aren't the line's")
		wrong = shapes_wrong(seen)
		if wrong:
			problems.append(f"not the letter's shape: {', '.join(wrong)}")
		hello = hello_ink(sdk)
		if hello != ink_expected(font, HELLO_TEXT, HELLO_X, HELLO_Y):
			problems.append("the font's bytes read from bit 0 aren't what dbgio's VDP2 device draws")
		mirrored = ink_expected(font, TEXT, mirrored=True)
		if seen in (ink_expected(font, b"5" + TEXT[1:]), ink_expected(font, TEXT, TEXT_X + 1), mirrored):
			problems.append("a control passed: the comparison sees nothing")
		if shapes_wrong(mirrored) != list(SHAPES):
			problems.append("a control passed: a mirrored letter has the shape")
		if hello == ink_expected(font, HELLO_TEXT, HELLO_X, HELLO_Y, mirrored=True):
			problems.append("a control passed: dbgio's text matches the font mirrored")
		copies = (build / f"{PROJECT}.elf").read_bytes().count(font)
		if copies != 1:
			problems.append(f"the elf holds the font {copies} times, not once")
	except sci_project.ProjectError as e:
		print(e)
		return 1
	finally:
		sci_project.remove(args.keep, base)

	for problem in problems:
		print(f"FAIL {problem}")
	if not problems:
		print(f"ok: {len(TEXT)} characters, {len(want)} dots, the shapes of "
			f"{' and '.join(SHAPES)}, dbgio's own order, one copy of the font, and the 5 controls fail")
	return 1 if problems else 0


if __name__ == "__main__":
	sys.exit(main())
