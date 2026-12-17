#!/usr/bin/env python3
"""
Name:         dbgio_colours.py
Description:  Checks the dbgio colours test (#355): dbgio's text must read its colours from the font's palette,
              whatever the colour RAM mode or the offset a plane left on NBG3. It runs the three mode discs and
              the control (with --control), reads the VDP2 registers, colour RAM and VRAM, and checks the mode,
              the offset, and each text dot's colour against the font's palette. It compares the three frames
              and checks the text's colours in the mode 1 frame. The assert discs put a plane's palette over
              dbgio's colours and must stop on the assert that says why.
Version:      0.1.1
Created:      01-12-2026
Modified:     16-12-2026 (0.1.1: frames counted from power on with the console drive's boot, #832),
              01-12-2026
Author:       Sebastian Toyos

Why it is built this way: before #355, dbgio never set NBG3's colour RAM address offset, so a plane that had
used NBG3 left its offset (CRAOFA's N3CAOS) where it was: dbgio's text then read colours from the wrong
entries. The test leaves that offset where a plane had it (SCENE_PLANE_OFFSET_BLOCK) and checks that dbgio's
text still reads the font's colours, in all three colour RAM modes. The control puts the offset back after
dbgio started, as the code before #355 did, so it must fail on the offset and the colours. The assert discs
put a plane's palette over dbgio's colour RAM entries, after or before dbgio started: dbgio must stop on its
assert, which says why. The font's palette is 16 RGB1555 words; in mode 2 the VDP2 reads 32-bit entries
(Figure 3.9, p. 44), so the expected word is the RGB888 form of the font's word. The text's cells are those
whose glyph is not 0 or 0x20; each distinct palette number among them must hold the font's colours in its
entries. The frames of the three mode discs must be identical, and the mode 1 frame must show at least one
text dot with a font colour.

    py sdk/tests/dbgio_colours/dbgio_colours.py <build>/tests/dbgio_colours [--control] [--expect-fail TEXT] [--emulator ...]
"""

import argparse
import pathlib
import re
import sys

# framecheck and chipcheck live in sdk/tests, the parent of this script's folder.
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent.parent))

import chipcheck
import framecheck

# Janus discs reach main() near frame 855; 1380 leaves room for the flush.
FRAMES = 1380

# VDP2 register offsets (ST-058-R2).
VDP2_RAMCTL = 0x0E
VDP2_CRAOFA = 0xE4
VDP2_PNCN3 = 0x36

# The assert discs' expected screen text (kernel/dbgio/devices/vdp2.c).
ASSERT_TEXT_PLANES_AFTER = "these palettes take the colour RAM of dbgio's colours"
ASSERT_TEXT_DBGIO_AFTER = "a library's palettes take the colour RAM of dbgio's colours"

# The text discs (CMakeLists.txt); the default run takes them and the assert discs.
DEFAULT_DISCS = [
	"dbgio_colours_mode0",
	"dbgio_colours_mode1",
	"dbgio_colours_mode2",
]

# The assert discs and their expected text.
ASSERT_DISCS = {
	"dbgio_colours_planes_after": ASSERT_TEXT_PLANES_AFTER,
	"dbgio_colours_dbgio_after": ASSERT_TEXT_DBGIO_AFTER,
}


def read_font_palette(path):
	"""The 16 numbers of _default_font_pal[] in default_font.c, as ints. ValueError if not 16."""
	text = pathlib.Path(path).read_text()
	match = re.search(r"static const uint16_t _default_font_pal\[\]\s*__aligned\(4\)\s*=\s*\{([^}]*)\}", text)
	if not match:
		raise ValueError("could not find _default_font_pal[] in %s" % path)
	words = re.findall(r"0x[0-9A-Fa-f]+", match.group(1))
	if len(words) != 16:
		raise ValueError("expected 16 words in _default_font_pal[], got %d" % len(words))
	return [int(w, 16) for w in words]


def rgb888(c):
	"""Mode 2's long word for an RGB1555 word (ST-058-R2 Figure 3.9, p. 44)."""
	return (0x80000000 if c & 0x8000 else 0) | (((c >> 10) & 31) << 3) << 16 | (((c >> 5) & 31) << 3) << 8 | ((c & 31) << 3)


