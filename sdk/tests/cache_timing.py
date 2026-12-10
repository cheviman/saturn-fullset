#!/usr/bin/env python3
"""
Name:         cache_timing.py
Description:  Builds sdk/tests/cache_timing and runs its disc on the emulator (#227): loads and stores that hit the
              SH-2's cache at 0 to 3 NOPs apart, and loads from the data array, each case's cycles an access checked
              against the console's figure.
Version:      0.3.1
Created:      29-11-2026
Modified:     09-12-2026 (0.3.1: the tree's Janus, buildtree.janus_args, #622)
Author:       Sebastian Toyos

Why it is built this way (#227): the reference is the console, as bus_timing's (#117). The SH7604 manual says an
access's states grow when it contends with an instruction fetch (table 2.12's note, p. 32) and gives no rule for how
much: the console's run of this disc does (29-11-2026), and the native's rule (sh2.cpp, CACHE_CONTENTION_*) is
built from it. The formula is the header's (cache_timing_test.h). Each figure is checked within 1% plus a tick each
way (bus_timing's tolerance); a case with no console figure is printed as pending, a case in KNOWN as known, neither
failed. --control flat expects every access to cost 1.00, the native before #227 for a hit: every case whose console
figure isn't 1.00 must then fail, and the run exits 0 when they all did.

    py sdk/tests/cache_timing.py <repository's build of the sdk> [--emulator native|htmlsaturn|PATH] [--config INI]
        [--bios us|eur|jp|PATH] [--bios-dir DIR] [--keep <folder>] [--control flat] [--pad BYTES]

--pad links that many bytes of NOPs into the program, another layout of the same code (#404): the figures must hold
with it, and the console's with the same disc say how far its own move.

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


# bus_timing's: 1% (#117) and a tick each way of a case's resolution.
TOLERANCE = Fraction(1, 100)
TICKS_EACH_WAY = 2
# The FRT's cycles a tick at phi/8.
FRT_CYCLES_PER_TICK = 8
# The flat control's expectation: 1.00 cycles an access, times 100.
FLAT_X100 = 100

# The console's ticks for N and 2N by case name, as its page showed them (29-11-2026, the master alone, CCR 01, #227);
# the figure is the header's formula on them, so the page's two decimals (truncated) are not what is compared.
CONSOLE = {
	"CACHED_L0": (530, 1037),
	"CACHED_L1": (912, 1805),
	"CACHED_L2": (1041, 2061),
	"CACHED_L3": (1425, 2829),
	"CACHED_S0": (1069, 2121),
	"CACHED_S1": (1073, 2124),
	"CACHED_S2": (1070, 2139),
	"CACHED_S3": (1459, 2893),
	"ARRAY_L0": (525, 1037),
	"ARRAY_L1": (909, 1805),
	"ARRAY_L2": (1037, 2061),
	"ARRAY_L3": (1421, 2829),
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


def within(h, v, e):
	"""Whether v is within the tolerance of e plus a tick each way."""
	tick = Fraction(FRT_CYCLES_PER_TICK, h["CT_ITERATIONS"] * h["CT_ACCESSES"])
	return abs(v - e) <= abs(e) * TOLERANCE + TICKS_EACH_WAY * tick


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
			n = record[h["CT_W_TICKS"] + 2 * k]
			n2 = record[h["CT_W_TICKS"] + 2 * k + 1]
			v = per_access(h, h[kernel], n, n2)
			if args.control == "flat":
				v = Fraction(FLAT_X100, 100)
			ticks = CONSOLE.get(name)
			if ticks is None:
				print(f"pending: {name}: measured {float(v):.2f} (ticks {n} {n2}): no console figure yet (#227)")
				pending.append(name)
				continue
			e = per_access(h, h[kernel], *ticks)
			if name in KNOWN:
				print(f"known: {name}: measured {float(v):.2f} (ticks {n} {n2}) console {float(e):.2f}: {KNOWN[name]}")
				continue
			if args.control == "flat" and e == 1:
				continue
			judged.append(name)
			ok = within(h, v, e)
			print(f"{'ok' if ok else 'FAIL'}: {name}: measured {float(v):.3f} (ticks {n} {n2}) console {float(e):.3f} "
				f"(ticks {ticks[0]} {ticks[1]}) error {float(abs(v - e) / abs(e)) * 100:.2f}%")
			if not ok:
				failed.append(name)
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
