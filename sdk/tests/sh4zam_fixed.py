#!/usr/bin/env python3
"""
Name:         sh4zam_fixed.py
Description:  The sh4zam fork's fixed-point API (shz_fixed.h, #96) against cglm on float, on the native emulator and
              on the PC: each call within the tolerance its line in the header states, and the same numbers on both;
              with a control whose numbers are five steps off, which must fail. Then what the calls take against the
              float API on libgcc's soft float, by Janus's clock.
Version:      0.1.0
Created:      24-12-2026
Modified:     24-12-2026
Author:       Sebastian Toyos

Why it is built this way: a fixed-point call has no float to compare word for word, so the fork's shz_fixed_test.c
measures how far each is from cglm's and holds it to the number written beside its prototype. The PC runs the same
source over the same gamemath (sdk/host, GCC or clang), and its sum of every number a call gave must be the Saturn's:
that ties the million rounds the PC can do (--rounds) to the thirty two the Saturn does. The control proves the bound
is looked at: with every number five steps off, each call whose tolerance is under 5 must be out of it.

The PC's half needs GCC or clang, as host.py's does (sdk/host); CC, or --cc, names it. The benchmark is the native's
clock: the console's figures are not measured. //?

    py sdk/tests/sh4zam_fixed.py <reference> --sh4zam DIR --libgimbal DIR --cglm DIR [--cc gcc] [--rounds N]
        [--no-bench] [--keep FOLDER] [--emulator native|PATH] [--config INI] [--bios us|eur|jp|PATH] [--bios-dir DIR]
"""

import argparse
import os
import re
import shutil
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

import buildtree
import framecheck
from libgimbal import VERDICT_LINE, build, run_disc
from sci_out import read_cache

# The caps; the runs stop on their last line, at frame 4933 the slowest (the control, 24-12-2026).
FRAMES = 8000
HOST_ROUNDS = 1000000
PASS, FAIL = VERDICT_LINE.format("PASS"), VERDICT_LINE.format("FAIL")
BENCH_END = "bench end"
CONTROL_STEPS = 5
# The two sides of the benchmark must have worked out the same: the slerp's and the unit vectors' errors are the
# largest, and a product of numbers up to 2.0 is within a few steps.
BENCH_STEPS = 64

LINE = re.compile(r"^fx (\w+) (\d+) (\d+) (\d+) ([0-9A-F]{8})\s*$", re.M)
PROTOTYPE = re.compile(r"^//! \[(\d+)\][^\n]*\n(?://![^\n]*\n)*[^\n(]*?\bshz_fx_(\w+)\(", re.M)


def lines_of(text):
	"""{name: (tolerance, numbers, worst in hundredths, sum)} of a run's report."""
	return {m[1]: (int(m[2]), int(m[3]), int(m[4]), m[5]) for m in LINE.finditer(text)}


def out_of_bounds(lines):
	return [name for name, (tolerance, _, worst, _) in lines.items() if worst > tolerance * 100]


def main():
	parser = argparse.ArgumentParser(description="sh4zam's fixed-point API against cglm, on the Saturn and the PC (#96).")
	parser.add_argument("reference", help="the reference build of the sdk (its CMakeCache.txt)")
	parser.add_argument("--sh4zam", metavar="DIR", required=True, help="the sh4zam fork's checkout (branch saturn)")
	parser.add_argument("--libgimbal", metavar="DIR", required=True, help="the libGimbal fork's checkout (#95)")
	parser.add_argument("--cglm", metavar="DIR", required=True, help="cglm's checkout at sh4zam's pinned commit")
	parser.add_argument("--cc", default=os.environ.get("CC"), help="GCC or clang for the PC's half (default: CC, else the first of gcc and clang)")
	parser.add_argument("--rounds", type=int, default=HOST_ROUNDS, help="the rounds a call of the PC's long run")
	parser.add_argument("--no-bench", action="store_true", help="leave the benchmark out")
	parser.add_argument("--keep", metavar="FOLDER", help="run in this folder and keep it")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()
	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(f"sh4zam_fixed.py: {e}")
		return 2
	print(f"emulator: {run}")
	if run.kind != "native":
		print("sh4zam_fixed.py: --sci-out is the native emulator's (chevoz_headless, #149)")
		return 2
	cc = args.cc or next((c for c in ("gcc", "clang") if shutil.which(c)), None)
	if not cc or not shutil.which(cc):
		print("FAIL: no GCC or clang for the PC's half (--cc)")
		return 1

	base = Path(args.keep).resolve() if args.keep else Path(tempfile.mkdtemp(prefix="janus-sh4zam-fixed-"))
	base.mkdir(parents=True, exist_ok=True)
	try:
		return check(args, run, cc, base)
	finally:
		if not args.keep:
			shutil.rmtree(base, ignore_errors=True)


