#!/usr/bin/env python3
"""
Name:         dma_list.py
Description:  The test of Janus's frame transfer list and libsgl's slTransferEntry (#788): builds sdk/tests/dma_list's
              discs against a reference build of the SDK, runs them on the native emulator and reads their debug log.
Version:      0.1.0
Created:      14-12-2026
Modified:     14-12-2026
Author:       Sebastian Toyos

The discs (dma_list/CMakeLists.txt):
    dma_list: the list given room for 20, two frames of 20 copies into VDP2 VRAM and into work RAM-H, counts 1 to 8
    and 12, each copy's write step from its destination, a count of 0 and a 21st call refused (main.c). Every check
    must pass.
    dma_list_stride4, a control: the same copies with the 4-byte step for all of them. The B-bus takes 16 bits a
    write and adds the step after each one (SCU User's Manual, p. 43, Figure 2.10 p. 26), so the copies of more than
    2 bytes into VDP2 VRAM must fail, and only those.
    dma_list_stride2, a control: the 2-byte step for all of them, SGL's (D2AD 0101). On the console the copies of
    more than 4 bytes into work RAM-H don't arrive whole (spec/sgl/system.md, slTransferEntry); the native writes
    them whole (NATIVE_GAPS).
    sgl_transfer: libsgl's slTransferEntry, true for 20 calls, false for two counts of 0 and for the 21st call,
    which write nothing, and the 20 copies in place after slSynch (sgl.c). Every check must pass.
    sgl_transfer_room21, a control: Janus's list given room for 21 after slInitSystem, so the 21st call is taken and
    its check must fail, and only it.

Each disc writes "start <disc>", then "ok <check>" or "bad <check> <field>=<value>..." for each check, then
"end <bad lines>".

    py sdk/tests/dma_list.py <reference> [--keep FOLDER] [emulator options]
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
PROJECT = HERE / "dma_list"

# The frames each disc runs: the SDK's discs reach main near 664 (sgl_system.py)
FRAMES = 1200
# The disc names, in the order the discs are run
DISCS = ("dma_list", "dma_list_stride4", "dma_list_stride2", "sgl_transfer", "sgl_transfer_room21")
COUNTS = (1, 2, 3, 4, 5, 6, 7, 8, 12)
FRAMES_CHECKED = (1, 2)
# The checks each disc must report bad: an empty set is a disc that must pass every check
EXPECTED_BAD = {
	"dma_list": frozenset(),
	# The 4-byte step on the B-bus: a word written, the address on 4 bytes, so a copy of 3 bytes or more leaves a
	# hole; the two fill copies are 4 bytes into VDP2 VRAM too
	"dma_list_stride4": frozenset([f"frame{f} v2 {c}" for f in FRAMES_CHECKED for c in COUNTS if c > 2]
		+ [f"frame{f} fill {n}" for f in FRAMES_CHECKED for n in (1, 2)]),
	# The 2-byte step into work RAM-H, on the console: the bytes past the fourth land over the first four
	# (spec/sgl/system.md, slTransferEntry, "Counts and addresses are not checked")
	"dma_list_stride2": frozenset(f"frame{f} wh {c}" for f in FRAMES_CHECKED for c in COUNTS if c > 4),
	"sgl_transfer": frozenset(),
	# The control: with room for 21 the 21st call is taken
	"sgl_transfer_room21": frozenset({"call 21"}),
}
# The controls the native can't fail yet: it writes a long word into work RAM-H whole and adds 4 for any step but
# 000B (emu/src/system_bus/system_bus.cpp, _scuDmaStep), where the console writes it at its address rounded down to 4
# and adds 2 (spec/sgl/system.md). Their checks must pass there, or fail as EXPECTED_BAD says once the native models it.
#? The emulator issue for it is proposed in round sdk01-r6's s06-dma notes (#788): its number goes here.
NATIVE_GAPS = {
	"dma_list_stride2": "the native writes a 2-byte step into work RAM-H whole",
}


def read_log(path):
	"""The debug log's lines."""
	return path.read_bytes().decode("ascii", errors="replace").splitlines()


def parse(lines):
	"""The log's lines: (started, oks, bads, end). Lines that match none of the forms are ignored."""
	started = False
	oks = set()
	bads = {}
	end = None
	for line in lines:
		words = line.split()
		if not words:
			continue
		if words[0] == "start":
			started = True
		elif words[0] == "ok":
			oks.add(line[len("ok "):].strip())
		elif words[0] == "bad":
			rest = words[1:]
			i = 0
			while i < len(rest) and "=" not in rest[i]:
				i += 1
			name = " ".join(rest[:i])
			detail = " ".join(rest[i:])
			bads[name] = detail
		elif words[0] == "end":
			try:
				end = int(words[1])
			except (IndexError, ValueError):
				pass
	return started, oks, bads, end


def check_disc(run, base, disc):
	"""Runs a disc. Returns the list of problems, empty when the disc says what it must."""
	folder = base / ("run-" + disc)
	folder.mkdir(parents=True, exist_ok=True)
	log = folder / "debug.log"
	log.unlink(missing_ok=True)
	code, lines, _ = framecheck.run_emulator(run, base / "build" / f"{disc}.cue", FRAMES,
		folder / "frame.png", extra_args=["--mednafen-debug", str(log)])
	if code != 0:
		return [f"emulator exit {code}: {lines[-1] if lines else 'no frame'}"]
	if not log.is_file():
		return ["no debug log"]
	started, oks, bads, end = parse(read_log(log))
	if not started:
		return ["the program never started"]
	if end is None:
		return ["no end line: the program stopped before its checks' end"]
	expected = EXPECTED_BAD[disc]
	if disc in NATIVE_GAPS and not bads:
		print(f"gap  {disc}: passes on the native, where the console fails it ({NATIVE_GAPS[disc]})")
		expected = frozenset()
	problems = []
	for name in bads:
		if name not in expected:
			problems.append(f"{name}: {bads[name]}")
	for name in expected:
		if name not in bads:
			problems.append(f"{name}: ok, where the control must fail")
	if end != len(bads):
		problems.append(f"end says {end} bad, the log has {len(bads)}")
	if expected and not problems:
		print(f"control {disc}: fails as it must ({len(bads)} checks)")
	return problems


def main():
	parser = argparse.ArgumentParser(description="The test of the frame transfer list and slTransferEntry (#788).")
	parser.add_argument("reference", help="the repository's build of the sdk (its CMakeCache.txt)")
	parser.add_argument("--keep", metavar="FOLDER", help="build and run in this folder and keep it")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()

	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(f"dma_list: {e}")
		return 2
	if run.kind != "native":
		print("dma_list: the native emulator is required (--mednafen-debug)")
		return 2
	print(f"emulator: {run}")

	cache = Path(args.reference).resolve() / "CMakeCache.txt"
	if not cache.is_file():
		print(f"FAIL: {cache} not found")
		return 1
	entries = read_cache(cache)
	sdk = Path(entries["CMAKE_HOME_DIRECTORY"]).resolve()
	cmake = os.environ.get("CMAKE") or entries.get("CMAKE_COMMAND") or "cmake"
	keep = Path(args.keep).resolve() if args.keep else None
	base = keep or Path(tempfile.mkdtemp(prefix="janus-dma-list-"))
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

		for disc in DISCS:
			problems = check_disc(run, base, disc)
			failures.extend(f"{disc}: {p}" for p in problems)
			if not problems:
				print(f"ok   {disc}")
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
