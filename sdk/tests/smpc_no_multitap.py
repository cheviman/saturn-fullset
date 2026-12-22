"""
Name:         smpc_no_multitap.py
Description:  The pads read with SMPC_PERIPHERAL_NO_MULTITAP() (#919), on the native emulator: builds
              sdk/tests/smpc_no_multitap from a reference build of the sdk, adds up with nm the data the driver and
              input.h keep (under 1 KB), and runs the disc with the two ports driven by --input, checking each line it
              prints: pads, 3D pads and a wheel as with the default storage, and a port with a multitap reading as
              nothing connected while the other is read.
Version:      0.1.0
Created:      22-12-2026
Modified:     22-12-2026
Author:       Sebastian Toyos

The control is the same program without the macro: its data is over 1 KB and it reads the multitaps, so the check
runs on it too and must fail on both counts (--control).

    py sdk/tests/smpc_no_multitap.py [reference] [--discs DIR] [--keep FOLDER] [--control] [emulator options]
"""

import argparse
import json
import re
import subprocess
import sys
from pathlib import Path

import framecheck
import sci_project
from sci_out import read_cache

DISC = "smpc_no_multitap"
# SDK discs reach their program near frame 855 with the US BIOS; the last step is at 1200.
FRAMES = 1260
# The driver's data with no multitap, the issue's limit.
DATA_LIMIT = 1024
# A pad's button bytes: 0 when pressed (ST-169 section 3.3), the low 3 bits of the second not buttons (table 3.10).
BUTTONS = 0xFFF8
# A variable's definition at file scope: from column 0 to its name (a function pointer's in "(*name)"), then its
# sizes, if any, and "=" or ";". A function's name has "(" after it.
VARIABLE = re.compile(r"(?!typedef|extern)[A-Za-z_][\w *]*?[ *](?:\(\*(\w+)\)\([^)]*\)|(\w+))\s*(?:\[[^=;]*\])?\s*[=;]")
IDS = {"pad": 0x02, "pad3d": 0x16, "wheel": 0x13}

# The collections the program reads, one state each: the port's controller, None for nothing or for a multitap, which
# reads as nothing connected. A controller: (kind, button byte 1, button byte 2, (X, Y, R, L)).
RELEASED = ("pad", 255, 255, (0, 0, 0, 0))
PAD3D = ("pad3d", 255, 255, (32, 192, 255, 16))
STEPS = (
	(700, {"peripheral1": "pad", "pad1a": 255, "pad1b": 255, "peripheral2": "none"}, (RELEASED, None)),
	(900, {"peripheral2": "pad3d", "pad2a": 255, "pad2b": 255, "an2x": 32, "an2y": 192, "an2r": 255, "an2l": 16},
		(RELEASED, PAD3D)),
	(950, {"pad1a": 251}, (("pad", 251, 255, (0, 0, 0, 0)), PAD3D)),
	(1000, {"pad1a": 255}, (RELEASED, PAD3D)),
	# 43 bytes of a tap of 3D pads before port 2's: two batches.
	(1050, {"peripheral1": "6p", **{f"peripheral1_{c}": "pad3d" for c in range(1, 7)}}, (None, PAD3D)),
	(1100, {"peripheral1": "wheel", "pad1a": 247, "pad1b": 255, "wheel1": 48, "peripheral2": "6p",
		**{f"peripheral2_{c}": "pad" for c in range(1, 7)}},
		(("wheel", 247, 255, (48, 0, 0, 0)), None)),
	# 61 bytes of a tap of six-axis sticks: port 2's pad falls past the buffer, and reads as nothing connected.
	(1150, {"peripheral1": "6p", **{f"peripheral1_{c}": "mission6" for c in range(1, 7)}, "peripheral2": "pad",
		"pad2a": 255, "pad2b": 255}, (None, None)),
	(1200, {"peripheral1": "pad", "pad1a": 255, "pad1b": 255, "pad2b": 127},
		(RELEASED, ("pad", 255, 127, (0, 0, 0, 0)))),
)


def expected_lines():
	"""The disc's lines: each step's first collection, with its edges, and the next, without them, where either differs
	from the line before."""
	lines = []
	held = [0, 0]
	previous = 0
	connected = False
	for _frame, _set, ports in STEPS:
		for _collection in range(2):
			devices = []
			now = [0, 0]
			for port, controller in enumerate(ports):
				if controller is None:
					continue
				kind, a, b, axes = controller
				now[port] = ~((a << 8) | b) & BUTTONS
				devices.append(f" p{port + 1}.0 id={IDS[kind]:02x} h={now[port]:04x} p={now[port] & ~held[port]:04x}"
					f" r={held[port] & ~now[port]:04x} a=" + ",".join(f"{v:02x}" for v in axes))
			line = f"n={len(devices)}" + "".join(devices)
			if ports[0] is None:
				line += " d1=-"
			else:
				# With nothing on the port the collection before, the previous bytes are released ones.
				line += f" d1={now[0]:04x},{previous if connected else 0:04x}"
			held = now
			previous = now[0]
			connected = ports[0] is not None
			if not lines or line != lines[-1]:
				lines.append(line)
	return lines


