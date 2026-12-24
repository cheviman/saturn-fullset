#!/usr/bin/env python3
"""
Name:         codec_bounds.py
Description:  A damaged Cinepak picture or FILM header writes nothing past what the program gave (#936)
Version:      0.1.0
Created:      24-12-2026
Modified:     24-12-2026
Author:       Sebastian Toyos

    py sdk/tests/codec_bounds.py <build> [--keep FOLDER] [--sources FOLDER] [--emulator native|PATH] [--config INI]
        [--bios us|eur|jp|PATH] [--bios-dir DIR]

<build> is the sdk's build tree: its toolchain and host tools build sdk/tests/codec_bounds, a project outside sdk/, in a
temporary folder (or --keep's). The pictures and the movies are made here and in main.c: sound ones, a picture wider and
taller than the output and one longer than the line, movies whose header is too, an entry's size just past the file's room, a place just past it, a
header as large as the buffer, and one whose size wraps when it is rounded up to sectors. What is refused leaves the
guard bytes as they were.

The controls are the same disc with libcodec's cinepak.c or film.c without one of the checks, whose lines must differ.
--sources gives another libcodec folder, such as one before the checks, to run instead of the tree's: it is a control
too, and passes when a line differs.
"""

import argparse
import struct
import sys
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

import framecheck
import sci_project

CODEC = Path(__file__).resolve().parents[2] / "sdk" / "janus" / "libcodec"
WIDTH, HEIGHT = 32, 16
BUFFER = 65536
FRAMES = 6000

# main.c's lines. The inside is 2 bytes a pixel of what the output and the picture have in common.
WANT = (
	"exact: returned 1, inside 1024, outside 0",
	"wider: returned 0, inside 0, outside 0",
	"taller: returned 0, inside 0, outside 0",
	"line: returned 0, inside 0, outside 0",
	f"odd: returned 1, inside {30 * 13 * 2}, outside 0",
	f"rounded: returned 1, inside {31 * 13 * 2}, outside 0",
	"GOOD.CPK: returned 2048, taken, outside 0",
	"SIZE.CPK: returned 0, refused, outside 0",
	"PLACE.CPK: returned 0, refused, outside 0",
	"LIMIT.CPK: returned 0, refused, outside 0",
	"WRAP.CPK: returned 0, refused, outside 0",
	"exact, not read: output set, movie plays",
	"GOOD.CPK: returned 1, inside 1024, outside 0",
	"exact, read: output set, movie plays",
	"GOOD.CPK: returned 1, inside 1024, outside 0",
	"a larger picture: output set, movie plays",
	"WIDE.CPK: returned 1, inside 0, outside 0",
	"larger, not read: output set, movie failed",
	"LONG.CPK: returned 0, inside 0, outside 0",
	"larger, read: output refused, movie plays",
	"LONG.CPK: returned 1, inside 0, outside 0",
	"taller, not read: output set, movie failed",
	"TALL.CPK: returned 0, inside 0, outside 0",
	"taller, read: output refused, movie plays",
	"TALL.CPK: returned 1, inside 0, outside 0",
	"CPK size -1: NULL",
)

# A control: the file, what it loses and what it has instead, and the case whose line must differ.
CONTROLS = {
	"width": ("cinepak.c", "BLOCKS(picture_width) > BLOCKS(width_max) || ", "", "wider"),
	"height": ("cinepak.c", " || BLOCKS(picture_height) > BLOCKS(height_max)", "", "taller"),
	"line": ("cinepak.c", " ||\n\t    width > line_bytes / decoder->pixels", "", "line"),
	"edge": ("cinepak.c", "const bool edge = edges && ((column >= whole_columns) || (row >= whole_rows));",
		"const bool edge = edges && false;", "odd"),
	"lines": ("film.c", "film->header->height <= lines && ", "(void)lines, ", "TALL.CPK"),
	"start": ("film.c", "\t    (film->to != NULL && !_fits(film, film->line_bytes, film->lines)) ||", "\t   ", "TALL.CPK"),
	"room": ("film.c", "entries[i].size > room || ", "", "SIZE.CPK"),
	"wrap": ("film.c", " || film->size > FILE_SIZE_MAX", "", "WRAP.CPK"),
}
# The file's size, the header's and the header's rounded up each stop the one that wraps: that control loses the three.
WRAP_TOO = ("\t    header->size > film->buffer_size ||\n", "\tif (kept > film->buffer_size) {\n\t\treturn 0;\n\t}\n")


