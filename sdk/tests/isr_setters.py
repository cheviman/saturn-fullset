#!/usr/bin/env python3
"""
Name:         isr_setters.py
Description:  The test of the interrupt setters (#741): builds sdk/tests/isr_setters's discs against a reference
              build of the SDK, runs them on the native emulator and reads their debug log.
Version:      0.1.2
Created:      13-12-2026
Modified:     24-12-2026 (0.1.2: frt_oca and frt_ocb have their control, #763),
              16-12-2026 (0.1.1: frames counted from power on with the console drive's boot, #832),
              13-12-2026
Author:       Sebastian Toyos

The discs:
    one per setter tag. Each prints "set <tag>" just before it calls the setter, then "idle", then idles in a loop
    the compiler sees reading nothing, so nothing after the setter's store reads it but the interrupt; the handler
    prints "called" the first time the interrupt calls it. Before #741 GCC's LTO dropped the store of every setter
    on callback_set whose path had no call to the BIOS after it, so the interrupt kept the old handler and "called"
    never came. The print between the store and the loop is what the disc needs: with the store right before the
    loop all twelve were called on the build before #741 (13-12-2026). main is flatten, so each setter is inside it:
    in a function of its own its store is kept, as its caller could read the table (#763).

--control runs the same discs on a build of the sdk/ that --sdk names, one before #741 (2909b5a0): the tags in
LOST_BEFORE must never be called, and the rest only reported. The rest have no control, and can't have one of this
shape (#763): each calls the BIOS after its store, a call the compiler can't see into, so it keeps the store. The FRT's
overflow setter, the DIVU's and the CPU-DMAC's read the vector there to claim it (__cpu_intc_master_claim), and
cpu_wdt_enable, which starts the WDT after its setter, does it again. #741's barrier in those four doesn't depend on it.

    py sdk/tests/isr_setters.py <reference> [--sdk DIR] [--control] [--keep FOLDER] [emulator options]
"""

import argparse
import os
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

import buildlog
import buildtree
import framecheck
from sci_out import read_cache

HERE = Path(__file__).resolve().parent
PROJECT = HERE / "isr_setters"

# The frames each disc runs: the SDK's discs reach main near frame 855 (sgl_system.py), the handlers are called within
# a few frames of the setter
FRAMES = 1380
# The setter tags, in the order the discs are run
SETTERS = ("vblank_in", "vblank_out", "vblank_in_after", "vdp1_render", "vdp_dma", "scu_dma_end", "cpu_dmac",
	"frt_ovi", "frt_oca", "frt_ocb", "wdt", "divu")
# The tags whose handler a build before #741 (2909b5a0) loses: every path with no call to the BIOS after the store
# (13-12-2026; the FRT's compare ones 24-12-2026). The other four call it (above): reported, not judged
LOST_BEFORE = ("vblank_in", "vblank_out", "vblank_in_after", "vdp1_render", "vdp_dma", "scu_dma_end", "frt_oca",
	"frt_ocb")


def read_log(path):
	"""The debug log's lines."""
	return path.read_bytes().decode("ascii", errors="replace").splitlines()


def check_disc(run, base, tag):
	"""Runs a disc. Returns (problems, what it said, whether the handler was called)."""
	folder = base / ("run-" + tag)
	folder.mkdir(parents=True, exist_ok=True)
	log = folder / "debug.log"
	log.unlink(missing_ok=True)
	code, lines, _ = framecheck.run_emulator(run, base / "build" / f"isr_setters_{tag}.cue", FRAMES,
		folder / "frame.png", extra_args=["--mednafen-debug", str(log)])
	if code != 0:
		return [f"emulator exit {code}: {lines[-1] if lines else 'no frame'}"], "", False
	if not log.is_file():
		return ["no debug log"], "", False
	text = read_log(log)
	set_seen = f"set {tag}" in text
	# Anywhere in the log: the handler may print in the middle of the disc's "idle" line
	called = "called" in "\n".join(text)
	problems = []
	if not set_seen:
		problems.append("the program never reached the setter")
	return problems, ("called" if called else "never called"), called


