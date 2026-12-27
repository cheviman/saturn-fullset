#!/usr/bin/env python3
"""
Name:         effects_sample.py
Description:  Checks the effects sample (#1096) on the native emulator, with a RAM cartridge: takes its music out of the sound
              that comes out, and holds what is left against the effects' QOA files, sample by sample: one alone, four
              together, one again from the pool and one that loops.
Version:      0.1.0
Created:      27-12-2026
Modified:     27-12-2026
Author:       Sebastian Toyos

The references are the disc's MUSIC.QOA and the effects' files, decoded by tools/tests/qoa_ref.py, written from the
format's specification. All of it plays at 22,050 Hz, half the slots' rate. Every second output is one of the music's
samples (audio_stream.py's Player finds which), and there the music's part is known and taken off. An effect that starts at
the other output has there the point halfway between two of its samples, their mean ("primary interpolation", ST-077-R2 p.
11). Only the first outputs of a key on aren't compared.

The control: the shot's file with one sample changed must not pass.

    py sdk/tests/effects_sample.py <build>/samples/effects/effects.cue [--emulator native|PATH] [--config INI]
        [--bios us|eur|jp|PATH] [--bios-dir DIR] [--keep FOLDER]
"""

import argparse
import math
import sys
from pathlib import Path

import framecheck
import sci_project
from audio_stream import ATTACK, GAIN_TOLERANCE_DB, STEP, Player, sequence
from music_sample import Sound
import qoa_ref

# The program's first round of sounds, DEMO_FRAMES frames of main.c's from around frame 900.
FRAMES = 1420
RATE = 22050
MUSIC_LOOP = 96096
MUSIC_LEVEL = 0x10
CARTRIDGE = "ram-1m"
# The outputs of the music's samples compared: 1 to a sample, all but the attack's.
SAMPLE = 44100 // RATE
SKIP = ATTACK // SAMPLE
# How far what is left may be from the effects' samples, in 16-bit steps: a slot rounds down what it interpolates and what
# its level leaves, so four are up to 6.4 below their sum (measured, 1.9 in the mean).
NEAR = 7
# The gain fitted to the first effect may be this far from full level's (audio_stream.py's GAIN_TOLERANCE_DB).
# Silence between two effects, in samples: 0.2 s.
GAP = 4410
LOOP_COMPARED = 25000


def left_over(sound, player, music):
	"""What each of the music's samples leaves in the output, in 16-bit steps."""
	sides = []
	for c in range(2):
		out = sound.sides[c][player.at::SAMPLE]
		count = min(len(out), len(music[c]))
		sides.append([(out[n] - music[c][n] * player.gain) / STEP for n in range(count)])
	return sides


def pieces(sides):
	"""Where each effect starts and ends."""
	out = []
	last = None
	for n, pair in enumerate(zip(*sides)):
		if max(map(abs, pair)) > NEAR:
			if last is None or n - last > GAP:
				out.append([n, n])
			out[-1][1] = last = n
	return out


def gain_fit(side, wants, heard):
	"""The gain of the effect heard there, by least squares against the one of wants that is nearest."""
	best = None
	for want in wants:
		power = sum(v * v for v in want[SKIP:])
		for at in range(max(0, heard - 2 * SKIP), heard + 3):
			gain = sum(side[at + n] * want[n] for n in range(SKIP, len(want))) / power
			off = sum((side[at + n] - gain * want[n]) ** 2 for n in range(SKIP, len(want)))
			if best is None or off < best[0]:
				best = off, gain
	return best[1]


def halfway(samples, after=0):
	"""The points between each sample and the next: what a slot half a step off gives."""
	return [(a + b) / 2 for a, b in zip(samples, samples[1:] + [after])]


def differ(sides, want, at):
	"""The first sample of want that isn't what is left there, or None."""
	for n in range(SKIP, len(want)):
		if any(at + n >= len(side) or abs(side[at + n] - want[n]) > NEAR for side in sides):
			return n
	return None


def find(sides, wants, heard):
	"""(where one of wants starts, near where something is heard, and the first sample that isn't its own, or None)."""
	best = None
	for want in wants:
		for at in range(max(0, heard - 2 * SKIP), heard + 3):
			bad = differ(sides, want, at)
			if bad is None:
				return at, None
			if best is None or bad > best[1]:
				best = at, bad
	return best


