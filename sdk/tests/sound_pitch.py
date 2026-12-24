"""
Name:         sound_pitch.py
Description:  A slot's pitch changed while it plays (#999), on the native emulator: builds sdk/tests/sound_pitch from a
              reference build of the sdk, runs its two discs with --audio, --sci-out and --dump, and checks the pitch
              of each step in the audio, that no change is heard as a click, what the calls return, and the 32 slots'
              registers after the call that sets them all. In the control the sample is played again at each new pitch,
              and the clicks are there.
Version:      0.1.0
Created:      24-12-2026
Modified:     24-12-2026
Author:       Sebastian Toyos

The reference is arithmetic, never an earlier output: the ratio of OCT and FNS (ST-077-R2 p. 73), the sine's own slope,
which no two samples in a row can pass, and TL's 6 dB for 16 steps (p. 72).

    py sdk/tests/sound_pitch.py reference [--keep FOLDER] [emulator options]
"""

import argparse
import math
import struct
import sys
from pathlib import Path

import framecheck
import sci_project

# The WAV's reader is emu/tests/compare/audio_hash.py's (#105), which refuses anything but the --audio format: 32-bit
# float stereo at 44,100 Hz.
sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "emu" / "tests" / "compare"))
from audio_hash import parse_wav  # noqa: E402

PROJECT = "sound_pitch"
DISC = "sound_pitch"
CONTROL = "sound_pitch_replay"
# SDK discs reach their program around frame 855 with the US BIOS; the steps take some 190 fields.
FRAMES = 1200
LAST_LINE = "done"

RATE = 44100
# An NTSC field at 320 dots: 263 lines of 1,708 cycles of 26,874,100 Hz (ST-169-R1, table 1.1).
FIELD_SAMPLES = 263 * 1708 / 26874100 * RATE
# main.c's SINE_PERIOD, STEP_FRAMES and SLIDE_FNS
PERIOD = 64
STEP_FRAMES = 30
SLIDE_FNS = 16
# The steps that hold their pitch, after main.c's: (name, OCT, FNS, TL), None the slide's.
STEPS = [("the play's own", 0, 0, 0), ("3/2", 0, 512, 0), None, ("2", 1, 0, 0), ("1/2", -1, 0, 0),
	("1 and 6 dB down", 0, 0, 16)]
# The frames of a step left out at its ends: the program's frame, and the command's way to the driver.
STEP_EDGE = 3
# How far a step's frequency may be from its own: a crossing is placed between two samples, and the window is 24 fields.
FREQUENCY_ERROR = 0.001
# TL 16 is 6 dB (ST-077-R2 p. 72, Table 4.18), and how far from its ratio the peak may be.
LEVEL_RATIO, LEVEL_ERROR = 0.5, 0.02
# How far over the sine's own slope two samples in a row may be: the slot's interpolation and its 16 bits.
SLOPE_MARGIN = 1.05


def ratio(octave, fns):
	return 2.0 ** octave * (1024 + fns) / 1024


