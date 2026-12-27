#!/usr/bin/env python3
"""
Name:         bus_timing.py
Description:  Builds sdk/tests/bus_timing and runs its disc on the native emulator (issue #117): the disc measures
              what each access to each area costs, and this script checks every case's cycles an access against the
              console's figures.
Version:      0.3.1
Created:      27-11-2026
Modified:     27-12-2026 (0.3.1: the two dual pairs the native passes since the access by access bus, #307, are
              checked; the rows that depend on the start are named),
              26-12-2026 (0.3.0: the disc's 0.3.0 cases, no console figure yet: printed, not checked),
              21-12-2026 (0.2.6: the two VDP2 cycle-pattern cases get the console's own figures, #228),
              16-12-2026 (0.2.5: frames counted from power on with the console drive's boot; the flat control
              asks the check's own slack of the cases it must catch, #832),
              09-12-2026 (0.2.4: the tree's Janus, buildtree.janus_args, #622)
Author:       Sebastian Toyos

Why it is built this way (issue #117): the reference is the console. The figures are the photos of the disc's pages
(US Model 2 with SAROO 0.9), which the native is checked against, not against what an emulator once measured. The
formula is the header's: a kernel runs N and 2N iterations between the FRT's start and stop, and the difference of
the two cancels the call and the counter's own cycles; the overhead is the frame's states with no contention, and
the cycles an access is the difference's ticks times 8 (the FRT's cycles a tick at phi/8) over the iterations, minus
the overhead, over the accesses. The control the issue asks for is the flat: --control flat expects every access to
cost 1.00, which is what the native charged before #117, and against the native with the console's waits every case
the check tells from 1.00 at its console figure (in hundredths, half of one either way) must then fail; the run exits 0
when they all did.

VDP2 VRAM with the display on (#228) waits for the beam: its figures get BEAM_LINES_EACH_WAY besides the 1%. The two
cases with a cycle pattern giving the CPU every timing were checked against the display-off figures the manual makes
them until the console ran them (21-12-2026): it doesn't let them in at once, 43.14 against 40.97 a read and 7.15
against 5.57 a write, so they have their own figures in CONSOLE and EXPECTED_AS is empty.

    py sdk/tests/bus_timing.py <repository's build of the sdk> [--emulator native|htmlsaturn|PATH] [--config INI]
        [--bios us|eur|jp|PATH] [--bios-dir DIR] [--keep <folder>] [--control flat]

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
import frt_perf


# 512 KB, the size of vdp2-vram.bin in the dump.
VDP2_VRAM_SIZE = 0x80000

# The program has run by then: SDK discs reach main() around frame 855, and the disc measures for about a second.
FRAMES = 2400

# The tolerance for the figures: 1% (issue #117), and for both SH-2 at once 5%, the one #117 asks to be written
# beside the test: the native's model of the shared bus spreads the other CPU's bus time over a segment where the
# console alternates access by access (docs/decisions.md). Each side's figure is also a whole number of ticks over
# N iterations: one tick each way is added, 8 cycles over N times the kernel's accesses (0.03 cycles for the spaced
# write's one access, 1.5% of its 2.00).
TOLERANCE = Fraction(1, 100)
DUAL_TOLERANCE = Fraction(5, 100)
TICKS_EACH_WAY = 2

# VDP2 VRAM with the display on and no CPU timing (#228): an access waits for a blanking, so a run's length is set by
# the beam's lines it crosses, and its figure, the difference of two runs, moves by steps as the runs' start moves
# within a line: the native measured steps of 0.69 to 0.72 cycles a write and 1.36 to 1.37 a B1 read when the beam's
# origin was moved by 100 cycles at a time (docs/decisions.md). Where in its line the console's run started is known
# to the native to no better than a line, so these cases take a line each way: the field's cycles over its lines
# (FIELD_CYCLES, FIELD_LINES, #197's console figures for NTSC 320 mode) over the kernel's N accesses.
BEAM_CASES = {"VDP2_VRAM_ON_RL", "VDP2_VRAM_ON_WL", "VDP2_VRAM_B1_RL", "VDP2_VRAM_B1_WL"}
BEAM_LINES_EACH_WAY = 1
FIELD_CYCLES = Fraction(44920400, 100)
FIELD_LINES = 263

# Cases without a console figure yet, checked against another case's. Empty since 21-12-2026: VDP2_VRAM_CPU_RL and
# _WL were checked against the display-off figures (a bank whose cycle pattern gives the CPU every timing lets it in
# at once, ST-058-R2 pp. 35-36, #228), and the console gave them their own, slower ones (CONSOLE).
EXPECTED_AS = {}

# The flat control's expectation: 1.00 cycles an access, times 100.
FLAT_X100 = 100
FLAT = Fraction(FLAT_X100, 100)
# The console's figures are given in hundredths (CONSOLE), so each stands for half a hundredth either way.
CONSOLE_ROUNDING = Fraction(1, 200)

# The console's cycles an access times 100 by case name, and "dual " + pair name for the pairs: sdk/tests/bus_timing
# 0.1.0's pages on a US Model 2 with SAROO 0.9, 27-11-2026 (docs/decisions.md). The longword column of page 1, under
# a reflection in the photo, was read again on the console's screen.
# HWRAM_WLS, LWRAM_WLS, SOUND_RAM_WLS, VDP2_VRAM_ON_WL and VDP2_VRAM_B1_RL move on the native with where the case
# starts (the disc's build and the run's start), where the console repeated them within 0.02 from 0.1.0 to 0.2.1:
# they can fail here for that alone (cheviman/saturn-chevoz#349). Their figures and tolerances stay; the disc's 0.3.1
# page gives their spread from a fixed beam point.
# VDP2_VRAM_B1_WL does the same from the 0.3.0 disc on: 7.74 where the 0.2.1 disc gives 5.60 on the same emulator.
CONSOLE = {
	"NOPS": 98, "NOPS_CACHE_OFF": 639, "HWRAM_CACHED_RL": 148,
	"HWRAM_RB": 829, "HWRAM_RW": 833, "HWRAM_RL": 830, "HWRAM_WB": 360, "HWRAM_WW": 361, "HWRAM_WL": 360,
	"HWRAM_WLS": 200, "HWRAM_SWEEP": 915,
	"LWRAM_RB": 836, "LWRAM_RW": 838, "LWRAM_RL": 1550, "LWRAM_WB": 680, "LWRAM_WW": 684, "LWRAM_WL": 1411,
	"LWRAM_WLS": 193,
	"VDP1_VRAM_RB": 4621, "VDP1_VRAM_RW": 4627, "VDP1_VRAM_RL": 4621, "VDP1_VRAM_WB": 1062, "VDP1_VRAM_WW": 1062,
	"VDP1_VRAM_WL": 1170, "VDP1_VRAM_WLS": 206,
	"VDP1_FB_RB": 4622, "VDP1_FB_RW": 4619, "VDP1_FB_RL": 4619, "VDP1_FB_WB": 1063, "VDP1_FB_WW": 1062,
	"VDP1_FB_WL": 1162, "VDP1_FB_WLS": 206,
	"VDP2_VRAM_RB": 4093, "VDP2_VRAM_RW": 4090, "VDP2_VRAM_RL": 4097, "VDP2_VRAM_WB": 496, "VDP2_VRAM_WW": 496,
	"VDP2_VRAM_WL": 557, "VDP2_VRAM_WLS": 209,
	"VDP2_VRAM_ON_RL": 23875, "VDP2_VRAM_ON_WL": -807, "VDP2_VRAM_B1_RL": 10587, "VDP2_VRAM_B1_WL": 562,
	"VDP2_CRAM_RW": 4064, "VDP2_CRAM_RL": 4069, "VDP2_CRAM_WW": 490, "VDP2_CRAM_WL": 750, "VDP2_CRAM_WLS": 203,
	"SOUND_RAM_RB": 4948, "SOUND_RAM_RW": 4936, "SOUND_RAM_RL": 4943, "SOUND_RAM_WB": 1854, "SOUND_RAM_WW": 1855,
	"SOUND_RAM_WL": 3380, "SOUND_RAM_WLS": 1537,
	"BIOS_ROM_RB": 935, "BIOS_ROM_RW": 932, "BIOS_ROM_RL": 1750,
	"SMPC_RB": 932, "SCU_RL": 827, "VDP1_REG_RW": 2958, "VDP2_REG_RW": 4059,
	"dual S_HWRAM_RL": 1151, "dual M_HWRAM_RL_S_HWRAM_RL": 1661, "dual S_HWRAM_RL_M_HWRAM_RL": 1731,
	"dual M_HWRAM_WL_S_HWRAM_WL": 889, "dual M_HWRAM_RL_S_LWRAM_RL": 2378, "dual M_HWRAM_RL_S_VDP2_RL": 4453,
	"dual M_HWRAM_RL_S_NOPS": 830,
	# bus_timing 0.2.0 (#323), the same console, 29-11-2026: pages 2 and 3.
	"NOPS_CT": 638, "PURGE_WL": 150, "PURGE_WL_CT": 689,
	"dual S_NOPS_CT": 1105, "dual M_HWRAM_RL_S_NOPS_CT": 1426, "dual S_NOPS_CT_M_HWRAM_RL": 1821,
	# bus_timing 0.2.1 (#228), the same console, 21-12-2026: page 2. The rest of its pages gave the figures above
	# again, within one or two hundredths as a photo is read.
	"VDP2_VRAM_CPU_RL": 4314, "VDP2_VRAM_CPU_WL": 715,
}

# What the native doesn't model yet, each with why and where it is pending: printed as "known" with its error, not
# failed, and left out of the flat control.
KNOWN = {
	"dual M_HWRAM_RL_S_VDP2_RL": "against a B-bus access the model holds the SH-2 bus for all of it, the console "
		"less (#230)",
}

# The console's BSC (the same pages), and what the native shows otherwise: KNOWN_BSC.
CONSOLE_BSC = {
	"master": {"bcr1": 0x03F1, "bcr2": 0x00FC, "wcr": 0x5555, "mcr": 0x0078, "rtcsr": 0x0088, "rtcor": 0x0036,
		"ccr": 0x01},
	"slave": {"bcr1": 0x83F1, "bcr2": 0x00FC, "wcr": 0x5555, "mcr": 0x0070, "rtcsr": 0x0000, "rtcor": 0x0000,
		"ccr": 0x01},
}
# Empty since #229: the master's RTCSR was here until the native's refresh timer counted.
KNOWN_BSC = {}

# The FRT's cycles a tick at phi/8: the header's formula.
FRT_CYCLES_PER_TICK = 8


def read_header(header):
	"""The BT_ defines of bus_timing_test.h as a dict, resolving names recursively, and the two X-macro lists:
	(BT_CASES, BT_DUAL). Raises ValueError naming what is missing."""
	text = header.read_text(encoding="utf-8", errors="replace")
	raw = {}
	cases = []
	duals = []
	in_cases = False
	in_duals = False
	in_assembler = False
	for line in text.splitlines():
		# Track the assembler block.
		if re.match(r'#ifndef\s+__ASSEMBLER__', line):
			in_assembler = True
			continue
		if re.match(r'#endif', line):
			in_assembler = False
			continue
		if in_assembler:
			continue
		# Strip both comment styles so the value is clean.
		clean = re.sub(r'//.*', '', line)
		clean = re.sub(r'/\*.*?\*/', '', clean)
		# The X-macro lists.
		if in_cases:
			match = re.match(r'\s*X\((\w+),\s*(\w+),\s*(\w+)\)\s*\\?\s*$', clean)
			if match:
				cases.append((match.group(1), match.group(2), match.group(3)))
				if not clean.rstrip().endswith('\\'):
					in_cases = False
			continue
		if in_duals:
			match = re.match(r'\s*X\((\w+),\s*(\w+),\s*(\w+),\s*(\w+),\s*(\w+),\s*(\w+)\)\s*\\?\s*$', clean)
			if match:
				duals.append((match.group(1), match.group(2), match.group(3), match.group(4), match.group(5), match.group(6)))
				if not clean.rstrip().endswith('\\'):
					in_duals = False
			continue
		# Start of the X-macro lists.
		if re.match(r'#define\s+BT_CASES\(X\)', clean):
			in_cases = True
			continue
		if re.match(r'#define\s+BT_DUAL\(X\)', clean):
			in_duals = True
			continue
		# The regular defines.
		match = re.match(r'#define\s+(BT_\w+)\s+(.*)', clean)
		if match:
			name = match.group(1)
			value = match.group(2).strip()
			if value:
				raw[name] = value

	entries = {}
	# Set the counts before resolving the other names.
	entries["BT_CASE_COUNT"] = len(cases)
	entries["BT_DUAL_COUNT"] = len(duals)

	def resolve(name, depth=0):
		if depth > 32:
			raise ValueError(f"cycle in {name}")
		if name in entries:
			return entries[name]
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
			inner = re.sub(r'BT_\w+', repl, inner)
			return eval(inner, {"__builtins__": {}}, {})
		# Hex.
		if value.startswith("0x") or value.startswith("0X"):
			return int(value, 16)
		# Decimal.
		if re.match(r'^\d+$', value):
			return int(value)
		# A name of another BT_ define.
		if re.match(r'^BT_\w+$', value):
			return resolve(value, depth + 1)
		raise ValueError(f"cannot resolve {name} = {value}")

	for name in raw:
		entries[name] = resolve(name)
	return entries, cases, duals


def kernel_frame(h, kernel):
	"""(overhead, accesses) for a kernel number, from the header."""
	overhead = h["BT_FRAME_STATES"]
	accesses = h["BT_K_ACCESSES"]
	if kernel in (h["BT_K_WRITE_L_SPACED"], h["BT_K_REG_WW_S15"], h["BT_K_REG_WL_S15"]):
		overhead += h["BT_K_SPACED_NOPS"]
		accesses = h["BT_K_SPACED_ACCESSES"]
	elif kernel in (h["BT_K_REG_WW_S48"], h["BT_K_REG_WL_S48"], h["BT_K_WRITE_L_S48"]):
		overhead += h["BT_K_SPACED48_NOPS"]
		accesses = h["BT_K_SPACED_ACCESSES"]
	elif kernel == h["BT_K_READ_L_STRIDE"]:
		overhead += h["BT_K_ACCESSES"] * h["BT_K_STRIDE_ADD_STATES"]
	return overhead, accesses


def per_access(h, kernel, n, n2):
	"""The header's formula: Fraction(((n2 - n) * 8), BT_ITERATIONS) - overhead, over accesses."""
	overhead, accesses = kernel_frame(h, kernel)
	diff = (n2 - n) * FRT_CYCLES_PER_TICK - overhead * h["BT_ITERATIONS"]
	return Fraction(diff, h["BT_ITERATIONS"] * accesses)


