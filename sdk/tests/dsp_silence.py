#!/usr/bin/env python3
"""
Name:         dsp_silence.py
Description:  A DSP program that stores floats starts in silence, and with nothing of the one before in TEMP or MEMS
              (scsp/dsp.h, #1238), and its load leaves nothing in the ring
Version:      0.1.0
Created:      30-12-2026
Modified:     30-12-2026
Author:       Sebastian Toyos

    py sdk/tests/dsp_silence.py <build> [--keep FOLDER] [--emulator native|PATH] [--config INI] [--bios us|eur|jp|PATH]
        [--bios-dir DIR]

<build> is the sdk's build tree: its toolchain and host tools build sdk/tests/dsp_silence, a project outside sdk/, in a
temporary folder (or --keep's). The program must print "wrong 0".

An echo that reads its ring as floats is loaded with nothing sent to it and its return open. Over a ring cleared with its
silent word, every sample of the left must be 0. The control, the same over a ring cleared with 0000H, must be heard: for
the echo's delay, at half of full scale by the echo's gain.

Then a program takes the echo's place with TEMP and MEMS full: none of their words may be left. The control is a disc whose
loader doesn't clear them, where they all are.

And 200 loads of an echo of words as they are, each waiting a little more than the one before: none may leave a word in
the ring. The control is a disc whose loader writes each step's words in the registers' order, the access before its format,
where some do.

The fourth disc is the console's probe (probe.c): what it prints on the native is checked against the emulator's format,
which is what the console is to be asked about.
"""

import argparse
import subprocess
import sys
from pathlib import Path

import dsp_effect
import framecheck
import sci_project

FRAMES = 2400
DISC, UNCLEARED, ORDERED, PROBE = "dsp_silence", "dsp_silence_uncleared", "dsp_silence_ordered", "dsp_float"
# main.c's: the echo's delay and gain, and TEMP's and MEMS's words.
DELAY, GAIN = 4000, 1 / 4
TEMP_WORDS, MEMS_WORDS = 256, 64
# The start of the line that counts the loads that left a word in the ring.
STRAYS = "loads that left a word in the ring:"
# What 0000H is as a float, of full scale.
ZERO_AS_FLOAT = 0x400000 / 0x800000
TOLERANCE = 0.01
# The probe's lines by the emulator's format: the word, as a float, as it is, and the float by EFREG.
PROBE_LINES = ("0000 400000 000000 4000", "6000 000000 600000 0000", "a zero written as a float 6000")


def judge_audio(path):
	"""[(ok, line)] of the two cases, each from its marker on the right."""
	cases = dsp_effect.sounds_get(path, 2)
	if len(cases) != 2:
		return [(False, f"{len(cases)} markers in the audio")]
	found = []
	(left, _right), (control, _right_control) = cases
	loud = sum(sample != 0 for sample in left)
	found.append((loud == 0 and len(left) > DELAY, f"the silent word: {loud} of {len(left)} samples on the left aren't 0"))
	heard = [abs(sample) for sample in control if sample != 0]
	peak = max(heard, default=0)
	want = ZERO_AS_FLOAT * GAIN
	found.append((abs(len(heard) - DELAY) <= 2 and abs(peak - want) <= TOLERANCE,
		f"control, the ring cleared with 0000H: {len(heard)} samples heard of {DELAY}, the most {peak:.4f} of {want:.4f}"))
	return found


def main():
	parser = argparse.ArgumentParser(description="What a DSP program finds when it is loaded (#1238), and its controls.")
	parser.add_argument("build", help="the sdk's build tree")
	parser.add_argument("--keep", metavar="FOLDER", help="build and run there and leave it")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()
	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(f"dsp_silence: {e}")
		return 2
	if run.kind != "native":
		print("dsp_silence: --sci-out and --audio are the native emulator's (chevoz_headless)")
		return 2

	base = None
	found = []
	try:
		_sdk, entries = sci_project.sdk_folder(args.build)
		base = sci_project.folder(args.keep, "janus-dsp-silence-")
		sci_project.build(entries, Path(__file__).resolve().parent / "dsp_silence", base)

		for disc in (DISC, UNCLEARED, ORDERED):
			wav = base / f"{disc}.wav"
			lines = sci_project.run_disc(run, base, disc, FRAMES, ("--audio", str(wav)), until="end")
			said = "; ".join(line for line in lines if line)
			clean = "wrong 0" in lines and "left over: TEMP 0, MEMS 0" in lines
			strays = next((int(line.split(": ")[1].split()[0]) for line in lines if line.startswith(STRAYS)), None)
			if disc == DISC:
				found.append((clean and strays == 0, f"{disc}: {said}"))
				found += [(ok, f"{disc}, {line}") for ok, line in judge_audio(wav)]
			elif disc == UNCLEARED:
				full = f"left over: TEMP {TEMP_WORDS}, MEMS {MEMS_WORDS}"
				found.append(("wrong 0" in lines and full in lines, f"control, {disc}: {said}"))
			else:
				found.append(("end" in lines and bool(strays), f"control, {disc}: {said}"))

		lines = sci_project.run_disc(run, base, PROBE, FRAMES, until="end")
		missing = [line for line in PROBE_LINES if line not in lines]
		found.append((not missing, f"{PROBE}: {'; '.join(line for line in lines if line)}"))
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
