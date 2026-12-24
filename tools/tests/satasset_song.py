"""
    Name:         satasset_song.py
    Description:  The test of satasset's song format (#107), which satasset_test.py runs: a SoundFont and a MIDI
                  written here with make_song.py's writers, the numbers the conversion must give worked out from
                  the files and the format's rules, and every input the format refuses or warns on; and which voices
                  a pitch bend reaches in a release (#208).
    Version:      0.3.0
    Created:      25-11-2026
    Modified:     27-11-2026
    Author:       Sebastian Toyos

    The reference is the files and the numbers below, worked out from the MIDI and SoundFont files written here and
    the song format's rules, never satasset's output or source.
"""

import importlib.util
import math
import os
import re

# The writers are in the repository's sdk/tests/song, two folders above this file.
_REPO = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
_spec = importlib.util.spec_from_file_location("make_song", os.path.join(_REPO, "sdk", "tests", "song", "make_song.py"))
make_song = importlib.util.module_from_spec(_spec)
_spec.loader.exec_module(make_song)

# The driver image: the 68000's vector table (0x400 bytes), then scsp/sound.h's mailbox (0x210 bytes).
DRIVER_IMAGE_SIZE = 0x400 + 0x210
DRIVER_END = 0x2000
SOUND_VERSION = 4
# Sound RAM is 512 KB; the driver's end marker sits at the top, leaving the rest for samples.
FREE = 0x80000 - DRIVER_END

# The one-instrument SoundFont: a 2000-point sine wave, 44100 Hz, root 60, no loop.
TONE_POINTS = 2000
TONE_RATE = 44100
TONE_ROOT = 60
TONE_DATA = [round(10000 * math.sin(2 * math.pi * i / 40)) for i in range(TONE_POINTS)]

# The over-ram SoundFont: nine 30000-point samples, each a different sawtooth.
BIG_SAMPLES = 9
BIG_POINTS = 30000
BIG_DATA = [[((j * (i + 3)) % 2000) - 1000 for j in range(BIG_POINTS)] for i in range(BIG_SAMPLES)]

# A sample longer than a slot reaches: LSA and LEA are 16-bit, 65,536 points at most (ST-077-R2 p. 37).
LONG_POINTS = 70000

# A mono sample's sfSampleType (the SoundFont 2.01 specification, 7.10).
SAMPLE_MONO = 1

# The volume envelope's generators (the SoundFont 2.01 specification, 8.1.2), and the zone's words they become
# (#202): AR, D1R and RR the rates whose lengths on the console are nearest (docs/decisions.md, 26-11-2026: an attack's
# whole length per AR, a whole fall's 1024 steps at 2^(13 - R/2) samples a step for even R, 2/3 of that for odd R), DL
# the sustain in steps of 30.1 centibels, KRS FH (off). The words worked out by hand:
# - nothing set: attack, decay and release -12000 timecents (1 ms, 44.1 samples): AR 1CH (40 samples), D1R and RR
#   1EH (a whole fall in 256 samples, the fastest), sustain 0: $08 0x079C, $0A 0x3C1E;
# - attack -1200 (0.5 s, 22,050 samples: AR 09H, 22,316), decay 0 (1 s: D1R 0FH, 43,691), sustain 300 cB (DL 10),
#   release 2400 (4 s, 176,400: RR 0BH, 174,763): $08 0x03C9, $0A 0x3D4B;
# - the instrument's attack -1200 with the preset's +1200 added (1 s, 44,100: AR 07H, 44,076): $08 0x0787.
GEN_ATTACK_VOL_ENV = 34
GEN_DECAY_VOL_ENV = 36
GEN_SUSTAIN_VOL_ENV = 37
GEN_RELEASE_VOL_ENV = 38
EG_DEFAULT = (0x079C, 0x3C1E)
EG_SET = (0x03C9, 0x3D4B)
EG_PRESET_ADDED = (0x0787, 0x3C1E)
# The song image's header and zone table (scsp/song.h): the zones' offset, a long at 0x08; a zone's $08 and $0A words
# at 0x0A and 0x0C.
H_ZONES = 0x08
Z_EG_ATTACK = 0x0A
Z_EG_RELEASE = 0x0C

# The MIDI: one track, PPQ 480, program change 0 at 0, notes on channel 0.
PPQ = 480
PROG_CHANGE = (0, bytes([0xC0, 0x00]))

