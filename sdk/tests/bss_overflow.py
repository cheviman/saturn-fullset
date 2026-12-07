#!/usr/bin/env python3
"""
Name:         bss_overflow.py
Description:  A program that runs past high work RAM's end doesn't link (#501): its .bss, or its cache-through
              partition loaded after .bss, which janus.x's ASSERT on ___end stops. One that fits links. The control
              is janus.x as it was before #501: the same two programs link there.
Version:      0.2.0
Created:      07-12-2026
Modified:     07-12-2026
Author:       Sebastian Toyos

Why it is built this way (#501): janus.x placed .bss at an explicit address and in no memory region, so ld never
checked it, and sh4zam's memory suite linked with .bss up to 06132840H. The reference is the SCU User's Manual's
memory map: high work RAM is 1 MB at 06000000H (third version, 1.2 "SCU Mapping", figure 1.3, p. 4), so it ends at
06100000H. sdk/tests/bss_overflow builds five programs with saturn_add_program, each one's target alone:

- fits, a 512 KB array in .bss: must link, its ___bss_end and ___end at or below the end;
- past, a 1 MB array in .bss: must not link, janus.x's ASSERT on ___end saying so;
- uncached, a 1 MB array in the cache-through partition (cpu/cache.h's __uncached): must not link, janus.x's
  ASSERT on ___end saying so;
- past_before_501 and uncached_before_501, the control: the same two with janus.x's check taken back (the project
  writes that script from janus.x and stops when the check isn't there once). They must link, and nm must
  show what the checks are for: past_before_501's ___bss_end past the end, uncached_before_501's ___end past it with
  its ___bss_end below, so the ASSERT is the only check that sees it.

    py sdk/tests/bss_overflow.py <repository's build of the sdk> [--keep <folder>]

The sdk, the toolchain and the generator come from the reference's CMakeCache.txt, as tls.py takes them.
"""

import argparse
import os
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

import buildlog
from sci_out import read_cache

# High work RAM's end: 1 MB at 06000000H (SCU User's Manual, third version, figure 1.3, p. 4).
HWRAM_END = 0x06000000 + 0x00100000
# The arrays' sizes, as tests/bss_overflow/CMakeLists.txt sets them.
FITS_SIZE = 0x80000
PAST_SIZE = 0x100000
# janus.x's ASSERT message, which both stops give.
ASSERT_MESSAGE = "janus.x: the program runs past high work RAM's end"


def nm_symbols(nm, elf):
	"""{name: (address, size or None)} of the .elf's symbols (nm -S)."""
	r = subprocess.run([nm, "-S", str(elf)], capture_output=True, text=True)
	symbols = {}
	for line in r.stdout.splitlines():
		f = line.split()
		if len(f) == 4:
			symbols[f[3]] = (int(f[0], 16), int(f[1], 16))
		elif len(f) == 3:
			symbols[f[2]] = (int(f[0], 16), None)
	return symbols


