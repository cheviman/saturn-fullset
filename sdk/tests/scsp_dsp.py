#!/usr/bin/env python3
"""
Name:         scsp_dsp.py
Description:  Builds sdk/tests/scsp_dsp and runs its two discs on the emulator (#973): scsp_init() must leave the SCSP's
              DSP stopped, so sound RAM filled with a pattern is whole 300 fields later; and the control, the same
              program with the BIOS's DSP program left running, must come out changed at 0x30000 to 0x3FFFF.
Version:      0.1.0
Created:      22-12-2026
Modified:     22-12-2026
Author:       Sebastian Toyos

Why it is built this way (#973): the BIOS leaves its effects program running in the DSP, which SNDOFF doesn't stop, and
the program writes a ring buffer of 64 KB at 0x30000 of sound RAM. scsp_init() stopped the 68000 and left the DSP, and
the OutRunners port, which fills sound RAM from the disc, played noise for days. So the disc fills the whole of sound
RAM, leaves it alone and compares all of it, and the judge is its own pattern, not what the emulator gives.

Sound RAM is read twice: by the program, which counts the bytes that aren't the pattern's, and here, from the dump at
the end of the run, with the pattern worked out again. Both must say the same: none in the test, and in the control
only bytes of the ring buffer, and most of it.

A run where the DSP had no program at the start proves nothing, so it fails: the discs are started through the BIOS,
which is what leaves the program. The program counts the DSP's steps before scsp_init() and after it.

The control does what scsp_init() did before #973, line for line. It must change at least CONTROL_CHANGED_MIN of the
ring's 65,536 bytes: what was measured on the native is 65,375 between two frames (BIOS 1.00a (U), scsp_dsp.c) and
64,954 against sdk/tests/sound's fill, a byte in 256 or so being the same by chance.

The test runs as the frame checks run (framecheck.py): the emulator and the BIOS come from sdk/tests/emulator.ini, and
--emulator, --config, --bios and --bios-dir override it.

    py sdk/tests/scsp_dsp.py <repository's build of the sdk> [--keep <folder>] [--emulator native|htmlsaturn|PATH]
        [--config INI] [--bios us|eur|jp|PATH] [--bios-dir DIR]

With --keep the discs stay in <folder>/build (scsp_dsp.cue and scsp_dsp_control.cue), for the console. The sdk, the
toolchain and the other settings come from the reference's CMakeCache.txt, so the project is built as the reference was.
The cmake to run is the one that configured the reference (its CMAKE_COMMAND); CMAKE in the environment overrides it.
"""

import argparse
import os
import shutil
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

import buildlog
import buildtree
import framecheck
from frt_perf import read_cache
from sh2_cache import read_header

# 512 KB, the size of vdp2-vram.bin in the dump.
VDP2_VRAM_SIZE = 0x80000

# The program starts near frame 855, after the BIOS; it fills 256K words (18.54 cycles a word on the console, #117),
# waits 300 fields and reads them back (49.48 cycles a word): some 25, 300 and 50 fields, with the loops. The rest is
# room for a slower build (Debug's -Og).
FRAMES = 1500

# The bytes of the ring buffer the control must find changed, of 65,536: below the two measures of the docstring.
CONTROL_CHANGED_MIN = 60000

DISC = "scsp_dsp"
CONTROL = "scsp_dsp_control"


def pattern(h):
	"""Sound RAM as main.c's _pattern() fills it, big-endian."""
	step, shift, odd = h["SDT_PATTERN_STEP"], h["SDT_PATTERN_SHIFT"], h["SDT_PATTERN_ODD"]
	return struct.pack(f">{h['SDT_RAM_WORDS']}H",
		*((((w * step & 0xFFFFFFFF) >> shift) | odd) & 0xFFFF for w in range(h["SDT_RAM_WORDS"])))


def changed_bytes(ram, want, h):
	"""The bytes of ram that aren't want's, as the program's record gives them: (changed, in the ring, first, last)."""
	wrong = [i for i, (a, b) in enumerate(zip(ram, want)) if a != b]
	in_ring = sum(1 for i in wrong if h["SDT_RING_FIRST"] <= i < h["SDT_RING_END"])
	return len(wrong), in_ring, wrong[0] if wrong else None, wrong[-1] if wrong else None


def changed_text(found):
	changed, in_ring, first, last = found
	if not changed:
		return "0 bytes changed"
	return f"{changed} bytes changed, first 0x{first:05X}, last 0x{last:05X}, {in_ring} of them in the BIOS's ring buffer"


