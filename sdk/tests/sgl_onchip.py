#!/usr/bin/env python3
"""
Name:         sgl_onchip.py
Description:  libsgl leaves the master's on-chip vector numbers and levels as the BIOS or the program left them, as
              spec/sgl/records/onchip.txt says of SGL (#536), and the master's FRT counting the clock / 128, as
              spec/sgl/peripheral.md does (#1055)
Version:      0.2.0
Created:      25-12-2026
Modified:     25-12-2026 (0.2.0: the FRT's clock, #1055)
Author:       Sebastian Toyos

    py sdk/tests/sgl_onchip.py <build> [--keep FOLDER] [--emulator native|PATH] [--config INI] [--bios us|eur|jp|PATH]
        [--bios-dir DIR]

<build> is the sdk's build tree: its toolchain and host tools build sdk/tests/sgl_onchip, a project outside sdk/, in a
temporary folder (or --keep's). The record, measured with Sega's SGL, has two programs: one that writes nothing and one
that writes its own values right before slInitSystem. Each is a disc here that reads the registers at the record's
points, and every register of every line is compared: VCRA to VCRDMA1, IPRA, IPRB and VBR. Not compared, for being
what this program does and not the numbers and levels: SCR (the record's own serial output) and CHCR0 and CHCR1 (the
DMAC's channels, which slInitSystem and slDMACopy arm). TIER is a stated difference (docs/decisions.md, #536): SGL leaves
the BIOS's, and Janus's start puts the FRT's interrupts off. Of the slave the record says its registers are the same in both
programs, and so they must be here.

The FRT's clock (#1055) is TCR's CKS1-0 at every point from slInitSystem on, 2 being the clock / 128 (SH7604 hardware
manual 11.2.5, p. 302), and 60 slSynch timed by cpu_perf and by clock_gettime, which count on it: 60 fields of a picture that
isn't interlaced, 263 lines each, within TIME_OFF.

The controls are the same two discs with Janus's numbers, levels and clock in libsgl's start's description, as before
#536 and #1055: the clock must differ and the two times must not (they are right with either), every one of the ten
registers must differ in a line of program 2, and in program 1 the three whose BIOS's and Janus's values aren't the same
(docs/decisions.md, #583).
"""

import argparse
import re
import sys
from pathlib import Path

import framecheck
import sci_project

RECORD = Path(__file__).resolve().parents[2] / "spec" / "sgl" / "records" / "onchip.txt"
# The program starts near frame 855, makes some 135 slSynch and prints for a second.
FRAMES = 1700
LEFT_OUT = ("SCR", "CHCR0", "CHCR1", "TIER")
NUMBERS = ("VCRA", "VCRB", "VCRC", "VCRD", "VCRWDT", "VCRDIV", "VCRDMA0", "VCRDMA1", "IPRA", "IPRB")
# Those the BIOS leaves with values that aren't Janus's.
BIOS_OWN = ("VCRDMA0", "VCRDMA1", "IPRA")
# TCR's CKS1-0 for the clock / 128, what SGL leaves (spec/sgl/peripheral.md, "Several commands in a frame").
CLOCK_128 = 2
# A field of 263 lines of 1820 dots at 28.63636 MHz (NTSC, eight times the color subcarrier).
FIELD_US = 263 * 1820 / 28.63636
TIME_OFF = 0.0005
SLAVE = "the slave, in a slSlaveFunc function"


def fields(line):
	"""(the point, {register: value}) of a line of the record's or the program's."""
	point, _, rest = line.partition(":")
	return point, {name: value for name, value in re.findall(r"(\w+) (=|[0-9A-F]+)(?=,| |$)", rest)
		if name not in LEFT_OUT}


def expected():
	"""The record's two programs: [{point: {register: value}}]."""
	programs = []
	for line in RECORD.read_text(encoding="utf-8").splitlines():
		if line.startswith("## "):
			programs.append({})
		elif not line.startswith("#") and not line.startswith(SLAVE):
			point, values = fields(line)
			programs[-1][point] = values
	return programs


