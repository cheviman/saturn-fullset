#!/usr/bin/env python3
"""
Name:         sound_console.py
Description:  Builds sdk/tests/sound_console, runs the disc it makes in the native emulator, and checks the SCSP's
              key ons and the audio against the program's _parts[] table: every part must sound on the speakers as
              its kind says (a tone in both, one, or none of the speakers; the tones' level, place and pitch; the
              CD track's channels; the song's sound), and the program's results in VDP2 VRAM must say it ran to the
              end with nothing refused.
Version:      0.1.2
Created:      27-11-2026
Modified:     16-12-2026 (0.1.2: frames counted from power on with the console drive's boot, #832),
              09-12-2026 (0.1.1: the tree's Janus, buildtree.janus_args, #622)
Author:       Sebastian Toyos

Why it is built this way (issue #13): the test plays a sound disc through the SCSP. The reference is the program's
results (main.c) and the SCSP's key ons (chevoz_headless --scsp-keys, #200). The check is against what the program
was given, not against a second build. The keys are read from the --scsp-keys record the emulator writes (#200),
and the audio from the WAV the emulator writes (--audio, #105). The VDP2 VRAM results are read from the raw dump
the emulator writes after the frames it runs (--dump, #154).

The test is native only: the native headless's --scsp-keys is the only one that writes the record, and the check
needs it. The emulator and the BIOS come from sdk/tests/emulator.ini, and --emulator, --config, --bios and
--bios-dir override it.

    py sdk/tests/sound_console.py <repository's build of the sdk> [--emulator native|htmlsaturn|PATH]
        [--config INI] [--bios us|eur|jp|PATH] [--bios-dir DIR] [--keep <folder>] [--frames N]

The sdk, the toolchain and the other settings come from the reference's CMakeCache.txt, so the project is built as
the reference was. The cmake to run is the one that configured the reference (its CMAKE_COMMAND): the first cmake
on PATH may be another one, such as an MSYS2 cmake that can't read Windows paths. CMAKE in the environment
overrides it.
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
import sound_console_analysis as sca

# The frames the emulator runs: the program starts after the BIOS boots a Janus disc, near frame 855,
# then a 5 s countdown and the parts' 4080 frames.
RUN_FRAMES = 6180

# The results' offset in vdp2-vram.bin: VDP2_VRAM_ADDR(2, 0), SH-2 address 0x25E40000.
RESULTS_OFFSET = 0x40000

# The CD track's parameters: 1128 sectors of 588 stereo samples (a CD-DA sector: 2352 bytes, 588 samples of two
# 16-bit channels). 1128 sectors is 663,264 samples, 15.04 s, a whole number of both periods and of sectors
# (lcm(144, 588) = 7056 samples, 12 sectors, times 94): the track's three CD parts take 12 s.
TRACK_SECTORS = 1128
SECTOR_SAMPLES = 588
CD_LOW_PERIOD = 144
CD_HIGH_PERIOD = 36
CD_PEAK = 12000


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


def triangle(n, period, peak):
	"""Sample n of a triangle of period samples (a multiple of 4): from 0 up to peak, down to -peak and back, in
	integer math, so the track is the same bytes on every system (make_tones.py's shape)."""
	q = period // 4
	k = n % period
	if k < q:
		return k * peak // q
	if k < 3 * q:
		return (2 * q - k) * peak // q
	return (k - 4 * q) * peak // q


def write_track(path):
	"""Writes the audio track into path: TRACK_SECTORS sectors of SECTOR_SAMPLES stereo samples, 16-bit signed
	little-endian, left first (saturn_add_disc's AUDIO_TRACKS format): the low triangle on the left, the high one on
	the right."""
	with open(path, "wb") as f:
		for n in range(TRACK_SECTORS * SECTOR_SAMPLES):
			f.write(struct.pack("<hh", triangle(n, CD_LOW_PERIOD, CD_PEAK), triangle(n, CD_HIGH_PERIOD, CD_PEAK)))


def mapped(parts, mapping, first_only=False):
	"""The parts' kinds with those in mapping replaced (only the first one found, with first_only): the wrong
	expectations of a control."""
	kinds = []
	for part in parts:
		k = part["kind"]
		if k in mapping:
			kinds.append(mapping[k])
			if first_only:
				mapping = {}
		else:
			kinds.append(k)
	return kinds


def main():
	parser = argparse.ArgumentParser(description="The sound console test (issue #13) on the native emulator.")
	parser.add_argument("build", help="the repository's build of the sdk (its CMakeCache.txt)")
	parser.add_argument("--keep", metavar="FOLDER", help="build and run in this folder and keep it")
	parser.add_argument("--frames", type=int, default=RUN_FRAMES, help=f"the frames to run (default {RUN_FRAMES})")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()
	keep = Path(args.keep).resolve() if args.keep else None
	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(f"sound_console: {e}")
		return 2
	if run.kind != "native":
		print("sound_console: --scsp-keys needs the native emulator")
		return 2
	print(f"emulator: {run}")

	# The WAV's reader is emu/tests/compare/audio_hash.py's (#105), which refuses anything but the --audio
	# format: 32-bit float stereo at 44,100 Hz.
	sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "emu" / "tests" / "compare"))
	from audio_hash import parse_wav  # noqa: E402

	build = Path(args.build).resolve()

	cache = build / "CMakeCache.txt"
	if not cache.is_file():
		print(f"not found: {cache}")
		return 1
	entries = read_cache(cache)

	for name in ("CMAKE_HOME_DIRECTORY", "CMAKE_TOOLCHAIN_FILE", "CMAKE_GENERATOR"):
		if not entries.get(name):
			print(f"FAIL: {name} not in CMakeCache.txt")
			return 1
	sdk = Path(entries["CMAKE_HOME_DIRECTORY"])
	project = sdk / "tests" / "sound_console"

	cmake = os.environ.get("CMAKE") or entries.get("CMAKE_COMMAND") or "cmake"

	base = keep if keep else Path(tempfile.mkdtemp(prefix="janus-sound-console-"))
	base.mkdir(parents=True, exist_ok=True)
	try:
		# Write the audio track
		track_path = base / "track.raw"
		write_track(track_path)

		configure = [cmake, "-S", str(project), "-B", str(base / "build"),
			"-G", entries["CMAKE_GENERATOR"],
			"--toolchain", entries["CMAKE_TOOLCHAIN_FILE"],
			f"-DSATURN_SDK={sdk.as_posix()}",
			"-DSATURN_BUILD_SAMPLES=OFF", "-DSATURN_BUILD_TESTS=OFF",
			f"-DSOUND_CONSOLE_TRACK={track_path.as_posix()}"]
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

		cue = base / "build" / "sound_console.cue"
		if not cue.is_file():
			print(f"FAIL: {cue} was not built")
			return 1

		out = base / "run"
		out.mkdir(parents=True, exist_ok=True)

		code, lines, stderr = framecheck.run_emulator(run, cue, args.frames, out / "frame.png", None, out / "dump",
			extra_args=["--scsp-keys", str(out / "keys.txt"), "--audio", str(out / "audio.wav")])
		if code not in (0, 1):
			print(f"FAIL: {run.kind} on {cue.name}, {args.frames} frames (exit {code})\n"
				+ "\n".join(lines) + f"\n{stderr[-2000:]}")
			return 1

		keys_path = out / "keys.txt"
		if not keys_path.is_file():
			print(f"FAIL: {keys_path} was not written")
			return 1
		keys_text = keys_path.read_text(encoding="utf-8", errors="replace")

		wav_path = out / "audio.wav"
		if not wav_path.is_file():
			print(f"FAIL: {wav_path} was not written")
			return 1
		try:
			data_bytes = parse_wav(wav_path)
		except ValueError as e:
			print(f"FAIL: {wav_path.name}: {e}")
			return 1
		values = struct.unpack(f"<{len(data_bytes) // 4}f", data_bytes)
		left = list(values[0::2])
		right = list(values[1::2])

		vram_path = out / "dump" / "vdp2-vram.bin"
		if not vram_path.is_file():
			print(f"FAIL: {vram_path} was not written")
			return 1
		vram = vram_path.read_bytes()
		if len(vram) < RESULTS_OFFSET:
			print(f"FAIL: {vram_path.name} is {len(vram)} bytes, not enough for the results at 0x{RESULTS_OFFSET:X}")
			return 1
		vram_results = vram[RESULTS_OFFSET:]

		res = sca.results_of(vram_results)
		keys = sca.parse_keys(keys_text)
		failures = sca.analyse(res, keys, left, right)

		if failures:
			for f in failures:
				print(f"FAIL: {f}")
			print("FAIL")
			return 1

		for i, part in enumerate(res["parts"]):
			kind = part["kind"]
			name = sca.KIND_NAMES.get(kind, f"kind {kind}")
			print(f"part {i + 1}: {name} from frame {part['start']} for {part['frames']} frames")
		print(f"sent {res['sent']} done {res['done']} refused {res['refused']}")

		# The controls: the run's own audio and results, with one thing wrong each; every one must fail.
		parts = res["parts"]
		controls = [
			("left and right swapped", sca.analyse(res, keys, right, left)),
		]
		for name, mapping, first_only in (
				("LEFT and RIGHT expected the other way", {sca.KIND_LEFT: sca.KIND_RIGHT, sca.KIND_RIGHT: sca.KIND_LEFT}, False),
				("the CD's low and high expected the other way", {sca.KIND_CD_LOW: sca.KIND_CD_HIGH, sca.KIND_CD_HIGH: sca.KIND_CD_LOW}, False),
				("the PCM mix's sides swapped", {sca.KIND_PCM_MIX: sca.KIND_PCM_MIX_SWAPPED}, False),
				("the CD's sides swapped", {sca.KIND_CD_SIDES: sca.KIND_CD_SIDES_SWAPPED}, False),
				("every silence expected to sound", {sca.KIND_SILENT: sca.KIND_SOUND}, False),
				("every sound expected silent", {sca.KIND_SOUND: sca.KIND_SILENT}, False),
				("the left-only part as half the one before", {sca.KIND_LEFT: sca.KIND_HALF}, True)):
			controls.append((name, sca.analyse(res, keys, left, right, kinds=mapped(parts, mapping, first_only))))

		passed = [name for name, fails in controls if not fails]
		for name, fails in controls:
			print(f"control: {name}: fails, as it must" if fails else f"FAIL: control {name} passed")
		if passed:
			print(f"FAIL ({len(passed)})")
			return 1

		if keep:
			print(f"disc files in {base / 'build'}:")
			for f in (base / "build" / "sound_console.cue", base / "build" / "sound_console.iso", *sorted((base / "build").glob("sound_console-??.bin"))):
				if f.exists():
					print(f"  {f}")
			print("copy them into E:/SAROO/ISO/sound_console/ (the cue names its track beside itself)")

		print("PASS")
		return 0
	finally:
		if not keep:
			shutil.rmtree(base, ignore_errors=True)


if __name__ == "__main__":
	sys.exit(main())