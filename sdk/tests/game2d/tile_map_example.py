#!/usr/bin/env python3
"""
Name:         tile_map_example.py
Description:  game2d.h's load examples compile as written, at file scope, each beside a satasset asset of the name it
              includes (#855 the tile map's, #875 the sprite's, the sound's, the song's and the font's): satasset
              converts a small asset of each format with the example's symbol (level, car, jump, stage1, letters),
              each example (the "@code" block of its function's comment) goes into a file of its own with
              game2d.h, and the SDK's compiler checks it with every warning an error and the include folders a
              program with LIBRARIES game2d gets. Every name the tile map's satasset header declares must be listed
              in TileMapAsset's comment, as <symbol> and <SYMBOL>, and no tile map example of game2d.h may hand a
              tile map call one of those names.
Version:      0.2.1
Created:      17-12-2026
Modified:     22-12-2026 (0.2.1: the examples between @code and @endcode, as #41 left them)
              18-12-2026 (0.2.0: #875 every load example, not only loadTileMap's; the Janus stage and a sound
              driver's image as arguments, for the font's <text.h> and the song)
Author:       Sebastian Toyos

The reference is satasset's own headers for the assets (what a game's build includes) and the SDK's compiler, not a
copied list. Two controls, each a game2d.h from before a fix:
- before #875 (c394fb72), whose sprite, sound, song and font examples load at file scope: a call is no constant
  initializer, and GCC 14 says "initializer element is not constant";
- before #855 (49602450), whose loadTileMap example named its TileMap level_map, satasset's array of the map's
  pattern names: GCC 14 says "conflicting type qualifiers for 'level_map'".

    py sdk/tests/game2d/tile_map_example.py <satasset> <sh2eb-elf-gcc> <janus stage> <sound driver.bin>
    git show c394fb72:sdk/janus/libgame2d/game2d.h > <folder>/game2d.h
    py sdk/tests/game2d/tile_map_example.py <satasset> <sh2eb-elf-gcc> <janus stage> <sound driver.bin> --header <folder>/game2d.h --expect-fail "initializer element is not constant"

<janus stage> is the build's Janus (build/sdk/janus, SATURN_JANUS_STAGE), whose include folders a program gets; the
header under test goes ahead of the stage's own game2d.h. <sound driver.bin> is a program's sound driver image (a
saturn_add_sound_driver's SATURN_M68K_BINARY, as build/sdk/samples/music/music_sound_driver.m68k/
music_sound_driver.bin), which satasset's song format reads for the sound RAM the driver leaves.
"""

import re
import shutil
import struct
import subprocess
import sys
import tempfile
import wave
import zlib
from pathlib import Path

SDK = Path(__file__).resolve().parents[2]
HEADER = SDK / "janus" / "libgame2d" / "game2d.h"
# The song test's committed .mid and .sf2 (sdk/tests/song/make_song.py writes them).
SONG_MID = SDK / "tests" / "song" / "song.mid"
SONG_SF2 = SDK / "tests" / "song" / "song.sf2"
# The include folders, under the Janus stage, of a program with LIBRARIES game2d (saturn.cmake: saturn_program's
# include and include/janus, and include/<lib> for game2d and the liblayer2d it adds); include/game2d is the header
# under test's folder instead.
STAGE_INCLUDES = ("include", "include/janus", "include/layer2d")
# The tile map's symbol, as the example's TILE_MAP_ASSET(level, LEVEL) names it.
TILE_SYMBOL = "level"
# 8x8 tiles or frames or glyphs: the smallest satasset cuts (tile4 --cell 8, sprite4 --frame 8x8, a font sheet's
# default glyph).
SIDE = 8
COLOURS = ((255, 0, 0, 255), (0, 0, 255, 255))
CLEAR = (0, 0, 0, 0)
# The tile map calls whose first argument is a TileMap.
TILE_MAP_CALL = re.compile(r"\b(?:drawTileMap|getTile|setTileMap\w*)\((\w+)")
# The sound: mono, 16 bits, at a rate pcm.c takes (44100 Hz or less), a few samples of a square wave.
WAV_RATE = 22050
WAV_SAMPLES = 64
WAV_LEVEL = 8192
# The font sheet's characters, one 8x8 glyph each, left to right.
FONT_CHARS = "AB"


