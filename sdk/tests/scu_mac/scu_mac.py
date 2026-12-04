# Name:         scu_mac.py
# Description:  The SCU interrupt entries' test (#424, #425): runs the scu_mac disc, whose main loop sums 64 products
#               with MAC.L again and again while an interrupt's handler multiplies, SCU timer 0's once a frame and
#               then the A-Bus's external interrupt 0's (the CD block's Q subcode updates), and reads the lines the
#               program writes to Mednafen's debug port, one a phase. The disc must have no wrong sum. With
#               --control, the control disc, whose handlers are set with the BIOS's call alone and so leave MACL
#               changed under the sum, must have some in each phase. With --refused set or get, a scu_mac_refuse_ disc,
#               which sets 4EH or gets 60H, must stop there with a failed assert's text on the SCI (#425).
#               Then the program samples IST with the A-Bus masked, once a Q subcode update has raised an external
#               bit, as many times as the interrupts: SCU_IC_IST_EXTERNAL_00 (bit 16, SCU User's Manual Table 2.1)
#               must be set in every sample and no other external bit in any (#434). The scu_mac_ist_control disc
#               reads the bit libyaul's numbering named first (bit 31): run like scu_mac it must fail that check,
#               and with --ist-control it passes only where it does, the named bit set in none of the samples and
#               another external bit in all of them.
#               0.5.0: the samples were read in external 00's handler, where the SH-2 taking the interrupt has
#               already cleared the bit on the console (#284).
# Version:      0.5.0
# Created:      03-12-2026
# Modified:     04-12-2026
# Author:       Sebastian Toyos
#
#   py sdk/tests/scu_mac/scu_mac.py build/sdk/tests/scu_mac/scu_mac.cue
#   py sdk/tests/scu_mac/scu_mac.py build/sdk/tests/scu_mac/scu_mac_control.cue --control
#   py sdk/tests/scu_mac/scu_mac.py build/sdk/tests/scu_mac/scu_mac_ist_control.cue --ist-control
#   py sdk/tests/scu_mac/scu_mac.py build/sdk/tests/scu_mac/scu_mac_refuse_set.cue --refused set
#   py sdk/tests/scu_mac/scu_mac.py build/sdk/tests/scu_mac/scu_mac_refuse_get.cue --refused get

import argparse
import os
import pathlib
import re
import sys
import tempfile

sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
import framecheck
from sci_out import parse_sci_out

HERE = pathlib.Path(__file__).resolve().parent

# main.c's phases, in order.
PHASES = ("timer0", "external0")
# What a refused vector's crash says on the SCI (scu_ic.c's _refused_title_put), for each disc's vector and the
# function that refused it (refuse.c's VECTOR_NO_FACTOR and VECTOR_PAST). Not an assert's text since #425's own
# fix: a program built with NDEBUG has none (tests/log.py's noassert build).
REFUSED_TEXT = "Vector refused: %08XH is not one of scu_ic_interrupt_t's (SCU User's Manual, Table 2.1, p.27), in %s"
REFUSED_FUNCTION = {"set": "scu_ic_ihr_set", "get": "scu_ic_ihr_get"}
REFUSED_VECTOR = {"set": 0x4E, "get": 0x60}


def defines():
	"""scu_mac.h's #define SCU_MAC_<NAME> <integer> lines, as a dict without the prefix."""
	values = {}
	for line in (HERE / "scu_mac.h").read_text(encoding="utf-8").splitlines():
		m = re.match(r"#define\s+SCU_MAC_(\w+)\s+(-?\d+)\s*$", line)
		if m:
			values[m.group(1)] = int(m.group(2))
	return values


def phase_faults(name, result, d, control):
	"""A list of what is wrong in one phase's line."""
	runs, wrong, interrupts = result
	print("%s: runs %d, wrong %d, interrupts %d" % (name, runs, wrong, interrupts))
	faults = []
	if interrupts < d["INTERRUPTS"]:
		faults.append("%s: only %d interrupts, not %d: the handler didn't run" % (name, interrupts, d["INTERRUPTS"]))
	if runs < d["RUNS_MIN"]:
		faults.append("%s: only %d sums, not %d" % (name, runs, d["RUNS_MIN"]))
	if not control and wrong != 0:
		faults.append("%s: %d of %d sums wrong: an SCU handler changed MACH or MACL under the main loop"
		              % (name, wrong, runs))
	if control and wrong == 0:
		faults.append("%s: the control had no wrong sum in %d: its handler's MUL.L changed nothing, so the test "
		              "can't tell the entries from the BIOS's call alone" % (name, runs))
	return faults


