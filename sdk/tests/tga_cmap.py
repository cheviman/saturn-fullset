"""
Name:         tga_cmap.py
Description:  libtga's decode on the native emulator: builds sdk/tests/tga_cmap from a reference build of the sdk,
              runs the disc with --sci-out and checks every pixel of what libtga decoded against the image file it
              decoded: colour maps (#769, #770), 15- and 16-bit colours (#775), an odd pixel count (#776), a tiled image
              past 1024 cells (#777).
Version:      0.2.1
Created:      14-12-2026
Modified:     16-12-2026 (0.2.1: frames counted from power on with the console drive's boot, #832),
              14-12-2026
Author:       Sebastian Toyos

The reference is the image file itself (make_images.py's, Truevision TGA 2.0), read here: whatever indices the
decoder writes, each pixel's colour through the decoded palette must be the file's, and the transparent colour's pixels
must be on entry 0, the one the VDPs leave transparent. A colour map of up to 16 entries gives two pixels a byte, a
longer one a byte a pixel.

The control is the sdk before the fixes (main at 56d0b648): its indices stay the file's while its palette swaps the
transparent colour into entry 0, so the pixels of the two entries show each other's colour (#769); 17 colours are
packed in 4 bits (#770); 15- and 16-bit colours come out with their bytes swapped (#775); an odd pixel count returns
one more and takes its last 4 bits from the byte after the image (#776); and a tiled image's cells past the 1024th
land on the first ones (#777).

    py sdk/tests/tga_cmap.py [reference] [--discs DIR] [--keep FOLDER] [emulator options]
"""

import argparse
import struct
import sys
from pathlib import Path

import framecheck
import sci_project

DISC = "tga_cmap"
# SDK discs reach their program near frame 855 with the US BIOS; the lines, about 16 KB at the SCI's 9600 bit/s
# (960 bytes a second), take about 17 seconds more.
FRAMES = 3180
LAST_LINE = "done"
# The lines of the exception screen shown when the program stops half way.
CRASH_LINES = 20

# The images and the colours read as transparent, as main.c has them.
IMAGES = ("colours16", "colours17", "map15", "map16", "odd")
TRANSPARENTS = (0x7C1F, 0x03E0, 0x0000)
TRUE_IMAGES = ("true16", "rle16")
TRUE_TRANSPARENT = 0x7C1F
# The size of the disc's buffers, in pixels, and what each byte holds before the decode.
BUFFER = 128
UNWRITTEN = 0xEE
UNWRITTEN_WORD = 0xEEEE
# The image main.c builds: pixel (x, y) has the index (x // 8 + y // 8) modulo BIG_ENTRIES, and the decode's bytes are
# hashed as h = h * HASH_MUL + c.
BIG_WIDTH = 320
BIG_HEIGHT = 224
BIG_ENTRIES = 16
HASH_MUL = 31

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


def vdp_word(r5, g5, b5):
	"""A colour of 5 bits a channel as the VDPs hold it: blue in bits 14-10, green in 9-5, red in 4-0."""
	return (b5 << 10) | (g5 << 5) | r5


def file_word(data, at):
	"""The VDP word of the 15- or 16-bit colour at data[at]: little-endian, ARRRRRGGGGGBBBBB (TGA 2.0)."""
	value = data[at] | (data[at + 1] << 8)
	return vdp_word((value >> 10) & 31, (value >> 5) & 31, value & 31)


def size_of(data):
	return struct.unpack_from("<H", data, WIDTH_AT)[0], struct.unpack_from("<H", data, HEIGHT_AT)[0]


def read_tga(path):
	"""(width, height, colours, pixels) of an uncompressed colour-mapped TGA: each entry's VDP word and each pixel's
	index, row by row."""
	data = path.read_bytes()
	count = struct.unpack_from("<H", data, CMAP_LENGTH_AT)[0]
	bits = data[CMAP_BITS_AT]
	if data[IMAGE_TYPE_AT] != 1 or bits not in (15, 16, 24) or data[PIXEL_BITS_AT] != 8:
		raise sci_project.ProjectError(f"FAIL {path.name}: not an uncompressed colour-mapped TGA of 15, 16 or 24 bits")
	width, height = size_of(data)
	at = HEADER + data[ID_LENGTH_AT]
	step = (bits + 7) // 8
	colours = []
	for i in range(count):
		if step == 2:
			colours.append(file_word(data, at + 2 * i))
		else:
			b, g, r = data[at + 3 * i:at + 3 * i + 3]
			colours.append(vdp_word(r >> 3, g >> 3, b >> 3))
	pixels = data[at + step * count:at + step * count + width * height]
	return width, height, colours, pixels