def write_png(path, rows):
	"""An 8-bit RGBA PNG, filter 0 on every row."""
	def chunk(kind, data):
		return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data) & 0xFFFFFFFF)
	raw = b"".join(b"\x00" + bytes(v for px in row for v in px) for row in rows)
	header = struct.pack(">IIBBBBB", len(rows[0]), len(rows), 8, 6, 0, 0, 0)
	with open(path, "wb") as f:
		f.write(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", header) + chunk(b"IDAT", zlib.compress(raw)) + chunk(b"IEND", b""))


def two_squares():
	"""16x8 dots: two 8x8 squares of their own colour, so two tiles, two frames, two glyphs."""
	return [[COLOURS[x // SIDE] for x in range(2 * SIDE)] for _ in range(SIDE)]


def font_sheet():
	"""Two 8x8 glyphs of different widths (3 and 5 columns), the rest clear, so --widths has a width to read."""
	return [[COLOURS[0] if (x < 3 or SIDE <= x < SIDE + 5) else CLEAR for x in range(2 * SIDE)] for _ in range(SIDE)]


def make_tile_map(work, satasset, symbol, driver):
	png = work / f"{symbol}.png"
	write_png(png, two_squares())
	return [satasset, "tile4", str(png), str(work / f"{symbol}.c"), str(work / f"{symbol}.h"), symbol,
		"--cell", str(SIDE)]


def make_sprite(work, satasset, symbol, driver):
	png = work / f"{symbol}.png"
	write_png(png, two_squares())
	return [satasset, "sprite4", str(png), str(work / f"{symbol}.c"), str(work / f"{symbol}.h"), symbol,
		"--frame", f"{SIDE}x{SIDE}"]


def make_sound(work, satasset, symbol, driver):
	wav = work / f"{symbol}.wav"
	with wave.open(str(wav), "wb") as w:
		w.setnchannels(1)
		w.setsampwidth(2)
		w.setframerate(WAV_RATE)
		w.writeframes(b"".join(struct.pack("<h", WAV_LEVEL if i % 16 < 8 else -WAV_LEVEL)
			for i in range(WAV_SAMPLES)))
	return [satasset, "pcm", str(wav), str(work / f"{symbol}.c"), str(work / f"{symbol}.h"), symbol]


def make_song(work, satasset, symbol, driver):
	return [satasset, "song", str(SONG_MID), str(work / f"{symbol}.c"), str(work / f"{symbol}.h"), symbol,
		"--soundfont", str(SONG_SF2), "--driver", driver]


def make_font(work, satasset, symbol, driver):
	png = work / f"{symbol}.png"
	write_png(png, font_sheet())
	chars = work / f"{symbol}.txt"
	chars.write_text(FONT_CHARS + "\n", encoding="utf-8", newline="\n")
	return [satasset, "font", str(png), str(chars), str(work / f"{symbol}.c"), str(work / f"{symbol}.h"), symbol,
		"--widths"]


# Each load function's declaration, the symbol its example's #include names, and how satasset makes that asset.
EXAMPLES = (
	("extern TileMap loadTileMap(", TILE_SYMBOL, make_tile_map),
	("extern Sprite loadSprite(", "car", make_sprite),
	("extern Sound loadSound(", "jump", make_sound),
	("extern Music loadMusic(", "stage1", make_song),
	("extern Font loadFont(", "letters", make_font),
)


def satasset_names(header_text):
	"""The macros and arrays a satasset header declares, in the order it writes them."""
	names = re.findall(r"^#define (\w+)", header_text, re.M)
	names += re.findall(r"^extern const \w+ (\w+)\[", header_text, re.M)
	return names


def placeholder(name):
	"""A name of the tile map's as the comment writes it: level_map is <symbol>_map, SATASSET_LEVEL_H is
	SATASSET_<SYMBOL>_H."""
	for word, holder in ((TILE_SYMBOL.upper(), "<SYMBOL>"), (TILE_SYMBOL, "<symbol>")):
		pattern = rf"(^|_){word}(_|$)"
		if re.search(pattern, name):
			return re.sub(pattern, lambda m: m.group(1) + holder + m.group(2), name, count=1)
	return name


def doc_block_before(text, declaration):
	"""The doc comment right before a declaration: from its "/**", or its run of "///" lines, to the declaration."""
	at = text.index(declaration)
	head = text[:at]
	start = head.rfind("/**")
	if start < 0 or "*/" not in head[start:]:
		lines = head.rstrip("\n").split("\n")
		block = []
		while lines and lines[-1].startswith("///"):
			block.insert(0, lines.pop())
		return "\n".join(block)
	return head[start:]


def example_of(text, declaration):
	"""The lines of the "@code" block in the declaration's doc comment, without the comment's " * "; in a header from
	before #41 (the controls'), the indented lines after "Example:", without its " *     "."""
	block = doc_block_before(text, declaration)
	code = re.search(r"^ \* @code\S*\n(.*?)^ \* @endcode", block, re.M | re.S)
	if code:
		return [re.sub(r"^ \* ?", "", line) for line in code.group(1).splitlines()]
	after = block.split("Example:", 1)
	example = []
	if len(after) == 2:
		for line in after[1].split("\n")[1:]:
			m = re.match(r"^ \*     (.*)$", line)
			if m:
				example.append(m.group(1))
			elif example:
				break
	return example


def main():
	args = sys.argv[1:]
	header = HEADER
	expect_fail = None
	for flag in ("--header", "--expect-fail"):
		if flag in args:
			i = args.index(flag)
			if i + 1 >= len(args):
				print(f"{flag} needs a value")
				return 2
			if flag == "--header":
				header = Path(args[i + 1]).resolve()
			else:
				expect_fail = args[i + 1]
			del args[i:i + 2]
	if len(args) != 4:
		print(f"usage: {sys.argv[0]} <satasset> <sh2eb-elf-gcc> <janus stage> <sound driver.bin> "
			"[--header <game2d.h>] [--expect-fail <text>]")
		return 2
	satasset, cc, stage, driver = (str(Path(a).resolve()) for a in args)
	for path in (satasset, cc, header, driver, SONG_MID, SONG_SF2):
		if not Path(path).is_file():
			print(f"not found: {path}")
			return 2
	for folder in STAGE_INCLUDES:
		if not (Path(stage) / folder).is_dir():
			print(f"not a Janus stage (no {folder}): {stage}")
			return 2

	failures = run(satasset, cc, stage, driver, header)
	if expect_fail is not None:
		if any(expect_fail in f for f in failures):
			print(f"tile_map_example: the control fails, as it must: {expect_fail}")
			return 0
		print(f"FAIL: the control does not fail with {expect_fail!r}")
		for f in failures:
			print(f"  {f}")
		return 1
	if failures:
		for f in failures:
			print(f"FAIL: {f}")
		return 1
	print("tile_map_example: PASS")
	return 0


def run(satasset, cc, stage, driver, header):
	"""Every failure, as text; none when the examples and the list are right."""
	text = header.read_text(encoding="utf-8")
	failures = []
	work = Path(tempfile.mkdtemp(prefix="load-examples-"))
	try:
		# The header under its own name in a folder of its own, whatever --header's file is called, ahead of the
		# stage's.
		include = work / "include"
		include.mkdir()
		shutil.copyfile(header, include / "game2d.h")
		flags = ["-std=c11", "-Wall", "-Wextra", "-Werror", "-fsyntax-only", "-I", str(include)]
		for folder in STAGE_INCLUDES:
			flags += ["-I", str(Path(stage) / folder)]

		for declaration, symbol, make in EXAMPLES:
			name = declaration.split()[-1].rstrip("(")
			# The asset, converted as a game's build converts it, in a folder of its own: the example's #include.
			assets = work / symbol
			assets.mkdir()
			r = subprocess.run(make(assets, satasset, symbol, driver), capture_output=True, text=True)
			if r.returncode:
				failures.append(f"satasset ended with {r.returncode} for {name}'s {symbol}: {r.stderr.strip()}")
				continue
			asset_header = (assets / f"{symbol}.h").read_text(encoding="utf-8")
			names = satasset_names(asset_header)
			if not names:
				failures.append(f"{symbol}.h declares no names: satasset's header changed, change this test with it")
				continue

			if symbol == TILE_SYMBOL:
				# Every name is listed in TileMapAsset's comment.
				listed = doc_block_before(text, "typedef struct TileMapAsset").replace("\\", "")
				missing = [placeholder(n) for n in names if placeholder(n) not in listed]
				if missing:
					failures.append(f"TileMapAsset's comment does not list {', '.join(missing)}")
				print(f"tile_map_example: satasset writes {len(names)} names for a tile map, "
					f"{len(names) - len(missing)} listed in game2d.h")
				# No tile map example hands a tile map call one of satasset's names.
				for line in text.split("\n"):
					for arg in TILE_MAP_CALL.findall(line):
						if arg in names:
							failures.append(f"an example passes {arg}, satasset's {placeholder(arg)}, as a tile map: "
								f"{line.strip()}")

			# The example, at file scope, beside the asset.
			example = example_of(text, declaration)
			if not example:
				failures.append(f"{name}'s comment has no example")
				continue
			source = work / f"{name}.c"
			source.write_text("#include <game2d.h>\n" + "\n".join(example) + "\n", encoding="utf-8", newline="\n")
			r = subprocess.run([cc] + flags + ["-I", str(assets), str(source)], capture_output=True, text=True)
			if r.returncode:
				failures.append(f"{name}'s example does not compile beside satasset's {symbol}.h:\n"
					+ "\n".join(example) + "\n" + (r.stderr + r.stdout).strip())
			else:
				print(f"tile_map_example: {name}'s example compiles beside {symbol}.h ({len(example)} lines)")
		return failures
	finally:
		shutil.rmtree(work, ignore_errors=True)


if __name__ == "__main__":
	sys.exit(main())
