"""
    Name:         satasset_rate.py
    Description:  The test of satasset's --rate, --loss and --silence (#974), which satasset_test.py runs: the rate a
                  sample is taken to and what it loses, its loop and its pitch, the silent end cut and the bytes
                  printed, in the pcm format and in a song's instruments.
    Version:      0.1.1
    Created:      22-12-2026
    Modified:     24-12-2026 (a loop past the SCSP's rate, #986); 22-12-2026
    Author:       Sebastian Toyos

    The reference is worked out here, never taken from satasset. The sounds are sums of sines, so what they are at any
    rate is the same formula at that rate's times; and what a rate loses is known without a filter: of two sines, the
    energy of the one over the new rate's half beside both, and of white noise, whose energy is spread evenly over
    its band, the part of the band the rate hasn't (three quarters at a quarter, a half at a half).
"""

import math
import os
import re
import struct

import satasset_song

make_song = satasset_song.make_song

SCSP_RATE = 44100
FNS_ONE = 1024
RATE = 22050
# One second: long enough for the start and the end of a sine cut dead, which are a click with every frequency in it,
# to be under -40 dB beside it.
SECOND = RATE
# How far a sample may be from the formula, in 16-bit steps: a half for each of the two roundings to 16 bits (the WAV's
# and the output's) and as much again for the resampler's band, flat to a hundredth of a decibel (audio.h) and in
# practice far flatter away from its edge.
SAMPLE_NEAR = 2
# How far the loss printed, to a tenth of a dB, may be from the formula's; and noise's, whose band the resampler ends
# 6 % before the new rate's half, so that much more is lost: 0.3 dB at most.
LOSS_NEAR = 0.1
NOISE_NEAR = 0.3
# How much later than its place a loop may start, in samples at the new rate: as far as the resampler looks (audio.h).
LOOP_LATER = 96
# The LCG of the noise (make_song.py's), taken by its high 16 bits.
LCG_MULTIPLIER, LCG_INCREMENT, LCG_MASK = 1103515245, 12345, 0x7FFFFFFF

# The song image (scsp/song.h): the header's zones and events, a zone's fields and size, the events' ops and sizes.
H_ZONES, H_EVENTS = 0x08, 0x0C
Z_SA, Z_LSA, Z_LEA, ZONE_SIZE = 0x00, 0x06, 0x08, 0x10
OP_KEY_ON, OP_END, OP_PITCH, OP_LEVEL = 0x1, 0x4, 0x5, 0x6
EVENT_SIZES = {OP_KEY_ON: 0x0A, OP_PITCH: 0x06, OP_LEVEL: 0x06}
EVENT_SIZE = 0x04


def sine(count, period, amplitude=12000.0, phase=0.0):
	return [amplitude * math.sin(2 * math.pi * i / period + phase) for i in range(count)]


def to_int(values):
	return [math.floor(v + 0.5) for v in values]


def noise(count, amplitude):
	state, out = 1, []
	for _ in range(count):
		state = (state * LCG_MULTIPLIER + LCG_INCREMENT) & LCG_MASK
		out.append(((state >> 15) * (2 * amplitude + 1) >> 16) - amplitude)
	return out


def faded(values, length=1000):
	"""The sound with a raised cosine at each end, so it starts and ends with no click."""
	n = len(values)
	gain = lambda i: 0.5 - 0.5 * math.cos(math.pi * i / length) if i < length else 1.0
	return [v * gain(min(i, n - 1 - i)) for i, v in enumerate(values)]


def wav_bytes(rate, values, width=2, loop=None, loop_type=0):
	"""A mono WAV of 16- or 8-bit samples, with a smpl chunk when loop is (first, last), both played."""
	def chunk(kind, body):
		return kind + struct.pack("<I", len(body)) + body + (b"\x00" if len(body) & 1 else b"")
	data = struct.pack(f"<{len(values)}h", *values) if width == 2 else bytes(v + 128 for v in values)
	body = b"WAVE" + chunk(b"fmt ", struct.pack("<HHIIHH", 1, 1, rate, rate * width, width, width * 8)) + chunk(b"data", data)
	if loop:
		body += chunk(b"smpl", struct.pack("<9I", 0, 0, 0, 60, 0, 0, 0, 1, 0)
			+ struct.pack("<6I", 0, loop_type, loop[0], loop[1], 0, 0))
	return b"RIFF" + struct.pack("<I", len(body)) + body