def ist_faults(debug_text, d, ist_control):
	"""#434: the IST bit named for external interrupt 00 is set in every sample of IST taken with the A-Bus masked
	after a Q subcode update, no other external one. With ist_control, the control's numbering (libyaul's bit 31):
	its named bit set in no sample, another in all."""
	matches = re.findall(r"^scu_mac ist external00 samples (\d+) named (\d+) other (\d+)\s*$", debug_text, re.M)
	if not matches:
		return ["the program wrote no IST line"]
	samples, named, other = map(int, matches[-1])
	wanted = d["INTERRUPTS"]
	print("ist: %d of %d samples rose, the named bit set in %d, another external bit in %d"
	      % (samples, wanted, named, other))
	faults = []
	if samples != wanted:
		faults.append("only %d of %d IST samples saw an external bit rise within %d fields"
		              % (samples, wanted, d["IST_WAIT_FIELDS"]))
	if ist_control:
		if named != 0 or other != samples:
			faults.append("the IST control's named bit was set in %d of %d samples and another external bit in %d: "
			              "libyaul's numbering would give 0 and %d" % (named, samples, other, samples))
		elif samples == wanted:
			print("control: IST's bit named as libyaul did (bit 31) was set in none of the %d samples, another "
			      "external bit in all of them, as it must" % samples)
		return faults
	if named != samples:
		faults.append("IST's bit named SCU_IC_IST_EXTERNAL_00 was set in %d of %d samples: the name isn't IST's "
		              "bit 16 (SCU User's Manual Table 2.1)" % (named, samples))
	if other != 0:
		faults.append("another of IST's external bits was set in %d of the samples" % other)
	return faults


def sums_faults(debug_text, d, control):
	faults = []
	for name in PHASES:
		matches = re.findall(r"^scu_mac %s runs (\d+) wrong (\d+) interrupts (\d+)\s*$" % name, debug_text, re.M)
		if not matches:
			faults.append("the program wrote no %s line in %d frames" % (name, d["FRAMES"]))
			continue
		faults += phase_faults(name, tuple(map(int, matches[-1])), d, control)
	return faults


def refused_text(which):
	return REFUSED_TEXT % (REFUSED_VECTOR[which], REFUSED_FUNCTION[which])


def refused_faults(debug_text, sci_text, which):
	faults = []
	if "scu_mac refuse before" not in debug_text:
		faults.append("the program never got to the call")
	if "scu_mac refuse survived" in debug_text:
		faults.append("the program went past the call: the vector was taken")
	text = refused_text(which)
	if text not in sci_text:
		faults.append("no %r on the SCI: %r" % (text, sci_text[:300]))
	return faults


def main():
	parser = argparse.ArgumentParser(description="SCU interrupt entries' test (#424, #425)")
	parser.add_argument("cue", help="scu_mac.cue, scu_mac_control.cue or a scu_mac_refuse_ one")
	mode = parser.add_mutually_exclusive_group()
	mode.add_argument("--control", action="store_true", help="run the control disc")
	mode.add_argument("--refused", choices=sorted(REFUSED_FUNCTION), help="run a scu_mac_refuse_ disc")
	mode.add_argument("--ist-control", action="store_true", help="run the scu_mac_ist_control disc (#434)")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()

	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print("FAIL %s" % e)
		return 2

	if run.kind != "native":
		print("FAIL the test reads the native's --mednafen-debug and --sci-out, which the other emulator doesn't write")
		return 2

	d = defines()
	cue = pathlib.Path(args.cue)

	with tempfile.TemporaryDirectory() as tmp:
		png = pathlib.Path(tmp) / "frame.png"
		text = pathlib.Path(tmp) / "debug.txt"
		sci = pathlib.Path(tmp) / "sci.txt"

		extra = ["--mednafen-debug", str(text)]
		if args.refused:
			extra += ["--sci-out", str(sci)]
		code, _, stderr = framecheck.run_emulator(run, cue, d["FRAMES"], png, extra_args=extra)
		if code != 0:
			print("FAIL the emulator ended with %d: %s" % (code, stderr.strip()[-400:]))
			return 1

		debug_text = text.read_bytes().decode("latin-1")
		if args.refused:
			sci_text = bytes(line[3] for line in parse_sci_out(sci)).decode("latin-1")
			faults = refused_faults(debug_text, sci_text, args.refused)
		else:
			faults = sums_faults(debug_text, d, args.control) + ist_faults(debug_text, d, args.ist_control)

		for f in faults:
			print("FAIL: %s" % f)
		if faults:
			return 1

		if args.refused:
			print("ok: %s refused the vector, with %s" % (REFUSED_FUNCTION[args.refused], refused_text(args.refused)))
		elif args.ist_control:
			print("ok: no wrong sum in either phase, and the IST control's bit isn't external interrupt 00's")
		elif args.control:
			print("ok: the control's wrong sums, in each phase, show the handler's MUL.L reaches the main loop")
		else:
			print("ok: no wrong sum in either phase, and IST's bit 16 named external interrupt 00's")
		print("scu_mac: passed")
		return 0


if __name__ == "__main__":
	sys.exit(main())
