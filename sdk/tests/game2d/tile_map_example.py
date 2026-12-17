#!/usr/bin/env python3
"""
Name:         tile_map_example.py
Description:  game2d.h's loadTileMap example compiles as written, at file scope, beside a satasset tile map of the
              same name (#855): satasset converts a tile map with the symbol "level", the example (the indented
              lines after loadTileMap's "Example:") goes into a file of its own with game2d.h, and the SDK's compiler
              checks it with every warning an error. Every name the satasset header declares must be listed in
              TileMapAsset's comment, as <symbol> and <SYMBOL>, and no tile map example of game2d.h may hand a tile
              map call one of those names.
Version:      0.1.0
Created:      17-12-2026
Modified:     17-12-2026
Author:       Sebastian Toyos

The reference is satasset's own header for the asset (what a game's build includes), not a copied list: a name it
starts writing that the comment doesn't list fails here. The control is game2d.h before #855, whose example named its
TileMap level_map, satasset's array of the map's pattern names; it must fail with "conflicting type" (GCC 14 says
"conflicting type qualifiers for 'level_map'" for the example's const TileMap, "conflicting types" without const):

    py sdk/tests/game2d/tile_map_example.py <satasset> <sh2eb-elf-gcc>
    git show 0621717e:sdk/janus/libgame2d/game2d.h > <folder>/game2d.h
    py sdk/tests/game2d/tile_map_example.py <satasset> <sh2eb-elf-gcc> --header <folder>/game2d.h --expect-fail "conflicting type"
"""

import os
import re
import shutil
import struct
import subprocess
import sys
import tempfile
import zlib
from pathlib import Path

HEADER = Path(__file__).resolve().parents[2] / "janus" / "libgame2d" / "game2d.h"
# Janus's C library headers, where game2d.h's <sys/cdefs.h> (__BEGIN_DECLS) is: a project's build has them first.
LIBC = Path(__file__).resolve().parents[2] / "janus" / "libjanus" / "libc" / "libc"
# The asset's symbol, as the example's TILE_MAP_ASSET(level, LEVEL) names it.
SYMBOL = "level"
# Two 8x8 tiles of 4 bits a dot (satasset's FORMAT tile4, --cell 8): the smallest tile map it converts.
TILE_SIDE = 8
COLOURS = ((255, 0, 0, 255), (0, 0, 255, 255))
# The tile map calls whose first argument is a TileMap.
TILE_MAP_CALL = re.compile(r"\b(?:drawTileMap|getTile|setTileMap\w*)\((\w+)")


def write_png(path, rows):
	"""An 8-bit RGBA PNG, filter 0 on every row."""
	def chunk(kind, data):
		return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data) & 0xFFFFFFFF)
	raw = b"".join(b"\x00" + bytes(v for px in row for v in px) for row in rows)
	header = struct.pack(">IIBBBBB", len(rows[0]), len(rows), 8, 6, 0, 0, 0)
	with open(path, "wb") as f:
		f.write(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", header) + chunk(b"IDAT", zlib.compress(raw)) + chunk(b"IEND", b""))


def satasset_names(header_text):
	"""The macros and arrays a satasset header declares, in the order it writes them."""
	names = re.findall(r"^#define (\w+)", header_text, re.M)
	names += re.findall(r"^extern const \w+ (\w+)\[", header_text, re.M)
	return names


def placeholder(name):
	"""A name of the asset's as the comment writes it: level_map is <symbol>_map, SATASSET_LEVEL_H is
	SATASSET_<SYMBOL>_H."""
	for word, holder in ((SYMBOL.upper(), "<SYMBOL>"), (SYMBOL, "<symbol>")):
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
	if len(args) != 2:
		print(f"usage: {sys.argv[0]} <satasset> <sh2eb-elf-gcc> [--header <game2d.h>] [--expect-fail <text>]")
		return 2
	satasset, cc = (str(Path(a).resolve()) for a in args)
	for path in (satasset, cc, header):
		if not Path(path).is_file():
			print(f"not found: {path}")
			return 2

	failures = run(satasset, cc, header)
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


def run(satasset, cc, header):
	"""Every failure, as text; none when the example and the list are right."""
	text = header.read_text(encoding="utf-8")
	failures = []
	work = Path(tempfile.mkdtemp(prefix="tile-map-example-"))
	try:
		# The asset, converted as a game's build converts it.
		png = work / f"{SYMBOL}.png"
		write_png(png, [[COLOURS[x // TILE_SIDE] for x in range(2 * TILE_SIDE)] for _ in range(TILE_SIDE)])
		cmd = [satasset, "tile4", str(png), str(work / f"{SYMBOL}.c"), str(work / f"{SYMBOL}.h"), SYMBOL,
			"--cell", str(TILE_SIDE)]
		r = subprocess.run(cmd, capture_output=True, text=True)
		if r.returncode:
			return [f"satasset ended with {r.returncode}: {r.stderr.strip()}"]
		asset_header = (work / f"{SYMBOL}.h").read_text(encoding="utf-8")
		names = satasset_names(asset_header)
		if not names:
			return [f"{SYMBOL}.h declares no names: satasset's header changed, change this test with it"]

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
					failures.append(f"an example passes {arg}, satasset's {placeholder(arg)}, as a tile map: {line.strip()}")

		# loadTileMap's example, at file scope, beside the asset.
		doc = doc_block_before(text, "extern TileMap loadTileMap(")
		after = doc.split("Example:", 1)
		example = []
		if len(after) == 2:
			for line in after[1].split("\n")[1:]:
				m = re.match(r"^ \*     (.*)$", line)
				if m:
					example.append(m.group(1))
				elif example:
					break
		if not example:
			failures.append("loadTileMap's comment has no indented example")
			return failures
		# The header under its own name in a folder of its own, whatever --header's file is called.
		include = work / "include"
		include.mkdir()
		shutil.copyfile(header, include / "game2d.h")
		source = work / "example.c"
		source.write_text("#include <game2d.h>\n" + "\n".join(example) + "\n", encoding="utf-8", newline="\n")
		cmd = [cc, "-std=c11", "-Wall", "-Wextra", "-Werror", "-fsyntax-only", "-I", str(include), "-I",
			str(LIBC), "-I", str(work), str(source)]
		r = subprocess.run(cmd, capture_output=True, text=True)
		if r.returncode:
			failures.append("loadTileMap's example does not compile beside satasset's " + f"{SYMBOL}.h:\n"
				+ "\n".join(example) + "\n" + (r.stderr + r.stdout).strip())
		else:
			print(f"tile_map_example: loadTileMap's example compiles beside {SYMBOL}.h ({len(example)} lines)")
		return failures
	finally:
		shutil.rmtree(work, ignore_errors=True)


if __name__ == "__main__":
	sys.exit(main())
