#!/usr/bin/env python3
"""
Name:         hires.py
Description:  Runs the high-resolution sample's five discs (sdk/samples/hires/hires.cue and friends) and checks the
              frame's boxes against the scene behind them: sizes, that nothing outside the boxes changes, that
              something is behind, that the translucent boxes blend half and half with what is behind, that the
              opaque boxes are exactly the box colour, that the controls fail the opposite rule, and the load from
              the VDP2 VRAM record and the VDP1 command list.
Version:      0.1.0
Created:      03-12-2026
Modified:     03-12-2026
Author:       Sebastian Toyos

Why it is built this way: the scene (a floor of tiled quads, walls, arches, pyramids) is drawn at 704 x 224 (Hi-Res
graphic B) or 352 x 224 (Normal graphic B), with three boxes over it. The boxes are translucent (VDP2 colour
calculation at 704, VDP1 half-transparency at 352), opaque (the control: no blend), or absent. The checks read the
frame's pixels and compare them against the box colours and the bare frame: a translucent box must be the half-sum
of the box colour and the bare frame's colour (within one 5-bit step, as neither manual says how the half rounds),
an opaque box must be exactly the box colour, and the controls must fail the opposite rule. The load is the frames
drawn between two runs (the record in VDP2 VRAM) and the commands drawn per frame (the VDP1 command list in the
dump). --control opaque or low_bare swaps a control frame into the main checks so the README can show commands that
must fail.

    py sdk/samples/hires/hires.py <build folder> [--out FOLDER] [--control opaque|low_bare] [emulator options]
"""

import argparse
import re
import struct
import sys
import tempfile
from pathlib import Path

# framecheck is in sdk/tests: up from sdk/samples/hires to sdk, then into tests.
sys.path.insert(0, str(Path(__file__).resolve().parent.parent.parent / "tests"))

import framecheck

# The discs, in the order they are run.
DISCS = ["hires", "hires_opaque", "hires_bare", "hires_low", "hires_low_bare"]

# The blend tolerance: one 5-bit step, as neither manual says how the half rounds.
BLEND_TOLERANCE = 1
# The clear polygon libmic3d puts before its list when the erase doesn't reach every row (render.c, render_end).
LIBMIC3D_CLEAR_POLYGONS = 1
# The screen's frame rate against the run's, frames a second: its window is about a second against the run's twenty,
# so a frame more or less in it is a frame a second.
FRAME_RATE_TOLERANCE = 1

# The minimum number of distinct 5-bit colours of the bare frame inside a box: the scene's textures have edges there.
MIN_BEHIND_COLOURS = 3

# The maximum number of VDP1 command tables to walk: a guard against loops.
MAX_COMMANDS = 20000

# The fields per second, NTSC.
FIELDS_PER_SECOND = 60

# The size of vdp2-vram.bin and vdp1-vram.bin in the dump.
VDP2_VRAM_SIZE = 0x80000
VDP1_VRAM_SIZE = 0x80000

# The parsed hires.h, set in main(); blend_check and opaque_check read it from here.
H = {}


def read_header(path):
	"""The HIRES_ defines of hires.h as a dict: one integer (decimal, negative, or 0x hex) or a comma-separated list
	of integers (stored as a tuple). Lines with other forms are ignored. Raises ValueError naming the header if a name
	the script uses is missing."""
	text = path.read_text(encoding="utf-8", errors="replace")
	entries = {}
	for line in text.splitlines():
		line = re.sub(r'//.*', '', line)
		line = re.sub(r'/\*.*?\*/', '', line)
		match = re.match(r'#define\s+(HIRES_\w+)\s+(.*)', line)
		if not match:
			continue
		name = match.group(1)
		value = match.group(2).strip()
		if not value:
			continue
		# A comma-separated list of integers.
		if ',' in value:
			parts = [p.strip() for p in value.split(',')]
			if all(re.match(r'^-?\d+$', p) or re.match(r'^-?0[xX][0-9A-Fa-f]+$', p) for p in parts):
				entries[name] = tuple(int(p, 0) for p in parts)
			continue
		# One integer.
		if re.match(r'^-?\d+$', value) or re.match(r'^-?0[xX][0-9A-Fa-f]+$', value):
			entries[name] = int(value, 0)
	return entries


