"""
Name:         sgl_level.py
Description:  The level of the CD's sound through SGL's functions on libsgl (#935, #1005), on the native emulator: writes
              an audio track of sines whose peak and frequency are known, different in each channel, with a silence at
              its end, builds sdk/tests/sgl_level from a reference build of the sdk, runs its two discs with --dump and
              --audio, and compares what SND_GetAnlTlVl and SND_GetAnlHzVl gave in each frame with the arithmetic of the
              bands snd.c asks scsp/cd_level.h for.
Version:      0.1.0
Created:      24-12-2026
Modified:     24-12-2026
Author:       Sebastian Toyos

What SGL's own give with a sound isn't measured (#1004), so this doesn't say that ours are equal: it says that each value
is what snd.c's comment says it is, of its side and of its band, 0 with nothing playing as SGL's (sound.md). A sine of
peak P has a mean distance from 0 of 2 P / pi, and a band multiplies it by its filter's gain at the sine's frequency
(cd_level.py's gain()). The controls: the silence, where every level is 0; each part of the track against the others'
values, which must not pass; and the disc that never starts the analysis, whose levels are all 0. The CD's level is never
set, so the run's sound must be silence.

    py sdk/tests/sgl_level.py reference [--keep FOLDER] [emulator options]
"""

import argparse
import math
import struct
import sys
from pathlib import Path

import framecheck
import sci_project
from cd_level import gain

# The WAV's reader is emu/tests/compare/audio_hash.py's (#105).
sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "emu" / "tests" / "compare"))
from audio_hash import parse_wav  # noqa: E402

PROJECT = "sgl_level"
DISC = "sgl_level"
CONTROL = "sgl_level_off"
# The program starts near frame 860 with the US BIOS and keeps 520 frames.
FRAMES = 1700
LAST_LINE = "done 0"

RATE = 44100
SECTOR = 2352
# The track's parts: (left's frequency, its peak, the right's, its peak), PART_SECONDS each.
PARTS = ((100, 16000, 1000, 8000), (1000, 16000, 6000, 16000), (8000, 16000, 100, 4000), (1000, 1000, 0, 0),
	(0, 0, 0, 0))
PART_SECONDS = 1.5
# An NTSC field at 320 dots: 263 lines of 1,708 cycles of 26,874,100 Hz (ST-169-R1, table 1.1).
FIELD_SECONDS = 263 * 1708 / 26874100
# The part of each part that is read: 0.5 s in, thirty times the mean's 16 ms, to 0.1 s before its end.
SETTLE_SECONDS, END_SECONDS = 0.5, 0.1

# main.c's.
FIELDS = 520
FIELD_WORDS = 8
RESULTS_OFFSET = 0x40000
# snd.c's: each band's centre, its width a hertz less, and the mean's time.
CENTRES = (150, 1000, 5600)
LEVEL_TIME = 16
LEVELS = ("whole", "low", "mid", "high")
# How far a level may be from its value: 2% and what the DSP's products drop, a third of a unit a millisecond
# (scsp/cd_level.h); and what a mean this short shakes with a 100 Hz sine, which the mean of the frames read takes out.
ERROR, ERROR_LOW = 0.02, 1 + LEVEL_TIME / 3
# The most the program's sound may hold: nothing.
SILENCE = 0.0


def expected(frequency, peak):
	"""The four levels of a sine."""
	mean = 2 * peak / math.pi
	return [mean] + [mean * gain(centre, centre - 1, frequency) for centre in CENTRES]


def track():
	samples = bytearray()
	per_part = int(PART_SECONDS * RATE)
	for left, left_peak, right, right_peak in PARTS:
		for n in range(per_part):
			samples += struct.pack("<hh", round(left_peak * math.sin(2 * math.pi * left * n / RATE)),
				round(right_peak * math.sin(2 * math.pi * right * n / RATE)))
	return bytes(samples + bytes(-len(samples) % SECTOR))


def near(got, want):
	return abs(got - want) <= (want * ERROR + ERROR_LOW if want else 0)


