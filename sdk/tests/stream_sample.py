#!/usr/bin/env python3
"""
Name:         stream_sample.py
Description:  Checks the stream sample (#175) on the native emulator: its audio is long8.wav's samples, in order, looped, at the WAV's rate, through the sound driver's ring.
Version:      0.2.1
Created:      24-11-2026
Modified:     16-12-2026 (0.2.1: frames counted from power on with the console drive's boot, #832),
              30-11-2026
Author:       Sebastian Toyos

    py sdk/tests/stream_sample.py <build>/samples/stream/stream.cue [--emulator ...]
    py sdk/tests/stream_sample.py <build>/samples/stream/stream_control.cue --expect-fail "block at output" --expect-fail "(source 64518)"

Why it is built this way (issue #175): the sample plays a long 8-bit WAV through a ring in sound RAM, so the
check must handle wrapping and the BIOS's start-up jingle. The reference is the WAV itself (long8.wav), read
with Python's wave module, and the analysis is sound_stream_analysis.py, whose model is the manual's: the line
between the two samples around the phase (ST-077-R2 p. 11, #174, #376). The native emulator is the only one that
writes the --audio WAV, so other emulators are refused.

Its controls: the control disc plays the first 65,536 samples only, so the first block to fail must be the one they
end in, which starts at the sample 64518; with --expect-fail the first FAIL line must hold every TEXT, so a disc that
fails for another reason doesn't pass for it (#376). And a run that passes is checked once more without
interpolation, its samples held as a slot that doesn't interpolate plays them, which the check must refuse naming it.
"""

import argparse
import math
import os
import pathlib
import struct
import sys
import tempfile
import wave

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import framecheck
import sound_stream_analysis

# The WAV's reader is emu/tests/compare/audio_hash.py's (#105), which refuses anything but the --audio
# format: 32-bit float stereo at 44,100 Hz.
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[2] / "emu" / "tests" / "compare"))
from audio_hash import parse_wav  # noqa: E402

# The frames the emulator runs: the program starts after the BIOS boots a Janus disc, near frame 855,
# and needs about 140 frames after that for the commands and the PHASE = DONE write.
FRAMES = 1980

# The SCSP's output rate (ST-077-R2 p. 10).
SCSP_RATE = 44100

# The silence threshold from sound_stream_analysis.py.
SILENCE = sound_stream_analysis.SILENCE

# The minimum length of the silence run that separates the BIOS jingle from the program's play (2.8 frames measured).
QUIET = 735

# The sample's WAV file, relative to this script's folder.
SAMPLE_WAV = pathlib.Path(__file__).resolve().parent.parent / "samples" / "stream" / "long8.wav"


def find_search_from(obs):
	"""The first sample of the last run of at least QUIET samples where both channels are within SILENCE.
	None when no such run exists."""
	n = len(obs)
	if n < QUIET:
		return None
	last_run_start = None
	current_run_start = None
	run_length = 0

	for i in range(n):
		if abs(obs[i][0]) <= SILENCE and abs(obs[i][1]) <= SILENCE:
			if current_run_start is None:
				current_run_start = i
			run_length += 1
		else:
			if run_length >= QUIET:
				last_run_start = current_run_start
			current_run_start = None
			run_length = 0

	if run_length >= QUIET:
		last_run_start = current_run_start

	return last_run_start


