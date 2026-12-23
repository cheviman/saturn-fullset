#!/usr/bin/env python3
"""
Name:         music_sample.py
Description:  Checks the music sample (issue #17) on the native emulator: the sound that comes out is its QOA file from
              the disc, once and then from the loop's sample on, with nothing lost or heard twice, and its screen says
              so.
Version:      0.1.2
Created:      30-11-2026
Modified:     16-12-2026 (0.1.2: frames counted from power on with the console drive's boot, #832),
              03-12-2026 (#424 the MAC control)
Author:       Sebastian Toyos

Why it is built this way (issue #17): the reference is the disc's own MUSIC.QOA, decoded here by the decoder written
from the specification (tools/tests/qoa_ref.py), and the check of the sound is audio_stream.py's, which the stream's
tests use. The music plays at 22,050 Hz, half the SCSP's rate, so every second output is one of its samples, and only
those are compared: the rest are between two samples. Its introduction's end and the loop's first sample are in the
run, and more of the loop.

The control, --control with the music_control disc: its loop begins a step of the tune later, and the check must fail
at the first sample that isn't the same. It passes when it does.

The MAC control, --mac-control with the music_mac_control disc (#424): a handler round the SMPC's is set straight in the
BIOS's table, whose dispatcher doesn't keep MACH and MACL, and the handler multiplies; the QOA decoder it stops between
a MULS.W and its STS MACL takes the handler's product, one wrong prediction the LMS carries. Where that lands depends
on when the interrupts come, so the check must fail somewhere, not at a given sample. It passes when it does.

    py sdk/tests/music_sample.py <build>/samples/music/music.cue [--control | --mac-control] [--emulator native|PATH]
        [--config INI]
        [--bios us|eur|jp|PATH] [--bios-dir DIR]
"""

import argparse
import struct
import sys
import tempfile
from pathlib import Path

import framecheck
from audio_codecs import read_header
from audio_stream import ATTACK, Player, sequence
from audio_hash import parse_wav
import qoa_ref

REPO = Path(__file__).resolve().parents[2]

# The music is 13.1 s long, and starts around frame 690: it goes back to the loop around frame 1480 (both with the
# ODE; some 175 frames later with the console's drive).
FRAMES = 1980
RATE = 22050
CHANNELS = 2
# The outputs a sample takes.
STEP = 44100 // RATE
# The seconds of the play that must be heard, at least: the whole music and 3 s more.
SECONDS_MIN = 16


class Sound:
	"""What audio_stream.py's Player takes of a disc: the two sides of its output."""
	def __init__(self, wav):
		data = parse_wav(wav)
		values = struct.unpack(f"<{len(data) // 4}f", data)
		self.sides = (values[0::2], values[1::2])


def main():
	parser = argparse.ArgumentParser(description="The music sample (#17) on the native emulator.")
	parser.add_argument("cue", help="the sample's disc, music.cue, or the control's, music_control.cue")
	parser.add_argument("--control", action="store_true", help="the disc is the control: passes when its check fails as it must")
	parser.add_argument("--mac-control", action="store_true",
		help="the disc is the MAC control (#424): passes when the sound isn't the music's somewhere")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()
	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(f"music_sample: {e}")
		return 2
	if run.kind != "native":
		print("music_sample: --audio needs the native emulator")
		return 2
	print(f"emulator: {run}")

	cue = Path(args.cue).resolve()
	# The disc's folder, beside its image, has its files.
	qoa = cue.parent / f"{cue.stem}.cd" / "MUSIC.QOA"
	if not cue.is_file() or not qoa.is_file():
		print(f"FAIL: {cue} or {qoa} not found: build the sample first")
		return 1
	h = read_header(REPO / "sdk" / "samples" / "music" / "music_sample.h", "MUSIC")
	rate, channels, samples = qoa_ref.decode(qoa.read_bytes())
	if (rate, channels) != (RATE, CHANNELS):
		print(f"FAIL: {qoa.name} is {rate} Hz, {channels} channels")
		return 1
	length = len(samples) // channels
	count = length + (length - h["LOOP_START"]) * 2
	sides = sequence(samples, channels, count, h["LOOP_START"])

	with tempfile.TemporaryDirectory(prefix="music-sample-") as tmp:
		wav = Path(tmp) / "audio.wav"
		code, _, stderr = framecheck.run_emulator(run, cue, FRAMES, Path(tmp) / "frame.png", None, None,
			extra_args=["--audio", str(wav)])
		if code not in (0, 1) or not wav.is_file():
			print(f"FAIL: {cue.name}, {FRAMES} frames (exit {code}): {stderr[-1000:]}")
			return 1
		sound = Sound(wav)

	player = Player(sound)
	fail = player.begin(sides, STEP)
	if fail and args.mac_control:
		print(f"ok: the MAC control fails at its start: {fail}")
		print("music_sample: passed")
		return 0
	if fail:
		print(f"FAIL: {fail}")
		return 1
	start = player.at
	done = player.match(sides, 0, count, STEP, ATTACK)
	heard = (len(sound.sides[0]) - start) // STEP
	whole = player.at >= len(sound.sides[0])
	what = f"{done} samples of {heard} heard are the music's, in order from output {start}; it loops at {length}"

	if args.mac_control:
		if whole:
			print(f"FAIL: the MAC control is the music to the end: the check can't see the cause (#424): {what}")
			return 1
		print(f"ok: the MAC control fails at sample {done}, {player.values(player.at)} and not "
			f"{tuple(side[done] for side in sides)}: {what}")
		print("music_sample: passed")
		return 0

	if args.control:
		wrong = sequence(samples, channels, count, h["WRONG_START"])
		first = next(i for i in range(length, count) if any(a[i] != b[i] for a, b in zip(sides, wrong)))
		# Two samples that are nearer than the check's margin pass for the same one.
		if whole or not first <= done < first + 64:
			print(f"FAIL: the control doesn't fail at sample {first}: {what}")
			return 1
		print(f"ok: the loop from the wrong place fails at sample {done}, {done - length} after the music's end: {what}")
		print("music_sample: passed")
		return 0

	if not whole:
		print(f"FAIL: sample {done} is {player.values(player.at)}, not {tuple(side[done] for side in sides)}: {what}")
		return 1
	if done < SECONDS_MIN * RATE or done <= length:
		print(f"FAIL: too little was heard: {what}")
		return 1
	print(f"ok: {what}")
	print("music_sample: passed")
	return 0


if __name__ == "__main__":
	sys.exit(main())
