# Name:         planes.py
# Description:  The scroll planes test (#122): runs each planes disc and checks the VDP2 registers, VDP2 VRAM,
#               colour RAM and the frame it leaves against what planes_rules.py works out from scenes.h alone
#               (the frame here, by the same rules). No expectation comes from a frame that was looked at. The
#               controls: the palette disc must fail on the changed map entry's dots only, the assert disc
#               with the layer's assert on the screen. #309: the frame is worked out at 8 bits a channel and
#               checked at 8 bits too, beside framecheck's 5: colour RAM mode 2's colours have 8 (Figure 3.9), and a
#               5-bit colour reaches the output with three 0 bits under it (3.4, p. 43). #344: an assert's screen must
#               leave dbgio's reads only in the cycle patterns.
# Version:      0.2.0
# Created:      23-11-2026
# Modified:     28-12-2026 (0.2.0: screens of 640 and 704 dots and the planes of two pages across, #1143); 16-12-2026 (0.1.4: frames counted from power on with the console drive's boot, #832),
#               29-11-2026
# Author:       Sebastian Toyos

import argparse
import json
import math
import os
import pathlib
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "layer2d"))
sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
import chipcheck
import framecheck
import planes_rules

# SDK discs leave the BIOS at about frame 855, and the scroll path takes 2 * SCENE_PATH_STEPS frames after it.
FRAMES = 1380
# What Janus's _assert writes first (libc/exit/assert.c).
ASSERTION = "Assertion"
# The scene the #125 assert controls draw (main.c's PLANES_CONTROL_REDUCTION_SCENE).
REDUCTION_SCENE = 9
# fix16_t's one dot (gamemath/fix16.h).
FIX16_ONE = 0x10000
# ST-058-R2 Figure 4.18 (p. 111): an 11-bit colour RAM address; colour RAM mode 1 holds 2048 entries (p. 43), and
# in modes 0 and 2 the address's top bit is ignored (Figure 10.2's note, p. 214; p. 217).
CRAM_ADDRESS_MASK = 0x7FF
CRAM_ADDRESS_MASK_1024 = 0x3FF
# The 5-bit channels of RGB555 reach the output with three 0 bits under them (3.4, p. 43; Figure 10.6, p. 219).
WIDEN_5 = chipcheck.WIDEN_5
# The 2048-colour dot is the 16-bit dot's bits 10-0 (Table 4.1, p. 53).
DOT_2048_MASK = 0x7FF
# RGB dots: MSB 0 is the transparent code (p. 57); 32,768 colours are 5-bit red, green, blue from bit 0, 16,770,000
# 8-bit ones (Figure 10.6, p. 219).
RGB15_MSB = 0x8000
RGB24_MSB = 0x80000000


def _rgb555(word):
	"""An RGB555 word as the 8-bit channels it reaches the output with (3.4, p. 43)."""
	return ((word & 0x1F) << WIDEN_5, ((word >> 5) & 0x1F) << WIDEN_5, ((word >> 10) & 0x1F) << WIDEN_5)


def _rgb888(word):
	"""#309: a colour RAM mode 2 entry or a 16,770,000-colour dot: red bits 7-0, green 15-8, blue 23-16 (Figure 3.9,
	p. 44; Figure 10.6, p. 219)."""
	return (word & 0xFF, (word >> 8) & 0xFF, (word >> 16) & 0xFF)


