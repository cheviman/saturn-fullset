"""
Name:         tga_cmap.py
Description:  libtga's colour-mapped decode (#769, #770) on the native emulator: builds sdk/tests/tga_cmap from a
              reference build of the sdk, runs the disc with --sci-out and checks every pixel of what libtga decoded
              against the image file it decoded.
Version:      0.1.0
Created:      14-12-2026
Modified:     14-12-2026
Author:       Sebastian Toyos

The reference is the image file itself (make_images.py's, Truevision TGA 2.0), read here: whatever indices the
decoder writes, each pixel's colour through the decoded palette must be the file's, and the transparent colour's pixels
must be on entry 0, the one the VDPs leave transparent. A colour map of up to 16 entries gives two pixels a byte, a
longer one a byte a pixel.

The control is the sdk before the fix (main at 56d0b648): its indices stay the file's while its palette swaps the
transparent colour into entry 0, so the pixels of the two entries show each other's colour (#769), and 17 colours are
packed in 4 bits (#770).

    py sdk/tests/tga_cmap.py [reference] [--discs DIR] [--keep FOLDER] [emulator options]
"""

import argparse
import struct
import sys
from pathlib import Path

import framecheck
import sci_project

DISC = "tga_cmap"
# SDK discs reach their program around frame 664 with the US BIOS; the lines, about 6 KB at the SCI's 9600 bit/s
# (960 bytes a second), take about 6 seconds more.
FRAMES = 2400
LAST_LINE = "done"

# The images and the colours read as transparent, as main.c has them.
IMAGES = ("colours16", "colours17")
TRANSPARENTS = (0x7C1F, 0x03E0, 0x0000)
# What each buffer byte holds before the decode.
UNWRITTEN = 0xEE

# The TGA header: its length, then the offsets of the fields read here.
HEADER = 18
ID_LENGTH_AT = 0
IMAGE_TYPE_AT = 2
CMAP_LENGTH_AT = 5
CMAP_BITS_AT = 7
WIDTH_AT = 12
HEIGHT_AT = 14
PIXEL_BITS_AT = 16

# The most entries whose indices fit 4 bits.
PACKED_ENTRIES = 16
# Bit 15 of a palette word, set on every entry (the VDP's RGB format).
OPAQUE = 0x8000
CELL = 8


def read_tga(path):
	"""(width, height, colours, pixels) of an uncompressed colour-mapped TGA of 24-bit entries: each entry's RGB555
	word (blue in bits 14-10, red in 4-0) and each pixel's index, row by row."""
	data = path.read_bytes()
	count = struct.unpack_from("<H", data, CMAP_LENGTH_AT)[0]
	if data[IMAGE_TYPE_AT] != 1 or data[CMAP_BITS_AT] != 24 or data[PIXEL_BITS_AT] != 8:
		raise sci_project.ProjectError(f"FAIL {path.name}: not an uncompressed colour-mapped TGA of 24-bit entries")
	width = struct.unpack_from("<H", data, WIDTH_AT)[0]
	height = struct.unpack_from("<H", data, HEIGHT_AT)[0]
	at = HEADER + data[ID_LENGTH_AT]
	colours = []
	for i in range(count):
		b, g, r = data[at + 3 * i:at + 3 * i + 3]
		colours.append(((b >> 3) << 10) | ((g >> 3) << 5) | (r >> 3))
	pixels = data[at + 3 * count:at + 3 * count + width * height]
	return width, height, colours, pixels


def parse(lines):
	"""The disc's cases by (image, transparent word): each a dict of the case line's numbers and the three lists."""
	cases = {}
	case = None
	for line in lines:
		fields = line.split()
		if len(fields) == 6 and fields[0] == "case":
			case = {"entries": int(fields[3]), "linear": int(fields[4]), "tiled": int(fields[5])}
			cases[(fields[1], int(fields[2], 16))] = case
		elif case is not None and fields and fields[0] in ("pal", "lin", "til"):
			case[fields[0]] = [int(f, 16) for f in fields[1:]]
	return cases


def linear_indices(lin, count):
	"""Each pixel's index in the linear buffer: two pixels a byte, the first in the high 4 bits, when the colour map
	has up to PACKED_ENTRIES entries, else a byte a pixel."""
	if count > PACKED_ENTRIES:
		return list(lin)
	return [nibble for byte in lin for nibble in (byte >> 4, byte & 0x0F)]


