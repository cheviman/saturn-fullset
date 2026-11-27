"""
Name:         make_song.py
Description:  Writes the test song of the sequence test (#107): song.mid, a Standard MIDI File of six tracks (a
			  conductor with three tempos, a lead, a pad of stereo chords with running status, a noise layered by
			  velocity that changes program, drums on the percussion channel, and #203's track of pitch bends with
			  their range set by RPN 0, the sustain pedal, an expression fade and a pan, and #208's note bent and
			  faded in its slow release), and song.sf2, its instruments in a SoundFont 2 (seven samples from integer
			  math and an LCG, six instruments, six presets, one of them never played). Every value is chosen to
			  exercise one rule of satasset's song format, and sdk/tests/song_reference.py reads both files back on
			  its own.
Version:      0.3.0
Created:      25-11-2026
Modified:     27-11-2026
Author:       Sebastian Toyos

Usage: py make_song.py [<out folder>]    (default: this script's folder)

Deterministic: no time and no random module, so the files it writes are the committed ones byte for byte. The other
scripts import smf_bytes, sf2_bytes, song_tracks, song_soundfont and song_notes (the tool's tests build their own
files with them). Written from the SMF 1.0 and SoundFont 2.01 specifications.
"""

import math
import os
import struct
import sys


# Generator operation codes (SoundFont 2.01 specification, Table 7-4)
GEN_PAN = 17
GEN_RELEASE_VOL_ENV = 38
GEN_INSTRUMENT = 41
GEN_KEY_RANGE = 43
GEN_VEL_RANGE = 44
GEN_INITIAL_ATTENUATION = 48
GEN_COARSE_TUNE = 51
GEN_FINE_TUNE = 52
GEN_SAMPLE_ID = 53
GEN_SAMPLE_MODES = 54
GEN_OVERRIDING_ROOT_KEY = 58

# Sample types (SoundFont 2.01 specification, Table 7-11)
SAMPLE_TYPE_MONO = 1
SAMPLE_TYPE_RIGHT = 2
SAMPLE_TYPE_LEFT = 4

# LCG parameters for noise generation (specified in the test song description)
LCG_MULTIPLIER = 1103515245
LCG_INCREMENT = 12345
LCG_MASK = 0x7FFFFFFF
LCG_SEED = 0x5A17

# Padding required after each sample in the smpl chunk (SoundFont 2.01 specification)
SAMPLE_TAIL_POINTS = 46

# #208's instrument: its release, 1200 timecents (2 s, 88,200 samples: RR 0DH's whole fall, 87,381, the nearest), and
# its program.
BELL_RELEASE = 1200
BELL_PROGRAM = 2


def _chunk(id_, data):
	"""Build a RIFF chunk: id, size, data, pad byte if size is odd."""
	return id_ + struct.pack("<I", len(data)) + data + (b"\x00" if len(data) % 2 else b"")


def _list(type_, chunks):
	"""Build a RIFF LIST chunk: LIST, size, type, sub-chunks."""
	return _chunk(b"LIST", type_ + b"".join(chunks))


def _pack_gen(oper, amount):
	"""Pack a 4-byte generator record."""
	if oper in (GEN_KEY_RANGE, GEN_VEL_RANGE):
		lo, hi = amount
		return struct.pack("<HBB", oper, lo, hi)
	if oper in (GEN_INSTRUMENT, GEN_SAMPLE_ID):
		return struct.pack("<HH", oper, amount)
	return struct.pack("<Hh", oper, amount)


def _pack_phdr(name, preset, bank, bag_ndx):
	"""Pack a 38-byte preset header record."""
	name_bytes = name.encode("ascii").ljust(20, b"\x00")[:20]
	return name_bytes + struct.pack("<HHHIII", preset, bank, bag_ndx, 0, 0, 0)


def _pack_pbag(gen_ndx, mod_ndx=0):
	"""Pack a 4-byte preset bag record."""
	return struct.pack("<HH", gen_ndx, mod_ndx)


def _pack_inst(name, bag_ndx):
	"""Pack a 22-byte instrument header record."""
	name_bytes = name.encode("ascii").ljust(20, b"\x00")[:20]
	return name_bytes + struct.pack("<H", bag_ndx)


