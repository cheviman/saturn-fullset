# Name:         cc_ratio.py
# Description:  The colour calculation ratio sweep (#169): runs the cc_ratio disc on an emulator at two frames, a
#               page each, and lists the value of every patch beside what the manual's table and titan.c's
#               reading predict (cc_ratio.h). The console judged them (#169, photos of 04-12-2026): every
#               mid-tone patch, layers and sprites, matched the table's strip, so each patch must be the
#               table's value, (31 - n) : (n + 1) in 32nds, rounded either way (a photo can't tell one level
#               of 255, so the rounding stays open). It also checks that every strip and white balance grey is
#               the colour the program wrote, the back screen is its two greys, and both pages were seen. With
#               --control, the control disc's patches must be the top image as it is.
#               Before #316 the native failed the control's sprite patches of row A: palette sprites in colour
#               RAM mode 2 lost their low 3 bits and read 248 for 255. Before #169's fix it failed every
#               patch: it blended with titan.c's 8-bit alpha, one step above the table, ratio 0 opaque.
# Version:      0.2.0
# Created:      29-11-2026
# Modified:     04-12-2026
# Author:       Sebastian Toyos
#
#   py sdk/tests/cc_ratio/cc_ratio.py build/sdk/tests/cc_ratio/cc_ratio.cue
#   py sdk/tests/cc_ratio/cc_ratio.py build/sdk/tests/cc_ratio/cc_ratio_control.cue --control

import argparse
import math
import os
import pathlib
import re
import sys

sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
import framecheck

HERE = pathlib.Path(__file__).resolve().parent
# The dots left out at each edge of a box before reading it, so an off-by-one edge doesn't count.
INSET = 2
# titan.c's reading, the native's before #169 (main.c's NATIVE strip): 6-bit alpha, opaque at 3FH, 8-bit
# (alpha6 << 2) + 3.
NATIVE_ALPHA6_OPAQUE = 0x3F
NATIVE_ALPHA8_SHIFT = 2
NATIVE_ALPHA8_LOW = 3
CHANNEL_MAX = 255
# A marker square is lit when its centre is brighter than this.
MARK_LIT = 128
# Where the back screen is read on each row: left of every column (the first starts at CC_RATIO_SPRITE_LEFT).
BACK_PROBE_X = 4


def defines():
	"""cc_ratio.h's #define CC_RATIO_<NAME> <integer> lines, as a dict without the prefix."""
	values = {}
	for line in (HERE / "cc_ratio.h").read_text(encoding="utf-8").splitlines():
		m = re.match(r"#define\s+CC_RATIO_(\w+)\s+(-?\d+)\s*$", line)
		if m:
			values[m.group(1)] = int(m.group(2))
	return values


def manual_exact(d, top, second, n):
	"""The manual's table (ST-058-R2 pp. 243-244): top : second = (31 - n) : (n + 1), in 32nds."""
	return (top * (d["MAX"] - n) + second * (n + 1)) / d["STEPS"]


