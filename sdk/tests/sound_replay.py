#!/usr/bin/env python3
"""
Name:         sound_replay.py
Description:  Builds sdk/tests/sound_replay, runs its eight discs in the native emulator, and checks in the audio
              that a sound played again on the slot that just played it starts from its first sample, as it does
              on a slot that never played: a stream and a feed, each with four builds of the 68000 driver, one of
              them the control that must lose the replay's start.
Version:      0.1.3
Created:      02-12-2026
Modified:     16-12-2026 (0.1.3: frames counted from power on with the console drive's boot, #832),
              09-12-2026 (0.1.2: the tree's Janus, buildtree.janus_args, #622)
              07-12-2026 (#515: the stream's window, a pass of the driver's loop between its two commands)
Author:       Sebastian Toyos

Why it is built this way (issue #403): the driver follows where a slot reads by its CA (ST-077-R2 p. 89), and
right after a key on the console's CA may still be the last play's: when it changes isn't in the manual and
hasn't been measured. The native's key on puts CA at 0 at once, so on the native the driver as it was before
#403 passes too (the `unwaited` discs) and says nothing of the console. What the test can show is the driver
against a CA that keeps the last play's: the `model` discs build the driver with SOUND_DRIVER_MODEL_CA_STALE
(driver.c), whose first CA reads after a key on give what the last read before it gave. That is a model, not the
console. With it the driver of #403 must still start the replay from its first sample, and the control (the
model and the driver as it was, SOUND_DRIVER_TEST_CA_UNWAITED) must not: the check must refuse its left channel,
for the replay's start (the replay sounding late, or a block of its first two not the sound's). The right channel
is the slot that never played, keyed on in the same frame as the replay: its last CA is nobody's, so it must pass
in every build, the control's too.

The reference is external: the sound is the LCG's samples (sound_stream_analysis.lcg_samples, the program's
own), played at 0.75 of their rate (ST-077-R2 p. 73) and interpolated as the manual says
(sound_stream_analysis.check_channel, #376). The replay is looked for after the stop, from the frame the
program wrote, converted at the native's 735 samples a frame.

    py sdk/tests/sound_replay.py <repository's build of the sdk> [--emulator native|PATH] [--config INI]
        [--bios us|eur|jp|PATH] [--bios-dir DIR] [--keep <folder>] [--frames N] [--jobs N] [--discs DIR]

The sdk, the toolchain and the other settings come from the reference's CMakeCache.txt, as sound_stream.py
takes them; --discs takes the discs from DIR (a kept folder's build/) and builds nothing.
"""

import argparse
import os
import struct
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

import buildlog
import buildtree
import framecheck
import sound_stream_analysis as ssa

# The WAV's reader is emu/tests/compare/audio_hash.py's (#105): 32-bit float stereo at 44,100 Hz.
sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "emu" / "tests" / "compare"))
from audio_hash import parse_wav  # noqa: E402

# The frames the emulator runs: the program starts after the BIOS boots a Janus disc, by frame 1280 or so, and the
# stream's replay ends about 160 frames after.
RUN_FRAMES = 1780

# The results: 32 big-endian longs at VDP2_VRAM_ADDR(2, 0) (main.c's RES_*).
RESULTS_OFFSET = 0x40000
RESULTS_COUNT = 32
IDX_MAGIC = 0
IDX_TEST = 1
IDX_FREE_BEFORE = 2
IDX_FREE_AFTER = 3
IDX_ERR_SETUP = 4
IDX_FAILED = 5
IDX_FRAME_FIRST = 6
IDX_FRAME_STOP = 7
IDX_FRAME_REPLAY = 8
IDX_PHASE = 9
IDX_FRAME_NOW = 10
IDX_DONE = 11
IDX_WRITTEN = 12
IDX_UNDERRUNS = 13

MAGIC = 0x52504C31
PHASE_REPLAYED = 0x00D0D0D0

# main.c's sound and plays.
SEED = 0x40340340
N_SAMPLES = 70000
N_FEED = 40000
STEP = ssa.STEP16  # OCT -1, FNS 512: 0.75
FRAME_FIRST = 10
STOP_AFTER = {1: 11, 2: 18}
REPLAY_AFTER = 6
# A feed is keyed on once the driver has cleared its ring, 256 samples a pass of its loop: on the native 6 frames
# after the open for one channel of 6 blocks, 10 for two (02-12-2026). The first play's key on and the replay's
# may come that much after their open.
OPEN_FRAMES_MAX = 20
BLOCK = 4096  # the ring's block, in the sound's samples: CA's unit (ST-077-R2 p. 89)

