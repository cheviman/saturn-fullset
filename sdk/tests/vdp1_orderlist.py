#!/usr/bin/env python3
"""
Name:         vdp1_orderlist.py
Description:  The VDP1 order list test (#726, #727, #759) on the native emulator: builds sdk/tests/vdp1_orderlist,
              runs its disc with --sci-out and checks the lines the program prints against Sega's list of SCU
              specification changes, item 25: an indirect table's entries are 12 bytes (byte number, write
              address, read address), the table starts on the boundary of the power of two its size rounds up
              to (32 bytes at the least), and bit 31 of the last entry's read address ends it. The lists go
              through vdp1_sync_cmdt_orderlist_put, and no assert may stop the program (#759).
Version:      0.2.1
Created:      13-12-2026
Modified:     16-12-2026 (0.2.1: frames counted from power on with the console drive's boot, #832),
              14-12-2026 (0.2.0: the lists through vdp1_sync_cmdt_orderlist_put; no assert; --control assert, #759)
Author:       Sebastian Toyos

The controls, --control alloc, patch and assert, are the same program with one function as it was before
its fix: alloc is vdp1_cmdt_orderlist_alloc as before #726, asking for one entry whatever the count, so its
block is too small and its guard is written past; patch is vdp1_cmdt_orderlist_vram_patch as before #727,
whose end bit is in the last entry's byte number instead of its read address, so the SCU does not see the
end and runs the trap; assert is _vdp1_dma_transfer's asserts as before #759, DxR and DxC not 0, which the
order list's indirect handle never has, so the first list stops the program before it is sent.

    py sdk/tests/vdp1_orderlist.py <repository's build of the sdk> [--control alloc|patch|assert] [--keep <folder>]
        [--emulator native|PATH] [--config INI] [--bios us|eur|jp|PATH] [--bios-dir DIR]

The sdk, the toolchain and the other settings come from the reference's CMakeCache.txt, so the project is
built as the reference was, with the cmake that configured it (CMAKE in the environment overrides it).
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


FRAMES = 1980

# Sega's list of SCU specification changes, item 25: an indirect table entry's bytes (byte number, write address,
# read address, a long word each), and the least boundary a table starts on (32 bytes for a table of 24 or less)
ENTRY_BYTES = 12
BOUNDARY_MIN = 32

LISTS = ("vram_patch", "orderlist_end")

# The start of the line Janus's assert sends to the SCI (libjanus/libc/exit/assert.c, #25): a program stopped by one
ASSERT_TEXT = 'Assertion "'

ALLOC = re.compile(r'^alloc (\w+) (\d+) (?:(unrecorded)|0x([0-9a-f]{8}) size (\d+) align (\d+) guard (ok|bad (\d+)))$')
END = re.compile(r'^end (\w+) len ([01]) dst ([01]) src ([01])$')
VRAM = re.compile(r'^vram (\w+) sent ([01]) copied (\d+) of (\d+) trap ([01])$')
# The same line as the runs' end: they stop at the end of the frame it went out in, FRAMES only the cap (#621).
LAST_LINE = "vdp1_orderlist: done"


def read_define(main_c, name):
	"""main.c's #define name as an int. Raises ValueError."""
	match = re.search(rf'#define\s+{name}\s+(\d+)', main_c.read_text(encoding="utf-8", errors="replace"))
	if not match:
		raise ValueError(f"{name} not in {main_c}")
	return int(match.group(1))


def boundary(size):
	"""The smallest power of two >= size, at least BOUNDARY_MIN: where a table of size bytes starts."""
	b = BOUNDARY_MIN
	while b < size:
		b *= 2
	return b


def master_lines(path):
	"""The text the master sent, split into lines."""
	text = bytes(b for (_, cpu, _, b) in parse_sci_out(path) if cpu == "master")
	return text.decode("ascii", errors="replace").split("\n")


