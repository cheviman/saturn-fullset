#!/usr/bin/env python3
"""
Name:         smpc_intback_p2md.py
Description:  The test of INTBACK's port 2 in 0-byte mode through smpc_smc_intback_call (#791): builds
              sdk/tests/smpc_intback_p2md's two discs against a reference build of the SDK, runs them on the native
              emulator with a 6P multitap of six pads on each port and checks that with P2MD 11 port 2's data is left
              out of the result. The control disc sends as the call did before #791 and must show it there.
Version:      0.1.1
Created:      15-12-2026
Modified:     16-12-2026 (0.1.1: frames counted from power on with the console drive's boot, #832),
              15-12-2026
Author:       Sebastian Toyos

Before #791 the call masked IREG1 with 7FH and dropped bit 7, P2MD1: P2MD 11 (ST-169-R1 p. 37, "the port is not
accessed") went out as 01. The known answer is the manual's layout of the result (figure 3.10, p. 62; figure 3.11,
p. 63), not what the emulator gives: each port's data is its port status byte (16H for a 6P multitap, table 3.21), then
each tap's peripheral ID and data, and a digital pad's are 02H and two bytes (table 3.10, p. 76), so 19 bytes a port.
The OREGs hold 32 bytes a batch and the SR's NPE says more remain (p. 49):

  - port 2 in 15-byte mode: 38 bytes, so a first batch of 32 with NPE and a second of 6;
  - port 2 in 0-byte mode: port 1's 19 bytes alone, one batch, no NPE.

The discs run both shots one after the other. The first, with port 2 in 15-byte mode, is the harness's own control: it
must give the 38 bytes in two batches on both discs, so that one batch in the second shot is port 2 left out and not
a port that gave nothing. The SR's bits 3-0 are not read: ST-169-R1 shows the port modes there (figure 3.13) without
saying they echo IREG1.

    py sdk/tests/smpc_intback_p2md.py <reference build of the sdk> [--keep FOLDER] [the emulator's options]
"""

import argparse
import json
import re
import sys
from pathlib import Path

import framecheck
import sci_project

# The boot, and then the two shots: the discs of the SDK start near frame 855 and the run stops on the last line.
FRAMES = 1680
LAST_LINE = "p2md: done"
# The pads are set at this frame, after the BIOS has booted the disc (the SDK's discs start near frame 855) and before
# the program's shots, which wait START_FIELDS fields (main.c) from its start. Set from the first frame, pads with
# START pressed in their data (a button's bit at 0, table 3.10) stop the BIOS booting the disc: it shows its CD player.
INPUT_FRAME = 980

# The discs: name, and whether it is the control (it sends as the call did before #791).
DISCS = (("smpc_intback_p2md", False), ("smpc_intback_p2md_control", True))

# IREG1 as the program sends it: both ports in 15-byte mode (the 6P multitap's, table 3.9, p. 73), PEN and OPE; and
# the same with P2MD 11 (p. 37).
IREG1_P2_15 = 0x0A
IREG1_P2_0BYTE = 0xCA

# SR's bit 7 (always 1), PDL (bit 6: 1 on the first batch) and NPE (bit 5: more remain), figure 3.13, p. 66.
SR_BITS = 0xE0
SR_FIRST_MORE = 0xE0
SR_FIRST_LAST = 0xC0
SR_NEXT_LAST = 0x80

# The 6P multitap: its port status byte (table 3.21, p. 85), six connectors, and a digital pad's peripheral ID and its
# two data bytes (table 3.10, p. 76).
TAP_STATUS = 0x16
CONNECTORS = 6
PAD_ID = 0x02
# The OREGs of a batch (p. 49).
OREG_COUNT = 32

LINE = re.compile(r"^p2md: v(\d) ireg1 ([0-9a-f]{2}) st (\d) sr ([0-9a-f]{2}) batches (\d+) stuck (\d)$")
BATCH = re.compile(r"^p2md: v(\d) b(\d) sr ([0-9a-f]{2}) oreg ([0-9a-f]{64})$")


def pad_bytes(port, connector):
	"""The two data bytes the input gives the pad on a port's connector (1 to 6): distinct for every connector, and
	the second byte's bits 2-0 at 1, as a pad gives them (table 3.10), so what comes back is what went in."""
	return 0x10 * port + connector, 0x87 | (0xC0 if port == 2 else 0) | (connector << 3)


def port_data(port):
	"""A port's bytes in the result: the multitap's status, then each tap's ID and data (figure 3.10)."""
	data = [TAP_STATUS]
	for connector in range(1, CONNECTORS + 1):
		a, b = pad_bytes(port, connector)
		data += [PAD_ID, a, b]
	return data


def write_input(path):
	"""A 6P multitap on both ports, a pad on each of its six connectors."""
	fields = {"peripheral1": "6p", "peripheral2": "6p"}
	for port in (1, 2):
		for connector in range(1, CONNECTORS + 1):
			a, b = pad_bytes(port, connector)
			slot = f"{port}_{connector}"
			fields[f"peripheral{slot}"] = "pad"
			fields[f"pad{slot}a"] = a
			fields[f"pad{slot}b"] = b
	path.write_text(json.dumps([{"frame": INPUT_FRAME, "set": fields}]))


