#!/usr/bin/env python3
"""
Name:         scrn_sf_cc.py
Description:  The VDP2's special colour calculation modes as vdp2_scrn_sf_cc_mode_set sets them (#1139): SFCCMD in the
              emulator's registers, and which of the eight cases of each NBG's patch are blended with the back screen,
              against ST-058-R2 12.3 (p. 245-247). Its control, a program that never sets the mode, must fail.
Version:      0.1.0
Created:      28-12-2026
Modified:     28-12-2026
Author:       Sebastian Toyos

NBG k is in mode k: by screen every dot is blended; by character, those of the characters with the special bit; by dot,
those of them whose colour code is in the special function code; by the colour's MSB, those of the colours that have it.

    py sdk/tests/scrn_sf_cc.py <build>/tests/scrn_sf_cc [--emulator native|PATH] [--config INI] [--bios us|eur|jp|PATH]
        [--bios-dir DIR]
"""

import argparse
import sys
import tempfile
from pathlib import Path

import framecheck

# The program starts near frame 855 (#832).
FRAMES = 960
SFCCMD = 0xEE
# Two bits a screen, NBG0's lowest: modes 0 to 3.
SFCCMD_WANT = 0b11_10_01_00
CELL = 8
# scrn_sf_cc/main.c's SCENE_*, in cells.
LEFT, PITCH, TOP, CASE_W, CASE_H = 2, 9, 4, 2, 4
NAMES = ("by screen", "by character", "by dot", "by the colour's MSB")


def blended(mode, special, code):
	"""Whether the manual blends a dot: its character's special bit, and its code, 0 to 3 from SCENE_CODE."""
	in_code = code < 2
	msb = code % 2 == 1
	return (True, special, special and in_code, msb)[mode]


def cases_wrong(png):
	"""For each mode, its cases that aren't as the manual says."""
	width, _, rgba = framecheck.read_rgba(png)
	wrong = []
	for mode in range(len(NAMES)):
		bad = []
		for special in (False, True):
			for code in range(4):
				x0 = (LEFT + mode * PITCH + code * CASE_W) * CELL
				y0 = (TOP + special * CASE_H) * CELL
				colours = {tuple(rgba[(y * width + x) * 4:(y * width + x) * 4 + 3])
					for y in range(y0, y0 + CASE_H * CELL) for x in range(x0, x0 + CASE_W * CELL)}
				red, green, blue = next(iter(colours))
				whole = red >= 248 and green == 0 and blue == 0
				half = 96 <= red <= 160 and green == 0 and 96 <= blue <= 160
				if len(colours) != 1 or not (half if blended(mode, special, code) else whole):
					bad.append(f"special bit {special:d}, code {4 + code}: {sorted(colours)[:3]}")
		wrong.append(bad)
	return wrong


def shown(run, cue, base):
	"""(SFCCMD, each mode's wrong cases)."""
	png, dump = base / f"{cue.stem}.png", base / f"{cue.stem}.dump"
	code, lines, err = framecheck.run_emulator(run, cue, FRAMES, png, dump_dir=dump)
	if code:
		sys.exit(f"FAIL {cue.stem}: exit {code}\n" + "\n".join(lines) + err[-2000:])
	regs = (dump / "vdp2-regs.bin").read_bytes()
	return int.from_bytes(regs[SFCCMD:SFCCMD + 2], "big"), cases_wrong(png)


def main():
	parser = argparse.ArgumentParser(description="The special colour calculation modes (#1139).")
	parser.add_argument("build", type=Path, help="the folder of the two discs")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()
	run = framecheck.resolve_run(args)
	print(f"emulator: {run}")
	ok = True
	with tempfile.TemporaryDirectory() as folder:
		register, wrong = shown(run, args.build / "scrn_sf_cc.cue", Path(folder))
		good = register == SFCCMD_WANT
		ok = ok and good
		print(f"{'PASS' if good else 'FAIL'} SFCCMD is {register:04X}H, want {SFCCMD_WANT:04X}H")
		for name, bad in zip(NAMES, wrong):
			ok = ok and not bad
			print(f"{'FAIL' if bad else 'PASS'} {name}" + "".join(f"\n     {line}" for line in bad))
		register, wrong = shown(run, args.build / "scrn_sf_cc_control.cue", Path(folder))
		good = register == 0 and [bool(bad) for bad in wrong] == [False, True, True, True]
		ok = ok and good
		print(f"{'PASS' if good else 'FAIL'} the control: SFCCMD {register:04X}H, wrong in "
			+ ", ".join(name for name, bad in zip(NAMES, wrong) if bad))
	return 0 if ok else 1


if __name__ == "__main__":
	sys.exit(main())