def toward_flat(e):
	"""The value a console figure in hundredths stands for that is nearest the flat control's: half a hundredth
	toward it."""
	return e + CONSOLE_ROUNDING if e < FLAT else e - CONSOLE_ROUNDING if e > FLAT else e


def compare(h, kernel, v, e, tolerance, beam=False):
	"""(error, within): the error against the expectation e, and whether it is within the tolerance plus a tick each
	way of the kernel's resolution, and for a beam-bound case (#228) a line each way."""
	_, accesses = kernel_frame(h, kernel)
	tick = Fraction(FRT_CYCLES_PER_TICK, h["BT_ITERATIONS"] * accesses)
	error = abs(v - e) / abs(e)
	slack = abs(e) * tolerance + TICKS_EACH_WAY * tick
	if beam:
		slack += BEAM_LINES_EACH_WAY * FIELD_CYCLES / FIELD_LINES / (h["BT_ITERATIONS"] * accesses)
	return error, abs(v - e) <= slack


def main():
	parser = argparse.ArgumentParser(description="The bus timing test (issue #117): cycles an access against the console's figures.")
	parser.add_argument("build", help="the repository's build of the sdk (its CMakeCache.txt)")
	parser.add_argument("--keep", metavar="FOLDER", help="build and run in this folder and keep it")
	parser.add_argument("--control", choices=["flat"],
		help="flat: the control of #117, every access costs 1.00; every case the check tells from 1.00 at its console "
		"figure must FAIL")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()
	keep = Path(args.keep).resolve() if args.keep else None
	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(f"bus_timing: {e}")
		return 2
	print(f"emulator: {run}")

	cache = Path(args.build).resolve() / "CMakeCache.txt"
	if not cache.is_file():
		print(f"not found: {cache}")
		return 1
	entries = frt_perf.read_cache(cache)

	# The sdk folder comes from the build's own cache, never from this file's location.
	for name in ("CMAKE_HOME_DIRECTORY", "CMAKE_TOOLCHAIN_FILE", "CMAKE_GENERATOR"):
		if not entries.get(name):
			print(f"FAIL: {name} not in CMakeCache.txt")
			return 1
	sdk = Path(entries["CMAKE_HOME_DIRECTORY"])
	project = sdk / "tests" / "bus_timing"
	header = project / "bus_timing_test.h"
	if not header.is_file():
		print(f"not found: {header}")
		return 1
	try:
		h, cases, duals = read_header(header)
	except ValueError as e:
		print(f"FAIL: {e}")
		return 1

	cmake = os.environ.get("CMAKE") or entries.get("CMAKE_COMMAND") or "cmake"

	base = keep if keep else Path(tempfile.mkdtemp(prefix="janus-bust-"))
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

		cue = base / "build" / "bus_timing.cue"
		if not cue.is_file():
			print(f"FAIL: {cue} was not built")
			return 1

		offset = h["BT_RECORD_OFFSET"]
		record_words = h["BT_RECORD_WORDS"]
		done_marker = h["BT_DONE"]
		w_ticks = h["BT_W_TICKS"]
		w_dual = h["BT_W_DUAL"]
		w_dual_span = h["BT_W_DUAL_SPAN"]
		w_bsc = h["BT_W_BSC"]
		w_ccr = h["BT_W_CCR"]
		w_done = h["BT_W_DONE"]
		bsc_regs = h["BT_BSC_REGS"]

		# 0.3.0's DMA cases take the disc past frt_perf's frames.
		frt_perf.FRAMES = FRAMES
		code, lines, stderr, record = frt_perf.run_case(run, cue, base, "main", [], offset, record_words)
		if code not in (0, 1):
			print(f"FAIL: {run.kind} on {cue.name}, {FRAMES} frames (exit {code})\n" + "\n".join(lines)
				+ f"\n{stderr[-2000:]}")
			return 1
		if record is None:
			print(f"FAIL: no vdp2-vram.bin of {VDP2_VRAM_SIZE} bytes in the dump")
			return 1

		failed = False
		case_failed = []
		dual_failed = []

		# Check 1: the done marker.
		if record[w_done] != done_marker:
			print(f"FAIL: the program never wrote its record (marker 0x{record[w_done]:08X})")
			return 1

		# Check 2: every case's cycles an access.
		for k, (name, area, kernel) in enumerate(cases):
			n = record[w_ticks + 2 * k]
			n2 = record[w_ticks + 2 * k + 1]
			v = per_access(h, h[kernel], n, n2)
			console_val = CONSOLE.get(name)
			as_case = None
			if console_val is None and name in EXPECTED_AS:
				as_case = EXPECTED_AS[name]
				console_val = CONSOLE[as_case]
			if console_val is None:
				print(f"info: {name}: {float(v):.2f} cycles an access (ticks {n} {n2}), no console figure")
				case_failed.append(False)
				continue
			if name in KNOWN and args.control != "flat":
				e = Fraction(console_val, 100)
				print(f"known: {name}: measured {float(v):.2f} console {float(e):.2f}: {KNOWN[name]}")
				case_failed.append(False)
				continue
			e = Fraction(FLAT_X100 if args.control == "flat" else console_val, 100)
			error, within = compare(h, h[kernel], v, e, TOLERANCE, name in BEAM_CASES)
			what = "flat" if args.control == "flat" else ("console" if as_case is None else f"as {as_case}")
			if within:
				print(f"ok: {name}: measured {float(v):.2f} {what} {float(e):.2f} error {float(error) * 100:.2f}%")
				case_failed.append(False)
			else:
				print(f"FAIL: {name}: measured {float(v):.2f} {what} {float(e):.2f} error {float(error) * 100:.2f}%")
				case_failed.append(True)
				failed = True

		# Check 3: every pair's victim's cycles an access and the span.
		for d, (name, victim, varea, vkernel, aarea, akernel) in enumerate(duals):
			n = record[w_dual + 2 * d]
			n2 = record[w_dual + 2 * d + 1]
			span = record[w_dual_span + d]
			if span < n + n2:
				print(f"FAIL: dual {name}: the aggressor's span {span} did not cover the victim's {n + n2}")
				failed = True
				dual_failed.append(True)
				continue
			v = per_access(h, h[vkernel], n, n2)
			key = "dual " + name
			console_val = CONSOLE.get(key)
			if console_val is None:
				print(f"info: {key}: {float(v):.2f} cycles an access (ticks {n} {n2}), no console figure")
				dual_failed.append(False)
				continue
			if key in KNOWN and args.control != "flat":
				e = Fraction(console_val, 100)
				print(f"known: {key}: measured {float(v):.2f} console {float(e):.2f}: {KNOWN[key]}")
				dual_failed.append(False)
				continue
			e = Fraction(FLAT_X100 if args.control == "flat" else console_val, 100)
			error, within = compare(h, h[vkernel], v, e, DUAL_TOLERANCE)
			what = "flat" if args.control == "flat" else "console"
			if within:
				print(f"ok: {key}: measured {float(v):.2f} {what} {float(e):.2f} error {float(error) * 100:.2f}%")
				dual_failed.append(False)
			else:
				print(f"FAIL: {key}: measured {float(v):.2f} {what} {float(e):.2f} error {float(error) * 100:.2f}%")
				dual_failed.append(True)
				failed = True

		# Check 4: the BSC and the CCR.
		cpu_names = ("master", "slave")
		for c, cpu in enumerate(cpu_names):
			regs = {
				"bcr1": record[w_bsc + bsc_regs * c],
				"bcr2": record[w_bsc + bsc_regs * c + 1],
				"wcr": record[w_bsc + bsc_regs * c + 2],
				"mcr": record[w_bsc + bsc_regs * c + 3],
				"rtcsr": record[w_bsc + bsc_regs * c + 4],
				"rtcor": record[w_bsc + bsc_regs * c + 5],
				"ccr": record[w_ccr + c],
			}
			print(f"info: bsc {cpu} " + " ".join(f"{r} {v:0{2 if r == 'ccr' else 4}x}" for r, v in regs.items()))
			for r, v in regs.items():
				e = CONSOLE_BSC.get(cpu, {}).get(r)
				if e is None or v == e:
					continue
				if (cpu, r) in KNOWN_BSC:
					print(f"known: bsc {cpu} {r}: measured {v:04x} console {e:04x}: {KNOWN_BSC[(cpu, r)]}")
				else:
					print(f"FAIL: bsc {cpu} {r}: measured {v:04x} console {e:04x}")
					failed = True

		if args.control == "flat":
			# The control was caught when every case and pair the check tells from 1.00 at its console figure failed.
			caught = True
			passed = []
			any_differs = False
			for k, (name, area, kernel) in enumerate(cases):
				console_val = CONSOLE.get(name)
				if console_val is None or name in KNOWN:
					continue
				e = Fraction(console_val, 100)
				# A case the control must catch is one the check itself fails at every value the console's figure
				# stands for (its hundredths, half of one each way): the check's tolerance and ticks, not the bare
				# 1%. NOPS's 0.98 may be 0.985, within the check's slack of 1.00, and a right measurement of it
				# (0.9844 with the console's drive, #832) passes the flat check too.
				if not compare(h, h[kernel], toward_flat(e), FLAT, TOLERANCE, name in BEAM_CASES)[1]:
					any_differs = True
					if not case_failed[k]:
						caught = False
						passed.append(name)
			for d, (name, victim, varea, vkernel, aarea, akernel) in enumerate(duals):
				key = "dual " + name
				console_val = CONSOLE.get(key)
				if console_val is None or key in KNOWN:
					continue
				e = Fraction(console_val, 100)
				if not compare(h, h[vkernel], toward_flat(e), FLAT, DUAL_TOLERANCE)[1]:
					any_differs = True
					if not dual_failed[d]:
						caught = False
						passed.append(key)
			if not any_differs:
				print("FAILED: control has nothing to catch: no console figure differs from 1.00")
				return 1
			if caught:
				print("PASS: control caught: every case the check tells from 1.00 failed, as expected against a right emulator")
				return 0
			else:
				print(f"FAILED: control not caught: {', '.join(passed)} passed, as expected against a broken emulator")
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
