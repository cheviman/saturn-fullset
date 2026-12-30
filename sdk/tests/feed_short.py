#!/usr/bin/env python3
"""
Name:         feed_short.py
Description:  Feeds with blocks shorter than CA's 4,096 samples (#1221, scsp.h), on the native emulator: four voices of
              11,025 Hz in QOA, each in under 8 KB of sound RAM, playing at once and started one while the others go on.
              sdk/tests/feed_short builds a disc for each voice, the same program with the other three at no level, so
              that each recording is one voice's.
Version:      0.1.0
Created:      30-12-2026
Modified:     30-12-2026
Author:       Sebastian Toyos

The reference is each QOA file of the build decoded on the PC by tools/tests/qoa_ref.py, written from the format's
specification, and played as a slot plays it (sound_stream_analysis.check_channel): from the key on, a quarter of a sample
an output, the line between the two samples (ST-077-R2 p. 73). So a gap, a repeated piece or a sample out of place shows,
and after the last sample the recording must be silent to its end, with the slot keyed on for more than two laps of the
ring and the SH-2 writing nothing: the silence an SH-2 that stops writing leaves.

The control, feed_short_ca, is the first voice's disc with a driver that follows the feed by CA, which in a ring under
4,096 samples never moves (SOUND_DRIVER_TEST_FEED_BY_CA): the check must refuse its recording, not only its record.

    py sdk/tests/feed_short.py <reference build of the sdk> [--keep FOLDER] [emulator options]
"""

import argparse
import struct
import sys
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

import framecheck
import sci_project
import sound_stream_analysis
from audio_codecs import read_header, wav_write
from audio_stream import Lcg, triangle
import qoa_ref

REPO = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(REPO / "emu" / "tests" / "compare"))
from audio_hash import parse_wav  # noqa: E402

PROJECT = "feed_short"
CONTROL = "feed_short_ca"
VOICES = 4
RATE = 11025
# Output samples a source sample: 44,100 over RATE.
OUTPUTS = 4
# Each voice's samples: 2.2 to 2.6 s, seven times its ring and more.
COUNTS = (24000, 25600, 27200, 28800)
SEED = 1221
# The program starts by frame 860. The last voice is stopped some 340 frames later, and the control's, which never
# stop, make it write its record at FS_FRAMES_MAX, 600 frames after its start.
FRAMES = 1600
# The program is not playing yet: 735 outputs a frame. The BIOS's own sound may still leave a level of an LSB, so the
# play is looked for from the silence before the first output past LOUD, QUIET outputs of nothing at all.
PROGRAM = 850 * 735
LOUD = 64
QUIET = 64
FULL = 32768