def left(path):
	data = parse_wav(path)
	return [s[0] for s in struct.iter_unpack("<ff", data[:len(data) // 8 * 8])]


def frequency(samples):
	"""The sine's frequency from its first rising crossing to its last."""
	at = [i + samples[i] / (samples[i] - samples[i + 1]) for i in range(len(samples) - 1)
		if samples[i] < 0 <= samples[i + 1]]
	return (len(at) - 1) / (at[-1] - at[0]) * RATE if len(at) > 1 else 0.0


def sound(samples):
	"""The program's sound: from the first sample over a hundredth of the most, to the end of its steps."""
	peak = max(abs(s) for s in samples)
	start = next(i for i, s in enumerate(samples) if abs(s) > peak / 100)
	return start, peak


def program_samples(path):
	"""The audio from the program's start on: the BIOS's jingle is before it."""
	samples = left(path)
	return samples[int(850 * FIELD_SAMPLES):]


def clicks(samples, start, peak):
	"""The pairs of samples in a row further apart than the fastest of the steps' sines goes, before the last step: that
	one changes the level too, and TL has no ramp (it is a jump of its own, as scsp_sound_level_set()'s)."""
	most = peak * 2 * math.pi * ratio(1, 0) / PERIOD * SLOPE_MARGIN
	end = start + int(FIELD_SAMPLES * (STEP_FRAMES * (len(STEPS) - 1) - STEP_EDGE))
	return [i for i in range(start + 1, min(end, len(samples) - 1)) if abs(samples[i + 1] - samples[i]) > most]


def check(lines, samples, registers):
	"""(what, problem or None) for each thing checked in the library disc's run."""
	said = {line.split()[0]: [int(n) for n in line.split()[1:]] for line in lines if len(line.split()) == 3}
	results = [
		("the sample loads", None if said.get("load") == [0, 0] else str(said.get("load"))),
		("6 wrong arguments refused", None if said.get("arguments") == [6, 0] else str(said.get("arguments"))),
		("every step's call queued", None if said.get("steps") == [0, 0] else str(said.get("steps"))),
		("the 32 slots' changes go in one call, and 61 changes are refused whole",
			None if said.get("all") == [0, -3] else str(said.get("all"))),
	]

	start, peak = sound(samples)
	for i, step in enumerate(STEPS):
		if step is None:
			continue
		name, octave, fns, level = step
		window = samples[start + int(FIELD_SAMPLES * (i * STEP_FRAMES + STEP_EDGE)):
			start + int(FIELD_SAMPLES * ((i + 1) * STEP_FRAMES - STEP_EDGE))]
		want, got = RATE / PERIOD * ratio(octave, fns), frequency(window)
		wrong = abs(got / want - 1) > FREQUENCY_ERROR
		high = max(window) / peak
		if level:
			wrong = wrong or abs(high - LEVEL_RATIO) > LEVEL_ERROR
		results.append((f"step {name}: {got:.2f} Hz, of {want:.2f}; the peak {high:.3f} of the first's",
			"not its pitch or level" if wrong else None))

	found = clicks(samples, start, peak)
	results.append((f"{len(found)} clicks in the pitch's changes, the slide's {STEP_FRAMES} among them",
		"a change is heard" if found else None))

	wrong = [n for n in range(32)
		if struct.unpack_from(">H", registers, n * 0x20 + 0x10)[0] != (((n % 16 - 8) & 15) << 11 | n * 33)]
	results.append(("the 32 slots' $10 hold the pitches of the call", f"slots {wrong} don't" if wrong else None))
	return results


def check_control(samples):
	start, peak = sound(samples)
	found = clicks(samples, start, peak)
	return [(f"control: {len(found)} clicks when the sample is played again at each pitch",
		None if found else "the control heard nothing")]


def main():
	parser = argparse.ArgumentParser(description="A slot's pitch changed while it plays (#999).")
	parser.add_argument("reference", help="the reference build of the sdk (its CMakeCache.txt)")
	parser.add_argument("--keep", metavar="FOLDER", help="run in this folder and keep it")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()

	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(f"sound_pitch.py: {e}")
		return 2
	print(f"emulator: {run}")
	if run.kind != "native":
		print("sound_pitch.py: --audio is the native emulator's (chevoz_headless, #105)", file=sys.stderr)
		return 2

	base = sci_project.folder(args.keep, "janus-sound_pitch-")
	try:
		_sdk, entries = sci_project.sdk_folder(args.reference)
		sci_project.build(entries, Path(__file__).resolve().parent / PROJECT, base)

		results = []
		for disc in (DISC, CONTROL):
			wav, dump = base / f"{disc}.wav", base / f"{disc}-dump"
			dump.mkdir(exist_ok=True)
			lines = sci_project.run_disc(run, base, disc, FRAMES, ["--audio", str(wav), "--dump", str(dump)],
				until=LAST_LINE)
			if LAST_LINE not in lines:
				results.append((disc, "it did not reach its end\n" + "\n".join(lines[-10:])))
			samples = program_samples(wav)
			results += check(lines, samples, (dump / "scsp-regs.bin").read_bytes()) if disc == DISC \
				else check_control(samples)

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
