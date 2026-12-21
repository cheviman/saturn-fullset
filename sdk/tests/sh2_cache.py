#!/usr/bin/env python3
"""
Name:         sh2_cache.py
Description:  Builds sdk/tests/sh2_cache and runs its disc on the emulator (#237, #242, #243, #946): in each case
              the slave reads X through its cache, the master changes X, and the slave reads it again after the
              case's step; then the slave reads its cache's four ways with cpu_cache_data_way_read. This script checks
              each case's two reads, and each way's entry 0, against what the console must give.
Version:      0.5.0
Created:      27-11-2026
Modified:     21-12-2026 (0.5.0: the purges with a cache-through address, #946),
              16-12-2026 (0.4.4: frames counted from power on with the console drive's boot, #832),
              09-12-2026 (0.4.3: the tree's Janus, buildtree.janus_args, #622)
Author:       Sebastian Toyos

Why it is built this way (#237): the reference is the SH7604 hardware manual, not what an emulator gives: the cache
doesn't see the other CPU's writes (p.219), an associative purge clears one 16-byte line (8.4.7, p.224) and the
cache-through partition reaches memory (p.216), so each case's second read is old or new by the manual
(sh2_cache_test.h). The case that tells the two area purges apart, an area that starts 8 bytes into the line before
X's, gives the old value with libyaul's count (AREA_OLD, kept in the disc as the control) and the new one with
Janus's (AREA_PURGE).

LINE_THROUGH and AREA_THROUGH (#946) purge by a cache-through address: the new value, as LINE's and AREA_PURGE's.
Before the fix the purges wrote to the cache's address array and both gave the old one.

The cases whose old value needs the cache to hold X's line (NONE, OFF_NEXT and AREA_OLD) are judged only when the
record shows it did (NONE old and THROUGH new) and are open otherwise: htmlsaturn caches instruction fetches only, so
there these three are open and the difference between the counts doesn't show; the native's cache holds data since
#116. The run exits 0 when no judged case failed, and says which are open.

The CCR cases (#242): OFF_NEXT, OFF_NOPS and OFF_READ clear CCR's CE and read X on the next instruction, after NOPs,
or after a read-back of CCR; ON_NEXT sets CE and reads X on the next instruction. They were probes in 0.2.0, and their
wants are what the console gave (SAROO, 28-11-2026): the CCR write isn't in effect for the next load either way.

The way read (#243, sh2_cache_test.h): after a purge the slave calls four functions a way's size apart, which load
four lines into entry 0, and reads the four ways in the order 1, 2, 3, 0 with cpu_cache_data_way_read, each a way
other than the one selected before it. After a purge the ways are replaced in the order 3, 2, 1, 0 (SH7604 hardware
manual 8.4.5, p.222), so way w must hold line 3 - w, valid. It is open when no way holds any of the lines: an emulator
with no address array (the native has it since #116; #311). The probe, W1/W0 written and entry 0 read on the next instruction with no read-back, is
printed and not judged.

--control changed runs sh2_cache_control, whose master writes the old value again as its change: every case that
must give the new value gives the old one, and the run exits 0 when they all failed; its way read loads one line
fewer, so it must not pass either (open on the native).

The test runs as the frame checks run (framecheck.py): the emulator and the BIOS come from sdk/tests/emulator.ini,
and --emulator, --config, --bios and --bios-dir override it.

    py sdk/tests/sh2_cache.py <repository's build of the sdk> [--emulator native|htmlsaturn|PATH] [--config INI]
        [--bios us|eur|jp|PATH] [--bios-dir DIR] [--keep <folder>] [--control changed]

With --keep the discs stay in <folder>/build (sh2_cache.cue and sh2_cache_control.cue), to burn or copy to the
console's SAROO. The sdk, the toolchain and the other settings come from the reference's CMakeCache.txt, so the
project is built as the reference was. The cmake to run is the one that configured the reference (its
CMAKE_COMMAND); CMAKE in the environment overrides it.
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
from frt_perf import read_cache


# 512 KB, the size of vdp2-vram.bin in the dump.
VDP2_VRAM_SIZE = 0x80000

# The program has run by then: SDK discs start their program near frame 855, after the BIOS.
FRAMES = 1380

# The cases, in sh2_cache_test.h's order, by the names of its SH2_CACHE_<case> defines.
CASES = ["NONE", "LINE", "THROUGH", "OFF_NEXT", "OFF_NOPS", "OFF_READ", "OFF", "ON_NEXT", "AREA_OLD",
	"AREA_PURGE", "LINE_THROUGH", "AREA_THROUGH"]


def read_header(header, prefix="SH2_CACHE_"):
	"""The defines of sh2_cache_test.h that start with prefix, as a dict of ints, resolving names recursively.
	Raises ValueError naming what is missing."""
	text = header.read_text(encoding="utf-8", errors="replace")
	raw = {}
	for line in text.splitlines():
		line = re.sub(r'//.*', '', line)
		line = re.sub(r'/\*.*?\*/', '', line)
		match = re.match(rf'#define\s+({prefix}\w+)\s+(.*)', line)
		if match and match.group(2).strip():
			raw[match.group(1)] = match.group(2).strip()

	def resolve(name, depth=0):
		if depth > 32:
			raise ValueError(f"cycle in {name}")
		if name not in raw:
			raise ValueError(f"{name} not in {header}")
		value = re.sub(r'(?<=[0-9A-Fa-f])UL\b', '', raw[name])
		value = re.sub(rf'{prefix}\w+', lambda m: str(resolve(m.group(0), depth + 1)), value)
		# Only numbers, parentheses and arithmetic reach eval, with no builtins: the header's own expressions.
		if not re.fullmatch(r'[0-9A-Fa-fxX()+\-*/ ]+', value):
			raise ValueError(f"cannot resolve {name} = {raw[name]}")
		return int(eval(value.replace("/", "//"), {"__builtins__": {}}, {}))

	return {name: resolve(name) for name in raw}


def run_disc(run, cue, base, name, offset, record_words):
	"""Runs the disc once: (code, stdout lines, stderr, the record, or None when the dump has no VDP2 VRAM)."""
	out = base / f"run-{name}"
	out.mkdir(parents=True, exist_ok=True)
	code, lines, stderr = framecheck.run_emulator(run, cue, FRAMES, out / "frame.png", None, out / "dump")
	dump_path = out / "dump" / "vdp2-vram.bin"
	if not dump_path.is_file():
		return code, lines, stderr, None
	dump = dump_path.read_bytes()
	if len(dump) != VDP2_VRAM_SIZE:
		return code, lines, stderr, None
	record = dump[offset:offset + record_words * 4]
	return code, lines, stderr, [int.from_bytes(record[i * 4:(i + 1) * 4], "big") for i in range(record_words)]


def judge(h, record):
	"""Each case's (name, first, second, wants, verdict): 'ok', 'FAIL' or 'open'; and whether the cache held X's
	line by the record (NONE's second read old and THROUGH's new), worked out here from the reads, not taken from
	the disc's own word."""
	old = h["SH2_CACHE_OLD"]
	new = h["SH2_CACHE_NEW"]
	w_first = h["SH2_CACHE_W_FIRST"]

	def reads(case):
		n = h[f"SH2_CACHE_{case}"]
		return record[w_first + 2 * n], record[w_first + 2 * n + 1]

	held = reads("NONE")[1] == old and reads("THROUGH")[1] == new
	rows = []
	for case in CASES:
		first, second = reads(case)
		wants = h[f"SH2_CACHE_{case}_WANTS"]
		if first != old:
			verdict = "FAIL"
		elif wants == old and not held:
			verdict = "open"
		else:
			verdict = "ok" if second == wants else "FAIL"
		rows.append((case, first, second, wants, verdict))
	return held, rows


