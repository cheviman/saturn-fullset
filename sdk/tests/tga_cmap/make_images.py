#!/usr/bin/env python3
"""
Name:         make_images.py
Description:  Writes the TGA images of the tga_cmap test: colour maps of 16 and 17 colours in 24 bits (#769, #770), of
              15 and 16 bits (#775), a 3x3 image (#776) and 16-bit true colour, plain and run-length encoded (#775).
              Colour 5 is magenta, the one the test reads as transparent. Made for this repository, CC0-1.0.
Version:      0.2.0
Created:      14-12-2026
Modified:     14-12-2026
Author:       Sebastian Toyos

The format is Truevision TGA 2.0: an 18-byte header, the image ID, the colour map and the pixels; descriptor 20H puts
the origin at the top left, which libtga requires. An entry of 24 bits is blue, green, red; one of 15 or 16 bits is a
little-endian word, ARRRRRGGGGGBBBBB.

Pixel (x, y) of a colour-mapped image has the index (x + y) modulo the map's length, so with an even width the pairs
libtga packs into a byte hold index 5 in the low nibble on one row and in the high one on the next, and index 0 as
well.

    py sdk/tests/tga_cmap/make_images.py
"""

import struct
from pathlib import Path

# The colour a test reads as transparent: magenta, which no other entry has.
TRANSPARENT_INDEX = 5
TRANSPARENT_RGB = (0xF8, 0x00, 0xF8)

IMAGE_TYPE_CMAP = 1
IMAGE_TYPE_TRUE_COLOUR = 2
IMAGE_TYPE_RLE_TRUE_COLOUR = 10
ORIGIN_TOP = 0x20
# The attribute bit of a 16-bit word, which the decoder drops: set on every other colour.
ATTRIBUTE = 0x8000

# name: (entries, entry bits, width, height, ID field, bytes after the pixels). An ID of odd length puts the 16-bit
# words at odd addresses; the byte after the 3x3 image must not reach the decoded one.
CMAP_IMAGES = {
	"colours16": (16, 24, 16, 8, b"", b""),
	"colours17": (17, 24, 16, 8, b"", b""),
	"map15": (17, 15, 16, 8, b"", b""),
	"map16": (16, 16, 16, 8, b"i", b""),
	"odd": (16, 24, 3, 3, b"", b"\x77"),
}
# name: (image type, ID field). 16x8 pixels: each row a run of one colour, then 8 different ones. true16's words are
# at even addresses, so a decoder that reads them as 16 bits shows its byte order; rle16's aren't.
TRUE_IMAGES = {
	"true16": (IMAGE_TYPE_TRUE_COLOUR, b""),
	"rle16": (IMAGE_TYPE_RLE_TRUE_COLOUR, b"i"),
}
TRUE_WIDTH = 16
TRUE_HEIGHT = 8
RUN = TRUE_WIDTH // 2


def colour(i):
	"""Entry i as (r, g, b), multiples of 8 so each is exact in 5 bits; no two entries alike."""
	if i == TRANSPARENT_INDEX:
		return TRANSPARENT_RGB
	return (i * 8, 248 - i * 8, (i * 40) % 256)


def word16(i):
	"""Entry i as the file's little-endian 16-bit word, the attribute bit set on every other one."""
	r, g, b = colour(i)
	return struct.pack("<H", ((r >> 3) << 10) | ((g >> 3) << 5) | (b >> 3) | (ATTRIBUTE if i & 1 else 0))


def entry(i, bits):
	r, g, b = colour(i)
	return bytes((b, g, r)) if bits == 24 else word16(i)


def header(image_type, id_field, count, cmap_bits, width, height, pixel_bits):
	return struct.pack("<BBBHHBHHHHBB", len(id_field), 1 if count else 0, image_type, 0, count, cmap_bits, 0, 0,
		width, height, pixel_bits, ORIGIN_TOP) + id_field


def cmap_image(count, bits, width, height, id_field, after):
	cmap = b"".join(entry(i, bits) for i in range(count))
	pixels = bytes((x + y) % count for y in range(height) for x in range(width))
	return header(IMAGE_TYPE_CMAP, id_field, count, bits, width, height, 8) + cmap + pixels + after


def true_row(y):
	"""Row y's colour numbers: RUN pixels of one, then TRUE_WIDTH - RUN different ones; magenta among both."""
	return [(y + TRANSPARENT_INDEX) % 16] * RUN + [(y + x) % 16 for x in range(RUN)]


def true_image(image_type, id_field):
	"""16-bit true colour; run-length encoded as a run packet and a raw packet a row."""
	data = b""
	for y in range(TRUE_HEIGHT):
		row = true_row(y)
		if image_type == IMAGE_TYPE_RLE_TRUE_COLOUR:
			data += bytes((0x80 | (RUN - 1),)) + word16(row[0])
			data += bytes((TRUE_WIDTH - RUN - 1,)) + b"".join(word16(i) for i in row[RUN:])
		else:
			data += b"".join(word16(i) for i in row)
	return header(image_type, id_field, 0, 0, TRUE_WIDTH, TRUE_HEIGHT, 16) + data


def main():
	folder = Path(__file__).resolve().parent
	images = {name: cmap_image(*spec) for name, spec in CMAP_IMAGES.items()}
	images.update({name: true_image(*spec) for name, spec in TRUE_IMAGES.items()})
	for name, data in images.items():
		path = folder / f"{name}.tga"
		path.write_bytes(data)
		print(f"wrote {path.name}: {len(data)} bytes")


if __name__ == "__main__":
	main()
