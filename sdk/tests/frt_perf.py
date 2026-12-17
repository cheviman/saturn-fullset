#!/usr/bin/env python3
"""
Name:         frt_perf.py
Description:  Builds sdk/tests/frt_perf and runs its disc on the native emulator (issue #114): the program runs
              calibrated loops on each SH-2 with the FRT counters and writes the ticks, the cache's copy, the
              microseconds and the conversions to VDP2 VRAM, and this script checks the ticks against the cycles
              the loops take and the conversions against the clock's frequency.
Version:      0.2.3
Created:      23-11-2026
Modified:     16-12-2026 (0.2.3: frames counted from power on with the console drive's boot, #832),
              09-12-2026 (0.2.2: the tree's Janus, buildtree.janus_args, #622)
Author:       Sebastian Toyos

Why it is built this way (issue #114): the reference is external. The loops' cycles per iteration are the SH7604
hardware manual's execution states (frt_perf_test.h has the tables and pages), so a case's ticks are checked against
the manual, not against what an emulator once measured; within 1%, #114's Done when. The control the issue asks
for is the doubling: twice the iterations must measure twice the ticks, and the difference between the two, which
cancels the counter's own overhead, is printed against the loop's ticks alone. The conversions to microseconds are
checked against the SMPC manual's four clocks (ST-169-R1 p.3, table 1.1). The cache's copy is information, not a
check: the SH-2's cache doesn't see the other CPU's writes (SH7604 manual p.219), so on the console the master's
cache can keep the line from before the slave ran, as the native's does since #116 (htmlsaturn's holds no data).

--control slot is the control of #172: the expectations take the loops' cycles without their delay slots' states,
which the native counted before #172 (7 and 7), and against a right emulator every loop case must then fail; the
run exits 0 when they all did. Against the native before #172 the plain run fails.

The test runs as the frame checks run (framecheck.py): the emulator and the BIOS come from sdk/tests/emulator.ini,
and --emulator, --config, --bios and --bios-dir override it. htmlsaturn counts no delay slot's states either (#172
is fixed in the native only: htmlsaturn stays fixed as the reference since 22-11-2026), so against it the loop
cases fail.

    py sdk/tests/frt_perf.py <repository's build of the sdk> [--emulator native|htmlsaturn|PATH] [--config INI]
        [--bios us|eur|jp|PATH] [--bios-dir DIR] [--keep <folder>] [--control slot]

The sdk, the toolchain and the other settings come from the reference's CMakeCache.txt, so the project is built as
the reference was. The cmake to run is the one that configured the reference (its CMAKE_COMMAND): the first cmake
on PATH may be another one, such as an MSYS2 cmake that can't read Windows paths. CMAKE in the environment
overrides it.
"""

import argparse
import os
import re
import shutil
import subprocess
import sys
import tempfile
from fractions import Fraction
from pathlib import Path

import buildlog
import buildtree
import framecheck


# 512 KB, the size of vdp2-vram.bin in the dump.
VDP2_VRAM_SIZE = 0x80000

# The program has run by then: Janus discs reach main() near frame 855, and its cases take
# more frames (each waits for VBLANK-OUT).
FRAMES = 1180

# The tolerance for the ticks and the conversions: 1% (issue #114's Done when).
TOLERANCE = 0.01

# The clocks in Hz, in the order of cpu_perf_clock_t (NTSC 320, NTSC 352, PAL 320, PAL 352): ST-169-R1 p.3,
# table 1.1, the SMPC manual's clocks, four decimals in MHz.
CLOCK_HZ = [26874100, 28636400, 26687500, 28437500]

# The control's cycles per iteration without the delay slots' states (issue #172): NOPS 7 (DT, 4 NOP, BF/S 2,
# without its slot NOP); BRANCHES 7 (DT 1, BRA 2, BRA 2, BF/S 2, without their three slot NOPs).
CONTROL_SLOT_NOPS_CYCLES = 7
CONTROL_SLOT_BRANCHES_CYCLES = 7


def read_cache(cache):
	"""The entries of a CMakeCache.txt as a dict, skipping comment lines."""
	entries = {}
	for line in cache.read_text(encoding="utf-8", errors="replace").splitlines():
		if line.startswith("#") or line.startswith("//"):
			continue
		if "=" not in line or ":" not in line.split("=", 1)[0]:
			continue
		name, value = line.split("=", 1)
		entries[name.split(":", 1)[0]] = value
	return entries