def check(lines, entries, tables):
	"""The checks on the program's lines: a list of (list name or None, check name, passed, detail)."""
	results = []

	def find(pattern, name, kind):
		for line in lines:
			match = pattern.match(line)
			if match and match.group(1) == name:
				return match
		results.append((name, f"line {kind}", False, "missing"))
		return None

	for name in LISTS:
		match = find(ALLOC, name, "alloc")

		if match is None:
			continue

		if match.group(3) == "unrecorded":
			results.append((name, "recorded", False, "alloc unrecorded"))
			continue

		address = int(match.group(4), 16)
		size = int(match.group(5))
		align = int(match.group(6))
		want = entries * ENTRY_BYTES
		b = boundary(want)

		results.append((name, "count", int(match.group(2)) == entries,
			f"got {match.group(2)}, want {entries}"))
		results.append((name, "size", size >= want, f"{size} bytes, want {want}"))
		results.append((name, "aligned", address % b == 0,
			f"0x{address:08x} is {address % b} past a multiple of {b}"))
		results.append((name, "align asked", align >= b, f"got {align}, want {b}"))
		results.append((name, "guard", match.group(7) == "ok",
			match.group(7) if match.group(7) == "ok" else f"guard bad at {match.group(8)}"))

		match = find(END, name, "end")

		if match is not None:
			bits = (int(match.group(2)), int(match.group(3)), int(match.group(4)))
			results.append((name, "end in src", bits == (0, 0, 1),
				f"len {bits[0]} dst {bits[1]} src {bits[2]}, want len 0 dst 0 src 1"))

		match = find(VRAM, name, "vram")

		if match is not None:
			sent = int(match.group(2))
			copied = int(match.group(3))
			of = int(match.group(4))
			trap = int(match.group(5))
			results.append((name, "sent", sent == 1, f"sent {sent}"))
			results.append((name, "copied", copied == tables and of == tables,
				f"copied {copied} of {of}, want {tables} of {tables}"))
			results.append((name, "trap", trap == 0, f"trap {trap}, want 0"))

	ends = [(m.group(2), m.group(3), m.group(4)) for m in
		(match for match in (END.match(line) for line in lines)
			if match and match.group(1) in LISTS)]
	if len(ends) == len(LISTS):
		results.append((None, "same end word", ends[0] == ends[1],
			f"vram_patch len {ends[0][0]} dst {ends[0][1]} src {ends[0][2]}, orderlist_end len {ends[1][0]} "
			f"dst {ends[1][1]} src {ends[1][2]}"))

	asserted = [line for line in lines if ASSERT_TEXT in line]
	results.append((None, "no assert", not asserted, asserted[0] if asserted else ""))
	results.append((None, "done", LAST_LINE in lines, ""))
	return results