def main():
	parser = argparse.ArgumentParser(description="The on-chip vector numbers and levels under libsgl (#536).")
	parser.add_argument("build", help="the sdk's build tree")
	parser.add_argument("--keep", metavar="FOLDER", help="build and run there and leave it")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()
	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(f"sgl_onchip: {e}")
		return 2
	if run.kind != "native":
		print("sgl_onchip: --sci-out is the native emulator's (chevoz_headless)")
		return 2

	want = expected()
	base = None
	try:
		_sdk, entries = sci_project.sdk_folder(args.build)
		base = sci_project.folder(args.keep, "janus-sgl-onchip-")
		sci_project.build(entries, Path(__file__).resolve().parent / "sgl_onchip", base)
		printed = {(own, control): sci_project.run_disc(run, base, f"sgl_onchip_{own}{control}", FRAMES, until="end")
			for control in ("", "_control") for own in (0, 1)}
	except sci_project.ProjectError as e:
		print(e)
		return 1
	finally:
		if base is not None:
			sci_project.remove(args.keep, base)

	failed = 0
	slaves = {}
	for (own, control), lines in printed.items():
		got = dict(fields(line) for line in lines if ":" in line and not line.startswith("slave:"))
		slaves[own, control] = next((line for line in lines if line.startswith("slave:")), None)
		count, wrong = 0, []
		for point, values in want[own].items():
			for name, value in values.items():
				count += 1
				mine = got.get(point, {}).get(name)
				# The record's numbers have as many digits as they need, the program's at least 4.
				same = mine == value or (mine not in (None, "=") and value != "=" and int(mine, 16) == int(value, 16))
				if not same:
					wrong.append((name, f"{point}: {name} {value}, here {mine}"))
		if control:
			differ = {name for name, _line in wrong}
			missing = [name for name in (NUMBERS if own else BIOS_OWN) if name not in differ]
			failed += bool(missing)
			print(f"{'FAIL' if missing else 'ok  '} control, program {own + 1}: " +
				(f"{', '.join(missing)} are the same" if missing else f"{len(differ)} registers differ"))
		else:
			if own == 0:
				print("     what main finds: " + ", ".join(f"{n} {v}" for n, v in got.get("before", {}).items()))
			failed += bool(wrong)
			print(f"{'FAIL' if wrong else 'ok  '} program {own + 1}: {count - len(wrong)} of {count}")
			for _name, line in wrong[:12]:
				print(f"     {line}")
	for (own, control), lines in printed.items():
		what = f"{'control, ' if control else ''}program {own + 1}"
		clocks = next(([int(n) for n in line.split()[1:]] for line in lines if line.startswith("clock:")), [])
		# The first point, and the second of the program with values of its own, come before slInitSystem.
		after = clocks[1 + own:]
		ours = len(after) == 5 and all(c == (0 if control else CLOCK_128) for c in after)
		failed += not ours
		print(f"{'ok  ' if ours else 'FAIL'} {what}: the FRT's clock {clocks}" + (", not SGL's" if control and ours else ""))
		line = next((line for line in lines if line.startswith("time:")), "no time line")
		times = [int(n) for n in re.findall(r"(\d+)(?= us| by clock)", line)]
		frames = re.search(r"(\d+) slSynch", line)
		right = len(times) == 2 and all(abs(t / (int(frames.group(1)) * FIELD_US) - 1) < TIME_OFF for t in times)
		failed += not right
		print(f"{'ok  ' if right else 'FAIL'} {what}: {line}")
	same = slaves[0, ""] is not None and slaves[0, ""] == slaves[1, ""]
	failed += not same
	print(f"{'ok  ' if same else 'FAIL'} the slave's, the same in both: {slaves[0, '']}")
	print("PASS" if failed == 0 else f"FAIL {failed}")
	return 1 if failed else 0


if __name__ == "__main__":
	sys.exit(main())
