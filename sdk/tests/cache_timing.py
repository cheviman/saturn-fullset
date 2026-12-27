#!/usr/bin/env python3
"""
Name:         cache_timing.py
Description:  Builds sdk/tests/cache_timing and runs its disc on the emulator (#227): loads and stores that hit the
              SH-2's cache at 0 to 3 NOPs apart, and loads from the data array, each case's cycles an access checked
              against the console's figure.
Version:      0.5.0
Created:      29-11-2026
Modified:     26-12-2026 (0.5.0: the disc's 0.3.0 record: the check stays on the cold N, as the console's runs were
              taken, and the warm runs, N = 1024 and the flag loop are printed), 09-12-2026 (0.4.1: the tree's Janus, buildtree.janus_args, #622), 08-12-2026 (0.4.0)
Author:       Sebastian Toyos

Why it is built this way (#227): the reference is the console, as bus_timing's (#117). The SH7604 manual says an
access's states grow when it contends with an instruction fetch (table 2.12's note, p. 32) and gives no rule for how
much: the console's run of this disc does (29-11-2026), and the native's rule (sh2.cpp, CACHE_CONTENTION_*) is
built from it. The formula is the header's (cache_timing_test.h).

The console's figure for a case is the range of its runs of the disc (CONSOLE_RUNS), each another layout of the same
kernels (#404): a figure moves with where the program lands and when it starts, on the console as on the native, so
no single run is the case's value. The native's figure must be within 1% of that range (#227's Done when) plus the
tick the console's own runs move by between layouts (CONSOLE_SPREAD_TICKS, measured, not bus_timing's two ticks). A
case with no console figure is printed as pending, a case in KNOWN as known, neither failed. --control flat expects
every access to cost 1.00, the native before #227 for a hit: every case whose console figure isn't 1.00 must then
fail, and the run exits 0 when they all did.

    py sdk/tests/cache_timing.py <repository's build of the sdk> [--emulator native|htmlsaturn|PATH] [--config INI]
        [--bios us|eur|jp|PATH] [--bios-dir DIR] [--keep <folder>] [--control flat] [--pad BYTES]

--pad links that many bytes of NOPs into the program, another layout of the same code (#404): the figures must hold
with it. A multiple of 1024 keeps every line in its cache entry (A9-A4) and only moves the start; another size moves
the kernels to other entries.

With --keep the disc stays in <folder>/build (cache_timing.cue), to burn or copy to the console's SAROO. The sdk, the
toolchain and the other settings come from the reference's CMakeCache.txt, so the project is built as the reference
was; CMAKE in the environment overrides its cmake.
"""

import argparse
import os
import re
import subprocess
import sys
import tempfile
import shutil
from fractions import Fraction
from pathlib import Path

import buildlog
import buildtree
import framecheck
import frt_perf


# #227's Done when: each figure within 1% of the console's.
TOLERANCE = Fraction(1, 100)
# The most a case's 2N - N moved between the console's runs, S2 aside (#404, con-r5 08-12-2026): one tick, in
# CACHED_L1, CACHED_S1, CACHED_S3 and ARRAY_L3. The same tick moves the native's between layouts. S2 moved 34 ticks
# between 0.1.0's disc and 0.2.0's, and its range already holds that.
CONSOLE_SPREAD_TICKS = 1
# The FRT's cycles a tick at phi/8.
FRT_CYCLES_PER_TICK = 8
# The flat control's expectation: 1.00 cycles an access, times 100.
FLAT_X100 = 100

# The console's runs of the disc, all on the master alone with CCR 01, the SAROO loading it. Each case's ticks below
# are in this order.
CONSOLE_RUNS = (
	"29-11-2026, cache_timing 0.1.0, no padding (#227)",
	"08-12-2026, cache_timing 0.2.0 from 904837ad, no padding (con-r5, F-404 cache)",
	"08-12-2026, cache_timing 0.2.0 from 904837ad, --pad 1024 (con-r5, H-404 cachepad1024)",
)

# The console's ticks for N and 2N by case name, one pair a run, as its pages showed them; the figure is the header's
# formula on them, so the pages' two decimals (truncated) are not what is compared. --pad 1024 moves the whole
# program by 0x400 bytes, and an entry is A9-A4 (SH7604 hardware manual 8.1, p. 213): the same entries, only another
# start. 0.1.0's disc is another program around the same kernels.
CONSOLE = {
	"CACHED_L0": ((530, 1037), (530, 1037), (530, 1037)),
	"CACHED_L1": ((912, 1805), (913, 1805), (913, 1805)),
	"CACHED_L2": ((1041, 2061), (1041, 2061), (1041, 2061)),
	"CACHED_L3": ((1425, 2829), (1425, 2829), (1425, 2829)),
	"CACHED_S0": ((1069, 2121), (1070, 2122), (1069, 2121)),
	"CACHED_S1": ((1073, 2124), (1074, 2124), (1074, 2125)),
	# //? 1.676 on 0.1.0's disc, 1.543 and 1.547 on 0.2.0's: its N run longer and its 2N run shorter, so S2's runs
	# aren't a steady rate at N = 256 on the console (#404, #446). The native's is steady (1.656 with both layouts).
	"CACHED_S2": ((1070, 2139), (1081, 2116), (1081, 2117)),
	"CACHED_S3": ((1459, 2893), (1459, 2893), (1459, 2892)),
	"ARRAY_L0": ((525, 1037), (525, 1037), (525, 1037)),
	"ARRAY_L1": ((909, 1805), (909, 1805), (909, 1805)),
	"ARRAY_L2": ((1037, 2061), (1037, 2061), (1037, 2061)),
	"ARRAY_L3": ((1421, 2829), (1422, 2829), (1421, 2829)),
}

