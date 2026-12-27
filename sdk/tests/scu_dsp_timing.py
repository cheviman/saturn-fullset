#!/usr/bin/env python3
"""
Name:         scu_dsp_timing.py
Description:  The SCU DSP disc (cheviman/saturn-chevoz#214, #224, #225, #239, #277) on the native emulator. Checks the
              controls: the SH-2 loop of 4,000 cycles reads about 500 counts, and the DSP DMA at add 2 into and out of
              work RAM-H leaves what the console's did (cheviman/saturn-fullset#49). The other DMA lines (pages 2 to 4)
              are compared with the native's of 27-12-2026 and a difference is only printed: no console has run them.
              PPAF after END, ENDI, a PC load and a step, and DSTA beside the levels and the DSP, are printed as the
              native gives them, to set beside the console's photo: not expected values.
Version:      0.2.1
Created:      26-12-2026
Modified:     27-12-2026 (dsp in 3: work RAM-H read a long word at a time at add 4, cheviman/saturn-chevoz#353)
Author:       Sebastian Toyos

The expected lines. A long word of the patterns is A0iiB0ii, ii its index; FFFFFFFF is one nothing wrote.
- "dsp out <case> second N": the 16 long words at the destination after a DMA of 4 long words and one more of 1 at add 2
  with no new address; N is the half word where that fifth word landed, which is where WA0 was left.
- "dsp in <n>": the 8 words of data RAM after the same two DMAs inwards; the fifth shows where RA0 was left. n is
  target * 6 + case: targets work RAM-H, VDP1 VRAM, the RAM cartridge (the run puts one in unless --cart says
  otherwise); cases add 0, 1, 2, 4, add 2 with the count in data RAM, add 2 held.
The CS2 rows of page 4 (the CD block's registers, whatever they hold) are on the screen only.

    py sdk/tests/scu_dsp_timing.py <scu_dsp_timing.cue> --emulator <chevoz_headless> --bios <file>
"""

import sys

import probe_run

