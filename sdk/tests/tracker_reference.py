"""
Name:         tracker_reference.py
Description:  What a tracker module sounds like, for the tests of satasset's modules (#707): libopenmpt's render of it,
              the tone and the level of a stretch of audio, and a song image (scsp/song.h) read back as what each of its
              slots sounds like at a time.
Version:      0.1.0
Created:      24-12-2026
Modified:     24-12-2026
Author:       Sebastian Toyos

The reference is libopenmpt's render, never satasset's output nor the driver's. The library isn't part of the SDK and
isn't asked of a machine: where it is installed (Ubuntu's libopenmpt0) the tests render with it, and elsewhere they read
the measurements of its render that the repository keeps, with the library's version in them.
"""

import ctypes
import ctypes.util
import math
import struct

RATE = 44100
# OPENMPT_MODULE_RENDER_VOLUMERAMPING_STRENGTH.
RAMPING = 4
# What it renders past a song's end: a tenth of a second, measured on songs of a known count of ticks.
TAIL = 4410

# scsp/song.h's layout.
H_VOICES, H_TRACKS, H_ZONES, H_EVENTS, H_SIZE, H_LENGTH = 0x04, 0x06, 0x08, 0x0C, 0x10, 0x14
ZONE_SIZE = 0x10
OP_KEY_ON, OP_KEY_OFF, OP_WAIT, OP_END, OP_PITCH, OP_LEVEL, OP_LOOP, OP_ONCE = 1, 2, 3, 4, 5, 6, 7, 8
OP_NAMES = {1: "on", 2: "off", 3: "wait", 4: "end", 5: "pitch", 6: "level", 7: "loop", 8: "once"}


def openmpt():
	"""The library, or None where there is none."""
	name = ctypes.util.find_library("openmpt")
	if not name:
		return None
	lib = ctypes.CDLL(name)
	lib.openmpt_get_string.restype = ctypes.c_char_p
	lib.openmpt_module_create_from_memory2.restype = ctypes.c_void_p
	lib.openmpt_module_create_from_memory2.argtypes = [ctypes.c_char_p, ctypes.c_size_t] + [ctypes.c_void_p] * 7
	lib.openmpt_module_read_float_stereo.restype = ctypes.c_size_t
	lib.openmpt_module_read_float_stereo.argtypes = [ctypes.c_void_p, ctypes.c_int32, ctypes.c_size_t,
		ctypes.c_void_p, ctypes.c_void_p]
	lib.openmpt_module_destroy.argtypes = [ctypes.c_void_p]
	lib.openmpt_module_set_render_param.argtypes = [ctypes.c_void_p, ctypes.c_int, ctypes.c_int32]
	lib.openmpt_module_set_repeat_count.argtypes = [ctypes.c_void_p, ctypes.c_int32]
	return lib


def openmpt_version(lib):
	return lib.openmpt_get_string(b"library_version").decode()


def render(lib, module, seconds=120.0, repeats=0):
	"""libopenmpt's render of a module's bytes at its defaults, played once and as many times more as repeats says: the
	left, the right and the length in samples."""
	handle = lib.openmpt_module_create_from_memory2(module, len(module), None, None, None, None, None, None, None)
	if not handle:
		raise ValueError("libopenmpt doesn't read the module")
	# No volume ramps: a level is what the tick says from its first sample on, as a slot's TL is.
	lib.openmpt_module_set_render_param(handle, RAMPING, 0)
	lib.openmpt_module_set_repeat_count(handle, repeats)
	left, right = [], []
	block = 4410
	a, b = (ctypes.c_float * block)(), (ctypes.c_float * block)()
	while len(left) < seconds * RATE:
		n = lib.openmpt_module_read_float_stereo(handle, RATE, block, a, b)
		if n == 0:
			break
		left += a[:n]
		right += b[:n]
	lib.openmpt_module_destroy(handle)
	return left, right, len(left) - TAIL


