#!/usr/bin/env python3
"""
Name:         meter.py
Description:  Checks libmeter beside libgame2d (#406) from meter.c's discs: each order of the meter and a fourth
              256-colour palette or a fourth tile map stops on the assert that names it, and the meter shown beside
              three of each runs with neither one's colours changed, read from colour RAM and the frame. On the code
              before #406 the first two run on, with the meter's colours in the fourth palette: they are the control.
Version:      0.1.1
Created:      01-12-2026
Modified:     16-12-2026 (0.1.1: frames counted from power on with the console drive's boot, #832),
              01-12-2026
Author:       Sebastian Toyos

An assert leaves its message on dbgio's page (libc/exit/assert.c), which is read from VDP2 VRAM (chipcheck.py).

    py sdk/tests/game2d/meter.py <build of the sdk>/tests/game2d [--only CASE]... [--jobs N]
        [the emulator's options, framecheck.py's]
"""

import argparse
import concurrent.futures
import pathlib
import shutil
import struct
import sys

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[1]))
import chipcheck
import framecheck

# Each case and what its assert says (libgame2d's sprite.c and frame.c, dbgio's devices/vdp2.c, liblayer2d's
# plane_banks.c), or None for the one that must run.
CASES = {
	"meter_sprites": "loadSprite: a fourth palette of 256 colours, whose entries 2032 to 2047 are dbgio's colours "
		"(the meter's text)",
	"sprites_meter": "endFrame: dbgio's text (the meter's) started, and its colours are the fourth 256-colour "
		"palette's entries 2032 to 2047",
	"maps_meter": "dbgio: NBG3 is one of the program's screens, and dbgio's text needs it",
	"meter_maps": "plane_banks: NBG3 is asked for, and it is dbgio's while dbgio is started",
	"shown": None,
}
# What Janus's _assert writes first (libc/exit/assert.c).
ASSERTION = "Assertion"
# SDK discs leave the BIOS near frame 855, and the meter's start takes more than a field.
FRAMES = 1580

# meter.c's sprites: palettes of 256 entries from colour RAM's entry 1024 (game2d.h's loadSprite), three of them
# beside the meter, square k at (SQUARE_X + k * SQUARE_STEP, SQUARE_Y), every dot SQUARE_CODE.
SPRITES_FIRST = 1024
PALETTE_SIZE = 256
PALETTES_SHOWN = 3
SQUARE_X = 32
SQUARE_STEP = 48
SQUARE_Y = 176
SQUARE_HALF = 8
SQUARE_CODE = 200
# dbgio's colours (dbgio.h): the meter's text.
DBGIO_FIRST = 2032
DBGIO_COUNT = 16
# Colour RAM mode 1: 2048 words.
CRAM_ENTRIES = 2048
# The meter's text: PERF_METER_COLUMNS characters from dbgio's column 3 (perf_meter.c's SCREEN_COLUMN), its first rows
# at the top; 8 x 8 dots a character.
TEXT_X = 16
TEXT_COLUMNS = 34
TEXT_ROWS = 8
GLYPH = 8
# The dots of the text's box that aren't black, at least: its labels alone have more.
TEXT_DOTS_MIN = 200
CHANNEL_SHIFT = 3


def palette_word(k, i):
	"""meter.c's PALETTE_WORD: COLOR_RGB(r, g, b), red in bits 4-0, green 9-5, blue 14-10, and the MSB."""
	return 0x8000 | ((k * 8) << 10) | (((i >> 3) & 31) << 5) | ((i + 8 * k) & 31)


def squeeze(text):
	"""Without blanks: the message wraps at the screen's width."""
	return "".join(text.split())


