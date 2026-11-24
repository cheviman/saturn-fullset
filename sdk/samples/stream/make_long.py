#!/usr/bin/env python3
"""
Name:         make_long.py
Description:  Writes the stream sample's sound (#175) with Python's own wave module, long8.wav, 8 bits at
              11025 Hz, a melody longer than a slot reaches, so the sound driver plays it through its ring.
Version:      0.1.0
Created:      23-11-2026
Modified:     23-11-2026
Author:       Sebastian Toyos

Integer arithmetic only, so the file is the same bytes on every platform; it is committed, and this script
says where it came from. Run it again only to change it:

    python3 sdk/samples/stream/make_long.py
"""

import os
import wave

# 8 bits: the WAV's unsigned samples around 128 (the RIFF/WAVE format), a peak of 96 either side.
RATE8 = 11025
MID8 = 128
PEAK8 = 96
# 5040 samples a note (about 0.46 s): every period below divides it, so each note is a whole number of periods
# and starts and ends at 0.
NOTE = 5040
# Samples a period, multiples of 4 as triangle() needs.
PERIODS = [84, 72, 60, 56, 48, 56, 60, 72]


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
	notes = PERIODS + PERIODS[::-1]
	samples = []
	for period in notes:
		samples.extend(triangle(period, PEAK8) * (NOTE // period))
	# The sound loops from its first sample, and with a loop the sample's last sample is the loop's first again
	# (Janus's scsp.h), so the last sample is the first one's value.
	samples.append(0)
	write(os.path.join(here, "long8.wav"), RATE8, 1, bytes(MID8 + v for v in samples))
	print(f"long8.wav: {len(samples)} samples")


if __name__ == "__main__":
	main()
