#!/usr/bin/env python3
"""
Name:         stack.py
Description:  The stack guard's test (#194) on the native emulator: runs the eleven discs (the recursion without
              end on the master and on the slave, the same recursion within the stack, and one that ends past the
              stack's end, with the guard and, as the test's own control, without it; and that one on a stack the
              start's description gives main, with the guard Janus puts there and, as its control, with the guard at
              the IP's stack, #663; and on the SGL face, with libsgl's start's stack end, with the program's own
              TransList and MasterStack, and as controls without that end and with the guard at TransList, #746)
              with --sci-out and checks the bytes each CPU wrote. The guard's report comes from cpu_ubc.c's __exception_user_break; the stacks'
              bounds are saturn_add_disc's defaults. A disc that doesn't end is stopped and fails by name (#377).
Version:      0.6.1
Created:      27-11-2026
Modified:     23-12-2026 (0.6.1: a guard tripped by an interrupt's entry in the BIOS passes too),
              21-12-2026 (0.6.0: every disc's run stops on its last line, cheviman/saturn-chevoz#257),
              16-12-2026 (0.5.1: frames counted from power on with the console drive's boot, #832),
              09-12-2026 (0.3.0: stack_within's run stops on its last line, --sci-until, #621; the tree's Janus, #622)
              13-12-2026 (0.4.0: stack_given and stack_given_ip, #663)
              14-12-2026 (0.5.0: the SGL face's four, #746)
Author:       Sebastian Toyos

Why it is built this way (issue #194): the guard is channel A of each CPU's user break controller, set to the
stack's last GUARD_SIZE bytes (cpu_ubc.c), and the handler of vector 12 writes the report through stderr, which
goes out through that CPU's SCI. The emulator's --sci-out file is the only record of what left TxD: one line per
character, with the frame, the CPU, the cycle and the byte. The expected bytes come from main.c and cpu_ubc.c,
never from the emulator: sci_out.py checked the emulator's SCI against the SH7604 manual (#149), so a pass here
says the guard stopped the recursion and wrote what cpu_ubc.c prints, on the CPU that overflowed. The stacks'
bounds are the defaults of saturn_add_disc (sdk/cmake/saturn.cmake, docs/decisions.md), written here as
constants: a test that read them from the emulator would pass whatever the emulator did. stack_past and
stack_unguarded are one program but for the call that takes the guard away. Both recurse until a frame is past the
master's stack end: stack_past must stop with the guard's report before it gets there, and stack_unguarded, the
control, must get there, come back with every frame as it left it and write how far it went, with nothing that
reports the overflow. So the message is the guard's and not something else that stops a program that overflows.

stack_given and stack_given_ip (#663) are stack_past and stack_unguarded on the stack the start's description gives
main (sys/init.h's stack and stack_end, main.c's GIVEN_*). stack_given must stop with the guard's report naming that
stack's bounds; stack_given_ip, the control, puts the guard back at the IP's stack's end, where Janus armed it before
#663 whatever the description said, and must go past the given end and come back with nothing reported.

The last four (#746) are programs on the SGL face, whose start is libsgl's description: main on MasterStack, the guard
at the stack's end libsgl's start works out from the program's TransList and MasterStack. Each writes the transfer
list's 240 bytes at TransList, as SGL's slTransferEntry does (libsgl's keeps its table in its own data, #1025), then
recurses below the list's end, the end of the stack's room (spec/sgl/system.md, "The system area: the transfer list
and the master's stack"). The expected end is the list's end rounded up to the guard's block, worked out here from the
spec's layout, never read from libsgl. stack_sgl, the
default work area, must stop with the report naming 060FB900 to 060FFC00 and the stack pointer at the guard, not at the
list's write; stack_sgl_moved, the program's own TransList 060FD000 and MasterStack 060FF000, with 060FD100 to
060FF000, so the end is the program's variables' and not libsgl's defaults. stack_sgl_no_end, the control of libsgl's
start before #746 (start.c without stack_end, and nothing else changed), must go past the end and come back with
nothing reported: the test fails on the start as it was. stack_sgl_list, the control of a guard at TransList, must
stop at the list's write with the stack pointer far above the stack's end: the list's write is one the guard sees, so
stack_sgl's passing it says the guard is not on the list.

The control was a recursion without end (#377), and it didn't end on the emulator. The stack went down over the
vectors at 0x06000000, and each exception taken through a written-over vector stacked 8 bytes more. On its way down
it left the SCU's three DMA levels enabled, indirect and started by the sound request, with their table in the A-bus,
where the native reads 0: 1 Mbyte an entry and no last one. When the request came, in frame 691 (ODE), the native
copied the whole of it in one instant, up to 65,536 entries a level, over 5 minutes each (#382). It began with #275,
which starts a level when its factor occurs, as the manual says. The emulator just before it ended the disc in 62 s,
after it had written over all of the backup memory. The control now has an end, so it can't do that to a console either.

Each disc has a limit of its own (LIMITS) and is stopped when it takes longer. --control limit is the limit's own
control: with CONTROL_LIMIT_S, too short for the BIOS, every disc must fail by the limit and leave no emulator running.
The first draft of this script was the local worker's, reviewed; its last lines, cut in the draft, were added
by hand.

The discs are either built from sdk/tests/stack (the reference build of the sdk gives the toolchain and the
settings, as sci_out.py does) or taken from --discs. The emulator is the native one (chevoz_headless), as
--sci-out is its option; htmlsaturn has no such option and stays as it is.

    py sdk/tests/stack.py [reference] [--discs DIR] [--emulator native|htmlsaturn|PATH]
        [--config INI] [--bios us|eur|jp|PATH] [--bios-dir DIR] [--keep <folder>] [--control limit]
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
import buildtree
import framecheck
import sci_project
from sci_out import parse_sci_out, read_cache


# The program starts around frame 855 with the console's drive; the longest text is about 120 characters, 16 characters
# a frame at 9600 bit/s, and the exception screen is drawn after it (measured 27-11-2026).
FRAMES = 1680

# What main.c writes first, in every case (keep it in step with main.c).
START = b"stack test start\n"

# main.c's STACK_TEST_DEPTH and the sum it must get back: 0 + 1 + ... + 99.
DEPTH = 100
SUM = sum(range(DEPTH))
# stack_within's last line, the recursion's end: its run stops at the end of the frame it went out in, FRAMES only
# the cap (#621).
WITHIN_LAST = f"stack test done depth={DEPTH} sum={SUM}"
# The other discs' last lines (cheviman/saturn-chevoz#257). The guard's report ends on its list of calls, and these discs
# carry no symbols, so the list ends on crash.c's line for that, after the report's measured values. The discs that
# go past the stack's end end on check_past's line, its start the text before its values.
NO_SYMBOLS_LAST = "? (this program has no symbols)"
PAST_START = "stack test past the end: "

# The stacks' bounds are the defaults of saturn_add_disc (sdk/cmake/saturn.cmake, docs/decisions.md).
MASTER_STACK_END = 0x06001E00
MASTER_STACK_TOP = 0x06004000
SLAVE_STACK_END = 0x06000E00
SLAVE_STACK_TOP = 0x06001E00
# cpu/ubc.h's CPU_UBC_STACK_GUARD_SIZE: the guard's block at the stack's end.
GUARD_SIZE = 0x100
# High work RAM, from the program's load address: where the code that trips the guard lives.
PROGRAM_START = 0x06004000
# The BIOS's entries for the SCU's interrupts (scu/ic.h's listing): they save the registers on the interrupted stack before
# they call the program's handler, so an interrupt in the last level's frame trips the guard from there (stack_sgl with the
# SMPC's, 26 cycles after it, 23-12-2026).
BIOS_ENTRY_START = 0x06000840
BIOS_ENTRY_END = 0x0600094C
PROGRAM_END = 0x06100000

# cpu/ubc.h's guard size again, which main.c's STACK_TEST_PAST_BYTES takes: how far past the end the last two
# discs go. A level's frame is under 64 bytes (main.c), so the lowest is less than one more below that.
PAST_BYTES = GUARD_SIZE
LEVEL_SIZE = 0x40

# main.c's GIVEN_*: main's stack for the last two discs (#663).
GIVEN_STACK_END = 0x060EE000
GIVEN_STACK_TOP = 0x060F0000

# The SGL face's (#746): libsgl's default work area's TransList and MasterStack (system.md, "The work area with
# SaturnRingLib's defaults"), and sgl_moved.c's. The stack's end is the transfer list's end, TransList + 240 (system.md,
# "The system area: the transfer list and the master's stack"), rounded up to the guard's block (cpu/ubc.h).
SGL_TRANS_LIST_SIZE = 240
SGL_TRANS_LIST = 0x060FB800
SGL_STACK_TOP = 0x060FFC00
SGL_MOVED_TRANS_LIST = 0x060FD000
SGL_MOVED_STACK_TOP = 0x060FF000


def guard_end(trans_list):
	"""The stack's end above a transfer list at trans_list: the list's end, rounded up to the guard's block."""
	return (trans_list + SGL_TRANS_LIST_SIZE + GUARD_SIZE - 1) & ~(GUARD_SIZE - 1)