def tiled_indices(til, width, height):
	"""Each pixel's index in the tiled buffer, row by row: 8x8 cells of a byte a pixel, left to right then top to
	bottom."""
	out = []
	for y in range(height):
		for x in range(width):
			cell = (y // CELL) * (width // CELL) + (x // CELL)
			out.append(til[cell * CELL * CELL + (y % CELL) * CELL + (x % CELL)])
	return out


def judge_pixels(kind, indices, palette, image, transparent):
	"""The first pixel whose colour or place is wrong, as a problem, or None."""
	width, height, colours, pixels = image
	for p in range(width * height):
		index = indices[p]
		want = colours[pixels[p]]
		where = f"{kind}: pixel ({p % width}, {p // width}), file index {pixels[p]}"
		if index >= len(palette):
			return f"{where}: index {index} is past the palette"
		if palette[index] != (OPAQUE | want):
			return f"{where}: index {index} shows {palette[index]:04X}, expected {OPAQUE | want:04X}"
		if transparent in colours:
			if (index == 0) != (want == transparent):
				return f"{where}: index {index}, and only the transparent colour's pixels go on entry 0"
		elif index != pixels[p]:
			return f"{where}: index {index} changed with no transparent colour in the file"
	return None


def judge_case(case, image, transparent):
	"""The problems of one case, one a kind."""
	width, height, colours, _pixels = image
	count = len(colours)
	size = width * height
	problems = []

	if (case["entries"], case["linear"], case["tiled"]) != (count, size, 0):
		problems.append(f"the decoders returned {case['entries']}, {case['linear']}, {case['tiled']}, expected "
			f"{count}, {size}, 0")

	palette = case.get("pal", [])
	lin = case.get("lin", [])
	til = case.get("til", [])
	if len(palette) != count or len(lin) != size or len(til) != size:
		problems.append(f"the lines hold {len(palette)} entries and {len(lin)} and {len(til)} bytes, expected "
			f"{count}, {size} and {size}")
		return problems

	words = [OPAQUE | c for c in colours]
	if sorted(palette) != sorted(words):
		problems.append("the palette doesn't hold the file's colours, each once")
	elif transparent in colours and palette[0] != (OPAQUE | transparent):
		problems.append(f"entry 0 is {palette[0]:04X}, not the transparent colour")
	elif transparent not in colours and palette != words:
		problems.append("the palette's order changed with no transparent colour in the file")

	# The packed buffer is half the pixels, and nothing is written past it.
	used = size // 2 if count <= PACKED_ENTRIES else size
	if any(b != UNWRITTEN for b in lin[used:]):
		problems.append(f"linear: a byte past the {used} of the image was written")

	for kind, indices in (("linear", linear_indices(lin[:used], count)),
			("tiled", tiled_indices(til, width, height))):
		problem = judge_pixels(kind, indices, palette, image, transparent)
		if problem:
			problems.append(problem)

	return problems


def case_name(name, transparent):
	return f"{name}, transparent {transparent:04X}"


def judge(images_dir, lines):
	"""The problems of the disc's lines against the images in images_dir, empty when all is right."""
	cases = parse(lines)
	problems = []
	for name in IMAGES:
		image = read_tga(images_dir / f"{name}.tga")
		for transparent in TRANSPARENTS:
			key = case_name(name, transparent)
			case = cases.get((name, transparent))
			if case is None:
				problems.append(f"{key}: the disc printed no case")
				continue
			problems.extend(f"{key}: {p}" for p in judge_case(case, image, transparent))
	return problems


def main():
	parser = argparse.ArgumentParser(description="libtga's colour-mapped decode on the SH-2 (#769, #770).")
	parser.add_argument("reference", nargs="?", help="the reference build of the sdk (its CMakeCache.txt)")
	parser.add_argument("--discs", metavar="DIR",
		help="take the disc from DIR (a kept run's <keep>/build) and build nothing")
	parser.add_argument("--keep", metavar="FOLDER", help="run in this folder and keep it")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()

	if not args.reference and not args.discs:
		parser.print_usage(sys.stderr)
		print("tga_cmap.py: error: one of reference or --discs is required", file=sys.stderr)
		return 2

	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(f"tga_cmap.py: {e}")
		return 2
	print(f"emulator: {run}")
	if run.kind != "native":
		print("tga_cmap.py: --sci-out is the native emulator's (chevoz_headless, #149)", file=sys.stderr)
		return 2

	project = Path(__file__).resolve().parent / DISC
	base = sci_project.folder(args.keep, "janus-tga_cmap-")
	try:
		if args.discs:
			disc_base = Path(args.discs).resolve().parent
		else:
			disc_base = base
			_sdk, entries = sci_project.sdk_folder(args.reference)
			sci_project.build(entries, project, base)

		lines = sci_project.run_disc(run, disc_base, DISC, FRAMES, until=LAST_LINE)
		if LAST_LINE not in lines:
			print("FAIL the program did not reach its end\n" + "\n".join(lines[-5:]))
			return 1

		problems = judge(project, lines)
		for name in IMAGES:
			for transparent in TRANSPARENTS:
				key = case_name(name, transparent)
				mine = [p[len(key) + 2:] for p in problems if p.startswith(key + ":")]
				print(f"{'FAIL' if mine else 'ok  '} {key}")
				for p in mine:
					print(f"     {p}")

		if problems:
			print(f"FAIL {len(problems)} problems")
			return 1
		print("ok")
		return 0
	except sci_project.ProjectError as e:
		print(e)
		return 1
	finally:
		sci_project.remove(args.keep, base)


if __name__ == "__main__":
	sys.exit(main())
