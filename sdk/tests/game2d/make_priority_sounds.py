#!/usr/bin/env python3
"""
Name:         make_priority_sounds.py
Description:  Writes the priority test's three sounds (#1243): priority_a.wav and priority_b.wav, a sine of 441 and of
              882 Hz at 44100 Hz and 16 bits, one period and its first sample again, for a slot's loop (ST-077-R2
              p. 38); and priority_long.wav, two seconds of 8 bits at 8000 Hz, a sound that is still playing when the
              rules are asked about.
Version:      0.1.0
Created:      30-12-2026
Modified:     30-12-2026
Author:       Sebastian Toyos

The files are committed, and this script says where they came from. Run it again only to change them:

    py sdk/tests/game2d/make_priority_sounds.py
"""

import math
import pathlib
import struct
import wave

HERE = pathlib.Path(__file__).resolve().parent
# The sines' rate, the SCSP's own, and half of a 16-bit sample's peak.
RATE = 44100
PEAK = 16000
# Samples in a period of each sine: 441 and 882 Hz.
PERIODS = (("priority_a", 100), ("priority_b", 50))
# The long sound: a square of 500 Hz, two seconds.
LONG_RATE = 8000
LONG_HALF = 8
LONG_SAMPLES = 16000
LONG_PEAK = 40
LONG_MID = 128


def write(name, rate, width, data):
	with wave.open(str(HERE / (name + ".wav")), "wb") as out:
		out.setnchannels(1)
		out.setsampwidth(width)
		out.setframerate(rate)
		out.writeframes(data)


def main():
	for name, period in PERIODS:
		values = [round(PEAK * math.sin(2 * math.pi * n / period)) for n in range(period)]
		values.append(values[0])
		write(name, RATE, 2, struct.pack("<%dh" % len(values), *values))
	write("priority_long", LONG_RATE, 1,
		bytes(LONG_MID + (LONG_PEAK if (n // LONG_HALF) % 2 == 0 else -LONG_PEAK) for n in range(LONG_SAMPLES)))


if __name__ == "__main__":
	main()