def read_header(header):
	"""The FRT_PERF_ defines of frt_perf_test.h as a dict, resolving names recursively. Raises ValueError naming
	what is missing."""
	text = header.read_text(encoding="utf-8", errors="replace")
	raw = {}
	for line in text.splitlines():
		# Strip both comment styles so the value is clean.
		line = re.sub(r'//.*', '', line)
		line = re.sub(r'/\*.*?\*/', '', line)
		match = re.match(r'#define\s+(FRT_PERF_\w+)\s+(.*)', line)
		if match:
			name = match.group(1)
			value = match.group(2).strip()
			if value:
				raw[name] = value

	def resolve(name, depth=0):
		if depth > 32:
			raise ValueError(f"cycle in {name}")
		if name not in raw:
			raise ValueError(f"{name} not in {header}")
		value = raw[name]
		# Strip the UL suffix: after a digit there is no word boundary, so it is matched by what precedes it.
		value = re.sub(r'(?<=[0-9A-Fa-f])UL\b', '', value)
		# Parenthesised expression: resolve names inside, then evaluate.
		if value.startswith("(") and value.endswith(")"):
			inner = value[1:-1]
			def repl(m):
				return str(resolve(m.group(0), depth + 1))
			inner = re.sub(r'FRT_PERF_\w+', repl, inner)
			return eval(inner, {"__builtins__": {}}, {})
		# Hex.
		if value.startswith("0x") or value.startswith("0X"):
			return int(value, 16)
		# Decimal.
		if re.match(r'^\d+$', value):
			return int(value)
		# A name of another FRT_PERF_ define.
		if re.match(r'^FRT_PERF_\w+$', value):
			return resolve(value, depth + 1)
		raise ValueError(f"cannot resolve {name} = {value}")

	entries = {}
	for name in raw:
		entries[name] = resolve(name)
	return entries


def run_case(run, cue, base, name, extra_args, offset, record_words):
	"""Runs the disc once: (code, stdout lines, stderr, the record, or None when the dump has no VDP2 VRAM)."""
	out = base / f"run-{name}"
	out.mkdir(parents=True, exist_ok=True)
	code, lines, stderr = framecheck.run_emulator(run, cue, FRAMES, out / "frame.png", None, out / "dump",
		extra_args=extra_args)
	dump_path = out / "dump" / "vdp2-vram.bin"
	if not dump_path.is_file():
		return code, lines, stderr, None
	dump = dump_path.read_bytes()
	if len(dump) != VDP2_VRAM_SIZE:
		return code, lines, stderr, None
	record = dump[offset:offset + record_words * 4]
	if len(record) != record_words * 4:
		return code, lines, stderr, None
	words = []
	for i in range(record_words):
		words.append(int.from_bytes(record[i * 4:(i + 1) * 4], "big"))
	return code, lines, stderr, words


