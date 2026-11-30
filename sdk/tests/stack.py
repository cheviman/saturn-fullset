#!/usr/bin/env python3
"""
Name:         stack.py
Description:  The stack guard's test (#194) on the native emulator: runs the four discs (the recursion without
              end on the master and on the slave, the same recursion within the stack, and the test's own
              control without the guard) with --sci-out and checks the bytes each CPU wrote. The guard's report
              comes from cpu_ubc.c's __exception_user_break; the stacks' bounds are saturn_add_disc's defaults.
Version:      0.1.1
Created:      27-11-2026
Modified:     30-11-2026
Author:       Sebastian Toyos

Why it is built this way (issue #194): the guard is channel A of each CPU's user break controller, set to the
stack's last GUARD_SIZE bytes (cpu_ubc.c), and the handler of vector 12 writes the report through stderr, which
goes out through that CPU's SCI. The emulator's --sci-out file is the only record of what left TxD: one line per
character, with the frame, the CPU, the cycle and the byte. The expected bytes come from main.c and cpu_ubc.c,
never from the emulator: sci_out.py checked the emulator's SCI against the SH7604 manual (#149), so a pass here
says the guard stopped the recursion and wrote what cpu_ubc.c prints, on the CPU that overflowed. The stacks'
bounds are the defaults of saturn_add_disc (sdk/cmake/saturn.cmake, docs/decisions.md), written here as
constants: a test that read them from the emulator would pass whatever the emulator did. The control disc runs
the same recursion with the guard cleared: nothing may report the overflow, so the message is the guard's and
not something else that stops a runaway program.
The first draft of this script was the local worker's, reviewed; its last lines, cut in the draft, were added
by hand.

The discs are either built from sdk/tests/stack (the reference build of the sdk gives the toolchain and the
settings, as sci_out.py does) or taken from --discs. The emulator is the native one (saturn_headless), as
--sci-out is its option; htmlsaturn has no such option and stays as it is.

    py sdk/tests/stack.py [reference] [--discs DIR] [--emulator native|htmlsaturn|PATH]
        [--config INI] [--bios us|eur|jp|PATH] [--bios-dir DIR] [--keep <folder>]
"""

import argparse
import os
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

import buildlog
import framecheck
from sci_out import parse_sci_out, read_cache


# The program starts around frame 667 with the US BIOS; the longest text is about 120 characters, 16 characters
# a frame at 9600 bit/s, and the exception screen is drawn after it (measured 27-11-2026).
FRAMES = 1500

# What main.c writes first, in every case (keep it in step with main.c).
START = b"stack test start\n"

# main.c's STACK_TEST_DEPTH and the sum it must get back: 0 + 1 + ... + 99.
DEPTH = 100
SUM = sum(range(DEPTH))

# The stacks' bounds are the defaults of saturn_add_disc (sdk/cmake/saturn.cmake, docs/decisions.md).
MASTER_STACK_END = 0x06001E00
MASTER_STACK_TOP = 0x06004000
SLAVE_STACK_END = 0x06000E00
SLAVE_STACK_TOP = 0x06001E00
# cpu/ubc.h's CPU_UBC_STACK_GUARD_SIZE: the guard's block at the stack's end.
GUARD_SIZE = 0x100
# High work RAM, from the program's load address: where the code that trips the guard lives.
PROGRAM_START = 0x06004000
PROGRAM_END = 0x06100000

# The four discs, in CMakeLists.txt's order.
DISCS = ("stack_overflow", "stack_within", "stack_slave", "stack_unguarded")


def cpu_bytes(lines, cpu):
	"""The bytes a CPU wrote, in order, from the parsed --sci-out lines."""
	return bytes(b for (_, c, _, b) in lines if c == cpu)


def check_report(disc, cpu, text, end, top):
	"""The guard's report for a CPU: exactly two lines, sp within a frame of the stack's end, pc in the
	program. True when something failed."""
	pattern = re.compile(
		rb"Exception occurred: Stack overflow \(" + cpu.encode("ascii") + rb"\)\n"
		+ rb"stack 0x" + f"{end:08X}".encode("ascii") + rb"-0x" + f"{top:08X}".encode("ascii")
		+ rb", sp = 0x([0-9A-F]{8}), pc = 0x([0-9A-F]{8})\n")
	m = pattern.fullmatch(text)
	if not m:
		print(f"FAIL {disc}: {cpu}: not the guard's report: {text!r}")
		return True

	sp = int(m.group(1), 16)
	pc = int(m.group(2), 16)

	# The write that trips the guard is in the stack's last GUARD_SIZE bytes, and R15 is within a frame of it.
	if not (end - GUARD_SIZE <= sp < end + GUARD_SIZE):
		print(f"FAIL {disc}: {cpu}: sp 0x{sp:08X} not in [0x{end - GUARD_SIZE:08X}, 0x{end + GUARD_SIZE:08X})")
		return True
	# The break happened in the program's code, at an instruction boundary.
	if not (PROGRAM_START <= pc < PROGRAM_END) or (pc & 1):
		print(f"FAIL {disc}: {cpu}: pc 0x{pc:08X} not in [0x{PROGRAM_START:08X}, 0x{PROGRAM_END:08X}) or odd")
		return True

	return False