def sounds_make(folder):
	"""The voices' WAVs: two notes that change every 1/20 s over a little noise, so nothing in them repeats and a piece in
	the wrong place can't pass for the right one."""
	rng = Lcg(SEED)
	folder.mkdir(parents=True, exist_ok=True)
	for voice, count in enumerate(COUNTS):
		values = []
		for n in range(count):
			if n % (RATE // 20) == 0:
				low, high = 40 + rng.next(300), 12 + rng.next(30)
			values.append(triangle(n, low, 4500) + triangle(n, high, 2500) + rng.next(401) - 200 + 300)
		wav_write(folder / f"v{voice}.wav", RATE, 1, values)


def silence_before(left):
	"""Where the silence before the program's first sound starts; PROGRAM if there is none."""
	loud = next((n for n in range(PROGRAM, len(left)) if abs(left[n]) > LOUD / FULL), PROGRAM)
	zeros = 0
	for n in range(loud - 1, PROGRAM - 1, -1):
		zeros = zeros + 1 if left[n] == 0 else 0
		if zeros == QUIET:
			return n
	return PROGRAM


def check(run, base, h, disc, voice):
	"""A disc's run: (what failed, a line of what was seen)."""
	out = base / "run" / disc
	out.mkdir(parents=True, exist_ok=True)
	wav = out / "audio.wav"
	wav.unlink(missing_ok=True)
	code, lines, stderr = framecheck.run_emulator(run, base / "build" / f"{disc}.cue", FRAMES, out / "frame.png", None,
		out / "dump", extra_args=["--audio", str(wav)])
	if code not in (0, 1):
		return [f"the emulator's exit {code}: {' '.join(lines)} {stderr[-1000:]}"], ""

	vram = (out / "dump" / "vdp2-vram.bin").read_bytes()

	def word(n):
		return int.from_bytes(vram[h["RECORD_OFFSET"] + 4 * n:][:4], "big")

	if word(h["W_MAGIC"]) != h["MAGIC"]:
		return [f"no record in {FRAMES} frames"], ""
	data = (base / "build" / f"{disc}.assets" / f"snd_v{voice}.qoa").read_bytes()
	rate, channels, samples = qoa_ref.decode(data)
	if (rate, channels, len(samples)) != (RATE, 1, COUNTS[voice]):
		return [f"the QOA file is {rate} Hz, {channels} channels, {len(samples)} samples"], ""

	failures = []
	if word(h["W_DONE"]) != h["DONE"]:
		failures.append(f"not every voice had stopped by frame {word(h['W_FRAMES'])}")
	if word(h["W_PART_BYTES"]) > h["RING_BYTES_MAX"]:
		failures.append(f"a voice takes {word(h['W_PART_BYTES'])} bytes of sound RAM")
	starts = []
	for v in range(VOICES):
		at = h["W_VOICE"] + v * h["VOICE_WORDS"]
		underruns, written, start, error = (word(at + w) for w in
			(h["V_UNDERRUNS"], h["V_WRITTEN"], h["V_START_FRAME"], h["V_ERROR"]))
		starts.append(start)
		if underruns or error or written != COUNTS[v]:
			failures.append(f"voice {v}: {underruns} underruns, error {error}, {written} of {COUNTS[v]} samples written")
	# Each began while the ones before it went on.
	for v in range(1, VOICES):
		for before in range(v):
			if not starts[before] < starts[v] < starts[before] + COUNTS[before] * OUTPUTS // 735:
				failures.append(f"voice {v} didn't begin while voice {before} played: frames {starts}")

	data = parse_wav(wav)
	left = struct.unpack(f"<{len(data) // 4}f", data)[0::2]
	# The sample after the last one's is the cleared ring's.
	seq = [s / FULL for s in samples] + [0.0, 0.0]
	try:
		found, info = sound_stream_analysis.check_channel(left, seq, 1 / OUTPUTS, len(samples), f"voice {voice}",
			silence_before(left))
	except ValueError as e:
		found, info = [str(e)], None
	failures.extend(found)
	seen = sound_stream_analysis.describe(info) if info else ""
	return failures, f"{seen}, starts at frames {starts}, {word(h['W_PART_BYTES'])} bytes a voice"


def main():
	parser = argparse.ArgumentParser(description="Feeds with short blocks (#1221) on the native emulator.")
	parser.add_argument("reference", help="the reference build of the sdk (its CMakeCache.txt)")
	parser.add_argument("--keep", metavar="FOLDER", help="run in this folder and keep it")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()
	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(f"feed_short.py: {e}")
		return 2
	print(f"emulator: {run}")
	if run.kind != "native":
		print("feed_short.py: --audio is the native emulator's (chevoz_headless, #105)", file=sys.stderr)
		return 2

	base = sci_project.folder(args.keep, "janus-feed_short-")
	try:
		_sdk, entries = sci_project.sdk_folder(args.reference)
		sounds_make(base / "sounds")
		project = Path(__file__).resolve().parent / PROJECT
		sci_project.build(entries, project, base, [f"-DFEED_SHORT_SOUNDS={(base / 'sounds').as_posix()}"])
		h = read_header(project / "feed_short_test.h", "FS")
		discs = [(f"feed_short_{v}", v) for v in range(VOICES)] + [(CONTROL, 0)]
		with ThreadPoolExecutor(2) as pool:
			ran = list(pool.map(lambda d: check(run, base, h, *d), discs))

		failed = 0
		for (disc, _voice), (failures, seen) in zip(discs, ran):
			if disc == CONTROL:
				# By the recording: a disc that only left no record would say nothing about what is heard.
				heard = [f for f in failures if "residual" in f]
				ok = bool(heard)
				print(f"{'ok  ' if ok else 'FAIL'} control {disc}: "
					+ (f"refused, {len(failures)} failures, the first of the recording: {heard[0]}"
						if ok else f"the recording was not refused: {failures[:3]}"))
			else:
				ok = not failures
				print(f"{'ok  ' if ok else 'FAIL'} {disc}: {seen}" + "".join(f"\n     {f}" for f in failures[:8]))
			failed += not ok
		print(f"feed_short: {'FAIL' if failed else 'passed'}")
		return 1 if failed else 0
	except sci_project.ProjectError as e:
		print(e)
		return 1
	finally:
		sci_project.remove(args.keep, base)


if __name__ == "__main__":
	sys.exit(main())
