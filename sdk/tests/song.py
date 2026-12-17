#!/usr/bin/env python3
"""
Name:         song.py
Description:  Builds sdk/tests/song, runs the four discs it makes in the native emulator, and checks the SCSP's
              key ons and offs against the song the files ask for, the sound RAM, the VDP2 VRAM results, and the
              audio: the notes come out at their times, pitches, levels, places, loops and samples, the tempo set
              while the song plays scales the times after it, and the tracks turned off have their notes keyed off;
              and what changes a sounding note (#203): track 5's pitch bends, sustain pedal, fade and pan reach the
              slots of the notes they change, in their releases too (#208: the bell bent and faded in its 2 s
              release), and nothing else does.
Version:      0.3.2
Created:      25-11-2026
Modified:     16-12-2026 (0.3.2: frames counted from power on with the console drive's boot, #832),
              09-12-2026 (0.3.1: the tree's Janus, buildtree.janus_args, #622)
Author:       Sebastian Toyos

Why it is built this way (issue #107): the test plays a song through the SCSP's slots. The reference is external:
the notes are the .mid and .sf2 read by song_reference.py, the slot's words are the SCSP's manual, and the song's
clock is scsp/song.h. The check is against what the program was given, not against a second build. The four discs
run concurrently to save time, then are checked in order. The keys are read from the --scsp-keys record the
emulator writes (#200), the sound RAM and the VDP2 VRAM results from the raw dumps the emulator writes after the
frames it runs (--dump, as the frame checks take it, #154), and the audio from the WAV the emulator writes
(--audio, #105).

The test is native only: the native headless's --scsp-keys is the only one that writes the record, and the check
needs it. The emulator and the BIOS come from sdk/tests/emulator.ini, and --emulator, --config, --bios and
--bios-dir override it.

    py sdk/tests/song.py <repository's build of the sdk> [--emulator native|htmlsaturn|PATH]
        [--config INI] [--bios us|eur|jp|PATH] [--bios-dir DIR] [--keep <folder>] [--frames N]

The sdk, the toolchain and the other settings come from the reference's CMakeCache.txt, so the project is built as
the reference was. The cmake to run is the one that configured the reference (its CMAKE_COMMAND): the first cmake
on PATH may be another one, such as an MSYS2 cmake that can't read Windows paths. CMAKE in the environment
overrides it.
"""

import argparse
import copy
import os
import shutil
import struct
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

import buildlog
import buildtree
import framecheck
import song_analysis
import song_reference

# The frames the emulator runs: the program starts after the BIOS boots a Janus disc, near frame 855,
# and the song lasts 9.6 s (576 frames) as written.
RUN_FRAMES = 2180

# The results' offset in vdp2-vram.bin: VDP2_VRAM_ADDR(2, 0), SH-2 address 0x25E40000.
RESULTS_OFFSET = 0x40000