def main():
	parser = argparse.ArgumentParser(description="The VDP1 order list test (#726, #727) on the native emulator.")
	parser.add_argument("build", help="the repository's build of the sdk (its CMakeCache.txt)")
	parser.add_argument("--keep", metavar="FOLDER", help="build and run in this folder and keep it")
	parser.add_argument("--control", choices=["alloc", "patch", "assert"],
		help="alloc: vdp1_cmdt_orderlist_alloc as before #726, one entry asked for; patch: "
		"vdp1_cmdt_orderlist_vram_patch as before #727, its end bit in the byte number; assert: "
		"_vdp1_dma_transfer's asserts as before #759, DxR and DxC not 0")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()
	keep = Path(args.keep).resolve() if args.keep else None
	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(f"vdp1_orderlist: {e}")
		return 2
	print(f"emulator: {run}")
	if run.kind != "native":
		print("vdp1_orderlist: --sci-out is the native emulator's (chevoz_headless, #149)", file=sys.stderr)
		return 2

	cache = Path(args.build).resolve() / "CMakeCache.txt"
	if not cache.is_file():
		print(f"not found: {cache}")
		return 1
	entries = read_cache(cache)
	for name in ("CMAKE_HOME_DIRECTORY", "CMAKE_TOOLCHAIN_FILE", "CMAKE_GENERATOR"):
		if not entries.get(name):
			print(f"FAIL: {name} not in CMakeCache.txt")
			return 1
	# The sdk folder comes from the build's own cache, never from this file's location.
	sdk = Path(entries["CMAKE_HOME_DIRECTORY"])
	project = sdk / "tests" / "vdp1_orderlist"
	try:
		tables = read_define(project / "main.c", "LIST_TABLES")
	except (OSError, ValueError) as e:
		print(f"FAIL: {e}")
		return 1
	# Each list is its tables and the trap after them (main.c's LIST_ENTRIES)
	list_entries = tables + 1

	cmake = os.environ.get("CMAKE") or entries.get("CMAKE_COMMAND") or "cmake"
	base = keep if keep else Path(tempfile.mkdtemp(prefix="janus-vdp1-orderlist-"))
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
		r = subprocess.run(configure, capture_output=True, text=True)
		if r.returncode:
			print(buildlog.command_failure(configure, r))
			return 1

		disc = "vdp1_orderlist" if not args.control else f"vdp1_orderlist_control_{args.control}"
		# A disc is its <name>_disc target: <name> builds only the ELF
		build_cmd = [cmake, "--build", str(base / "build"), "--target", f"{disc}_disc"]
		r = subprocess.run(build_cmd, capture_output=True, text=True)
		if r.returncode:
			print(buildlog.command_failure(build_cmd, r))
			return 1

		cue = base / "build" / f"{disc}.cue"
		if not cue.is_file():
			print(f"FAIL: {cue} was not built")
			return 1
		out_file = base / f"{disc}-sci-out.txt"
		cmd = [str(run.path), str(cue), str(FRAMES), run.bios, "--sci-out", str(out_file),
			*sci_project.until_args(run, LAST_LINE)]
		r = subprocess.run(cmd, capture_output=True, text=True)
		if r.returncode != 0:
			print(f"FAIL {disc}: exit {r.returncode}\n{r.stderr[-4096:]}")
			return 1
		if not out_file.is_file():
			print(f"FAIL {disc}: {out_file} was not written")
			return 1
		try:
			lines = master_lines(out_file)
		except ValueError as e:
			print(f"FAIL {disc}: {e}")
			return 1

		results = check(lines, list_entries, tables)
		for i, name, passed, detail in results:
			label = i if i is not None else disc
			print(f"{'ok  ' if passed else 'FAIL'} {label}: {name}" + ("" if passed else f": {detail}"))

		failed = {(i, name) for (i, name, passed, _) in results if not passed}
		if args.control:
			# The control's checks are the ones its bug must fail, and only those.
			if args.control == "alloc":
				want = {(n, "size") for n in LISTS} | {(n, "guard") for n in LISTS}
			elif args.control == "patch":
				want = {("vram_patch", "end in src"), ("vram_patch", "trap"), (None, "same end word")}
			else:
				# The first send stops on the assert: the lines after it never come, so "same end word", which
				# needs both lists' end lines, isn't checked
				want = ({(n, "line end") for n in LISTS} | {(n, "line vram") for n in LISTS} |
					{(None, "no assert"), (None, "done")})
			if not want:
				print(f"FAIL: the control {args.control} proves nothing")
				return 1
			if failed != want:
				unexpected = failed - want
				missing = want - failed
				if unexpected:
					print(f"FAIL control {args.control}: unexpected: "
						f"{', '.join(f'{i}: {n}' for (i, n) in sorted(unexpected, key=str))}")
				if missing:
					print(f"FAIL control {args.control}: missing: "
						f"{', '.join(f'{i}: {n}' for (i, n) in sorted(missing, key=str))}")
				return 1
			print(f"vdp1_orderlist: control {args.control}: the {len(want)} expected checks failed and the other "
				f"{len(results) - len(want)} passed")
			return 0
		if failed:
			print(f"vdp1_orderlist: {len(failed)} of {len(results)} checks failed")
			return 1
		print(f"vdp1_orderlist: {len(results)} checks passed")
		return 0
	finally:
		if not keep:
			shutil.rmtree(base, ignore_errors=True)


if __name__ == "__main__":
	sys.exit(main())
