#!/usr/bin/env python3
"""
Name:         vdp1_interval.py
Description:  The interval discs' script (#1060, #1063, #1066): runs sdk/tests/vdp1_interval's three discs on an emulator and
              reads their records from the VDP2 VRAM dump. It checks, after vdp1_sync_interval_set():
              - double: in double-density interlace, 60 lists of most of a field begun in its middle all end, with the
                variable mode and with the fixed one, which takes its interval and a field more; the control, FBCR
                written after the call as the VBLANK-OUT handler did before #1060, ends none;
              - erase: the first list of the variable mode is drawn in a buffer with none of the dots both buffers were
                filled with; the control, set with VDP1_SYNC_MODE_CHANGE_ONLY, finds every one the list doesn't cover.
                So is the fixed mode's, set in the display; set in the V blank it finds them all, as its header says,
                and the call returns with that blank and not a field later;
              - busy: a mode set with a list synced and still drawing ends its sync, with one render callback, and the
                lists after it end, from and to each mode.
              Before #1060 and #1063: double's variable mode ends no list, erase finds every dot, and busy stops at its
              third step, the variable mode set over itself. Before #1066, erase's fixed mode finds every dot.
Version:      0.2.0
Created:      26-12-2026
Modified:     26-12-2026 (0.2.0: the fixed mode's first list, #1066)
Author:       Sebastian Toyos

    py sdk/tests/vdp1_interval.py build/sdk/tests/vdp1_interval [--disc double|erase|busy] [--out FOLDER]
        [emulator options]
"""

import argparse
import pathlib
import re
import sys

import framecheck

# The program starts near frame 855 (#832). The double disc takes the longest: 60 lists of 2, 2 and 4 fields.
FRAMES = 1700
VDP2_VRAM_SIZE = 0x80000
DISCS = ("double", "erase", "busy")


def parse_header(path):
	"""The numbers vdp1_interval_test.h defines, and VI_BUSY_PAIRS."""
	text = pathlib.Path(path).read_text(encoding="utf-8")
	d = {m.group(1): int(m.group(2), 0)
		for m in re.finditer(r"^#define\s+(VI_\w+)\s+(0x[0-9A-Fa-f]+|\d+)\b", text, re.M)}
	pairs = re.search(r"^#define\s+VI_BUSY_PAIRS\s+(.*)$", text, re.M).group(1)
	d["VI_BUSY_PAIRS"] = [tuple(int(n) for n in p) for p in re.findall(r"\{\s*(-?\d+),\s*(-?\d+)\s*\}", pairs)]
	return d


def read_record(path, d):
	vram = pathlib.Path(path).read_bytes()
	if len(vram) != VDP2_VRAM_SIZE:
		return None
	words = [int.from_bytes(vram[at:at + 4], "big")
		for at in range(d["VI_RECORD_OFFSET"], d["VI_RECORD_OFFSET"] + 4 * (d["VI_W_DONE"] + 1), 4)]
	return words if words[d["VI_W_MAGIC"]] == d["VI_MAGIC"] and words[d["VI_W_DONE"]] == d["VI_DONE"] else None


def check(name, words, d):
	"""(ok, line) for each of the disc's steps."""
	steps = [words[d["VI_W_STEPS"] + d["VI_STEP_WORDS"] * k:][:d["VI_STEP_WORDS"]] for k in range(d["VI_STEPS_MAX"])]
	if name == "double":
		lists = d["VI_LISTS"]
		for (what, fields), (ended, least, most, _) in zip((("variable", None), ("fixed 1", 2), ("fixed 3", 4)), steps):
			ok = ended == lists and (fields is None or least == most == fields)
			yield ok, "%s: %d of %d lists ended, %d to %d fields each%s" % (what, ended, lists, least, most,
				"" if fields is None else ", and %d is its interval" % fields)
		ended = steps[d["VI_DOUBLE_CONTROL"]][0]
		yield ended == 0, "the control, FBCR in the 1-cycle mode: %d lists ended, and none may" % ended
	elif name == "erase":
		width, rows = d["VI_SCREEN_WIDTH"], words[d["VI_W_ROWS"]]
		whole = width * d["VI_SCREEN_HEIGHT"]
		for what, step in (("variable", 0), ("fixed 1", d["VI_ERASE_FIXED"])):
			top, bottom, filled, fields = steps[step]
			yield (top, bottom, filled, fields) == (0, 0, whole, 1), "%s: of %d dots filled, the first list's buffer holds " \
				"%d in rows 0-%d and %d under them; the call saw %d V blanks begin" % (what, filled, top, rows - 1, bottom,
				fields)
		top, bottom, filled, fields = steps[d["VI_ERASE_CONTROL"]]
		yield (top, bottom, filled) == (width * rows, 0, whole), "the control, with no erase: %d, and %d must be there" % (
			top, width * rows)
		top, bottom, filled, fields = steps[d["VI_ERASE_FIXED_VBLANK"]]
		yield (top, bottom, filled, fields) == (width * rows, 0, whole, 0), "fixed 1 set in the V blank, with no erase: " \
			"%d, and %d must be there; the call saw %d V blanks begin" % (top, width * rows, fields)
	else:
		for (before, after), (ended, callbacks, lists, _) in zip(d["VI_BUSY_PAIRS"], steps):
			ok = (ended, callbacks, lists) == (1, 1, d["VI_BUSY_LISTS"])
			yield ok, "%d over %d: the sync %s, %d callbacks, %d of %d lists after it" % (after, before,
				"ended" if ended else "never ended", callbacks, lists, d["VI_BUSY_LISTS"])


def main(argv=None):
	parser = argparse.ArgumentParser(description="The interval discs (#1060, #1063).")
	parser.add_argument("build", help="the folder with the discs (build/sdk/tests/vdp1_interval)")
	parser.add_argument("--disc", choices=DISCS, default=None, help="one disc (default: the three)")
	parser.add_argument("--out", default=None, help="output folder (default: <build>/vdp1_interval_out)")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args(argv)

	d = parse_header(pathlib.Path(__file__).resolve().parent / "vdp1_interval" / "vdp1_interval_test.h")
	build = pathlib.Path(args.build)
	out = pathlib.Path(args.out) if args.out else build / "vdp1_interval_out"
	out.mkdir(parents=True, exist_ok=True)
	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(str(e), file=sys.stderr)
		return 2
	print("emulator: %s" % run)

	failures = 0
	for name in (args.disc,) if args.disc else DISCS:
		dump = out / name
		code, _lines, stderr = framecheck.run_emulator(run, str(build / ("vdp1_interval_%s.cue" % name)), FRAMES,
			str(out / (name + ".png")), dump_dir=str(dump))
		words = read_record(dump / "vdp2-vram.bin", d) if code == 0 else None
		if words is None:
			print("FAIL %s: no whole record, the disc didn't finish %s" % (name, stderr.strip()[-300:]))
			failures += 1
			continue
		for ok, line in check(name, words, d):
			failures += not ok
			print("%s %s: %s" % ("ok  " if ok else "FAIL", name, line))
	print("vdp1_interval: %s" % ("FAIL %d" % failures if failures else "ok"))
	return 1 if failures else 0


if __name__ == "__main__":
	sys.exit(main())