def _dot_code(words, bits, index):
	"""The index-th dot of a run of dots packed into big-endian 32-bit words, the leftmost in the top bits."""
	bit = index * bits
	word = words[bit // 32]
	return (word >> (32 - bits - bit % 32)) & ((1 << bits) - 1)


def _colour(p, lay, code, palette_index):
	#? Figure 4.18 (p. 111) gives a bit map dot's colour code; Figures 10.3 and 10.4, a scroll dot's colour RAM
	#? address, are pictures our copy lost: cells take it as Table 4.6's palette bits say.
	"""The 8-bit RGB of a dot's code, or None for the transparent code (p. 57) when the plane isn't opaque."""
	c = p["colours"]
	if c in (32768, 16770000):
		msb = RGB15_MSB if c == 32768 else RGB24_MSB
		if not code & msb and not p["opaque"]:
			return None
		if c == 32768:
			return _rgb555(code)
		return _rgb888(code)
	if code == 0 and not p["opaque"]:
		return None
	if c == 16:
		entry = (palette_index << 4) | code
	elif c == 256:
		entry = (palette_index << 8) | code  # palette number bits 6-4 = the index
	else:
		entry = code & DOT_2048_MASK
	mode = p["cram_mode"]
	address = (lay["cram_region"] + entry) & (CRAM_ADDRESS_MASK if mode == 1 else CRAM_ADDRESS_MASK_1024)
	word = p["palettes"][address - lay["cram_region"]]
	return _rgb888(word) if mode == planes_rules.CRAM_MODE_RGB888 else _rgb555(word)


def dot(p, lay, X, Y):
	"""The colour plane dot (X, Y) shows, or None when transparent."""
	if p["kind"] == "bitmap":
		bw, bh = lay["bitmap_w"], lay["bitmap_h"]
		x, y = X % bw, Y % bh
		if x >= p["picture_w"] or y >= p["picture_h"]:
			return _colour(p, lay, 0, 0)
		code = _dot_code(p["picture"], p["bits"], y * p["picture_w"] + x)
		return _colour(p, lay, code, 0)
	td = p["tile_dots"]
	cell = planes_rules.map_entry(p, X // td, Y // td)
	tile, palette, flags = cell & 0xFFFF, (cell >> 16) & 0xFF, (cell >> 24) & 0xFF
	u, v = X % td, Y % td
	if flags & 0x01:  # flip H (Table 4.7, p. 75)
		u = td - 1 - u
	if flags & 0x02:  # flip V
		v = td - 1 - v
	cell_words = 64 * p["bits"] // 32
	# #1143: a tile set the program writes repeats its table's tiles.
	if p.get("tile_repeat"):
		tile %= p["tile_repeat"]
	first = tile * (4 if p["big"] else 1) * cell_words
	if p["big"]:  # Figure 4.7 (p. 59): top left, top right, bottom left, bottom right
		first += ((v // 8) * 2 + (u // 8)) * cell_words
	code = _dot_code(p["tiles"][first:first + cell_words], p["bits"], (v % 8) * 8 + u % 8)
	return _colour(p, lay, code, palette)


def _floor_dots(raw):
	return raw // FIX16_ONE


# #125: a dot whose plane coordinate is a fraction is decided only this far from a dot's edge: the chip's own
# rounding of the increments and the table's fractions is not in the manual ("by regions", the issue).
EDGE = 1.0 / 64


def _effects(scene, n, ps):
	return (any(p is not None and (p["lines"] is not None or p["columns"] is not None or
		p["zoom_x"] != FIX16_ONE or p["zoom_y"] != FIX16_ONE) for p in ps) or
		scene.get("S%d_MOSAIC_MASK" % n, 0) or planes_rules.interlace(scene, n))


def _coordinate(scene, n, p, k, H, V):
	"""The plane point screen dot (H, V) shows, from the manual's rules (section 5, pp. 122-139): the scroll, the
	increments, the line scroll table (relative to the scroll registers, p. 131; read every period lines, the vertical
	coordinate going on by ZMYIN between, p. 137) and the vertical cell scroll value of the dot's column, added."""
	cut = lambda raw: (raw >> 8) / 256.0  # 8 bits of fraction (SCXDN, ZMXDN, Figure 5.4)
	sx, sy = cut(p["scroll_x"]), cut(p["scroll_y"])
	zx, zy = cut(p["zoom_x"]), cut(p["zoom_y"])
	X0, Y = sx, sy + zy * V
	ls = p["lines"]
	if ls is not None:
		per = planes_rules.line_period(scene, n, p)
		i = V // per
		if ls["x"] is not None:
			X0 += cut(ls["x"][i])
		if ls["zoom"] is not None:
			zx = cut(ls["zoom"][i])
		if ls["y"] is not None:
			Y = sy + cut(ls["y"][i]) + zy * (V - i * per)
	if p["columns"] is not None:
		#? The column is the screen's (scroll_plane.h): the test's horizontal scrolls are whole columns.
		Y += cut(p["columns"][H // planes_rules.COLUMN_DOTS])
	return X0 + zx * H, Y


def dot_five(p, lay, X, Y):
	"""dot() as 5-bit RGB, for the sprite_types and modes tests, whose frames are 5 bits a channel. Nothing is lost
	in colour RAM modes 0 and 1, all they use: their colours reach dot() with three 0 bits under them (3.4, p. 43)."""
	c = dot(p, lay, X, Y)
	return None if c is None else tuple(v >> WIDEN_5 for v in c)


def frame_effects(scene, n):
	"""The frame of a #125 scene: each dot's plane point by _coordinate, the mosaic's blocks taking their top-left
	dot (p. 117); None where a fraction leaves a dot within EDGE of a dot's edge."""
	ps = planes_rules.planes(scene, n)
	lay = planes_rules.layout(scene, n)["nbg"]
	order = sorted((k for k in range(4) if ps[k] is not None), key=lambda k: -ps[k]["priority"])
	back = tuple(v << WIDEN_5 for v in (scene["BACK_R"], scene["BACK_G"], scene["BACK_B"]))
	mask = scene.get("S%d_MOSAIC_MASK" % n, 0)
	mh, mv = scene.get("S%d_MOSAIC_H" % n, 1), scene.get("S%d_MOSAIC_V" % n, 1)
	rows = []
	for V in range(planes_rules.tv_height(scene, n)):
		row = []
		for H in range(planes_rules.tv_width(scene, n)):
			colour = back
			for k in order:
				h, v = (H - H % mh, V - V % mv) if mask & (1 << k) else (H, V)
				X, Y = _coordinate(scene, n, ps[k], k, h, v)
				if any(EDGE > (c - math.floor(c)) > 0 or (c - math.floor(c)) > 1 - EDGE for c in (X, Y)):
					colour = None
					break
				c = dot(ps[k], lay[k], int(math.floor(X)), int(math.floor(Y)))
				if c is not None:
					colour = c
					break
			row.append(colour)
		rows.append(row)
	return rows, []


def frame(scene, n):
	"""(rows, regions): the frame, 8-bit RGB, None where a fractional scroll leaves the dot undecided."""
	ps = planes_rules.planes(scene, n)
	if _effects(scene, n, ps):
		return frame_effects(scene, n)
	lay = planes_rules.layout(scene, n)["nbg"]
	order = sorted((k for k in range(4) if ps[k] is not None), key=lambda k: -ps[k]["priority"])
	back = tuple(v << WIDEN_5 for v in (scene["BACK_R"], scene["BACK_G"], scene["BACK_B"]))
	back = _back_covered(scene, n, ps, lay) or back

	def top(x, y, shift):
		for k in order:
			p = ps[k]
			sx, sy = _floor_dots(p["scroll_x"]), _floor_dots(p["scroll_y"])
			dx, dy = shift.get(k, (0, 0))
			c = dot(p, lay[k], x + sx + dx, y + sy + dy)
			if c is not None:
				return c
		return back

	# The screens with a fraction on an axis, and the shifts whose results must agree.
	frac = {k: ((ps[k]["scroll_x"] % FIX16_ONE) != 0, (ps[k]["scroll_y"] % FIX16_ONE) != 0) for k in order}
	shifts = [{}]
	for k, (fx, fy) in frac.items():
		for d in ([(1, 0)] if fx else []) + ([(0, 1)] if fy else []) + ([(1, 1)] if fx and fy else []):
			shifts.append({k: d})
	rows = []
	for y in range(planes_rules.tv_height(scene, n)):
		row = []
		for x in range(planes_rules.tv_width(scene, n)):
			c = top(x, y, {})
			if len(shifts) > 1 and any(top(x, y, s) != c for s in shifts[1:]):
				c = None
			row.append(c)
		rows.append(row)
	return rows, []


def _back_covered(scene, n, ps, lay):
	"""The back colour when a bit map covers its table (scene 4's 16,770,000 colours take all of VRAM): the
	word the bit map leaves there, as the VDP2 reads the back screen table (BKTA, p. 175)."""
	at = scene["BACK_VRAM"]
	for k in range(4):
		if ps[k] is None or ps[k]["kind"] != "bitmap":
			continue
		data = planes_rules.bitmap_bytes(scene, n, k)
		start = lay[k]["cg_vram"]
		if start <= at < start + len(data):
			return _rgb555(int.from_bytes(data[at - start:at - start + 2], "big"))
	return None


def compare(out_dir, scene, n, stderr):
	"""The memory, cycle pattern and assert checks of one run: (failed, FAIL lines)."""
	dump = chipcheck.read_dump("planes", out_dir, stderr)
	failed, fail_lines = chipcheck.compare_memory(dump, planes_rules.memory_checks(scene, n))
	screen = " ".join(line.strip() for line in chipcheck.dbgio_text(dump["vdp2-vram"]) if line.strip())
	if scene.get("S%d_RESERVED_B1" % n, 0) and ASSERTION in screen:
		line = "FAIL assertion on the screen: %s" % screen
		print(line)
		fail_lines.append(line)
		# #344: the assert's screen holds dbgio's reads only, whatever the program's planes had set.
		fail_lines += chipcheck.check_dbgio_reads(dump["vdp2-regs"])
		failed = True
	elif scene.get("S%d_RESERVED_B1" % n, 0):
		print("ok   no assertion on the screen")
	name, err = planes_rules.cycle_check(scene, n, dump["vdp2-regs"])
	if err is None:
		print("ok   %s" % name)
	else:
		line = "FAIL %s: %s" % (name, err)
		print(line)
		fail_lines.append(line)
		failed = True
	return failed, fail_lines


def run_scene(args, scene, n, cue, out):
	out.mkdir(parents=True, exist_ok=True)
	rows8, regions = frame(scene, n)
	rows = chipcheck.rows_five(rows8)
	expected = {"frames": FRAMES, "png": "expected.png"}
	if regions:
		expected["regions"] = regions
	(out / "expected.json").write_text(json.dumps(expected))
	chipcheck.write_png(out / "expected.png", rows)
	code, fail_lines, stderr = chipcheck.run_frame("planes", args, str(cue), out)
	failed, lines = compare(out, scene, n, stderr)
	wide_failed, wide_lines = chipcheck.check_frame_8bits(out, rows8)
	return (code == 1 or failed or wide_failed), fail_lines + lines + wide_lines, rows


def control_palette(scene, out, rows, fail_lines):
	"""The palette control's verdict: the run failed, every dot that differs is inside the changed entry's
	tiles, at least one is, and the memory that differs is that screen's page only."""
	n, k = scene["CONTROL_SCENE"], scene["CONTROL_NBG"]
	p = planes_rules.planes(scene, n)[k]
	td = p["tile_dots"]
	sx, sy = _floor_dots(p["scroll_x"]), _floor_dots(p["scroll_y"])
	w, h, rgba = framecheck.read_rgba(str(out / "frame.png"))
	differ, outside = 0, None
	for y in range(scene["TV_HEIGHT"]):
		for x in range(scene["TV_WIDTH"]):
			want = rows[y][x]
			if want is None:
				continue
			i = (y * w + x) * 4
			got = (rgba[i] >> 3, rgba[i + 1] >> 3, rgba[i + 2] >> 3)
			if got == tuple(want):
				continue
			differ += 1
			tx, ty = (x + sx) // td, (y + sy) // td
			inside = (tx % p["map_w"] == scene["CONTROL_X"]) and (ty % p["map_h"] == scene["CONTROL_Y"])
			if not inside and outside is None:
				outside = (x, y)
	memory = [l for l in fail_lines if l.startswith("FAIL VDP2") or l.startswith("FAIL colour RAM")]
	others = [l for l in memory if "VDP2 VRAM NBG%d page" % k not in l]
	if differ == 0:
		print("control palette: no dot differs, the run must fail on the entry's dots")
		return 1
	if outside is not None:
		print("control palette: dot (%d, %d) differs outside the entry's tiles" % outside)
		return 1
	if others or not memory:
		print("control palette: the memory that differs is not NBG%d's page only: %s" % (k, others or "none"))
		return 1
	print("control palette: %d dots differ, all inside the entry's tiles; only NBG%d's page differs" % (differ, k))
	return 0


def control_line(scene, out, rows, fail_lines):
	"""The line control's verdict (#125): the run failed, every dot that differs is on row CONTROL_LINE_ROW, at least
	one is, and the memory that differs is that screen's line scroll table only."""
	row = scene["CONTROL_LINE_ROW"]
	k = scene["CONTROL_LINE_NBG"]
	w, h, rgba = framecheck.read_rgba(str(out / "frame.png"))
	differ, rows_seen = 0, set()
	for y in range(len(rows)):
		for x in range(len(rows[0])):
			want = rows[y][x]
			if want is None:
				continue
			i = (y * w + x) * 4
			if (rgba[i] >> 3, rgba[i + 1] >> 3, rgba[i + 2] >> 3) != tuple(want):
				differ += 1
				rows_seen.add(y)
	memory = [l for l in fail_lines if l.startswith("FAIL VDP2") or l.startswith("FAIL colour RAM")]
	others = [l for l in memory if "NBG%d line scroll table" % k not in l]
	if differ == 0 or rows_seen != {row}:
		print("control line: the dots that differ are on rows %s, not on row %d alone" % (sorted(rows_seen)[:10], row))
		return 1
	if others or not memory:
		print("control line: the memory that differs is not NBG%d's line scroll table only: %s" % (k, others or "none"))
		return 1
	print("control line: %d dots differ, all on row %d; only NBG%d's line scroll table differs" % (differ, row, k))
	return 0


def control_wide(scene, out, rows, fail_lines):
	"""The #1143 control's verdict: the run failed, every dot that differs is inside the box whose write was skipped,
	at least one is, and the memory that differs is NBG0's page only."""
	n = scene["CONTROL_WIDE_SCENE"]
	p = planes_rules.planes(scene, n)[0]
	column, row, width, height = p["updates"][scene["CONTROL_WIDE_BOX"]]
	td = p["tile_dots"]
	sx, sy = _floor_dots(p["scroll_x"]), _floor_dots(p["scroll_y"])
	w, h, rgba = framecheck.read_rgba(str(out / "frame.png"))
	differ, outside = 0, None
	for y in range(len(rows)):
		for x in range(len(rows[0])):
			want = rows[y][x]
			if want is None:
				continue
			i = (y * w + x) * 4
			if (rgba[i] >> 3, rgba[i + 1] >> 3, rgba[i + 2] >> 3) == tuple(want):
				continue
			differ += 1
			tx, ty = ((x + sx) // td) % p["map_w"], ((y + sy) // td) % p["map_h"]
			if not (column <= tx < column + width and row <= ty < row + height) and outside is None:
				outside = (x, y)
	memory = [l for l in fail_lines if l.startswith("FAIL VDP2") or l.startswith("FAIL colour RAM")]
	others = [l for l in memory if "VDP2 VRAM NBG0 page" not in l]
	if differ == 0:
		print("control wide: no dot differs, the run must fail on the box's dots")
		return 1
	if outside is not None:
		print("control wide: dot (%d, %d) differs outside the box" % outside)
		return 1
	if others or not memory:
		print("control wide: the memory that differs is not NBG0's page only: %s" % (others or "none"))
		return 1
	print("control wide: %d dots differ, all inside the box; only NBG0's page differs" % differ)
	return 0


def main(argv):
	parser = argparse.ArgumentParser(description="The scroll planes test (#122).")
	parser.add_argument("build", help="the folder with the discs (build/<sdk>/tests/planes)")
	parser.add_argument("--scene", type=int, action="append", default=None, metavar="N",
		help="only these scenes (default: all)")
	parser.add_argument("--control", choices=["palette", "assert", "line", "zoom_past", "screen_off", "cram2_2048",
		"wide"],
		default=None,
		help="run that control disc only")
	parser.add_argument("--expect-fail", action="append", default=[], metavar="TEXT",
		help="the run must fail and a FAIL line must name each TEXT (spaces don't count)")
	parser.add_argument("--out", default=None, help="output folder (default: <build>/planes_out)")
	parser.add_argument("--scenes-h", default=None, help="scenes.h (default: beside this script)")
	chipcheck.add_emulator_args(parser)
	args = parser.parse_args(argv)

	here = pathlib.Path(__file__).resolve().parent
	scene = planes_rules.parse_scenes(str(pathlib.Path(args.scenes_h) if args.scenes_h else here / "scenes.h"))
	build = pathlib.Path(args.build)
	out_dir = pathlib.Path(args.out) if args.out else build / "planes_out"

	if args.control == "palette":
		n = scene["CONTROL_SCENE"]
		failed, lines, rows = run_scene(args, scene, n, build / "planes_control_palette.cue", out_dir / "control_palette")
		if not failed:
			print("control palette: the run passed, it must fail")
			return 1
		return control_palette(scene, out_dir / "control_palette", rows, lines)
	if args.control == "line":
		n = scene["CONTROL_LINE_SCENE"]
		failed, lines, rows = run_scene(args, scene, n, build / "planes_control_line.cue", out_dir / "control_line")
		if not failed:
			print("control line: the run passed, it must fail")
			return 1
		return control_line(scene, out_dir / "control_line", rows, lines)
	if args.control == "wide":
		n = scene["CONTROL_WIDE_SCENE"]
		failed, lines, rows = run_scene(args, scene, n, build / "planes_control_wide.cue", out_dir / "control_wide")
		if not failed:
			print("control wide: the run passed, it must fail")
			return 1
		return control_wide(scene, out_dir / "control_wide", rows, lines)
	if args.control in ("zoom_past", "screen_off"):
		failed, lines, _ = run_scene(args, scene, REDUCTION_SCENE, build / ("planes_control_%s.cue" % args.control),
			out_dir / ("control_" + args.control))
	elif args.control == "assert":
		failed, lines, _ = run_scene(args, scene, 0, build / "planes_control_assert.cue", out_dir / "control_assert")
	elif args.control == "cram2_2048":
		failed, lines, _ = run_scene(args, scene, scene["CONTROL_CRAM2_SCENE"], build / "planes_control_cram2_2048.cue",
			out_dir / "control_cram2_2048")
	else:
		failed, lines = False, []
		for n in (args.scene if args.scene is not None else range(scene["COUNT"])):
			f, l, _ = run_scene(args, scene, n, build / ("planes_%d.cue" % n), out_dir / ("scene_%d" % n))
			print(("FAIL scene %d" % n) if f else ("ok   scene %d" % n))
			failed = failed or f
			lines += ["scene %d: %s" % (n, x) for x in l]

	if args.expect_fail:
		squeeze = lambda text: "".join(text.split())
		if not failed:
			print("control: the run passed, it must fail")
			return 1
		missing = [t for t in args.expect_fail if not any(squeeze(t) in squeeze(x) for x in lines)]
		if missing:
			print("control: no FAIL line names %s" % ", ".join(missing))
			return 1
		if chipcheck.dbgio_reads_failed(lines):
			return 1
		print("control: failed as it must, naming %s" % "; ".join(args.expect_fail))
		return 0
	print("planes: passed" if not failed else "planes: failed")
	return 1 if failed else 0


if __name__ == "__main__":
	sys.exit(main(sys.argv[1:]))
