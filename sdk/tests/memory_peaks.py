#!/usr/bin/env python3
"""
Name:         memory_peaks.py
Description:  The peak heap and the master's deepest stack of libGimbal's and sh4zam's discs (#535), measured on the
              native: their test projects built with memory_peaks/peaks.c in every disc, whose line each disc prints
              at its end.
Version:      0.1.0
Created:      24-12-2026
Modified:     24-12-2026
Author:       Sebastian Toyos

Why it is built this way (issue #535): the discs' stacks and what goes to low work RAM were chosen by trial. The
measure is a source more in the same discs, -DMEMORY_PEAKS=ON of tests/libgimbal and tests/sh4zam, so the program is
theirs; what it counts, and what it can't see, is in peaks.c. The discs libgimbal.py and sh4zam.py run don't have it:
counting changes the allocator's time and nothing a case checks, but they stay the ones the ports are judged by.

It fails when a disc doesn't print its line, when an allocation was refused, or when the stack is over what its disc
gives. The figures themselves are for the CMakeLists' comments: they aren't judged, as another commit of a fork has
others.

--control builds the discs with PEAKS_CONTROL as well: a block of PEAKS_CONTROL_HEAP bytes held to the end, and a call
PEAKS_CONTROL_STACK bytes deep. Each disc's heap must read that block and its header more than without it, give or
take HEAP_NOISE, and the stack at least that depth. It runs both, so it takes twice as long. libgimbal_ram, whose
stack is the default 8.5 KB, isn't in it.

    py sdk/tests/memory_peaks.py <reference> [--sh4zam DIR --cglm DIR] [--libgimbal DIR] [--only GLOB]... [--control]
        [--keep FOLDER] [--jobs N] [--emulator native|PATH] [--config INI] [--bios us|eur|jp|PATH] [--bios-dir DIR]

The figures of 24-12-2026 are in tests/libgimbal's and tests/sh4zam's CMakeLists.txt. Without --sh4zam and --cglm it measures libGimbal's discs only. --only takes discs' names, e.g. "Sh4zamTests_*".
"""

import argparse
import fnmatch
import os
import re
import shutil
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

import buildtree
import framecheck
import sci_project
from libgimbal import FRAMES as LIBGIMBAL_FRAMES
from libgimbal import FRAMES_LONG, LIBGIMBAL_DIR, LIBGIMBAL_HELP, build
from sci_out import parse_sci_out, read_cache
from sh4zam import FRAMES as SH4ZAM_FRAMES

HERE = Path(__file__).resolve().parent
SOURCE = HERE / "memory_peaks" / "peaks.c"
LINE = re.compile(r"MEMORY_PEAKS heap=(\d+) of=(\d+) refused=(\d+) stack=(\d+) of=(\d+)")
# The line's start, which the run stops on: it is the last one, printed by exit after the program's own.
LINE_START = "MEMORY_PEAKS "
# A block's header in its size's word (tlsf.c's block_header_overhead).
BLOCK_HEADER = 4
# A program's peak moves a little from one build to the next, up to 36 bytes in the 21 discs with the same calls: what
# the allocator leaves over in a block depends on the addresses around it.
HEAP_NOISE = 64
# The discs' own caps are for their own run, and counting takes a little more of it.
FRAMES_MORE = 1.25


def define(name):
	"""A number peaks.c defines, decimal or hexadecimal, in parentheses."""
	match = re.search(rf"^#define {name}\s+\((\w+)\)", SOURCE.read_text(encoding="utf-8"), re.M)
	if not match:
		raise ValueError(f"{name} not in {SOURCE}")
	return int(match.group(1), 0)


def measure(run, cue, frames, out):
	"""A disc's (heap, of, refused, stack, of), or the text of its failure."""
	out.mkdir(parents=True, exist_ok=True)
	sci = out / (cue.stem + ".sci")
	sci.unlink(missing_ok=True)
	code, lines, stderr = framecheck.run_emulator(run, cue, int(frames * FRAMES_MORE), out / (cue.stem + ".png"),
		extra_args=["--sci-out", sci, *sci_project.until_args(run, sci_project.Prefix(LINE_START))])
	if code != 0 or not sci.is_file():
		return f"exit {code}: " + " ".join(lines) + stderr[-500:]
	text = bytes(line[3] for line in parse_sci_out(sci) if line[1] == "master").decode("latin-1")
	match = LINE.search(text)
	if not match:
		return f"no {LINE_START}line in its {int(frames * FRAMES_MORE)} frames; its last: {text[-200:]!r}"
	return tuple(int(n) for n in match.groups())


def discs_build(cmake, project, folder, entries, defines, target, pattern):
	"""Builds a project's discs; their cues, sorted, or None."""
	configure = [cmake, "-S", str(project), "-B", str(folder), "-G", entries["CMAKE_GENERATOR"], "--toolchain",
		entries["CMAKE_TOOLCHAIN_FILE"], *defines]
	configure += buildtree.janus_args(entries["CMAKE_CACHEFILE_DIR"], configure)
	if not build(cmake, (configure, [cmake, "--build", str(folder), "--target", *target])):
		return None
	return sorted((p for p in folder.rglob("*.cue") if re.fullmatch(pattern, p.name)),
		key=lambda p: [int(n) if n.isdigit() else n for n in re.split(r"(\d+)", p.stem)])


