#!/usr/bin/env python3
"""
Name:         ramctl.py
Description:  Runs the RAMCTL disc on the native emulator and checks the register as Janus's start leaves it (#389):
              colour RAM mode 1, both VRAMs divided, the coefficient table in VRAM and every rotation data bank
              select at 0. The control sets mode 0 and must fail on CRMD only.
Version:      0.1.1
Created:      01-12-2026
Modified:     16-12-2026 (0.1.1: frames counted from power on with the console drive's boot, #832),
              01-12-2026
Author:       Sebastian Toyos

Why it is built this way: RAMCTL (18000EH) is a read/write register (ST-058-R2, RAM Control Register, p. 45), and
the dump's vdp2-regs.bin holds it at offset 0EH. The expected value is Janus's start, field by field: CRMD 01B
(__vdp2_cram_init's mode 1), VRBMD and VRAMD 1 (vdp2_vram.c's default control divides both VRAMs), CRKTE 0 (the
coefficients in VRAM) and the RDBS fields 0 (no VRAM is RBG0's). Before #389, vdp2_vram_control_set cleared CRMD's
low bit and set RDBSA0, and the register was 0301H. The control disc sets mode 0 after the start, so it must fail
on CRMD and nowhere else: a check that fails on it says the register was read.

    py sdk/tests/ramctl/ramctl.py <build>/tests/ramctl [--control] [--expect-fail TEXT] [--emulator ...]
"""

import argparse
import pathlib
import sys

# framecheck lives in sdk/tests, the parent of this script's folder.
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent.parent))

import framecheck

# Janus discs reach main() near frame 855; 1380 leaves room.
FRAMES = 1380

# RAMCTL in vdp2-regs.bin, and its fields (ST-058-R2 p. 45).
RAMCTL_OFFSET = 0x0E
FIELDS = (
	# name, shift, mask, expected
	("CRKTE", 15, 0x1, 0),
	("CRMD", 12, 0x3, 1),
	("VRBMD", 9, 0x1, 1),
	("VRAMD", 8, 0x1, 1),
	("RDBS", 0, 0xFF, 0),
)


def main(argv=None):
	parser = argparse.ArgumentParser(description="The RAMCTL test (#389).")
	parser.add_argument("build", help="the folder with the discs")
	parser.add_argument("--control", action="store_true", help="run the control disc")
	parser.add_argument("--expect-fail", action="append", default=[], metavar="TEXT",
		help="the run must fail and each TEXT must be in some FAIL line")
	parser.add_argument("--out", default=None, help="output directory (default: <build>/ramctl_out)")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args(argv)

	build = pathlib.Path(args.build)
	out_dir = pathlib.Path(args.out) if args.out else build / "ramctl_out"
	out_dir.mkdir(parents=True, exist_ok=True)

	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(str(e), file=sys.stderr)
		return 2

	disc = "ramctl_control" if args.control else "ramctl"
	dump = out_dir / ("dump_" + disc)
	code, _, stderr = framecheck.run_emulator(run, str(build / (disc + ".cue")), FRAMES, str(out_dir / (disc + ".png")),
		dump_dir=str(dump))
	if code != 0:
		print(stderr, file=sys.stderr)
		return 2

	regs_path = dump / "vdp2-regs.bin"
	if not regs_path.exists():
		print("ramctl: FAIL: %s not found" % regs_path)
		return 1
	regs = regs_path.read_bytes()
	ramctl = int.from_bytes(regs[RAMCTL_OFFSET:RAMCTL_OFFSET + 2], "big")
	print("RAMCTL %04XH" % ramctl)

	fail_lines = []
	for name, shift, mask, want in FIELDS:
		got = (ramctl >> shift) & mask
		if got != want:
			line = "FAIL %s: %d, expected %d" % (name, got, want)
			print(line)
			fail_lines.append(line)
		else:
			print("ok   %s %d" % (name, got))

	if args.expect_fail:
		if not fail_lines:
			print("ramctl: CONTROL: no failures, expected failures")
			return 1
		missing = [t for t in args.expect_fail if not any(t in line for line in fail_lines)]
		if missing:
			print("ramctl: CONTROL: no FAIL line names %s" % ", ".join(missing))
			return 1
		print("ramctl: failed as expected")
		return 0

	if fail_lines:
		print("ramctl: %d FAIL lines" % len(fail_lines))
		return 1
	print("ramctl: passed")
	return 0


if __name__ == "__main__":
	sys.exit(main())
