"""
Name:         sgl_level.py
Description:  The level of the CD's sound through SGL's functions on libsgl (#935, #1005), on the native emulator: writes
              an audio track of sines whose peak and frequency are known, different in each channel, with a silence
              before the last, builds sdk/tests/sgl_level from a reference build of the sdk, runs its two discs with --dump and
              --audio, and compares what SND_GetAnlTlVl and SND_GetAnlHzVl gave in each frame with the arithmetic of the
              bands snd.c asks scsp/cd_level.h for.
Version:      0.2.0
Created:      24-12-2026
Modified:     25-12-2026 (0.2.0: the names, the fall and the stop as SGL's are measured, #1052)
Author:       Sebastian Toyos

What is SGL's here is spec/sgl/sound.md's, from records/snd_analysis.txt: high has the low notes and low the high ones,
a level halves in each of the 62.6 updates a second when the sound stops, it is 0 with nothing playing, and
SND_StopVlAnl leaves the values as they were. What is ours is each value with a sound, the mean of every sample where
SGL's looks at one in some 700 (docs/decisions.md, #1052). A sine of peak P has a mean distance from 0 of 2 P / pi, and
a band multiplies it by its filter's gain at the sine's frequency (cd_level.py's gain()). The controls: the silence,
where every level is 0; each part of the track against the others' values, which must not pass; and the disc that never
starts the analysis, whose levels are all 0. The CD's level is never set, so the run's sound must be silence.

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
# The program starts near frame 860 with the US BIOS and keeps 560 frames.
FRAMES = 1800
LAST_LINE = "done 0"

RATE = 44100
SECTOR = 2352
# The track's parts: (left's frequency, its peak, the right's, its peak), PART_SECONDS each and the last one longer, so
# that it is playing when the analysis stops.
PARTS = ((100, 16000, 1000, 8000), (1000, 16000, 6000, 16000), (8000, 16000, 100, 4000), (1000, 1000, 0, 0),
	(0, 0, 0, 0), (100, 8000, 8000, 12000))
SILENT = 4
PART_SECONDS, LAST_SECONDS = 1.5, 4
# An NTSC field at 320 dots: 263 lines of 1,708 cycles of 26,874,100 Hz (ST-169-R1, table 1.1).
FIELD_SECONDS = 263 * 1708 / 26874100
# The part of each part that is read: 0.5 s in, thirty times the mean's 16 ms, to 0.1 s before its end.
SETTLE_SECONDS, END_SECONDS = 0.5, 0.1

# main.c's.
FIELDS = 560
# After those: the levels as soon as the analysis stops, and once it has been stopped for 30 frames.
STOPPED = 2
FIELD_WORDS = 8
RESULTS_OFFSET = 0x40000
# snd.c's: each band's centre, its width a hertz less, and the mean's time.
CENTRES = (150, 1000, 5600)
LEVEL_TIME = 23
# The names in SGL's order in SndCdHzSrVl, which are the bands' from the lowest up.
LEVELS = ("whole", "high", "mid", "low")
# SGL's updates a second, each half of the one before in silence, and how far a frame's part of that may be from it. The
# levels read are those far from what the DSP's products drop.
UPDATES, FALL_ERROR = 62.6, 0.04
FALL_LEAST, FALL_MOST = 300, 2000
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
	for part, (left, left_peak, right, right_peak) in enumerate(PARTS):
		seconds = LAST_SECONDS if part == len(PARTS) - 1 else PART_SECONDS
		for n in range(int(seconds * RATE)):
			samples += struct.pack("<hh", round(left_peak * math.sin(2 * math.pi * left * n / RATE)),
				round(right_peak * math.sin(2 * math.pi * right * n / RATE)))
	return bytes(samples + bytes(-len(samples) % SECTOR))


def near(got, want):
	return abs(got - want) <= (want * ERROR + ERROR_LOW if want else 0)


def read_fields(dump):
	vram = (dump / "vdp2-vram.bin").read_bytes()
	words = struct.unpack_from(f">{(FIELDS + STOPPED) * FIELD_WORDS}H", vram, RESULTS_OFFSET)
	return [words[i:i + FIELD_WORDS] for i in range(0, len(words), FIELD_WORDS)]


def means(fields, start, part):
	"""The eight levels of a part, each the mean of the fields read."""
	first = start + int((part * PART_SECONDS + SETTLE_SECONDS) / FIELD_SECONDS)
	last = start + int(((part + 1) * PART_SECONDS - END_SECONDS) / FIELD_SECONDS)
	window = fields[first:min(last, FIELDS)]
	return [sum(field[i] for field in window) / len(window) for i in range(FIELD_WORDS)]


def fall(fields, start):
	"""What of the right side's level is left a frame later, in the silence of part SILENT - 1's right side."""
	first = start + int((SILENT - 1) * PART_SECONDS / FIELD_SECONDS)
	levels = [field[FIELD_WORDS // 2] for field in fields[first:first + 20]]
	return [b / a for a, b in zip(levels, levels[1:]) if a <= FALL_MOST and b >= FALL_LEAST]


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
	halves = 0.5 ** (UPDATES * FIELD_SECONDS)
	falls = fall(fields, start)
	results.append((f"in silence a frame leaves {' '.join(f'{f:.3f}' for f in falls)} of the level, SGL's {halves:.3f}",
		None if falls and all(abs(f - halves) <= FALL_ERROR for f in falls) else "not SGL's fall"))
	last, stopped, later = fields[FIELDS - 1:FIELDS + STOPPED]
	results.append((f"the stop leaves the levels as they were: {stopped}, and {last} a frame before", None if any(stopped)
		and all(near(s, n) for s, n in zip(stopped, last)) else "it doesn't"))
	results.append(("and 30 frames later they are the same", str(later) if later != stopped else None))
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