def check_text(disc, mode, scene, pal, vram, regs, cram):
	"""Check the text disc's registers, offset and colours. Returns FAIL lines."""
	fail_lines = []

	# RAMCTL's CRMD must be the mode.
	ramctl = int.from_bytes(regs[VDP2_RAMCTL:VDP2_RAMCTL + 2], "big")
	crmd = (ramctl >> 12) & 3
	if crmd != mode:
		line = "FAIL %s: RAMCTL's CRMD %d, expected %d" % (disc, crmd, mode)
		print(line)
		fail_lines.append(line)

	# CRAOFA's N3CAOS must be 0.
	craofa = int.from_bytes(regs[VDP2_CRAOFA:VDP2_CRAOFA + 2], "big")
	n3 = (craofa >> 12) & 7
	if n3 != 0:
		line = "FAIL %s: CRAOFA's N3CAOS %d, expected 0" % (disc, n3)
		print(line)
		fail_lines.append(line)

	# PNCN3's supplement.
	pncn3 = int.from_bytes(regs[VDP2_PNCN3:VDP2_PNCN3 + 2], "big")
	supplement = (pncn3 >> 5) & 7

	# The text's cells.
	row = scene["TEXT_ROW"]
	text_cells = []
	for c in range(chipcheck.DBGIO_COLUMNS):
		off = chipcheck.DBGIO_PAGE + 2 * (row * chipcheck.DBGIO_COLUMNS + c)
		word = int.from_bytes(vram[off:off + 2], "big")
		glyph = (word & chipcheck.DBGIO_CHAR_MASK) - chipcheck.DBGIO_CHAR_BASE
		if glyph != 0 and glyph != 0x20:
			text_cells.append(word)

	if not text_cells:
		line = "FAIL %s: no text on row %d" % (disc, row)
		print(line)
		fail_lines.append(line)
		return fail_lines

	# The distinct palette numbers among the text's cells.
	palettes = set()
	for word in text_cells:
		palette = ((word >> 12) & 0xF) | (supplement << 4)
		palettes.add(palette)

	for palette in sorted(palettes):
		palette_ok = True
		for dot in range(16):
			entry = n3 * 256 + palette * 16 + dot
			if mode == 1:
				entry &= 0x7FF
			else:
				entry &= 0x3FF
			if mode == 2:
				got = int.from_bytes(cram[entry * 4:entry * 4 + 4], "big")
				expected = rgb888(pal[dot])
			else:
				got = int.from_bytes(cram[entry * 2:entry * 2 + 2], "big")
				expected = pal[dot]
			if got != expected:
				line = "FAIL %s: palette %d dot %d at entry %d is 0x%X, the font's is 0x%X" % (
					disc, palette, dot, entry, got, expected)
				print(line)
				fail_lines.append(line)
				palette_ok = False
		if palette_ok:
			print("ok   %s: palette %d holds the font's colours" % (disc, palette))

	return fail_lines


def check_assert(disc, scene, pal, vram, regs):
	"""Check the assert disc's screen and dbgio's reads. Returns FAIL lines."""
	fail_lines = []
	expected_text = ASSERT_DISCS[disc]
	screen_lines = [l.strip() for l in chipcheck.dbgio_text(vram) if l.strip()]
	screen_compact = "".join(screen_lines).replace(" ", "")
	expected_compact = expected_text.replace(" ", "")
	if "Assertion" not in screen_compact or expected_compact not in screen_compact:
		line = "FAIL %s: the screen doesn't show the assert: %s" % (disc, " | ".join(screen_lines))
		print(line)
		fail_lines.append(line)
	else:
		print("ok   %s: stopped on its assert" % disc)
	fail_lines.extend(chipcheck.check_dbgio_reads(regs))
	return fail_lines


def compare_frames(name, png_ref, png_other):
	"""Compare png_other to png_ref. Returns FAIL lines."""
	fail_lines = []
	try:
		w_ref, h_ref, rgba_ref = framecheck.read_rgba(str(png_ref))
		w_other, h_other, rgba_other = framecheck.read_rgba(str(png_other))
	except Exception as e:
		line = "FAIL %s: could not read frames: %s" % (name, e)
		print(line)
		fail_lines.append(line)
		return fail_lines

	if (w_ref, h_ref) != (w_other, h_other):
		line = "FAIL %s: the frame differs from dbgio_colours_mode1's size %dx%d, expected %dx%d" % (
			name, w_other, h_other, w_ref, h_ref)
		print(line)
		fail_lines.append(line)
		return fail_lines

	for y in range(h_ref):
		for x in range(w_ref):
			idx = (y * w_ref + x) * 4
			if rgba_ref[idx:idx + 4] != rgba_other[idx:idx + 4]:
				line = "FAIL %s: the frame differs from dbgio_colours_mode1's at (%d, %d)" % (name, x, y)
				print(line)
				fail_lines.append(line)
				return fail_lines
	return fail_lines


def check_text_colours_in_frame(disc, scene, pal, png):
	"""Check that the frame has at least one text dot with a font colour. Returns FAIL lines."""
	fail_lines = []
	try:
		w, h, rgba = framecheck.read_rgba(str(png))
	except Exception as e:
		line = "FAIL %s: could not read frame: %s" % (disc, e)
		print(line)
		fail_lines.append(line)
		return fail_lines

	row = scene["TEXT_ROW"]
	y_start = row * 8
	y_end = y_start + 8
	found = False
	for y in range(y_start, min(y_end, h)):
		for x in range(w):
			idx = (y * w + x) * 4
			r, g, b = rgba[idx], rgba[idx + 1], rgba[idx + 2]
			for c in pal:
				if c == 0:
					continue
				r5 = c & 31
				g5 = (c >> 5) & 31
				b5 = (c >> 10) & 31
				if (r, g, b) == (r5 << 3, g5 << 3, b5 << 3):
					found = True
					break
			if found:
				break
		if found:
			break

	if not found:
		line = "FAIL %s: no dot of the text has one of the font's colours" % disc
		print(line)
		fail_lines.append(line)
	return fail_lines


