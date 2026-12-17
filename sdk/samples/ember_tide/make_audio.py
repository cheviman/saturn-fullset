#!/usr/bin/env python3
"""
Name:         make_audio.py
Description:  Writes EMBER TIDE's sounds and music (#664), all original and CC0, from integer arithmetic alone: five
              sound effects as WAV files (satasset's pcm format), three songs as Standard MIDI Files (title.mid,
              tide.mid, over.mid) and the instruments they play as one SoundFont (ember.sf2, satasset's song format).
Version:      0.1.0
Created:      17-12-2026
Modified:     17-12-2026
Author:       Sebastian Toyos

The SMF and SoundFont writers are sdk/tests/song/make_song.py's (smf_bytes, sf2_bytes and its generator numbers), not
written twice. Deterministic: no time, no random module and no floating point, so the files are the committed ones
byte for byte. Run it again only to change them:

    py sdk/samples/ember_tide/make_audio.py [<out folder>]    (default: this script's folder)
"""

import os
import struct
import sys
import wave

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "..", "..", "tests", "song"))

from make_song import (  # noqa: E402  (the path above first)
	GEN_INSTRUMENT, GEN_KEY_RANGE, GEN_OVERRIDING_ROOT_KEY, GEN_RELEASE_VOL_ENV, GEN_SAMPLE_ID, GEN_SAMPLE_MODES,
	GEN_INITIAL_ATTENUATION, SAMPLE_TYPE_MONO, sf2_bytes, smf_bytes,
)

# ---------------------------------------------------------------------------------------------------------------------
# Shared numbers
# ---------------------------------------------------------------------------------------------------------------------

# The noise: the LCG every generated asset of the repository uses, seeded per sound.
LCG_MULTIPLIER = 1103515245
LCG_INCREMENT = 12345
LCG_MASK = 0x7FFFFFFF
# The noise's 16 bits: the LCG's bits 15 to 30, its low bits being the weakest.
LCG_SHIFT = 15
NOISE_MASK = 0xFFFF
NOISE_MIDDLE = 0x8000

# The sound effects: 16-bit mono at 22050 Hz, half the SCSP's 44100 (ST-077-R2 p. 10): an octave down from the slot's
# own rate keeps a whole effect under 30 KB of the 512 KB of sound RAM.
EFFECT_RATE = 22050
EFFECT_WIDTH = 2
SAMPLE_PEAK = 32767

# ---------------------------------------------------------------------------------------------------------------------
# Sound effects
# ---------------------------------------------------------------------------------------------------------------------

# shot.wav: the ember bolt, a square wave falling from SHOT_START_PERIOD to SHOT_END_PERIOD samples a period (about
# 1300 Hz to 550 Hz) over SHOT_SAMPLES, fading out linearly.
SHOT_SAMPLES = 1800
SHOT_START_PERIOD = 17
SHOT_END_PERIOD = 40
SHOT_PEAK = 9000

# charge.wav: the charged shot's release, a low square under a rising noise band.
CHARGE_SAMPLES = 8800
CHARGE_START_PERIOD = 180
CHARGE_END_PERIOD = 60
CHARGE_SQUARE_PEAK = 7000
CHARGE_NOISE_PEAK = 6000
CHARGE_SEED = 0x2C41

# boom.wav: an explosion, noise through a running average whose length grows (darker as it fades).
BOOM_SAMPLES = 11000
BOOM_PEAK = 22000
BOOM_SEED = 0x0B00
BOOM_START_SMOOTH = 2
BOOM_END_SMOOTH = 24

# hit.wav: the moth hit, a square falling two octaves with a noise edge.
HIT_SAMPLES = 8000
HIT_START_PERIOD = 36
HIT_END_PERIOD = 220
HIT_PEAK = 12000
HIT_NOISE_PEAK = 3000
HIT_SEED = 0x41D7

# item.wav: a power-up, a rising arpeggio of four square notes.
ITEM_PERIODS = [42, 34, 28, 21]
ITEM_NOTE_SAMPLES = 1400
ITEM_PEAK = 9000

# ---------------------------------------------------------------------------------------------------------------------
# Instruments (ember.sf2)
# ---------------------------------------------------------------------------------------------------------------------