# The native's audio: 735 samples a frame (the trace's an=735, sound_stream.py).
SAMPLES_PER_FRAME = 735
# The replay is looked for from this many frames after the stop: the stop's release is over by then, and the replay
# comes REPLAY_AFTER frames after the stop.
SEARCH_AFTER_STOP = 3
# Where the replay's first output may be, around the frame its command was sent. A stream's command first fills the
# first block of its ring, 4096 samples copied by the 68000, then keys on: on the native the replayed slot sounded
# 2,572 outputs after the frame began, and the slot after it, whose command waits for the first's, 3,606. A feed's
# key on comes after the SH-2 has written its rings in the frame (two of 6 blocks, some 31 ms at 0.64 us a sample,
# scsp.h): 1,841 outputs (02-12-2026).
# The 68000 runs beside the SH-2, so it may read the queue's HEAD between the stream's two commands (scsp/sound.h
# publishes them entry by entry): then it executes the first, makes a pass of its loop's services (one step a
# streaming slot, driver.c's main loop), and only then reads the second. In the control that pass refills a block
# of the replayed slot's ring, as its stale CA says the slot is in the other block: on the native at sample grain
# (#515, 07-12-2026, a probe of the 68000's reads of HEAD) the 68000 read HEAD 3 at output 529,268 and 4 only at
# 531,397, and the never played slot sounded 4,702 outputs after its frame began (the driver's build 3,688, as the
# pass refilled nothing). At segment grain it saw both commands at once (HEAD 2 then 4), as the window of 6 frames
# took. A frame more holds that pass's block.
ONSET_FRAMES_BEFORE = 1
ONSET_FRAMES_AFTER = {1: 7, 2: 4}
# The two feeds' FEED_START commands go one after the other in the same frame, and the driver executes the queue in
# one pass, so their slots start a few outputs apart: 5 to 8 on the native (02-12-2026), the bound twice that. The
# stream's are two commands, each of which fills the first block of its ring before its key on (some 4096 samples
# copied by the 68000), so they are only printed.
ONSETS_APART_MAX = 16

TESTS = {1: "stream", 2: "feed"}
# The driver's builds (CMakeLists.txt), and whether the replayed slot's channel must pass.
BUILDS = {"driver": True, "unwaited": True, "model": True, "control": False}


def read_cache(cache):
	"""The entries of a CMakeCache.txt as a dict (sound_stream.py's)."""
	entries = {}
	for line in cache.read_text(encoding="utf-8", errors="replace").splitlines():
		if line.startswith("#") or line.startswith("//"):
			continue
		if "=" not in line or ":" not in line.split("=", 1)[0]:
			continue
		name, value = line.split("=", 1)
		entries[name.split(":", 1)[0]] = value
	return entries


def check_results(test, results):
	"""What is wrong with what the program wrote, a list of strings."""
	failures = []
	if results[IDX_MAGIC] != MAGIC:
		return [f"magic {results[IDX_MAGIC]:#x} != {MAGIC:#x}: the program didn't run"]
	if results[IDX_TEST] != test:
		failures.append(f"test {results[IDX_TEST]} != {test}")
	if results[IDX_ERR_SETUP] != 0:
		failures.append(f"the setup returned {results[IDX_ERR_SETUP]:#x}")
	if results[IDX_FAILED] != 0:
		failures.append(f"{results[IDX_FAILED]} calls failed")
	if results[IDX_PHASE] != PHASE_REPLAYED:
		failures.append(f"no replay (phase {results[IDX_PHASE]:#x})")
	first, stop, replay = results[IDX_FRAME_FIRST], results[IDX_FRAME_STOP], results[IDX_FRAME_REPLAY]
	if not FRAME_FIRST <= first <= FRAME_FIRST + (OPEN_FRAMES_MAX if test == 2 else 0):
		failures.append(f"the first play keyed on at frame {first}")
	if stop - first != STOP_AFTER[test]:
		failures.append(f"stopped {stop - first} frames after the key on, not {STOP_AFTER[test]}")
	if not REPLAY_AFTER <= replay - stop <= REPLAY_AFTER + (OPEN_FRAMES_MAX if test == 2 else 0):
		failures.append(f"replayed {replay - stop} frames after the stop")
	if test == 2:
		if results[IDX_WRITTEN] != N_FEED:
			failures.append(f"the replay's feed took {results[IDX_WRITTEN]} samples, not {N_FEED}")
		if results[IDX_UNDERRUNS] != 0:
			failures.append(f"the replay's feed ran out {results[IDX_UNDERRUNS]} times before its last sample")
	return failures