def judge_ways(h, record):
	"""The way read: for each way, the line its entry 0 holds (None when none, valid) by cpu_cache_data_way_read and
	by the probe; and the verdict, 'ok', 'FAIL' or 'open' (no way holds any line)."""
	ways = h["SH2_CACHE_WAYS"]
	last = h["SH2_CACHE_WAY_LAST"]
	shift = h["SH2_CACHE_TAG_SHIFT"]
	mask = h["SH2_CACHE_TAG_MASK"]
	valid = h["SH2_CACHE_VALID_SHIFT"]
	tags = [(record[h["SH2_CACHE_W_WAY_LINE"] + n] >> shift) & mask for n in range(h["SH2_CACHE_WAY_LINES"])]

	def line_of(word):
		if not (word >> valid) & 1:
			return None
		tag = (word >> shift) & mask
		return tags.index(tag) if tag in tags else None

	read = [line_of(record[h["SH2_CACHE_W_WAY_READ"] + w]) for w in range(ways)]
	nxt = [line_of(record[h["SH2_CACHE_W_WAY_NEXT"] + w]) for w in range(ways)]
	if all(n is None for n in read):
		verdict = "open"
	else:
		verdict = "ok" if all(read[w] == last - w for w in range(ways)) else "FAIL"
	return read, nxt, verdict


