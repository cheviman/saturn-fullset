#!/usr/bin/env python3
"""
Name:         make_rom.py
Description:  The player's files of the player_disc sample (#1099): tower.rom, a made-up game's ROM, and tower.pal, its
              colours. A real game's would be the player's own; these are written here, the same bytes every time.
Version:      0.1.0
Created:      27-12-2026
Author:       Sebastian Toyos

    py make_rom.py [FOLDER]    the folder they go in, this one by default

tower.rom: 8 bytes of name, then the number of tiles; for each its letter in the levels; from byte 64, each tile's 8 rows
as two planes, 8 bytes a plane, bit 7 the leftmost dot. tower.pal: 16 colours of 15 bits, big endian, bit 15 set.
"""

import sys
from pathlib import Path

ART = {
	".": ["........"] * 8,
	"#": ["22222223", "2.....13", "2.....13", "2.....13", "2.....13", "2.....13", "21111113", "33333333"],
	"=": ["22222222", "11111111", "13131313", "11111111", "33333333", "........", "........", "........"],
	"*": ["...33...", "..3223..", ".322223.", "32222223", ".322223.", "..3223..", "...33...", "........"],
}
COLOURS = [(0, 0, 0), (12, 6, 16), (31, 20, 6), (31, 31, 24)] + [(0, 0, 0)] * 12


def planes(rows):
	low = bytes(sum((int(dot.replace(".", "0")) & 1) << (7 - x) for x, dot in enumerate(row)) for row in rows)
	high = bytes(sum((int(dot.replace(".", "0")) >> 1) << (7 - x) for x, dot in enumerate(row)) for row in rows)
	return low + high


def main():
	folder = Path(sys.argv[1] if len(sys.argv) > 1 else Path(__file__).parent)
	folder.mkdir(parents=True, exist_ok=True)
	head = b"TOWER\0\0\0" + bytes([len(ART)]) + "".join(ART).encode("ascii")
	rom = head.ljust(64, b"\0") + b"".join(planes(rows) for rows in ART.values())
	(folder / "tower.rom").write_bytes(rom)
	words = (0x8000 | (b << 10) | (g << 5) | r for r, g, b in COLOURS)
	(folder / "tower.pal").write_bytes(b"".join(word.to_bytes(2, "big") for word in words))


if __name__ == "__main__":
	main()