def main():
	parser = argparse.ArgumentParser(description="The test of the interrupt setters (#741).")
	parser.add_argument("reference", help="the repository's build of the sdk (its CMakeCache.txt)")
	parser.add_argument("--sdk", metavar="DIR", help="the sdk/ the discs link (default: the reference's), e.g. an "
		"older tree's")
	parser.add_argument("--control", action="store_true", help="--sdk is before #741: the lost tags must not be "
		"called")
	parser.add_argument("--keep", metavar="FOLDER", help="build and run in this folder and keep it")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()
	if args.control and not args.sdk:
		print("isr_setters: --control takes --sdk, a tree before #741")
		return 2

	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(f"isr_setters: {e}")
		return 2
	if run.kind != "native":
		print("isr_setters: the native emulator is required (--mednafen-debug)")
		return 2
	print(f"emulator: {run}")

	cache = Path(args.reference).resolve() / "CMakeCache.txt"
	if not cache.is_file():
		print(f"FAIL: {cache} not found")
		return 1
	entries = read_cache(cache)
	sdk = Path(args.sdk or entries["CMAKE_HOME_DIRECTORY"]).resolve()
	cmake = os.environ.get("CMAKE") or entries.get("CMAKE_COMMAND") or "cmake"
	keep = Path(args.keep).resolve() if args.keep else None
	base = keep or Path(tempfile.mkdtemp(prefix="janus-isr-setters-"))
	base.mkdir(parents=True, exist_ok=True)
	failures = []

	try:
		configure = [cmake, "-S", PROJECT, "-B", base / "build", "-G", entries["CMAKE_GENERATOR"],
			"--toolchain", entries["CMAKE_TOOLCHAIN_FILE"], f"-DSATURN_SDK={sdk.as_posix()}",
			"-DSATURN_BUILD_SAMPLES=OFF", "-DSATURN_BUILD_TESTS=OFF"]
		for name in ("CMAKE_MAKE_PROGRAM", "CMAKE_BUILD_TYPE", "SATURN_HOST_TOOLS", "SATURN_TOOLCHAIN",
				"LIBYAUL_IP_DIR", "SATURN_M68K_TOOLCHAIN"):
			if entries.get(name):
				configure.append(f"-D{name}={entries[name]}")
		# The reference tree's Janus, built once per tree, unless these options change it (--sdk does, #622).
		configure += buildtree.janus_args(entries["CMAKE_CACHEFILE_DIR"], configure)
		for cmd in (configure, [cmake, "--build", base / "build"]):
			r = subprocess.run([str(c) for c in cmd], capture_output=True, text=True)
			if r.returncode:
				print(f"FAIL: {buildlog.command_failure([str(c) for c in cmd], r)}")
				return 1

		for tag in SETTERS:
			problems, said, called = check_disc(run, base, tag)
			failures.extend(f"{tag}: {p}" for p in problems)
			if args.control and tag in LOST_BEFORE:
				# The store is gone in the build before #741: the interrupt still calls the handler from before it
				if called:
					failures.append(f"{tag}: called, where the build before #741 must lose it")
				else:
					print(f"control {tag}: never called, as before #741")
			elif args.control:
				# Neither way is a failure: a path through a call the compiler can't see kept the store
				print(f"before #741 {tag}: {said}")
			elif not called:
				failures.append(f"{tag}: {said}; the handler was never called")
			else:
				print(f"ok   {tag}: called")
	except (RuntimeError, OSError, ValueError, buildtree.JanusError) as e:
		print(f"FAIL: {e}")
		return 1
	finally:
		if not keep:
			shutil.rmtree(base, ignore_errors=True)

	for f in failures:
		print(f"FAIL: {f}")
	print("ok" if not failures else f"FAIL {len(failures)}")
	return 1 if failures else 0


if __name__ == "__main__":
	sys.exit(main())