def tone(x):
	"""The frequency (Hz) and the amplitude of a stretch that is one sine, or (0, 0) for silence. A sine is the one
	signal whose neighbours add up to it times 2 cos w; what a longer step apart says is finer, and the short one says
	which of its answers it is."""
	n = len(x)
	power = sum(v * v for v in x) / n
	if power < 1e-9:
		return 0.0, 0.0
	w = None
	for lag in (1, 2, 4, 8, 16, 32):
		num = sum(x[i] * (x[i - lag] + x[i + lag]) for i in range(lag, n - lag))
		den = 2.0 * sum(v * v for v in x[lag:n - lag])
		c = max(-1.0, min(1.0, num / den)) if den else 1.0
		if w is None:
			w = math.acos(c)
			continue
		at = lag * w
		if abs(math.sin(at)) < 0.2:
			continue		# the cosine is flat there: it says nothing finer
		a = math.acos(c)
		turns = round((at - a) / (2 * math.pi)), round((at + a) / (2 * math.pi))
		w = min((a + 2 * math.pi * turns[0], -a + 2 * math.pi * turns[1]), key=lambda v: abs(v - at)) / lag
	return w * RATE / (2 * math.pi), amplitude(x, w * RATE / (2 * math.pi))


def amplitude(x, hz):
	"""The amplitude of a frequency in a stretch, by least squares."""
	w = 2 * math.pi * hz / RATE
	ss = cc = sc = xs = xc = 0.0
	for i, v in enumerate(x):
		s, c = math.sin(w * i), math.cos(w * i)
		ss += s * s
		cc += c * c
		sc += s * c
		xs += v * s
		xc += v * c
	det = ss * cc - sc * sc
	if abs(det) < 1e-12:
		return 0.0
	a, b = (xs * cc - xc * sc) / det, (xc * ss - xs * sc) / det
	return math.hypot(a, b)


def amplitudes(x, tones):
	"""The amplitudes of some frequencies that sound together in a stretch, by least squares over all of them."""
	waves = []
	for hz in tones:
		w = 2 * math.pi * hz / RATE
		waves += [[math.sin(w * i) for i in range(len(x))], [math.cos(w * i) for i in range(len(x))]]
	m = [[sum(p * q for p, q in zip(a, b)) for b in waves] + [sum(p * q for p, q in zip(a, x))] for a in waves]
	n = len(m)
	for i in range(n):
		k = max(range(i, n), key=lambda r: abs(m[r][i]))
		m[i], m[k] = m[k], m[i]
		for r in range(n):
			if r != i:
				f = m[r][i] / m[i][i]
				m[r] = [p - f * q for p, q in zip(m[r], m[i])]
	at = [m[i][n] / m[i][i] for i in range(n)]
	return [math.hypot(at[i], at[i + 1]) for i in range(0, n, 2)]


class Image:
	"""A song image: its zones, and its events with their times."""

	def __init__(self, data):
		self.data = data
		self.voices, self.tracks, zones, at, self.size, self.length = struct.unpack_from(">HHIIII", data, H_VOICES)
		self.zones = zones
		self.events = []
		self.loop = self.once = 0
		time = 0
		while True:
			delta, word = struct.unpack_from(">HH", data, at)
			time += delta
			op, track, voice = word >> 12, word >> 5 & 31, word & 31
			event = {"time": time, "op": OP_NAMES[op], "track": track, "voice": voice}
			if op == OP_KEY_ON:
				event["zone"], event["pitch"], event["level"] = struct.unpack_from(">HHH", data, at + 4)
				at += 10
			elif op in (OP_PITCH, OP_LEVEL):
				event[OP_NAMES[op]] = struct.unpack_from(">H", data, at + 4)[0]
				at += 6
			else:
				at += 4
			if op == OP_LOOP:
				self.loop = time
			if op == OP_ONCE:
				self.once = time
			if op != OP_WAIT:
				self.events.append(event)
			if op == OP_END:
				break

	def zone(self, i):
		sa, control, lsa, lea = struct.unpack_from(">IHHH", self.data, self.zones + i * ZONE_SIZE)
		return {"sa": sa, "bits": 8 if control >> 4 & 1 else 16, "loop": bool(control >> 5 & 3), "lsa": lsa, "lea": lea}

	def points(self, zone):
		n = zone["lea"] + 1
		if zone["bits"] == 8:
			return [v * 256 for v in struct.unpack_from(">%db" % n, self.data, zone["sa"])]
		return list(struct.unpack_from(">%dh" % n, self.data, zone["sa"]))