def main(argv):
	parser = argparse.ArgumentParser(description="Check the stream sample's audio.")
	parser.add_argument("cue", help="the disc image (.cue)")
	framecheck.add_emulator_args(parser)
	parser.add_argument("--frames", type=int, default=FRAMES, help="number of frames to run")
	parser.add_argument("--expect-fail", action="append", default=[], metavar="TEXT",
		help="a control disc: the run must fail and its first FAIL line must hold TEXT, each one given")
	args = parser.parse_args(argv)

	# Native only: the native headless's --audio writes the WAV (as sound_pcm.py says).
	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(f"stream_sample: {e}")
		return 2
	if run.kind != "native":
		print("stream_sample: --audio needs the native emulator")
		return 2
	print(f"emulator: {run}")

	disc = pathlib.Path(args.cue)

	# Read the reference WAV.
	if not SAMPLE_WAV.is_file():
		sys.stderr.write("stream_sample: reference WAV not found at %s\n" % SAMPLE_WAV)
		return 2

	with wave.open(str(SAMPLE_WAV), "rb") as w:
		if w.getnchannels() != 1:
			sys.stderr.write("stream_sample: %s is not mono\n" % SAMPLE_WAV)
			return 2
		if w.getsampwidth() != 1:
			sys.stderr.write("stream_sample: %s is not 8-bit\n" % SAMPLE_WAV)
			return 2
		wav_rate = w.getframerate()
		frames = w.readframes(w.getnframes())

	# 8-bit WAV samples are unsigned around 128; the SCSP's are two's complement.
	samples = [b - 128 for b in frames]
	sample_count = len(samples)

	# The slot steps the WAV at its own rate: 2^OCT * (1024 + FNS) / 1024 (ST-077-R2 p. 73).
	step = wav_rate / SCSP_RATE

	# Run the emulator with --audio into a temporary folder.
	with tempfile.TemporaryDirectory() as tmpdir:
		out_dir = pathlib.Path(tmpdir)

		audio_wav = out_dir / "audio.wav"
		code, lines, stderr = framecheck.run_emulator(run, disc, args.frames, out_dir / "frame.png", None, None,
			extra_args=["--audio", str(audio_wav)])
		# The frame is not checked here: exit 1 (no frame) still wrote the audio; 2 is a usage or load error, as
		# sound_pcm.py reads the same exits.
		if code not in (0, 1) or not audio_wav.is_file():
			print(f"FAIL: {run.kind} on {disc.name}, {args.frames} frames (exit {code})\n" + "\n".join(lines)
				+ f"\n{stderr[-2000:]}")
			return 2

		try:
			# The data is 32-bit little-endian floats, left and right interleaved (sound_pcm.py).
			data_bytes = parse_wav(str(audio_wav))
			values = struct.unpack(f"<{len(data_bytes) // 4}f", data_bytes)
			left, right = list(values[0::2]), list(values[1::2])
		except Exception as e:
			sys.stderr.write(stderr)
			sys.stderr.write("stream_sample: failed to parse the audio WAV: %s\n" % e)
			return 2

	if len(left) != len(right):
		sys.stderr.write("stream_sample: left and right channels have different lengths\n")
		return 2

	obs = list(zip(left, right))

	# Find the silence run that separates the BIOS jingle from the program's play.
	search_from = find_search_from(obs)
	if search_from is None:
		msg = "FAIL: no silence run of at least %d samples found before the play" % QUIET
		print(msg)
		if args.expect_fail:
			missing = [t for t in args.expect_fail if not any(t in msg for _ in [0])]
			if missing:
				print("FAIL: no failure contains %s" % ", ".join(missing))
				return 1
			print("control: fails as it must: " + msg)
			return 0
		return 1

	print("search_from: %d" % search_from)

	# The source sequence: the sample loops from its first sample to the end of the run.
	count = math.ceil(len(obs) * step) + 1
	seq = sound_stream_analysis.source_sequence(samples, True, 0, count)

	failures = []

	# Check the left channel.
	failures_l, info_l = sound_stream_analysis.check_channel(
		left, seq, step, None, "left", search_from
	)
	print("left: " + sound_stream_analysis.describe(info_l))
	for f in failures_l:
		print("FAIL: " + f)
	failures.extend(failures_l)

	# Check the right channel.
	failures_r, info_r = sound_stream_analysis.check_channel(
		right, seq, step, None, "right", search_from
	)
	print("right: " + sound_stream_analysis.describe(info_r))
	for f in failures_r:
		print("FAIL: " + f)
	failures.extend(failures_r)

	failed = bool(failures)

	if args.expect_fail:
		if not failed:
			print("FAIL: the control passed")
			return 1
		missing = [t for t in args.expect_fail if t not in failures[0]]
		if missing:
			print("FAIL: the first failure doesn't hold %s: %s" % (", ".join(missing), failures[0]))
			return 1
		print("control: fails as it must: " + failures[0])
		return 0

	if failed:
		return 1

	# The model's control (#376): the same play without interpolation.
	held = sound_stream_analysis.control_without_interpolation(left, seq, step, None, "left without interpolation", search_from)
	if not held or sound_stream_analysis.NOT_INTERPOLATED not in held[0]:
		print("FAIL: control: the left without interpolation: its first failure doesn't say \"%s\": %s"
			% (sound_stream_analysis.NOT_INTERPOLATED, held[:1]))
		return 1
	print("control: fails as it must: " + held[0])
	print("stream_sample: long8.wav's samples, in order, looped, at its rate, interpolated")
	return 0


if __name__ == "__main__":
	sys.exit(main(sys.argv[1:]))