# The events (scsp/song.h): from the long at 0x0C, each its delta and its op word (the op in bits 15-12, the voice in
# bits 4-0); KEY_ON 0x0A bytes, PITCH and LEVEL 0x06, the others 0x04; END is op 4, PITCH op 5.
H_EVENTS = 0x0C
OP_SHIFT, OP_MASK, VOICE_MASK = 12, 0xF, 0x1F
OP_KEY_ON, OP_END, OP_PITCH, OP_LEVEL = 0x1, 0x4, 0x5, 0x6
EVENT_SIZES = {OP_KEY_ON: 0x0A, OP_PITCH: 0x06, OP_LEVEL: 0x06}
EVENT_SIZE = 0x04

# A change in a release (#208): the release 2400 timecents (RR 0BH, a whole fall of 174,762.7 samples, 3,804.4 ticks
# at the default tempo's 45.9375 samples a tick). A note keyed off at tick 480 releases until tick 4,284.4: a bend at
# 480 (its key off's time) and one at 2000 reach it, one at 4400 doesn't. The rule before #208 reached none of them.
# With a second note at tick 1000, which takes the only voice (free since 480), the bend at 2000 reaches only it, in
# its own release (keyed off at 1480, until 5,284.4), and so does the one at 4400.
RELEASE_TC = 2400
RELEASE_BENDS = ((480, 8192 + 2048), (2000, 8192 + 4096), (4400, 8192 - 4096))
RELEASE_PITCHES = {"release-changes": [(480, 0), (2000, 0)],
	"release-taken": [(480, 0), (2000, 0), (4400, 0)]}
SAMPLES_PER_TICK = 500000 * 44100 / (PPQ * 1000000)

# A gap that takes two WAITs, 2 x 65,535 samples and one more: counted in 65,536s it takes one, and the events ended
# inside the points (found by the review of #707). 131,071.2 samples.
GAP_TICKS, GAP_TEMPO, GAP_SAMPLES = 2853, 500044, 131071


def _driver(version):
	"""The driver image: zeros, DRIVER_END at 0x400, the version word at 0x404."""
	buf = bytearray(DRIVER_IMAGE_SIZE)
	buf[0x400:0x404] = DRIVER_END.to_bytes(4, "big")
	buf[0x404:0x406] = version.to_bytes(2, "big")
	return bytes(buf)


def _tone_sf2():
	samples = [{"name": "tone", "data": TONE_DATA, "rate": TONE_RATE, "root": TONE_ROOT,
		"correction": 0, "loop_start": 0, "loop_end": 0, "link": 0, "type": SAMPLE_MONO}]
	instruments = [{"name": "tone", "zones": [[(54, 0), (53, 0)]]}]
	presets = [{"name": "Tone", "preset": 0, "bank": 0, "zones": [[(41, 0)]]}]
	return make_song.sf2_bytes(samples, instruments, presets)


def _envelope_sf2(instrument_gens, preset_gens):
	"""The tone SoundFont with generators added to its instrument zone and its preset zone."""
	samples = [{"name": "tone", "data": TONE_DATA, "rate": TONE_RATE, "root": TONE_ROOT,
		"correction": 0, "loop_start": 0, "loop_end": 0, "link": 0, "type": SAMPLE_MONO}]
	instruments = [{"name": "tone", "zones": [instrument_gens + [(54, 0), (53, 0)]]}]
	presets = [{"name": "Tone", "preset": 0, "bank": 0, "zones": [preset_gens + [(41, 0)]]}]
	return make_song.sf2_bytes(samples, instruments, presets)


def _zone_words(c_text):
	"""The first zone's $08 and $0A words from the image satasset wrote in its .c, or None."""
	m = re.search(r"\{(.*)\}", c_text, re.S)
	if not m:
		return None
	image = bytes(int(v, 16) for v in re.findall(r"0x([0-9A-Fa-f]{2})", m.group(1)))
	if len(image) < H_ZONES + 4:
		return None
	zones = int.from_bytes(image[H_ZONES:H_ZONES + 4], "big")
	at = lambda off: int.from_bytes(image[zones + off:zones + off + 2], "big")
	return (at(Z_EG_ATTACK), at(Z_EG_RELEASE))


