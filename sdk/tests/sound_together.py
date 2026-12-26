"""
Name:         sound_together.py
Description:  Several slots started at the same sample (#1064), on the native emulator: builds sdk/tests/sound_together from
              a reference build of the sdk, runs its two discs with --audio and --sci-out, and finds in the audio where
              each half of a known wave starts, and whether the slots add up to the wave. In the control the same parts
              are played with a scsp_sound_play() each, and they must be found apart.
Version:      0.1.0
Created:      26-12-2026
Modified:     26-12-2026
Author:       Sebastian Toyos

The reference is the wave itself, made here as main.c makes it, never an earlier output. It is noise, so a half is like the
audio at its own place and nowhere else, and its even samples and its odd ones add up to it only when they start together.

    py sdk/tests/sound_together.py reference [--keep FOLDER] [emulator options]
"""

import argparse
import math
import struct
import sys
from pathlib import Path

import framecheck
import sci_project

# The WAV's reader is emu/tests/compare/audio_hash.py's (#105), which refuses anything but the --audio format: 32-bit
# float stereo at 44,100 Hz, the rate the samples play at.
sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "emu" / "tests" / "compare"))
from audio_hash import parse_wav  # noqa: E402

PROJECT = "sound_together"
DISC = "sound_together"
CONTROL = "sound_together_apart"
# SDK discs reach their program around frame 855 with the US BIOS; the steps take some 100 fields.
FRAMES = 1200
LAST_LINE = "done"

RATE = 44100
# An NTSC field at 320 dots: 263 lines of 1,708 cycles of 26,874,100 Hz (ST-169-R1, table 1.1).
FIELD_SAMPLES = 263 * 1708 / 26874100 * RATE
# The program's sound is after the BIOS's jingle.
PROGRAM_FIELD = 850
# main.c's
WAVE_SAMPLES, WAVE_SEED, STEP_FRAMES = 2048, 1064, 12
# Its steps, in units of STEP_FRAMES from the first: (name, unit, the two halves a side, or the wave at the centre)
STEPS = [("a half a side", 0, True), ("the halves at the centre", 1, False), ("over slots that play", 3, True),
	("a long sample and a short one", 4, True), ("the most slots, 14", 6, False)]
# How much of a wave is looked for, and how alike it has to be at its place: the slots' 16 bits only round it.
PROBE = 256
ALIKE = 0.9999
# The slots' attack: the first samples come up to their level (measured: 20 of them), so they are left out.
ATTACK = 32
# Two halves apart add up to half the wave and noise beside it (measured: 0.50).
UNLIKE = 0.9
# Where a step's sound is looked for, around its field: the program's frame and the driver's time.
BEFORE, AFTER = 3 * FIELD_SAMPLES, 6 * FIELD_SAMPLES


def noise(seed):
	wave = []
	for _ in range(WAVE_SAMPLES):
		seed = (seed * 1103515245 + 12345) & 0xFFFFFFFF
		wave.append(((seed >> 16) & 0x3FFF) - 0x2000)
	return wave


