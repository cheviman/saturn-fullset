#!/usr/bin/env python3
"""
Name:         make_music.py
Description:  Writes the music sample's sounds (#17) with Python's own wave module: music.wav, 8 bits, stereo,
              22,050 Hz, an introduction and a part that loops, whose decoded 16-bit samples are twice what sound RAM
              holds; and voice.wav, mono, the voice music_voice plays over it (#487).
Version:      0.2.0
Created:      30-11-2026
Modified:     22-12-2026 (0.2.0: voice.wav, #487)
              30-11-2026
Author:       Sebastian Toyos

Integer arithmetic only, so the file is the same bytes on every platform; it is committed, and this script says where
it came from. Run it again only to change it:

    python3 sdk/samples/music/make_music.py
"""

import os
import wave

RATE = 22050
# 8 bits: the WAV's unsigned samples around 128 (the RIFF/WAVE format).
MID8 = 128
# A step of the tune: 3,003 samples, 136 ms. It isn't a multiple of a QOA slice (20 samples), nor is the loop's first
# sample, INTRO_STEPS steps in, of a frame (5,120) or of a block of the feed (4,096): it's sample 96,096.
STEP = 3003
INTRO_STEPS = 32
LOOP_STEPS = 64

# Samples a period at 22,050 Hz, from a C major scale: what makes each note.
NOTES = {
	"C3": 169, "D3": 150, "E3": 134, "F3": 126, "G3": 113, "A3": 100, "B3": 89,
	"C4": 84, "D4": 75, "E4": 67, "F4": 63, "G4": 56, "A4": 50, "B4": 45,
	"C5": 42, "D5": 38, "E5": 33, "G5": 28,
}
# The chords, 8 steps each, and the tune over them, a note a step ("." holds the one before).
CHORDS = [("C3", "E3", "G3"), ("A3", "C4", "E4"), ("F3", "A3", "C4"), ("G3", "B3", "D4")]
TUNE = ("E4 . G4 . C5 . G4 . A4 . E4 . C4 . E4 . F4 . A4 . C5 . A4 . G4 . D4 . B3 . D4 . "
	"E5 . D5 C5 G4 . C5 . A4 C5 E5 . C5 . A4 . F4 A4 C5 . A4 . F4 . G4 . B4 . D5 . G5 .").split()

PEAK_TUNE = 42
PEAK_CHORD = 18
# The voice (#487): mono at 32 kHz, the SDK's setting for speech (docs/decisions.md), in syllables of 3,200 samples
# (0.1 s) with a gap, each a note that falls, so it's told from the music by ear. Its peak and the music's (PEAK_TUNE and
# two PEAK_CHORD) stay under 128 together: the SCSP sums them.
VOICE_RATE = 32000
PEAK_VOICE = 45
SYLLABLES = 12
SYLLABLE = 3200
# The samples of a period at a syllable's start, and how far it grows.
VOICE_PERIOD = 58
VOICE_FALL = 70


def triangle(n, period, peak):
	"""A triangle wave's sample n, from -peak to peak."""
	phase = (n % period) * 4 * peak // period
	return phase - peak if phase < 2 * peak else 3 * peak - phase


def main():
	here = os.path.dirname(os.path.abspath(__file__))
	data = bytearray()
	note = NOTES["C4"]
	struck = 0
	for step in range(INTRO_STEPS + LOOP_STEPS):
		chord = CHORDS[(step // 8) % len(CHORDS)]
		# The introduction is the chords alone, and then the loop has the tune too.
		looping = step >= INTRO_STEPS
		name = TUNE[(step - INTRO_STEPS) % len(TUNE)] if looping else "."
		if name != ".":
			note = NOTES[name]
			struck = step
		for i in range(STEP):
			# A note fades over four steps, and a chord's notes are struck in turn, one a step, left to right.
			since = (step - struck) * STEP + i
			tune = triangle(since, note, PEAK_TUNE) * max(0, 4 * STEP - since) // (4 * STEP) if looping else 0
			arp = chord[step % 3]
			plucked = triangle(i, NOTES[arp], PEAK_CHORD) * (STEP - i) // STEP
			bass = triangle(step % 8 * STEP + i, NOTES[chord[0]] * 2, PEAK_CHORD)
			left = tune + bass + (plucked if step % 2 == 0 else plucked // 3)
			right = tune + bass + (plucked if step % 2 == 1 else plucked // 3)
			data += bytes((MID8 + left, MID8 + right))
	with wave.open(os.path.join(here, "music.wav"), "wb") as w:
		w.setnchannels(2)
		w.setsampwidth(1)
		w.setframerate(RATE)
		w.writeframes(bytes(data))
	print(f"music.wav: {len(data) // 2} samples, the loop from sample {INTRO_STEPS * STEP}")

	voice = bytearray()
	for s in range(SYLLABLES):
		phase = 0
		for i in range(SYLLABLE):
			# The period grows as the syllable goes on, and every other syllable starts lower; the last quarter is silent.
			period = VOICE_PERIOD + (s % 2) * 23 + i * VOICE_FALL // SYLLABLE
			phase = (phase + 4 * PEAK_VOICE) % (4 * PEAK_VOICE * period)
			level = triangle(phase // period, 4 * PEAK_VOICE, PEAK_VOICE) if i < SYLLABLE * 3 // 4 else 0
			voice.append(MID8 + level)
	with wave.open(os.path.join(here, "voice.wav"), "wb") as w:
		w.setnchannels(1)
		w.setsampwidth(1)
		w.setframerate(VOICE_RATE)
		w.writeframes(bytes(voice))
	print(f"voice.wav: {len(voice)} samples")


if __name__ == "__main__":
	main()