# The results: 22 big-endian longs, as the program writes them.
RESULTS_COUNT = 22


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
	parser = argparse.ArgumentParser(description="The song test (issue #107) on the native emulator.")
	parser.add_argument("build", help="the repository's build of the sdk (its CMakeCache.txt)")
	parser.add_argument("--keep", metavar="FOLDER", help="build and run in this folder and keep it")
	parser.add_argument("--frames", type=int, default=RUN_FRAMES, help=f"the frames to run (default {RUN_FRAMES})")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()
	keep = Path(args.keep).resolve() if args.keep else None
	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(f"song: {e}")
		return 2
	if run.kind != "native":
		print("song: --scsp-keys needs the native emulator")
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
	project = sdk / "tests" / "song"

	cmake = os.environ.get("CMAKE") or entries.get("CMAKE_COMMAND") or "cmake"

	base = keep if keep else Path(tempfile.mkdtemp(prefix="janus-song-"))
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

		discs = {1: "song_play", 2: "song_tempo", 3: "song_tracks", 4: "song_control", 5: "song_feed"}
		runs = {}
		failed = False

		def run_disc(test, disc_name):
			out = base / f"run-{disc_name}"
			out.mkdir(parents=True, exist_ok=True)
			cue = base / "build" / f"{disc_name}.cue"
			if not cue.is_file():
				return test, None, f"{cue} was not built"

			code, lines, stderr = framecheck.run_emulator(run, cue, args.frames, out / "frame.png", None, out / "dump",
				extra_args=["--scsp-keys", str(out / "keys.txt"), "--audio", str(out / "audio.wav")])
			if code not in (0, 1):
				return test, None, (f"{run.kind} on {cue.name}, {args.frames} frames (exit {code})\n"
					+ "\n".join(lines) + f"\n{stderr[-2000:]}")

			keys_path = out / "keys.txt"
			if not keys_path.is_file():
				return test, None, f"{keys_path} was not written"
			keys_text = keys_path.read_text(encoding="utf-8", errors="replace")

			wav_path = out / "audio.wav"
			if not wav_path.is_file():
				return test, None, f"{wav_path} was not written"
			try:
				data_bytes = parse_wav(wav_path)
			except ValueError as e:
				return test, None, f"{wav_path.name}: {e}"
			values = struct.unpack(f"<{len(data_bytes) // 4}f", data_bytes)
			left = list(values[0::2])
			right = list(values[1::2])

			dump_path = out / "dump" / "sound-ram.bin"
			if not dump_path.is_file():
				return test, None, f"{dump_path} was not written"
			sound_ram = dump_path.read_bytes()

			vram_path = out / "dump" / "vdp2-vram.bin"
			if not vram_path.is_file():
				return test, None, f"{vram_path} was not written"
			vram = vram_path.read_bytes()
			if len(vram) < RESULTS_OFFSET + RESULTS_COUNT * 4:
				return test, None, f"{vram_path.name} is {len(vram)} bytes, not enough for the results at 0x{RESULTS_OFFSET:X}"
			vram_results = vram[RESULTS_OFFSET:RESULTS_OFFSET + RESULTS_COUNT * 4]

			return test, (keys_text, sound_ram, vram_results, left, right), None

		with ThreadPoolExecutor(max_workers=2) as executor:
			futures = [executor.submit(run_disc, t, d) for t, d in discs.items()]
			for future in futures:
				test, data, err = future.result()
				if err:
					print(f"FAIL {test}: {err}")
					failed = True
				else:
					runs[test] = data

		if not all(t in runs for t in discs):
			print("FAIL")
			return 1

		mid_path = project / "song.mid"
		sf2_path = project / "song.sf2"
		if not mid_path.is_file() or not sf2_path.is_file():
			print(f"FAIL: {mid_path} or {sf2_path} not found")
			return 1
		ref = song_reference.expected(mid_path, sf2_path)

		n_failures = 0

		for test in (1, 2, 3, 4, 5):
			disc_name = discs[test]
			keys_text, sound_ram, vram_results, left, right = runs[test]
			keys = song_analysis.parse_keys(keys_text)
			fails = song_analysis.analyse(test, ref, keys, sound_ram, vram_results, (left, right))
			if fails:
				for f in fails:
					print(f"FAIL {disc_name}: {f}")
				n_failures += len(fails)
				failed = True
			else:
				print(f"{disc_name}: ok")

		# Do the notes move when a feed plays (#17)? Where each key on and off falls in its tick, the song alone and
		# with the feed: the same events in the same order.
		lat_play = song_analysis.latencies(song_analysis.parse_keys(runs[1][0]), runs[1][2])
		lat_feed = song_analysis.latencies(song_analysis.parse_keys(runs[5][0]), runs[5][2])
		if [(slot, on) for _, slot, on in lat_play] != [(slot, on) for _, slot, on in lat_feed]:
			print(f"FAIL song_feed: its {len(lat_feed)} key ons and offs aren't song_play's {len(lat_play)} in order")
			n_failures += 1
			failed = True
		else:
			diffs = [f - p for (p, _, _), (f, _, _) in zip(lat_play, lat_feed)]
			hist = {}
			for d in diffs:
				hist[d] = hist.get(d, 0) + 1
			print(f"song_feed: {len(diffs)} key ons and offs; samples into the tick: song_play {min(p for p, _, _ in lat_play)}"
				f" to {max(p for p, _, _ in lat_play)}, song_feed {min(f for f, _, _ in lat_feed)} to {max(f for f, _, _ in lat_feed)};"
				f" song_feed minus song_play: " + ", ".join(f"{d:+d} x{n}" for d, n in sorted(hist.items())))

		if all(t in runs for t in (1, 2, 3, 4)):
			controls = []

			# 1. the as-written run held to the tempo test's expectations
			controls.append(("as-written held to tempo expectations",
				song_analysis.analyse(1, ref, song_analysis.parse_keys(runs[1][0]), runs[1][1], runs[1][2], (runs[1][3], runs[1][4]), expect=2)))

			# 2. the tempo run held to the as-written expectations
			controls.append(("tempo held to as-written expectations",
				song_analysis.analyse(2, ref, song_analysis.parse_keys(runs[2][0]), runs[2][1], runs[2][2], (runs[2][3], runs[2][4]), expect=1)))

			# 3. the track run held to the as-written expectations
			controls.append(("tracks held to as-written expectations",
				song_analysis.analyse(3, ref, song_analysis.parse_keys(runs[3][0]), runs[3][1], runs[3][2], (runs[3][3], runs[3][4]), expect=1)))

			# 4. the as-written run held to the track test's expectations
			controls.append(("as-written held to tracks expectations",
				song_analysis.analyse(1, ref, song_analysis.parse_keys(runs[1][0]), runs[1][1], runs[1][2], (runs[1][3], runs[1][4]), expect=3)))

			# 5. the control run held to the as-written expectations
			controls.append(("control held to as-written expectations",
				song_analysis.analyse(4, ref, song_analysis.parse_keys(runs[4][0]), runs[4][1], runs[4][2], (runs[4][3], runs[4][4]), expect=1)))

			# 6. the as-written run against a reference whose every note's "ratio" is a semitone higher
			ref6 = copy.deepcopy(ref)
			for note in ref6["notes"]:
				note["ratio"] = note["ratio"] * (2 ** (1 / 12))
			controls.append(("as-written against semitone-higher reference",
				song_analysis.analyse(1, ref6, song_analysis.parse_keys(runs[1][0]), runs[1][1], runs[1][2], (runs[1][3], runs[1][4]))))

			# 7. the as-written run against a reference whose notes' "on_time" are all one tick later
			ref7 = copy.deepcopy(ref)
			for note in ref7["notes"]:
				note["on_time"] = note["on_time"] + song_analysis.TICK
			controls.append(("as-written against tick-later reference",
				song_analysis.analyse(1, ref7, song_analysis.parse_keys(runs[1][0]), runs[1][1], runs[1][2], (runs[1][3], runs[1][4]))))

			# 8. the as-written run against a reference whose notes of sample 0 have their "data" negated
			ref8 = copy.deepcopy(ref)
			for note in ref8["notes"]:
				if note["zone"]["sample"] == 0:
					note["data"] = [-x for x in note["data"]]
			controls.append(("as-written against negated-sample-0 reference",
				song_analysis.analyse(1, ref8, song_analysis.parse_keys(runs[1][0]), runs[1][1], runs[1][2], (runs[1][3], runs[1][4]))))

			# What changes a sounding note (#203): the as-written run against a reference whose bends are a semitone
			# higher, one with no changes at all (the run's become changes nobody asked for), and one where the pedal
			# holds nothing: track 5's keys 67 and 71 end at their note-offs, MIDI ticks 4080 and 4320, 185220 and
			# 194040 samples (make_song.py's track 5, at 400,000 us a quarter from tick 3840's 176400 samples).
			ref9 = copy.deepcopy(ref)
			for change in ref9["changes"]:
				if change["kind"] == "pitch":
					change["ratio"] = change["ratio"] * (2 ** (1 / 12))
			controls.append(("as-written against semitone-higher bends",
				song_analysis.analyse(1, ref9, song_analysis.parse_keys(runs[1][0]), runs[1][1], runs[1][2], (runs[1][3], runs[1][4]))))
			ref10 = copy.deepcopy(ref)
			ref10["changes"] = []
			controls.append(("as-written against a reference with no changes",
				song_analysis.analyse(1, ref10, song_analysis.parse_keys(runs[1][0]), runs[1][1], runs[1][2], (runs[1][3], runs[1][4]))))
			ref11 = copy.deepcopy(ref)
			for note in ref11["notes"]:
				if note["track"] == 5 and note["key"] in (67, 71):
					note["off_time"] = {67: 185220, 71: 194040}[note["key"]]
			controls.append(("as-written against a reference without the pedal",
				song_analysis.analyse(1, ref11, song_analysis.parse_keys(runs[1][0]), runs[1][1], runs[1][2], (runs[1][3], runs[1][4]))))
			# The rule before #208: a change reaches a note only while it is keyed on, so none at or after its note's end
			# (the bell's bends and fades in its release among them) and the run's are changes nobody asked for.
			ref12 = copy.deepcopy(ref)
			ref12["changes"] = [c for c in ref12["changes"] if c["tick"] < c["note"]["off_tick"]]
			controls.append(("as-written against the rule before #208 (no change in a release)",
				song_analysis.analyse(1, ref12, song_analysis.parse_keys(runs[1][0]), runs[1][1], runs[1][2], (runs[1][3], runs[1][4]))))

			for name, fails in controls:
				if fails:
					print(f"control: {name}: fails as it must: {fails[0]}")
				else:
					print(f"FAIL control: {name}: passes")
					n_failures += 1
					failed = True
		else:
			print("FAIL: the check's controls need the runs of tests 1 to 4")
			n_failures += 1
			failed = True

		if failed:
			print(f"FAIL ({n_failures})")
			return 1
		print("PASS")
		return 0
	finally:
		if not keep:
			shutil.rmtree(base, ignore_errors=True)


if __name__ == "__main__":
	sys.exit(main())