# A looped wave of WAVE_PERIOD points a period at WAVE_RATE plays A4 (440 Hz, key 69) at its own rate.
WAVE_PERIOD = 64
WAVE_ROOT = 69
WAVE_RATE = 440 * WAVE_PERIOD
# The looped waves hold WAVE_PERIODS periods; the loop is all but the first, whole periods, so it has no seam.
WAVE_PERIODS = 4
LEAD_PEAK = 9000
BASS_PEAK = 11000
PAD_PEAK = 7000
# The pluck: a square fading out over PLUCK_PERIODS periods, not looped.
PLUCK_PERIODS = 110
PLUCK_PEAK = 8000
# The drums, at 22050 Hz, not looped.
DRUM_RATE = 22050
KICK_SAMPLES = 4400
KICK_START_PERIOD = 120
KICK_END_PERIOD = 420
KICK_PEAK = 20000
SNARE_SAMPLES = 3300
SNARE_PEAK = 12000
SNARE_TONE_PERIOD = 120
SNARE_TONE_PEAK = 5000
SNARE_SEED = 0x5A4E
HAT_SAMPLES = 900
HAT_PEAK = 6000
HAT_SEED = 0x4A77

# The drum keys (General MIDI's percussion map) and the drum kit's bank (SoundFont 2.01, 7.2: 128 percussion).
KEY_KICK = 36
KEY_SNARE = 38
KEY_HAT = 42
DRUM_BANK = 128
DRUM_CHANNEL = 9

# The programs.
PROGRAM_LEAD = 0
PROGRAM_BASS = 1
PROGRAM_PLUCK = 2
PROGRAM_PAD = 3

# Releases in timecents (SoundFont 2.01, 8.1.3: 1200 * log2(seconds)): -2400 a quarter second, 0 a second.
LEAD_RELEASE = -2400
BASS_RELEASE = -3600
PAD_RELEASE = 0
# The pluck and the hat a little quieter than the rest, in centibels (8.1.3).
PLUCK_ATTENUATION = 30
HAT_ATTENUATION = 40

# SoundFont sample modes (8.1.3): 1 loops, 0 doesn't.
MODE_LOOP = 1
MODE_ONCE = 0

# ---------------------------------------------------------------------------------------------------------------------
# Songs
# ---------------------------------------------------------------------------------------------------------------------

PPQ = 480
EIGHTH = PPQ // 2
SIXTEENTH = PPQ // 4
BAR = 4 * PPQ
EIGHTHS_A_BAR = 8
# Microseconds a quarter note: 150, 90 and 100 beats a minute.
TIDE_TEMPO = 400000
TITLE_TEMPO = 666667
OVER_TEMPO = 600000

# The channels and their programs.
CHANNEL_LEAD = 0
CHANNEL_BASS = 1
CHANNEL_ARP = 2
CHANNEL_PAD = 3

VELOCITY_LEAD = 100
VELOCITY_BASS = 96
VELOCITY_ARP = 72
VELOCITY_PAD = 80
VELOCITY_KICK = 110
VELOCITY_SNARE = 96
VELOCITY_HAT = 64
NOTE_OFF_VELOCITY = 64
REST = 0

# MIDI's status bytes (MIDI 1.0): note off, note on, program change; the meta events (SMF 1.0): track name, tempo.
STATUS_NOTE_OFF = 0x80
STATUS_NOTE_ON = 0x90
STATUS_PROGRAM = 0xC0
META = 0xFF
META_NAME = 0x03
META_TEMPO = 0x51
META_TEMPO_LENGTH = 3

# tide.mid, the stage: A minor, eight chords of two bars each.
# The bass's root of each chord (two bars of eighths, the root and its octave in turn).
TIDE_BASS = [45, 41, 48, 43, 50, 45, 40, 40]
# The pluck's chord of each pair of bars, played as sixteenths 0 1 2 1.
TIDE_CHORDS = [
	(57, 60, 64), (57, 60, 65), (55, 60, 64), (55, 59, 62),
	(57, 62, 65), (57, 60, 64), (56, 59, 64), (56, 59, 64),
]
ARP_ORDER = [0, 1, 2, 1]
# The lead: (key, eighths) per pair of bars, 16 eighths each; key REST is a rest.
TIDE_LEAD = [
	[(76, 3), (74, 1), (72, 2), (71, 2), (69, 4), (72, 2), (76, 2)],
	[(77, 3), (76, 1), (74, 2), (72, 2), (69, 6), (REST, 2)],
	[(72, 2), (74, 2), (76, 2), (79, 2), (81, 4), (79, 2), (76, 2)],
	[(79, 3), (77, 1), (76, 2), (74, 2), (71, 6), (REST, 2)],
	[(74, 2), (77, 2), (81, 4), (79, 2), (77, 2), (76, 2), (74, 2)],
	[(76, 3), (72, 1), (69, 4), (72, 2), (76, 2), (81, 4)],
	[(80, 4), (76, 2), (71, 2), (68, 4), (71, 2), (74, 2)],
	[(76, 6), (74, 2), (71, 4), (68, 4)],
]
# The drums of each bar's eighths: kick on 1, 3 and the last eighth's push, snare on 2 and 4, a hat every eighth.
TIDE_KICKS = [0, 4, 7]
TIDE_SNARES = [2, 6]