def check(args, run, cc, base):
	cache = Path(args.reference).resolve() / "CMakeCache.txt"
	if not cache.is_file():
		print(f"not found: {cache}")
		return 1
	entries = read_cache(cache)
	for name in ("CMAKE_HOME_DIRECTORY", "CMAKE_TOOLCHAIN_FILE", "CMAKE_GENERATOR", "SATURN_HOST_TOOLS"):
		if not entries.get(name):
			print(f"FAIL: {name} not in CMakeCache.txt")
			return 1
	cmake = os.environ.get("CMAKE") or entries.get("CMAKE_COMMAND") or "cmake"
	header = Path(args.sh4zam).resolve() / "include" / "sh4zam" / "shz_fixed.h"
	if not header.is_file():
		print(f"FAIL: {header} is missing (not the fork's saturn branch with #96's fixed-point API?)")
		return 1
	stated = {name: int(tolerance) for tolerance, name in PROTOTYPE.findall(header.read_text(encoding="utf-8"))}

	# 1. The PC's program and the discs, from the project sh4zam.py builds.
	project = Path(__file__).resolve().parent / "sh4zam"
	dirs = [f"-D{name}={Path(value).resolve().as_posix()}" for name, value in
		(("SH4ZAM_DIR", args.sh4zam), ("LIBGIMBAL_DIR", args.libgimbal), ("CGLM_DIR", args.cglm))]
	make = [f"-DCMAKE_MAKE_PROGRAM={entries['CMAKE_MAKE_PROGRAM']}"] if entries.get("CMAKE_MAKE_PROGRAM") else []
	cxx = {"gcc": "g++", "clang": "clang++"}.get(Path(cc).stem)
	host, saturn = base / "host", base / "saturn"
	# libGimbal passes its threads' own timespec to clock_gettime, which GCC 14 and up refuses on Windows.
	host_defines = [f"-DCMAKE_C_COMPILER={cc}", "-DSH4ZAM_FIXED_HOST=ON", "-DCMAKE_BUILD_TYPE=Release",
		"-DCMAKE_C_FLAGS=-Wno-incompatible-pointer-types", f"-DSATURN_HOST_TOOLS={entries['SATURN_HOST_TOOLS']}"]
	if cxx:
		host_defines.append(f"-DCMAKE_CXX_COMPILER={cxx}")
	defines = [f"-DSATURN_SDK={entries.get('SATURN_SDK') or entries['CMAKE_HOME_DIRECTORY']}",
		"-DSATURN_BUILD_SAMPLES=OFF", "-DSATURN_BUILD_TESTS=OFF"]
	for name in ("CMAKE_BUILD_TYPE", "SATURN_HOST_TOOLS", "SATURN_TOOLCHAIN", "LIBYAUL_IP_DIR"):
		if entries.get(name):
			defines.append(f"-D{name}={entries[name]}")
	defines += buildtree.janus_args(entries["CMAKE_CACHEFILE_DIR"], defines)
	discs = {"Sh4zamFixedTests": PASS, "Sh4zamFixedControl": FAIL}
	if not args.no_bench:
		discs["Sh4zamFixedBench"] = BENCH_END
	if not build(cmake, ([cmake, "-S", str(project), "-B", str(host), "-G", entries["CMAKE_GENERATOR"]] + make + dirs + host_defines,
			[cmake, "--build", str(host), "--target", "Sh4zamFixedTests"],
			[cmake, "-S", str(project), "-B", str(saturn), "-G", entries["CMAKE_GENERATOR"], "--toolchain",
				entries["CMAKE_TOOLCHAIN_FILE"]] + make + dirs + defines,
			[cmake, "--build", str(saturn), "--target"] + [f"{d}_disc" for d in discs])):
		return 1

	# 2. The PC, for the Saturn's rounds and for many; the discs together.
	exe = host / "sh4zam" / "test" / ("Sh4zamFixedTests.exe" if os.name == "nt" else "Sh4zamFixedTests")
	texts, failed = {}, False
	for name, rounds in (("PC", []), ("PC, long", [str(args.rounds)])):
		r = subprocess.run([str(exe)] + rounds, capture_output=True, timeout=1800)
		texts[name] = r.stdout.decode("latin-1")
		if r.returncode != 0 or PASS not in texts[name]:
			failed = True
			print(f"FAIL {name}: exit {r.returncode}, out of tolerance: {out_of_bounds(lines_of(texts[name]))}")
	with ThreadPoolExecutor(max_workers=len(discs)) as pool:
		runs = {d: pool.submit(run_disc, run, d, saturn / "sh4zam" / "test" / f"{d}.cue", FRAMES, base, until)
			for d, until in discs.items()}
	for d, future in runs.items():
		bad, report, texts[d] = future.result()
		failed |= bad
		print(report)
	if failed:
		return 1

	# 3. Every call of the header has its line, with the header's tolerance, and is within it on both.
	pc, long_run, sat = (lines_of(texts[n]) for n in ("PC", "PC, long", "Sh4zamFixedTests"))
	for name, lines in (("PC", pc), ("PC, long", long_run), ("Saturn", sat)):
		wrong = sorted(n for n in stated.keys() | lines.keys() if n not in lines or stated.get(n) != lines[n][0])
		out = out_of_bounds(lines)
		if wrong or out or not lines:
			failed = True
			print(f"FAIL {name}: calls without a line or with another tolerance than the header's {wrong}; out of tolerance {out}")
	if PASS not in texts["Sh4zamFixedTests"]:
		failed = True
		print("FAIL Saturn: its suite didn't pass")
	differ = sorted(n for n in pc if pc[n][1:2] + pc[n][3:] != sat.get(n, (0, 0, 0, ""))[1:2] + sat.get(n, (0, 0, 0, ""))[3:])
	if differ:
		failed = True
		print(f"FAIL: the Saturn's numbers aren't the PC's in {differ}")
	if not failed:
		exact = sum(1 for t in stated.values() if t == 0)
		print(f"PASS: {len(stated)} calls within their tolerance ({exact} exact), {sum(l[1] for l in sat.values())} numbers "
			f"the same on the Saturn and the PC, {sum(l[1] for l in long_run.values())} more on the PC")

	# 4. The control: five steps off, so each call that promises less must be out, and the suite fail.
	control = lines_of(texts["Sh4zamFixedControl"])
	missed = sorted(n for n, t in stated.items() if t < CONTROL_STEPS - 1 and n not in out_of_bounds(control))
	if missed or not control or FAIL not in texts["Sh4zamFixedControl"]:
		failed = True
		print(f"FAIL control: {CONTROL_STEPS} steps off, and within tolerance: {missed}")
	else:
		print(f"PASS control: {CONTROL_STEPS} steps off, {len(out_of_bounds(control))} calls are out of tolerance and the suite fails")

	# 5. The benchmark.
	if not args.no_bench:
		text = texts["Sh4zamFixedBench"]
		times = re.findall(r"^bench (\w+) (\d+) (\d+)\s*$", text, re.M)
		off = {n: int(w) for n, w in re.findall(r"^check (\w+) (\d+)\s*$", text, re.M)}
		far = {n: w for n, w in off.items() if w > BENCH_STEPS}
		if BENCH_END not in text or len(times) < 2 or far:
			failed = True
			print(f"FAIL benchmark: {len(times)} lines; the two sides differ by over {BENCH_STEPS} steps in {far}")
		else:
			print("microseconds a call, the native's clock: fixed, float (soft), times")
			for name, fixed, floats in times:
				if name != "loop":
					print(f"  {name:32} {int(fixed) / 100:9.2f} {int(floats) / 100:9.2f} {int(floats) / max(1, int(fixed)):6.1f}")
	return 1 if failed else 0


if __name__ == "__main__":
	sys.exit(main())