def run_disc(run, base, name, h, want):
	"""Runs the disc once. Returns (the steps before, the steps after, what the program found, what the dump shows), or
	the reason there is nothing to judge, as a string."""
	cue = base / "build" / f"{name}.cue"
	if not cue.is_file():
		return f"{cue} was not built"
	out = base / f"run-{name}"
	out.mkdir(parents=True, exist_ok=True)
	code, lines, stderr = framecheck.run_emulator(run, cue, FRAMES, out / "frame.png", None, out / "dump")
	if code not in (0, 1):
		return f"{run.kind} on {cue.name}, {FRAMES} frames (exit {code})\n" + "\n".join(lines) + f"\n{stderr[-2000:]}"
	dumps = {}
	for file, size in (("vdp2-vram.bin", VDP2_VRAM_SIZE), ("sound-ram.bin", h["SDT_RAM_BYTES"])):
		path = out / "dump" / file
		if not path.is_file() or path.stat().st_size != size:
			return f"no {file} of {size} bytes in the dump"
		dumps[file] = path.read_bytes()
	record = struct.unpack_from(f">{h['SDT_RECORD_WORDS']}I", dumps["vdp2-vram.bin"], h["SDT_RECORD_OFFSET"])
	if record[h["SDT_W_DONE"]] != h["SDT_DONE"]:
		return f"the program didn't finish in {FRAMES} frames: done 0x{record[h['SDT_W_DONE']]:08X}"
	address = lambda w: None if record[w] == h["SDT_NONE"] else record[w]  # noqa: E731
	found = (record[h["SDT_W_CHANGED"]], record[h["SDT_W_IN_RING"]], address(h["SDT_W_FIRST"]), address(h["SDT_W_LAST"]))
	return (record[h["SDT_W_STEPS_BEFORE"]], record[h["SDT_W_STEPS_AFTER"]], found,
		changed_bytes(dumps["sound-ram.bin"], want, h))


def judge(before, after, readings, h, control):
	"""What is wrong with a run, a line each; none when it is right. readings is (who read it, what it found) twice."""
	fails = []
	if before == 0:
		fails.append("the DSP had no program at the start, so the run proves nothing: is it started through the BIOS?")
	if control and after != before:
		fails.append(f"the DSP's program was not left as it was: {before} steps before, {after} after")
	if not control and after != 0:
		fails.append(f"scsp_init() left {after} steps in the DSP's program")
	for who, (changed, in_ring, _, _) in readings:
		if not control and changed != 0:
			fails.append(f"{who}: {changed} bytes of sound RAM changed")
		if control and changed != in_ring:
			fails.append(f"{who}: {changed - in_ring} bytes changed outside 0x{h['SDT_RING_FIRST']:05X}-"
				f"0x{h['SDT_RING_END'] - 1:05X}")
		if control and in_ring < CONTROL_CHANGED_MIN:
			fails.append(f"{who}: {in_ring} bytes of the ring buffer changed, not {CONTROL_CHANGED_MIN} or more")
	return fails


def main():
	parser = argparse.ArgumentParser(description="The SCSP's DSP stopped by scsp_init() (#973), and its control.")
	parser.add_argument("build", help="the repository's build of the sdk (its CMakeCache.txt)")
	parser.add_argument("--keep", metavar="FOLDER", help="build and run in this folder and keep it")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()
	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(f"scsp_dsp: {e}")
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
	project = sdk / "tests" / "scsp_dsp"
	header = project / "scsp_dsp_test.h"
	if not header.is_file():
		print(f"not found: {header}")
		return 1
	try:
		h = read_header(header, "SDT_")
	except ValueError as e:
		print(f"FAIL: {e}")
		return 1

	cmake = os.environ.get("CMAKE") or entries.get("CMAKE_COMMAND") or "cmake"
	keep = Path(args.keep).resolve() if args.keep else None
	base = keep if keep else Path(tempfile.mkdtemp(prefix="janus-scsp-dsp-"))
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

		want = pattern(h)
		failed = []
		for name in (DISC, CONTROL):
			control = name == CONTROL
			result = run_disc(run, base, name, h, want)
			if isinstance(result, str):
				print(f"FAIL {name}: {result}")
				failed.append(name)
				continue
			before, after, found, dumped = result
			print(f"{name}: DSP steps {before} before, {after} after")
			print(f"{name}: the program, after {h['SDT_FIELDS']} fields: {changed_text(found)}")
			print(f"{name}: the dump, at frame {FRAMES}: {changed_text(dumped)}")
			fails = judge(before, after, (("the program", found), ("the dump", dumped)), h, control)
			for fail in fails:
				print(f"FAIL {name}: {fail}")
			if fails:
				failed.append(name)
			elif control:
				print("control: caught, the DSP left running writes its ring buffer and nothing else")
		print("scsp_dsp: " + ("FAIL (" + ", ".join(failed) + ")" if failed else "PASS"))
		return 1 if failed else 0
	finally:
		if not keep:
			shutil.rmtree(base, ignore_errors=True)


if __name__ == "__main__":
	sys.exit(main())
