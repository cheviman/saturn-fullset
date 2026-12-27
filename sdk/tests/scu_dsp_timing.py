#!/usr/bin/env python3
"""Name:         scu_dsp_timing.py
Description:  The expected screen of sdk/tests/scu_dsp_timing's DMA pages (cheviman/saturn-chevoz#214, pages 2 and 3,
              and #239, page 4), and its check: the lines the disc prints beside its pages, against the native's of
              26-12-2026. No console has run the disc, so a line that differs is a finding about the native; only the two
              controls, work RAM-H at add 2 with an immediate count out and in (measured by
              cheviman/saturn-fullset#49), fail the run.
Usage:        scu_dsp_timing.py --emulator <chevoz_headless> --bios <file> <disc.cue>
              scu_dsp_timing.py --log <the disc's SCI output as text>
Version:      0.1.0
Created:      26-12-2026
Modified:     26-12-2026
Author:       Sebastian Toyos

The expected screen. A long word of the patterns is A0iiB0ii, ii its index; FFFFFFFF is one nothing wrote.
- "dsp out <case> second N": the 16 long words at the destination after a DMA of 4 long words and one more of 1 at add 2
  with no new address; N is the half word where that fifth word landed, which is where WA0 was left.
- "dsp in <n>": the 8 words of data RAM after the same two DMAs inwards; the fifth shows where RA0 was left. n is
  target * 6 + case: targets work RAM-H, VDP1 VRAM, the RAM cartridge; cases add 0, 1, 2, 4, add 2 with the count in
  data RAM, add 2 held. Run it with a RAM cartridge, or 12 to 17 are empty.
The CS2 rows of page 4 (the CD block's registers, whatever they hold) are on the screen only.
"""
import argparse
import subprocess
import sys
import tempfile
from pathlib import Path

FRAMES = 2400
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
	"dsp in 3: A000B000 A002B002 A004B004 A006B006 A008B008 FFFFFFFF FFFFFFFF FFFFFFFF",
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


def run(args):
	with tempfile.TemporaryDirectory() as folder:
		sci = Path(folder) / "sci.txt"
		subprocess.run([args.emulator, args.disc, str(FRAMES), args.bios, "--drive", "ode", "--cart", "ram-4m",
			"--sci-out", str(sci), "--sci-until", "dsp done"], check=True, stdout=subprocess.DEVNULL)
		# A line of --sci-out is "frame cpu cycle byte", the byte in hex.
		data = bytes(int(line.split()[3], 16) for line in sci.read_text().splitlines() if len(line.split()) > 3)
		return data.decode("latin-1")


def main():
	parser = argparse.ArgumentParser(description="scu_dsp_timing's DMA pages against the expected screen")
	parser.add_argument("disc", nargs="?")
	parser.add_argument("--emulator")
	parser.add_argument("--bios")
	parser.add_argument("--log")
	args = parser.parse_args()
	if not args.log and not (args.disc and args.emulator and args.bios):
		parser.error("give --log, or a disc with --emulator and --bios")
	text = Path(args.log).read_text(encoding="latin-1") if args.log else run(args)
	got = {key(line.rstrip()): line.rstrip() for line in text.splitlines() if line.startswith(("dsp out", "dsp in"))}
	failed, differ = 0, 0
	for line in EXPECTED:
		seen = got.get(key(line))
		if seen != line:
			control = key(line) in CONTROLS
			failed += control or seen is None
			differ += 1
			print(f"{'FAIL' if control or seen is None else 'differs'}: expected {line}\n\tgot {seen}")
	print(f"scu_dsp_timing: {len(EXPECTED) - differ} of {len(EXPECTED)} lines as expected, {failed} failed")
	return 1 if failed else 0


if __name__ == "__main__":
	sys.exit(main())