def main():
	parser = argparse.ArgumentParser(description="The peak heap and stack of libGimbal's and sh4zam's discs (#535).")
	parser.add_argument("reference", help="the reference build of the sdk (its CMakeCache.txt)")
	parser.add_argument("--libgimbal", metavar="DIR", default=str(LIBGIMBAL_DIR), help=LIBGIMBAL_HELP)
	parser.add_argument("--sh4zam", metavar="DIR", help="the sh4zam fork's checkout (branch saturn)")
	parser.add_argument("--cglm", metavar="DIR", help="cglm's checkout at sh4zam's pinned commit")
	parser.add_argument("--only", metavar="GLOB", action="append", help="measure only the discs of these names")
	parser.add_argument("--control", action="store_true", help="a block and a call more, which the figures must show")
	parser.add_argument("--keep", metavar="FOLDER", help="build and run in this folder and keep it")
	parser.add_argument("--jobs", type=int, default=4, help="the number of discs to run in parallel")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()
	if bool(args.sh4zam) != bool(args.cglm):
		parser.error("--sh4zam and --cglm go together")

	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(f"memory_peaks.py: {e}")
		return 2
	if run.kind != "native":
		print("memory_peaks.py: --sci-out is the native emulator's")
		return 2
	print(f"emulator: {run}")
	cache = Path(args.reference).resolve() / "CMakeCache.txt"
	if not cache.is_file():
		print(f"not found: {cache}")
		return 1
	entries = read_cache(cache)
	cmake = os.environ.get("CMAKE") or entries.get("CMAKE_COMMAND") or "cmake"
	keep = Path(args.keep).resolve() if args.keep else None
	base = keep if keep else Path(tempfile.mkdtemp(prefix="janus-peaks-"))
	base.mkdir(parents=True, exist_ok=True)

	common = [f"-DSATURN_SDK={entries['CMAKE_HOME_DIRECTORY']}", f"-DLIBGIMBAL_DIR={Path(args.libgimbal).resolve().as_posix()}",
		"-DSATURN_BUILD_SAMPLES=OFF", "-DSATURN_BUILD_TESTS=OFF", "-DMEMORY_PEAKS=ON"]
	for name in ("CMAKE_MAKE_PROGRAM", "CMAKE_BUILD_TYPE", "SATURN_HOST_TOOLS", "SATURN_TOOLCHAIN", "LIBYAUL_IP_DIR"):
		if entries.get(name):
			common.append(f"-D{name}={entries[name]}")
	projects = [("libgimbal", [], ["GimbalTests_discs", "libgimbal_ram_disc"], r"(GimbalTests_\d+_\d+|libgimbal_ram)\.cue",
		LIBGIMBAL_FRAMES)]
	if args.sh4zam:
		projects.append(("sh4zam", [f"-DSH4ZAM_DIR={Path(args.sh4zam).resolve().as_posix()}",
			f"-DCGLM_DIR={Path(args.cglm).resolve().as_posix()}"], ["Sh4zamTests_discs"], r"Sh4zamTests_\d+\.cue",
			SH4ZAM_FRAMES))

	failed = 0
	try:
		got = {}
		for way in ("plain", "control") if args.control else ("plain",):
			jobs = []
			for name, extra, target, pattern, frames in projects:
				folder = base / way / name
				cues = discs_build(cmake, HERE / name, folder, entries,
					common + extra + [f"-DMEMORY_PEAKS_CONTROL={'ON' if way == 'control' else 'OFF'}"], target, pattern)
				if cues is None:
					return 1
				jobs += [(cue, FRAMES_LONG.get(cue.stem, frames)) for cue in cues
					if (not args.only or any(fnmatch.fnmatch(cue.stem, g) for g in args.only))
					and not (way == "control" and cue.stem == "libgimbal_ram")]
			if not jobs:
				print("memory_peaks.py: no disc")
				return 1
			with ThreadPoolExecutor(max_workers=args.jobs) as pool:
				results = list(pool.map(lambda job: measure(run, *job, base / way / "run"), jobs))
			for (cue, _), result in zip(jobs, results):
				got[way, cue.stem] = result
				if isinstance(result, str):
					failed += 1
					print(f"FAIL {way} {cue.stem}: {result}")
					continue
				heap, heap_of, refused, stack, stack_of = result
				print(f"{way} {cue.stem}: heap {heap} of {heap_of}, stack {stack} of {stack_of}")
				if refused:
					failed += 1
					print(f"FAIL {way} {cue.stem}: {refused} allocations refused")
				if stack > stack_of:
					failed += 1
					print(f"FAIL {way} {cue.stem}: the stack went over")
		if args.control:
			block, depth = define("PEAKS_CONTROL_HEAP") + BLOCK_HEADER, define("PEAKS_CONTROL_STACK")
			for (way, name), result in got.items():
				plain = got["plain", name]
				if way != "control" or isinstance(result, str) or isinstance(plain, str):
					continue
				ok = abs(result[0] - plain[0] - block) <= HEAP_NOISE and result[3] >= depth > plain[3]
				failed += not ok
				print(f"{'ok  ' if ok else 'FAIL'} control {name}: the heap {result[0] - plain[0]:+d} (a block of {block}), "
					f"the stack {plain[3]} to {result[3]} (a call {depth} deep)")
		print("memory_peaks: " + (f"{failed} failed" if failed else f"{len(got)} discs measured"))
		return 1 if failed else 0
	finally:
		if not keep:
			shutil.rmtree(base, ignore_errors=True)


if __name__ == "__main__":
	sys.exit(main())
