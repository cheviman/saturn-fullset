#!/usr/bin/env python3
"""
Name:         m68k_counter.py
Description:  Builds sdk/tests/m68k, runs the two discs it makes (one starts the 68000 with SMPC's SNDON,
              the other is the control) in one of two emulators, and checks the counter the 68000 writes in
              sound RAM: it advances with SNDON and stays still without it.
Version:      0.1.0
Created:      21-11-2026
Modified:     21-11-2026
Author:       Sebastian Toyos

Why it is built this way (issue #104): the same 68000 program is embedded in two SH-2 discs that differ only
in the SMPC call that starts the sound CPU, so a counter that advances in one and stands still in the other is
the 68000 running and the 68000 stopped, and nothing else. The counter is read from the raw sound RAM dump the
emulator writes for each frame: every frame from FIRST_FRAME to LAST_FRAME is dumped by a run of its own, so
the counter is read frame after frame and not only at the ends. The program's copy is checked in every dump, so
a still counter in the control means the 68000 did not run, not that nothing was loaded. The program is built
by saturn_add_m68k_program into a flat binary, so its first longword is the reset stack pointer and the second
the reset program counter: both are checked before the emulator is run.

The test is the same against either emulator: the native saturn_headless doesn't boot a Janus disc yet (#134),
and htmlsaturn is the reference the native emulator is ported from, so the same check against both says whether
the 68000 runs and whether the two emulators agree.

    py sdk/tests/m68k_counter.py <repository's build of the sdk> <bios file> (--headless <saturn_headless> | --htmlsaturn <htmlsaturn folder>) [--keep <folder>]

The sdk, the toolchain and the other settings come from the reference's CMakeCache.txt, so the project is built
as the reference was. The cmake to run is the one that configured the reference (its CMAKE_COMMAND): the first
cmake on PATH may be another one, such as an MSYS2 cmake that can't read Windows paths. CMAKE in the
environment overrides it.
"""

import os
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path


# Sound RAM, 512 KB, as the emulator gives it (emu/src/m68k/m68k.cpp's mask 0x7FFFF) and the link script
# sdk/cmake/m68k-sound-ram.ld.
SOUND_RAM_SIZE = 0x80000

# Frames after the program has started: htmlsaturn's headless runs the program from about frame 600 with the
# US BIOS, so by 1100 the copy is done and the counter has run for a few hundred frames; five frames in a row
# show it moving frame after frame (it adds about 3,800 a frame in htmlsaturn, 21-11-2026).
FIRST_FRAME = 1100
LAST_FRAME = 1104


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


