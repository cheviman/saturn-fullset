#!/usr/bin/env python3
"""
Name:         mult_timing.py
Description:  Runs the multiplier's timing disc (sdk/tests/mult_timing, #954) on the native and checks each figure
              against what the native charges; or prints a console's record.
Version:      0.1.0
Created:      24-12-2026
Modified:     24-12-2026
Author:       Sebastian Toyos

    py sdk/tests/mult_timing.py build/sdk [--control]       # with the target mult_timing_disc built
    py sdk/tests/mult_timing.py --record vdp2-vram.bin      # a dump of a console's VDP2 VRAM, from its start

The disc is for the console: the native charges a MAC.L and a DMULS.L 4 cycles whatever comes after them
(cheviman/saturn-chevoz#327), so here it proves the disc measures what it says, not what the SH-2 does. The check:

- each control row, a NOP in the multiplication's place, takes its instructions' states and nothing else (SH7604 manual,
  tables 2.12 to 2.17: 1 each here), which holds on the console too;
- each multiplication takes 4 cycles, and a MAC.L 1 more where it is at 4n + 2, whose reads meet the fetch (#75).

--control expects 2 cycles a multiplication, the least the manual gives: every figure must fail. What the console says is
read as: a figure that falls as the instructions after it grow is time those instructions had for free.
"""

import argparse
import struct
import sys
import tempfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

import audio_codecs                                                                     # noqa: E402
import framecheck                                                                       # noqa: E402

HEADER = Path(__file__).resolve().parent / "mult_timing" / "mult_timing_test.h"
DISC = "tests/mult_timing/mult_timing.cue"
FRAMES = 1500
DONE_LINE = "mult_timing: done"
CYCLES_PER_TICK = 8
# A figure is of whole ticks: one each way of its two runs, 8 cycles over 16,000 multiplications, and its control's.
TOLERANCE = 0.005

ROWS = ("mac.l", "mac.l at 4n+2", "mac.l, sts", "dmuls.l", "dmuls.l, sts")
STS = (0, 0, 1, 0, 1)
MULT = 4.0
# The share of each row's MAC.L at 4n + 2, by gap. With none after it the last of the eight is there and the BF/S
# follows it, which the native doesn't charge: 3 of 8.
MISPLACED = ((3 / 8, 0, 1 / 2, 0), (1 / 2, 1, 1 / 2, 1), (0, 1 / 2, 0, 1 / 2), (0, 0, 0, 0), (0, 0, 0, 0))
CONTROL_MULT = 2.0


def main():
	parser = argparse.ArgumentParser(description="The multiplier's timing disc on the native (#954).")
	parser.add_argument("build", nargs="?", help="the SDK's build folder")
	parser.add_argument("--control", action="store_true", help="expect 2 cycles a multiplication: all must fail")
	parser.add_argument("--record", metavar="FILE", help="print a console's record: a dump of VDP2 VRAM from its start")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()
	h = audio_codecs.read_header(HEADER, "MT")

	if args.record:
		vram = Path(args.record).read_bytes()
	elif args.build:
		run = framecheck.resolve_run(args)
		with tempfile.TemporaryDirectory(prefix="janus-mult-") as folder:
			folder = Path(folder)
			extra = ["--sci-out", folder / "sci.txt", "--sci-until", DONE_LINE] if run.kind == "native" else None
			code, lines, errors = framecheck.run_emulator(run, Path(args.build) / DISC, FRAMES, folder / "f.png",
				dump_dir=folder / "dump", extra_args=extra)
			if code:
				print("\n".join(lines[-5:]) + errors)
				return 1
			vram = (folder / "dump" / "vdp2-vram.bin").read_bytes()
	else:
		parser.error("the build's folder, or --record")

	word = lambda at: struct.unpack_from(">I", vram, at * 4)[0]
	if word(h["W_MAGIC"]) != h["MAGIC"] or word(h["W_DONE"]) != h["DONE"] or word(h["W_VERSION"]) != h["VERSION"]:
		print("FAIL: no finished record of this version of the disc")
		return 1

	units = word(h["W_ITERATIONS"]) * h["UNITS"]
	bad_controls = bad = 0
	print("cycles the multiplication takes, by the instructions after it; its control's whole unit")
	print(f"{'':14}" + "".join(f"{g:>8}" for g in range(h["GAPS"])) + "   " + "".join(f"{g:>8}" for g in range(h["GAPS"])))
	for row, name in enumerate(ROWS):
		costs, controls = [], []
		for gap in range(h["GAPS"]):
			at = h["W_TICKS"] + (row * h["GAPS"] + gap) * h["TICKS_WORDS"]
			ticks = lambda which: (word(at + h[which] + 1) - word(at + h[which])) * CYCLES_PER_TICK
			frame = (h["FRAME_STATES"] + (row == h["MAC_ODD"])) * word(h["W_ITERATIONS"])
			costs.append(1 + (ticks("T_KERNEL") - ticks("T_CONTROL")) / units)
			controls.append((ticks("T_CONTROL") - frame) / units)
			bad_controls += abs(controls[-1] - (1 + gap + STS[row])) > TOLERANCE
			expected = CONTROL_MULT if args.control else MULT + MISPLACED[row][gap]
			bad += abs(costs[-1] - expected) > TOLERANCE
		print(f"{name:14}" + "".join(f"{c:8.3f}" for c in costs) + "   " + "".join(f"{c:8.3f}" for c in controls))

	figures = len(ROWS) * h["GAPS"]
	if bad_controls:
		print(f"FAIL: {bad_controls} of {figures} control rows don't take their instructions' states")
		return 1
	print(f"controls OK: {figures} loops without a multiplication take their instructions' states")
	if args.record:
		return 0
	if args.control:
		print(f"CONTROL {'OK' if bad == figures else 'FAILED'}: {bad} of {figures} figures fail against 2 cycles")
		return 0 if bad == figures else 1
	print(f"{'FAIL' if bad else 'PASS'}: {figures - bad} of {figures} are what the native charges")
	return 1 if bad else 0


if __name__ == "__main__":
	sys.exit(main())