def played_rate(oct_, fns):
	"""The source samples a slot plays in a second with this OCT (its 4-bit field) and FNS (ST-077-R2 p. 73)."""
	return SCSP_RATE * 2.0 ** (oct_ - 16 if oct_ & 8 else oct_) * (FNS_ONE + fns) / FNS_ONE


def cents(one, other):
	return 1200 * math.log2(one / other)


class Pcm:
	"""What satasset pcm wrote for a WAV: the run, the header's numbers and the samples, signed."""

	def __init__(self, run, tmp, name, wav, *options):
		with open(os.path.join(tmp, name + ".wav"), "wb") as f:
			f.write(wav)
		self.run = run("pcm", name + ".wav", name + ".c", name + ".h", "snd", *options)
		self.h, self.samples = {}, []
		if self.run.returncode:
			return
		with open(os.path.join(tmp, name + ".h"), encoding="utf-8") as f:
			self.h = {k: int(v, 0) for k, v in re.findall(r"#define SND_(\w+) (\w+)", f.read())}
		with open(os.path.join(tmp, name + ".c"), encoding="utf-8") as f:
			words = [int(v, 16) for v in re.findall(r"0x([0-9A-F]+)", f.read())]
		top = 1 << (self.h["BITS"] - 1)
		self.samples = [w - 2 * top if w >= top else w for w in words]

	def bytes_printed(self):
		m = re.search(r", (\d+) bytes \(from (\d+)\)\n$", self.run.stdout)
		return (int(m.group(1)), int(m.group(2))) if m else None

	def loss_printed(self):
		m = re.search(r"\(from \d+ Hz\), (-[\d.]+) dB lost", self.run.stdout)
		return float(m.group(1)) if m else None

	def refused(self):
		"""The rates tried and not taken, with what each would lose."""
		return {float(hz): float(db) for hz, db in re.findall(r"([\d.]+) Hz: (-[\d.]+) dB lost", self.run.stdout)}

	def played(self):
		return played_rate(self.h["OCT"], self.h["FNS"])


