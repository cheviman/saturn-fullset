#!/usr/bin/env python3
"""
Name:         make_effects.py
Description:  Writes the effects sample's sounds (#1096) with Python's own wave module, 16 bits, mono, 22,050 Hz: shot.wav,
              coin.wav, hit.wav and blast.wav, which play once, and engine.wav, which loops.
Version:      0.1.0
Created:      27-12-2026
Modified:     27-12-2026
Author:       Sebastian Toyos

Integer arithmetic only, so the files are the same bytes on every platform; they are committed, and this script says where
they came from. Run it again only to change them:

    python3 sdk/samples/effects/make_effects.py
"""

import os
import struct
import wave

RATE = 22050
# The peaks. The four that play together and the music at half its level (main.c) stay under 32,768: the SCSP sums them.
PEAKS = {"shot": 6000, "coin": 4500, "hit": 4500, "blast": 6500, "engine": 7000}
# The engine's period, and its lap: a slot's loop takes the last sample as the first again (scsp.h), so there is one more.
ENGINE_PERIOD = 420
ENGINE_LAPS = 16


class Noise:
	"""Numerical Recipes' 32-bit generator: the same numbers on every machine. From -peak to peak."""
	def __init__(self, seed):
		self.x = seed

	def next(self, peak):
		self.x = (self.x * 1664525 + 1013904223) & 0xFFFFFFFF
		return (self.x >> 8) % (2 * peak + 1) - peak


def triangle(phase, period, peak):
	at = (phase % period) * 4 * peak // period
	return at - peak if at < 2 * peak else 3 * peak - at


def fade(value, n, count):
	return value * (count - n) // count


def shot(count=7700):
	"""A tone that falls, and some noise at its start."""
	noise, phase, out = Noise(1), 0, []
	for n in range(count):
		phase += 4096 * (count - n) // count + 400
		out.append(fade(triangle(phase, 65536, 4800) + fade(noise.next(1200), n, count), n, count))
	return out


def coin(count=9000):
	"""Two notes."""
	return [fade(triangle(n, 22 if n < 1600 else 16, 4500), n, count) for n in range(count)]


def hit(count=5000):
	"""Noise held four samples, which fades fast."""
	noise, value, out = Noise(2), 0, []
	for n in range(count):
		value = noise.next(4500) if n % 4 == 0 else value
		out.append(fade(fade(value, n, count), n, count))
	return out


def blast(count=26000):
	"""Noise that gets lower, over a rumble."""
	noise, value, out = Noise(3), 0, []
	for n in range(count):
		if n % (3 + n // 1500) == 0:
			value = noise.next(4500)
		out.append(fade(value + triangle(n, 330 + n // 100, 2000), n, count))
	return out


def engine():
	"""Laps of a low note with a beat, the first sample again at the end."""
	count = ENGINE_PERIOD * ENGINE_LAPS
	out = [triangle(n, ENGINE_PERIOD, 4500) + triangle(n, ENGINE_PERIOD * 4 // 10, 1500)
		+ triangle(n, count, 1000) for n in range(count)]
	return out + out[:1]


def main():
	folder = os.path.dirname(os.path.abspath(__file__))
	for make in (shot, coin, hit, blast, engine):
		samples = make()
		assert max(map(abs, samples)) <= PEAKS[make.__name__], make.__name__
		with wave.open(os.path.join(folder, make.__name__ + ".wav"), "wb") as w:
			w.setnchannels(1)
			w.setsampwidth(2)
			w.setframerate(RATE)
			w.writeframes(struct.pack(f"<{len(samples)}h", *samples))


if __name__ == "__main__":
	main()