def _big_sf2(n):
	samples = [{"name": f"s{i}", "data": BIG_DATA[i], "rate": TONE_RATE, "root": TONE_ROOT,
		"correction": 0, "loop_start": 0, "loop_end": 0, "link": 0, "type": SAMPLE_MONO} for i in range(n)]
	instruments = [{"name": "big", "zones": [[(43, (40 + k, 40 + k)), (54, 0), (53, k)] for k in range(n)]}]
	presets = [{"name": "Big", "preset": 0, "bank": 0, "zones": [[(41, 0)]]}]
	return make_song.sf2_bytes(samples, instruments, presets)


def _mid(notes):
	"""A one-track MIDI: the program change, then the notes as (key, tick, length)."""
	events = [PROG_CHANGE]
	for key, tick, length in notes:
		events.append((tick, bytes([0x90, key, 100])))
		events.append((tick + length, bytes([0x80, key, 0])))
	events.sort(key=lambda e: e[0])
	return make_song.smf_bytes([events], PPQ)


def _mid_bends(notes, bends):
	"""A one-track MIDI: the program change, the notes as (key, tick, length) and the pitch bends as (tick, value),
	channel 0."""
	events = [PROG_CHANGE]
	for key, tick, length in notes:
		events.append((tick, bytes([0x90, key, 100])))
		events.append((tick + length, bytes([0x80, key, 0])))
	for tick, value in bends:
		events.append((tick, bytes([0xE0, value & 0x7F, value >> 7])))
	events.sort(key=lambda e: e[0])
	return make_song.smf_bytes([events], PPQ)


def _mid_gap():
	"""A one-track MIDI whose first note comes GAP_SAMPLES after its start: GAP_TICKS at a tempo of GAP_TEMPO us a quarter."""
	return make_song.smf_bytes([[(0, b"\xFF\x51\x03" + GAP_TEMPO.to_bytes(3, "big")), PROG_CHANGE,
		(GAP_TICKS, bytes([0x90, 60, 100])), (GAP_TICKS + 480, bytes([0x80, 60, 0]))]], PPQ)


def _events_end(c_text):
	"""Where the image's events end, where its first zone's points start, and the first KEY_ON's time in samples."""
	m = re.search(r"\{(.*)\}", c_text or "", re.S)
	image = bytes(int(v, 16) for v in re.findall(r"0x([0-9A-Fa-f]{2})", m.group(1))) if m else b""
	if len(image) < H_EVENTS + 4:
		return None
	zones, at = (int.from_bytes(image[o:o + 4], "big") for o in (H_ZONES, H_EVENTS))
	time, first = 0, None
	while at + EVENT_SIZE <= len(image):
		time += int.from_bytes(image[at:at + 2], "big")
		op = (int.from_bytes(image[at + 2:at + 4], "big") >> OP_SHIFT) & OP_MASK
		first = time if op == OP_KEY_ON and first is None else first
		at += EVENT_SIZES.get(op, EVENT_SIZE)
		if op == OP_END:
			return at, int.from_bytes(image[zones:zones + 4], "big"), first
	return None


def _pitch_events(c_text):
	"""The image's PITCH events as (tick, voice), the tick its time in samples over SAMPLES_PER_TICK, rounded; None
	when the image can't be read."""
	m = re.search(r"\{(.*)\}", c_text, re.S)
	if not m:
		return None
	image = bytes(int(v, 16) for v in re.findall(r"0x([0-9A-Fa-f]{2})", m.group(1)))
	if len(image) < H_EVENTS + 4:
		return None
	at = int.from_bytes(image[H_EVENTS:H_EVENTS + 4], "big")
	time, out = 0, []
	while at + EVENT_SIZE <= len(image):
		time += int.from_bytes(image[at:at + 2], "big")
		word = int.from_bytes(image[at + 2:at + 4], "big")
		op = (word >> OP_SHIFT) & OP_MASK
		if op == OP_END:
			return out
		if op == OP_PITCH:
			out.append((round(time / SAMPLES_PER_TICK), word & VOICE_MASK))
		at += EVENT_SIZES.get(op, EVENT_SIZE)
	return None