def pcm_checks(run, tmp, fails):
	def convert(name, values, *options, rate=RATE, width=2, **loop):
		return Pcm(run, tmp, "rate-" + name, wav_bytes(rate, values, width, **loop), *options)

	def expect(what, p, want, source_bytes=None):
		"""The header's numbers, and the bytes printed: the file's own and the WAV's."""
		if p.run.returncode:
			fails.append(f"rate {what}: exit {p.run.returncode}: {p.run.stderr.strip()}")
			return False
		got = {k: p.h.get(k) for k in want}
		size = len(p.samples) * p.h["BITS"] // 8
		if got != want or p.h["SAMPLES"] != len(p.samples):
			fails.append(f"rate {what}: {got}, {want} expected; {len(p.samples)} samples written; said {p.run.stdout!r}")
			return False
		if source_bytes is not None and p.bytes_printed() != (size, source_bytes):
			fails.append(f"rate {what}: printed bytes {p.bytes_printed()}, the file has {size} and the WAV {source_bytes}")
			return False
		return True

	def near(what, p, formula, first, last):
		"""Samples first to last of what was written, against the sound's formula at their times."""
		worst = max((abs(p.samples[i] - formula(i)), i) for i in range(first, last))
		if worst[0] > SAMPLE_NEAR:
			fails.append(f"rate {what}: sample {worst[1]} is {worst[0]:.1f} steps from the sound, {SAMPLE_NEAR} allowed")

	# 1. A sine at a tenth of the rate fits under an eighth, a quarter's half: it goes to a quarter, 5512.5 Hz, whose
	# OCT and FNS are 22050's (OCT -1, FNS 0) two octaves down. The control, at a fifth, only fits a half.
	tenth = to_int(sine(SECOND, 10))
	p = convert("tenth", tenth, "--rate", "auto")
	if expect("a sine at a tenth", p, {"RATE": 5513, "SAMPLES": (SECOND + 3) // 4, "OCT": 0xD, "FNS": 0, "BITS": 16,
			"LOOP_START": None}, 2 * SECOND):
		near("a sine at a tenth", p, lambda i: 12000 * math.sin(2 * math.pi * 4 * i / 10), 100, len(p.samples) - 100)
	p = convert("fifth", to_int(sine(SECOND, 5)), "--rate", "auto")
	if expect("a sine at a fifth", p, {"RATE": 11025, "SAMPLES": (SECOND + 1) // 2, "OCT": 0xE, "FNS": 0}, 2 * SECOND):
		near("a sine at a fifth", p, lambda i: 12000 * math.sin(2 * math.pi * 2 * i / 5), 100, len(p.samples) - 100)
	# The same in 8 bits, whose samples stay 8.
	p = convert("tenth8", to_int(sine(SECOND, 10, 100)), "--rate", "auto", width=1)
	if expect("an 8-bit sine at a tenth", p, {"RATE": 5513, "SAMPLES": (SECOND + 3) // 4, "BITS": 8}, SECOND):
		near("an 8-bit sine at a tenth", p, lambda i: 100 * math.sin(2 * math.pi * 4 * i / 10), 100, len(p.samples) - 100)

	# 2. White noise stays, its samples the WAV's, and the losses said are its band's.
	hiss = noise(SECOND, 12000)
	p = convert("noise", hiss, "--rate", "auto")
	if expect("white noise", p, {"RATE": RATE, "SAMPLES": SECOND, "OCT": 0xF, "FNS": 0}, 2 * SECOND):
		if p.samples != hiss:
			fails.append("rate white noise: it stays at its rate, but its samples aren't the WAV's")
		want = {RATE / 4: 10 * math.log10(3 / 4), RATE / 2: 10 * math.log10(1 / 2)}
		got = p.refused()
		if set(got) != set(want) or any(abs(got[hz] - want[hz]) > NOISE_NEAR for hz in want):
			fails.append(f"rate white noise: loses {got}, {want} expected")

	# 3. The measure: a low sine and one at 0.4 of the rate, over both lower halves, 40 and 28 dB under it. The first loses
	# less than the default lets (34 dB under), the second more; the second goes down with --loss -24.
	for level, options, rate in ((100, (), 5513), (400, (), RATE), (400, ("--loss", "-24"), 5513)):
		both = [a + b for a, b in zip(sine(SECOND, 20, 10000), sine(SECOND, 2.5, level, 1.0))]
		p = convert(f"two{level}{len(options)}", to_int(faded(both)), "--rate", "auto", *options)
		what = f"a high sine of {level} under a low one of 10000, {' '.join(options) or 'no --loss'}"
		if expect(what, p, {"RATE": rate}):
			want = 10 * math.log10(level ** 2 / (10000 ** 2 + level ** 2))
			got = [p.loss_printed()] if rate != RATE else list(p.refused().values())
			if not got or any(db is None or abs(db - want) > LOSS_NEAR for db in got):
				fails.append(f"rate {what}: loses {got} dB, {want:.1f} expected")

	# 4. Loops. An attack that falls to the loop's level, the loop four periods of its sine: 100 samples are 25 at a
	# quarter, 102 are 51 in two turns and 101 are 101 in four. The pitch: a turn of the loop lasts what it lasted.
	for length in (100, 101, 102):
		start = 30 * length
		body = [v * (1 + 3 * math.exp(-i / 200) if i < start else 1) for i, v in enumerate(sine(start + length, length / 4, 5000))]
		p = convert(f"loop{length}", to_int(body), "--rate", "auto", loop=(start, start + length - 1))
		if not expect(f"a loop of {length}", p, {"RATE": 5513, "OCT": 0xD, "FNS": 0}, 2 * (start + length)):
			continue
		first, last = p.h.get("LOOP_START", 0), len(p.samples) - 1
		turns = max(round((last - first) * 4 / length), 1)
		off = cents(p.played() * turns / (last - first), played_rate(0xF, 0) / length)
		if abs(off) >= 1:
			fails.append(f"rate a loop of {length}: {last - first} samples for {turns} turns, {off:.2f} cents off")
		if not (start + 3) // 4 <= first <= (start + 3) // 4 + LOOP_LATER:
			fails.append(f"rate a loop of {length}: it starts at {first}, {start / 4} was its place")
		if p.samples[last] != p.samples[first]:
			fails.append(f"rate a loop of {length}: its last sample is {p.samples[last]}, its first {p.samples[first]}")
		near(f"a loop of {length}", p, lambda i: 5000 * math.sin(2 * math.pi * 4 * i * 4 / length), first, last + 1)
	# An attack that has nothing to do with the loop (another sine, cut where the loop starts): what is around the cut
	# isn't the loop, so the loop starts past it, and all of it is its own sine.
	body = sine(3000, 37, 9000, 1.0) + sine(1000, 25, 5000)
	p = convert("cut", to_int(body), "--rate", "auto", "--loss", "-20", loop=(3000, 3999))
	if expect("a loop after another sound", p, {"RATE": 5513}, 2 * len(body)):
		first, last = p.h.get("LOOP_START", 0), len(p.samples) - 1
		if last - first != 250 or not 750 < first <= 750 + LOOP_LATER:
			fails.append(f"rate a loop after another sound: samples {first} to {last}, 250 from after 750 expected")
		near("a loop after another sound", p, lambda i: 5000 * math.sin(2 * math.pi * (4 * i - 3000) / 25), first, last + 1)
	# What comes after the loop's end is never played: it goes, and the loop's first sample is put there.
	p = convert("tail", hiss[:1000], "--rate", "auto", loop=(500, 799))
	if expect("a loop of noise", p, {"RATE": RATE, "SAMPLES": 801, "LOOP_START": 500}, 2000) and \
			p.samples != hiss[:800] + [hiss[500]]:
		fails.append("rate a loop of noise: its samples aren't the WAV's up to the loop's end and the loop's first")
	# A loop that is the whole sample still starts at 0; one of 37 is 37 samples in four turns, no fewer, so it stays.
	p = convert("whole", to_int(sine(41, 20, 9000)), "--rate", "auto", "--loop", "0")
	if expect("a whole loop of 40", p, {"RATE": 5513, "SAMPLES": 11, "LOOP_START": 0}, 82):
		near("a whole loop of 40", p, lambda i: 9000 * math.sin(2 * math.pi * 4 * i / 20), 0, 11)
	short = to_int(sine(37, 18.5, 9000))
	p = convert("short", short, "--rate", "auto", loop=(0, 36))
	if expect("a whole loop of 37", p, {"RATE": RATE, "SAMPLES": 38, "LOOP_START": 0}, 74) and p.samples != short + [short[0]]:
		fails.append("rate a whole loop of 37: it stays, but its samples aren't the WAV's")
	# --rate with a rate the loop isn't whole at: 100 samples of 22050 Hz are 72.56 at 16000, whole in 441 turns.
	p = convert("loop16000", to_int(sine(3100, 25)), "--rate", "16000", loop=(3000, 3099))
	expect("a loop at 16000 Hz", p, {"RATE": RATE, "SAMPLES": 3101, "LOOP_START": 3000}, 6200)

	# 5. The silent end: 20 steps are 64 dB under full scale and go; 40 are 58 and stay, until --silence -50. A looped
	# sample's end isn't silent while it plays.
	auto = ("--rate", "auto", "--loss", "-25")
	for level, options, kept, said in ((20, auto, 2000, "-60"), (40, auto, 3250, None),
			(40, auto + ("--silence", "-50"), 2000, "-50")):
		# The sine's last sample is its peak, so nothing of it is under the threshold; the end is a square wave. Both cut
		# dead at 12000 steps, 8000 samples lose about 35 dB: --loss lets them.
		tail = [level if i & 4 else -level for i in range(5000)]
		p = convert(f"end{level}{len(options)}", to_int(sine(8000, 20, 12000, math.pi / 2 + 2 * math.pi / 20)) + tail, *options)
		what = f"an end of {level} steps, {' '.join(options)}"
		if expect(what, p, {"RATE": 5513, "SAMPLES": kept}, 26000):
			if (said is not None) != ("silent end cut" in p.run.stdout) or \
					(said is not None and f"under {said} dB, 5000 samples" not in p.run.stdout):
				fails.append(f"rate {what}: said {p.run.stdout!r}")
	p = convert("endonly", hiss[:300] + [0] * 700, "--silence", "-60")
	want = next(i for i in range(300, 0, -1) if abs(hiss[i - 1]) >= 33)
	if expect("--silence alone", p, {"RATE": RATE, "SAMPLES": want}, 2000) and p.samples != hiss[:want]:
		fails.append("rate --silence alone: its samples aren't the WAV's")
	p = convert("endloop", hiss[:300] + [0] * 700, "--rate", "auto", loop=(100, 999))
	expect("a loop with a silent end", p, {"RATE": RATE, "SAMPLES": 1001, "LOOP_START": 100}, 2000)

	# 6. A rate asked for: taken whatever it loses, never raised; and what is past the SCSP's rate or its memory converts
	# when it isn't any more (the refusals without --rate are satasset_test.py's).
	p = convert("noise16000", hiss, "--rate", "16000")
	expect("noise at 16000 Hz", p, {"RATE": 16000, "SAMPLES": (SECOND * 320 + 440) // 441, "OCT": 0xE, "FNS": 462}, 2 * SECOND)
	p = convert("noise44100", hiss, "--rate", "44100")
	if expect("noise at up to 44100 Hz", p, {"RATE": RATE, "SAMPLES": SECOND}, 2 * SECOND) and p.samples != hiss:
		fails.append("rate noise at up to 44100 Hz: it stays, but its samples aren't the WAV's")
	studio = to_int(sine(48000, 3.2))
	p = convert("studio", studio, "--rate", "44100", rate=48000)
	if expect("48000 Hz at 44100", p, {"RATE": 44100, "SAMPLES": 44100, "OCT": 0, "FNS": 0}, 96000):
		near("48000 Hz at 44100", p, lambda i: 12000 * math.sin(2 * math.pi * i / 2.94), 200, 43900)
	p = convert("studioauto", studio, "--rate", "auto", rate=48000)
	expect("48000 Hz, auto, a sine at 15000 Hz", p, {"RATE": 44100, "SAMPLES": 44100}, 96000)
	p = convert("large", to_int(sine(300000, 30)), "--rate", "auto", rate=44100)
	expect("600000 bytes", p, {"RATE": 11025, "SAMPLES": 75000}, 600000)

	# 7. A loop past the SCSP's rate that isn't whole at 44100 Hz goes to the nearest rate it is whole at, its pitch the one
	# it had (#986): 101 samples at 48000 Hz are 92.79 at 44100, so 92, at 48000 * 92 / 101 Hz. The sine is whole in the
	# loop. One of 1 sample has none.
	turn = 101
	p = convert("studioloop", to_int(sine(1701, turn / 5)), "--rate", "44100", rate=48000, loop=(1600, 1700))
	exact = 48000 * 92 / turn
	if expect("a loop at 48000 Hz that isn't whole at 44100", p, {"RATE": round(exact)}, 2 * 1701):
		near("a loop at 48000 Hz that isn't whole at 44100", p, lambda i: 12000 * math.sin(2 * math.pi * 5 * i / 92),
			LOOP_LATER, p.h["SAMPLES"])
		if p.h["SAMPLES"] - 1 - p.h["LOOP_START"] != 92 or p.samples[p.h["LOOP_START"]] != p.samples[-1]:
			fails.append(f"rate a loop at 48000 Hz that isn't whole at 44100: {p.h}")
		if abs(cents(played_rate(p.h["OCT"], p.h["FNS"]), exact)) > 1:
			fails.append(f"rate a loop at 48000 Hz that isn't whole at 44100: played at another pitch, {p.h}")

	for name, wav, options, code, what in (
			("largenoise", wav_bytes(44100, (hiss * 14)[:300000]), ("--rate", "auto"), 1, "600000 bytes of noise"),
			("studioloop1", wav_bytes(48000, studio[:3200], loop=(1600, 1600)), ("--rate", "44100"), 1,
				"a loop of one sample at 48000 Hz"),
			("pong", wav_bytes(RATE, tenth[:1000], loop=(0, 999), loop_type=1), ("--rate", "auto"), 1, "a loop that goes both ways"),
			("past", wav_bytes(RATE, tenth[:1000], loop=(0, 1000)), ("--rate", "auto"), 1, "a loop past the samples"),
			("looplast", wav_bytes(RATE, tenth[:1000]), ("--rate", "auto", "--loop", "999"), 1, "--loop at the last sample"),
			("use1", wav_bytes(RATE, tenth[:1000]), ("--rate",), 2, "--rate without a value"),
			("use2", wav_bytes(RATE, tenth[:1000]), ("--rate", "172"), 2, "--rate under what a slot plays"),
			("use3", wav_bytes(RATE, tenth[:1000]), ("--rate", "44101"), 2, "--rate over the SCSP's"),
			("use4", wav_bytes(RATE, tenth[:1000]), ("--rate", "auto", "--loss", "34"), 2, "--loss over 0"),
			("use5", wav_bytes(RATE, tenth[:1000]), ("--rate", "11025", "--loss", "-34"), 2, "--loss without --rate auto"),
			("use6", wav_bytes(RATE, tenth[:1000]), ("--loop", "0"), 2, "--loop alone"),
			("use7", wav_bytes(RATE, tenth[:1000]), ("--rate", "auto", "--loop", "-1"), 2, "--loop under 0")):
		p = Pcm(run, tmp, "rate-" + name, wav, *options)
		if p.run.returncode != code:
			fails.append(f"rate {what}: exit {p.run.returncode}, expected {code}")


class Image:
	"""A song image (scsp/song.h) read back: its zones, its KEY_ONs as (zone, pitch) and its PITCHes as pitch."""

	def __init__(self, text):
		m = re.search(r"\{(.*)\}", text, re.S)
		self.data = bytes(int(v, 16) for v in re.findall(r"0x([0-9A-F]{2})", m.group(1)))
		self.notes, self.bends = [], []
		at = self.long(H_EVENTS)
		while True:
			op = self.word(at + 2) >> 12
			if op == OP_END:
				break
			if op == OP_KEY_ON:
				self.notes.append((self.word(at + 4), self.word(at + 6)))
			elif op == OP_PITCH:
				self.bends.append(self.word(at + 4))
			at += EVENT_SIZES.get(op, EVENT_SIZE)

	def word(self, at):
		return int.from_bytes(self.data[at:at + 2], "big")

	def long(self, at):
		return int.from_bytes(self.data[at:at + 4], "big")

	def zone(self, index):
		"""The zone's points up to its LEA, and its LSA."""
		at = self.long(H_ZONES) + index * ZONE_SIZE
		sa, lsa, lea = self.long(at + Z_SA), self.word(at + Z_LSA), self.word(at + Z_LEA)
		return [int.from_bytes(self.data[sa + 2 * i:sa + 2 * i + 2], "big", signed=True) for i in range(lea + 1)], lsa


def step(pitch):
	"""The points a slot goes through in an output sample with this $10 word (OCT bits 14-11, FNS 9-0)."""
	return played_rate(pitch >> 11 & 0xF, pitch & 0x3FF) / SCSP_RATE


def song_checks(run, tmp, fails):
	# Three instruments of one zone: a sine looped over 102 points at 44100 Hz (key 60 its own), white noise that plays
	# once, and the same looped sine with its own key at 96, which a note at key 12 plays 7 octaves down: at OCT -7, so
	# a half is as low as a slot can step it (OCT goes to -8, ST-077-R2 p. 73).
	length, start = 102, 30 * 102
	tone = to_int(sine(start + length, length / 4, 5000))
	hiss = noise(4000, 12000)
	sample = lambda name, data, root, loop: {"name": name, "data": data, "rate": 44100, "root": root, "correction": 0,
		"loop_start": loop[0], "loop_end": loop[1], "link": 0, "type": 1}
	samples = [sample("tone", tone, 60, (start, start + length)), sample("hiss", hiss, 60, (0, 0)),
		sample("deep", to_int(sine(start + length, length / 4, 4000)), 96, (start, start + length))]
	loops = (1, 0, 1)
	sf2 = make_song.sf2_bytes(samples,
		[{"name": s["name"], "zones": [[(54, loops[i]), (53, i)]]} for i, s in enumerate(samples)],
		[{"name": s["name"], "preset": i, "bank": 0, "zones": [[(41, i)]]} for i, s in enumerate(samples)])
	note = lambda tick, key: [(tick, bytes([0x90, key, 100])), (tick + 400, bytes([0x80, key, 0]))]
	program = lambda tick, n: [(tick, bytes([0xC0, n]))]
	# The tone at its key, bent up and back while it sounds, and at 67; the noise; the deep one.
	track = program(0, 0) + note(0, 60) + [(100, bytes([0xE0, 0, 0x50])), (200, bytes([0xE0, 0, 0x40]))] + note(480, 67) \
		+ program(900, 1) + note(960, 60) + program(1400, 2) + note(1440, 12)
	mid = make_song.smf_bytes([sorted(track, key=lambda e: e[0])], satasset_song.PPQ)

	folder = os.path.join(tmp, "song-rate")
	os.makedirs(folder, exist_ok=True)
	for name, data in (("in.mid", mid), ("in.sf2", sf2), ("driver.bin", satasset_song._driver(satasset_song.SOUND_VERSION))):
		with open(os.path.join(folder, name), "wb") as f:
			f.write(data)
	rel = lambda f: os.path.join("song-rate", f)

	def convert(name, *options):
		r = run("song", rel("in.mid"), rel(name + ".c"), rel(name + ".h"), "song", "--soundfont", rel("in.sf2"), "--driver",
			rel("driver.bin"), *options)
		if r.returncode:
			fails.append(f"rate song {name}: exit {r.returncode}: {r.stderr.strip()}")
			return r, None
		with open(os.path.join(folder, name + ".c"), encoding="utf-8") as f:
			return r, Image(f.read())

	plain_run, plain = convert("plain")
	low_run, low = convert("low", "--rate", "auto")
	if plain is None or low is None:
		return
	if plain_run.stdout:
		fails.append(f"rate song: without the options it says {plain_run.stdout!r}")
	# The tone to a quarter, 102 points being 51 in two turns; the noise as it was; the deep tone to a half, 51 points.
	parts = {0: 4, 1: 1, 2: 2}
	turns = {0: 2, 2: 1}
	if [z for z, _ in low.notes] != [0, 0, 1, 2] or [z for z, _ in plain.notes] != [0, 0, 1, 2]:
		fails.append(f"rate song: its notes play zones {[z for z, _ in low.notes]}, 0, 0, 1 and 2 expected")
		return
	for (zone, before), (_, after) in zip(plain.notes + [(0, b) for b in plain.bends], low.notes + [(0, b) for b in low.bends]):
		off = cents(step(after) * parts[zone], step(before))
		if abs(off) >= 1:
			fails.append(f"rate song: a note of zone {zone} at {step(after)} points a sample, {off:.2f} cents off")
	if len(low.bends) != len(plain.bends) or len(plain.bends) != 2:
		fails.append(f"rate song: {len(low.bends)} bends, {len(plain.bends)} without the option, 2 expected")
	for zone, amplitude in ((0, 5000), (2, 4000)):
		points, lsa = low.zone(zone)
		lea = len(points) - 1
		if lea - lsa != turns[zone] * length // parts[zone] or points[lea] != points[lsa]:
			fails.append(f"rate song: zone {zone} loops from {lsa} to {lea}, points {points[lsa]} and {points[lea]}")
			continue
		worst = max(abs(points[i] - amplitude * math.sin(2 * math.pi * 4 * i * parts[zone] / length)) for i in range(lsa, lea + 1))
		if worst > SAMPLE_NEAR:
			fails.append(f"rate song: zone {zone}'s loop is {worst:.1f} steps from its sine")
	if low.zone(1) != plain.zone(1):
		fails.append("rate song: the noise stays at its rate, but its points changed")
	# The bytes: each sample's line, and the last one's sums and the image's size.
	lines = low_run.stdout.splitlines()
	want = [(2 * len(low.zone(z)[0]), 2 * len(plain.zone(z)[0])) for z in range(3)]
	got = [tuple(int(v) for v in m) for line in lines[:-1] for m in re.findall(r", (\d+) bytes \(from (\d+)\)$", line)]
	total = re.search(r"its samples (\d+) bytes \(from (\d+)\), (\d+) in all$", lines[-1]) if lines else None
	sums = (sum(a for a, _ in want), sum(b for _, b in want), len(low.data))
	if got != want or total is None or tuple(int(v) for v in total.groups()) != sums:
		fails.append(f"rate song: said {low_run.stdout!r}; the samples are {want}, and {sums} in all")
	if len(plain.data) - len(low.data) != sums[1] - sums[0]:
		fails.append(f"rate song: the image went from {len(plain.data)} to {len(low.data)}, its samples from {sums[1]} to {sums[0]}")
	if "11025 Hz: slower than a slot plays it" not in low_run.stdout:
		fails.append(f"rate song: the deep note's quarter isn't refused for its pitch: {low_run.stdout!r}")
	r = run("song", rel("in.mid"), rel("x.c"), rel("x.h"), "song", "--soundfont", rel("in.sf2"), "--driver", rel("driver.bin"),
		"--loss", "-20")
	if r.returncode != 2:
		fails.append(f"rate song --loss without --rate auto: exit {r.returncode}, expected 2")


def check(run, tmp):
	fails = []
	pcm_checks(run, tmp, fails)
	song_checks(run, tmp, fails)
	return fails
