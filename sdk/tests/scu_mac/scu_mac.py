# Name:         scu_mac.py
# Description:  The SCU interrupt entries' test (#424): runs the scu_mac disc, whose main loop sums 64 products
#               with MAC.L again and again while SCU timer 0's handler multiplies once a frame, and reads the line
#               the program writes to Mednafen's debug port. The disc must have no wrong sum. With --control, the
#               control disc, whose handler is set with the BIOS's call alone and so leaves MACL changed under the
#               sum, must have some.
# Version:      0.1.0
# Created:      03-12-2026
# Modified:     03-12-2026
# Author:       Sebastian Toyos
#
#   py sdk/tests/scu_mac/scu_mac.py build/sdk/tests/scu_mac/scu_mac.cue
#   py sdk/tests/scu_mac/scu_mac.py build/sdk/tests/scu_mac/scu_mac_control.cue --control

import argparse
import os
import pathlib
import re
import sys
import tempfile

sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
import framecheck

HERE = pathlib.Path(__file__).resolve().parent


def defines():
	"""scu_mac.h's #define SCU_MAC_<NAME> <integer> lines, as a dict without the prefix."""
	values = {}
	for line in (HERE / "scu_mac.h").read_text(encoding="utf-8").splitlines():
		m = re.match(r"#define\s+SCU_MAC_(\w+)\s+(-?\d+)\s*$", line)
		if m:
			values[m.group(1)] = int(m.group(2))
	return values


def main():
	parser = argparse.ArgumentParser(description="SCU interrupt entries' test (#424)")
	parser.add_argument("cue", help="scu_mac.cue or scu_mac_control.cue")
	parser.add_argument("--control", action="store_true", help="run the control disc")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()

	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print("FAIL %s" % e)
		return 2

	if run.kind != "native":
		print("FAIL the test reads the native's --mednafen-debug, which the other emulator doesn't write")
		return 2

	d = defines()
	cue = pathlib.Path(args.cue)

	with tempfile.TemporaryDirectory() as tmp:
		png = pathlib.Path(tmp) / "frame.png"
		text = pathlib.Path(tmp) / "debug.txt"

		code, _, stderr = framecheck.run_emulator(run, cue, d["FRAMES"], png,
		                                          extra_args=["--mednafen-debug", str(text)])
		if code != 0:
			print("FAIL the emulator ended with %d: %s" % (code, stderr.strip()[-400:]))
			return 1

		debug_text = text.read_bytes().decode("latin-1")
		matches = re.findall(r"^scu_mac runs (\d+) wrong (\d+) interrupts (\d+)\s*$", debug_text, re.M)
		if not matches:
			print("FAIL the program wrote no result line in %d frames" % d["FRAMES"])
			return 1

		runs, wrong, interrupts = map(int, matches[-1])

		print("runs %d, wrong %d, interrupts %d" % (runs, wrong, interrupts))

		faults = []
		if interrupts < d["INTERRUPTS"]:
			faults.append("only %d interrupts, not %d: the handler didn't run" % (interrupts, d["INTERRUPTS"]))
		if runs < d["RUNS_MIN"]:
			faults.append("only %d sums, not %d" % (runs, d["RUNS_MIN"]))
		if not args.control and wrong != 0:
			faults.append("%d of %d sums wrong: an SCU handler changed MACH or MACL under the main loop" % (wrong, runs))
		if args.control and wrong == 0:
			faults.append("the control had no wrong sum in %d: its handler's MUL.L changed nothing, so the test "
			              "can't tell the entries from the BIOS's call alone" % runs)

		for f in faults:
			print("FAIL: %s" % f)
		if faults:
			return 1

		if args.control:
			print("ok: the control's %d wrong sums of %d show the handler's MUL.L reaches the main loop" % (wrong, runs))
		else:
			print("ok: %d sums, none wrong, across %d interrupts" % (runs, interrupts))
		print("scu_mac: passed")
		return 0


if __name__ == "__main__":
	sys.exit(main())