CONTROLS = ("dsp out HW 2 control", "dsp in 2:")
EXPECTED = [
	"dsp out HW 1 second 8: A000B000 A001B001 A002B002 A003B003 A004B004 FFFFFFFF FFFFFFFF FFFFFFFF FFFFFFFF FFFFFFFF FFFFFFFF FFFFFFFF FFFFFFFF FFFFFFFF FFFFFFFF FFFFFFFF",
	"dsp out HW 2 control second 8: A000B000 A001B001 A002B002 A003B003 A004B004 FFFFFFFF FFFFFFFF FFFFFFFF FFFFFFFF FFFFFFFF FFFFFFFF FFFFFFFF FFFFFFFF FFFFFFFF FFFFFFFF FFFFFFFF",
	"dsp out HW 4 second 16: A000B000 FFFFFFFF A001B001 FFFFFFFF A002B002 FFFFFFFF A003B003 FFFFFFFF A004B004 FFFFFFFF FFFFFFFF FFFFFFFF FFFFFFFF FFFFFFFF FFFFFFFF FFFFFFFF",
	"dsp out HW 2 count in RAM second 8: A000B000 A001B001 A002B002 A003B003 A004B004 FFFFFFFF FFFFFFFF FFFFFFFF FFFFFFFF FFFFFFFF FFFFFFFF FFFFFFFF FFFFFFFF FFFFFFFF FFFFFFFF FFFFFFFF",
	"dsp out HW 2 held second 0: A004B004 A001B001 A002B002 A003B003 FFFFFFFF FFFFFFFF FFFFFFFF FFFFFFFF FFFFFFFF FFFFFFFF FFFFFFFF FFFFFFFF FFFFFFFF FFFFFFFF FFFFFFFF FFFFFFFF",
	"dsp out V1 1 second 8: A000B000 A001B001 A002B002 A003B003 A004FFFF B004FFFF FFFFFFFF FFFFFFFF FFFFFFFF FFFFFFFF FFFFFFFF FFFFFFFF FFFFFFFF FFFFFFFF FFFFFFFF FFFFFFFF",
	"dsp out V1 2 second 16: A000FFFF B000FFFF A001FFFF B001FFFF A002FFFF B002FFFF A003FFFF B003FFFF A004FFFF B004FFFF FFFFFFFF FFFFFFFF FFFFFFFF FFFFFFFF FFFFFFFF FFFFFFFF",
	"dsp out V1 4 second 32: A000FFFF FFFFFFFF B000FFFF FFFFFFFF A001FFFF FFFFFFFF B001FFFF FFFFFFFF A002FFFF FFFFFFFF B002FFFF FFFFFFFF A003FFFF FFFFFFFF B003FFFF FFFFFFFF",
	"dsp out V1 2 count in RAM second 16: A000FFFF B000FFFF A001FFFF B001FFFF A002FFFF B002FFFF A003FFFF B003FFFF A004FFFF B004FFFF FFFFFFFF FFFFFFFF FFFFFFFF FFFFFFFF FFFFFFFF FFFFFFFF",
	"dsp out V1 2 held second 0: A004FFFF B004FFFF A001FFFF B001FFFF A002FFFF B002FFFF A003FFFF B003FFFF FFFFFFFF FFFFFFFF FFFFFFFF FFFFFFFF FFFFFFFF FFFFFFFF FFFFFFFF FFFFFFFF",
	"dsp in 0: A000B000 A000B000 A000B000 A000B000 A000B000 FFFFFFFF FFFFFFFF FFFFFFFF",
	"dsp in 1: A000B000 A001B001 A002B002 A003B003 A004B004 FFFFFFFF FFFFFFFF FFFFFFFF",
	"dsp in 2: A000B000 A001B001 A002B002 A003B003 A004B004 FFFFFFFF FFFFFFFF FFFFFFFF",
	"dsp in 3: A000B000 A001B001 A002B002 A003B003 A004B004 FFFFFFFF FFFFFFFF FFFFFFFF",
	"dsp in 4: A000B000 A001B001 A002B002 A003B003 A004B004 FFFFFFFF FFFFFFFF FFFFFFFF",
	"dsp in 5: A000B000 A001B001 A002B002 A003B003 A000B000 FFFFFFFF FFFFFFFF FFFFFFFF",
	"dsp in 6: A000B000 A000B000 A000B000 A000B000 A000B000 FFFFFFFF FFFFFFFF FFFFFFFF",
	"dsp in 7: A000B000 A000B000 A000B000 A000B000 A000B000 FFFFFFFF FFFFFFFF FFFFFFFF",
	"dsp in 8: A000B000 A001B001 A002B002 A003B003 A004B004 FFFFFFFF FFFFFFFF FFFFFFFF",
	"dsp in 9: A000B000 A002B002 A004B004 A006B006 A008B008 FFFFFFFF FFFFFFFF FFFFFFFF",
	"dsp in 10: A000B000 A001B001 A002B002 A003B003 A004B004 FFFFFFFF FFFFFFFF FFFFFFFF",
	"dsp in 11: A000B000 A001B001 A002B002 A003B003 A000B000 FFFFFFFF FFFFFFFF FFFFFFFF",
	"dsp in 12: A000B000 A000B000 A000B000 A000B000 A000B000 FFFFFFFF FFFFFFFF FFFFFFFF",
	"dsp in 13: A000B000 A001B001 A002B002 A003B003 A004B004 FFFFFFFF FFFFFFFF FFFFFFFF",
	"dsp in 14: A000B000 A001B001 A002B002 A003B003 A004B004 FFFFFFFF FFFFFFFF FFFFFFFF",
	"dsp in 15: A000B000 A001B001 A002B002 A003B003 A004B004 FFFFFFFF FFFFFFFF FFFFFFFF",
	"dsp in 16: A000B000 A001B001 A002B002 A003B003 A004B004 FFFFFFFF FFFFFFFF FFFFFFFF",
	"dsp in 17: A000B000 A001B001 A002B002 A003B003 A000B000 FFFFFFFF FFFFFFFF FFFFFFFF",
]


def key(line):
	return line.split(" second ")[0] if line.startswith("dsp out") else line.split(":")[0] + ":"


def main():
	argv = sys.argv[1:]
	if "--cart" not in argv:
		argv += ["--cart", "ram-4m"]
	lines = probe_run.run(__doc__, 9000, "dsp done", argv)
	for line in lines:
		if line.startswith(("dsp ppaf ", "dsp dsta ", "dsp wait ", "dsp time ")):
			print("native " + line[4:])
	got = {key(l): l.rstrip() for l in lines if l.startswith(("dsp out ", "dsp in "))}
	checks = []
	for line in EXPECTED:
		seen = got.get(key(line))
		if key(line) in CONTROLS or seen is None:
			checks.append((seen == line, f"{key(line)} {'as expected' if seen == line else f'got {seen}'}"))
		elif seen != line:
			print(f"differs: expected {line}\n\tgot {seen}")
	control = next((l for l in lines if l.startswith("dsp time SH2 4000 cyc ")), "")
	ticks = int(control.split()[-1]) if control else 0
	probe_run.report(checks + [(495 <= ticks <= 515, f"the SH-2 loop of 4000 cycles: {ticks} counts of phi/8")])


if __name__ == "__main__":
	main()
