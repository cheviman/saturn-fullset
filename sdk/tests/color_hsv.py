"""
Name:         color_hsv.py
Description:  gamemath's rgb888_hsv_conv (#734) on the native emulator: builds sdk/tests/color_hsv from a reference
              build of the sdk, runs the disc with --sci-out, checks the hsv_t the SH-2 gave for each of its colors
              against Python's colorsys.rgb_to_hsv, each component within half a step.
Version:      0.1.1
Created:      13-12-2026
Modified:     16-12-2026 (0.1.1: frames counted from power on with the console drive's boot, #832),
              13-12-2026
Author:       Sebastian Toyos

The reference is external: colorsys.rgb_to_hsv(r / 255, g / 255, b / 255) -> (h, s, v), each in [0, 1], the hexcone
model (hsv.h). The disc's contract: v is the largest component exactly; s is s * 255 rounded to the nearest; h is
h * 256 rounded to the nearest, modulo 256 (256 steps a turn). The bound is half a step plus a small epsilon for
floating-point ties: |S - s * 255| <= 0.5 + EPS, hue off ((H - h * 256 + 128) % 256) - 128 <= 0.5 + EPS, with
EPS = 1e-9. For a grey (r == g == b), H and S must both be 0.

The colors are main.c's, rebuilt here: the greys (every intensity), the lattice (every combination at the step) and
the generator's colors (every size); the disc prints a hash of the colors it took and the script needs it to match,
so the coverage cannot drift.

The control is the sdk before #734 (emu-join, 2909b5a0): its rgb888_hsv_conv wrote nothing, so the disc's hsv_t
keeps what main.c put there before the call (main.c fills h, s and v with 0xFF), and it fails.

On the PC, color.c built with MinGW's gcc gave the same as colorsys for all 16777216 colors when #734 was fixed (a
one-off check, not this script).

    py sdk/tests/color_hsv.py [reference] [--discs DIR] [--keep FOLDER] [emulator options]
"""

import argparse
import colorsys
import sys
from pathlib import Path

import framecheck
import sci_project

DISC = "color_hsv"
# SDK discs reach their program around frame 855 with the US BIOS; the lines, about 18 KB at the SCI's 9600 bit/s
# (960 bytes a second), take about 19 seconds more.
FRAMES = 2580
LAST_LINE = "done"

WORD = 1 << 32

# main.c's colors.
GREY_COUNT = 256
LATTICE_STEP = 51
LATTICE_COUNT = len(range(0, 256, LATTICE_STEP)) ** 3
SEQUENCE_COUNT = 2048
SEQUENCE_SEED = 0x2468ACE1
SEQUENCE_MUL = 1664525
SEQUENCE_ADD = 1013904223
HASH_MUL = 31

EPS = 1e-9


def colors():
	"""main.c's colors, in its order, as (r, g, b) tuples."""
	out = []
	# Greys: every intensity.
	for k in range(GREY_COUNT):
		out.append((k, k, k))
	# Lattice: every combination at the step.
	for r in range(0, 256, LATTICE_STEP):
		for g in range(0, 256, LATTICE_STEP):
			for b in range(0, 256, LATTICE_STEP):
				out.append((r, g, b))
	# Generator: every size.
	state = SEQUENCE_SEED
	for _ in range(SEQUENCE_COUNT):
		state = (state * SEQUENCE_MUL + SEQUENCE_ADD) % WORD
		r = state >> 24
		g = (state >> 16) & 0xFF
		b = (state >> 8) & 0xFF
		out.append((r, g, b))
	return out


def colors_hash(cols):
	h = 0
	for r, g, b in cols:
		c = (r << 16) | (g << 8) | b
		h = (h * HASH_MUL + c) % WORD
	return h


def judge(rgb, word):
	"""Returns None if the word matches colorsys for the color, or a problem string."""
	r, g, b = rgb
	# The reference: colorsys.rgb_to_hsv.
	ref_h, ref_s, ref_v = colorsys.rgb_to_hsv(r / 255, g / 255, b / 255)
	# The disc's contract: h, s, v bytes.
	h = (word >> 16) & 0xFF
	s = (word >> 8) & 0xFF
	v = word & 0xFF
	# v must equal the largest component exactly.
	largest = max(r, g, b)
	if v != largest:
		return f"v is {v}, expected {largest}"
	# s * 255 within half a step.
	s_exact = ref_s * 255
	if abs(s_exact - s) > 0.5 + EPS:
		return f"s is {s}, expected {s_exact:.3f}"
	# Hue off within half a step, modulo 256.
	h_exact = ref_h * 256
	hue_off = ((h_exact - h + 128) % 256) - 128
	if abs(hue_off) > 0.5 + EPS:
		return f"h is {h}, expected {h_exact:.3f} (off {hue_off:+.3f})"
	# For a grey, H and S must both be 0.
	if r == g == b:
		if h != 0:
			return f"grey: h is {h}, expected 0"
		if s != 0:
			return f"grey: s is {s}, expected 0"
	return None


