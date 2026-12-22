#!/usr/bin/env python3
"""
Name:         vdp1_erase_cover.py
Description:  The erase cover discs' script (#924): runs sdk/tests/vdp1_erase_cover's three discs on an emulator,
              reads each record from the VDP2 VRAM dump and prints what the frame buffer drawn holds in each band
              when the list ends: the square where it was drawn, and dots of its colour anywhere else in the band,
              left from the frames before. It checks:
              - vdp1_erase_cover: the covering polygon (vdp1_sync_erase_cover_set()) paints the rows the erase
                doesn't reach, so no stale dot is anywhere, on the console and on the emulators;
              - vdp1_erase_cover_area, the control: with the erase area cut to the rows vdp1_sync_erase_rows_get()
                gives, nothing erases the bottom band, so its stale dots must be seen, or the read can't see them
                and the other discs' checks prove nothing;
              - vdp1_erase_cover_none: the OutRunners port's list before #924; on the console the bottom band keeps
                the squares of the frames before, and with --expect-reach (the emulator erases at the console's
                reach, saturn-chevoz#315) it must show the trail too; without it, an emulator that erases the whole
                area at once shows none, which is only noted;
              - on every disc, vdp1_sync_erase_rows_get() against Table 4.5's rows worked out here from projection.py,
                every frame's square whole where it was drawn, and no stale dot in the top band, which the erase
                reaches.
Version:      0.1.0
Created:      21-12-2026
Modified:     21-12-2026
Author:       Sebastian Toyos

    py sdk/tests/vdp1_erase_cover.py build/sdk/tests/vdp1_erase_cover [--disc polygon|none|area] [--expect-reach]
        [emulator options]
"""

import argparse
import pathlib
import re
import sys

import framecheck
import projection

# The disc's program starts near frame 855 (an SDK disc's boot on the native with the console's drive, #832); its 64
# frames take two or three fields each: 1,500 frames cover them with room.
FRAMES = 1500
VDP2_VRAM_SIZE = 0x80000
DISCS = {"polygon": ("vdp1_erase_cover", "EC_COVER_POLYGON"),
	"none": ("vdp1_erase_cover_none", "EC_COVER_NONE"),
	"area": ("vdp1_erase_cover_area", "EC_COVER_AREA")}


def parse_header(path):
	"""The defines of vdp1_erase_cover_test.h."""
	text = pathlib.Path(path).read_text(encoding="utf-8")
	d = {}
	for m in re.finditer(r"^#define\s+(EC_\w+)\s+(0x[0-9A-Fa-f]+|\d+)\b", text, re.M):
		d[m.group(1)] = int(m.group(2), 0)
	# The define is an expression, so it is worked out here
	d["EC_RECORD_WORDS"] = d["EC_W_DONE"] + 1
	return d


def read_record(dump_path, d):
	vram = pathlib.Path(dump_path).read_bytes()
	if len(vram) != VDP2_VRAM_SIZE:
		return None
	off = d["EC_RECORD_OFFSET"]
	return [int.from_bytes(vram[off + 4 * i:off + 4 * i + 4], "big") for i in range(d["EC_RECORD_WORDS"])]