def main():
	parser = argparse.ArgumentParser(description="The effects sample (#1096) on the native emulator.")
	parser.add_argument("cue", help="the sample's disc, effects.cue")
	parser.add_argument("--keep", metavar="FOLDER", help="run in this folder and keep it")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()
	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(f"effects_sample: {e}")
		return 2
	if run.kind != "native":
		print("effects_sample: --audio needs the native emulator")
		return 2
	print(f"emulator: {run}")

	cue = Path(args.cue).resolve()
	files = cue.parent / f"{cue.stem}.cd"
	assets = cue.parent / f"{cue.stem}.assets"
	paths = {"music": files / "MUSIC.QOA", "blast": files / "BLAST.QOA",
		**{name: assets / f"{name}.qoa" for name in ("shot", "coin", "hit", "engine")}}
	sounds = {}
	for name, path in paths.items():
		if not path.is_file():
			print(f"FAIL: {path} not found: build the sample first")
			return 1
		rate, channels, samples = qoa_ref.decode(path.read_bytes())
		if (rate, channels) != (RATE, 2 if name == "music" else 1):
			print(f"FAIL: {path.name} is {rate} Hz, {channels} channels")
			return 1
		sounds[name] = samples

	base = sci_project.folder(args.keep, "effects-sample-")
	try:
		wav = base / "audio.wav"
		code, _, stderr = framecheck.run_emulator(run, cue, FRAMES, base / "frame.png", None, None,
			extra_args=["--audio", str(wav), "--cart", CARTRIDGE])
		if code not in (0, 1) or not wav.is_file():
			print(f"FAIL: {cue.name}, {FRAMES} frames (exit {code}): {stderr[-1000:]}")
			return 1
		sound = Sound(wav)
	finally:
		sci_project.remove(args.keep, base)

	music = sequence(sounds["music"], 2, len(sounds["music"]) // 2 + 100000, MUSIC_LOOP)
	player = Player(sound, MUSIC_LEVEL)
	fail = player.begin(music, SAMPLE)
	if fail:
		print(f"FAIL: the music: {fail}")
		return 1
	# The attack is left out where the music starts too.
	sides = [side[SKIP:] for side in left_over(sound, player, music)]

	four = [sounds[name] for name in ("shot", "coin", "hit", "blast")]
	together = [sum(s[n] for s in four if n < len(s)) for n in range(max(map(len, four)))]
	lap = sounds["engine"][:-1]
	loop = [lap[n % len(lap)] for n in range(LOOP_COMPARED)]
	between = halfway(lap, sounds["engine"][-1])
	loop_between = [between[n % len(lap)] for n in range(LOOP_COMPARED)]
	steps = [("one alone", sounds["shot"], None), ("four together, one of them in the cartridge", together, None),
		("one again from the pool", sounds["shot"], None), ("a loop", loop, loop_between)]

	found = pieces(sides)
	failed = 0
	if len(found) < len(steps):
		print(f"FAIL: {len(found)} effects heard over the music, not {len(steps)}")
		failed += 1
	if found:
		gain = gain_fit(sides[0], [sounds["shot"], halfway(sounds["shot"])], found[0][0])
		db = 20 * math.log10(gain) if gain > 0 else -math.inf
		if abs(db) < GAIN_TOLERANCE_DB:
			sides = [[v / gain for v in side] for side in sides]
			print(f"ok   an effect at full level, {db:+.3f} dB")
		else:
			print(f"FAIL an effect at full level: {db:+.3f} dB")
			failed += 1
	for (name, want, between), (heard, last) in zip(steps, found):
		at, bad = find(sides, [want, between or halfway(want)], heard)
		if bad is not None:
			print(f"FAIL {name}: sample {bad} of {len(want)} isn't the file's")
			failed += 1
		elif between is None and last > at + len(want) + SKIP:
			print(f"FAIL {name}: something is heard {last - at - len(want)} samples after its end")
			failed += 1
		else:
			print(f"ok   {name}: {len(want) - SKIP} samples over the music")
	if found:
		changed = list(sounds["shot"])
		changed[5000] += 40
		bad = find(sides, [changed, halfway(changed)], found[0][0])[1]
		if bad in (4999, 5000):
			print(f"ok   control, a file with a sample changed: sample {bad}")
		else:
			print("FAIL control: a file with a sample changed passed")
			failed += 1
	print(f"FAIL {failed} checks" if failed else "ok")
	return 1 if failed else 0


if __name__ == "__main__":
	sys.exit(main())
