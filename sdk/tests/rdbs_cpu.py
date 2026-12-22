#!/usr/bin/env python3
"""
Name:         rdbs_cpu.py
Description:  Runs the RDBS disc (#34) on the native emulator and reads its record: compress's memcpy control into
              high work RAM and VDP2 VRAM banks A0, A1 and B0, display off, under four RAMCTL values (rdbs_cpu_test.h).
              It checks that each arm's RAMCTL reads back as written and prints the figures.
Version:      0.2.2
Created:      08-12-2026
Modified:     22-12-2026 (0.2.2: the tolerance is 30, #931), 21-12-2026 (0.2.1: RDBS_WRAP_TOLERANCE_TICKS, the console's; 0.2.0: the windows' failures and the wrap control, and --old-mask, the disc with the
              windows at mask 14 that the wrap control must catch, #865),
              16-12-2026 (0.1.1: frames counted from power on with the console drive's boot, #832),
              08-12-2026
Author:       Sebastian Toyos

Why it is built this way: compress 0.2.1's memcpy into VDP2 VRAM A0 gave the console 6.22 cycles a longword with
RAMCTL 0301H (29-11 and 30-11-2026) and 6.15 with 1300H (08-12-2026), and #389 changed two of RAMCTL's fields
between them. The disc times the same copy under each combination, so the console's page says which field it is.
What is checked is that every arm's RAMCTL reads back as written (the control, which never writes it, must fail
there) and that the record is whole. The figures are printed, not checked against compress's console figures: they
belong to another program, and the copy's time moves with the program around it (the native, on 08-12-2026, gives
6.12 and 6.20 into high work RAM and A0 on compress's disc and 6.09 and 6.22 on this one, with memcpy at the same
alignment). What the disc answers is the difference between the arms on one console, which the console's page gives.
The console's page (`E-34 rdbs 50e59d8`, 08-12-2026): no difference, every arm 6.12 into high work RAM and 6.18-6.19
into A0, A1 and B0; the native gives 6.09 and 6.22.

The memcpy windows run at SR mask 15 since #865, as compress's since #850: at 14 the FRT's overflow handler ran inside
a window that a wrap fell in, and its ticks counted as the copy's. The wrap control times the same window with the
wrap past it and in its middle; the two must be within RDBS_WRAP_TOLERANCE_TICKS (30: the console gave 30 at 15
and 53 at 14, 21-12-2026). --old-mask runs the disc built
with the windows at 14, where that check must fail (with --expect-fail wrap), so the control is shown to catch it.

    py sdk/tests/rdbs_cpu.py <build>/tests/rdbs_cpu [--control | --old-mask] [--expect-fail TEXT] [--emulator ...]
"""

import argparse
import pathlib
import struct
import sys

# framecheck and compress live in sdk/tests, this script's folder.
HERE = pathlib.Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))

import compress
import framecheck

# Janus discs reach main() near frame 855 with the US BIOS; the run itself is under a second.
FRAMES = 1380