def box_colour(H, k, x):
	"""The (r, g, b) of box k at 704-dot x: the box colour, or the stripe colour for box 0 when the dot is in an
	odd stripe."""
	left, top, width, height, r, g, b = H[f"HIRES_BOX_{k}"]
	if k == 0:
		sr, sg, sb = H["HIRES_BOX_0_STRIPE"]
		if ((x - left) // H["HIRES_STRIPE"]) % 2 == 1:
			return (sr, sg, sb)
	return (r, g, b)


def inside(H, x, y):
	"""The box index k at 704-dot (x, y), or None: the boxes are in 704-dot coordinates, and at 352 dots x is mapped
	to x * HIRES_LOW_SCALE (the left one of its two dots) before this."""
	for k in range(H["HIRES_BOXES"]):
		left, top, width, height, r, g, b = H[f"HIRES_BOX_{k}"]
		if left <= x < left + width and top <= y < top + height:
			return k
	return None


def read_record(dump_dir, H):
	"""The record from vdp2-vram.bin, its words by name: done, frames, polygons, window_frames, window_fields. Raises
	ValueError if the file is missing or the wrong size."""
	path = dump_dir / "vdp2-vram.bin"
	if not path.is_file():
		raise ValueError(f"no vdp2-vram.bin in {dump_dir}")
	data = path.read_bytes()
	if len(data) != VDP2_VRAM_SIZE:
		raise ValueError(f"vdp2-vram.bin is {len(data)} bytes, not {VDP2_VRAM_SIZE}")
	off = H["HIRES_RECORD_OFFSET"]
	words = H["HIRES_RECORD_WORDS"]
	raw = data[off:off + words * 4]
	if len(raw) != words * 4:
		raise ValueError(f"record at 0x{off:05X} is {len(raw)} bytes, not {words * 4}")
	w = struct.unpack(f">{words}I", raw)
	return {name: w[H[f"HIRES_W_{name.upper()}"]] for name in ("done", "frames", "polygons", "window_frames",
	                                                           "window_fields")}


def count_commands(vram):
	"""The counts of drawn VDP1 commands by command number, from the command list in vdp1-vram.bin. Walks from
	address 0: a command table is 32 bytes, word 0 is CMDCTRL, word 1 is CMDLINK (big-endian 16-bit). Stops when
	CMDCTRL bit 15 (END) is set. CMDCTRL bits 14-12 are JP: 0 jump next, 1 jump assign, 2 jump call, 3 jump return,
	4 skip next, 5 skip assign, 6 skip call, 7 skip return; a skip (JP >= 4) doesn't draw but moves the same way.
	Bits 3-0 are the command: 0, 1, 2, 4, 5, 6 are drawn; 8, 9, 10 are not. Raises ValueError after MAX_COMMANDS
	tables."""
	counts = {}
	stack = []
	addr = 0
	for _ in range(MAX_COMMANDS):
		if addr >= VDP1_VRAM_SIZE:
			break
		ctrl = struct.unpack(">H", vram[addr:addr + 2])[0]
		link = struct.unpack(">H", vram[addr + 2:addr + 4])[0]
		if ctrl & 0x8000:
			break
		jp = (ctrl >> 12) & 0x7
		cmd = ctrl & 0xF
		if jp < 4 and cmd in (0, 1, 2, 4, 5, 6):
			counts[cmd] = counts.get(cmd, 0) + 1
		if jp == 0:
			addr += 32
		elif jp == 1:
			addr = link * 8
		elif jp == 2:
			stack.append(addr + 32)
			addr = link * 8
		elif jp == 3:
			if not stack:
				break
			addr = stack.pop()
		elif jp == 4:
			addr += 32
		elif jp == 5:
			addr = link * 8
		elif jp == 6:
			stack.append(addr + 32)
			addr = link * 8
		elif jp == 7:
			if not stack:
				break
			addr = stack.pop()
		else:
			break
	else:
		raise ValueError(f"more than {MAX_COMMANDS} command tables")
	return counts


def blend_check(name, frame, bare, scale, back=None):
	"""Inside every box, each channel must satisfy abs(t5 - e) <= BLEND_TOLERANCE where e = (box5 *
	HIRES_CC_TOP_WEIGHT + bare5 * (HIRES_CC_STEPS - HIRES_CC_TOP_WEIGHT)) / HIRES_CC_STEPS as a float; with back
	given, a pixel whose bare dot is that colour expects the box's own (the VDP1's replace). Returns (bad_count,
	first_bad, total, replaced, with_back): first_bad is None when there is none, replaced counts the pixels the
	replace rule took, and with_back counts the pixels that are instead the box blended with the back screen's
	colour, whatever is behind, which is what a core that leaves the sprite out of the VDP2's images draws (#294):
	a diagnosis printed beside a failure, never a pass."""
	w, h, rgba = frame
	bw, bh, brgba = bare
	bad = 0
	first = None
	total = 0
	replaced = 0
	with_back = 0
	back_colour = (H["HIRES_BACK_R"], H["HIRES_BACK_G"], H["HIRES_BACK_B"])
	for y in range(h):
		for x in range(w):
			x2 = x * scale
			k = inside(H, x2, y)
			if k is None:
				continue
			total += 1
			br, bg, bb = box_colour(H, k, x2)
			pi = y * w + x
			bi = y * bw + x
			bare_dot = tuple(brgba[bi * 4 + c] >> 3 for c in range(3))
			if back is not None and bare_dot == back:
				replaced += 1
			if all(abs((rgba[pi * 4 + c] >> 3) - ((br, bg, bb)[c] * H["HIRES_CC_TOP_WEIGHT"] + back_colour[c] *
			    (H["HIRES_CC_STEPS"] - H["HIRES_CC_TOP_WEIGHT"])) / H["HIRES_CC_STEPS"]) <= BLEND_TOLERANCE
			    for c in range(3)):
				with_back += 1
			for ch in range(3):
				t8 = rgba[pi * 4 + ch]
				b8 = brgba[bi * 4 + ch]
				t5 = t8 >> 3
				b5 = b8 >> 3
				if back is not None and bare_dot == back:
					# The VDP1's half-transparency over a frame buffer dot whose MSB is 0 (the back screen shows there,
					# no VDP1 dot is behind): if the MSB is 0, replacement takes place (ST-013-R3 p. 94).
					e = (br, bg, bb)[ch]
				else:
					e = ((br, bg, bb)[ch] * H["HIRES_CC_TOP_WEIGHT"] + b5 * (H["HIRES_CC_STEPS"] - H["HIRES_CC_TOP_WEIGHT"])) / H["HIRES_CC_STEPS"]
				if abs(t5 - e) > BLEND_TOLERANCE:
					bad += 1
					if first is None:
						first = (x, y, t5, e)
					break
	return (bad, first, total, replaced, with_back)


def opaque_check(name, frame, scale):
	"""Inside every box each pixel's 5-bit colour equals the box colour exactly. Returns (bad_count, first_bad)
	with first_bad None when there is none."""
	w, h, rgba = frame
	bad = 0
	first = None
	total = 0
	for y in range(h):
		for x in range(w):
			x2 = x * scale
			k = inside(H, x2, y)
			if k is None:
				continue
			total += 1
			br, bg, bb = box_colour(H, k, x2)
			pi = y * w + x
			for ch in range(3):
				t5 = rgba[pi * 4 + ch] >> 3
				expected = (br, bg, bb)[ch]
				if t5 != expected:
					bad += 1
					if first is None:
						first = (x, y, t5, expected)
					break
	return (bad, first, total)


def main():
	global H

	parser = argparse.ArgumentParser(description="The high-resolution sample's five discs: the frame's boxes against the scene behind them.")
	parser.add_argument("folder", help="the build folder of the sample, e.g. build/sdk/samples/hires")
	parser.add_argument("--out", metavar="FOLDER", help="run in this folder and keep it")
	parser.add_argument("--control", choices=["opaque", "low_bare"], help="swap a control frame into the main checks")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()
	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(f"hires: {e}")
		return 2
	print(f"emulator: {run}")

	folder = Path(args.folder).resolve()
	# hires.h is beside this script, in the sources; the folder is the build's, with the discs.
	header = Path(__file__).resolve().parent / "hires.h"
	if not header.is_file():
		print(f"not found: {header}")
		return 1
	try:
		H = read_header(header)
	except ValueError as e:
		print(f"FAIL: {e}")
		return 1

	base = Path(args.out).resolve() if args.out else Path(tempfile.mkdtemp(prefix="janus-hires-"))
	base.mkdir(parents=True, exist_ok=True)

	failed = False
	frames = {}
	records = {}

	# Run the five discs.
	for disc in DISCS:
		cue = folder / f"{disc}.cue"
		if not cue.is_file():
			print(f"FAIL: no {cue}")
			return 1
		dump_dir = base / disc / "dump"
		png = base / disc / "frame.png"
		code, lines, stderr = framecheck.run_emulator(run, cue, H["HIRES_FRAMES"], png, None, dump_dir, extra_args=[])
		if code != 0:
			print(f"FAIL: {disc}, {H['HIRES_FRAMES']} frames (exit {code})\n" + "\n".join(lines) + f"\n{stderr[-2000:]}")
			return 1
		frames[disc] = framecheck.read_rgba(png)
		try:
			records[disc] = read_record(dump_dir, H)
		except ValueError as e:
			print(f"FAIL: {disc}: {e}")
			failed = True

	# Run hires and hires_low again for the later frames.
	for disc in ("hires", "hires_low"):
		cue = folder / f"{disc}.cue"
		dump_dir = base / f"{disc}_later" / "dump"
		png = base / f"{disc}_later" / "frame.png"
		code, lines, stderr = framecheck.run_emulator(run, cue, H["HIRES_FRAMES_LATER"], png, None, dump_dir, extra_args=[])
		if code != 0:
			print(f"FAIL: {disc}, {H['HIRES_FRAMES_LATER']} frames (exit {code})\n" + "\n".join(lines) + f"\n{stderr[-2000:]}")
			return 1
		try:
			records[f"{disc}_later"] = read_record(dump_dir, H)
		except ValueError as e:
			print(f"FAIL: {disc}_later: {e}")
			failed = True

	# Check 1: sizes.
	sizes = {
		"hires": (H["HIRES_WIDTH"], H["HIRES_HEIGHT"]),
		"hires_opaque": (H["HIRES_WIDTH"], H["HIRES_HEIGHT"]),
		"hires_bare": (H["HIRES_WIDTH"], H["HIRES_HEIGHT"]),
		"hires_low": (H["HIRES_LOW_WIDTH"], H["HIRES_HEIGHT"]),
		"hires_low_bare": (H["HIRES_LOW_WIDTH"], H["HIRES_HEIGHT"]),
	}
	for disc in DISCS:
		w, h, _ = frames[disc]
		if (w, h) != sizes[disc]:
			print(f"FAIL: {disc} is {w} x {h}, not {sizes[disc][0]} x {sizes[disc][1]}")
			failed = True
		else:
			print(f"ok: {disc} is {w} x {h}")

	# The control swaps.
	if args.control == "opaque":
		print("control: opaque")
		main_frame = frames["hires_opaque"]
		main_frame_low = frames["hires_low"]
	elif args.control == "low_bare":
		print("control: low_bare")
		main_frame = frames["hires"]
		main_frame_low = frames["hires_low_bare"]
	else:
		main_frame = frames["hires"]
		main_frame_low = frames["hires_low"]

	# Check 2: outside the boxes nothing changes.
	def outside_diff(frame_a, frame_b):
		w, h, rgba_a = frame_a
		_, _, rgba_b = frame_b
		scale = 2 if w == H["HIRES_LOW_WIDTH"] else 1
		diff = 0
		first = None
		# The text's lines show each disc's own numbers (hires.h, HIRES_TEXT_LINES).
		for y in range(H["HIRES_TEXT_LINES"], h):
			for x in range(w):
				x2 = x * scale
				if inside(H, x2, y) is not None:
					continue
				pi = y * w + x
				if rgba_a[pi * 4:pi * 4 + 3] != rgba_b[pi * 4:pi * 4 + 3]:
					diff += 1
					if first is None:
						first = (x, y)
		return (diff, first)

	for name, fa, fb in [("hires vs hires_bare", frames["hires"], frames["hires_bare"]),
	                     ("hires_opaque vs hires_bare", frames["hires_opaque"], frames["hires_bare"]),
	                     ("hires_low vs hires_low_bare", frames["hires_low"], frames["hires_low_bare"])]:
		diff, first = outside_diff(fa, fb)
		if diff != 0:
			print(f"FAIL: outside the boxes {name}: {diff} pixels differ, first {first}")
			failed = True
		else:
			print(f"ok: outside the boxes {name}: nothing changes")

	# Check 3: something is behind.
	for k in range(H["HIRES_BOXES"]):
		for name, frame, scale in [("hires_bare", frames["hires_bare"], 1), ("hires_low_bare", frames["hires_low_bare"], 2)]:
			w, h, rgba = frame
			colours = set()
			for y in range(h):
				for x in range(w):
					x2 = x * scale
					if inside(H, x2, y) != k:
						continue
					pi = y * w + x
					colours.add((rgba[pi * 4] >> 3, rgba[pi * 4 + 1] >> 3, rgba[pi * 4 + 2] >> 3))
			if len(colours) < MIN_BEHIND_COLOURS:
				print(f"FAIL: box {k} of {name}: {len(colours)} distinct 5-bit colours, not at least {MIN_BEHIND_COLOURS}")
				failed = True
			else:
				print(f"ok: box {k} of {name}: {len(colours)} distinct 5-bit colours behind")

	# Check 4: blend. At 704 the VDP2 blends a box with whatever is the second image, the back screen included; at 352
	# the VDP1 blends only over its own dots, and the back screen's pixels of the bare frame (its colour is no code of
	# the scene's) are where it replaces: where the manual says both apply, they agree.
	back = (H["HIRES_BACK_R"], H["HIRES_BACK_G"], H["HIRES_BACK_B"])
	for name, frame, bare, scale, over in [("hires", main_frame, frames["hires_bare"], 1, None),
	                                      ("hires_low", main_frame_low, frames["hires_low_bare"], 2, back)]:
		bad, first, total, replaced, with_back = blend_check(name, frame, bare, scale, over)
		if bad != 0:
			print(f"FAIL: {name} blends: {bad} of {total} pixels off, first (x, y, got, expected) {first}")
			if with_back > total // 2:
				print(f"      {with_back} of {total} pixels are the box blended with the back screen instead of with what"
				      f" is behind it: the core leaves the sprite out of the VDP2's images (#294)")
			failed = True
		else:
			print(f"ok: {name} blends its boxes half and half with what is behind them ({total} pixels,"
			      f" {total - replaced} blended, {replaced} replaced over the back screen)")

	# Check 5: opaque.
	bad, first, total = opaque_check("hires_opaque", frames["hires_opaque"], 1)
	if bad != 0:
		print(f"FAIL: hires_opaque is opaque: {bad} pixels off, first {first}")
		failed = True
	else:
		print(f"ok: hires_opaque is opaque ({total} pixels)")

	# Check 6: the controls must fail the other rule.
	bad, _, total, _, _ = blend_check("control: hires_opaque", frames["hires_opaque"], frames["hires_bare"], 1)
	if bad == 0:
		print("FAIL: control: hires_opaque blends (it shouldn't)")
		failed = True
	else:
		print(f"ok: control: hires_opaque doesn't blend ({bad} of {total} pixels off)")

	bad, _, total = opaque_check("control: hires", frames["hires"], 1)
	if bad == 0:
		print("FAIL: control: hires is opaque (it shouldn't)")
		failed = True
	else:
		print(f"ok: control: hires isn't opaque ({bad} of {total} pixels off)")

	# Load: the record and the command list.
	walks = {}
	for disc in ("hires", "hires_low"):
		if disc not in records or f"{disc}_later" not in records:
			continue
		r1 = records[disc]
		r2 = records[f"{disc}_later"]
		done1, f1 = r1["done"], r1["frames"]
		done2, f2 = r2["done"], r2["frames"]
		if done1 != H["HIRES_RECORD_DONE"] or done2 != H["HIRES_RECORD_DONE"]:
			print(f"FAIL: {disc}: the program never set the scene up")
			failed = True
			continue
		if f2 <= f1:
			print(f"FAIL: {disc}: frames don't grow ({f1} to {f2})")
			failed = True
			continue
		fields = H["HIRES_FRAMES_LATER"] - H["HIRES_FRAMES"]
		rate = (f2 - f1) * FIELDS_PER_SECOND / fields
		# The command list from the first run's dump.
		vram1_path = base / disc / "dump" / "vdp1-vram.bin"
		if vram1_path.is_file():
			vram1 = vram1_path.read_bytes()
			if len(vram1) == VDP1_VRAM_SIZE:
				try:
					counts = count_commands(vram1)
					distorted = counts.get(2, 0)
					polygon = counts.get(4, 0)
					other = sum(v for k, v in counts.items() if k not in (2, 4))
					total_cmds = sum(counts.values())
					walks[disc] = total_cmds
					print(f"load: {disc}: {total_cmds} polygons per frame ({distorted} textured quads, {polygon} polygons, {other} other drawn commands), {f2 - f1} frames in {fields} fields, {rate:.2f} frames a second on the emulator")
					# What the screen shows, for the console, against what this run measures from outside the program:
					# the VDP1's list has libmic3d's commands and at most its clear polygon besides (render.c's
					# render_end), and the program's window is the same frames over its own fields.
					shown = r2["polygons"]
					if not 0 <= total_cmds - shown <= LIBMIC3D_CLEAR_POLYGONS:
						print(f"FAIL: {disc}: the screen shows {shown} polygons, the VDP1's list has {total_cmds}")
						failed = True
					else:
						print(f"ok: {disc}: the screen shows {shown} polygons ({total_cmds - shown} clear polygon besides in the list)")
					wf, wn = r2["window_frames"], r2["window_fields"]
					if wn < H["HIRES_TEXT_FIELDS"] or wf == 0:
						print(f"FAIL: {disc}: the screen's window is {wf} frames in {wn} fields")
						failed = True
					elif abs(wf * FIELDS_PER_SECOND / wn - rate) > FRAME_RATE_TOLERANCE:
						print(f"FAIL: {disc}: the screen shows {wf} frames in {wn} fields, {wf * FIELDS_PER_SECOND / wn:.2f} a second, against {rate:.2f}")
						failed = True
					else:
						print(f"ok: {disc}: the screen shows {wf} frames in {wn} fields, {wf * FIELDS_PER_SECOND / wn:.2f} a second")
				except ValueError as e:
					print(f"FAIL: {disc}: {e}")
					failed = True
			else:
				print(f"FAIL: {disc}: vdp1-vram.bin is {len(vram1)} bytes, not {VDP1_VRAM_SIZE}")
				failed = True
		else:
			print(f"FAIL: {disc}: no vdp1-vram.bin in the dump")
			failed = True

	# The control of the polygons the screen shows: each disc's number against the other disc's list, whose boxes
	# are not its own (14 polygons at 352, none at 704), must fail the rule above.
	if "hires" in walks and "hires_low" in walks:
		for shown_by, listed_by in (("hires", "hires_low"), ("hires_low", "hires")):
			d = walks[listed_by] - records[f"{shown_by}_later"]["polygons"]
			if 0 <= d <= LIBMIC3D_CLEAR_POLYGONS:
				print(f"FAIL: control: {shown_by}'s polygons pass against {listed_by}'s list (they shouldn't)")
				failed = True
			else:
				print(f"ok: control: {shown_by}'s polygons against {listed_by}'s list are {d} off")

	return 1 if failed else 0


if __name__ == "__main__":
	sys.exit(main())
