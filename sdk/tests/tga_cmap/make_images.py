#!/usr/bin/env python3
"""
Name:         make_images.py
Description:  Writes the two colour-mapped TGA images of the tga_cmap test (#769, #770), colours16.tga and
              colours17.tga: 16x8 pixels, every index of the colour map used, colour 5 the one the test reads as
              transparent. Made for this repository, CC0-1.0.
Version:      0.1.0
Created:      14-12-2026
Modified:     14-12-2026
Author:       Sebastian Toyos

The format is Truevision TGA 2.0: an 18-byte header, the colour map (3 bytes an entry, blue, green, red), then one
byte a pixel. Image type 1 (colour-mapped, not compressed); descriptor 20H puts the origin at the top left, which
libtga requires.

Pixel (x, y) has the index (x + y) modulo the map's length, so with an even width the pairs libtga packs into a byte
hold index 5 in the low nibble on one row and in the high one on the next, and index 0 as well.

    py sdk/tests/tga_cmap/make_images.py
"""

import struct
from pathlib import Path

WIDTH = 16
HEIGHT = 8
COUNTS = (16, 17)
# The colour a test reads as transparent: magenta, which no other entry has.
TRANSPARENT_INDEX = 5
TRANSPARENT_RGB = (0xF8, 0x00, 0xF8)

IMAGE_TYPE_CMAP = 1
CMAP_BITS = 24
PIXEL_BITS = 8
ORIGIN_TOP = 0x20


def colour(i):
	"""Entry i as (r, g, b), multiples of 8 so each is exact in RGB555; no two entries alike."""
	if i == TRANSPARENT_INDEX:
		return TRANSPARENT_RGB
	return (i * 8, 248 - i * 8, (i * 40) % 256)


def image(count):
	"""The bytes of the image with a colour map of count entries."""
	header = struct.pack("<BBBHHBHHHHBB", 0, 1, IMAGE_TYPE_CMAP, 0, count, CMAP_BITS, 0, 0, WIDTH, HEIGHT,
		PIXEL_BITS, ORIGIN_TOP)
	cmap = b"".join(bytes((b, g, r)) for (r, g, b) in (colour(i) for i in range(count)))
	pixels = bytes((x + y) % count for y in range(HEIGHT) for x in range(WIDTH))
	return header + cmap + pixels


def main():
	folder = Path(__file__).resolve().parent
	for count in COUNTS:
		path = folder / f"colours{count}.tga"
		path.write_bytes(image(count))
		print(f"wrote {path.name}: {path.stat().st_size} bytes")


if __name__ == "__main__":
	main()