# title.mid: slower, the pad's chords a bar each and the pluck in eighths.
TITLE_CHORDS = [(57, 60, 64), (53, 57, 60), (55, 60, 64), (55, 59, 62)]
TITLE_BASS = [45, 41, 48, 43]
# The lead, sparse: (key, eighths) over the four bars.
TITLE_LEAD = [(76, 6), (74, 2), (72, 8), (77, 6), (76, 2), (72, 8)]

# over.mid: the lead falls to the tonic over the pad's A minor; it doesn't loop.
OVER_LEAD = [(76, 2), (74, 2), (72, 2), (71, 2), (69, 8)]
OVER_CHORD = (57, 60, 64)
OVER_BASS = 45
OVER_BARS = 4


def lcg(seed):
	state = seed
	while True:
		state = (state * LCG_MULTIPLIER + LCG_INCREMENT) & LCG_MASK
		yield state


def noise(seed):
	"""Signed 16-bit noise from the LCG."""
	for state in lcg(seed):
		yield ((state >> LCG_SHIFT) & NOISE_MASK) - NOISE_MIDDLE


def square(phase, period, peak):
	return peak if (phase % period) < period // 2 else -peak


def clamp(value):
	return max(-SAMPLE_PEAK, min(SAMPLE_PEAK, value))


def fade(peak, i, count):
	"""peak falling linearly to 0 over count samples."""
	return peak * (count - i) // count


def sweep(start, end, i, count):
	"""A period moving linearly from start to end over count samples."""
	return start + (end - start) * i // count


def swept_square(count, start, end, peak):
	"""A square whose period sweeps, its phase kept so the sweep has no jumps."""
	out = []
	phase = 0
	sign = 1
	for i in range(count):
		period = sweep(start, end, i, count)
		out.append(sign * fade(peak, i, count))
		phase += 1
		if phase >= period // 2:
			phase = 0
			sign = -sign
	return out


def make_shot():
	return swept_square(SHOT_SAMPLES, SHOT_START_PERIOD, SHOT_END_PERIOD, SHOT_PEAK)