# What the native doesn't model yet, each with why and where it is pending: printed as "known" with its error, not
# failed, and left out of the flat control.
KNOWN = {
}


def read_header(header):
	"""The CT_ defines of cache_timing_test.h as a dict, and the X-macro list of cases (name, area, kernel)."""
	text = header.read_text(encoding="utf-8", errors="replace")
	raw = {}
	cases = []
	in_cases = False
	in_assembler = False
	for line in text.splitlines():
		if re.match(r'#ifndef\s+__ASSEMBLER__', line):
			in_assembler = True
			continue
		if re.match(r'#endif', line):
			in_assembler = False
			continue
		if in_assembler:
			continue
		clean = re.sub(r'//.*', '', line)
		clean = re.sub(r'/\*.*?\*/', '', clean)
		if in_cases:
			match = re.match(r'\s*X\((\w+),\s*(\w+),\s*(\w+)\)\s*\\?\s*$', clean)
			if match:
				cases.append((match.group(1), match.group(2), match.group(3)))
				if not clean.rstrip().endswith('\\'):
					in_cases = False
			continue
		if re.match(r'#define\s+CT_CASES\(X\)', clean):
			in_cases = True
			continue
		match = re.match(r'#define\s+(CT_\w+)\s+(.*)', clean)
		if match and match.group(2).strip():
			raw[match.group(1)] = match.group(2).strip()

	entries = {"CT_CASE_COUNT": len(cases)}
	entries.update({f"CT_CASE_{case[0]}": k for k, case in enumerate(cases)})

	def resolve(name, depth=0):
		if depth > 32:
			raise ValueError(f"cycle in {name}")
		if name in entries:
			return entries[name]
		if name not in raw:
			raise ValueError(f"{name} not in {header}")
		value = re.sub(r'(?<=[0-9A-Fa-f])UL\b', '', raw[name])
		if value.startswith("(") and value.endswith(")"):
			inner = re.sub(r'CT_\w+', lambda m: str(resolve(m.group(0), depth + 1)), value[1:-1])
			return eval(inner, {"__builtins__": {}}, {})
		if value.startswith("0x") or value.startswith("0X"):
			return int(value, 16)
		if re.match(r'^\d+$', value):
			return int(value)
		if re.match(r'^CT_\w+$', value):
			return resolve(value, depth + 1)
		raise ValueError(f"cannot resolve {name} = {value}")

	for name in raw:
		entries[name] = resolve(name)
	return entries, cases


def per_access(h, kernel, n, n2):
	"""The header's formula: (ticks(2N) - ticks(N)) * 8 / N less the frame and the gaps' NOPs, over the accesses."""
	overhead = h["CT_FRAME_STATES"] + h["CT_ACCESSES"] * (kernel % h["CT_GAPS"]) * h["CT_NOP_STATES"]
	diff = (n2 - n) * FRT_CYCLES_PER_TICK - overhead * h["CT_ITERATIONS"]
	return Fraction(diff, h["CT_ITERATIONS"] * h["CT_ACCESSES"])


def console_range(h, kernel, runs):
	"""The lowest and highest of the console's figures for a case over its runs."""
	figures = [per_access(h, kernel, n, n2) for n, n2 in runs]
	return min(figures), max(figures)


def outside(v, lo, hi):
	"""How far v is outside [lo, hi] over the bound it passed (0 inside), for the printed error."""
	if v < lo:
		return (lo - v) / abs(lo)
	if v > hi:
		return (v - hi) / abs(hi)
	return Fraction(0)


def within(h, v, lo, hi):
	"""Whether v is within the console's range [lo, hi], each bound widened by the tolerance and the console's spread."""
	tick = Fraction(FRT_CYCLES_PER_TICK, h["CT_ITERATIONS"] * h["CT_ACCESSES"])
	spread = CONSOLE_SPREAD_TICKS * tick
	return lo - abs(lo) * TOLERANCE - spread <= v <= hi + abs(hi) * TOLERANCE + spread