def check_replay(test, channel, obs, seq, end, results, frames):
	"""check_channel on one channel's replay, and its onset against the frame it was keyed on. Returns (failures,
	info, start_lost): start_lost says the failures are the replay's start (the control's reason): no sound, the
	onset outside the key on's frame, or one of the first two blocks failed."""
	prog_frame_0 = frames - 1 - results[IDX_FRAME_NOW]
	search_from = (prog_frame_0 + results[IDX_FRAME_STOP] + SEARCH_AFTER_STOP) * SAMPLES_PER_FRAME
	keyed = (prog_frame_0 + results[IDX_FRAME_REPLAY]) * SAMPLES_PER_FRAME
	window = (keyed - ONSET_FRAMES_BEFORE * SAMPLES_PER_FRAME, keyed + ONSET_FRAMES_AFTER[test] * SAMPLES_PER_FRAME)

	failures, info = ssa.check_channel(obs, seq, STEP, end, channel, search_from)
	start_lost = False
	if info["n0"] is None:
		start_lost = True
	elif not window[0] <= info["n0"] <= window[1]:
		failures.append(f"{channel}: the replay sounds from output {info['n0']}, not within {window[0]}-{window[1]}"
			f" around its key on")
		start_lost = True
	if any(first < 2 * BLOCK for first, _ in info["failed"]):
		start_lost = True
	return failures, info, start_lost