def expected_rows():
	"""The rows the blank's erase reaches, worked out apart from Janus: ST-013-R3 Table 4.5, 58,812 dots over 41 units
	of 8 dots a row. The discs' mode is 320 x 224 without interlace and the emulator NTSC: 179."""
	return min(224, ((projection.ERASE_RASTER_DOTS[320] - projection.ERASE_RASTER_OVERHEAD)
		* (projection.ERASE_FIELD_RASTERS[False] - 224)) // (320 + projection.ERASE_AREA_UNIT))


def check_disc(run, build, out, key, d, expect_reach):
	"""Runs one disc. Returns (fails, notes): what is wrong with its record, and what is worth saying without failing."""
	name, cover = DISCS[key]
	dump = out / ("dump_" + name)
	code, _lines, stderr = framecheck.run_emulator(run, str(build / (name + ".cue")), FRAMES,
		str(out / (name + ".png")), dump_dir=str(dump))
	if code != 0:
		return ["the emulator exited %d: %s" % (code, stderr.strip()[-300:])], []
	words = read_record(dump / "vdp2-vram.bin", d)
	if words is None:
		return ["no VDP2 VRAM dump"], []
	if words[d["EC_W_MAGIC"]] != d["EC_MAGIC"]:
		return ["the record's magic is %08X: the disc didn't write it" % words[d["EC_W_MAGIC"]]], []
	if words[d["EC_W_DONE"]] != d["EC_DONE"]:
		return ["the record has no done mark: the disc didn't finish"], []
	if words[d["EC_W_COVER"]] != d[cover]:
		return ["the record's cover is %d: the wrong disc ran" % words[d["EC_W_COVER"]]], []

	rows, covers = words[d["EC_W_ROWS"]], words[d["EC_W_COVERS"]]
	frames = words[d["EC_W_FRAMES"]]
	top_found, top_stale = words[d["EC_W_TOP_FOUND"]], words[d["EC_W_TOP_STALE"]]
	bottom_found, bottom_stale = words[d["EC_W_BOTTOM_FOUND"]], words[d["EC_W_BOTTOM_STALE"]]
	first = words[d["EC_W_STALE_FIRST"]]
	last = words[d["EC_W_STALE_LAST"]]
	print("%s: rows %d covers %d frames %d top found %d stale %d bottom found %d stale %d first stale %s last stale dots %d"
		% (name, rows, covers, frames, top_found, top_stale, bottom_found, bottom_stale,
			"--" if first == d["EC_NONE"] else "%d" % first, last))

	fails, notes = [], []
	rows_want = expected_rows()
	if rows != rows_want:
		fails.append("vdp1_sync_erase_rows_get() gave %d, Table 4.5 makes %d" % (rows, rows_want))
	if covers != 1:
		fails.append("vdp1_sync_erase_cover_set() returned %d, not 1: the table gives rows to cover" % covers)
	if frames != d["EC_FRAMES"]:
		fails.append("%d of %d frames counted: the draw end interrupt didn't come" % (frames, d["EC_FRAMES"]))
	if top_found != frames:
		fails.append("the square was whole in the top band in %d of %d frames: the read doesn't see the buffer drawn"
			% (top_found, frames))
	if bottom_found != frames:
		fails.append("the square was whole in the bottom band in %d of %d frames: the read doesn't see the buffer drawn"
			% (bottom_found, frames))
	if top_stale != 0:
		fails.append("%d stale dots inside the erase's rows: something else is wrong" % top_stale)

	if key == "polygon":
		if bottom_stale != 0:
			fails.append("%d stale dots under the erase's rows with the covering polygon" % bottom_stale)
	elif key == "area":
		# The control: nothing erases the bottom band, so the read must see its stale dots
		if bottom_stale == 0:
			fails.append("the control: no stale dot under an erase area cut to the erase's rows, so the read can't see"
				" stale dots and the other discs' checks prove nothing")
	else:
		if bottom_stale == 0 and expect_reach:
			fails.append("no trail: the emulator erased past the blank's reach")
		elif bottom_stale == 0:
			notes.append("none: no trail on this emulator, which erases the whole area at once (saturn-chevoz#315); once"
				" it erases only what the blank reaches, run with --expect-reach and this disc must show a trail, as the"
				" console does")
		else:
			notes.append("none: a trail, as on the console")
	return fails, notes


def main(argv=None):
	parser = argparse.ArgumentParser(description="The erase cover discs (#924).")
	parser.add_argument("build", help="the folder with vdp1_erase_cover.cue (build/sdk/tests/vdp1_erase_cover)")
	parser.add_argument("--disc", choices=sorted(DISCS), help="run one disc only (default: all three)")
	parser.add_argument("--expect-reach", action="store_true",
		help="the emulator erases at the console's reach, saturn-chevoz#315: the none disc must show a trail")
	parser.add_argument("--out", default=None, help="output folder (default: <build>/vdp1_erase_cover_out)")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args(argv)

	here = pathlib.Path(__file__).resolve().parent
	d = parse_header(here / "vdp1_erase_cover" / "vdp1_erase_cover_test.h")

	build = pathlib.Path(args.build)
	out = pathlib.Path(args.out) if args.out else build / "vdp1_erase_cover_out"
	out.mkdir(parents=True, exist_ok=True)
	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(str(e), file=sys.stderr)
		return 2
	print("emulator: %s" % run)

	failures, notes = [], []
	for key in ([args.disc] if args.disc else ["polygon", "area", "none"]):
		fails, disc_notes = check_disc(run, build, out, key, d, args.expect_reach)
		failures += ["%s: %s" % (DISCS[key][0], line) for line in fails]
		notes += ["%s: %s" % (DISCS[key][0], line) for line in disc_notes]
		print()

	for line in notes:
		print(line)
	for line in failures:
		print("FAIL " + line)
	if failures:
		print("vdp1_erase_cover: %d failures" % len(failures))
		return 1
	print("vdp1_erase_cover: ok")
	return 0


if __name__ == "__main__":
	sys.exit(main())