def run_disc(run, folder, disc):
	"""Runs a disc; (the assert's text or "", colour RAM's words, the frame, an error). What an earlier run left is
	deleted first, so a run that writes nothing is an error, not the old run's result (#374)."""
	cue, out = folder / (disc + ".cue"), folder / (disc + ".check")
	out.mkdir(exist_ok=True)
	(out / "frame.png").unlink(missing_ok=True)
	shutil.rmtree(out / "dump", ignore_errors=True)
	code, lines, stderr = framecheck.run_emulator(run, cue, FRAMES, out / "frame.png", None, out / "dump")
	if code != 0:
		return "", None, None, "the emulator ended with %d: %s %s" % (code, " ".join(lines), stderr)
	files = [out / "frame.png", out / "dump" / "vdp2-vram.bin", out / "dump" / "cram.bin"]
	if not all(path.is_file() for path in files):
		return "", None, None, "the emulator wrote no frame or no dump"
	page = chipcheck.dbgio_text(files[1].read_bytes())
	text = "".join(squeeze(line) for line in page)
	cram = struct.unpack_from(">%dH" % CRAM_ENTRIES, files[2].read_bytes())
	return text if ASSERTION in text else "", cram, framecheck.read_rgba(files[0]), None


def check_shown(cram, frame):
	"""The checks of the case that runs: a list of failures."""
	failures = []
	for k in range(PALETTES_SHOWN):
		for i in range(PALETTE_SIZE):
			entry = SPRITES_FIRST + k * PALETTE_SIZE + i
			if cram[entry] != palette_word(k, i):
				failures.append("colour RAM entry %d is %04X, palette %d's %04X" % (entry, cram[entry],
					k, palette_word(k, i)))
				break
	if not any(cram[DBGIO_FIRST:DBGIO_FIRST + DBGIO_COUNT]):
		failures.append("colour RAM entries %d to %d are all 0: no meter colours" % (DBGIO_FIRST,
			DBGIO_FIRST + DBGIO_COUNT - 1))
	w, h, rgba = frame
	for k in range(PALETTES_SHOWN):
		x, y = SQUARE_X + k * SQUARE_STEP + SQUARE_HALF, SQUARE_Y + SQUARE_HALF
		at = (y * w + x) * 4
		seen = tuple(v >> CHANNEL_SHIFT for v in rgba[at:at + 3])
		word = palette_word(k, SQUARE_CODE)
		wanted = (word & 31, (word >> 5) & 31, (word >> 10) & 31)
		if seen != wanted:
			failures.append("square %d at (%d, %d) is %s, palette %d's %s" % (k, x, y, seen, k, wanted))
	lit = 0
	for y in range(TEXT_ROWS * GLYPH):
		for x in range(TEXT_X, TEXT_X + TEXT_COLUMNS * GLYPH):
			at = (y * w + x) * 4
			if any(rgba[at:at + 3]):
				lit += 1
	if lit < TEXT_DOTS_MIN:
		failures.append("the meter's text has %d dots that aren't black, expected %d or more" % (lit, TEXT_DOTS_MIN))
	return failures


def main(argv):
	parser = argparse.ArgumentParser(description="Check libmeter beside libgame2d.")
	parser.add_argument("folder", help="the build's folder with the discs (tests/game2d)")
	parser.add_argument("--only", action="append", choices=sorted(CASES), help="one case (default: all)")
	parser.add_argument("--jobs", type=int, default=1, help="discs run at once (default: 1)")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args(argv)
	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		sys.stderr.write("meter: %s\n" % e)
		return 2
	print("emulator: %s" % run)

	folder = pathlib.Path(args.folder).resolve()
	names = args.only or list(CASES)
	with concurrent.futures.ThreadPoolExecutor(args.jobs) as pool:
		results = dict(zip(names, pool.map(lambda name: run_disc(run, folder, "game2d_meter_" + name), names)))

	failed = False
	for name in names:
		text, cram, frame, error = results[name]
		message = CASES[name]
		if error is not None:
			print("FAIL %s: %s" % (name, error))
			failed = True
		elif message is not None:
			if squeeze(message) in text:
				print("ok   %s: stopped by \"%s\"" % (name, message))
			else:
				print("FAIL %s: expected \"%s\", the screen says \"%s\"" % (name, message, text))
				failed = True
		elif text:
			print("FAIL %s: %s" % (name, text))
			failed = True
		else:
			failures = check_shown(cram, frame)
			for failure in failures:
				print("FAIL %s: %s" % (name, failure))
			if failures:
				failed = True
			else:
				print("ok   %s: runs; the palettes, the squares and the meter's colours and text are each their own" %
					name)
	print("meter: %s" % ("failed" if failed else "passed"))
	return 1 if failed else 0


if __name__ == "__main__":
	sys.exit(main(sys.argv[1:]))
