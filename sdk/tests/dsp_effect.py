#!/usr/bin/env python3
"""
Name:         dsp_effect.py
Description:  A DSP program of the program's own is heard as its arithmetic says (scsp/dsp.h, #1019): an echo of a slot's
              sound, its registers read back, a second effect in a longer ring, and what the calls refuse
Version:      0.1.0
Created:      25-12-2026
Modified:     25-12-2026
Author:       Sebastian Toyos

    py sdk/tests/dsp_effect.py <build> [--keep FOLDER] [--emulator native|PATH] [--config INI] [--bios us|eur|jp|PATH]
        [--bios-dir DIR]

<build> is the sdk's build tree: its toolchain and host tools build sdk/tests/dsp_effect, a project outside sdk/, in a
temporary folder (or --keep's). The program checks by itself every error of the calls, where the ring goes, that it is
cleared, and the DSP's registers after each load; it prints what is wrong, and must print "wrong 0".

Then it plays five sounds of noise. Each is on the right as it is, and goes to the DSP, whose output is on the left. So
the left must be the right so many samples before, by the effect's gain, within TOLERANCE of 32768: the first sound, the
second, played with nothing said again of its send, and the third, with an effect whose delay the shortest ring doesn't
hold. In the fourth, sent at 0, and the fifth, with the DSP stopped, the left must be silent.

//? The DSP takes a slot's sound a sample or two after the DAC does, by the emulator: what is checked is that it is the same
number, 0 to LATE_MAX, in the three. The console's isn't measured.

The controls: the disc that loads no program, whose left must be silent in the five, and each sound judged by a delay one
sample longer and by the other effect's gain, which must fail.
"""

import argparse
import array
import subprocess
import sys
from pathlib import Path

import framecheck
import sci_project

ROOT = Path(__file__).resolve().parents[2]
# The WAV's reader is the emulator's repository's, as cdda.py's.
sys.path.insert(0, str(ROOT / "emu" / "tests" / "compare"))
from audio_hash import parse_wav  # noqa: E402

FRAMES = 2400
DISC, CONTROL = "dsp_effect", "dsp_effect_control"
# main.c's sounds: the delay and the gain of each, or None for a silent left.
A, B = (1000, 1 / 2), (12000, 1 / 4)
SOUNDS = (("the first effect", A), ("again", A), ("the second effect", B), ("sent at 0", None), ("the DSP stopped", None))
SAMPLES = 20000

QUIET = 4000
FULL = 32768
# Two products of the DSP, each short by up to a unit, and the output's rounding.
TOLERANCE = 3
LATE_MAX = 3


def sounds_get(path, count):
	"""The last count sounds of the right channel, each (left, right) from its first sample to the next one's: a sound begins
	after QUIET samples of silence. What comes before the program's start (the BIOS's) isn't taken."""
	both = array.array("f", parse_wav(path))
	left, right = both[0::2], both[1::2]
	starts, quiet = [], QUIET
	for i, sample in enumerate(right):
		if sample == 0:
			quiet += 1
		else:
			if quiet >= QUIET:
				starts.append(i)
			quiet = 0
	starts = starts[-count:] + [len(right)]
	return [(left[a:b], right[a:b]) for a, b in zip(starts, starts[1:])]


def wrong_get(left, right, samples, effect, late):
	"""How many of the left's samples aren't the effect's."""
	delay, gain = effect if effect else (0, 0)
	delay += late
	last = samples + delay
	if len(left) < last:
		return last
	return sum(abs(left[i] - (right[i - delay] * gain if i >= delay else 0)) * FULL > TOLERANCE for i in range(last))


def judge(name, left, right, samples, effect, other):
	"""[(ok, line)] of a sound with an effect, or without one, and its controls. other is an effect it must not be."""
	if not any(right[:samples]):
		return [(False, f"{name}: no sound on the right")]
	if effect is None:
		loud = sum(sample != 0 for sample in left[:samples + QUIET])
		return [(loud == 0, f"{name}: {loud} samples on the left")]
	counts = [wrong_get(left, right, samples, effect, late) for late in range(LATE_MAX + 1)]
	late = counts.index(min(counts))
	found = [(counts[late] == 0, f"{name}: {counts[late]} of {samples + effect[0] + late} samples on the left aren't the "
		f"right's of {effect[0]} + {late} before by {effect[1]}")]
	for what, control in (("a delay one longer", (effect[0] + 1, effect[1])), ("the other's gain", (effect[0], other[1]))):
		count = wrong_get(left, right, samples, control, late)
		found.append((count > samples // 2, f"control, {name}, {what}: {count} aren't"))
	return found


def main():
	parser = argparse.ArgumentParser(description="A DSP program of the program's own (#1019), and its control.")
	parser.add_argument("build", help="the sdk's build tree")
	parser.add_argument("--keep", metavar="FOLDER", help="build and run there and leave it")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()
	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(f"dsp_effect: {e}")
		return 2
	if run.kind != "native":
		print("dsp_effect: --sci-out and --audio are the native emulator's (chevoz_headless)")
		return 2

	base = None
	found = []
	try:
		_sdk, entries = sci_project.sdk_folder(args.build)
		base = sci_project.folder(args.keep, "janus-dsp-effect-")
		sci_project.build(entries, Path(__file__).resolve().parent / "dsp_effect", base)
		for disc in (DISC, CONTROL):
			wav = base / f"{disc}.wav"
			lines = sci_project.run_disc(run, base, disc, FRAMES, ("--audio", str(wav)), until="end")
			found.append(("wrong 0" in lines and "end" in lines, f"{disc}: {'; '.join(line for line in lines if line)}"))
			sounds = sounds_get(wav, len(SOUNDS))
			if len(sounds) != len(SOUNDS):
				found.append((False, f"{disc}: {len(sounds)} sounds in the audio"))
				continue
			for (name, effect), (left, right) in zip(SOUNDS, sounds):
				if disc == CONTROL:
					effect = None
				found += [(ok, f"{disc}, {line}") for ok, line in
					judge(name, left, right, SAMPLES, effect, B if effect == A else A)]
	except sci_project.ProjectError as e:
		print(e)
		return 1
	except subprocess.CalledProcessError as e:
		print(f"FAIL: {e}")
		return 1
	finally:
		if base is not None:
			sci_project.remove(args.keep, base)

	for ok, line in found:
		print(f"{'ok  ' if ok else 'FAIL'} {line}")
	failed = sum(not ok for ok, _line in found)
	print("PASS" if failed == 0 else f"FAIL {failed}")
	return 1 if failed else 0


if __name__ == "__main__":
	sys.exit(main())