def median_spread(values):
	v = sorted(values)
	return v[(len(v) - 1) // 2], v[-1] - v[0]


def main(argv=None):
	parser = argparse.ArgumentParser(description="The RDBS disc (#34).")
	parser.add_argument("build", help="the folder with the discs")
	parser.add_argument("--control", action="store_true", help="run the control disc")
	parser.add_argument("--old-mask", action="store_true",
		help="run the disc whose windows are at mask 14, as before #865: its wrap check must fail")
	parser.add_argument("--expect-fail", action="append", default=[], metavar="TEXT",
		help="the run must fail and each TEXT must be in some FAIL line")
	parser.add_argument("--out", default=None, help="output directory (default: <build>/rdbs_cpu_out)")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args(argv)

	h = compress.read_header(HERE / "rdbs_cpu" / "rdbs_cpu_test.h", prefix="RDBS")
	c = compress.read_header(HERE / "compress" / "compress_test.h")

	build = pathlib.Path(args.build)
	out_dir = pathlib.Path(args.out) if args.out else build / "rdbs_cpu_out"
	out_dir.mkdir(parents=True, exist_ok=True)

	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(str(e), file=sys.stderr)
		return 2

	disc = "rdbs_cpu_control" if args.control else ("rdbs_cpu_old_mask" if args.old_mask else "rdbs_cpu")
	dump = out_dir / ("dump_" + disc)
	code, _, stderr = framecheck.run_emulator(run, str(build / (disc + ".cue")), FRAMES, str(out_dir / (disc + ".png")),
		dump_dir=str(dump))
	if code != 0:
		print(stderr, file=sys.stderr)
		return 2

	vram = (dump / "vdp2-vram.bin").read_bytes()
	words = h["RDBS_RECORD_WORDS"]
	rec = struct.unpack(">%dI" % words, vram[h["RDBS_RECORD_OFFSET"]:h["RDBS_RECORD_OFFSET"] + 4 * words])

	fail_lines = []

	def fail(line):
		print("FAIL " + line)
		fail_lines.append(line)

	if rec[h["RDBS_W_MAGIC"]] != h["RDBS_MAGIC"] or rec[h["RDBS_W_DONE"]] != h["RDBS_DONE"]:
		fail("record: magic %08X, done %08X" % (rec[h["RDBS_W_MAGIC"]], rec[h["RDBS_W_DONE"]]))
		return 1

	arms, dests, reps = h["RDBS_ARMS"], h["RDBS_DESTS"], h["RDBS_REPS"]
	iterations = c["COMPRESS_CTL_ITERATIONS"]
	tick = c["COMPRESS_TICK_CYCLES"]
	names = ["hwram", "A0", "A1", "B0"]

	print("ramctl read    " + "".join("%14s" % n for n in names))
	for a in range(arms):
		want = h["RDBS_RAMCTL_ARM%d" % a]
		got = rec[h["RDBS_W_RAMCTL"] + a] & 0xFFFF
		cells = []
		for d in range(dests):
			x100 = []
			for r in range(reps):
				i = h["RDBS_W_TICKS"] + ((a * dests + d) * reps + r) * 2
				full, half = rec[i], rec[i + 1]
				x100.append(((full - half) * tick * 100 + iterations // 2) // iterations)
			m, s = median_spread(x100)
			cells.append((m, s))
		print("%04X   %04X   " % (want, got) + "".join("%8.2f +%4.2f" % (m / 100, s / 100) for m, s in cells))
		if got != want:
			fail("arm %d: RAMCTL reads %04XH, written %04XH" % (a, got, want))

	# At mask 15 a window counts one wrap at most: one that read a whole wrap or more is wrong, not slow (#865).
	if rec[h["RDBS_W_FAILURES"]] != 0:
		fail("failures: %d windows past one FRT wrap" % rec[h["RDBS_W_FAILURES"]])
	off, on = rec[h["RDBS_W_WRAP"]], rec[h["RDBS_W_WRAP"] + 1]
	print("wrap control: %d ticks with the wrap past the window, %d with it inside" % (off, on))
	if abs(on - off) > h["RDBS_WRAP_TOLERANCE_TICKS"]:
		fail("wrap: %d ticks against %d, %d apart (within %d): the overflow handler is in the window"
			% (on, off, abs(on - off), h["RDBS_WRAP_TOLERANCE_TICKS"]))

	if args.expect_fail:
		if not fail_lines:
			print("rdbs_cpu: CONTROL: no failures, expected failures")
			return 1
		missing = [t for t in args.expect_fail if not any(t in line for line in fail_lines)]
		if missing:
			print("rdbs_cpu: CONTROL: no FAIL line names %s" % ", ".join(missing))
			return 1
		print("rdbs_cpu: failed as expected")
		return 0

	if fail_lines:
		print("rdbs_cpu: %d FAIL lines" % len(fail_lines))
		return 1
	print("rdbs_cpu: passed")
	return 0


if __name__ == "__main__":
	sys.exit(main())
