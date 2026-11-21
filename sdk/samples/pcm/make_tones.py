#!/usr/bin/env python3
"""
Name:         make_tones.py
Description:  Writes the pcm sample's two sounds with Python's own wave module: tone16.wav, 16 bits at 22050 Hz,
              and tone8.wav, 8 bits at 11025 Hz, each the same triangle wave (22050 / 48 = 11025 / 24, about 459 Hz)
              over a whole number of periods, so the slot's loop over all of it has no seam.
Version:      0.1.0
Created:      21-11-2026
Modified:     21-11-2026
Author:       Sebastian Toyos

Integer arithmetic only, so the files are the same bytes on every platform; they are committed, and this script
says where they came from. Run it again only to change them:

    python3 sdk/samples/pcm/make_tones.py
"""

import os
import struct
import wave

# How many periods each file holds.
PERIODS = 44
# 16 bits: a peak well inside the 16-bit range.
RATE16 = 22050
PERIOD16 = 48
PEAK16 = 20000
# 8 bits: the WAV's unsigned samples around 128 (the RIFF/WAVE format), a peak of 100 either side.
RATE8 = 11025
PERIOD8 = 24
MID8 = 128
PEAK8 = 100


def triangle(period, peak):
	"""One period of a triangle wave of `period` samples (a multiple of 4), from 0 up to peak, down to -peak and
	back."""
	quarter = period // 4
	out = []
	for i in range(period):
		if i < quarter:
			v = peak * i // quarter
		elif i < 3 * quarter:
			v = peak - 2 * peak * (i - quarter) // (2 * quarter)
		else:
			v = -peak + peak * (i - 3 * quarter) // quarter
		out.append(v)
	return out


def write(path, rate, width, frames):
	with wave.open(path, "wb") as w:
		w.setnchannels(1)
		w.setsampwidth(width)
		w.setframerate(rate)
		w.writeframes(frames)


def main():
	here = os.path.dirname(os.path.abspath(__file__))
	samples16 = triangle(PERIOD16, PEAK16) * PERIODS
	write(os.path.join(here, "tone16.wav"), RATE16, 2, struct.pack(f"<{len(samples16)}h", *samples16))
	samples8 = triangle(PERIOD8, PEAK8) * PERIODS
	write(os.path.join(here, "tone8.wav"), RATE8, 1, bytes(MID8 + v for v in samples8))
	print(f"tone16.wav: {len(samples16)} samples; tone8.wav: {len(samples8)} samples")


if __name__ == "__main__":
	main()