def picture(width, height):
	"""A key picture of one strip, all of V1's first entry."""
	blocks = bytes(((width + 3) // 4) * ((height + 3) // 4))
	chunks = b"\x22\0" + struct.pack(">H", 10) + b"\xFF\xFF\xFF\xFF\0\0" + b"\x32\0" + struct.pack(">H", 4 + len(blocks)) + blocks
	strip = b"\x10\0" + struct.pack(">HHHHH", 12 + len(chunks), 0, 0, height, width) + chunks
	return b"\0" + (10 + len(strip)).to_bytes(3, "big") + struct.pack(">HHH", width, height, 1) + strip


def movie(data, size=None, place=0, header=None, count=1, fill=0, pixels=(WIDTH, HEIGHT)):
	"""A FILM file of 32x16 pixels: one entry of data, with another size or place in its table, or another header size."""
	width, height = pixels
	real = 64 + 16 + fill
	table = struct.pack(">IIII", place, len(data) if size is None else size, 0, 1)
	return (struct.pack(">4sI4sI", b"FILM", real if header is None else header, b"1.09", 0)
		+ struct.pack(">4sI4sIIBBBBHxxI", b"FDSC", 32, b"cvid", height, width, 24, 0, 0, 0, 0, 0)
		+ struct.pack(">4sIII", b"STAB", 32, 30, count) + table + bytes(fill) + data)


def make_movies(folder):
	folder.mkdir(parents=True, exist_ok=True)
	good = picture(WIDTH, HEIGHT)
	files = {
		"GOOD.CPK": movie(good),
		"WIDE.CPK": movie(picture(2 * WIDTH, 3 * HEIGHT)),
		"LONG.CPK": movie(picture(2 * WIDTH, HEIGHT), pixels=(2 * WIDTH, HEIGHT)),
		"TALL.CPK": movie(picture(WIDTH, 3 * HEIGHT), pixels=(WIDTH, 3 * HEIGHT)),
		"SIZE.CPK": movie(good, size=len(good) + 1),
		"PLACE.CPK": movie(good, place=1),
		"LIMIT.CPK": movie(good, fill=BUFFER - 80),
		"WRAP.CPK": movie(good, header=0xFFFFF801, count=0),
	}
	for name, data in files.items():
		(folder / name).write_bytes(data)


def control_sources(base, name):
	"""libcodec's folder with one check less."""
	file, old, new, _case = CONTROLS[name]
	folder = base / "sources" / name
	folder.mkdir(parents=True, exist_ok=True)
	for source in [*CODEC.glob("*.h"), CODEC / "cinepak.c", CODEC / "film.c"]:
		text = source.read_text(encoding="utf-8")
		if source.name == file:
			for piece, other in [(old, new), *((check, "") for check in WRAP_TOO if name == "wrap")]:
				if text.count(piece) != 1:
					raise sci_project.ProjectError(f"FAIL: {file} doesn't have the check of the control {name} once")
				text = text.replace(piece, other)
		(folder / source.name).write_text(text, encoding="utf-8", newline="\n")
	return folder


def main():
	parser = argparse.ArgumentParser(description="Damaged Cinepak movies write nothing outside (#936).")
	parser.add_argument("build", help="the sdk's build tree")
	parser.add_argument("--keep", metavar="FOLDER", help="build and run there and leave it")
	parser.add_argument("--sources", metavar="FOLDER", help="another libcodec folder, as the only control")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()
	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(f"codec_bounds: {e}")
		return 2

	base = None
	try:
		_sdk, entries = sci_project.sdk_folder(args.build)
		base = sci_project.folder(args.keep, "janus-codec-bounds-")
		make_movies(base / "files")
		if args.sources:
			discs = {"codec_bounds_other": (Path(args.sources).resolve(), None)}
		else:
			discs = {"codec_bounds": (CODEC, None)}
			discs.update({f"codec_bounds_{name}": (control_sources(base, name), CONTROLS[name][3]) for name in CONTROLS})
		listed = ";".join(f"{disc}={folder.as_posix()}" for disc, (folder, _case) in discs.items())
		sci_project.build(entries, Path(__file__).resolve().parent / "codec_bounds", base,
			[f"-DCODEC_BOUNDS_DISCS={listed}", f"-DCODEC_BOUNDS_FILES={(base / 'files').as_posix()}"])
		with ThreadPoolExecutor(max_workers=4) as pool:
			printed = dict(zip(discs, pool.map(
				lambda disc: sci_project.run_disc(run, base, disc, FRAMES, until="end"), discs)))
	except sci_project.ProjectError as e:
		print(e)
		return 1
	finally:
		if base is not None:
			sci_project.remove(args.keep, base)

	failed = 0
	for disc, (_folder, case) in discs.items():
		lines = printed[disc]
		got = lines[lines.index("start") + 1:] if "start" in lines else []
		got = got[:got.index("end")] if "end" in got else got + ["(no end)"]
		wrong = [(w, g) for w, g in zip(WANT, got + ["(none)"] * len(WANT)) if w != g] + [("(none)", g) for g in got[len(WANT):]]
		if disc == "codec_bounds":
			failed += bool(wrong)
			print(f"{'FAIL' if wrong else 'ok  '} {disc}: {len(WANT) - len(wrong)} of {len(WANT)} lines")
		else:
			own = [w for w, _g in wrong if case is None or w.startswith(case)]
			failed += not own
			print(f"{'ok  ' if own else 'FAIL'} {disc}: {len(wrong)} lines differ")
		for w, g in wrong[:12]:
			print(f"     must be: {w}\n     is:      {g}")
	print("PASS" if failed == 0 else f"FAIL {failed}")
	return 1 if failed else 0


if __name__ == "__main__":
	sys.exit(main())
