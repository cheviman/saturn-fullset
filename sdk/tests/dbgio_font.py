"""
Name:         dbgio_font.py
Description:  The default font by its public name (#1028), on the native emulator: builds sdk/tests/dbgio_font from a
              reference build of the sdk, runs it and compares every dot of the picture with the bytes of
              libjanus/kernel/dbgio/font/default_font.c, read here from the source: the line's dots in ink and nothing
              else on the screen. The elf must hold the font's bytes once. The controls: the same comparison with one
              character of the line changed, and with the line a dot to the right, must both fail.
Version:      0.1.0
Created:      24-12-2026
Modified:     24-12-2026
Author:       Sebastian Toyos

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
TEXT = b"SAVING... don't turn off #1028 @~{}\x01\xDB\xFF"
TEXT_X = 16
TEXT_Y = 24
WIDTH, HEIGHT = 320, 224


def font_bytes(sdk):
	body = (sdk / SOURCE).read_text(encoding="utf-8").split("_default_font_cg[FONT_1BPP_CPD_SIZE]", 1)[1].split("};", 1)[0]
	data = bytes(int(v, 16) for v in re.findall(r"0x([0-9A-Fa-f]{2})\b", body))
	if len(data) != GLYPHS * SIDE:
		raise sci_project.ProjectError(f"FAIL: {SOURCE} gives {len(data)} bytes, not {GLYPHS * SIDE}")
	return data


def ink_expected(font, text, left=TEXT_X):
	"""The dots of the line, as a set of (x, y)."""
	return {(left + (n * SIDE) + x, TEXT_Y + y) for n, c in enumerate(text) for y in range(SIDE) for x in range(SIDE)
		if font[(c * SIDE) + y] & (0x80 >> x)}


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
		if seen == ink_expected(font, b"5" + TEXT[1:]) or seen == ink_expected(font, TEXT, TEXT_X + 1):
			problems.append("a control passed: the comparison sees nothing")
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
		print(f"ok: {len(TEXT)} characters, {len(want)} dots, one copy of the font, and the 2 controls fail")
	return 1 if problems else 0


if __name__ == "__main__":
	sys.exit(main())