def source_variables(sdk):
	"""The variables smpc_peripheral.c and input.c define at file scope, as they are written."""
	names = set()
	libjanus = Path(sdk) / "janus" / "libjanus"
	for source in ("scu/bus/cpu/smpc/smpc_peripheral.c", "kernel/input/input.c"):
		for line in (libjanus / source).read_text(encoding="utf-8").splitlines():
			found = VARIABLE.match(line)
			if found:
				names.add(found.group(1) or found.group(2))
	return names


def driver_data(entries, sdk, elf):
	"""The bytes of data of smpc_peripheral.c's and input.c's variables in elf, and of the macro's arrays, by nm."""
	nm = entries.get("CMAKE_NM") or str(Path(entries["CMAKE_C_COMPILER"]).with_name("sh2eb-elf-nm"))
	r = subprocess.run([nm, "-S", "--radix=d", str(elf)], capture_output=True, text=True, check=True)
	variables = source_variables(sdk)
	symbols = {}
	for line in r.stdout.splitlines():
		fields = line.split()
		if len(fields) != 4 or fields[2] not in "bBdDrR":
			continue
		name = fields[3]
		# The SH's C names carry one more underscore, and LTO numbers its file-local ones
		written = name.removeprefix("_").split(".")[0]
		if written in variables or written.startswith("__smpc_no_multitap"):
			symbols[name] = int(fields[1])
	# The OREG buffers are over 128 bytes with either storage: none means nm's names were not matched
	if max(symbols.values(), default=0) < 128:
		raise sci_project.ProjectError(f"FAIL: nm found no OREG buffer of the driver's in {elf}")
	return symbols


def main():
	parser = argparse.ArgumentParser(description="The pads read with no multitap (#919).")
	parser.add_argument("reference", nargs="?", help="the reference build of the sdk (its CMakeCache.txt)")
	parser.add_argument("--discs", metavar="DIR",
		help="take the discs from DIR (a kept run's <keep>/build) and build nothing")
	parser.add_argument("--keep", metavar="FOLDER", help="run in this folder and keep it")
	parser.add_argument("--control", action="store_true", help="run the disc without the macro: it must fail")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()

	if not args.reference and not args.discs:
		parser.print_usage(sys.stderr)
		print("smpc_no_multitap.py: error: one of reference or --discs is required", file=sys.stderr)
		return 2

	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(f"smpc_no_multitap.py: {e}")
		return 2
	print(f"emulator: {run}")
	if run.kind != "native":
		print("smpc_no_multitap.py: --sci-out is the native emulator's (chevoz_headless, #149)", file=sys.stderr)
		return 2

	project = Path(__file__).resolve().parent / DISC
	base = sci_project.folder(args.keep, "janus-smpc_no_multitap-")
	disc = DISC + ("_control" if args.control else "")
	try:
		if args.discs:
			disc_base = Path(args.discs).resolve().parent
			entries = read_cache(disc_base / "build" / "CMakeCache.txt")
			sdk = entries["SATURN_SDK"]
		else:
			disc_base = base
			sdk, entries = sci_project.sdk_folder(args.reference)
			sci_project.build(entries, project, base)

		problems = []
		symbols = driver_data(entries, sdk, disc_base / "build" / f"{disc}.elf")
		total = sum(symbols.values())
		for name, size in sorted(symbols.items(), key=lambda item: -item[1]):
			print(f"{size:6} {name}")
		print(f"{total:6} bytes of the driver's data")
		if total >= DATA_LIMIT:
			problems.append(f"the driver's data is {total} bytes, not under {DATA_LIMIT}")

		steps = base / "input.json"
		base.mkdir(parents=True, exist_ok=True)
		steps.write_text(json.dumps([{"frame": f, "set": s} for f, s, _ in STEPS]), encoding="utf-8")
		lines = [line for line in sci_project.run_disc(run, disc_base, disc, FRAMES, extra=("--input", str(steps)))
			if line.startswith("n=")]
		expected = expected_lines()
		print("\n".join(lines))
		if lines != expected:
			problems.append("the lines differ from the expected ones:\n" + "\n".join(expected))

		for p in problems:
			print(f"FAIL {p}")
		if problems:
			return 1
		print("ok")
		return 0
	except sci_project.ProjectError as e:
		print(e)
		return 1
	finally:
		sci_project.remove(args.keep, base)


if __name__ == "__main__":
	sys.exit(main())