SGL_STACK_END = guard_end(SGL_TRANS_LIST)
SGL_MOVED_STACK_END = guard_end(SGL_MOVED_TRANS_LIST)
# Where the SGL discs' recursion stops: main.c's SGL_TEST_LIST_END, the list's end, below the guard's block.
SGL_LIST_END = SGL_TRANS_LIST + SGL_TRANS_LIST_SIZE

# The eleven discs, in CMakeLists.txt's order.
DISCS = ("stack_overflow", "stack_within", "stack_slave", "stack_past", "stack_unguarded", "stack_given",
	"stack_given_ip", "stack_sgl", "stack_sgl_moved", "stack_sgl_no_end", "stack_sgl_list")

# The seconds each disc gets before it is stopped (#377), over six times the slowest of three runs of its FRAMES frames
# on Windows with other builds running (30-11-2026): 22.5 s stack_overflow, 26.9 s stack_within, which the last two
# discs are like, and 27.3 s stack_slave, the slowest of the three in every run, as its slave stops in a loop. A
# slower machine still passes, and a disc that doesn't end fails in minutes: the control without an end had spent over
# 1000 s of CPU in one frame when it was stopped.
LIMITS = {
	"stack_overflow": 180,
	"stack_within": 180,
	"stack_slave": 240,
	"stack_past": 180,
	"stack_unguarded": 180,
	"stack_given": 180,
	"stack_given_ip": 180,
	# The SGL face's (#746): the slowest of three runs of each was 32.3 s (stack_sgl_moved; 23.7 s the fastest of the
	# twelve), against 29.3 s for stack_past in the same runs, on Windows with other sessions' builds running
	# (14-12-2026). 240 s is over six times that.
	"stack_sgl": 240,
	"stack_sgl_moved": 240,
	"stack_sgl_no_end": 240,
	"stack_sgl_list": 240,
}
# Each disc's waits (sci_project.until_args): its run stops at the end of the frame the last one came in, at frame 881
# or 882 for the guard's reports and 854 or 855 for the runs past the end, of FRAMES (21-12-2026). stack_slave's slave
# sends the guard's report and the master the same after it (#368): the line twice, one each.
UNTIL = {
	"stack_overflow": (NO_SYMBOLS_LAST,),
	"stack_within": (WITHIN_LAST,),
	"stack_slave": (NO_SYMBOLS_LAST, NO_SYMBOLS_LAST),
	"stack_past": (NO_SYMBOLS_LAST,),
	"stack_unguarded": (sci_project.Prefix(PAST_START),),
	"stack_given": (NO_SYMBOLS_LAST,),
	"stack_given_ip": (sci_project.Prefix(PAST_START),),
	"stack_sgl": (NO_SYMBOLS_LAST,),
	"stack_sgl_moved": (NO_SYMBOLS_LAST,),
	"stack_sgl_no_end": (sci_project.Prefix(PAST_START),),
	"stack_sgl_list": (NO_SYMBOLS_LAST,),
}
# How the failure of a disc that took longer starts.
LIMIT_FAILURE = "did not end in"
# --control limit's: FRAMES take many times longer (LIMITS), so no disc can end in it.
CONTROL_LIMIT_S = 1