def main():
	parser = argparse.ArgumentParser(description="The cache timing test (#227): cycles a cached access against the console's figures.")
	parser.add_argument("build", help="the repository's build of the sdk (its CMakeCache.txt)")
	parser.add_argument("--keep", metavar="FOLDER", help="build and run in this folder and keep it")
	parser.add_argument("--control", choices=["flat"],
		help="flat: every access costs 1.00; every case whose console figure is not 1.00 must FAIL")
	parser.add_argument("--pad", type=int, default=0, metavar="BYTES",
		help="bytes of NOPs linked into the program, another layout of it (#404)")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()
	keep = Path(args.keep).resolve() if args.keep else None
	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(f"cache_timing: {e}")
		return 2
	print(f"emulator: {run}")

	cache = Path(args.build).resolve() / "CMakeCache.txt"
	if not cache.is_file():
		print(f"not found: {cache}")
		return 1
	entries = frt_perf.read_cache(cache)
	for name in ("CMAKE_HOME_DIRECTORY", "CMAKE_TOOLCHAIN_FILE", "CMAKE_GENERATOR"):
		if not entries.get(name):
			print(f"FAIL: {name} not in CMakeCache.txt")
			return 1
	sdk = Path(entries["CMAKE_HOME_DIRECTORY"])
	project = sdk / "tests" / "cache_timing"
	header = project / "cache_timing_test.h"
	if not header.is_file():
		print(f"not found: {header}")
		return 1
	try:
		h, cases = read_header(header)
	except ValueError as e:
		print(f"FAIL: {e}")
		return 1

	cmake = os.environ.get("CMAKE") or entries.get("CMAKE_COMMAND") or "cmake"
	base = keep if keep else Path(tempfile.mkdtemp(prefix="janus-ctmg-"))
	base.mkdir(parents=True, exist_ok=True)
	try:
		configure = [cmake, "-S", str(project), "-B", str(base / "build"),
			"-G", entries["CMAKE_GENERATOR"],
			"--toolchain", entries["CMAKE_TOOLCHAIN_FILE"],
			f"-DSATURN_SDK={sdk.as_posix()}",
			"-DSATURN_BUILD_SAMPLES=OFF", "-DSATURN_BUILD_TESTS=OFF", f"-DCT_PADDING={args.pad}"]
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

		cue = base / "build" / "cache_timing.cue"
		if not cue.is_file():
			print(f"FAIL: {cue} was not built")
			return 1

		code, lines, stderr, record = frt_perf.run_case(run, cue, base, "main", [], h["CT_RECORD_OFFSET"],
			h["CT_RECORD_WORDS"])
		if code not in (0, 1):
			print(f"FAIL: {run.kind} on {cue.name} (exit {code})\n" + "\n".join(lines) + f"\n{stderr[-2000:]}")
			return 1
		if record is None:
			print("FAIL: no vdp2-vram.bin in the dump")
			return 1
		if record[h["CT_W_DONE"]] != h["CT_DONE"]:
			print(f"FAIL: the program never wrote its record (marker 0x{record[h['CT_W_DONE']]:08X})")
			return 1

		failed = []
		judged = []
		pending = []
		for k, (name, area, kernel) in enumerate(cases):
			at = h["CT_W_TICKS"] + h["CT_RUNS"] * k
			n, warm, n2, again = record[at:at + h["CT_RUNS"]]
			w = per_access(h, h[kernel], warm, n2)
			print(f"info: {name}: warm {float(w):.3f} (cold {n} N {warm} 2N {n2} again {again})")
			v = per_access(h, h[kernel], n, n2)
			if args.control == "flat":
				v = Fraction(FLAT_X100, 100)
			runs = CONSOLE.get(name)
			if runs is None:
				print(f"pending: {name}: measured {float(v):.2f} (ticks {n} {n2}): no console figure yet (#227)")
				pending.append(name)
				continue
			lo, hi = console_range(h, h[kernel], runs)
			console = f"{float(lo):.3f}" if lo == hi else f"{float(lo):.3f}-{float(hi):.3f}"
			if name in KNOWN:
				print(f"known: {name}: measured {float(v):.3f} (ticks {n} {n2}) console {console}: {KNOWN[name]}")
				continue
			if args.control == "flat" and lo == hi == 1:
				continue
			judged.append(name)
			ok = within(h, v, lo, hi)
			print(f"{'ok' if ok else 'FAIL'}: {name}: measured {float(v):.3f} (ticks {n} {n2}) console {console} "
				f"(2N - N {', '.join(str(b - a) for a, b in runs)}) outside {float(outside(v, lo, hi)) * 100:.2f}%")
			if not ok:
				failed.append(name)
		for o in range(h["CT_LOOPS"]):
			n, n2 = record[h["CT_W_LOOP"] + 2 * o:h["CT_W_LOOP"] + 2 * o + 2]
			print(f"info: flag loop at +{4 * o}: {(n2 - n) * FRT_CYCLES_PER_TICK / h['CT_ROUNDS']:.2f} cycles a round"
				f" (ticks {n} {n2})")
		print(f"info: CCR {record[h['CT_W_CCR']]:02x}")

		if args.control == "flat":
			print(f"control: {len(failed)} of {len(judged)} cases whose console figure isn't 1.00 failed, and they "
				"all must")
			return 0 if failed and len(failed) == len(judged) else 1
		if failed:
			print("FAILED: " + ", ".join(failed))
			return 1
		print("PASS" + (f" ({len(pending)} pending the console's run)" if pending else ""))
		return 0
	finally:
		if not keep:
			shutil.rmtree(base, ignore_errors=True)


if __name__ == "__main__":
	sys.exit(main())