def main():
	parser = argparse.ArgumentParser(description="The SH-2 cache test (#237): the slave's reads of X around each step.")
	parser.add_argument("build", help="the repository's build of the sdk (its CMakeCache.txt)")
	parser.add_argument("--keep", metavar="FOLDER", help="build and run in this folder and keep it")
	parser.add_argument("--control", choices=["changed"],
		help="changed: the master's change writes the old value again; every new-value case must FAIL")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()
	keep = Path(args.keep).resolve() if args.keep else None
	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(f"sh2_cache: {e}")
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
	project = sdk / "tests" / "sh2_cache"
	header = project / "sh2_cache_test.h"
	if not header.is_file():
		print(f"not found: {header}")
		return 1
	try:
		h = read_header(header)
	except ValueError as e:
		print(f"FAIL: {e}")
		return 1

	cmake = os.environ.get("CMAKE") or entries.get("CMAKE_COMMAND") or "cmake"

	base = keep if keep else Path(tempfile.mkdtemp(prefix="janus-sh2c-"))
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

		disc = "sh2_cache_control" if args.control else "sh2_cache"
		cue = base / "build" / f"{disc}.cue"
		if not cue.is_file():
			print(f"FAIL: {cue} was not built")
			return 1

		code, lines, stderr, record = run_disc(run, cue, base, disc, h["SH2_CACHE_RECORD_OFFSET"],
			h["SH2_CACHE_RECORD_WORDS"])
		if code not in (0, 1):
			print(f"FAIL: {run.kind} on {cue.name}, {FRAMES} frames (exit {code})\n" + "\n".join(lines)
				+ f"\n{stderr[-2000:]}")
			return 1
		if record is None:
			print(f"FAIL: no vdp2-vram.bin of {VDP2_VRAM_SIZE} bytes in the dump")
			return 1
		if record[h["SH2_CACHE_W_DONE"]] != h["SH2_CACHE_DONE"]:
			print(f"FAIL: done: got 0x{record[h['SH2_CACHE_W_DONE']]:08X}, expected 0x{h['SH2_CACHE_DONE']:08X}")
			return 1

		held, rows = judge(h, record)
		for case, first, second, wants, verdict in rows:
			print(f"{verdict:5} {case:12} first 0x{first:08X} second 0x{second:08X} wants 0x{wants:08X}")
		print(f"slave CCR 0x{record[h['SH2_CACHE_W_SLAVE_CCR']] & 0xFF:02X}; off read's CCR read-back "
			f"0x{record[h['SH2_CACHE_W_OFF_CCR']] & 0xFF:02X}; the cache held X's line: "
			+ ("yes" if held else "no, so the cases that need it are open (#116)"))
		if record[h["SH2_CACHE_W_HELD"]] != (1 if held else 0):
			print("FAIL: the disc's held word disagrees with its reads")
			return 1

		read, nxt, ways = judge_ways(h, record)
		lines = " ".join(f"0x{record[h['SH2_CACHE_W_WAY_LINE'] + n]:08X}" for n in range(h["SH2_CACHE_WAY_LINES"]))
		print(f"way read lines {lines}")
		for w in range(h["SH2_CACHE_WAYS"]):
			print(f"      way {w} read 0x{record[h['SH2_CACHE_W_WAY_READ'] + w]:08X} line {read[w]} "
				f"(wants {h['SH2_CACHE_WAY_LAST'] - w}); next 0x{record[h['SH2_CACHE_W_WAY_NEXT'] + w]:08X} "
				f"line {nxt[w]}")
		print(f"{ways:5} WAYS" + (" (no way holds any line: the emulator has no address array)" if ways == "open" else ""))

		if args.control:
			new_cases = [r for r in rows if r[3] == h["SH2_CACHE_NEW"]]
			failed = sum(1 for r in new_cases if r[4] == "FAIL")
			print(f"control: {failed} of {len(new_cases)} of the new-value cases failed, and they all must; "
				f"the way read is {ways}, and it must not be ok")
			return 0 if failed == len(new_cases) and ways != "ok" else 1

		failed = [r[0] for r in rows if r[4] == "FAIL"] + (["WAYS"] if ways == "FAIL" else [])
		opened = [r[0] for r in rows if r[4] == "open"]
		if failed:
			print("FAILED: " + ", ".join(failed))
			return 1
		print("PASS" + (f" ({', '.join(opened)} open: the cache held no data line, #116)" if opened else "")
			+ (" (WAYS open: the emulator has no address array)" if ways == "open" else ""))
		return 0
	finally:
		if not keep:
			shutil.rmtree(base, ignore_errors=True)


if __name__ == "__main__":
	sys.exit(main())
