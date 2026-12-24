#!/usr/bin/env python3
"""
Name:         intback_after.py
Description:  The test of smpc_peripheral_intback_t's after_callbacks (#835): builds sdk/tests/intback_after's discs
              against a reference build of the SDK, runs them on the native emulator and reads each field's INTBACK
              from --events: one after a callback that ended before the V-blank-out, in ST-169-R1's window, and none
              after one that ran past it.
Version:      0.1.2
Created:      16-12-2026
Modified:     24-12-2026 (0.1.2: the V-blank-out where the console raises it, #551),
              17-12-2026 (0.1.1: frames counted from power on with the console drive's boot, #832),
              16-12-2026
Author:       Sebastian Toyos

Three discs: intback_after (the option), and two controls that must fail: intback_after_sends, which sends past the
window from missed, and intback_after_off, which doesn't ask for the option. Each disc's V-blank-in callback reads
the SCU's version register as it starts and as it ends, and lasts about 0, 1500 and 3500 us in turn.

    py sdk/tests/intback_after.py <reference> --emulator <chevoz_headless> --bios us --bios-dir <folder>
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
from sci_out import read_cache


# The frames the emulator runs, from power on: the SDK's discs start near frame 855 on the console's drive (#832;
# near 682 on the ODE, where 760 was written)
FRAMES = 940
# The event range passed to --events, the last 60 frames
EVENT_START = 880
EVENT_END = 940
# The V-blank-out's interrupt after the V-blank-in, TV_320x224 NTSC: in the blank's last line, where a handler of the
# console's reads VCNT 511 (#604), 38 lines of 1,708 cycles. spec/sgl/system.md's 66,612 is of a native before
# cheviman/saturn-chevoz#297, which raised it a line later (#551).
VBLANK_OUT = 64904
# 300 us from the V-blank-in (ST-169-R1 p.56, acquisition time optimized) at 26.8741 MHz
HOLD = 8062
# 50 us, the send itself (smpc_peripheral.c's INTBACK_SEND_US): a callback that ends that near the V-blank-out may
# send none
SEND = 1343
# The SCU's version register address (records/intf.txt, sgl_system.py's ADDR_VER)
ADDR_VER = "05fe00c8"
# The SMPC COMREG address (ST-169 section 3.3)
ADDR_COMREG = 0x0010001F
# The INTBACK value written to COMREG
INTBACK_VALUE = 0x10
# The V-blank-in interrupt vector (SCU interrupt 0, vector 40H)
VECTOR_VBLANK_IN = "40"
# Event lines: interrupt (l= level, v= vector) or register access (a= address, v= value), m= the PC, mc= the cycle
EVENT_LINE = re.compile(r"^ev (\S+) (?:l=(\d+) v=(\w+)|a=(\w+) v=(\w+)) m=(\w+) mc=(\d+)")

# The discs: tag, disc name, whether the control must fail
DISCS = (
	("after", "intback_after", False),
	("sends", "intback_after_sends", True),
	("off", "intback_after_off", True),
)


def fields(lines):
	"""One entry per V-blank-in whose callback made its two reads of ADDR_VER before the next V-blank-in.
	Each entry is (end, intbacks): end is the second read's mc minus the V-blank-in's mc; intbacks is the list,
	in order, of (mc - V-blank-in's mc) of every write of INTBACK_VALUE to ADDR_COMREG from that V-blank-in up to
	the next one. Only fields closed by a following V-blank-in count."""
	result = []
	vbi = None
	marks = []
	intbacks = []
	for line in lines:
		m = EVENT_LINE.match(line)
		if not m:
			continue
		kind, _level, vector, addr, value, _pc, mc = m.groups()
		mc = int(mc)
		if kind == "irq" and vector == VECTOR_VBLANK_IN:
			if vbi is not None and len(marks) >= 2:
				result.append((marks[1] - vbi, list(intbacks)))
			vbi = mc
			marks = []
			intbacks = []
		elif vbi is not None and kind.startswith("r") and addr == ADDR_VER:
			marks.append(mc)
		elif (vbi is not None and kind.startswith("w") and int(addr, 16) == ADDR_COMREG
				and int(value, 16) & 0xFF == INTBACK_VALUE):
			intbacks.append(mc - vbi)
	return result


def judge(fields):
	"""The problems of a disc's fields, empty when right. A callback that ended before the V-blank-out, less the send,
	has exactly one INTBACK, after its end, 300 us or more from the V-blank-in and before the V-blank-out; one that
	ran past it has none. Each of the three lengths must be seen 3 times or more."""
	problems = []
	seen = {"short": 0, "before": 0, "past": 0}

	for end, intbacks in fields:
		shown = f"the callback ended at {end}, INTBACK at {', '.join(str(x) for x in intbacks) or 'none'}"
		if end >= VBLANK_OUT:
			seen["past"] += 1
			if intbacks:
				problems.append(f"{shown}: expected none")
		elif end < VBLANK_OUT - SEND:
			seen["short" if end < HOLD else "before"] += 1
			if len(intbacks) != 1:
				problems.append(f"{shown}: expected one")
			elif not (max(end, HOLD) <= intbacks[0] < VBLANK_OUT):
				problems.append(f"{shown}: expected in [{max(end, HOLD)}, {VBLANK_OUT})")

	for name, count in seen.items():
		if count < 3:
			problems.append(f"only {count} fields {name}")

	return problems


def run_disc(run, base, disc):
	"""Runs one disc and returns the list of event lines from stdout and stderr."""
	cue = base / "build" / f"{disc}.cue"
	cmd = [
		run.path,
		str(cue),
		str(FRAMES),
		run.bios,
		f"--events={EVENT_START}-{EVENT_END}",
	]
	r = subprocess.run(cmd, capture_output=True, text=True)
	lines = []
	for stream in (r.stdout, r.stderr):
		if stream:
			lines.extend(stream.splitlines())
	return lines


def check(run, base):
	"""Runs every disc, judges its fields and returns (failures, summaries). failures is empty when right."""
	failures = []
	summaries = []

	for tag, disc, must_fail in DISCS:
		lines = run_disc(run, base, disc)
		fld = fields(lines)
		problems = judge(fld)

		short_count = sum(1 for end, _ in fld if end < HOLD)
		past_count = sum(1 for end, _ in fld if end >= VBLANK_OUT)
		sent = sum(1 for _, intbacks in fld if intbacks)
		summary = (f"{disc}: {len(fld)} fields (callback ended within 300 us {short_count}, past the V-blank-out "
			f"{past_count}), INTBACK in {sent}")

		if must_fail:
			# A control fails for its INTBACK, with every length seen: too few fields is no failure of its own
			short_of = [p for p in problems if p.startswith("only ")]
			if short_of or not problems:
				failures.append(f"FAIL {summary}: the control " + (f"saw {short_of[0]}" if short_of else "has no problem"))
			else:
				print(f"ok   {summary}; control, {len(problems)} wrong, the first: {problems[0]}")
		else:
			if problems:
				failures.append(f"FAIL {summary}; {len(problems)} wrong, the first: {problems[0]}")
			else:
				print(f"ok   {summary}")

		summaries.append(summary)

	return failures, summaries


def command(cmd):
	r = subprocess.run([str(c) for c in cmd], capture_output=True, text=True)
	if r.returncode:
		raise RuntimeError(buildlog.command_failure(cmd, r))


def main():
	parser = argparse.ArgumentParser(description="The test of smpc_peripheral_intback_t's after_callbacks (#835).")
	parser.add_argument("reference", help="the repository's build of the sdk (its CMakeCache.txt)")
	parser.add_argument("--keep", metavar="FOLDER", help="build and run in this folder and keep it")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()

	run = None
	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(f"intback_after: {e}")
		return 2
	if run.kind != "native":
		print("intback_after: the native emulator is required")
		return 2
	print(f"emulator: {run}")

	cache = Path(args.reference).resolve() / "CMakeCache.txt"
	if not cache.is_file():
		print(f"FAIL: {cache} not found")
		return 1
	entries = read_cache(cache)
	for name in ("CMAKE_HOME_DIRECTORY", "CMAKE_TOOLCHAIN_FILE", "CMAKE_GENERATOR"):
		if not entries.get(name):
			print(f"FAIL: {name} not in CMakeCache.txt")
			return 1
	sdk = Path(entries["CMAKE_HOME_DIRECTORY"])
	project = Path(__file__).resolve().parent / "intback_after"
	cmake = os.environ.get("CMAKE") or entries.get("CMAKE_COMMAND") or "cmake"

	keep = Path(args.keep).resolve() if args.keep else None
	base = keep or Path(tempfile.mkdtemp(prefix="janus-intback-after-"))
	base.mkdir(parents=True, exist_ok=True)
	failures = []

	try:
		configure = [cmake, "-S", project, "-B", base / "build", "-G", entries["CMAKE_GENERATOR"],
			"--toolchain", entries["CMAKE_TOOLCHAIN_FILE"], f"-DSATURN_SDK={sdk.as_posix()}",
			"-DSATURN_BUILD_SAMPLES=OFF", "-DSATURN_BUILD_TESTS=OFF"]
		for name in ("CMAKE_MAKE_PROGRAM", "CMAKE_BUILD_TYPE", "SATURN_HOST_TOOLS", "SATURN_TOOLCHAIN",
				"LIBYAUL_IP_DIR", "SATURN_M68K_TOOLCHAIN"):
			if entries.get(name):
				configure.append(f"-D{name}={entries[name]}")
		# The reference tree's Janus, built once per tree, unless these options change it (#622).
		configure += buildtree.janus_args(entries["CMAKE_CACHEFILE_DIR"], configure)
		command(configure)
		command([cmake, "--build", base / "build"])

		fails, _ = check(run, base)
		failures.extend(fails)

	except (RuntimeError, OSError, ValueError) as e:
		print(f"FAIL: {e}")
		return 1
	finally:
		if not keep:
			shutil.rmtree(base, ignore_errors=True)

	for f in failures:
		print(f)
	return 1 if failures else 0


if __name__ == "__main__":
	sys.exit(main())