def _pack_ibag(gen_ndx, mod_ndx=0):
	"""Pack a 4-byte instrument bag record."""
	return struct.pack("<HH", gen_ndx, mod_ndx)


def _pack_shdr(name, start, end, startloop, endloop, rate, root, correction, link, stype):
	"""Pack a 46-byte sample header record."""
	name_bytes = name.encode("ascii").ljust(20, b"\x00")[:20]
	return name_bytes + struct.pack(
		"<IIIIIBbHH",
		start, end, startloop, endloop, rate, root, correction, link, stype,
	)


def sf2_bytes(samples, instruments, presets):
	"""Generate the complete .sf2 file as bytes."""
	# Build smpl data and shdr records together, tracking absolute point offsets
	points = []
	shdr = []
	for s in samples:
		start = len(points)
		points.extend(s["data"])
		end = len(points)
		points.extend([0] * SAMPLE_TAIL_POINTS)
		if s["loop_end"] > s["loop_start"]:
			ls = start + s["loop_start"]
			le = start + s["loop_end"]
		else:
			ls = start
			le = start
		shdr.append(_pack_shdr(
			s["name"], start, end, ls, le,
			s["rate"], s["root"], s["correction"], s["link"], s["type"],
		))
	shdr.append(_pack_shdr("EOS", 0, 0, 0, 0, 0, 0, 0, 0, 0))
	smpl_data = b"".join(struct.pack("<h", p) for p in points)
	shdr_data = b"".join(shdr)

	# Build pdta chunks
	# phdr / pbag / pgen
	phdr = []
	pbags = []
	pgens = []
	for p in presets:
		phdr.append(_pack_phdr(p["name"], p["preset"], p["bank"], len(pbags)))
		for zone in p["zones"]:
			pbags.append(_pack_pbag(len(pgens)))
			for oper, amount in zone:
				pgens.append(_pack_gen(oper, amount))
	phdr.append(_pack_phdr("EOP", 0, 0, len(pbags)))
	pbags.append(_pack_pbag(len(pgens)))
	pgens.append(b"\x00\x00\x00\x00")
	phdr_data = b"".join(phdr)
	pbag_data = b"".join(pbags)
	pmod_data = b"\x00" * 10
	pgen_data = b"".join(pgens)

	# inst / ibag / igen
	inst = []
	ibags = []
	igens = []
	for i in instruments:
		inst.append(_pack_inst(i["name"], len(ibags)))
		for zone in i["zones"]:
			ibags.append(_pack_ibag(len(igens)))
			for oper, amount in zone:
				igens.append(_pack_gen(oper, amount))
	inst.append(_pack_inst("EOI", len(ibags)))
	ibags.append(_pack_ibag(len(igens)))
	igens.append(b"\x00\x00\x00\x00")
	inst_data = b"".join(inst)
	ibag_data = b"".join(ibags)
	imod_data = b"\x00" * 10
	igen_data = b"".join(igens)

	# INFO chunks
	ifil_data = struct.pack("<HH", 2, 1)
	isng_data = b"EMU8000\x00"
	inam_data = b"saturn-fullset test\x00"
	info = _list(b"INFO", [
		_chunk(b"ifil", ifil_data),
		_chunk(b"isng", isng_data),
		_chunk(b"INAM", inam_data),
	])

	sdta = _list(b"sdta", [_chunk(b"smpl", smpl_data)])

	pdta = _list(b"pdta", [
		_chunk(b"phdr", phdr_data),
		_chunk(b"pbag", pbag_data),
		_chunk(b"pmod", pmod_data),
		_chunk(b"pgen", pgen_data),
		_chunk(b"inst", inst_data),
		_chunk(b"ibag", ibag_data),
		_chunk(b"imod", imod_data),
		_chunk(b"igen", igen_data),
		_chunk(b"shdr", shdr_data),
	])

	riff_data = b"sfbk" + info + sdta + pdta
	return _chunk(b"RIFF", riff_data)