def read_fields(dump):
	vram = (dump / "vdp2-vram.bin").read_bytes()
	words = struct.unpack_from(f">{(FIELDS + 1) * FIELD_WORDS}H", vram, RESULTS_OFFSET)
	return [words[i:i + FIELD_WORDS] for i in range(0, len(words), FIELD_WORDS)]


def means(fields, start, part):
	"""The eight levels of a part, each the mean of the fields read."""
	first = start + int((part * PART_SECONDS + SETTLE_SECONDS) / FIELD_SECONDS)
	last = start + int(((part + 1) * PART_SECONDS - END_SECONDS) / FIELD_SECONDS)
	window = fields[first:min(last, FIELDS)]
	return [sum(field[i] for field in window) / len(window) for i in range(FIELD_WORDS)]


def check(fields):
	"""(what, problem or None) for each part of the track."""
	start = next((n for n, field in enumerate(fields) if field[0] > 0), None)
	if start is None:
		return [("the analysis reads a sound", "every level is 0")]
	results = []
	wants = [expected(left, a) + expected(right, b) for left, a, right, b in PARTS]
	for part, want in enumerate(wants):
		got = means(fields, start, part)
		left, a, right, b = PARTS[part]
		text = "; ".join(f"{side} " + " ".join(f"{name} {g:.0f} of {w:.0f}" for name, g, w in
			zip(LEVELS, got[i:i + 4], want[i:i + 4])) for side, i in (("left", 0), ("right", 4)))
		wrong = not all(near(g, w) for g, w in zip(got, want))
		results.append((f"{left} Hz at {a}, {right} Hz at {b}: {text}", "not their values" if wrong else None))
		others = [n for n, other in enumerate(wants) if n != part and all(near(g, w) for g, w in zip(got, other))]
		results.append((f"  and not the {len(wants) - 1} other parts' values", f"passes as part {others}" if others
			else None))
	results.append(("the levels are 0 after the stop", str(fields[FIELDS]) if any(fields[FIELDS]) else None))
	return results


def main():
	parser = argparse.ArgumentParser(description="SGL's analysis of the CD's sound on libsgl (#935).")
	parser.add_argument("reference", help="the reference build of the sdk (its CMakeCache.txt)")
	parser.add_argument("--keep", metavar="FOLDER", help="run in this folder and keep it")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()

	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(f"sgl_level.py: {e}")
		return 2
	print(f"emulator: {run}")
	if run.kind != "native":
		print("sgl_level.py: --audio is the native emulator's (chevoz_headless, #105)", file=sys.stderr)
		return 2

	base = sci_project.folder(args.keep, "janus-sgl_level-")
	try:
		audio = base / "track.bin"
		audio.write_bytes(track())
		_sdk, entries = sci_project.sdk_folder(args.reference)
		sci_project.build(entries, Path(__file__).resolve().parent / PROJECT, base,
			[f"-DCDDA_TRACK={audio.as_posix()}"])

		results = []
		for disc in (DISC, CONTROL):
			wav, dump = base / f"{disc}.wav", base / f"{disc}-dump"
			dump.mkdir(exist_ok=True)
			frames = sci_project.run_disc_frames(run, base, disc, FRAMES, ["--audio", str(wav), "--dump", str(dump)],
				until=LAST_LINE)
			lines = [line for _, line in frames]
			if lines[:2] != ["start 0", "play 0"] or LAST_LINE not in lines:
				results.append((disc, "it did not play the track to its end\n" + "\n".join(lines[-10:])))
				continue
			fields = read_fields(dump)
			if disc == CONTROL:
				results.append(("control: the analysis not started, every level 0",
					"a level that isn't" if any(any(field) for field in fields) else None))
				continue
			results += check(fields)
			data = parse_wav(wav)
			samples = struct.unpack(f"<{len(data) // 4}f", data)
			played = samples[2 * int((frames[1][0] + 2) * FIELD_SECONDS * RATE):]
			most = max(abs(s) for s in played)
			results.append((f"the CD's level not set: the loudest of {len(played) // 2} samples is {most:.6f}",
				None if most <= SILENCE else "something is heard"))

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