def parse(lines):
	"""The program's lines as {variant: {"ireg1", "st", "sr", "batches", "stuck", "b": [(sr, [bytes])]}}. Raises
	ValueError when 'done' or a variant is missing."""
	found = {}
	done = False
	for line in lines:
		if line == LAST_LINE:
			done = True
			continue
		m = LINE.match(line)
		if m:
			found[int(m.group(1))] = {"ireg1": int(m.group(2), 16), "st": int(m.group(3)), "sr": int(m.group(4), 16),
				"batches": int(m.group(5)), "stuck": int(m.group(6)), "b": []}
			continue
		m = BATCH.match(line)
		if m:
			found[int(m.group(1))]["b"].append((int(m.group(3), 16), list(bytes.fromhex(m.group(4)))))
	if not done:
		raise ValueError("the program's last line never came")
	if sorted(found) != [0, 1]:
		raise ValueError(f"variants {sorted(found)}, not [0, 1]")
	return found


def check_shot(name, v, ireg1, batches):
	"""What a shot must show: the status came, SF freed after the break, IREG1 as sent, and its batches' SRs and bytes
	(batches: the list of (SR's bits, bytes) the manual's layout gives). Returns the failures."""
	failures = []
	if v["ireg1"] != ireg1:
		failures.append(f"{name}: sent IREG1 {v['ireg1']:02x}, expected {ireg1:02x}")
	if not v["st"]:
		failures.append(f"{name}: no status interrupt")
	if v["stuck"]:
		failures.append(f"{name}: SF still 1 after the break")
	if v["batches"] != len(batches):
		failures.append(f"{name}: {v['batches']} batches, expected {len(batches)}")
		return failures
	for j, (sr_bits, data) in enumerate(batches, 1):
		sr, oreg = v["b"][j - 1]
		if (sr & SR_BITS) != sr_bits:
			failures.append(f"{name}: batch {j} SR {sr:02x}, bits 7-5 expected {sr_bits:02x}")
		if oreg[:len(data)] != data:
			failures.append(f"{name}: batch {j} OREG0-{len(data) - 1} {bytes(oreg[:len(data)]).hex()}, expected "
				f"{bytes(data).hex()}")
	return failures


def check(disc, control, found):
	"""One disc's failures. The 15-byte shot is the harness's control and must be right on both discs. The 0-byte shot
	is right on the disc and, on the control disc, must show port 2's bytes: that is the failure #791 fixed."""
	both = port_data(1) + port_data(2)
	more = [(SR_FIRST_MORE, both[:OREG_COUNT]), (SR_NEXT_LAST, both[OREG_COUNT:])]
	failures = check_shot(f"{disc} P2MD 00", found[0], IREG1_P2_15, more)
	if control:
		# Asked for P2MD 11 and sent as before #791, it arrived as 01 (the program prints what it asked for): port 2's
		# data comes back, as in the 15-byte shot.
		shot = check_shot(f"{disc} P2MD 11", found[1], IREG1_P2_0BYTE, more)
		if shot:
			failures += [f"the control did not show port 2's data: {f}" for f in shot]
	else:
		failures += check_shot(f"{disc} P2MD 11", found[1], IREG1_P2_0BYTE, [(SR_FIRST_LAST, port_data(1))])
	return failures


def main():
	parser = argparse.ArgumentParser(description="The test of INTBACK's port 2 in 0-byte mode (#791).")
	parser.add_argument("build", help="the repository's build of the sdk (its CMakeCache.txt)")
	parser.add_argument("--keep", metavar="FOLDER", help="build and run in this folder and keep it")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()
	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(f"smpc_intback_p2md: {e}")
		return 2
	print(f"emulator: {run}")
	if run.kind != "native":
		print("smpc_intback_p2md: --sci-out is the native emulator's (chevoz_headless)", file=sys.stderr)
		return 2

	base = None
	try:
		sdk, entries = sci_project.sdk_folder(args.build)
		base = sci_project.folder(args.keep, "janus-smpc-intback-p2md-")
		sci_project.build(entries, sdk / "tests" / "smpc_intback_p2md", base)
		input_path = base / "input.json"
		write_input(input_path)

		failures = []
		for disc, control in DISCS:
			lines = sci_project.run_disc(run, base, disc, FRAMES, ("--input", str(input_path)), until=LAST_LINE)
			try:
				found = parse(lines)
			except ValueError as e:
				failures.append(f"{disc}: {e}")
				continue
			wrong = check(disc, control, found)
			failures += wrong
			if not wrong:
				print(f"PASS: {disc}: " + ("sent as before #791, P2MD 11 left port 2 in: 2 batches, 38 bytes" if control
					else "P2MD 11 left port 2 out: one batch of port 1's 19 bytes, no NPE; P2MD 00: 2 batches, 38 bytes"))

		for f in failures:
			print(f"FAIL: {f}")
		return 1 if failures else 0
	except sci_project.ProjectError as e:
		print(e)
		return 1
	finally:
		if base is not None:
			sci_project.remove(args.keep, base)


if __name__ == "__main__":
	sys.exit(main())