def main():
	parser = argparse.ArgumentParser(description="A program past high work RAM's end doesn't link (#501).")
	parser.add_argument("build", help="the repository's build of the sdk (its CMakeCache.txt)")
	parser.add_argument("--keep", metavar="FOLDER", help="build in this folder and keep it")
	args = parser.parse_args()

	cache = Path(args.build).resolve() / "CMakeCache.txt"
	if not cache.is_file():
		print(f"not found: {cache}")
		return 1
	entries = read_cache(cache)
	for name in ("CMAKE_HOME_DIRECTORY", "CMAKE_TOOLCHAIN_FILE", "CMAKE_GENERATOR", "SATURN_TOOLCHAIN"):
		if not entries.get(name):
			print(f"FAIL: {name} not in CMakeCache.txt")
			return 1
	sdk = Path(entries["CMAKE_HOME_DIRECTORY"])
	project = sdk / "tests" / "bss_overflow"
	nm = shutil.which("sh2eb-elf-nm", path=str(Path(entries["SATURN_TOOLCHAIN"]) / "bin"))
	if nm is None:
		print(f"FAIL: no sh2eb-elf-nm in {entries['SATURN_TOOLCHAIN']}/bin")
		return 1
	cmake = os.environ.get("CMAKE") or entries.get("CMAKE_COMMAND") or "cmake"

	keep = Path(args.keep).resolve() if args.keep else None
	base = keep if keep else Path(tempfile.mkdtemp(prefix="janus-bss-overflow-"))
	base.mkdir(parents=True, exist_ok=True)
	out = base / "build"
	try:
		configure = [cmake, "-S", str(project), "-B", str(out), "-G", entries["CMAKE_GENERATOR"],
			"--toolchain", entries["CMAKE_TOOLCHAIN_FILE"], f"-DSATURN_SDK={sdk.as_posix()}",
			"-DSATURN_BUILD_SAMPLES=OFF", "-DSATURN_BUILD_TESTS=OFF"]
		for name in ("CMAKE_MAKE_PROGRAM", "CMAKE_BUILD_TYPE", "SATURN_HOST_TOOLS", "SATURN_TOOLCHAIN", "LIBYAUL_IP_DIR"):
			if entries.get(name):
				configure.append(f"-D{name}={entries[name]}")
		linked = ["fits", "past_before_501", "uncached_before_501"]
		for cmd in (configure, [cmake, "--build", str(out), "--target"] + [f"bss_overflow_{n}_bin" for n in linked]):
			r = subprocess.run(cmd, capture_output=True, text=True)
			if r.returncode:
				print(buildlog.command_failure(cmd, r))
				return 1

		failed = False
		# 1. The two that must not link, each stopped by its own check. The .elf's target alone, so that nothing
		# else fails in the same build.
		for name, expected in (("past", (ASSERT_MESSAGE,)), ("uncached", (ASSERT_MESSAGE,))):
			cmd = [cmake, "--build", str(out), "--target", f"bss_overflow_{name}"]
			r = subprocess.run(cmd, capture_output=True, text=True)
			text = (r.stdout or "") + (r.stderr or "")
			said = [e for e in expected if e in text]
			if r.returncode != 0 and said:
				print(f"PASS {name}: the link stops: {said[0]!r}")
			else:
				failed = True
				print(f"FAIL {name}: exit {r.returncode}, ld said none of {expected}")
				print(text[-2000:])

		# 2. What linked, read back with nm.
		symbols = {n: nm_symbols(nm, out / f"bss_overflow_{n}.elf") for n in linked}
		for n in linked:
			for name in ("_bss_overflow_array", "___bss_end", "___end"):
				if name not in symbols[n]:
					print(f"FAIL {n}: no {name} in its .elf (nm)")
					return 1
		fits = symbols["fits"]
		if (fits["_bss_overflow_array"][1] == FITS_SIZE and fits["___bss_end"][0] <= HWRAM_END
				and fits["___end"][0] <= HWRAM_END):
			print(f"PASS fits: links, its {FITS_SIZE:#x}-byte array in .bss, ___bss_end {fits['___bss_end'][0]:#010x} "
				f"and ___end {fits['___end'][0]:#010x} at or below {HWRAM_END:#010x}")
		else:
			failed = True
			print(f"FAIL fits: array {fits['_bss_overflow_array']}, ___bss_end {fits['___bss_end'][0]:#010x}, "
				f"___end {fits['___end'][0]:#010x}")

		# 3. The control: the old rule links both, and each is past the end as the check it lacks would have said.
		past = symbols["past_before_501"]
		if past["_bss_overflow_array"][1] == PAST_SIZE and past["___bss_end"][0] > HWRAM_END:
			print(f"PASS control past_before_501: links, ___bss_end {past['___bss_end'][0]:#010x} past {HWRAM_END:#010x}")
		else:
			failed = True
			print(f"FAIL control past_before_501: array {past['_bss_overflow_array']}, ___bss_end {past['___bss_end'][0]:#010x}")
		unc = symbols["uncached_before_501"]
		if (unc["_bss_overflow_array"][1] == PAST_SIZE and unc["___bss_end"][0] <= HWRAM_END
				and unc["___end"][0] > HWRAM_END):
			print(f"PASS control uncached_before_501: links, ___bss_end {unc['___bss_end'][0]:#010x} in high work RAM "
				f"and ___end {unc['___end'][0]:#010x} past it")
		else:
			failed = True
			print(f"FAIL control uncached_before_501: array {unc['_bss_overflow_array']}, ___bss_end "
				f"{unc['___bss_end'][0]:#010x}, ___end {unc['___end'][0]:#010x}")
		if failed:
			return 1
		print("bss_overflow: a program past high work RAM's end doesn't link, and links with janus.x before #501")
		return 0
	finally:
		if not keep:
			shutil.rmtree(base, ignore_errors=True)


if __name__ == "__main__":
	sys.exit(main())