def make_charge():
	low = swept_square(CHARGE_SAMPLES, CHARGE_START_PERIOD, CHARGE_END_PERIOD, CHARGE_SQUARE_PEAK)
	out = []
	source = noise(CHARGE_SEED)
	for i in range(CHARGE_SAMPLES):
		# The noise rises over the first half and falls over the second.
		half = CHARGE_SAMPLES // 2
		level = CHARGE_NOISE_PEAK * i // half if i < half else fade(CHARGE_NOISE_PEAK, i - half, half)
		out.append(clamp(low[i] + next(source) * level // NOISE_MIDDLE))
	return out


def make_boom():
	out = []
	source = noise(BOOM_SEED)
	window = []
	for i in range(BOOM_SAMPLES):
		window.append(next(source))
		length = sweep(BOOM_START_SMOOTH, BOOM_END_SMOOTH, i, BOOM_SAMPLES)
		while len(window) > length:
			window.pop(0)
		average = sum(window) // len(window)
		out.append(clamp(average * fade(BOOM_PEAK, i, BOOM_SAMPLES) // NOISE_MIDDLE))
	return out


def make_hit():
	tone = swept_square(HIT_SAMPLES, HIT_START_PERIOD, HIT_END_PERIOD, HIT_PEAK)
	source = noise(HIT_SEED)
	return [clamp(tone[i] + next(source) * fade(HIT_NOISE_PEAK, i, HIT_SAMPLES) // NOISE_MIDDLE)
		for i in range(HIT_SAMPLES)]


def make_item():
	out = []
	for period in ITEM_PERIODS:
		for i in range(ITEM_NOTE_SAMPLES):
			out.append(square(i, period, fade(ITEM_PEAK, i, ITEM_NOTE_SAMPLES)))
	return out


def write_wav(path, samples):
	with wave.open(path, "wb") as w:
		w.setnchannels(1)
		w.setsampwidth(EFFECT_WIDTH)
		w.setframerate(EFFECT_RATE)
		w.writeframes(struct.pack(f"<{len(samples)}h", *samples))


# ---------------------------------------------------------------------------------------------------------------------
# The instruments' samples
# ---------------------------------------------------------------------------------------------------------------------

def wave_square(peak):
	return [square(i, WAVE_PERIOD, peak) for i in range(WAVE_PERIOD * WAVE_PERIODS)]


def wave_saw(peak):
	return [-peak + 2 * peak * (i % WAVE_PERIOD) // WAVE_PERIOD for i in range(WAVE_PERIOD * WAVE_PERIODS)]


def wave_triangle(peak):
	quarter = WAVE_PERIOD // 4
	out = []
	for i in range(WAVE_PERIOD * WAVE_PERIODS):
		p = i % WAVE_PERIOD
		if p < quarter:
			out.append(peak * p // quarter)
		elif p < 3 * quarter:
			out.append(peak - 2 * peak * (p - quarter) // (2 * quarter))
		else:
			out.append(-peak + peak * (p - 3 * quarter) // quarter)
	return out


def wave_pluck():
	count = WAVE_PERIOD * PLUCK_PERIODS
	return [square(i, WAVE_PERIOD, fade(PLUCK_PEAK, i, count)) for i in range(count)]


def drum_kick():
	# A triangle-ish thump: the swept square smoothed by its own previous sample.
	tone = swept_square(KICK_SAMPLES, KICK_START_PERIOD, KICK_END_PERIOD, KICK_PEAK)
	out = []
	last = 0
	for value in tone:
		last = (last + value) // 2
		out.append(last)
	return out


def drum_snare():
	source = noise(SNARE_SEED)
	return [clamp(next(source) * fade(SNARE_PEAK, i, SNARE_SAMPLES) // NOISE_MIDDLE
		+ square(i, SNARE_TONE_PERIOD, fade(SNARE_TONE_PEAK, i, SNARE_SAMPLES))) for i in range(SNARE_SAMPLES)]


def drum_hat():
	# High noise: each sample less the one before, which takes the low frequencies out.
	source = noise(HAT_SEED)
	out = []
	last = 0
	for i in range(HAT_SAMPLES):
		value = next(source)
		out.append(clamp((value - last) // 2 * fade(HAT_PEAK, i, HAT_SAMPLES) // NOISE_MIDDLE))
		last = value
	return out


def looped(name, data, rate, root):
	return {"name": name, "data": data, "rate": rate, "root": root, "correction": 0,
		"loop_start": WAVE_PERIOD, "loop_end": len(data), "link": 0, "type": SAMPLE_TYPE_MONO}


def once(name, data, rate, root):
	return {"name": name, "data": data, "rate": rate, "root": root, "correction": 0,
		"loop_start": 0, "loop_end": 0, "link": 0, "type": SAMPLE_TYPE_MONO}


def soundfont():
	"""(samples, instruments, presets) for sf2_bytes."""
	samples = [
		looped("square", wave_square(LEAD_PEAK), WAVE_RATE, WAVE_ROOT),
		looped("saw", wave_saw(BASS_PEAK), WAVE_RATE, WAVE_ROOT),
		once("pluck", wave_pluck(), WAVE_RATE, WAVE_ROOT),
		looped("triangle", wave_triangle(PAD_PEAK), WAVE_RATE, WAVE_ROOT),
		once("kick", drum_kick(), DRUM_RATE, KEY_KICK),
		once("snare", drum_snare(), DRUM_RATE, KEY_SNARE),
		once("hat", drum_hat(), DRUM_RATE, KEY_HAT),
	]
	instruments = [
		{"name": "lead", "zones": [[(GEN_RELEASE_VOL_ENV, LEAD_RELEASE), (GEN_SAMPLE_MODES, MODE_LOOP),
			(GEN_SAMPLE_ID, 0)]]},
		{"name": "bass", "zones": [[(GEN_RELEASE_VOL_ENV, BASS_RELEASE), (GEN_SAMPLE_MODES, MODE_LOOP),
			(GEN_SAMPLE_ID, 1)]]},
		{"name": "pluck", "zones": [[(GEN_INITIAL_ATTENUATION, PLUCK_ATTENUATION), (GEN_SAMPLE_MODES, MODE_ONCE),
			(GEN_SAMPLE_ID, 2)]]},
		{"name": "pad", "zones": [[(GEN_RELEASE_VOL_ENV, PAD_RELEASE), (GEN_SAMPLE_MODES, MODE_LOOP),
			(GEN_SAMPLE_ID, 3)]]},
		{"name": "drums", "zones": [
			[(GEN_KEY_RANGE, (KEY_KICK, KEY_KICK)), (GEN_OVERRIDING_ROOT_KEY, KEY_KICK),
				(GEN_SAMPLE_MODES, MODE_ONCE), (GEN_SAMPLE_ID, 4)],
			[(GEN_KEY_RANGE, (KEY_SNARE, KEY_SNARE)), (GEN_OVERRIDING_ROOT_KEY, KEY_SNARE),
				(GEN_SAMPLE_MODES, MODE_ONCE), (GEN_SAMPLE_ID, 5)],
			[(GEN_KEY_RANGE, (KEY_HAT, KEY_HAT)), (GEN_OVERRIDING_ROOT_KEY, KEY_HAT),
				(GEN_INITIAL_ATTENUATION, HAT_ATTENUATION), (GEN_SAMPLE_MODES, MODE_ONCE), (GEN_SAMPLE_ID, 6)],
		]},
	]
	presets = [
		{"name": "Lead", "preset": PROGRAM_LEAD, "bank": 0, "zones": [[(GEN_INSTRUMENT, 0)]]},
		{"name": "Bass", "preset": PROGRAM_BASS, "bank": 0, "zones": [[(GEN_INSTRUMENT, 1)]]},
		{"name": "Pluck", "preset": PROGRAM_PLUCK, "bank": 0, "zones": [[(GEN_INSTRUMENT, 2)]]},
		{"name": "Pad", "preset": PROGRAM_PAD, "bank": 0, "zones": [[(GEN_INSTRUMENT, 3)]]},
		{"name": "Drums", "preset": 0, "bank": DRUM_BANK, "zones": [[(GEN_INSTRUMENT, 4)]]},
	]
	return samples, instruments, presets


# ---------------------------------------------------------------------------------------------------------------------
# The songs
# ---------------------------------------------------------------------------------------------------------------------

def note(events, channel, key, velocity, on, length):
	events.append((on, bytes([STATUS_NOTE_ON | channel, key, velocity])))
	events.append((on + length, bytes([STATUS_NOTE_OFF | channel, key, NOTE_OFF_VELOCITY])))


def track(name, channel, program, events):
	"""A track: its name and program at tick 0, then its notes; note-offs before note-ons on one tick."""
	head = [(0, bytes([META, META_NAME, len(name)]) + name.encode("ascii"))]
	if program is not None:
		head.append((0, bytes([STATUS_PROGRAM | channel, program])))
	order = sorted(events, key=lambda e: (e[0], 0 if (e[1][0] & 0xF0) == STATUS_NOTE_OFF else 1))
	return head + order


def conductor(tempo):
	return [(0, bytes([META, META_NAME, len("conductor")]) + b"conductor"),
		(0, bytes([META, META_TEMPO, META_TEMPO_LENGTH, (tempo >> 16) & 0xFF, (tempo >> 8) & 0xFF, tempo & 0xFF]))]


def melody(events, channel, phrase, start, velocity):
	tick = start
	for key, eighths in phrase:
		if key != REST:
			note(events, channel, key, velocity, tick, eighths * EIGHTH)
		tick += eighths * EIGHTH
	return tick


def song_tide():
	lead, bass, arp, drums = [], [], [], []
	for pair, root in enumerate(TIDE_BASS):
		start = pair * 2 * BAR
		melody(lead, CHANNEL_LEAD, TIDE_LEAD[pair], start, VELOCITY_LEAD)
		for i in range(2 * EIGHTHS_A_BAR):
			note(bass, CHANNEL_BASS, root + (12 if i % 2 else 0), VELOCITY_BASS, start + i * EIGHTH, EIGHTH)
		chord = TIDE_CHORDS[pair]
		for i in range(4 * EIGHTHS_A_BAR):
			note(arp, CHANNEL_ARP, chord[ARP_ORDER[i % len(ARP_ORDER)]], VELOCITY_ARP, start + i * SIXTEENTH,
				SIXTEENTH)
		for bar in range(2):
			for i in range(EIGHTHS_A_BAR):
				tick = start + bar * BAR + i * EIGHTH
				if i in TIDE_KICKS:
					note(drums, DRUM_CHANNEL, KEY_KICK, VELOCITY_KICK, tick, EIGHTH)
				if i in TIDE_SNARES:
					note(drums, DRUM_CHANNEL, KEY_SNARE, VELOCITY_SNARE, tick, EIGHTH)
				note(drums, DRUM_CHANNEL, KEY_HAT, VELOCITY_HAT, tick, SIXTEENTH)
	return [conductor(TIDE_TEMPO),
		track("lead", CHANNEL_LEAD, PROGRAM_LEAD, lead),
		track("bass", CHANNEL_BASS, PROGRAM_BASS, bass),
		track("arp", CHANNEL_ARP, PROGRAM_PLUCK, arp),
		track("drums", DRUM_CHANNEL, None, drums)]


def song_title():
	lead, bass, pad, arp = [], [], [], []
	melody(lead, CHANNEL_LEAD, TITLE_LEAD, 0, VELOCITY_LEAD)
	for bar, chord in enumerate(TITLE_CHORDS):
		start = bar * BAR
		note(bass, CHANNEL_BASS, TITLE_BASS[bar], VELOCITY_BASS, start, BAR)
		for key in chord:
			note(pad, CHANNEL_PAD, key, VELOCITY_PAD, start, BAR)
		for i in range(EIGHTHS_A_BAR):
			note(arp, CHANNEL_ARP, chord[ARP_ORDER[i % len(ARP_ORDER)]] + 12, VELOCITY_ARP, start + i * EIGHTH,
				EIGHTH)
	return [conductor(TITLE_TEMPO),
		track("lead", CHANNEL_LEAD, PROGRAM_LEAD, lead),
		track("bass", CHANNEL_BASS, PROGRAM_BASS, bass),
		track("pad", CHANNEL_PAD, PROGRAM_PAD, pad),
		track("arp", CHANNEL_ARP, PROGRAM_PLUCK, arp)]


def song_over():
	lead, bass, pad = [], [], []
	melody(lead, CHANNEL_LEAD, OVER_LEAD, 0, VELOCITY_LEAD)
	note(bass, CHANNEL_BASS, OVER_BASS, VELOCITY_BASS, 0, OVER_BARS * BAR)
	for key in OVER_CHORD:
		note(pad, CHANNEL_PAD, key, VELOCITY_PAD, 0, OVER_BARS * BAR)
	return [conductor(OVER_TEMPO),
		track("lead", CHANNEL_LEAD, PROGRAM_LEAD, lead),
		track("bass", CHANNEL_BASS, PROGRAM_BASS, bass),
		track("pad", CHANNEL_PAD, PROGRAM_PAD, pad)]


def main(argv):
	out = argv[1] if len(argv) > 1 else HERE
	os.makedirs(out, exist_ok=True)
	effects = [("shot.wav", make_shot()), ("charge.wav", make_charge()), ("boom.wav", make_boom()),
		("hit.wav", make_hit()), ("item.wav", make_item())]
	for name, samples in effects:
		write_wav(os.path.join(out, name), samples)
		print(f"{name} {len(samples)} samples")
	for name, tracks in [("title.mid", song_title()), ("tide.mid", song_tide()), ("over.mid", song_over())]:
		data = smf_bytes(tracks, PPQ)
		with open(os.path.join(out, name), "wb") as f:
			f.write(data)
		print(f"{name} {len(data)} bytes")
	data = sf2_bytes(*soundfont())
	with open(os.path.join(out, "ember.sf2"), "wb") as f:
		f.write(data)
	print(f"ember.sf2 {len(data)} bytes")


if __name__ == "__main__":
	main(sys.argv)
