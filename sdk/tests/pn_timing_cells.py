#!/usr/bin/env python3
"""
Name:         pn_timing_cells.py
Description:  The third pn_timing disc (cheviman/saturn-chevoz#259) on the native emulator: a picture of each case,
              and on it row 8's cells read back (each says its slot, column and row parity), set beside the two
              readings the disc is to tell apart: the OR of the plane addresses with NBG1's own cell, and the OR of
              the two fetch addresses cell by cell. The control: with NBG0's pattern names apart, NBG1 shows its own
              cells of slot 2. The rest is what the native draws, not expected values.
Version:      0.1.0
Created:      26-12-2026
Modified:     26-12-2026
Author:       Sebastian Toyos

    py sdk/tests/pn_timing_cells.py <pn_timing_cells.cue> --emulator <chevoz_headless> --bios <file>
"""

import argparse
import pathlib
import subprocess
import sys
import tempfile

import framecheck
import probe_run

DIGITS = (0x75557, 0x26227, 0x71747, 0x71717, 0x55711, 0x74717, 0x74757, 0x71111,
	0x75757, 0x75717, 0x75755, 0x65656, 0x74447, 0x65556, 0x74747, 0x74744)
SLOTS = {(1, 0, 0): 1, (0, 1, 0): 2, (0, 0, 1): 3, (0, 1, 1): 4, (1, 0, 1): 5, (1, 1, 0): 6, (1, 1, 1): 7}
# (NBG0 scroll, NBG1 scroll, NBG0 words, NBG1 words, NBG0 2x1, apart), cells.c's table.
CASES = ((0, 0, 2, 2, 0, 1), (0, 0, 2, 2, 0, 0), (8, 0, 2, 2, 0, 0), (16, 0, 2, 2, 0, 0), (3, 0, 2, 2, 0, 0),
	(13, 0, 2, 2, 0, 0), (0, 8, 2, 2, 0, 0), (0, 3, 2, 2, 0, 0), (0, 0, 1, 2, 0, 0), (0, 0, 2, 1, 0, 0),
	(352, 0, 2, 2, 0, 0), (352, 0, 2, 2, 1, 0))
ROW = 8
SLOT_BYTES = 16384


def predict(case, per_cell):
	"""What row ROW shows at each screen cell 1..38: (slot, column, row parity)."""
	a_scroll, b_scroll, a_words, b_words, wide, apart = case
	out = []
	for k in range(1, 39):
		b_column = (k + b_scroll // 8) % 64
		b_offset = (ROW * 64 + b_column) * b_words * 2
		a_slot = 4 if wide else 1
		a_column = (k + a_scroll // 8) % (128 if wide else 64)
		a_page, a_column = a_slot + a_column // 64, a_column % 64
		a = a_page * SLOT_BYTES + (ROW * 64 + a_column) * a_words * 2
		b = 2 * SLOT_BYTES + b_offset
		if apart:
			address = b
		elif per_cell:
			address = a | b
		else:
			address = ((2 | a_slot) * SLOT_BYTES) + b_offset
		slot, offset = address // SLOT_BYTES, address % SLOT_BYTES
		cell = offset // (b_words * 2) % 4096
		out.append((slot, cell % 64, (cell // 64) & 1))
	return out


def read_row(png, b_scroll):
	w, _, rgba = framecheck.read_rgba(png)

	def at(x, y):
		return tuple(rgba[(y * w + x) * 4:(y * w + x) * 4 + 3])

	out = []
	for k in range(1, 39):
		# NBG1's cell k starts b_scroll % 8 dots left of 8 k.
		x0, y0 = 8 * k - b_scroll % 8, 8 * ROW
		ink, slot, parity = [], None, None
		back = at(x0 + 7, y0)
		key = tuple(1 if c > 40 else 0 for c in back)
		slot = SLOTS.get(key)
		value = 0
		for half in (0, 4):
			bits = 0
			for y in range(1, 6):
				for dx in range(3):
					p = at(x0 + half + dx, y0 + y)
					lit = p[0] > 200 and p[1] > 200
					if lit:
						parity = 0 if p[2] > 200 else 1
					bits |= (1 if lit else 0) << ((5 - y) * 4 + 2 - dx)
			value = value * 16 + (DIGITS.index(bits) if bits in DIGITS else 999)
		out.append((slot, value, parity))
	return out


def text(row):
	return " ".join("%s:%02X%s" % (s, c, "'" if p else "") if c < 64 else "-" for s, c, p in row[::4])


def main():
	p = argparse.ArgumentParser(description=__doc__)
	p.add_argument("cue", type=pathlib.Path)
	framecheck.add_emulator_args(p)
	a = p.parse_args()
	emu = framecheck.resolve_run(a)
	checks = []
	with tempfile.TemporaryDirectory() as tmp:
		tmp = pathlib.Path(tmp)
		for n, case in enumerate(CASES):
			png = tmp / "shot.png"
			cmd = [str(emu.path), str(a.cue), "6000", emu.bios, "--sci-out", str(tmp / "sci.txt"),
				"--sci-until-prefix", "cells shown %02d" % n, "--png", str(png)]
			r = subprocess.run(cmd, capture_output=True, text=True)
			if r.returncode != 0 or not png.is_file():
				sys.exit(f"FAIL: case {n + 1}: the emulator exited {r.returncode}\n{r.stderr[-2000:]}")
			got = read_row(png, case[1])
			png.unlink()
			plane, cell = predict(case, False), predict(case, True)
			which = [name for name, row in (("plane OR", plane), ("per-cell OR", cell)) if row == got]
			print(f"native case {n + 1}: {' and '.join(which) if which else 'neither'}; every 4th cell of row "
				f"{ROW} {text(got)}")
			if case[5]:
				checks.append((got == plane, "control: NBG1 apart shows its own cells of slot 2"))
	probe_run.report(checks)


if __name__ == "__main__":
	main()