def _case(run, tmp, name, mid, sf2, symbol, driver_version=SOUND_VERSION, driver_path="driver.bin"):
	"""Writes the case's folder and runs satasset there; returns the folder and the run."""
	d = os.path.join(tmp, "song-" + name)
	os.makedirs(d, exist_ok=True)
	with open(os.path.join(d, "in.mid"), "wb") as f:
		f.write(mid)
	with open(os.path.join(d, "in.sf2"), "wb") as f:
		f.write(sf2)
	with open(os.path.join(d, driver_path), "wb") as f:
		f.write(_driver(driver_version))
	rel = lambda f: os.path.join("song-" + name, f)
	return d, run("song", rel("in.mid"), rel("out.c"), rel("out.h"), symbol,
		"--soundfont", rel("in.sf2"), "--driver", rel(driver_path))


def _read(path):
	if not os.path.exists(path):
		return ""
	with open(path, "r", encoding="utf-8") as f:
		return f.read()


def _define(h, symbol, name):
	m = re.search(r"#define " + symbol.upper() + r"_" + name + r" (\d+)", h)	# the macros are the symbol uppercased
	return int(m.group(1)) if m else None


def check(run, tmp):
	fails = []
	SYMBOL = "song"
	# 1. within: three notes, one instrument, no warning.
	d, r = _case(run, tmp, "within", _mid([(60, 0, 480), (64, 480, 480), (67, 960, 480)]), _tone_sf2(), SYMBOL)
	h = _read(os.path.join(d, "out.h"))
	if r.returncode or r.stderr or _define(h, SYMBOL, "VOICES") != 1 or _define(h, SYMBOL, "TRACKS") != 1 \
			or not os.path.exists(os.path.join(d, "out.c")):
		fails.append(f"song within: exit {r.returncode}, stderr {r.stderr!r}, header {h!r}")
	# 2. 33-voices: 33 notes at once, the SCSP has 32 slots.
	d, r = _case(run, tmp, "33-voices", _mid([(40 + i, 0, 480) for i in range(33)]), _tone_sf2(), SYMBOL)
	h = _read(os.path.join(d, "out.h"))
	want = "satasset: %s: warning: 33 voices at once at 0.000 s; the SCSP has 32 slots: 1 notes took the voice of an " \
		"older one" % os.path.join("song-33-voices", "in.mid")
	if r.returncode or want not in r.stderr or _define(h, SYMBOL, "VOICES") != 32:
		fails.append(f"song 33-voices: exit {r.returncode}, stderr {r.stderr!r}, header {h!r}")
	# 3. 32-voices: the control of 2, no warning.
	d, r = _case(run, tmp, "32-voices", _mid([(40 + i, 0, 480) for i in range(32)]), _tone_sf2(), SYMBOL)
	h = _read(os.path.join(d, "out.h"))
	if r.returncode or "voices at once" in r.stderr or _define(h, SYMBOL, "VOICES") != 32:
		fails.append(f"song 32-voices: exit {r.returncode}, stderr {r.stderr!r}, header {h!r}")
	# 4. over-ram: nine big samples, the song takes more than the free RAM.
	d, r = _case(run, tmp, "over-ram", _mid([(40 + i, 480 * i, 240) for i in range(9)]), _big_sf2(9), SYMBOL)
	h = _read(os.path.join(d, "out.h"))
	S = _define(h, SYMBOL, "SIZE")
	want = "satasset: %s: warning: the song takes %s bytes of sound RAM; %d are free after the driver (%s): %s bytes " \
		"over" % (os.path.join("song-over-ram", "in.mid"), S, FREE, os.path.join("song-over-ram", "driver.bin"),
		None if S is None else S - FREE)
	if r.returncode or S is None or S < 9 * BIG_POINTS * 2 or want not in r.stderr:
		fails.append(f"song over-ram: exit {r.returncode}, SIZE {S}, stderr {r.stderr!r}")
	# 5. fits: the control of 4, eight samples, no warning.
	d, r = _case(run, tmp, "fits", _mid([(40 + i, 480 * i, 240) for i in range(8)]), _big_sf2(8), SYMBOL)
	if r.returncode or "bytes over" in r.stderr:
		fails.append(f"song fits: exit {r.returncode}, stderr {r.stderr!r}")
	# 6. long-zone: a sample of 70000 points does not fit a zone.
	long_samples = [{"name": "long", "data": [0] * LONG_POINTS, "rate": TONE_RATE, "root": TONE_ROOT,
		"correction": 0, "loop_start": 0, "loop_end": 0, "link": 0, "type": SAMPLE_MONO}]
	long_sf2 = make_song.sf2_bytes(long_samples,
		[{"name": "long", "zones": [[(54, 0), (53, 0)]]}],
		[{"name": "Long", "preset": 0, "bank": 0, "zones": [[(41, 0)]]}])
	d, r = _case(run, tmp, "long-zone", _mid([(60, 0, 480)]), long_sf2, SYMBOL)
	if r.returncode != 1 or "65,536" not in r.stderr:
		fails.append(f"song long-zone: exit {r.returncode}, stderr {r.stderr!r}")
	# 7. driver-version: the driver's version is not 4.
	d, r = _case(run, tmp, "driver-version", _mid([(60, 0, 480)]), _tone_sf2(), SYMBOL, driver_version=3)
	if r.returncode != 1 or "version" not in r.stderr:
		fails.append(f"song driver-version: exit {r.returncode}, stderr {r.stderr!r}")
	# 8. usage: the command without --soundfont. Without --driver it converts since #27 (a PC program has none).
	d = os.path.join(tmp, "song-usage")
	os.makedirs(d, exist_ok=True)
	with open(os.path.join(d, "in.mid"), "wb") as f:
		f.write(_mid([(60, 0, 480)]))
	with open(os.path.join(d, "in.sf2"), "wb") as f:
		f.write(_tone_sf2())
	rel = lambda f: os.path.join("song-usage", f)
	r = run("song", rel("in.mid"), rel("out.c"), rel("out.h"), SYMBOL)
	if r.returncode != 2:
		fails.append(f"song usage: exit {r.returncode}, stderr {r.stderr!r}")
	# 9-11. The volume envelope (#202): no generator, every generator, a preset's added; none warns any more.
	one_note = _mid([(60, 0, 480)])
	for name, sf2, want in (
			("envelope-default", _tone_sf2(), EG_DEFAULT),
			("envelope-set", _envelope_sf2([(GEN_ATTACK_VOL_ENV, -1200), (GEN_DECAY_VOL_ENV, 0),
				(GEN_SUSTAIN_VOL_ENV, 300), (GEN_RELEASE_VOL_ENV, 2400)], []), EG_SET),
			("envelope-preset", _envelope_sf2([(GEN_ATTACK_VOL_ENV, -1200)], [(GEN_ATTACK_VOL_ENV, 1200)]),
				EG_PRESET_ADDED)):
		d, r = _case(run, tmp, name, one_note, sf2, SYMBOL)
		got = _zone_words(_read(os.path.join(d, "out.c")))
		if r.returncode or r.stderr or got != want:
			fails.append(f"song {name}: exit {r.returncode}, stderr {r.stderr!r}, words "
				f"{None if got is None else tuple(hex(w) for w in got)}, {tuple(hex(w) for w in want)} expected")
	# 12-13. A change in a release (#208): until the release ends, and not for a note another took the voice from.
	slow = _envelope_sf2([(GEN_RELEASE_VOL_ENV, RELEASE_TC)], [])
	for name, notes in (("release-changes", [(60, 0, 480)]), ("release-taken", [(60, 0, 480), (64, 1000, 480)])):
		d, r = _case(run, tmp, name, _mid_bends(notes, RELEASE_BENDS), slow, SYMBOL)
		got = _pitch_events(_read(os.path.join(d, "out.c")))
		if r.returncode or got != RELEASE_PITCHES[name]:
			fails.append(f"song {name}: exit {r.returncode}, stderr {r.stderr!r}, PITCH events (tick, voice) {got}, "
				f"{RELEASE_PITCHES[name]} expected")
	# 14. A gap of two WAITs and a sample: the events end where the points start.
	d, r = _case(run, tmp, "gap", _mid_gap(), _tone_sf2(), SYMBOL)
	got = _events_end(_read(os.path.join(d, "out.c"))) if r.returncode == 0 else None
	if got is None or got[0] != got[1] or got[2] != GAP_SAMPLES:
		fails.append(f"song gap: exit {r.returncode}, stderr {r.stderr!r}: the events' end, the points' start and the first note "
			f"are {got}, the first two equal and {GAP_SAMPLES} expected")
	return fails