def read_true(path):
	"""(width, height, words) of a 16-bit true colour TGA, plain or run-length encoded."""
	data = path.read_bytes()
	if data[IMAGE_TYPE_AT] not in (2, 10) or data[PIXEL_BITS_AT] != 16:
		raise sci_project.ProjectError(f"FAIL {path.name}: not a 16-bit true colour TGA")
	width, height = size_of(data)
	at = HEADER + data[ID_LENGTH_AT]
	words = []
	while len(words) < width * height:
		if data[IMAGE_TYPE_AT] == 2:
			words.append(file_word(data, at))
			at += 2
			continue
		# A packet: its high bit set, one colour repeated; clear, that many colours.
		length = (data[at] & 0x7F) + 1
		if data[at] & 0x80:
			words += [file_word(data, at + 1)] * length
			at += 3
		else:
			words += [file_word(data, at + 1 + 2 * k) for k in range(length)]
			at += 1 + 2 * length
	return width, height, words


def big_hash():
	"""The hash of main.c's image decoded tiled: the cells row by row, each of 64 bytes of one index."""
	h = 0
	for cy in range(BIG_HEIGHT // CELL):
		for cx in range(BIG_WIDTH // CELL):
			index = (cx + cy) % BIG_ENTRIES
			for _ in range(CELL * CELL):
				h = (h * HASH_MUL + index) & 0xFFFFFFFF
	return h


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
	has up to PACKED_ENTRIES entries, else a byte a pixel. An odd count leaves one index over, the padding."""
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
	if len(palette) != count or len(lin) != BUFFER or len(til) != BUFFER:
		problems.append(f"the lines hold {len(palette)} entries and {len(lin)} and {len(til)} bytes, expected "
			f"{count}, {BUFFER} and {BUFFER}")
		return problems

	words = [OPAQUE | c for c in colours]
	if sorted(palette) != sorted(words):
		problems.append("the palette doesn't hold the file's colours, each once")
	elif transparent in colours and palette[0] != (OPAQUE | transparent):
		problems.append(f"entry 0 is {palette[0]:04X}, not the transparent colour")
	elif transparent not in colours and palette != words:
		problems.append("the palette's order changed with no transparent colour in the file")

	# The packed buffer is half the pixels, rounded up, and nothing is written past it.
	packed = count <= PACKED_ENTRIES
	used = (size + 1) // 2 if packed else size
	if any(b != UNWRITTEN for b in lin[used:]):
		problems.append(f"linear: a byte past the {used} of the image was written")
	indices = linear_indices(lin[:used], count)
	if packed and size % 2 and indices[size] != 0:
		problems.append(f"linear: the 4 bits after the last pixel are {indices[size]}, expected 0")

	# The tiled decode writes whole cells only: none of an image smaller than one.
	celled = width % CELL == 0 and height % CELL == 0
	if any(b != UNWRITTEN for b in til[size if celled else 0:]):
		problems.append("tiled: a byte past the image's cells was written")

	for kind, decoded in (("linear", indices), ("tiled", tiled_indices(til, width, height) if celled else None)):
		if decoded is None:
			continue
		problem = judge_pixels(kind, decoded, palette, image, transparent)
		if problem:
			problems.append(problem)

	return problems


def judge_true(lines, name, image):
	"""The problems of a true colour image's lines."""
	width, height, words = image
	size = width * height
	for i, line in enumerate(lines[:-1]):
		fields = line.split()
		if fields[:2] == ["true", name]:
			pixels = [int(f, 16) for f in lines[i + 1].split()[1:]]
			break
	else:
		return ["the disc printed no case"]
	problems = []
	if int(fields[2]) != size:
		problems.append(f"the decode returned {fields[2]}, expected {size}")
	# The transparent colour is written as 0, every other with bit 15 set.
	want = [0 if w == TRUE_TRANSPARENT else OPAQUE | w for w in words]
	want += [UNWRITTEN_WORD] * (BUFFER - size)
	if len(pixels) != BUFFER:
		return problems + [f"the line holds {len(pixels)} words, expected {BUFFER}"]
	bad = next((p for p in range(BUFFER) if pixels[p] != want[p]), None)
	if bad is not None:
		problems.append(f"word {bad} is {pixels[bad]:04X}, expected {want[bad]:04X}")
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
	for name in TRUE_IMAGES:
		problems.extend(f"{name}: {p}" for p in judge_true(lines, name, read_true(images_dir / f"{name}.tga")))
	want = f"big 0 {big_hash():08X}"
	got = next((line for line in lines if line.startswith("big ")), "no line")
	if got != want:
		problems.append(f"big: {got}, expected {want}")
	if any(line == "error Unknown error" for line in lines) or not any(line.startswith("error ") for line in lines):
		problems.append("error: the alignment error has no text")
	return problems


def main():
	parser = argparse.ArgumentParser(description="libtga's decode on the SH-2 (#769, #770, #775, #776, #777).")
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
		# A program that stopped half way (an address error on the old sdk) is still judged on what it printed.
		stopped = LAST_LINE not in lines
		if stopped:
			print("FAIL the program did not reach its end\n" + "\n".join(lines[-CRASH_LINES:]))

		problems = judge(project, lines)
		keys = [case_name(name, transparent) for name in IMAGES for transparent in TRANSPARENTS]
		for key in keys + list(TRUE_IMAGES) + ["big", "error"]:
			mine = [p[len(key) + 2:] for p in problems if p.startswith(key + ":")]
			print(f"{'FAIL' if mine else 'ok  '} {key}")
			for p in mine:
				print(f"     {p}")

		if problems or stopped:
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