def parse(lines):
	"""(inputs, words by index) from the disc's lines."""
	inputs = None
	words = {}
	for line in lines:
		fields = line.split()
		if not fields:
			continue
		if fields[0] == "inputs" and len(fields) == 3:
			inputs = (int(fields[1]), int(fields[2], 16))
		elif fields[0] == "c" and len(fields) >= 2:
			first = int(fields[1])
			for j, word in enumerate(fields[2:]):
				words[first + j] = int(word, 16)
	return inputs, words


def main():
	parser = argparse.ArgumentParser(description="gamemath's rgb888_hsv_conv (#734) on the native emulator.")
	parser.add_argument("reference", nargs="?", help="the reference build of the sdk (its CMakeCache.txt)")
	parser.add_argument("--discs", metavar="DIR",
		help="take the disc from DIR (a kept run's <keep>/build) and build nothing")
	parser.add_argument("--keep", metavar="FOLDER", help="run in this folder and keep it")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()

	if not args.reference and not args.discs:
		parser.print_usage(sys.stderr)
		print("color_hsv.py: error: one of reference or --discs is required", file=sys.stderr)
		return 2

	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(f"color_hsv.py: {e}")
		return 2
	print(f"emulator: {run}")
	if run.kind != "native":
		print("color_hsv.py: --sci-out is the native emulator's (chevoz_headless, #149)", file=sys.stderr)
		return 2

	base = sci_project.folder(args.keep, "janus-color_hsv-")
	try:
		if args.discs:
			disc_base = Path(args.discs).resolve().parent
		else:
			disc_base = base
			_sdk, entries = sci_project.sdk_folder(args.reference)
			sci_project.build(entries, Path(__file__).resolve().parent / DISC, base)

		lines = sci_project.run_disc(run, disc_base, DISC, FRAMES, until=LAST_LINE)
		if LAST_LINE not in lines:
			print("FAIL the program did not reach its end\n" + "\n".join(lines[-5:]))
			return 1

		cols = colors()
		inputs, words = parse(lines)
		if inputs != (len(cols), colors_hash(cols)):
			print(f"FAIL the disc took other colors: it printed {inputs}, the script has "
				f"({len(cols)}, {colors_hash(cols):08X})")
			return 1

		failed = 0
		groups = {
			"greys": (0, GREY_COUNT),
			"lattice": (GREY_COUNT, GREY_COUNT + LATTICE_COUNT),
			"sequence": (GREY_COUNT + LATTICE_COUNT, len(cols)),
		}
		for group, (first, end) in groups.items():
			group_failed = 0
			group_worst_hue = 0.0
			group_worst_sat = 0.0
			for i in range(first, end):
				rgb = cols[i]
				if i not in words:
					group_failed += 1
					print(f"FAIL color {i} rgb{rgb}: no word printed")
					continue
				word = words[i]
				problem = judge(rgb, word)
				if problem:
					group_failed += 1
					if group_failed <= 10:
						r, g, b = rgb
						h = (word >> 16) & 0xFF
						s = (word >> 8) & 0xFF
						v = word & 0xFF
						ref_h, ref_s, ref_v = colorsys.rgb_to_hsv(r / 255, g / 255, b / 255)
						print(f"FAIL color {i} rgb({r}, {g}, {b}): disc {h:02X} {s:02X} {v:02X}, "
							f"colorsys {ref_h * 256:.3f} {ref_s * 255:.3f} {ref_v:.0f} ({problem})")
				else:
					# Track the worst off for the summary.
					r, g, b = rgb
					h = (word >> 16) & 0xFF
					s = (word >> 8) & 0xFF
					ref_h, ref_s, ref_v = colorsys.rgb_to_hsv(r / 255, g / 255, b / 255)
					hue_off = abs(((ref_h * 256 - h + 128) % 256) - 128)
					sat_off = abs(ref_s * 255 - s)
					group_worst_hue = max(group_worst_hue, hue_off)
					group_worst_sat = max(group_worst_sat, sat_off)
			status = "FAIL" if group_failed else "ok  "
			print(f"{status} {group}: {end - first} colors, {group_failed} wrong, largest hue off "
				f"{group_worst_hue:.3f} steps, largest saturation off {group_worst_sat:.3f} steps")
			failed += group_failed

		if failed:
			print(f"FAIL {failed} of {len(cols)} colors or checks")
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