def program_samples(path):
	"""The left and the right from the program's start on."""
	data = parse_wav(path)
	pairs = list(struct.iter_unpack("<ff", data[:len(data) // 8 * 8]))[int(PROGRAM_FIELD * FIELD_SAMPLES):]
	return [p[0] for p in pairs], [p[1] for p in pairs]


def likeness(samples, at, wave):
	"""The normalized correlation of wave with the samples from at on: 1 when they are the same but for the level."""
	part = samples[at:at + len(wave)]
	if len(part) < len(wave):
		return 0.0
	own = sum(s * s for s in part) * sum(w * w for w in wave)
	return sum(s * w for s, w in zip(part, wave)) / math.sqrt(own) if own else 0.0


def find(samples, first, last, wave):
	"""(where the wave starts in the samples, how alike they are from the end of the attack on)."""
	probe = wave[ATTACK:ATTACK + PROBE]
	best = max(range(max(0, first) + ATTACK, min(last, len(samples) - PROBE)),
		key=lambda at: likeness(samples, at, probe))
	return best - ATTACK, likeness(samples, best, wave[ATTACK:])


def measure(audio):
	"""For each step: (name, samples from the first half's start to the second's) or (name, None), and how alike what
	was found is."""
	left, right = audio
	wave = noise(WAVE_SEED)
	even = [w if i % 2 == 0 else 0 for i, w in enumerate(wave)]
	odd = [w if i % 2 else 0 for i, w in enumerate(wave)]
	peak = max(abs(s) for s in left)
	start = next(i for i, s in enumerate(left) if abs(s) > peak / 100)
	found = []
	for name, unit, sides in STEPS:
		at = start + unit * STEP_FRAMES * FIELD_SAMPLES
		first, last = int(at - BEFORE), int(at + AFTER)
		if sides:
			a, alike_a = find(left, first, last, even)
			b, alike_b = find(right, first, last, odd)
			found.append((name, b - a, min(alike_a, alike_b)))
		else:
			found.append((name, None, find(left, first, last, wave)[1]))
	return found


def check(lines, audio):
	"""(what, problem or None) for each thing checked in the disc that starts them together."""
	said = {line.split()[0]: [int(n) for n in line.split()[1:]] for line in lines if len(line.split()) == 3}
	results = [
		("the samples load", None if said.get("load") == [0, 0] else str(said.get("load"))),
		("8 wrong groups refused, nothing queued", None if said.get("arguments") == [8, 0]
			else str(said.get("arguments"))),
		("every step's group queued", None if said.get("steps") == [0, 0] else str(said.get("steps"))),
		("14 slots go in one call, and with no room a group is refused", None if said.get("full") == [0, -3]
			else str(said.get("full"))),
	]
	for name, apart, alike in measure(audio):
		if apart is None:
			results.append((f"{name}: they add up to the wave, {alike:.5f} alike",
				None if alike >= ALIKE else "not the wave"))
		else:
			results.append((f"{name}: {apart} samples apart, {alike:.5f} alike",
				None if apart == 0 and alike >= ALIKE else "not at the same sample"))
	return results


def check_control(audio):
	results = []
	for name, apart, alike in measure(audio):
		if apart is None:
			results.append((f"control, {name}: {alike:.5f} alike", None if alike < UNLIKE else "it sounds like the wave"))
		else:
			results.append((f"control, {name}: {apart} samples apart, {alike:.5f} alike",
				None if apart != 0 and alike >= ALIKE else "the control starts them together"))
	return results


def main():
	parser = argparse.ArgumentParser(description="Several slots started at the same sample (#1064).")
	parser.add_argument("reference", help="the reference build of the sdk (its CMakeCache.txt)")
	parser.add_argument("--keep", metavar="FOLDER", help="run in this folder and keep it")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()

	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(f"sound_together.py: {e}")
		return 2
	print(f"emulator: {run}")
	if run.kind != "native":
		print("sound_together.py: --audio is the native emulator's (chevoz_headless, #105)", file=sys.stderr)
		return 2

	base = sci_project.folder(args.keep, "janus-sound_together-")
	try:
		_sdk, entries = sci_project.sdk_folder(args.reference)
		sci_project.build(entries, Path(__file__).resolve().parent / PROJECT, base)

		results = []
		for disc in (DISC, CONTROL):
			wav = base / f"{disc}.wav"
			lines = sci_project.run_disc(run, base, disc, FRAMES, ["--audio", str(wav)], until=LAST_LINE)
			if LAST_LINE not in lines:
				results.append((disc, "it did not reach its end\n" + "\n".join(lines[-10:])))
			audio = program_samples(wav)
			results += check(lines, audio) if disc == DISC else check_control(audio)

		failed = 0
		for what, problem in results:
			if problem:
				failed += 1
				print(f"FAIL {what}: {problem}")
			else:
				print(f"ok   {what}")
		if failed:
			print(f"FAIL {failed} checks")
			return 1
		print("ok")
		return 0
	except sci_project.ProjectError as e:
		print(e)
		return 1
	finally:
		sci_project.remove(args.keep, base)


if __name__ == "__main__":
	sys.exit(main())