def cpu_bytes(lines, cpu):
	"""The bytes a CPU wrote, in order, from the parsed --sci-out lines."""
	return bytes(b for (_, c, _, b) in lines if c == cpu)


def check_report(disc, cpu, text, end, top):
	"""The guard's report for a CPU: two lines, sp within a frame of the stack's end, pc in the program, and the rest
	of the crash's text, its CPU, registers and calls (#25; crash.py checks those). True when something failed."""
	pattern = re.compile(
		rb"Exception occurred: Stack overflow \(" + cpu.encode("ascii") + rb"\)\n"
		+ rb"stack 0x" + f"{end:08X}".encode("ascii") + rb"-0x" + f"{top:08X}".encode("ascii")
		+ rb", sp = 0x([0-9A-F]{8}), pc = 0x([0-9A-F]{8})\n"
		+ rb"On the " + cpu.encode("ascii") + rb" SH-2:\nr0  [0-9A-F]{8} .*\n", re.S)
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
	# The break happened in the program's code or in an interrupt's entry, at an instruction boundary.
	if not (PROGRAM_START <= pc < PROGRAM_END or BIOS_ENTRY_START <= pc < BIOS_ENTRY_END) or (pc & 1):
		print(f"FAIL {disc}: {cpu}: pc 0x{pc:08X} not in [0x{PROGRAM_START:08X}, 0x{PROGRAM_END:08X}), not in the BIOS's "
			f"interrupt entries, or odd")
		return True

	return False