def step_of(pitch):
	"""The points an output sample a slot's $10 word steps (ST-077-R2 p. 73)."""
	octave = (pitch >> 11 & 15 ^ 8) - 8
	return 2.0 ** octave * (1024 + (pitch & 1023)) / 1024


def gains_of(level):
	"""The two sides' gains of a TL and DIPAN word (ST-077-R2 p. 72, 86)."""
	tl, pan = level >> 8, level & 31
	gain = 2.0 ** (-tl / 16) if tl < 255 else 0.0
	other = 0.0 if pan & 15 == 15 else gain * 10 ** (-3.0 * (pan & 15) / 20)
	return (gain, other) if pan & 16 else (other, gain)


class Slots:
	"""What each slot of an image sounds like as time goes by."""

	def __init__(self, image):
		self.image = image
		self.at = 0
		self.slots = {}
		self.points = {}
		self.time = 0

	def to(self, time):
		"""Takes every event up to a time, that one too."""
		events = self.image.events
		while self.at < len(events) and events[self.at]["time"] <= time:
			e = events[self.at]
			self.at += 1
			self._run(e["time"])
			slot = self.slots.get(e["voice"])
			if e["op"] == "on":
				zone = self.image.zone(e["zone"])
				self.slots[e["voice"]] = {"zone": zone, "at": 0.0, "step": step_of(e["pitch"]), "gains": gains_of(e["level"]),
					"track": e["track"], "time": e["time"]}
			elif e["op"] == "off":
				self.slots.pop(e["voice"], None)
			elif slot and e["op"] == "pitch":
				slot["step"] = step_of(e["pitch"])
			elif slot and e["op"] == "level":
				slot["gains"] = gains_of(e["level"])
		self._run(time)
		return self.slots

	def _run(self, time):
		for voice, s in list(self.slots.items()):
			s["at"] += s["step"] * (time - self.time)
			lsa, lea = s["zone"]["lsa"], s["zone"]["lea"]
			if s["at"] >= lea:
				if s["zone"]["loop"]:
					s["at"] = lsa + (s["at"] - lsa) % (lea - lsa)
				else:
					del self.slots[voice]
		self.time = time

	def window(self, count):
		"""The count samples from now, as long as no event comes: the left and the right, 1.0 full scale."""
		left, right = [0.0] * count, [0.0] * count
		for s in self.slots.values():
			points, at, step = self._points(s["zone"]), s["at"], s["step"]
			lsa, lea, loop = s["zone"]["lsa"], s["zone"]["lea"], s["zone"]["loop"]
			gl, gr = s["gains"][0] / 32768, s["gains"][1] / 32768
			for i in range(count):
				k = int(at)
				if k >= lea:
					if not loop:
						break
					at = lsa + (at - lsa) % (lea - lsa)
					k = int(at)
				# Through four points: what the events ask for, not how the chip rounds it off.
				b, c = points[k], points[k + 1]
				a = points[k - 1] if k > 0 else (points[lea - 1] if loop and lsa == 0 else 0)
				d = points[k + 2] if k + 2 <= lea else (points[lsa + 1] if loop else 0)
				t = at - k
				v = b + 0.5 * t * (c - a + t * (2 * a - 5 * b + 4 * c - d + t * (3 * (b - c) + d - a)))
				left[i] += v * gl
				right[i] += v * gr
				at += step
		return left, right

	def _points(self, zone):
		key = zone["sa"], zone["lea"], zone["bits"]
		if key not in self.points:
			self.points[key] = self.image.points(zone)
		return self.points[key]