def manual_strip(d, top, second, n):
	"""What the program draws for the manual's reading: the nearest level (main.c's _manual)."""
	return (top * (d["MAX"] - n) + second * (n + 1) + d["STEPS"] // 2) // d["STEPS"]


def native(d, top, second, n):
	"""titan.c's reading, the native's before #169 (main.c's _native): the console rejected it."""
	alpha6 = ((d["MAX"] - n) << 1) + 1
	if alpha6 >= NATIVE_ALPHA6_OPAQUE:
		return top
	a = (alpha6 << NATIVE_ALPHA8_SHIFT) + NATIVE_ALPHA8_LOW
	return (top * a) // CHANNEL_MAX + (second * (CHANNEL_MAX - a)) // CHANNEL_MAX


def third(d, top, second, n):
	"""(32 - n) : n in 32nds, within a level of the native's reading."""
	return (top * (d["STEPS"] - n) + second * n) / d["STEPS"]


def rows(d):
	"""Row A and row B: (name, top, second as 8 bits, layer y, sprite y)."""
	widen = d["BACK_WIDEN_SHIFT"]
	return [
		("A", d["TOP_A"], d["BACK5_A"] << widen, d["LAYER_A_Y"], d["SPRITE_A_Y"]),
		("B", d["TOP_B"], d["BACK5_B"] << widen, d["LAYER_B_Y"], d["SPRITE_B_Y"]),
	]


def boxes(d, page):
	"""Every box of a page: (sweep, column, row name, ratio, part, x, y, w, h, top, second), part one of patch,
	manual, native."""
	out = []
	sw, pw, rh = d["STRIP_W"], d["PATCH_W"], d["ROW_H"]
	layer = [d["PAGE%d_NBG%d" % (page, k)] for k in range(d["LAYERS"])]
	sprite = [d["SPRITE%d" % k] for k in range(d["SPRITES"])]
	for name, top, second, ly, sy in rows(d):
		for sweep, ratios, left, pitch, y in (("layer", layer, d["LAYER_LEFT"], d["LAYER_PITCH"], ly),
		                                      ("sprite", sprite, d["SPRITE_LEFT"], d["SPRITE_PITCH"], sy)):
			for col, n in enumerate(ratios):
				x = left + col * pitch
				for part, px, w in (("manual", x, sw), ("patch", x + sw, pw), ("native", x + sw + pw, sw)):
					out.append((sweep, col, name, n, part, px, y, w, rh, top, second))
	return out


def read_box(w, rgba, x, y, bw, bh):
	"""The colours inside a box (less INSET at each edge), as a set of (r, g, b)."""
	seen = set()
	for yy in range(y + INSET, y + bh - INSET):
		for xx in range(x + INSET, x + bw - INSET):
			k = (yy * w + xx) * 4
			seen.add((rgba[k], rgba[k + 1], rgba[k + 2]))
	return seen


def page_of(d, w, rgba):
	"""The page the marker shows: lit squares less one."""
	lit = 0
	for m in range(d["PAGES"]):
		x = d["MARK_X"] + m * d["MARK_PITCH"] + d["MARK_SIDE"] // 2
		y = d["MARK_Y"] + d["MARK_SIDE"] // 2
		k = (y * w + x) * 4
		if rgba[k] > MARK_LIT:
			lit += 1
	return lit - 1


def main():
	parser = argparse.ArgumentParser(description="Run the cc_ratio disc and list each patch against the two readings.")
	parser.add_argument("cue", help="cc_ratio.cue or cc_ratio_control.cue")
	parser.add_argument("--control", action="store_true", help="the control disc: every patch must be its top image")
	parser.add_argument("--out", metavar="DIR", help="where the frames go (default: beside the disc)")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()

	d = defines()
	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print("FAIL %s" % e)
		return 2
	cue = pathlib.Path(args.cue)
	out = pathlib.Path(args.out) if args.out else cue.parent
	out.mkdir(parents=True, exist_ok=True)

	faults = []
	results = {}
	pages_seen = set()
	for frames in (d["FRAMES_FIRST"], d["FRAMES_SECOND"]):
		png = out / ("%s.f%d.png" % (cue.stem, frames))
		code, lines, stderr = framecheck.run_emulator(run, cue, frames, png)
		if code != 0 or not png.is_file():
			print("FAIL the emulator wrote no frame at %d (exit %d): %s" % (frames, code, stderr.strip()[-400:]))
			return 1
		w, h, rgba = framecheck.read_rgba(str(png))
		page = page_of(d, w, rgba)
		if page < 0 or page >= d["PAGES"]:
			faults.append("frame %d: no page marker lit" % frames)
			continue
		pages_seen.add(page)
		print("frame %d: page %d (%s)" % (frames, page, png))

		for sweep, col, row, n, part, x, y, bw, bh, top, second in boxes(d, page):
			seen = read_box(w, rgba, x, y, bw, bh)
			where = "page %d %s column %d row %s ratio %d %s" % (page, sweep, col, row, n, part)
			if part == "patch":
				if len(seen) != 1:
					faults.append("%s: not one colour: %s" % (where, sorted(seen)))
					continue
				rgb = seen.pop()
				# The sprite sweep is the same on both pages: it must read the same.
				key = (sweep, row, n, page if sweep == "layer" else None)
				if key in results and results[key] != rgb:
					faults.append("%s: %s, but %s on the other page" % (where, rgb, results[key]))
				results[key] = rgb
				if args.control:
					if rgb != (top, top, top):
						faults.append("%s: the control's patch is %s, not its top image %d" % (where, rgb, top))
					continue
				exact = manual_exact(d, top, second, n)
				allowed = {math.floor(exact), math.ceil(exact)}
				if rgb[0] != rgb[1] or rgb[1] != rgb[2] or rgb[0] not in allowed:
					faults.append("%s: %s, not the table's %.2f (the console's reading, #169)" % (where, rgb, exact))
				continue
			want = manual_strip(d, top, second, n) if part == "manual" else native(d, top, second, n)
			if seen != {(want, want, want)}:
				faults.append("%s: the strip reads %s, the program wrote %d" % (where, sorted(seen), want))

		wb = [d["WB%d" % i] for i in range(d["WB_COUNT"])]
		for i, g in enumerate(wb):
			seen = read_box(w, rgba, d["WB_LEFT"] + i * d["WB_PITCH"], d["WB_Y"], d["COLUMN_W"], d["WB_H"])
			if seen != {(g, g, g)}:
				faults.append("page %d white balance %d: reads %s" % (page, g, sorted(seen)))
		# The back screen between the columns: each row's second image as it is.
		for name, top, second, ly, sy in rows(d):
			for y in (ly, sy):
				k = ((y + d["ROW_H"] // 2) * w + BACK_PROBE_X) * 4
				if (rgba[k], rgba[k + 1], rgba[k + 2]) != (second, second, second):
					faults.append("page %d back screen row %s at y %d: reads %s, not %d" %
					              (page, name, y, (rgba[k], rgba[k + 1], rgba[k + 2]), second))

	if pages_seen != set(range(d["PAGES"])):
		faults.append("pages seen %s, not all %d: move CC_RATIO_FRAMES_*" % (sorted(pages_seen), d["PAGES"]))

	print()
	print("| sweep | row | n | emulator | manual (31-n):(n+1) | titan.c (before #169) | (32-n):n |")
	print("|---|---|---|---|---|---|---|")
	tops = {name: (top, second) for name, top, second, _, _ in rows(d)}
	for (sweep, row, n, page), rgb in sorted(results.items(), key=lambda kv: (kv[0][0], kv[0][1], kv[0][2])):
		top, second = tops[row]
		value = rgb[0] if rgb[0] == rgb[1] == rgb[2] else rgb
		print("| %s%s | %s | %d | %s | %.2f | %d | %.2f |" % (sweep, "" if page is None else " (page %d)" % page,
		      row, n, value, manual_exact(d, top, second, n), native(d, top, second, n), third(d, top, second, n)))
	print()
	for f in faults:
		print("FAIL %s" % f)
	if faults:
		return 1
	print("PASS the strips, greys, back screen and pages are as written%s" %
	      ("; every control patch is its top image" if args.control else "; every patch is the table's"))
	return 0


if __name__ == "__main__":
	sys.exit(main())