def check_past(disc, text, end=MASTER_STACK_END, floor=None):
	"""stack_unguarded's text (and stack_given_ip's, whose stack ends at end, and stack_sgl_no_end's, which main.c
	stops below floor and not PAST_BYTES below end): it started, its lowest frame was past the stack's end, where main.c
	stops it, and every level came back with its frame as it left it. True when something failed."""
	m = re.fullmatch(re.escape(START) + re.escape(PAST_START.encode("ascii")) + rb"lowest=([0-9A-F]{8}) levels=(\d+) kept=(\d+)\n", text)
	if not m:
		print(f"FAIL {disc}: master did not come back from past the stack's end: {text!r}")
		return True

	lowest, levels, kept = int(m.group(1), 16), int(m.group(2)), int(m.group(3))
	if floor is None:
		floor = end - PAST_BYTES
	if not (floor - LEVEL_SIZE <= lowest < floor):
		print(f"FAIL {disc}: the lowest frame 0x{lowest:08X} not in [0x{floor - LEVEL_SIZE:08X}, 0x{floor:08X})")
		return True
	if levels == 0 or kept != levels:
		print(f"FAIL {disc}: {kept} of {levels} levels found their frame as they left it")
		return True

	return False


def check_list(disc, text, end, top):
	"""stack_sgl_list's text: it started and the guard's report came at the list's write, with the stack pointer above
	the guard's block at the stack's end (the report still names libsgl's bounds, end to top). True when something
	failed."""
	m = re.match(re.escape(START) + rb"Exception occurred: Stack overflow \(master\)\n"
		+ rb"stack 0x" + f"{end:08X}".encode("ascii") + rb"-0x" + f"{top:08X}".encode("ascii")
		+ rb", sp = 0x([0-9A-F]{8}), pc = 0x([0-9A-F]{8})\n", text)
	if not m:
		print(f"FAIL {disc}: not the guard's report at the list's write: {text!r}")
		return True
	sp = int(m.group(1), 16)
	if not (end + GUARD_SIZE <= sp <= top):
		print(f"FAIL {disc}: sp 0x{sp:08X} not above the guard's block, in [0x{end + GUARD_SIZE:08X}, 0x{top:08X}]")
		return True
	return False


