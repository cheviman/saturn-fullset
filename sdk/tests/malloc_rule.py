#!/usr/bin/env python3
"""
Name:         malloc_rule.py
Description:  Builds sdk/tests/malloc_rule and runs its discs on the native emulator (#1202): malloc, calloc, realloc
              and free under a rule over high work RAM, low work RAM and the RAM cartridge, with the 4 MB cartridge,
              with none, and with low work RAM taken by the master's stack; the control sets no rule and must fail.
Version:      0.1.0
Created:      29-12-2026
Modified:     29-12-2026
Author:       Sebastian Toyos

The reference is external: the memory of a block is told by the map's ranges (scu/map.h), and what each size must land
in is what main.c's rule says, written here apart. A memory is 1 high work RAM, 2 low work RAM, 3 the cartridge, 0 no
block; a fill's runs are the memories one after another, a nibble each.

    py sdk/tests/malloc_rule.py <repository's build of the sdk> [--emulator native|htmlsaturn|PATH] [--config INI]
        [--bios us|eur|jp|PATH] [--bios-dir DIR] [--keep <folder>] [--control norule]

The sdk, the toolchain and the other settings come from the reference's CMakeCache.txt, as lwram.py's do.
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


VDP2_VRAM_SIZE = 0x80000
# A disc's program starts near frame 855 (#832); the fills of 6 MB take some frames more.
FRAMES = 2400

# The cartridge's DRAM at its cached address (dram-cart.h's map: the 4 MB one's first byte at 02400000).
CART_FIRST = 0x02400000
CART_END = 0x02800000

# Low work RAM's and the cartridge's words with everything where the rule says (4 MB cartridge). None: any value
# the check of its own judges.
WITH_CART = {
	"cart_size": 0x400000, "lwram_present": 1,
	"before_init_memory": 2,
	"at_4095": 1, "at_4096": 2, "at_65535": 2, "at_65536": 3, "at_200000": 2, "memalign_big": 1, "edges_same": 7,
	"small_runs": 0x123, "small_bad": 0, "small_full": 1, "small_same": 7,
	"middle_runs": 0x213, "middle_bad": 0, "middle_full": 1, "middle_same": 7,
	"big_runs": 0x321, "big_bad": 0, "big_full": 1, "big_same": 7,
	"only_runs": 0x2, "only_bad": 0, "only_same": 7,
	"calloc_memory": 2, "calloc_nonzero": 0,
	"cross_path": 0x1231, "cross_bad": 0, "cross_null": 2, "cross_zero": 1, "cross_same": 7,
	"own_full_from": 1, "own_full_to": 2, "own_full_bad": 0, "own_full_same": 7,
	"full_shrink_kept": 1, "full_grow_null": 1, "full_bad": 0, "full_same": 7,
	"direct_bad": 0, "direct_same": 7,
	"cached_moved_to_freed": 1, "cached_stale": 0, "cached_bad": 0, "cached_same": 7,
	"list_hwram": 1, "list_lwram": 3,
}
# No cartridge: its place in every list is passed over.
NO_CART = dict(WITH_CART, cart_size=0, at_65536=2, small_runs=0x12, middle_runs=0x21, big_runs=0x21,
	cross_path=0x1221, cached_moved_to_freed=0, cached_address=0)
# Low work RAM under the master's stack: no heap there.
NO_LWRAM = dict(WITH_CART, lwram_present=0, before_init_memory=1, at_4096=1, at_65535=1, at_200000=0,
	small_runs=0x13, middle_runs=0x13, big_runs=0x31, only_runs=0, calloc_memory=1, cross_path=0x1131, cross_null=1,
	own_full_to=3, list_hwram=4, list_lwram=0)

# What the control, with no rule, must get wrong: every block in high work RAM.
CONTROL_FAILS = {"before_init_memory", "at_4096", "at_65535", "at_65536", "at_200000", "small_runs", "small_full",
	"middle_runs", "middle_full", "big_runs", "big_full", "only_runs", "calloc_memory", "cross_path", "cross_null",
	"own_full_to", "cached_address", "list_hwram", "list_lwram"}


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


def read_record(header):
	"""(offset, done, the words' names) from malloc_rule_test.h."""
	text = header.read_text(encoding="utf-8", errors="replace")
	offset = int(re.search(r"#define\s+MALLOC_RULE_RECORD_OFFSET\s+(0x[0-9A-Fa-f]+)", text).group(1), 16)
	done = int(re.search(r"#define\s+MALLOC_RULE_DONE\s+(0x[0-9A-Fa-f]+)", text).group(1), 16)
	words = text[text.index("#define MALLOC_RULE_WORDS"):text.index("#endif")]
	names = re.findall(r"\bX\((\w+)\)", words.split("\n", 1)[1])
	return offset, done, names


def judge(words, expected, done):
	"""[(name, passed, detail)] for a record against what it must say."""
	checks = []
	for name, value in words.items():
		if name in ("small_count", "middle_count", "big_count", "only_count"):
			continue
		if name == "cached_address" and name not in expected:
			checks.append((name, CART_FIRST <= value < CART_END, f"0x{value:08X}"))
		elif name == "done":
			checks.append((name, value == done, f"0x{value:08X}"))
		else:
			checks.append((name, value == expected[name], f"0x{value:X} (want 0x{expected[name]:X})"))
	return checks


def main():
	parser = argparse.ArgumentParser(description="The malloc rule's test (#1202): where every block lands.")
	parser.add_argument("build", help="the repository's build of the sdk (its CMakeCache.txt)")
	parser.add_argument("--keep", metavar="FOLDER", help="build and run in this folder and keep it")
	parser.add_argument("--control", choices=["norule"],
		help="norule: the same program with no rule; the checks of where blocks land must FAIL")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()
	keep = Path(args.keep).resolve() if args.keep else None
	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(f"malloc_rule: {e}")
		return 2
	print(f"emulator: {run}")

	cache = Path(args.build).resolve() / "CMakeCache.txt"
	if not cache.is_file():
		print(f"not found: {cache}")
		return 1
	entries = read_cache(cache)
	for name in ("CMAKE_HOME_DIRECTORY", "CMAKE_TOOLCHAIN_FILE", "CMAKE_GENERATOR"):
		if not entries.get(name):
			print(f"FAIL: {name} not in CMakeCache.txt")
			return 1
	sdk = Path(entries["CMAKE_HOME_DIRECTORY"])
	project = sdk / "tests" / "malloc_rule"
	offset, done, names = read_record(project / "malloc_rule_test.h")
	cmake = os.environ.get("CMAKE") or entries.get("CMAKE_COMMAND") or "cmake"

	base = keep if keep else Path(tempfile.mkdtemp(prefix="janus-malloc-rule-"))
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
		configure += buildtree.janus_args(entries["CMAKE_CACHEFILE_DIR"], configure)
		for cmd in (configure, [cmake, "--build", str(base / "build")]):
			r = subprocess.run(cmd, capture_output=True, text=True)
			if r.returncode:
				print(buildlog.command_failure(cmd, r))
				return 1

		def run_case(disc, name, cart):
			"""The record of one run of disc with that cartridge, or None after saying what failed."""
			cue = base / "build" / f"{disc}.cue"
			out = base / f"run-{name}"
			out.mkdir(parents=True, exist_ok=True)
			code, lines, stderr = framecheck.run_emulator(run, cue, FRAMES, out / "frame.png", None, out / "dump",
				extra_args=["--cart", cart])
			dump = out / "dump" / "vdp2-vram.bin"
			if code not in (0, 1) or not dump.is_file() or dump.stat().st_size != VDP2_VRAM_SIZE:
				print(f"FAIL: {run.kind} on {cue.name} (exit {code})\n" + "\n".join(lines) + f"\n{stderr[-2000:]}")
				return None
			data = dump.read_bytes()[offset:offset + len(names) * 4]
			return {n: int.from_bytes(data[i * 4:(i + 1) * 4], "big") for i, n in enumerate(names)}

		def report(name, words, expected):
			checks = judge(words, expected, done)
			failed = {n for n, passed, _ in checks if not passed}
			for n, passed, detail in checks:
				print(f"{'PASS' if passed else 'FAIL'} {name}.{n}: {detail}")
			print(f"{name}: blocks of the fills {words['small_count']}, {words['middle_count']}, "
				f"{words['big_count']}, {words['only_count']}; {len(checks) - len(failed)} of {len(checks)} passed")
			return failed

		if args.control:
			words = run_case("malloc_rule_control", "control", "ram-4m")
			if words is None:
				return 1
			failed = report("control", words, WITH_CART)
			if words["done"] == done and CONTROL_FAILS <= failed:
				print(f"control norule: failed as it must, {len(failed)} checks ({', '.join(sorted(failed))})")
				return 0
			print(f"control norule: did not fail: {', '.join(sorted(CONTROL_FAILS - failed))}")
			return 1

		total = set()
		for disc, name, cart, expected in (("malloc_rule", "cart", "ram-4m", WITH_CART),
				("malloc_rule", "nocart", "none", NO_CART),
				("malloc_rule_no_lwram", "nolwram", "ram-4m", NO_LWRAM)):
			words = run_case(disc, name, cart)
			if words is None:
				return 1
			total |= {f"{name}.{n}" for n in report(name, words, expected)}
		if total:
			print(f"malloc_rule: FAILED: {', '.join(sorted(total))}")
			return 1
		print("malloc_rule: passed")
		return 0
	finally:
		if not keep:
			shutil.rmtree(base, ignore_errors=True)


if __name__ == "__main__":
	sys.exit(main())