def main(argv=None):
	parser = argparse.ArgumentParser(description="The dbgio colours test (#355).")
	parser.add_argument("build", nargs="?", default=None, help="the folder with the discs")
	parser.add_argument("--scene-h", default=None, help="scene.h path (default: beside the script)")
	parser.add_argument("--font-c", default=None, help="default_font.c path")
	parser.add_argument("--disc", action="append", default=[], metavar="NAME", help="disc to run (default: all except control)")
	parser.add_argument("--control", action="store_true", help="run the control disc")
	parser.add_argument("--expect-fail", action="append", default=[], metavar="TEXT",
		help="the run must fail and each TEXT must be in some FAIL line")
	parser.add_argument("--out", default=None, help="output directory (default: <build>/dbgio_colours_out)")
	parser.add_argument("--list", action="store_true", help="list the font's palette and exit")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args(argv)

	here = pathlib.Path(__file__).resolve().parent
	scene_path = pathlib.Path(args.scene_h) if args.scene_h else here / "scene.h"
	scene = chipcheck.read_scene(str(scene_path))

	font_path = pathlib.Path(args.font_c) if args.font_c else here.parent.parent / "janus" / "libjanus" / "kernel" / "dbgio" / "font" / "default_font.c"
	pal = read_font_palette(str(font_path))

	if args.list:
		for i in range(16):
			print("pal %d: 0x%04X -> 0x%08X" % (i, pal[i], rgb888(pal[i])))
		return 0

	if args.build is None:
		parser.error("build is required unless --list")

	build = pathlib.Path(args.build)
	out_dir = pathlib.Path(args.out) if args.out else build / "dbgio_colours_out"
	out_dir.mkdir(parents=True, exist_ok=True)

	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(str(e), file=sys.stderr)
		return 2

	fail_lines = []

	if args.control:
		discs = ["dbgio_colours_control"]
	else:
		discs = args.disc if args.disc else DEFAULT_DISCS + list(ASSERT_DISCS)

	vrams = {}
	regss = {}
	crams = {}
	pngs = {}
	modes = {}

	for disc in discs:
		cue = build / (disc + ".cue")
		png = out_dir / (disc + ".png")
		dump = out_dir / ("dump_" + disc)

		code, stdout_lines, stderr = framecheck.run_emulator(run, str(cue), FRAMES, str(png), dump_dir=str(dump))
		if code != 0:
			print(stderr, file=sys.stderr)
			return 2

		vram_path = dump / "vdp2-vram.bin"
		regs_path = dump / "vdp2-regs.bin"
		cram_path = dump / "cram.bin"
		missing = False
		for p in (vram_path, regs_path, cram_path):
			if not p.exists():
				line = "FAIL %s: %s not found" % (disc, p)
				print(line)
				fail_lines.append(line)
				missing = True
		if missing:
			continue

		vram = vram_path.read_bytes()
		regs = regs_path.read_bytes()
		cram = cram_path.read_bytes()
		vrams[disc] = vram
		regss[disc] = regs
		crams[disc] = cram
		pngs[disc] = png

		if disc in ASSERT_DISCS:
			fail_lines.extend(check_assert(disc, scene, pal, vram, regs))
		else:
			# The mode is the last character of the name for mode discs, or 1 for the control.
			if disc == "dbgio_colours_control":
				mode = 1
			else:
				mode = int(disc[-1])
			modes[disc] = mode
			fail_lines.extend(check_text(disc, mode, scene, pal, vram, regs, cram))

	# Frame comparisons (default run, when the three mode discs ran).
	if not args.control and not args.disc:
		if "dbgio_colours_mode0" in vrams and "dbgio_colours_mode1" in vrams and "dbgio_colours_mode2" in vrams:
			fail_lines.extend(compare_frames("dbgio_colours_mode0", pngs["dbgio_colours_mode1"], pngs["dbgio_colours_mode0"]))
			fail_lines.extend(compare_frames("dbgio_colours_mode2", pngs["dbgio_colours_mode1"], pngs["dbgio_colours_mode2"]))
			fail_lines.extend(check_text_colours_in_frame("dbgio_colours_mode1", scene, pal, pngs["dbgio_colours_mode1"]))

	if args.expect_fail:
		if not fail_lines:
			print("dbgio_colours: CONTROL: no failures, expected failures")
			return 1
		missing = [t for t in args.expect_fail if not any(t in line for line in fail_lines)]
		if missing:
			print("dbgio_colours: CONTROL: no FAIL line names %s" % ", ".join(missing))
			return 1
		print("dbgio_colours: failed as expected")
		return 0

	if fail_lines:
		print("dbgio_colours: %d FAIL lines" % len(fail_lines))
		return 1
	print("dbgio_colours: passed")
	return 0


if __name__ == "__main__":
	sys.exit(main())