def main():
	parser = argparse.ArgumentParser(description="The FRT counters' test (issue #114): ticks against the loops' cycles.")
	parser.add_argument("build", help="the repository's build of the sdk (its CMakeCache.txt)")
	parser.add_argument("--keep", metavar="FOLDER", help="build and run in this folder and keep it")
	parser.add_argument("--control", choices=["slot"],
		help="slot: the control of #172, the loops' cycles without their delay slots; every case must FAIL")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()
	keep = Path(args.keep).resolve() if args.keep else None
	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(f"frt_perf: {e}")
		return 2
	print(f"emulator: {run}")

	cache = Path(args.build).resolve() / "CMakeCache.txt"
	if not cache.is_file():
		print(f"not found: {cache}")
		return 1
	entries = read_cache(cache)

	# The sdk folder comes from the build's own cache, never from this file's location.
	for name in ("CMAKE_HOME_DIRECTORY", "CMAKE_TOOLCHAIN_FILE", "CMAKE_GENERATOR"):
		if not entries.get(name):
			print(f"FAIL: {name} not in CMakeCache.txt")
			return 1
	sdk = Path(entries["CMAKE_HOME_DIRECTORY"])
	project = sdk / "tests" / "frt_perf"
	header = project / "frt_perf_test.h"
	if not header.is_file():
		print(f"not found: {header}")
		return 1
	try:
		h = read_header(header)
	except ValueError as e:
		print(f"FAIL: {e}")
		return 1

	cmake = os.environ.get("CMAKE") or entries.get("CMAKE_COMMAND") or "cmake"

	base = keep if keep else Path(tempfile.mkdtemp(prefix="janus-frt-"))
	base.mkdir(parents=True, exist_ok=True)
	try:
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

		cue = base / "build" / "frt_perf.cue"
		if not cue.is_file():
			print(f"FAIL: {cue} was not built")
			return 1

		offset = h["FRT_PERF_RECORD_OFFSET"]
		record_words = h["FRT_PERF_RECORD_WORDS"]
		cases = h["FRT_PERF_CASES"]
		done_marker = h["FRT_PERF_DONE"]
		w_ticks = h["FRT_PERF_W_TICKS"]
		w_cached = h["FRT_PERF_W_CACHED"]
		w_us = h["FRT_PERF_W_US"]
		w_clock = h["FRT_PERF_W_CLOCK"]
		w_conv = h["FRT_PERF_W_CONV"]
		w_done = h["FRT_PERF_W_DONE"]
		cached_case = h["FRT_PERF_CACHED_CASE"]
		nops_cycles = h["FRT_PERF_NOPS_CYCLES"]
		branches_cycles = h["FRT_PERF_BRANCHES_CYCLES"]
		last_saves = h["FRT_PERF_LAST_ITERATION_SAVES"]
		conv_ticks_0 = h["FRT_PERF_CONV_TICKS_0"]
		conv_ticks_1 = h["FRT_PERF_CONV_TICKS_1"]
		conv_tick_counts = h["FRT_PERF_CONV_TICK_COUNTS"]
		conv_cks_count = h["FRT_PERF_CONV_CKS_COUNT"]
		conv_clocks = h["FRT_PERF_CONV_CLOCKS"]

		# The cases: (cpu, loop, iterations, cks, mask, wrap).
		case_data = []
		for n in range(cases):
			cpu = h[f"FRT_PERF_CASE_{n}_CPU"]
			loop = h[f"FRT_PERF_CASE_{n}_LOOP"]
			iterations = h[f"FRT_PERF_CASE_{n}_ITERATIONS"]
			cks = h[f"FRT_PERF_CASE_{n}_CKS"]
			mask = h[f"FRT_PERF_CASE_{n}_MASK"]
			wrap = h[f"FRT_PERF_CASE_{n}_WRAP"]
			case_data.append((cpu, loop, iterations, cks, mask, wrap))

		code, lines, stderr, record = run_case(run, cue, base, "main", [], offset, record_words)
		if code not in (0, 1):
			print(f"FAIL: {run.kind} on {cue.name}, {FRAMES} frames (exit {code})\n" + "\n".join(lines)
				+ f"\n{stderr[-2000:]}")
			return 1
		if record is None:
			print(f"FAIL: no vdp2-vram.bin of {VDP2_VRAM_SIZE} bytes in the dump")
			return 1

		failed = False
		case_failed = []

		# Check 1: the done marker.
		if record[w_done] != done_marker:
			print(f"FAIL: the program never wrote its record (marker 0x{record[w_done]:08X})")
			return 1

		# Check 2: every case's ticks.
		for n in range(cases):
			cpu, loop, iterations, cks, mask, wrap = case_data[n]
			if args.control:
				cycles = CONTROL_SLOT_NOPS_CYCLES if loop == 0 else CONTROL_SLOT_BRANCHES_CYCLES
			else:
				cycles = nops_cycles if loop == 0 else branches_cycles
			divisor = 8 << (2 * cks)
			expected = Fraction(cycles * iterations - last_saves, divisor)
			measured = record[w_ticks + n]
			error = abs(Fraction(measured) - expected) / expected
			cpu_name = "master" if cpu == 0 else "slave"
			loop_name = ("nops", "branches", "branches aligned")[loop]
			if error <= TOLERANCE:
				print(f"ok: case {n}: {cpu_name} {loop_name} {iterations} iters phi/{divisor} mask {mask} "
					f"measured {measured} expected {float(expected):.1f} error {float(error) * 100:.2f}%")
				case_failed.append(False)
			else:
				print(f"FAIL: case {n}: {cpu_name} {loop_name} {iterations} iters phi/{divisor} mask {mask} "
					f"measured {measured} expected {float(expected):.1f} error {float(error) * 100:.2f}%")
				case_failed.append(True)
				failed = True

		# Check 3: pairs with the same CPU, LOOP, CKS, MASK, WRAP where one's ITERATIONS is twice the other's.
		if not args.control:
			for i in range(cases):
				for j in range(i + 1, cases):
					ci = case_data[i]
					cj = case_data[j]
					if ci[0] != cj[0] or ci[1] != cj[1] or ci[3] != cj[3] or ci[4] != cj[4] or ci[5] != cj[5]:
						continue
					if ci[2] * 2 == cj[2]:
						n_case, two_case = i, j
					elif cj[2] * 2 == ci[2]:
						n_case, two_case = j, i
					else:
						continue
					ticks_n = record[w_ticks + n_case]
					ticks_2n = record[w_ticks + two_case]
					ratio = Fraction(ticks_2n, ticks_n)
					if abs(ratio - 2) / 2 <= TOLERANCE:
						print(f"ok: cases {n_case} and {two_case}: ticks(2N)/ticks(N) = {float(ratio):.4f}")
					else:
						print(f"FAIL: cases {n_case} and {two_case}: ticks(2N)/ticks(N) = {float(ratio):.4f}")
						failed = True
					# The difference against the expected ticks of N iterations alone: cancels the counter's overhead.
					cpu, loop, iterations, cks, mask, wrap = case_data[n_case]
					cycles = nops_cycles if loop == 0 else branches_cycles
					divisor = 8 << (2 * cks)
					expected_n = Fraction(cycles * iterations, divisor)
					diff = ticks_2n - ticks_n
					error_diff = abs(Fraction(diff) - expected_n) / expected_n
					if error_diff <= TOLERANCE:
						print(f"ok: cases {n_case} and {two_case}: ticks(2N)-ticks(N) = {diff} "
							f"expected {float(expected_n):.1f}")
					else:
						print(f"FAIL: cases {n_case} and {two_case}: ticks(2N)-ticks(N) = {diff} "
							f"expected {float(expected_n):.1f}")
						failed = True

		# Check 4: the conversions.
		conv_ok = True
		i = 0
		for t_idx in range(conv_tick_counts):
			ticks = conv_ticks_0 if t_idx == 0 else conv_ticks_1
			for cks in range(conv_cks_count):
				for clock in range(conv_clocks):
					word = record[w_conv + i]
					if cks == 3:
						expected = 0
					else:
						# round-half-up of t * (8 << (2*cks)) * 1000000 / CLOCK_HZ[clock], capped at 0xFFFFFFFF.
						num = ticks * (8 << (2 * cks)) * 1000000
						den = CLOCK_HZ[clock]
						expected = (num * 2 + den) // (2 * den)
						if expected > 0xFFFFFFFF:
							expected = 0xFFFFFFFF
					if word != expected:
						print(f"FAIL: conversion {i}: ticks {ticks} cks {cks} clock {clock}: "
							f"measured {word} expected {expected}")
						conv_ok = False
						failed = True
					i += 1
		if conv_ok:
			print(f"ok: conversions: all {conv_tick_counts * conv_cks_count * conv_clocks} words match")

		# Check 5: the clock and the microseconds.
		clock = record[w_clock]
		if clock in (0, 2):
			print(f"ok: clock: {clock} (NTSC 320 or PAL 320)")
		else:
			print(f"FAIL: clock: {clock}, not 0 (NTSC 320) or 2 (PAL 320)")
			failed = True
		# The microseconds of case 0 at cks FRT_PERF_CASE_0_CKS and that clock.
		case0_cks = case_data[0][3]
		ticks0 = record[w_ticks]
		if case0_cks == 3:
			expected_us = 0
		else:
			num = ticks0 * (8 << (2 * case0_cks)) * 1000000
			den = CLOCK_HZ[clock]
			expected_us = (num * 2 + den) // (2 * den)
			if expected_us > 0xFFFFFFFF:
				expected_us = 0xFFFFFFFF
		us = record[w_us]
		if us == expected_us:
			print(f"ok: us: {us} (case 0 ticks {ticks0} cks {case0_cks} clock {clock})")
		else:
			print(f"FAIL: us: {us}, not {expected_us} (case 0 ticks {ticks0} cks {case0_cks} clock {clock})")
			failed = True

		# Check 6: the cache's copy (informational, never a failure).
		cached = record[w_cached]
		ticks_cached_case = record[w_ticks + cached_case]
		if cached != ticks_cached_case:
			print(f"info: cached: {cached} vs case {cached_case} ticks {ticks_cached_case}: "
				f"stale: the master's cache kept the line from before the slave ran, as the console's does "
				f"(SH7604 manual p.219)")
		else:
			print(f"info: cached: {cached} vs case {cached_case} ticks {ticks_cached_case}: "
				f"the same as through the cache-through partition: the line was not kept (an emulator whose "
				f"cache holds no data, #116)")

		if args.control:
			# The control was caught when every case of check 2 failed.
			if all(case_failed):
				print("PASS: control caught: every case failed, as expected against a right emulator")
				return 0
			else:
				print("FAILED: control not caught: some case passed, as expected against a broken emulator")
				return 1
		else:
			if failed:
				print("FAILED")
				return 1
			print("PASS")
			return 0
	finally:
		if not keep:
			shutil.rmtree(base, ignore_errors=True)


if __name__ == "__main__":
	sys.exit(main())
