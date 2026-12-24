"""
Name:         make_module.py
Description:  Writes tracker modules of known content (#707): a MOD, an XM, an S3M or an IT file from the samples,
              instruments, orders and cells given in Python, and the modules the tracker test plays: song.xm, song.it
              and moved.xm, song.xm with one note a row late. Every module the SDK's tests use comes from here: no music of anyone else's is in the
              repository.
Version:      0.1.0
Created:      24-12-2026
Modified:     24-12-2026
Author:       Sebastian Toyos

Usage: python3 make_module.py [<out folder>]    (default: this script's folder)

Deterministic: the files it writes are the committed ones byte for byte. The other scripts import mod_bytes, xm_bytes,
s3m_bytes, it_bytes (the tool's tests write a module for each effect with them) and song_xm, song_it, BANDS, MOVED. Written from the
formats' descriptions: ProTracker's MOD layout, Scream Tracker 3's TECH.DOC, FastTracker 2's "The XM module format"
1.04 and Impulse Tracker's ITTECH.TXT.

A cell is a dict: note (0 to 119, 60 plays a sample at its own rate; or "off", "cut", "fade"), ins (from 1), vol (the
volume column's byte, as the format has it), fx (the format's own: "0" to "9", "A" on, a letter in S3M and IT) and par.
A pattern is a list of rows, each a dict from the channel to its cell.
"""

import math
import os
import struct
import sys

NOTE_MIDDLE = 60

# ProTracker's periods of notes 48 to 83, its three octaves.
MOD_PERIODS = (856, 808, 762, 720, 678, 640, 604, 570, 538, 508, 480, 453,
	428, 404, 381, 360, 339, 320, 302, 285, 269, 254, 240, 226,
	214, 202, 190, 180, 170, 160, 151, 143, 135, 127, 120, 113)
MOD_FIRST = 48
MOD_SAMPLES = 31


def _name(text, size):
	return text.encode("ascii")[:size].ljust(size, b"\0")


def _digit(fx):
	"""A MOD's or an XM's effect as its number: 0 to 9, then A on."""
	return int(fx, 36)


def _letter(fx):
	"""An S3M's or an IT's effect as its number: A is 1."""
	return ord(fx) - ord("@")


def _low8(data):
	"""The points as signed bytes."""
	return struct.pack("<%db" % len(data), *data)


def _low16(data):
	return struct.pack("<%dh" % len(data), *data)