def main():
	parser = argparse.ArgumentParser(description="The stack guard's test (#194) on the native emulator.")
	parser.add_argument("reference", nargs="?", help="the reference build of the sdk (its CMakeCache.txt)")
	parser.add_argument("--discs", metavar="DIR", help="take the four discs from DIR and build nothing")
	parser.add_argument("--keep", metavar="FOLDER", help="run in this folder and keep it")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()

	if not args.reference and not args.discs:
		parser.print_usage(sys.stderr)
		print("stack.py: error: one of reference or --discs is required", file=sys.stderr)
		return 2

	keep = Path(args.keep).resolve() if args.keep else None
	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(f"stack.py: {e}")
		return 2
	print(f"emulator: {run}")

	if run.kind != "native":
		print("stack.py: --sci-out is the native emulator's (saturn_headless, #149); htmlsaturn stays as it is", file=sys.stderr)
		return 2

	base = keep if keep else Path(tempfile.mkdtemp(prefix="janus-stack-"))
	base.mkdir(parents=True, exist_ok=True)
	try:
		discs = {}
		if args.discs:
			dirs = Path(args.discs).resolve()
			for name in DISCS:
				p = dirs / f"{name}.cue"
				if not p.is_file():
					print(f"FAIL: {p} not found")
					return 1
				discs[name] = p
		else:
			build = Path(args.reference).resolve()
			cache = build / "CMakeCache.txt"
			if not cache.is_file():
				print(f"not found: {cache}")
				return 1
			entries = read_cache(cache)

			for name in ("CMAKE_HOME_DIRECTORY", "CMAKE_TOOLCHAIN_FILE", "CMAKE_GENERATOR"):
				if not entries.get(name):
					print(f"FAIL: {name} not in CMakeCache.txt")
					return 1
			sdk = Path(entries["CMAKE_HOME_DIRECTORY"])
			project = Path(__file__).resolve().parent / "stack"

			cmake = os.environ.get("CMAKE") or entries.get("CMAKE_COMMAND") or "cmake"

			configure = [cmake, "-S", str(project), "-B", str(base / "build"),
				"-G", entries["CMAKE_GENERATOR"],
				"--toolchain", entries["CMAKE_TOOLCHAIN_FILE"],
				f"-DSATURN_SDK={sdk.as_posix()}",
				"-DSATURN_BUILD_SAMPLES=OFF", "-DSATURN_BUILD_TESTS=OFF"]
			for name in ("CMAKE_MAKE_PROGRAM", "CMAKE_BUILD_TYPE", "SATURN_HOST_TOOLS", "SATURN_TOOLCHAIN", "LIBYAUL_IP_DIR"):
				if entries.get(name):
					configure.append(f"-D{name}={entries[name]}")

			for cmd in (configure, [cmake, "--build", str(base / "build")]):
				r = subprocess.run(cmd, capture_output=True, text=True)
				if r.returncode:
					print(buildlog.command_failure(cmd, r))
					return 1

			for name in DISCS:
				p = base / "build" / f"{name}.cue"
				if not p.is_file():
					print(f"FAIL: {p} was not built")
					return 1
				discs[name] = p

		failed = False
		for name, cue in discs.items():
			out_file = base / f"{name}-sci-out.txt"
			cmd = [str(run.path), str(cue), str(FRAMES), run.bios, "--sci-out", str(out_file)]
			try:
				subprocess.run(cmd, capture_output=True, text=True)
			except OSError as e:
				print(f"FAIL {name}: the emulator could not start: {e}")
				failed = True
				continue
			# The exit code is not a failure by itself: it is 1 when the disc shows no frame, which is the
			# case of the discs that draw nothing. What left TxD is the record.
			if not out_file.is_file():
				print(f"FAIL {name}: {out_file} was not written")
				failed = True
				continue
			try:
				lines = parse_sci_out(out_file)
			except ValueError as e:
				print(f"FAIL {name}: {e}")
				failed = True
				continue

			master = cpu_bytes(lines, "master")
			slave = cpu_bytes(lines, "slave")

			if name == "stack_overflow":
				ok = True
				if not master.startswith(START):
					print(f"FAIL {name}: master did not start with {START!r}: {master!r}")
					ok = False
				elif check_report(name, "master", master[len(START):], MASTER_STACK_END, MASTER_STACK_TOP):
					ok = False
				if slave:
					print(f"FAIL {name}: slave wrote {slave!r}")
					ok = False
				if ok:
					print(f"PASS {name}: the master's guard reported the overflow, the slave wrote nothing")
				else:
					failed = True

			elif name == "stack_within":
				expected = START + f"stack test done depth={DEPTH} sum={SUM}\n".encode("ascii")
				ok = True
				if master != expected:
					print(f"FAIL {name}: master: expected {expected!r}, got {master!r}")
					ok = False
				if slave:
					print(f"FAIL {name}: slave wrote {slave!r}")
					ok = False
				if ok:
					print(f"PASS {name}: the recursion within the stack finished and wrote its sum")
				else:
					failed = True

			elif name == "stack_slave":
				expected = START + b"stack test master goes on\n"
				ok = True
				if master != expected:
					print(f"FAIL {name}: master: expected {expected!r}, got {master!r}")
					ok = False
				if check_report(name, "slave", slave, SLAVE_STACK_END, SLAVE_STACK_TOP):
					ok = False
				if ok:
					print(f"PASS {name}: the slave's guard reported the overflow, the master went on")
				else:
					failed = True

			elif name == "stack_unguarded":
				ok = True
				if not master.startswith(START):
					print(f"FAIL {name}: master did not start with {START!r}: {master!r}")
					ok = False
				if b"Stack overflow" in master or b"Stack overflow" in slave:
					print(f"FAIL {name}: the overflow was reported without the guard: master {master!r}, slave {slave!r}")
					ok = False
				if ok:
					print(f"PASS {name}: without the guard nothing reports the overflow")
				else:
					failed = True

		if failed:
			return 1
		print("stack: a stack that runs past its size stops with the guard's report, on the master and on the slave")
		return 0
	finally:
		if not keep:
			shutil.rmtree(base, ignore_errors=True)


if __name__ == "__main__":
	sys.exit(main())
