#!/usr/bin/env python3
"""
Name:         high_stack.py
Description:  A stack in high work RAM over the program is not the heap's (#1128): discs that take all of malloc's
              heap, writing it, with the master's or the slave's stack at 06100000H; and satsym refusing crash symbols
              that would reach such a stack.
Version:      0.1.1
Created:      28-12-2026
Modified:     28-12-2026 (0.1.1: the symbols' program ends 20 KB below the stack, as round n32's passed the control's room by 96 bytes)
Author:       Sebastian Toyos

Why it is built this way (#1128): __mm_init's pool ran from the program's end to high work RAM's end whatever the
stacks, so a stack at the top was in the pool. sdk/tests/high_stack's discs lay a pattern in that stack's unused part,
take the heap until malloc gives NULL, writing every block that isn't over running code, and print over the SCI where the
highest block ends and whether the pattern is still there. On the tree without the fix (28-12-2026) the master's disc
stopped with a CPU address error and the slave's printed 060FFFFC and BROKEN.

- master and slave, 40 KB at the top: the highest block ends at or below 060F6000H and the pattern is OK;
- default, the control: the default stacks, below the program, leave the pool its old end: the highest block ends
  within 256 bytes of 06100000H, which also shows the discs can see a heap that reaches the top;
- heap_end, a start's description with its heap's end at 060F0000H, below the stack's end: that end still wins;
- sgl, a program on the SGL face with its default stacks, whose start gives main a stack with an end still NULL when the
  heap is made: malloc must give a block;
- symbols: a program ending 20 KB below the master's stack's end, with its crash symbols (some 50 KB of them), which
  pass the stack's end and not high work RAM's: must not build, satsym naming the stack; symbols_default, its control
  with the default stacks, must build.

    py sdk/tests/high_stack.py <repository's build of the sdk> [--keep <folder>]

The sdk, the toolchain and the generator come from the reference's CMakeCache.txt, as tls.py takes them. --sci-out is
the native emulator's.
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
from libgimbal import run_disc
from sci_out import read_cache

# High work RAM's end: 1 MB at 06000000H (SCU User's Manual, third version, figure 1.3, p. 4).
HWRAM_END = 0x06000000 + 0x00100000
# The high stacks' end and the description's heap end, as tests/high_stack/CMakeLists.txt sets them.
STACK_END = HWRAM_END - 0xA000
HEAP_END = 0x060F0000
# How close under its limit the highest block must end: a few of the smallest, 16 bytes each with TLSF's headers.
NEAR = 0x100
# The symbols' cases' program ends this far below the stack's end, so that its symbols, more than that and less than the
# 56 KB to high work RAM's end, pass the one and not the other; the array grows in steps of FILL_STEP.
SYMBOLS_BELOW = 0x5000
FILL_STEP = 0x100
# SDK discs reach the program near frame 855; the heap takes a few frames more.
FRAMES = 1680
LAST_LINE = "high_stack: end"
LINE = re.compile(r"^high_stack: highest ([0-9A-F]{8}) canary (\w+)$", re.M)
SGL_LINE = re.compile(r"^high_stack: malloc ([0-9A-F]{8})$", re.M)
# Each disc: its highest block's limit, and what it says of the pattern.
DISCS = (("master", STACK_END, "OK"), ("slave", STACK_END, "OK"), ("default", HWRAM_END, "NONE"),
	("heap_end", HEAP_END, "OK"))


def nm_end(nm, elf):
	"""___end of the .elf."""
	r = subprocess.run([nm, str(elf)], capture_output=True, text=True)
	for line in r.stdout.splitlines():
		f = line.split()
		if f and f[-1] == "___end":
			return int(f[0], 16)
	raise ValueError(f"no ___end in {elf}")


def main():
	parser = argparse.ArgumentParser(description="A high stack is not the heap's (#1128).")
	parser.add_argument("build", help="the repository's build of the sdk (its CMakeCache.txt)")
	parser.add_argument("--keep", metavar="FOLDER", help="build in this folder and keep it")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()

	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(f"high_stack.py: {e}")
		return 2
	print(f"emulator: {run}")
	if run.kind != "native":
		print("high_stack.py: --sci-out is the native emulator's (chevoz_headless, #149)", file=sys.stderr)
		return 2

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
	project = sdk / "tests" / "high_stack"
	nm = shutil.which("sh2eb-elf-nm", path=str(Path(entries["SATURN_TOOLCHAIN"]) / "bin"))
	if nm is None:
		print(f"FAIL: no sh2eb-elf-nm in {entries['SATURN_TOOLCHAIN']}/bin")
		return 1
	cmake = os.environ.get("CMAKE") or entries.get("CMAKE_COMMAND") or "cmake"

	keep = Path(args.keep).resolve() if args.keep else None
	base = keep if keep else Path(tempfile.mkdtemp(prefix="janus-high-stack-"))
	base.mkdir(parents=True, exist_ok=True)
	out = base / "build"
	try:
		configure = [cmake, "-S", str(project), "-B", str(out), "-G", entries["CMAKE_GENERATOR"],
			"--toolchain", entries["CMAKE_TOOLCHAIN_FILE"], f"-DSATURN_SDK={sdk.as_posix()}",
			"-DSATURN_BUILD_SAMPLES=OFF", "-DSATURN_BUILD_TESTS=OFF"]
		for name in ("CMAKE_MAKE_PROGRAM", "CMAKE_BUILD_TYPE", "SATURN_HOST_TOOLS", "SATURN_TOOLCHAIN", "LIBYAUL_IP_DIR"):
			if entries.get(name):
				configure.append(f"-D{name}={entries[name]}")
		# The reference tree's Janus, built once per tree, unless these options change it (#622).
		configure += buildtree.janus_args(entries["CMAKE_CACHEFILE_DIR"], configure)
		targets = [f"high_stack_{name}_disc" for name, _, _ in DISCS] + ["high_stack_sgl_disc"]
		for cmd in (configure, [cmake, "--build", str(out), "--target"] + targets):
			r = subprocess.run(cmd, capture_output=True, text=True)
			if r.returncode:
				print(buildlog.command_failure(cmd, r))
				return 1

		failed = False
		# 1. The heap.
		for name, limit, canary in DISCS:
			disc = f"high_stack_{name}"
			try:
				failed_run, report, text = run_disc(run, disc, out / f"{disc}.cue", FRAMES, base, LAST_LINE)
			except Exception as e:
				failed = True
				print(f"FAIL {name}: {e}")
				continue
			print(report)
			m = LINE.search(text.replace("\r", ""))
			if failed_run or m is None:
				failed = True
				print(f"FAIL {name}: the program didn't say where its highest block ends")
				print(text[-2000:])
				continue
			highest, state = int(m.group(1), 16), m.group(2)
			if limit - NEAR < highest <= limit and state == canary:
				print(f"PASS {name}: the highest block ends at {highest:#010x}, limit {limit:#010x}, pattern {state}")
			else:
				failed = True
				print(f"FAIL {name}: highest block {highest:#010x} (limit {limit:#010x}), pattern {state}, not {canary}")

		try:
			failed_run, report, text = run_disc(run, "high_stack_sgl", out / "high_stack_sgl.cue", FRAMES, base, LAST_LINE)
			print(report)
			m = SGL_LINE.search(text.replace("\r", ""))
			if not failed_run and m is not None and int(m.group(1), 16) != 0:
				print(f"PASS sgl: malloc gives {int(m.group(1), 16):#010x}")
			else:
				failed = True
				print(f"FAIL sgl: {'malloc gave NULL' if m else 'the program did not say what malloc gave'}")
				print(text[-2000:])
		except Exception as e:
			failed = True
			print(f"FAIL sgl: {e}")

		# 2. The crash symbols: the array that ends the master's program under its stack.
		fill = (STACK_END - SYMBOLS_BELOW - nm_end(nm, out / "high_stack_master.elf")) // FILL_STEP * FILL_STEP
		cmd = configure + [f"-DHIGH_STACK_FILL={fill:#x}"]
		for c in (cmd, [cmake, "--build", str(out), "--target", "high_stack_symbols_default_disc"]):
			r = subprocess.run(c, capture_output=True, text=True)
			if r.returncode:
				print(buildlog.command_failure(c, r))
				return 1
		print("PASS symbols_default: with the default stacks the program and its symbols build")
		cmd = [cmake, "--build", str(out), "--target", "high_stack_symbols_disc"]
		r = subprocess.run(cmd, capture_output=True, text=True)
		text = (r.stdout or "") + (r.stderr or "")
		said = "pass the master's stack's end"
		if r.returncode != 0 and said in text:
			print(f"PASS symbols: the build stops: {said!r}")
		else:
			failed = True
			print(f"FAIL symbols: exit {r.returncode}, satsym didn't say {said!r}")
			print(text[-2000:])
		if failed:
			return 1
		print("high_stack: the heap ends under a high stack, at its old end with the default stacks, and crash symbols "
			"that would reach the stack are refused")
		return 0
	finally:
		if not keep:
			shutil.rmtree(base, ignore_errors=True)


if __name__ == "__main__":
	sys.exit(main())