def song_soundfont():
	"""Return (samples, instruments, presets) for the test song."""
	# Generate sine data
	sine_data = [round(12000 * math.sin(2 * math.pi * i / 50)) for i in range(1000)]

	# Generate noise data using LCG
	state = LCG_SEED
	noise_data = []
	for _ in range(1500):
		state = (state * LCG_MULTIPLIER + LCG_INCREMENT) & LCG_MASK
		noise_data.append(((state >> 15) & 0xFFFF) - 32768)

	# Generate square data
	square_data = [9000 if (i // 25) % 2 == 0 else -9000 for i in range(800)]

	# Generate padL data
	padl_data = [round(8000 * math.sin(2 * math.pi * i / 100)) for i in range(1200)]

	# Generate padR data
	padr_data = [round(8000 * math.sin(2 * math.pi * i / 75)) for i in range(1200)]

	# Generate kick data
	kick_data = [round(20000 * (1 - i / 2000) * math.sin(2 * math.pi * i / 80)) for i in range(2000)]

	# Generate unused data
	unused_data = [(i * 7) % 2000 - 1000 for i in range(30000)]

	samples = [
		{
			"name": "sine", "data": sine_data, "rate": 22050, "root": 69,
			"correction": 5, "loop_start": 200, "loop_end": 1000,
			"link": 0, "type": SAMPLE_TYPE_MONO,
		},
		{
			"name": "noise", "data": noise_data, "rate": 32000, "root": 60,
			"correction": -12, "loop_start": 0, "loop_end": 0,
			"link": 0, "type": SAMPLE_TYPE_MONO,
		},
		{
			"name": "square", "data": square_data, "rate": 44100, "root": 72,
			"correction": 0, "loop_start": 100, "loop_end": 700,
			"link": 0, "type": SAMPLE_TYPE_MONO,
		},
		{
			"name": "padL", "data": padl_data, "rate": 44100, "root": 60,
			"correction": 0, "loop_start": 300, "loop_end": 1200,
			"link": 4, "type": SAMPLE_TYPE_LEFT,
		},
		{
			"name": "padR", "data": padr_data, "rate": 44100, "root": 60,
			"correction": 0, "loop_start": 300, "loop_end": 1200,
			"link": 3, "type": SAMPLE_TYPE_RIGHT,
		},
		{
			"name": "kick", "data": kick_data, "rate": 22050, "root": 36,
			"correction": 0, "loop_start": 0, "loop_end": 0,
			"link": 0, "type": SAMPLE_TYPE_MONO,
		},
		{
			"name": "unused", "data": unused_data, "rate": 44100, "root": 60,
			"correction": 0, "loop_start": 0, "loop_end": 0,
			"link": 0, "type": SAMPLE_TYPE_MONO,
		},
	]

	instruments = [
		{
			"name": "lead",
			"zones": [
				[(GEN_FINE_TUNE, 10), (GEN_RELEASE_VOL_ENV, -2400)],
				[(GEN_KEY_RANGE, (0, 63)), (GEN_SAMPLE_MODES, 1), (GEN_COARSE_TUNE, -1), (GEN_SAMPLE_ID, 0)],
				[(GEN_KEY_RANGE, (64, 127)), (GEN_OVERRIDING_ROOT_KEY, 70), (GEN_SAMPLE_MODES, 1), (GEN_SAMPLE_ID, 2)],
			],
		},
		{
			"name": "pad",
			"zones": [
				[(GEN_PAN, -500), (GEN_SAMPLE_MODES, 1), (GEN_SAMPLE_ID, 3)],
				[(GEN_PAN, 500), (GEN_SAMPLE_MODES, 1), (GEN_SAMPLE_ID, 4)],
			],
		},
		{
			"name": "noise",
			"zones": [
				[(GEN_VEL_RANGE, (0, 63)), (GEN_INITIAL_ATTENUATION, 60), (GEN_SAMPLE_MODES, 0), (GEN_SAMPLE_ID, 1)],
				[(GEN_VEL_RANGE, (64, 127)), (GEN_SAMPLE_MODES, 1), (GEN_SAMPLE_ID, 0)],
			],
		},
		{
			"name": "drums",
			"zones": [
				[(GEN_KEY_RANGE, (36, 36)), (GEN_OVERRIDING_ROOT_KEY, 36), (GEN_SAMPLE_MODES, 0), (GEN_SAMPLE_ID, 5)],
				[(GEN_KEY_RANGE, (38, 38)), (GEN_OVERRIDING_ROOT_KEY, 50), (GEN_COARSE_TUNE, 2), (GEN_SAMPLE_MODES, 0), (GEN_SAMPLE_ID, 1)],
			],
		},
		{
			"name": "unused",
			"zones": [
				[(GEN_SAMPLE_MODES, 0), (GEN_SAMPLE_ID, 6)],
			],
		},
		{
			# #208: a release of 2 s, the sine looped so it sounds through it.
			"name": "bell",
			"zones": [
				[(GEN_RELEASE_VOL_ENV, BELL_RELEASE), (GEN_SAMPLE_MODES, 1), (GEN_SAMPLE_ID, 0)],
			],
		},
	]

	presets = [
		{
			"name": "Lead", "preset": 0, "bank": 0,
			"zones": [[(GEN_FINE_TUNE, -5), (GEN_INSTRUMENT, 0)]],
		},
		{
			"name": "Pad", "preset": 1, "bank": 0,
			"zones": [[(GEN_INSTRUMENT, 1)]],
		},
		{
			"name": "Noise", "preset": 5, "bank": 0,
			"zones": [[(GEN_KEY_RANGE, (40, 90)), (GEN_INSTRUMENT, 2)]],
		},
		{
			"name": "Drums", "preset": 0, "bank": 128,
			"zones": [[(GEN_INSTRUMENT, 3)]],
		},
		{
			"name": "Unused", "preset": 7, "bank": 0,
			"zones": [[(GEN_INSTRUMENT, 4)]],
		},
		{
			"name": "Bell", "preset": BELL_PROGRAM, "bank": 0,
			"zones": [[(GEN_INSTRUMENT, 5)]],
		},
	]

	return samples, instruments, presets


# ---------------------------------------------------------------------------
# Constants
# ---------------------------------------------------------------------------

SONG_PPQ = 480  # pulses per quarter note for the test song

# Tempo values (microseconds per quarter note)
TEMPO_500000 = 500000  # initial tempo
TEMPO_400000 = 400000  # tempo change at tick 3840
TEMPO_600000 = 600000  # tempo change at tick 7680

# Track 1 controller values
VEL_FULL = 100    # controller 7 = 100 at tick 0
VEL_HALF = 60     # controller 7 = 60 at tick 5760

# Track 2 chord velocity
CHORD_VEL = 70

# Track 4 drum velocities
DRUM_VEL = 100    # kick and snare
DRUM_VEL_42 = 80  # key 42 (no zone)

# Note-off velocity for non-track-2 note-offs (standard SMF)
NOTE_OFF_VEL = 64

# Track 2 running-status restart tick (controller event)
TRACK2_CTRL_TICK = 3840

# Track 5 (#203): what changes a sounding note. The controllers (MIDI 1.0): RPN select, data entry, sustain,
# expression and pan; RPN 0 is the bend's range, 127 127 the RPN null.
CC_DATA_ENTRY_MSB = 6
CC_DATA_ENTRY_LSB = 38
CC_EXPRESSION = 11
CC_PAN = 10
CC_SUSTAIN = 64
CC_RPN_LSB = 100
CC_RPN_MSB = 101
RPN_NULL = 127
BEND_RANGE = 7        # semitones: not General MIDI's 2, so a reader that ignores RPN 0 bends wrong
BEND_CENTRE = 8192
PEDAL_DOWN = 127
PEDAL_UP = 0
# (key, velocity, on tick, off tick as written)
CHANGE_NOTES = [
	(60, 100, 480, 2400),     # bent up to the top, to the bottom and back while it sounds
	(64, 100, 2880, 3360),    # keyed on after a bend: its key on carries it
	(67, 100, 3840, 4080),    # released under the pedal (down at 3840, up at 5280) ...
	(71, 100, 4080, 4320),    # ... and both bent at 4560 while it holds them
	(72, 100, 5760, 7680),    # faded out by expression, then moved right by pan with its TL at the top
	(69, 100, 7920, 8160),    # #208: the bell, bent and faded in its release (2 s, to about tick 9745)
]
# #208: the bell's program, after key 72's note-off; its own changes come after the bell's note-off, in its release.
BELL_PROGRAM_TICK = 7800
# (tick, 14-bit bend)
CHANGE_BENDS = [
	(960, BEND_CENTRE + 2048), (1440, 16383), (1920, 0), (2160, BEND_CENTRE),
	(2640, BEND_CENTRE + 4096), (3600, BEND_CENTRE),
	(4560, BEND_CENTRE - 2048), (5520, BEND_CENTRE),
	(8400, BEND_CENTRE + 4096), (8640, BEND_CENTRE - 4096),
]
# (tick, controller, value)
CHANGE_CONTROLS = [
	(3840, CC_SUSTAIN, PEDAL_DOWN), (5280, CC_SUSTAIN, PEDAL_UP),
	(6000, CC_EXPRESSION, 100), (6240, CC_EXPRESSION, 64), (6480, CC_EXPRESSION, 32), (6720, CC_EXPRESSION, 0),
	(6960, CC_PAN, 127),
	# #208: the expression back up while key 72 is in its release (the lead's, 0.25 s), so it reaches it there, and
	# before the bell; then the bell faded and moved back to the centre in its release.
	(7800, CC_EXPRESSION, 127),
	(8520, CC_EXPRESSION, 64), (8760, CC_EXPRESSION, 16), (8880, CC_PAN, 64),
]


# ---------------------------------------------------------------------------
# SMF writer
# ---------------------------------------------------------------------------

def vlq(n):
	"""Variable-length quantity encoding (SMF 1.0)."""
	out = [n & 0x7F]
	n >>= 7
	while n:
		out.insert(0, (n & 0x7F) | 0x80)
		n >>= 7
	return bytes(out)


def smf_bytes(tracks, ppq):
	"""
	Build a complete Standard MIDI File (format 1) as bytes.

	tracks: list of lists of (absolute_tick, event_bytes), sorted by tick.
	ppq:    pulses per quarter note.
	"""
	header = b"MThd" + struct.pack(">IHHH", 6, 1, len(tracks), ppq)
	for track in tracks:
		data = b""
		last = 0
		for tick, ev in track:
			data += vlq(tick - last) + ev
			last = tick
		data += vlq(0) + bytes([0xFF, 0x2F, 0x00])
		header += b"MTrk" + struct.pack(">I", len(data)) + data
	return header


# ---------------------------------------------------------------------------
# Test song
# ---------------------------------------------------------------------------

def _tempo_bytes(us):
	return bytes([0xFF, 0x51, 0x03, (us >> 16) & 0xFF, (us >> 8) & 0xFF, us & 0xFF])


def _sort_track(events, track2=False):
	"""
	Sort events by (tick, priority, order).
	Priority: 0 = meta/controller/program, 1 = note-off, 2 = note-on.
	For track 2, after sorting, apply running-status rules.
	"""
	tagged = []
	order = 0
	for tick, ev in events:
		b0 = ev[0]
		if b0 >= 0xF0:
			prio = 0
		elif 0xB0 <= b0 <= 0xBF or 0xC0 <= b0 <= 0xCF:
			prio = 0
		elif 0x80 <= b0 <= 0x8F:
			prio = 1
		else:
			prio = 2
		tagged.append((tick, prio, order, ev))
		order += 1

	tagged.sort(key=lambda x: (x[0], x[1], x[2]))

	if not track2:
		return [(t, ev) for t, p, o, ev in tagged]

	result = []
	prev_was_91 = False
	for tick, prio, order, ev in tagged:
		b0 = ev[0]
		if b0 == 0xC1:
			result.append((tick, ev))
			prev_was_91 = False
		elif b0 == 0xB1:
			result.append((tick, ev))
			prev_was_91 = False
		elif b0 == 0x91:
			if not prev_was_91:
				result.append((tick, ev))
			else:
				result.append((tick, bytes([ev[1], ev[2]])))
			prev_was_91 = True
		else:
			result.append((tick, ev))
	return result


def song_tracks():
	"""
	Return the six tracks of the test song as lists of (tick, bytes),
	sorted by tick with the priority/order rule described in the brief.
	"""
	tracks = []

	# ---- Track 0: conductor (meta only) ----
	t0 = []
	t0.append((0, bytes([0xFF, 0x03, 0x09]) + b"conductor"))
	t0.append((0, _tempo_bytes(TEMPO_500000)))
	t0.append((0, bytes([0xFF, 0x58, 0x04, 0x04, 0x02, 0x18, 0x08])))
	t0.append((3840, _tempo_bytes(TEMPO_400000)))
	t0.append((7680, _tempo_bytes(TEMPO_600000)))
	tracks.append(t0)

	# ---- Track 1: channel 0 ----
	t1 = []
	t1.append((0, bytes([0xC0, 0x00])))
	t1.append((0, bytes([0xB0, 0x07, VEL_FULL])))
	notes1 = [
		(60, 100, 0, 480), (64, 90, 480, 480), (67, 80, 960, 480),
		(72, 110, 1440, 960), (76, 70, 1920, 480), (55, 127, 2400, 240),
		(60, 64, 2880, 960), (84, 100, 3840, 480), (79, 50, 4320, 480),
		(72, 90, 4800, 960), (67, 100, 5760, 480), (64, 100, 6240, 480),
		(60, 100, 6720, 960), (62, 80, 7680, 480), (65, 80, 8160, 480),
		(69, 80, 8640, 960),
	]
	for key, vel, on, length in notes1:
		t1.append((on, bytes([0x90, key, vel])))
		t1.append((on + length, bytes([0x80, key, NOTE_OFF_VEL])))
	t1.append((5760, bytes([0xB0, 0x07, VEL_HALF])))
	tracks.append(_sort_track(t1, track2=False))

	# ---- Track 2: channel 1 (running status) ----
	t2 = []
	t2.append((0, bytes([0xC1, 0x01])))
	chords = [
		(0, (48, 52, 55)),
		(1920, (50, 53, 57)),
		(3840, (52, 55, 59)),
		(5760, (48, 52, 55)),
		(7680, (53, 57, 60)),
	]
	for on_tick, keys in chords:
		for key in keys:
			t2.append((on_tick, bytes([0x91, key, CHORD_VEL])))
			t2.append((on_tick + 1920, bytes([0x91, key, 0])))
	t2.append((TRACK2_CTRL_TICK, bytes([0xB1, 0x0A, 0x00])))
	tracks.append(_sort_track(t2, track2=True))

	# ---- Track 3: channel 2 ----
	t3 = []
	t3.append((0, bytes([0xC2, 0x05])))
	notes3 = [
		(50, 40, 0, 240), (60, 90, 480, 240), (70, 40, 960, 240),
		(95, 90, 1440, 240), (45, 100, 1920, 240), (88, 30, 2400, 240),
		(62, 100, 3360, 480), (62, 90, 3600, 480), (74, 60, 4320, 480),
	]
	for key, vel, on, length in notes3:
		t3.append((on, bytes([0x92, key, vel])))
		t3.append((on + length, bytes([0x82, key, NOTE_OFF_VEL])))
	t3.append((2880, bytes([0xC2, 0x00])))
	tracks.append(_sort_track(t3, track2=False))

	# ---- Track 4: channel 9 (drums) ----
	t4 = []
	t4.append((0, bytes([0xC9, 0x00])))
	tick = 0
	while tick <= 8640:
		t4.append((tick, bytes([0x99, 36, DRUM_VEL])))
		t4.append((tick + 120, bytes([0x89, 36, NOTE_OFF_VEL])))
		tick += 960
	tick = 480
	while tick <= 9120:
		t4.append((tick, bytes([0x99, 38, DRUM_VEL])))
		t4.append((tick + 120, bytes([0x89, 38, NOTE_OFF_VEL])))
		tick += 960
	for tick in (240, 720, 1200):
		t4.append((tick, bytes([0x99, 42, DRUM_VEL_42])))
		t4.append((tick + 120, bytes([0x89, 42, NOTE_OFF_VEL])))
	tracks.append(_sort_track(t4, track2=False))

	# ---- Track 5: channel 3, what changes a sounding note (#203) ----
	# The lead's instrument. RPN 0 sets the bend's range to BEND_RANGE semitones, then the RPN null; a note bent up
	# to the top, down to the bottom and back while it sounds; a bend before a note, which its key on carries; two
	# notes released under the sustain pedal and bent while it holds them, keyed off at its release; a note faded
	# out by expression, then moved right by pan while its TL stays; the bell (#208), bent, faded and moved in its
	# release, the expression brought back up in the release of the note before it.
	t5 = []
	t5.append((0, bytes([0xC3, 0x00])))
	t5.append((0, bytes([0xB3, CC_RPN_MSB, 0])))
	t5.append((0, bytes([0xB3, CC_RPN_LSB, 0])))
	t5.append((0, bytes([0xB3, CC_DATA_ENTRY_MSB, BEND_RANGE])))
	t5.append((0, bytes([0xB3, CC_DATA_ENTRY_LSB, 0])))
	t5.append((0, bytes([0xB3, CC_RPN_MSB, RPN_NULL])))
	t5.append((0, bytes([0xB3, CC_RPN_LSB, RPN_NULL])))
	for key, vel, on, off in CHANGE_NOTES:
		t5.append((on, bytes([0x93, key, vel])))
		t5.append((off, bytes([0x83, key, NOTE_OFF_VEL])))
	for tick, bend in CHANGE_BENDS:
		t5.append((tick, bytes([0xE3, bend & 0x7F, bend >> 7])))
	for tick, controller, value in CHANGE_CONTROLS:
		t5.append((tick, bytes([0xB3, controller, value])))
	t5.append((BELL_PROGRAM_TICK, bytes([0xC3, BELL_PROGRAM])))
	tracks.append(_sort_track(t5, track2=False))

	return tracks


def song_notes():
	"""
	Return every note in the test song as a list of dicts with keys:
	track, channel, key, velocity, on_tick, off_tick.
	Sorted by (on_tick, track, channel, key).
	"""
	notes = []

	for key, vel, on, length in [
		(60, 100, 0, 480), (64, 90, 480, 480), (67, 80, 960, 480),
		(72, 110, 1440, 960), (76, 70, 1920, 480), (55, 127, 2400, 240),
		(60, 64, 2880, 960), (84, 100, 3840, 480), (79, 50, 4320, 480),
		(72, 90, 4800, 960), (67, 100, 5760, 480), (64, 100, 6240, 480),
		(60, 100, 6720, 960), (62, 80, 7680, 480), (65, 80, 8160, 480),
		(69, 80, 8640, 960),
	]:
		notes.append({"track": 1, "channel": 0, "key": key,
					  "velocity": vel, "on_tick": on, "off_tick": on + length})

	for on_tick, keys in [
		(0, (48, 52, 55)), (1920, (50, 53, 57)), (3840, (52, 55, 59)),
		(5760, (48, 52, 55)), (7680, (53, 57, 60)),
	]:
		for key in keys:
			notes.append({"track": 2, "channel": 1, "key": key,
						  "velocity": CHORD_VEL, "on_tick": on_tick,
						  "off_tick": on_tick + 1920})

	for key, vel, on, length in [
		(50, 40, 0, 240), (60, 90, 480, 240), (70, 40, 960, 240),
		(95, 90, 1440, 240), (45, 100, 1920, 240), (88, 30, 2400, 240),
		(62, 100, 3360, 480), (62, 90, 3600, 480), (74, 60, 4320, 480),
	]:
		notes.append({"track": 3, "channel": 2, "key": key,
					  "velocity": vel, "on_tick": on, "off_tick": on + length})

	tick = 0
	while tick <= 8640:
		notes.append({"track": 4, "channel": 9, "key": 36,
					  "velocity": DRUM_VEL, "on_tick": tick,
					  "off_tick": tick + 120})
		tick += 960
	tick = 480
	while tick <= 9120:
		notes.append({"track": 4, "channel": 9, "key": 38,
					  "velocity": DRUM_VEL, "on_tick": tick,
					  "off_tick": tick + 120})
		tick += 960
	for tick in (240, 720, 1200):
		notes.append({"track": 4, "channel": 9, "key": 42,
					  "velocity": DRUM_VEL_42, "on_tick": tick,
					  "off_tick": tick + 120})

	# Track 5's notes with their note-offs as written (the pedal's release is song_reference.py's, #203).
	for key, vel, on, off in CHANGE_NOTES:
		notes.append({"track": 5, "channel": 3, "key": key, "velocity": vel, "on_tick": on, "off_tick": off})

	notes.sort(key=lambda n: (n["on_tick"], n["track"], n["channel"], n["key"]))
	return notes


def main():
	out = sys.argv[1] if len(sys.argv) > 1 else os.path.dirname(os.path.abspath(__file__))
	with open(os.path.join(out, "song.mid"), "wb") as f:
		f.write(smf_bytes(song_tracks(), SONG_PPQ))
	with open(os.path.join(out, "song.sf2"), "wb") as f:
		f.write(sf2_bytes(*song_soundfont()))


if __name__ == "__main__":
	main()