def mod_bytes(samples, patterns, orders, channels=4, restart=127, tag=None):
	"""A MOD. A sample: name, data (8 bits), volume, finetune, loop (start, end) in points, all even."""
	out = bytearray(_name("janus", 20))
	for i in range(MOD_SAMPLES):
		s = samples[i] if i < len(samples) else {}
		data = s.get("data", [])
		a, b = s.get("loop") or (0, 2)
		out += _name(s.get("name", ""), 22) + struct.pack(">HBBHH", len(data) // 2, s.get("finetune", 0) & 15,
			s.get("volume", 64 if data else 0), a // 2, (b - a) // 2)
	out += bytes([len(orders), restart]) + bytes(orders) + bytes(128 - len(orders))
	out += tag or (b"M.K." if channels == 4 else b"%dCHN" % channels)
	for pattern in patterns:
		for r in range(64):
			row = pattern[r] if r < len(pattern) else {}
			for c in range(channels):
				cell = row.get(c, {})
				note = cell.get("note")
				period = cell.get("period", MOD_PERIODS[note - MOD_FIRST] if note is not None else 0)
				ins = cell.get("ins", 0)
				fx = _digit(cell.get("fx", "0"))
				out += bytes([(ins & 0xF0) | period >> 8, period & 0xFF, (ins & 15) << 4 | fx, cell.get("par", 0)])
	for s in samples:
		out += _low8(s["data"])
	return bytes(out)


def _xm_note(note):
	if note is None:
		return 0
	return 97 if note == "off" else note - 11


def _xm_envelope(env):
	"""The points' 48 bytes, their count, the marks and the flags."""
	if not env:
		return bytes(48), 0, bytes(3), 0
	points = b"".join(struct.pack("<HH", t, v) for t, v in env["points"])
	flags = 1 | (2 if "sustain" in env else 0) | (4 if "loop" in env else 0)
	a, b = env.get("loop", (0, 0))
	return points.ljust(48, b"\0"), len(env["points"]), bytes([env.get("sustain", 0), a, b]), flags


def xm_bytes(instruments, patterns, orders, channels=4, speed=6, tempo=125, linear=True, restart=0):
	"""An XM. An instrument: name, samples, and it may have map (96 sample numbers from note 12 on), volume_env,
	pan_env (points of (tick, value 0 to 64), sustain, loop), fadeout and vibrato (type, sweep, depth, rate). A sample:
	data, bits, volume, loop (start, end), pingpong, pan (0 to 255), relative, finetune."""
	# The tracker's name, and the title filled with spaces, say whose rules it is played by: libopenmpt keeps FastTracker
	# 2's for a file FastTracker 2 would write, and gives another's a different pan law, tremor and arpeggio (measured).
	out = bytearray(b"Extended Module: " + b"janus".ljust(20) + b"\x1a" + b"FastTracker v2.00   ")
	out += struct.pack("<HIHHHHHHHH", 0x0104, 20 + 256, len(orders), restart, channels, len(patterns),
		len(instruments), 1 if linear else 0, speed, tempo)
	out += bytes(orders) + bytes(256 - len(orders))
	for pattern in patterns:
		packed = bytearray()
		for row in pattern:
			for c in range(channels):
				cell = row.get(c, {})
				v = (_xm_note(cell.get("note")), cell.get("ins", 0), cell.get("vol", 0), _digit(cell.get("fx", "0")),
					cell.get("par", 0))
				packed.append(0x80 | sum(1 << i for i in range(5) if v[i]))
				packed += bytes(x for x in v if x)
		out += struct.pack("<IBHH", 9, 0, len(pattern), len(packed)) + packed
	for ins in instruments:
		samples = ins["samples"]
		vol_points, vol_n, vol_marks, vol_flags = _xm_envelope(ins.get("volume_env"))
		pan_points, pan_n, pan_marks, pan_flags = _xm_envelope(ins.get("pan_env"))
		head = _name(ins.get("name", ""), 22) + b"\0" + struct.pack("<H", len(samples))
		head += struct.pack("<I", 40) + bytes(ins.get("map", [0] * 96)) + vol_points + pan_points
		head += bytes([vol_n, pan_n]) + vol_marks + pan_marks + bytes([vol_flags, pan_flags])
		head += bytes(ins.get("vibrato", (0, 0, 0, 0))) + struct.pack("<H", ins.get("fadeout", 0)) + bytes(22)
		out += struct.pack("<I", len(head) + 4) + head
		bodies = b""
		for s in samples:
			width = s.get("bits", 8) // 8
			a, b = s.get("loop") or (0, 0)
			kind = (2 if s.get("pingpong") else 1) if s.get("loop") else 0
			out += struct.pack("<IIIBbBBbB", len(s["data"]) * width, a * width, (b - a) * width, s.get("volume", 64),
				s.get("finetune", 0), kind | (0x10 if width == 2 else 0), s.get("pan", 128), s.get("relative", 0), 0)
			out += _name(s.get("name", ""), 22)
			mask = (1 << (8 * width)) - 1
			before = 0
			deltas = []
			for x in s["data"]:
				deltas.append((x - before) & mask)
				before = x
			bodies += struct.pack("<%d%s" % (len(deltas), "H" if width == 2 else "B"), *deltas)
		out += bodies
	return bytes(out)


def _align(out, to=16):
	out += bytes(-len(out) % to)


def s3m_bytes(samples, patterns, orders, channels=4, speed=6, tempo=125, pans=None, flags=0, global_volume=64,
		master=0xB0, tracker=0x1320):
	"""An S3M. A sample: name, data, bits, volume, rate, loop (start, end), type (2: an AdLib voice). pans: 0 to 15 a
	channel; without them, Scream Tracker's own places."""
	orders = list(orders) + ([255] if len(orders) % 2 else [])
	out = bytearray(_name("janus", 28) + b"\x1a\x10\0\0")
	out += struct.pack("<HHHHHH", len(orders), len(samples), len(patterns), flags, tracker, 2) + b"SCRM"
	# 16 clicks' removal and each sample's place in the card, as Scream Tracker 3 writes them: libopenmpt keeps its rules
	# for its files only (measured).
	out += bytes([global_volume, speed, tempo, master, 16, 252 if pans else 0]) + bytes(10)
	out += bytes((c // 2) + (8 if c % 2 else 0) if c < channels else 255 for c in range(32))
	out += bytes(orders)
	table = len(out)
	out += bytes(2 * (len(samples) + len(patterns)))
	if pans:
		out += bytes(0x20 | pans[c] if c < channels else 0 for c in range(32))
	_align(out)
	where = []
	bodies = []
	for s in samples:
		where.append(len(out) // 16)
		a, b = s.get("loop") or (0, 0)
		bits = s.get("bits", 8)
		bodies.append((len(out), s))
		out += bytes([s.get("type", 1)]) + _name("", 12) + bytes(3)
		out += struct.pack("<IIIBBBBI", len(s["data"]), a, b, s.get("volume", 64), 0, s.get("pack", 0),
			(1 if s.get("loop") else 0) | (4 if bits == 16 else 0), s.get("rate", 8363)) + bytes(4) + struct.pack("<H", 32 * len(bodies)) + bytes(6)
		out += _name(s.get("name", ""), 28) + b"SCRS"
		_align(out)
	for pattern in patterns:
		where.append(len(out) // 16)
		packed = bytearray()
		for r in range(64):
			for c, cell in sorted((pattern[r] if r < len(pattern) else {}).items()):
				what = c
				body = b""
				note = cell.get("note")
				if note is not None or "ins" in cell:
					what |= 0x20
					byte = 255 if note is None else (254 if note == "cut" else (note // 12 - 1) << 4 | note % 12)
					body += bytes([byte, cell.get("ins", 0)])
				if "vol" in cell:
					what |= 0x40
					body += bytes([cell["vol"]])
				if "fx" in cell:
					what |= 0x80
					body += bytes([_letter(cell["fx"]), cell.get("par", 0)])
				packed += bytes([what]) + body
			packed.append(0)
		out += struct.pack("<H", len(packed) + 2) + packed
		_align(out)
	for at, s in bodies:
		para = len(out) // 16
		out[at + 0x0D] = para >> 16
		struct.pack_into("<H", out, at + 0x0E, para & 0xFFFF)
		# Unsigned points, as Scream Tracker 3.2 saves them.
		out += bytes(x + 128 for x in s["data"]) if s.get("bits", 8) == 8 else struct.pack("<%dH" % len(s["data"]),
			*(x + 32768 for x in s["data"]))
		_align(out)
	struct.pack_into("<%dH" % len(where), out, table, *where)
	return bytes(out)


class _BitWriter:
	def __init__(self):
		self.value = 0
		self.count = 0

	def put(self, value, bits):
		self.value |= (value & ((1 << bits) - 1)) << self.count
		self.count += bits

	def data(self):
		return self.value.to_bytes((self.count + 7) // 8, "little")


def it_pack(data, bits, twice):
	"""Points as Impulse Tracker compresses them (2.14; twice, 2.15's difference of the differences): each value in the
	narrowest width that holds it, so every way of changing the width is written."""
	full = bits + 1
	codes = 16 if bits == 16 else 8
	block = 0x4000 if bits == 16 else 0x8000
	out = b""
	wrap = lambda x: (x + (1 << (bits - 1))) % (1 << bits) - (1 << (bits - 1))

	def fits(d, width):
		"""Whether a width holds the value and it isn't one of its changes of width."""
		if width == full:
			return True
		if not -(1 << (width - 1)) <= d < 1 << (width - 1):
			return False
		v = d & ((1 << width) - 1)
		if width < 7:
			return v != 1 << (width - 1)
		border = (((1 << bits) - 1) >> (full - width)) - codes // 2
		return not border < v <= border + codes

	for start in range(0, len(data), block):
		w = _BitWriter()
		width = full
		before = before2 = 0
		for x in data[start:start + block]:
			d = wrap(x - before)
			before = x
			if twice:
				d, before2 = wrap(d - before2), d
			want = next(k for k in range(1, full + 1) if fits(d, k))
			if want != width:
				if width == full:
					w.put(1 << bits | want - 1, full)
				else:
					code = want if want < width else want - 1
					if width < 7:
						w.put(1 << (width - 1), width)
						w.put(code - 1, 4 if bits == 16 else 3)
					else:
						w.put((((1 << bits) - 1) >> (full - width)) - codes // 2 + code, width)
				width = want
			w.put(d if width < full else d & ((1 << bits) - 1), width)
		body = w.data()
		out += struct.pack("<H", len(body)) + body
	return out


def _it_envelope(env, filter_=False):
	if not env:
		return bytes(82)
	a, b = env.get("loop", (0, 0))
	c, d = env.get("sustain", (0, 0))
	flags = 1 | (2 if "loop" in env else 0) | (4 if "sustain" in env else 0) | (8 if env.get("carry") else 0)
	points = b"".join(struct.pack("<bH", v, t) for t, v in env["points"])
	return bytes([flags | (0x80 if filter_ else 0), len(env["points"]), a, b, c, d]) + points.ljust(76, b"\0")


def it_bytes(samples, patterns, orders, instruments=None, channels=4, speed=6, tempo=125, linear=True, old_effects=False,
		compatible=False, global_volume=128, pans=None, volumes=None):
	"""An IT. A sample: name, data, bits, volume, global_volume, rate, loop (start, end), pingpong, sustain_loop, pan
	(0 to 64), vibrato (speed, depth, rate, type), packed (1: 2.14's compression, 2: 2.15's). An instrument: name, sample
	(or map, 120 pairs of note and sample), nna, dct, dca, fadeout, volume, pan, pps, ppc, volume_env, pan_env, pitch_env,
	filter, cutoff, random. pans: 0 to 64 a channel."""
	orders = list(orders) + [255]
	flags = 1 | (4 if instruments else 0) | (8 if linear else 0) | (16 if old_effects else 0) | (32 if compatible else 0)
	instruments = instruments or []
	out = bytearray(b"IMPM" + _name("janus", 26) + b"\x04\x10")
	out += struct.pack("<HHHHHHHH", len(orders), len(instruments), len(samples), len(patterns), 0x0214, 0x0214, flags, 0)
	out += bytes([global_volume, 48, speed, tempo, 128, 0]) + bytes(10)
	out += bytes((pans[c] if pans else 32) if c < channels else 32 | 0x80 for c in range(64))
	out += bytes((volumes[c] if volumes else 64) if c < channels else 64 for c in range(64))
	out += bytes(orders)
	table = len(out)
	out += bytes(4 * (len(instruments) + len(samples) + len(patterns)))
	where = []
	for ins in instruments:
		where.append(len(out))
		notes = ins.get("map") or [(n, ins["sample"]) for n in range(120)]
		out += b"IMPI" + bytes(13) + bytes([ins.get("nna", 0), ins.get("dct", 0), ins.get("dca", 0)])
		out += struct.pack("<HbBBBBBHBB", ins.get("fadeout", 0), ins.get("pps", 0), ins.get("ppc", 60), ins.get("volume", 128),
			ins.get("pan", 32 | 0x80), ins.get("random", 0), 0, 0x0214, 1, 0)
		out += _name(ins.get("name", ""), 26) + bytes([ins.get("cutoff", 0), 0, 0, 0]) + bytes(2)
		out += b"".join(bytes(pair) for pair in notes)
		out += _it_envelope(ins.get("volume_env")) + _it_envelope(ins.get("pan_env"))
		out += _it_envelope(ins.get("pitch_env"), ins.get("filter", False)) + bytes(4)
	bodies = []
	for s in samples:
		where.append(len(out))
		a, b = s.get("loop") or (0, 0)
		bits = s.get("bits", 16)
		set_ = 1 | (2 if bits == 16 else 0) | (8 if s.get("packed") else 0) | (0x10 if s.get("loop") else 0)
		set_ |= (0x40 if s.get("pingpong") else 0) | (0x20 if s.get("sustain_loop") else 0)
		out += b"IMPS" + bytes(13) + bytes([s.get("global_volume", 64), set_, s.get("volume", 64)]) + _name(s.get("name", ""), 26)
		out += bytes([1 | (4 if s.get("packed") == 2 else 0), s["pan"] | 0x80 if "pan" in s else 32])
		out += struct.pack("<IIIIII", len(s["data"]), a, b, s.get("rate", 8363), *(s.get("sustain_loop") or (0, 0)))
		bodies.append((len(out), s, bits))
		out += bytes(4) + bytes(s.get("vibrato", (0, 0, 0, 0)))
	for pattern in patterns:
		where.append(len(out))
		packed = bytearray()
		for row in pattern:
			for c, cell in sorted(row.items()):
				mask = 0
				body = b""
				if "note" in cell:
					mask |= 1
					body += bytes([{"off": 255, "cut": 254, "fade": 246}.get(cell["note"], cell["note"])])
				if "ins" in cell:
					mask |= 2
					body += bytes([cell["ins"]])
				if "vol" in cell:
					mask |= 4
					body += bytes([cell["vol"]])
				if "fx" in cell:
					mask |= 8
					body += bytes([_letter(cell["fx"]), cell.get("par", 0)])
				packed += bytes([0x80 | c + 1, mask]) + body
			packed.append(0)
		out += struct.pack("<HH", len(packed), len(pattern)) + bytes(4) + packed
	for at, s, bits in bodies:
		struct.pack_into("<I", out, at, len(out))
		if s.get("packed"):
			out += it_pack(s["data"], bits, s["packed"] == 2)
		else:
			out += _low16(s["data"]) if bits == 16 else _low8(s["data"])
	struct.pack_into("<%dI" % len(where), out, table, *where)
	return bytes(out)


def sine(points, turns=1, full=30000):
	"""turns turns of a sine in that many points."""
	return [round(full * math.sin(2 * math.pi * turns * i / points)) for i in range(points)]


def rows(count, cells):
	"""A pattern of count rows from {(row, channel): cell}."""
	out = [{} for _ in range(count)]
	for (r, c), cell in cells.items():
		out[r][c] = cell
	return out


# The two songs' four channels sound a sine each, in a band of its own (Hz), so that a recording of the whole song says
# what each of them plays. At least 32 points a turn: the SCSP goes between two points in a line, and what that adds is
# 60 dB under the tone, away from the other bands. The low ones have more points, so that every note steps a point or more
# a sample (OCT 0 and up): under it the native drops the low bits of FNS from the step it adds (chevoz's _decodeSlot), and
# //? the manual doesn't say whether the chip does (ST-077-R2 p. 73 gives the pitch with all of them).
BANDS = ((350, 700), (1150, 2000), (2250, 3900), (4500, 7300))
TURN = 32

# The note moved.xm plays a row late: song.xm's (order, row, channel) where it was.
MOVED = (1, 9, 1)


def _cells(text):
	"""{(row, channel): cell} from lines "row channel note ins vol effect", "." for what a cell doesn't have; the volume
	and the effect's value in hexadecimal."""
	out = {}
	for line in text.strip().splitlines():
		row, channel, note, ins, vol, fx = line.split()
		cell = {}
		if note != ".":
			cell["note"] = int(note) if note.isdigit() else note
		if ins != ".":
			cell["ins"] = int(ins)
		if vol != ".":
			cell["vol"] = int(vol, 16)
		if fx != ".":
			cell["fx"], cell["par"] = fx[0], int(fx[1:], 16)
		assert (int(row), int(channel)) not in out, line
		out[int(row), int(channel)] = cell
	return out


# A row lasts 6 ticks of 20 ms. The first channel rests before each of its notes: two notes of its band are too near for
# a short stretch of sound to tell where one ends.
_XM = (_cells("""
	0  0  72  1  .   .
	0  1  88  2  .   .
	0  2  90  3  .   .
	0  3  90  4  .   810
	2  1  .   .  .   437
	3  0  off .  .   .
	3  1  .   .  .   400
	4  0  67  1  .   .
	4  1  91  2  .   .
	4  2  .   .  .   034
	4  3  86  4  .   8F0
	5  2  .   .  .   034
	6  1  .   .  .   108
	7  0  .   .  .   C00
	7  1  .   .  .   208
	8  0  75  1  30  .
	8  1  87  2  .   .
	8  2  86  3  .   .
	8  3  91  4  .   A08
	9  3  .   .  .   A80
	10 0  .   .  .   A04
	10 1  91  .  .   318
	10 2  .   .  .   747
	11 1  .   .  .   300
	11 2  .   .  .   700
	12 0  off .  .   .
	12 1  .   .  .   303
	12 2  90  3  .   EC4
	12 3  87  4  .   .
	13 0  70  1  .   ED3
	14 1  88  2  .   .
	14 2  87  3  28  .
	15 0  .   .  .   EC0
	15 3  .   .  .   E93
"""), _cells("""
	0  0  72  1  .   F04
	0  1  91  2  .   .
	0  2  86  3  .   .
	0  3  88  4  .   820
	2  1  .   .  .   521
	3  0  off .  .   .
	4  0  69  1  .   F90
	4  1  87  2  .   .
	4  2  90  3  C0  .
	4  3  92  4  CF  .
	6  2  .   .  .   G20
	7  0  off .  .   .
	8  0  74  1  .   G40
	8  2  86  3  .   .
	8  3  88  4  .   .
	9  1  91  2  .   .
	10 2  .   .  .   H04
	11 0  .   .  .   C00
	12 0  67  1  .   G40
	12 1  88  2  .   .
	12 3  91  4  .   .
	13 1  .   .  .   E17
	14 0  off .  .   F06
	14 1  .   .  .   E25
	15 2  90  3  .   .
"""))
_XM_ORDERS = (0, 1)


def song_xm(moved=False):
	"""song.xm: linear slides, 8- and 16-bit samples and an envelope. moved: with one note a row
	late, the comparison's control."""
	patterns = [dict(p) for p in _XM]
	if moved:
		order, row, channel = MOVED
		cells = patterns[_XM_ORDERS[order]]
		cells[row + 1, channel] = cells.pop((row, channel))
	full = [0, TURN * 4]
	low = {"data": sine(TURN * 4, 1, 120), "bits": 8, "loop": full, "relative": 24}
	plain = {"data": sine(TURN * 4, 2, 28000), "bits": 16, "loop": full, "relative": 12}
	mid = {"data": sine(TURN * 4, 4, 28000), "bits": 16, "loop": full, "relative": 12, "volume": 48}
	high = {"data": sine(TURN * 4, 4, 120), "bits": 8, "loop": full, "relative": 24, "volume": 48}
	fall = {"points": [(0, 64), (12, 48), (40, 40), (60, 40)]}
	return xm_bytes([{"name": "low", "samples": [low]}, {"name": "plain", "samples": [plain]},
		{"name": "envelope", "samples": [mid], "volume_env": fall}, {"name": "high", "samples": [high]}],
		[rows(16, p) for p in patterns], _XM_ORDERS)


# The IT's volume column: 0 to 64 the volume, 128 to 192 the place. Its last row goes back to order 1.
_IT = (_cells("""
	0  0  72  1  .   .
	0  1  88  2  .   .
	0  2  86  3  .   .
	0  3  90  4  88  .
	2  1  .   .  .   H46
	3  0  cut .  .   .
	3  1  .   .  .   H00
	4  0  67  1  .   .
	4  1  91  2  .   .
	4  2  90  3  .   .
	4  3  86  4  B8  .
	6  1  .   .  .   F10
	6  3  .   .  .   D04
	7  0  off .  .   .
	7  1  .   .  .   E10
	7  3  .   .  .   D40
	8  0  75  1  28  .
	8  1  87  2  .   .
	8  2  86  3  .   .
	8  3  91  4  A0  .
	10 1  91  .  .   G18
	10 3  .   .  .   J05
	11 0  cut .  .   .
	11 1  .   .  .   G00
	12 0  70  1  .   .
	12 1  .   .  .   G00
	12 2  91  3  .   .
	12 3  87  4  .   .
	14 0  cut .  .   .
	14 1  88  2  .   SD3
"""), _cells("""
	0  0  74  1  .   .
	0  1  91  2  .   .
	0  2  86  3  .   .
	0  3  88  4  90  .
	2  0  cut .  .   A04
	2  1  .   .  .   K02
	3  1  .   .  .   K00
	4  0  69  1  .   T90
	4  1  87  2  .   .
	4  2  90  3  .   .
	4  3  92  4  B0  .
	5  3  .   .  .   R86
	6  3  .   .  .   R00
	7  0  cut .  .   .
	7  1  .   .  .   V60
	8  0  72  1  .   V80
	8  1  91  2  .   .
	8  2  86  3  30  .
	8  3  88  4  A0  P04
	9  3  .   .  .   P00
	10 1  .   .  .   FE4
	10 2  .   .  .   S73
	11 0  cut .  .   .
	12 0  67  1  .   A06
	12 1  87  2  .   .
	12 2  90  3  .   .
	12 3  91  4  .   .
	14 0  cut .  .   .
	14 1  94  2  .   .
	15 0  .   .  .   B01
	15 3  .   .  .   SC3
"""))


def song_it():
	"""song.it: instruments with envelopes, new note actions that leave the old note fading, compressed samples, and an
	end that goes back to its second order at another tempo than it came to it with."""
	full = (0, TURN * 4)
	low = {"name": "low", "data": sine(TURN * 4, 1, 28000), "bits": 16, "loop": full, "rate": 8363 * 4, "packed": 1}
	mid = {"name": "vibrato", "data": sine(TURN * 4, 2, 28000), "bits": 16, "loop": full, "rate": 8363 * 2,
		"vibrato": (12, 6, 40, 0)}
	pad = {"name": "pad", "data": sine(TURN * 4, 4, 120), "bits": 8, "loop": full, "rate": 8363 * 2, "global_volume": 48,
		"packed": 2}
	high = {"name": "high", "data": sine(TURN * 4, 4, 28000), "bits": 16, "loop": full, "rate": 8363 * 4, "global_volume": 48}
	fall = {"points": [(0, 64), (8, 52), (30, 40)]}
	return it_bytes([low, mid, pad, high], [rows(16, p) for p in _IT], (0, 1), [
		{"name": "low", "sample": 1}, {"name": "vibrato", "sample": 2},
		{"name": "pad", "sample": 3, "nna": 3, "fadeout": 64, "volume_env": fall}, {"name": "high", "sample": 4, "volume": 112}])


def main():
	folder = sys.argv[1] if len(sys.argv) > 1 else os.path.dirname(os.path.abspath(__file__))
	for name, data in (("song.xm", song_xm()), ("song.it", song_it()), ("moved.xm", song_xm(moved=True))):
		with open(os.path.join(folder, name), "wb") as f:
			f.write(data)


if __name__ == "__main__":
	main()
