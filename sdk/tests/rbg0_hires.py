#!/usr/bin/env python3
"""
Name:         rbg0_hires.py
Description:  The RBG0 hi-res disc (cheviman/saturn-chevoz#258) on the native emulator: a picture of each of its 24,
              taken when the disc says it is up, and in each the x of the red column, the x the back screen starts at
              on the same line and the first line it starts at. The control: 320 and 352 non-interlace give red and
              transparency at x 256 and line 112, one dot a dot clock being the manual's. The rest is what the native
              gives, to set beside the console's photos: not expected values.
Version:      0.1.0
Created:      26-12-2026
Modified:     26-12-2026
Author:       Sebastian Toyos

    py sdk/tests/rbg0_hires.py <rbg0_hires.cue> --emulator <chevoz_headless> --bios <file>
"""

import argparse
import pathlib
import subprocess
import sys
import tempfile

import framecheck
import probe_run

NAMES = ("A map", "B dKAx", "C dKAst")
WIDTHS = (320, 352, 640, 704)


def measure(png):
	w, h, rgba = framecheck.read_rgba(png)

	def at(x, y):
		return tuple(rgba[(y * w + x) * 4:(y * w + x) * 4 + 3])

	def red(p):
		return p[0] > 200 and p[1] < 40 and p[2] < 40

	def green(p):
		return p[1] > 200 and p[0] < 40 and p[2] < 40

	# Line 100 is under the text's band (bitmap lines 0-39) and over line 112 in every mode, field lines or frame lines.
	red_x = next((x for x in range(w) if red(at(x, 100))), None)
	green_x = next((x for x in range(w) if green(at(x, 100))), None)
	# Column 40 has the bands' colour on every line under the text.
	green_y = next((y for y in range(h) if green(at(40, y))), None)
	return w, h, red_x, green_x, green_y


def main():
	p = argparse.ArgumentParser(description=__doc__)
	p.add_argument("cue", type=pathlib.Path)
	framecheck.add_emulator_args(p)
	p.add_argument("--only", type=int, nargs="*", help="these pictures (0-23)")
	a = p.parse_args()
	emu = framecheck.resolve_run(a)
	got = {}
	with tempfile.TemporaryDirectory() as tmp:
		tmp = pathlib.Path(tmp)
		for n in (a.only if a.only else range(24)):
			png = tmp / "shot.png"
			cmd = [str(emu.path), str(a.cue), "4000", emu.bios, "--sci-out", str(tmp / "sci.txt"),
				"--sci-until-prefix", "rbg shown %02d" % n, "--png", str(png)]
			r = subprocess.run(cmd, capture_output=True, text=True)
			if r.returncode != 0 or not png.is_file():
				sys.exit(f"FAIL: picture {n}: the emulator exited {r.returncode}\n{r.stderr[-2000:]}")
			got[n] = measure(png)
			png.unlink()
			w, h, red_x, green_x, green_y = got[n]
			lsmd = 0 if n < 12 else 3
			print(f"native {WIDTHS[(n // 3) % 4]} LSMD {lsmd} {NAMES[n % 3]}: frame {w}x{h}, red x {red_x}, "
				f"back from x {green_x}, back from line {green_y}")
	checks = []
	for base, width in ((0, 320), (3, 352)):
		if base in got:
			checks.append((got[base][2] == 256, f"{width}: the red column at x 256"))
		if base + 1 in got:
			checks.append((got[base + 1][3] == 256, f"{width}: the back screen from x 256"))
		if base + 2 in got:
			checks.append((got[base + 2][4] == 112, f"{width}: the back screen from line 112"))
	probe_run.report(checks)


if __name__ == "__main__":
	main()
