#!/usr/bin/env python3
"""
Name:         sound_pcm.py
Description:  Builds sdk/tests/sound, runs the five discs it makes (two sample formats, a mix, and two
              controls) in the native emulator, and checks the audio it writes and the results the program
              leaves in VDP2 VRAM: the samples come out as they were loaded, the level and pan changes
              take effect, and the controls are silent.
Version:      0.1.2
Created:      23-11-2026
Modified:     16-12-2026 (0.1.2: frames counted from power on with the console drive's boot, #832),
              09-12-2026 (0.1.1: the tree's Janus, buildtree.janus_args, #622)
Author:       Sebastian Toyos

Why it is built this way (issue #106): the same SH-2 program is built five times with different SOUND_TEST
defines, so the discs differ only in which samples they play and which commands they send. The reference is
external (the samples' formulas and the manual), so the check is against what the program was given, not
against a second build. Two controls: without the play nothing sounds, and with the 68000 stopped after the
driver is loaded the commands wait in the queue and nothing sounds either, so what sounds is the 68000's doing
and not the SH-2's. Then the check's own controls: real runs checked against what they are not, each of which
must fail. The results are read from the raw VDP2 VRAM dump the emulator writes after
the frames it runs (--dump, as the frame checks take it, #154): the program writes them as it goes, so the
dump at the end has the whole history. The audio is read from the WAV the emulator writes (--audio, #105),
which is 32-bit float stereo at 44,100 Hz, and checked against the samples' formulas.

The test is native only: the native headless's --audio is the only one that writes the WAV, and the check
needs it. The emulator and the BIOS come from sdk/tests/emulator.ini, and --emulator, --config, --bios and
--bios-dir override it.

    py sdk/tests/sound_pcm.py <repository's build of the sdk> [--emulator native|htmlsaturn|PATH]
        [--config INI] [--bios us|eur|jp|PATH] [--bios-dir DIR] [--keep <folder>] [--frames N]

The sdk, the toolchain and the other settings come from the reference's CMakeCache.txt, so the project is
built as the reference was. The cmake to run is the one that configured the reference (its CMAKE_COMMAND):
the first cmake on PATH may be another one, such as an MSYS2 cmake that can't read Windows paths. CMAKE in
the environment overrides it.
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
import sound_analysis

# The WAV's reader is emu/tests/compare/audio_hash.py's (#105), which refuses anything but the --audio
# format: 32-bit float stereo at 44,100 Hz.
sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "emu" / "tests" / "compare"))
from audio_hash import parse_wav  # noqa: E402

# The frames the emulator runs: the program starts after the BIOS boots a Janus disc, near frame 855,
# and needs about 140 frames after that for the commands and the PHASE = DONE write.
RUN_FRAMES = 1580

# The results' offset in vdp2-vram.bin: VDP2_VRAM_ADDR(2, 0), SH-2 address 0x25E40000.
RESULTS_OFFSET = 0x40000

# The results: 32 big-endian longs, as the program writes them.
RESULTS_COUNT = 32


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


def checker_controls(runs, frames, consts):
	"""(name, failures) for each control of the check: a real run checked as what it is not. Where a control
	takes one run's audio, the program's record and sound RAM are another run's, so that only the audio can
	make it fail."""
	l1, r1, res1, ram1, _ = runs[1]
	l2, r2, res2, ram2, _ = runs[2]
	l3, r3, res3, ram3, base3 = runs[3]
	l4, r4, res4, ram4, _ = runs[4]
	check = sound_analysis.check
	controls = []
	controls.append(("the 16-bit sample's audio where the 8-bit one should sound", check(2, l1, r1, frames, res2, ram2, consts)[0]))
	controls.append(("the 8-bit sample's audio where the 16-bit one should sound", check(1, l2, r2, frames, res1, ram1, consts)[0]))
	controls.append(("the 16-bit run with its channels swapped", check(1, r1, l1, frames, res1, ram1, consts)[0]))
	controls.append(("the 16-bit run's audio where the silent control should be silent", check(4, l1, r1, frames, res4, ram4, consts)[0]))
	controls.append(("the silent control's audio where the 16-bit sample should sound", check(1, l4, r4, frames, res1, ram1, consts)[0]))
	controls.append(("the 16-bit sample's audio where the mix should sound", check(3, l1, r1, frames, res3, ram3, consts, base3)[0]))
	# The pitch: the same run, expected one step of FNS higher (OCT -1, FNS 513), 0.05 % faster.
	saved = sound_analysis.STEP16
	sound_analysis.STEP16 = 2 ** -1 * (1024 + 513) / 1024
	try:
		controls.append(("the 16-bit run expected one FNS step higher", check(1, l1, r1, frames, res1, ram1, consts)[0]))
	finally:
		sound_analysis.STEP16 = saved
	# The sample in sound RAM: its bytes swapped, as a copy in the wrong order would leave them.
	swapped = bytearray(ram1)
	a16 = res1[sound_analysis.IDX_ADDR16]
	for k in range(a16, a16 + 2 * sound_analysis.L16, 2):
		swapped[k], swapped[k + 1] = swapped[k + 1], swapped[k]
	controls.append(("the 16-bit run with its sample's bytes swapped in sound RAM", check(1, l1, r1, frames, res1, bytes(swapped), consts)[0]))
	if base3:
		controls.append(("the mix against twice the 16-bit run's gain",
			check(3, l3, r3, frames, res3, ram3, consts, {"g16": 2 * base3["g16"], "g8": base3["g8"]})[0]))
	return controls


def main():
	parser = argparse.ArgumentParser(description="The sound test (issue #106) on the native emulator.")
	parser.add_argument("build", help="the repository's build of the sdk (its CMakeCache.txt)")
	parser.add_argument("--keep", metavar="FOLDER", help="build and run in this folder and keep it")
	parser.add_argument("--frames", type=int, default=RUN_FRAMES, help=f"the frames to run (default {RUN_FRAMES})")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()
	keep = Path(args.keep).resolve() if args.keep else None
	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(f"sound_pcm: {e}")
		return 2
	if run.kind != "native":
		print("sound_pcm: --audio needs the native emulator")
		return 2
	print(f"emulator: {run}")

	build = Path(args.build).resolve()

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
	project = sdk / "tests" / "sound"

	# The constants come from the headers, not from a counter.h: the sound analysis reads them.
	header1 = sdk / "janus" / "libjanus" / "scu" / "bus" / "b" / "scsp" / "scsp" / "sound.h"
	header2 = sdk / "janus" / "libjanus" / "scu" / "bus" / "b" / "scsp" / "scsp.h"
	for header in (header1, header2):
		if not header.is_file():
			print(f"not found: {header}")
			return 1
	consts = {}
	for header in (header1, header2):
		consts.update(sound_analysis.read_defines(header))

	cmake = os.environ.get("CMAKE") or entries.get("CMAKE_COMMAND") or "cmake"

	base = keep if keep else Path(tempfile.mkdtemp(prefix="janus-sound-"))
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

		# The five discs, and every failure printed, so one run shows everything that went wrong.
		failed = False
		info1 = None
		info2 = None
		runs = {}
		for test in (1, 2, 3, 4, 5):
			disc = {1: "sound_pcm16", 2: "sound_pcm8", 3: "sound_mix", 4: "sound_silent", 5: "sound_stopped"}[test]
			cue = base / "build" / f"{disc}.cue"
			if not cue.is_file():
				print(f"FAIL: {cue} was not built")
				failed = True
				continue

			out = base / f"run-{disc}"
			out.mkdir(parents=True, exist_ok=True)
			code, lines, stderr = framecheck.run_emulator(run, cue, args.frames, out / "frame.png", None, out / "dump",
				extra_args=["--audio", str(out / "audio.wav")])
			# The frame itself is not checked here: exit 1 (no frame) still wrote the dump and the audio,
			# which are read below; 2 is a usage or load error.
			if code not in (0, 1):
				print(f"FAIL: {run.kind} on {cue.name}, {args.frames} frames (exit {code})\n" + "\n".join(lines) + f"\n{stderr[-2000:]}")
				failed = True
				continue

			wav_path = out / "audio.wav"
			if not wav_path.is_file():
				print(f"FAIL: {wav_path} was not written")
				failed = True
				continue
			try:
				data_bytes = parse_wav(wav_path)
			except ValueError as e:
				print(f"FAIL: {wav_path.name}: {e}")
				failed = True
				continue
			# The data is 32-bit little-endian floats, left and right interleaved.
			values = struct.unpack(f"<{len(data_bytes) // 4}f", data_bytes)
			left = values[0::2]
			right = values[1::2]

			dump_path = out / "dump" / "sound-ram.bin"
			if not dump_path.is_file():
				print(f"FAIL: {dump_path} was not written")
				failed = True
				continue
			sound_ram = dump_path.read_bytes()
			if len(sound_ram) != consts["SCSP_SOUND_RAM_SIZE"]:
				print(f"FAIL: {dump_path.name} is {len(sound_ram)} bytes, not sound RAM's {consts['SCSP_SOUND_RAM_SIZE']}")
				failed = True
				continue

			vram_path = out / "dump" / "vdp2-vram.bin"
			if not vram_path.is_file():
				print(f"FAIL: {vram_path} was not written")
				failed = True
				continue
			vram = vram_path.read_bytes()
			if len(vram) < RESULTS_OFFSET + RESULTS_COUNT * 4:
				print(f"FAIL: {vram_path.name} is {len(vram)} bytes, not enough for the results at 0x{RESULTS_OFFSET:X}")
				failed = True
				continue
			results = struct.unpack(f">{RESULTS_COUNT}I", vram[RESULTS_OFFSET:RESULTS_OFFSET + RESULTS_COUNT * 4])

			# The check: the constants, the results, and the audio.
			baseline = None
			if test == 3 and info1 and info2 and "gB_left" in info1 and "gB_left" in info2:
				baseline = {"g16": info1["gB_left"], "g8": info2["gB_left"]}
			failures, info = sound_analysis.check(test, list(left), list(right), args.frames, list(results), sound_ram,
				consts, baseline)
			runs[test] = (list(left), list(right), list(results), sound_ram, baseline)
			if test == 1:
				info1 = info
			elif test == 2:
				info2 = info
			print(f"{disc}: " + ", ".join(f"{k} {v:.6g}" if isinstance(v, float) else f"{k} {v}" for k, v in info.items()))
			for failure in failures:
				print(f"FAIL: {disc}: {failure}")
			if failures:
				failed = True

		# The check's own controls: real runs checked against what they are not, each of which must fail. A
		# check that passes one of them would pass a driver that plays the wrong sample, at the wrong pitch,
		# on the wrong side, or nothing at all.
		if all(test in runs for test in (1, 2, 3, 4)):
			for name, failures in checker_controls(runs, args.frames, consts):
				if failures:
					print(f"control: {name}: fails as it must: {failures[0]}")
				else:
					print(f"FAIL: control: {name}: the check passed it")
					failed = True
		else:
			print("FAIL: the check's controls need the runs of tests 1 to 4")
			failed = True

		if failed:
			return 1
		print("sound_pcm: the driver plays what it was given, and the controls are silent")
		return 0
	finally:
		if not keep:
			shutil.rmtree(base, ignore_errors=True)


if __name__ == "__main__":
	sys.exit(main())