def main():
	parser = argparse.ArgumentParser(description="The replay test (issue #403) on the native emulator.")
	parser.add_argument("build", help="the repository's build of the sdk (its CMakeCache.txt)")
	parser.add_argument("--keep", metavar="FOLDER", help="build and run in this folder and keep it")
	parser.add_argument("--frames", type=int, default=RUN_FRAMES, help=f"the frames to run (default {RUN_FRAMES})")
	parser.add_argument("--jobs", type=int, default=4, help="the discs run at once (default 4)")
	parser.add_argument("--discs", metavar="DIR", help="take the discs from DIR and build nothing")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()
	keep = Path(args.keep).resolve() if args.keep else None
	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(f"sound_replay: {e}")
		return 2
	if run.kind != "native":
		print("sound_replay: --audio needs the native emulator")
		return 2
	print(f"emulator: {run}")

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
	project = sdk / "tests" / "sound_replay"
	cmake = os.environ.get("CMAKE") or entries.get("CMAKE_COMMAND") or "cmake"

	base = keep if keep else Path(tempfile.mkdtemp(prefix="janus-replay-"))
	base.mkdir(parents=True, exist_ok=True)
	configure = [cmake, "-S", str(project), "-B", str(base / "build"),
		"-G", entries["CMAKE_GENERATOR"],
		"--toolchain", entries["CMAKE_TOOLCHAIN_FILE"],
		f"-DSATURN_SDK={sdk.as_posix()}",
		"-DSATURN_BUILD_SAMPLES=OFF", "-DSATURN_BUILD_TESTS=OFF"]
	for name in ("CMAKE_MAKE_PROGRAM", "CMAKE_BUILD_TYPE", "SATURN_HOST_TOOLS", "SATURN_TOOLCHAIN", "LIBYAUL_IP_DIR",
			"SATURN_M68K_TOOLCHAIN"):
		if entries.get(name):
			configure.append(f"-D{name}={entries[name]}")
	# The reference tree's Janus, built once per tree, unless these options change it (#622).
	configure += buildtree.janus_args(entries["CMAKE_CACHEFILE_DIR"], configure)
	disc_dir = Path(args.discs).resolve() if args.discs else base / "build"
	for cmd in () if args.discs else (configure, [cmake, "--build", str(base / "build")]):
		r = subprocess.run(cmd, capture_output=True, text=True)
		if r.returncode:
			print(buildlog.command_failure(cmd, r))
			return 1

	discs = [(test, b, f"replay_{kind}_{b}") for test, kind in TESTS.items() for b in BUILDS]

	def run_disc(disc):
		test, b, name = disc
		out = base / f"run-{name}"
		out.mkdir(parents=True, exist_ok=True)
		cue = disc_dir / f"{name}.cue"
		if not cue.is_file():
			return disc, None, f"{cue} is missing"
		# An earlier run's sound goes first (#405): framecheck deletes the frame and the dump, --audio's is ours.
		(out / "audio.wav").unlink(missing_ok=True)
		code, lines, stderr = framecheck.run_emulator(run, cue, args.frames, out / "frame.png", None, out / "dump",
			extra_args=["--audio", str(out / "audio.wav")])
		if code not in (0, 1):
			return disc, None, (f"{run.kind} on {cue.name}, {args.frames} frames (exit {code})\n"
				+ "\n".join(lines) + f"\n{stderr[-2000:]}")
		try:
			data = parse_wav(out / "audio.wav")
		except (OSError, ValueError) as e:
			return disc, None, f"audio.wav: {e}"
		values = struct.unpack(f"<{len(data) // 4}f", data)
		vram_path = out / "dump" / "vdp2-vram.bin"
		if not vram_path.is_file():
			return disc, None, f"{vram_path} was not written"
		vram = vram_path.read_bytes()
		if len(vram) < RESULTS_OFFSET + RESULTS_COUNT * 4:
			return disc, None, f"{vram_path.name} is {len(vram)} bytes, too short for the results"
		results = list(struct.unpack(f">{RESULTS_COUNT}I", vram[RESULTS_OFFSET:RESULTS_OFFSET + RESULTS_COUNT * 4]))
		return disc, (list(values[0::2]), list(values[1::2]), results), None

	with ThreadPoolExecutor(max_workers=max(1, args.jobs)) as executor:
		outcomes = list(executor.map(run_disc, discs))

	samples = ssa.lcg_samples(SEED, N_SAMPLES, 16)
	total = 0
	for (test, b, name), data, err in outcomes:
		print(f"== {name}")
		if err:
			print(f"FAIL {name}: {err}")
			total += 1
			continue
		left, right, results = data
		failures = check_results(test, results)
		for f in failures:
			print(f"FAIL {name}: {f}")
		total += len(failures)
		if results[IDX_MAGIC] != MAGIC or results[IDX_PHASE] != PHASE_REPLAYED:
			continue
		n = N_SAMPLES if test == 1 else N_FEED
		seq = ssa.source_sequence(samples[:n], False, 0, n + 2)
		onsets = {}
		for channel, obs, must_pass in (("left (replayed)", left, BUILDS[b]), ("right (never played)", right, True)):
			fails, info, start_lost = check_replay(test, channel, obs, seq, n, results, args.frames)
			onsets[channel] = info["n0"]
			if must_pass:
				if fails:
					for f in fails:
						print(f"FAIL {name}: {f}")
					total += len(fails)
				else:
					print(f"{name}: {channel} starts from the sound's first sample: {ssa.describe(info)}")
			elif not fails:
				print(f"FAIL {name}: the control's {channel} passed: the check can't see a replay that loses its start")
				total += 1
			elif not start_lost:
				print(f"FAIL {name}: the control's {channel} failed, but not for the replay's start: {fails[0]}")
				total += 1
			else:
				print(f"{name}: the control's {channel} loses the replay's start, as it must: {fails[0]}"
					f" ({len(fails)} failures)")
		if BUILDS[b] and None not in onsets.values():
			apart = onsets["right (never played)"] - onsets["left (replayed)"]
			if test == 2 and abs(apart) > ONSETS_APART_MAX:
				print(f"FAIL {name}: the feed's two slots start {apart} outputs apart")
				total += 1
			else:
				print(f"{name}: the never played slot starts {apart} outputs after the replayed one")
		print(f"{name}: frames first {results[IDX_FRAME_FIRST]} stop {results[IDX_FRAME_STOP]} replay "
			f"{results[IDX_FRAME_REPLAY]}, the program at frame {results[IDX_FRAME_NOW]} of the run's {args.frames}; "
			f"sound RAM free {results[IDX_FREE_BEFORE]} -> {results[IDX_FREE_AFTER]}")

	if total:
		print(f"sound_replay: FAIL ({total})")
		return 1
	print("sound_replay: passed")
	return 0


if __name__ == "__main__":
	sys.exit(main())