def main():
	args = sys.argv[1:]
	keep = None
	if "--keep" in args:
		i = args.index("--keep")
		if i + 1 >= len(args):
			print("--keep needs a folder")
			return 2
		keep = Path(args[i + 1]).resolve()
		del args[i:i + 2]

	# Exactly one emulator: the native saturn_headless or htmlsaturn's JS one.
	headless = None
	htmlsaturn = None
	for option in ("--headless", "--htmlsaturn"):
		if option not in args:
			continue
		i = args.index(option)
		if i + 1 >= len(args):
			print(f"{option} needs a path")
			return 2
		value = Path(args[i + 1]).resolve()
		if option == "--headless":
			headless = value
		else:
			htmlsaturn = value
		del args[i:i + 2]

	if len(args) != 2 or (headless is None) == (htmlsaturn is None):
		print(f"usage: {sys.argv[0]} <repository's build of the sdk> <bios file> (--headless <saturn_headless> | --htmlsaturn <htmlsaturn folder>) [--keep <folder>]")
		return 2

	build = Path(args[0]).resolve()
	bios = Path(args[1]).resolve()

	cache = build / "CMakeCache.txt"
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
	project = sdk / "tests" / "m68k"
	if headless is not None:
		if not headless.is_file():
			print(f"not found: {headless}")
			return 1
	elif not htmlsaturn.is_dir():
		print(f"not found: {htmlsaturn}")
		return 1
	if not bios.is_file():
		print(f"not found: {bios}")
		return 1

	# The counter's address, where the program writes and this script reads: counter.h is its one source.
	header = project / "counter.h"
	if not header.is_file():
		print(f"not found: {header}")
		return 1
	match = re.search(r"#define\s+M68K_COUNTER_ADDR\s+(0x[0-9A-Fa-f]+)",
		header.read_text(encoding="utf-8", errors="replace"))
	if not match:
		print(f"FAIL: M68K_COUNTER_ADDR not in {header}")
		return 1
	counter_addr = int(match.group(1), 16)

	cmake = os.environ.get("CMAKE") or entries.get("CMAKE_COMMAND") or "cmake"

	base = keep if keep else Path(tempfile.mkdtemp(prefix="janus-m68k-"))
	base.mkdir(parents=True, exist_ok=True)
	try:
		configure = [cmake, "-S", str(project), "-B", str(base / "build"),
			"-G", entries["CMAKE_GENERATOR"],
			"--toolchain", entries["CMAKE_TOOLCHAIN_FILE"],
			f"-DSATURN_SDK={sdk.as_posix()}",
			"-DSATURN_BUILD_SAMPLES=OFF"]
		for name in ("CMAKE_MAKE_PROGRAM", "CMAKE_BUILD_TYPE", "SATURN_HOST_TOOLS", "SATURN_TOOLCHAIN", "LIBYAUL_IP_DIR"):
			if entries.get(name):
				configure.append(f"-D{name}={entries[name]}")
		# The 68000 toolchain is the one setting the reference's cache may not carry: it comes from the
		# environment when the 68000 compiler is somewhere else.
		if os.environ.get("SATURN_M68K_TOOLCHAIN"):
			configure.append(f"-DSATURN_M68K_TOOLCHAIN={os.environ['SATURN_M68K_TOOLCHAIN']}")

		for cmd in (configure, [cmake, "--build", str(base / "build")]):
			r = subprocess.run(cmd, capture_output=True, text=True)
			if r.returncode:
				print(f"FAIL: {' '.join(cmd)} (exit {r.returncode})\n{r.stdout[-4000:]}\n{r.stderr[-4000:]}")
				return 1

		# The 68000 program as saturn_add_m68k_program built it: a flat binary loaded at sound RAM 0, so
		# its first two longwords are the vectors the 68000 reads when it leaves reset.
		binary_path = base / "build" / "counter.m68k" / "counter.bin"
		if not binary_path.is_file():
			print(f"FAIL: {binary_path} was not built")
			return 1
		binary = binary_path.read_bytes()
		if len(binary) % 2:
			print(f"FAIL: counter.bin is {len(binary)} bytes, not a whole number of 68000 words")
			return 1
		if len(binary) > counter_addr:
			print(f"FAIL: counter.bin is {len(binary)} bytes, past M68K_COUNTER_ADDR 0x{counter_addr:X}")
			return 1
		if len(binary) < 8:
			print(f"FAIL: counter.bin is {len(binary)} bytes, too short for the reset vector table")
			return 1
		stack = int.from_bytes(binary[0:4], "big")
		if stack != SOUND_RAM_SIZE:
			print(f"FAIL: the reset stack pointer is 0x{stack:X}, not the top of sound RAM 0x{SOUND_RAM_SIZE:X}")
			return 1
		reset = int.from_bytes(binary[4:8], "big")
		if not (8 <= reset < len(binary)):
			print(f"FAIL: the reset program counter is 0x{reset:X}, not within [8, {len(binary)})")
			return 1

		# Both discs, and every failure printed, so one run shows everything that went wrong.
		failed = False
		for disc, runs in (("m68k_counter", True), ("m68k_counter_control", False)):
			cue = base / "build" / f"{disc}.cue"
			if not cue.is_file():
				print(f"FAIL: {cue} was not built")
				failed = True
				continue

			# One emulator run per frame, each in an empty folder of its own: the emulator writes its
			# sound RAM dump in its cwd, and this way each dump is that frame's.
			frames = list(range(FIRST_FRAME, LAST_FRAME + 1))
			counters = {}
			ran = True
			for frame in frames:
				cwd = base / f"run-{disc}-{frame}"
				cwd.mkdir(parents=True, exist_ok=True)
				if headless is not None:
					cmd = [str(headless), str(cue), str(LAST_FRAME + 1), str(bios), "--trace", str(frame)]
					dump_name = f"sr_cpp_{frame}.bin"
				else:
					cmd = ["node", str(sdk.parent / "emu" / "tests" / "compare" / "trace.mjs"),
						str(htmlsaturn), str(cue), str(LAST_FRAME + 1), str(bios), str(frame)]
					dump_name = f"sr_js_{frame}.bin"
				try:
					r = subprocess.run(cmd, capture_output=True, text=True, timeout=600, cwd=str(cwd))
				except subprocess.TimeoutExpired:
					print(f"FAIL: {' '.join(cmd)} timed out after 600 s")
					failed = True
					ran = False
					break
				if r.returncode:
					print(f"FAIL: {' '.join(cmd)} (exit {r.returncode})\n{r.stderr[-2000:]}")
					failed = True
					ran = False
					break
				dump_path = cwd / dump_name
				if not dump_path.is_file():
					print(f"FAIL: {dump_path} was not written")
					failed = True
					ran = False
					break
				dump = dump_path.read_bytes()
				if len(dump) != SOUND_RAM_SIZE:
					print(f"FAIL: {dump_path.name} is {len(dump)} bytes, not sound RAM's {SOUND_RAM_SIZE} ({SOUND_RAM_SIZE // 1024} KB)")
					failed = True
					ran = False
					break
				# The copy first: it is what makes a still counter in the control mean the 68000 did not
				# run, not that nothing was loaded.
				if dump[:len(binary)] != binary:
					print(f"FAIL: the 68000 program is not in sound RAM at frame {frame}")
					failed = True
				counters[frame] = int.from_bytes(dump[counter_addr:counter_addr + 4], "big")
			if not ran:
				continue

			values = [counters[frame] for frame in frames]
			if runs:
				if values[0] <= 0:
					print(f"FAIL: {disc}: the counter is {values[0]} at frame {FIRST_FRAME}, it never ran")
					failed = True
				# Frame after frame: the counter has to be past the one before it at every step.
				for before, after, c_before, c_after in zip(frames, frames[1:], values, values[1:]):
					if c_after <= c_before:
						print(f"FAIL: {disc}: the counter is {c_after} at frame {after}, not past the {c_before} of frame {before}")
						failed = True
						break
			else:
				# Still: every frame's counter is the first frame's.
				for frame, value in zip(frames, values):
					if value != values[0]:
						print(f"FAIL: {disc}: the counter is {value} at frame {frame}, not the {values[0]} of frame {FIRST_FRAME}: the 68000 ran without SNDON")
						failed = True
						break

			print(f"{disc}: counter " + ", ".join(str(value) for value in values) + f" at frames {FIRST_FRAME}-{LAST_FRAME}: " + ("runs" if runs else "still"))

		if failed:
			return 1
		print("m68k_counter: the 68000 runs with SNDON and stays still without it")
		return 0
	finally:
		if not keep:
			shutil.rmtree(base, ignore_errors=True)


if __name__ == "__main__":
	sys.exit(main())
