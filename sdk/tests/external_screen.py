#!/usr/bin/env python3
"""
Name:         external_screen.py
Description:  The external screen disc's script (#1061): runs sdk/tests/external_screen on an emulator, takes it to each
              step with the pad and checks the VDP2's registers in the dump: EXTEN's EXBGEN, NBG1's colours, display,
              priority and colour calculation (ST-058-R2, Table 2.2). Then the disc goes round to step 1, where
              vdp2_scrn_external_set(false) has been called, and its picture must be the one step 1 has at the start,
              before any call; the control, step 2's, must be another. No emulator has an external screen: what the
              VDP2 shows of it is the console's to say.
Version:      0.1.0
Created:      26-12-2026
Modified:     26-12-2026
Author:       Sebastian Toyos

    py sdk/tests/external_screen.py build/sdk/tests/external_screen [--out FOLDER] [emulator options]
"""

import argparse
import json
import pathlib
import sys

import framecheck

# The program starts near frame 855 (#832); the pad's presses come after it, PRESS_EVERY fields apart, PRESS_FIELDS down.
PRESS_FIRST = 1000
PRESS_EVERY = 20
PRESS_FIELDS = 6
# The pad's bytes with nothing pressed, and A's bit in the first (SMPC manual ST-169-R1, table 3.10): 0 is pressed
PAD_BYTE = 0xFF
PAD_A = 0x04

# The registers' offsets (ST-058-R2) and the bits looked at in each: EXTEN's EXBGEN and DASEL; BGON's N1ON and N1TPON;
# CHCTLA's N1CHCN and N1BMEN; CCCTL's N1CCEN; PRINA's N1PRIN; CCRNA's N1CCRT
MASKS = {"EXTEN": (0x002, 0x0003), "BGON": (0x020, 0x0202), "CHCTLA": (0x028, 0x3200), "CCCTL": (0x0EC, 0x0002),
	"PRINA": (0x0F8, 0x0700), "CCRNA": (0x108, 0x1F00)}
# Each step's values, in main.c's order. What a step leaves as it was isn't named.
OFF = {"EXTEN": 0x0000, "BGON": 0x0000, "CCCTL": 0x0000}
ON = {"EXTEN": 0x0001, "BGON": 0x0202, "CHCTLA": 0x3000, "CCCTL": 0x0000, "PRINA": 0x0400}
STEPS = [OFF, ON, ON, ON, dict(ON, CCCTL=0x0002, CCRNA=0x0F00)]


def pad(buttons):
	return {"peripheral1": "pad", "pad1a": PAD_BYTE & ~buttons, "pad1b": PAD_BYTE}


def main(argv=None):
	parser = argparse.ArgumentParser(description="The external screen disc (#1061).")
	parser.add_argument("build", help="the folder with external_screen.cue (build/sdk/tests/external_screen)")
	parser.add_argument("--out", default=None, help="output folder (default: <build>/external_screen_out)")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args(argv)

	build = pathlib.Path(args.build)
	out = pathlib.Path(args.out) if args.out else build / "external_screen_out"
	out.mkdir(parents=True, exist_ok=True)
	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(str(e), file=sys.stderr)
		return 2
	print("emulator: %s" % run)

	failures = 0
	pictures = []
	for presses in range(len(STEPS) + 1):
		step = presses % len(STEPS)
		inputs = [{"frame": PRESS_FIRST - PRESS_EVERY, "set": pad(0)}]
		for k in range(presses):
			inputs += [{"frame": PRESS_FIRST + k * PRESS_EVERY, "set": pad(PAD_A)},
				{"frame": PRESS_FIRST + k * PRESS_EVERY + PRESS_FIELDS, "set": pad(0)}]
		steps = out / ("press%d.json" % presses)
		steps.write_text(json.dumps(inputs, indent=1), encoding="utf-8")
		png, dump = out / ("press%d.png" % presses), out / ("press%d" % presses)
		code, _lines, stderr = framecheck.run_emulator(run, str(build / "external_screen.cue"),
			PRESS_FIRST + len(STEPS) * PRESS_EVERY + PRESS_EVERY, str(png), input_path=str(steps), dump_dir=str(dump))
		if code != 0:
			print("FAIL the emulator exited %d: %s" % (code, stderr.strip()[-300:]))
			return 1
		regs = (dump / "vdp2-regs.bin").read_bytes()
		got = {name: int.from_bytes(regs[at:at + 2], "big") & mask for name, (at, mask) in MASKS.items()}
		wrong = {name: got[name] for name, value in STEPS[step].items() if got[name] != value}
		failures += bool(wrong)
		print("%s step %d after %d presses: %s" % ("FAIL" if wrong else "ok  ", step + 1, presses,
			" ".join("%s %04X" % (name, got[name]) for name in STEPS[step])))
		pictures.append(framecheck.read_rgba(str(png)))

	same, other = pictures[0] == pictures[-1], pictures[0] == pictures[1]
	failures += (not same) + other
	print("%s step 1 with vdp2_scrn_external_set(false) called %s the picture from before any call" % (
		"ok  " if same else "FAIL", "is" if same else "isn't"))
	print("%s the control: step 2's %s" % ("FAIL" if other else "ok  ", "is it too" if other else "is another"))
	print("external_screen: %s" % ("FAIL %d" % failures if failures else "ok"))
	return 1 if failures else 0


if __name__ == "__main__":
	sys.exit(main())