def run_disc(name, cmd, limit):
	"""Runs the emulator for at most `limit` seconds: None, or why it failed. Past the limit, the emulator is stopped
	and waited for, so it isn't left running (it starts no process of its own)."""
	try:
		proc = subprocess.Popen(cmd, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
	except OSError as e:
		return f"the emulator could not start: {e}"
	try:
		proc.wait(timeout=limit)
	except subprocess.TimeoutExpired:
		return f"{LIMIT_FAILURE} {limit} s: the emulator was stopped"
	finally:
		# Also on Ctrl+C or any other error: nothing may leave it running.
		if proc.poll() is None:
			proc.kill()
			proc.wait()
	return None


def main():
	parser = argparse.ArgumentParser(description="The stack guard's test (#194) on the native emulator.")
	parser.add_argument("reference", nargs="?", help="the reference build of the sdk (its CMakeCache.txt)")
	parser.add_argument("--discs", metavar="DIR", help="take the eleven discs from DIR and build nothing")
	parser.add_argument("--keep", metavar="FOLDER", help="run in this folder and keep it")
	parser.add_argument("--control", choices=["limit"],
		help=f"limit: the limit's control (#377), every disc gets {CONTROL_LIMIT_S} s and must fail by that limit")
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
		print("stack.py: --sci-out is the native emulator's (chevoz_headless, #149); htmlsaturn stays as it is", file=sys.stderr)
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
			# The reference tree's Janus, built once per tree, unless these options change it (#622).
			configure += buildtree.janus_args(entries["CMAKE_CACHEFILE_DIR"], configure)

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
		limited = 0
		for name, cue in discs.items():
			out_file = base / f"{name}-sci-out.txt"
			# A file of an earlier run (--keep) would be read as this one's.
			out_file.unlink(missing_ok=True)
			cmd = [str(run.path), str(cue), str(FRAMES), run.bios, "--sci-out", str(out_file)]
			cmd += sci_project.until_args(run, *UNTIL[name])
			why = run_disc(name, cmd, CONTROL_LIMIT_S if args.control else LIMITS[name])
			if why:
				print(f"FAIL {name}: {why}")
				failed = True
				limited += why.startswith(LIMIT_FAILURE)
				continue
			if args.control:
				print(f"control: {name} ended in {CONTROL_LIMIT_S} s")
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
				expected = START + (WITHIN_LAST + "\n").encode("ascii")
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
				# The slave's crash stops the master, which would wait for it for ever, and sends it too (#368).
				ok = True
				if master != START + slave:
					print(f"FAIL {name}: master: expected {START + slave!r}, got {master!r}")
					ok = False
				if check_report(name, "slave", slave, SLAVE_STACK_END, SLAVE_STACK_TOP):
					ok = False
				if ok:
					print(f"PASS {name}: the slave's guard reported the overflow, and the master the same")
				else:
					failed = True

			elif name == "stack_past":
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
					print(f"PASS {name}: the guard reported the overflow the control makes, before it went past the end")
				else:
					failed = True

			elif name == "stack_unguarded":
				ok = True
				if b"Stack overflow" in master or b"Stack overflow" in slave:
					print(f"FAIL {name}: the overflow was reported without the guard: master {master!r}, slave {slave!r}")
					ok = False
				elif check_past(name, master):
					ok = False
				elif slave:
					print(f"FAIL {name}: slave wrote {slave!r}")
					ok = False
				if ok:
					print(f"PASS {name}: without the guard the same overflow goes past the end and nothing reports it")
				else:
					failed = True

			elif name == "stack_given":
				ok = True
				if not master.startswith(START):
					print(f"FAIL {name}: master did not start with {START!r}: {master!r}")
					ok = False
				elif check_report(name, "master", master[len(START):], GIVEN_STACK_END, GIVEN_STACK_TOP):
					ok = False
				if slave:
					print(f"FAIL {name}: slave wrote {slave!r}")
					ok = False
				if ok:
					print(f"PASS {name}: on the stack the description gives main, the guard reported the overflow "
						"with that stack's bounds")
				else:
					failed = True

			elif name == "stack_given_ip":
				ok = True
				if b"Stack overflow" in master or b"Stack overflow" in slave:
					print(f"FAIL {name}: the overflow was reported with the guard at the IP's stack: master {master!r}, "
						f"slave {slave!r}")
					ok = False
				elif check_past(name, master, GIVEN_STACK_END):
					ok = False
				elif slave:
					print(f"FAIL {name}: slave wrote {slave!r}")
					ok = False
				if ok:
					print(f"PASS {name}: with the guard at the IP's stack the same overflow of main's stack goes past "
						"its end and nothing reports it")
				else:
					failed = True

			elif name in ("stack_sgl", "stack_sgl_moved"):
				end, top = ((SGL_STACK_END, SGL_STACK_TOP) if name == "stack_sgl"
					else (SGL_MOVED_STACK_END, SGL_MOVED_STACK_TOP))
				ok = True
				if not master.startswith(START):
					print(f"FAIL {name}: master did not start with {START!r}: {master!r}")
					ok = False
				elif check_report(name, "master", master[len(START):], end, top):
					ok = False
				if slave:
					print(f"FAIL {name}: slave wrote {slave!r}")
					ok = False
				if ok:
					print(f"PASS {name}: on the SGL face the guard at 0x{end:08X}, above the transfer list, reported the "
						"overflow with that stack's bounds, and the list's write before it tripped nothing")
				else:
					failed = True

			elif name == "stack_sgl_no_end":
				ok = True
				if b"Stack overflow" in master or b"Stack overflow" in slave:
					print(f"FAIL {name}: the overflow was reported with libsgl's start as it was before #746: master "
						f"{master!r}, slave {slave!r}")
					ok = False
				elif check_past(name, master, SGL_STACK_END, SGL_LIST_END):
					ok = False
				elif slave:
					print(f"FAIL {name}: slave wrote {slave!r}")
					ok = False
				if ok:
					print(f"PASS {name}: with libsgl's start as it was before #746, no stack_end, the same overflow goes "
						"past the end and nothing reports it")
				else:
					failed = True

			elif name == "stack_sgl_list":
				ok = True
				if check_list(name, master, SGL_STACK_END, SGL_STACK_TOP):
					ok = False
				if slave:
					print(f"FAIL {name}: slave wrote {slave!r}")
					ok = False
				if ok:
					print(f"PASS {name}: with the guard at TransList the list's write trips it, far above the stack's "
						"end")
				else:
					failed = True

		if args.control:
			if limited == len(DISCS):
				print(f"control: the {limited} discs were stopped at {CONTROL_LIMIT_S} s, as they must be")
				return 0
			print(f"control: {limited} of {len(DISCS)} discs failed by the limit of {CONTROL_LIMIT_S} s, and they all must")
			return 1
		if failed:
			return 1
		print("stack: a stack that runs past its size stops with the guard's report, on the master and on the slave, "
			"and on the SGL face above the transfer list")
		return 0
	finally:
		if not keep:
			shutil.rmtree(base, ignore_errors=True)


if __name__ == "__main__":
	sys.exit(main())
