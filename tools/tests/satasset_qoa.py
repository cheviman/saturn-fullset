"""
    Name:         satasset_qoa.py
    Description:  The test of satasset's qoa format (#50), which satasset_test.py runs: sounds written here as WAVs
                  of every kind the reader takes, and through ffmpeg where the machine has it; what the QOA file must
                  hold by the format, decoded by qoa_ref.py; the resampler against pure tones; and every input the
                  format refuses.
    Version:      0.1.0
    Created:      30-11-2026
    Modified:     30-11-2026
    Author:       Sebastian Toyos

    The reference is the signals written here and the format's specification (qoa_ref.py), never satasset's own
    numbers: a tone that goes in at a frequency and a level must come out of the resampler at that frequency and
    level, a tone past the new rate's half must not come out at all, and the QOA file must decode, by a decoder
    written apart from the encoder's, to the samples satasset says it does.

    The control of the alias check: the same tone resampled by dropping samples, as no filter would, must fail it.
"""

import math
import os
import re
import shutil
import struct
import subprocess

import qoa_ref

SCSP_RATE = 44100
SOURCE_RATE = 48000
# A tone's level in the tests: half of full scale.
LEVEL = 0.5
# The samples left out at each end when a tone is measured: the resampler's window reaches about a hundred samples
# past the sound's ends, where it meets silence.
EDGE = 2000
# What the resampler must hold (tools/asset/audio.h): a tone in the band within a hundredth of a decibel and 80 dB
# clear of anything else (16-bit rounding alone leaves 90 dB at this level); a tone past the band 80 dB down.
BAND_DB = 0.02
TONE_SNR_DB = 80.0
ALIAS_DB = -80.0


def _wav(path, rate, channels, frames, kind="pcm16"):
	"""Writes frames (a list of tuples of floats, -1 to 1) as a WAV of the kind asked for."""
	def pcm(v, bits):
		return max(-(1 << (bits - 1)), min((1 << (bits - 1)) - 1, int(math.floor(v * (1 << (bits - 1)) + 0.5))))
	data = bytearray()
	tag, bits = 1, 16
	for frame in frames:
		for v in frame:
			if kind in ("pcm16", "extensible"):
				data += struct.pack("<h", pcm(v, 16))
			elif kind == "pcm8":
				bits = 8
				data += struct.pack("<B", pcm(v, 8) + 128)
			elif kind == "pcm24":
				bits = 24
				data += struct.pack("<i", pcm(v, 24))[:3]
			elif kind == "pcm32":
				bits = 32
				data += struct.pack("<i", pcm(v, 32))
			elif kind == "float32":
				tag, bits = 3, 32
				data += struct.pack("<f", v)
			else:
				tag, bits = 3, 64
				data += struct.pack("<d", v)
	block = channels * bits // 8
	fmt = struct.pack("<HHIIHH", tag, channels, rate, rate * block, block, bits)
	if kind == "extensible":
		# WAVE_FORMAT_EXTENSIBLE: the tag 0xFFFE, 22 more bytes: the valid bits, the channel mask, and the sub-format,
		# PCM's tag then the fixed GUID.
		fmt = struct.pack("<HHIIHH", 0xFFFE, channels, rate, rate * block, block, bits) + struct.pack("<HHI", 22, bits, 0) \
			+ struct.pack("<H", 1) + bytes([0x00, 0x00, 0x00, 0x00, 0x10, 0x00, 0x80, 0x00, 0x00, 0xAA, 0x00, 0x38, 0x9B, 0x71])
	# A chunk the reader must pass over, of odd size, so its pad byte is passed over too.
	junk = b"LIST" + struct.pack("<I", 5) + b"hello" + b"\x00"
	body = b"WAVE" + b"fmt " + struct.pack("<I", len(fmt)) + fmt + junk + b"data" + struct.pack("<I", len(data)) + bytes(data)
	with open(path, "wb") as f:
		f.write(b"RIFF" + struct.pack("<I", len(body)) + body)


def _read_wav16(path):
	"""(rate, channels, samples) of a 16-bit WAV satasset wrote: 44 bytes, then the samples."""
	with open(path, "rb") as f:
		data = f.read()
	channels, rate = struct.unpack("<HI", data[22:28])
	count = struct.unpack("<I", data[40:44])[0] // 2
	return rate, channels, list(struct.unpack(f"<{count}h", data[44:44 + count * 2]))


def _tone(rate, hz, level, count):
	return [level * math.sin(2 * math.pi * hz * n / rate) for n in range(count)]


def _fit(samples, rate, hz):
	"""A tone of hz fitted to samples (16-bit values): its level as a fraction of full scale, and the ratio in
	decibels of the tone to everything else."""
	# Least squares for a * sin + b * cos, by its two normal equations: the samples are not a whole number of the
	# tone's cycles, so the sine and the cosine are not at right angles over them, and a plain projection onto each
	# leaves an error of its own, 75 dB under the tone over a second of 1 kHz.
	sines = [math.sin(2 * math.pi * hz * i / rate) for i in range(len(samples))]
	cosines = [math.cos(2 * math.pi * hz * i / rate) for i in range(len(samples))]
	ss = sum(x * x for x in sines)
	cc = sum(x * x for x in cosines)
	sc = sum(x * y for x, y in zip(sines, cosines))
	vs = sum(v * x for v, x in zip(samples, sines))
	vc = sum(v * x for v, x in zip(samples, cosines))
	det = ss * cc - sc * sc
	a = (vs * cc - vc * sc) / det
	b = (vc * ss - vs * sc) / det
	rest = sum((v - a * x - b * y) ** 2 for v, x, y in zip(samples, sines, cosines))
	tone = sum((a * x + b * y) ** 2 for x, y in zip(sines, cosines))
	return math.hypot(a, b) / 32768.0, (10 * math.log10(tone / rest) if rest > 0 else 999.0)


def _rms_db(samples, level):
	"""The samples' root mean square against a tone of that level, in decibels."""
	rms = math.sqrt(sum(v * v for v in samples) / len(samples)) / 32768.0
	return 20 * math.log10(max(rms, 1e-9) / (level / math.sqrt(2)))


def _define(text, symbol, name):
	m = re.search(rf"^#define {symbol.upper()}_{name} (\S+)$", text, re.M)
	return int(m.group(1), 0) if m else None


def _pitch(rate):
	"""The OCT field and the FNS that play a source of this rate at its own (ST-077-R2 p. 73-74): the octaves under
	44,100 Hz, and the rest in 1024ths, rounded half up."""
	shift = 0
	scaled = rate
	while scaled < SCSP_RATE:
		scaled *= 2
		shift += 1
	fns = (1024 * (scaled - SCSP_RATE) * 2 + SCSP_RATE) // (2 * SCSP_RATE)
	if fns == 1024:
		shift -= 1
		fns = 0
	return (-shift) & 0xF, fns


def _snr(source, decoded):
	signal = sum(v * v for v in source)
	noise = sum((a - b) ** 2 for a, b in zip(source, decoded))
	return 10 * math.log10(signal / noise) if noise else 999.0


def check(run, tmp):
	fails = []
	d = os.path.join(tmp, "qoa")
	os.makedirs(d)

	def convert(name, *options):
		"""Runs the format on qoa/<name>.wav: (result, header text, QOA bytes, what was encoded, what decodes)."""
		r = run("qoa", f"qoa/{name}.wav", f"qoa/{name}.qoa", f"qoa/{name}.h", "sound", "--wav", f"qoa/{name}.dec.wav",
			"--pcm", f"qoa/{name}.pcm.wav", *options)
		if r.returncode:
			return r, "", b"", None, None
		with open(os.path.join(d, name + ".h"), "rb") as f:
			header = f.read().decode()
		with open(os.path.join(d, name + ".qoa"), "rb") as f:
			data = f.read()
		return r, header, data, _read_wav16(os.path.join(d, name + ".pcm.wav")), _read_wav16(os.path.join(d, name + ".dec.wav"))

	# 1. A second of 48 kHz stereo, a 1 kHz tone on the left and 3 kHz at half its level on the right: resampled to
	# the SCSP's rate, encoded, and what the file decodes to is what satasset says.
	left = _tone(SOURCE_RATE, 1000, LEVEL, SOURCE_RATE)
	right = _tone(SOURCE_RATE, 3000, LEVEL / 2, SOURCE_RATE)
	_wav(os.path.join(d, "stereo.wav"), SOURCE_RATE, 2, list(zip(left, right)))
	r, header, data, pcm, dec = convert("stereo")
	if r.returncode:
		return [f"qoa stereo: exit {r.returncode}: {r.stderr.strip()}"]
	want = {"RATE": SCSP_RATE, "CHANNELS": 2, "SAMPLES": SCSP_RATE, "SIZE": qoa_ref.file_size(2, SCSP_RATE), "OCT": 0, "FNS": 0}
	got = {k: _define(header, "sound", k) for k in want}
	if got != want or len(data) != want["SIZE"] or "extern const uint8_t sound[];" not in header:
		fails.append(f"qoa stereo: header {got}, file of {len(data)} bytes; expected {want}")
	try:
		rate, channels, samples = qoa_ref.decode(data)
	except ValueError as e:
		return fails + [f"qoa stereo: the file is not QOA: {e}"]
	if (rate, channels, len(samples)) != (SCSP_RATE, 2, 2 * SCSP_RATE):
		fails.append(f"qoa stereo: the file is {rate} Hz, {channels} channels, {len(samples)} samples")
	elif samples != dec[2]:
		fails.append("qoa stereo: --wav is not what the format's specification decodes the file to")
	# The line on stdout: the ratio it gives is the one between what was encoded and what decodes.
	m = re.search(r"qoa, 44100 Hz stereo \(from 48000 Hz stereo\), 44100 samples, 1\.00 s, (\d+) bytes, ([\d.]+) kbps, "
		r"SNR ([\d.]+) dB, worst 20 ms ([\d.]+) dB", r.stdout)
	snr = _snr(pcm[2], samples)
	if not m or int(m.group(1)) != len(data) or abs(float(m.group(3)) - snr) > 0.06 or float(m.group(4)) > float(m.group(3)):
		fails.append(f"qoa stereo: stdout {r.stdout.strip()!r}; the file is {len(data)} bytes and its SNR {snr:.2f} dB")
	# The bit rate is the file's own: 3.2 bits a sample (282.2 kbps at this rate in stereo) and each frame's header
	# and predictor state, 285.2 kbps in all.
	elif abs(float(m.group(2)) - len(data) * 8 / 1000.0) > 0.05 or not 285.0 < float(m.group(2)) < 285.5:
		fails.append(f"qoa stereo: {m.group(2)} kbps for {len(data)} bytes a second")

	# 2. The resampler, on what was encoded: each tone at its frequency and its level, clear of anything else.
	for channel, hz, level in ((0, 1000, LEVEL), (1, 3000, LEVEL / 2)):
		middle = pcm[2][channel::2][EDGE:-EDGE]
		got_level, clear = _fit(middle, SCSP_RATE, hz)
		if abs(20 * math.log10(got_level / level)) > BAND_DB or clear < TONE_SNR_DB:
			fails.append(f"qoa resampler: {hz} Hz comes out at {20 * math.log10(got_level / level):+.3f} dB, {clear:.1f} dB clear")

	# 3. A tone past the new rate's half is gone, and one just inside the band is whole. 23 kHz would fold to 21.1
	# kHz; 20 kHz is under the band's edge (94% of 22.05 kHz).
	for name, hz, kind in (("alias", 23000, "float32"), ("edge", 20000, "pcm24")):
		_wav(os.path.join(d, name + ".wav"), SOURCE_RATE, 1, [(v,) for v in _tone(SOURCE_RATE, hz, LEVEL, SOURCE_RATE)], kind)
	r, header, data, pcm, dec = convert("alias")
	if r.returncode:
		fails.append(f"qoa alias: exit {r.returncode}: {r.stderr.strip()}")
	else:
		down = _rms_db(pcm[2][EDGE:-EDGE], LEVEL)
		if down > ALIAS_DB:
			fails.append(f"qoa resampler: a 23 kHz tone comes out {down:.1f} dB down, not {ALIAS_DB:.0f} or more")
		# The control: the same tone with samples dropped, as no filter resamples it, must not pass.
		dropped = [int(32767 * LEVEL * math.sin(2 * math.pi * 23000 * (n * SOURCE_RATE // SCSP_RATE) / SOURCE_RATE))
			for n in range(SCSP_RATE)]
		if _rms_db(dropped[EDGE:-EDGE], LEVEL) <= ALIAS_DB:
			fails.append("qoa resampler: the control, a tone resampled by dropping samples, passes the alias check")
	r, header, data, pcm, dec = convert("edge")
	if r.returncode:
		fails.append(f"qoa edge: exit {r.returncode}: {r.stderr.strip()}")
	else:
		got_level, clear = _fit(pcm[2][EDGE:-EDGE], SCSP_RATE, 20000)
		if abs(20 * math.log10(got_level / LEVEL)) > BAND_DB or clear < TONE_SNR_DB:
			fails.append(f"qoa resampler: 20 kHz comes out at {20 * math.log10(got_level / LEVEL):+.3f} dB, {clear:.1f} dB clear")

	# 4. Lowered: half the rate and one channel. The tones are still there, each at half its level in the mix, and
	# the pitch is an octave under the SCSP's.
	r, header, data, pcm, dec = convert("stereo", "--rate", "22050", "--channels", "1")
	if r.returncode:
		fails.append(f"qoa lowered: exit {r.returncode}: {r.stderr.strip()}")
	else:
		want = {"RATE": 22050, "CHANNELS": 1, "SAMPLES": 22050, "SIZE": qoa_ref.file_size(1, 22050), "OCT": 0xF, "FNS": 0}
		got = {k: _define(header, "sound", k) for k in want}
		if got != want or len(data) != want["SIZE"] or pcm[:2] != (22050, 1):
			fails.append(f"qoa lowered: header {got}, file of {len(data)} bytes; expected {want}")
		for hz, level in ((1000, LEVEL / 2), (3000, LEVEL / 4)):
			got_level, _ = _fit(pcm[2][EDGE:-EDGE], 22050, hz)
			if abs(20 * math.log10(got_level / level)) > BAND_DB:
				fails.append(f"qoa lowered: {hz} Hz comes out at {20 * math.log10(got_level / level):+.3f} dB in the mix")
		if qoa_ref.decode(data)[2] != dec[2]:
			fails.append("qoa lowered: --wav is not what the format's specification decodes the file to")
	if "from 48000 Hz stereo" not in r.stdout or "22050 Hz mono" not in r.stdout:
		fails.append(f"qoa lowered: stdout {r.stdout.strip()!r}")

	# 5. A source under the rate asked for keeps its own: nothing is gained by raising it. 32,011 samples, so the
	# last slice is not whole. Every kind of WAV the reader takes gives the same samples, bit for bit: the values
	# are ones 8 bits hold.
	count = 32011
	values = [((n * 37) % 255 - 127) / 128.0 for n in range(count)]
	expected = [int(v * 32768) for v in values]
	for kind in ("pcm16", "pcm8", "pcm24", "pcm32", "float32", "float64", "extensible"):
		_wav(os.path.join(d, kind + ".wav"), 32000, 1, [(v,) for v in values], kind)
		r, header, data, pcm, dec = convert(kind)
		if r.returncode:
			fails.append(f"qoa {kind}: exit {r.returncode}: {r.stderr.strip()}")
			continue
		oct_field, fns = _pitch(32000)
		want = {"RATE": 32000, "CHANNELS": 1, "SAMPLES": count, "SIZE": qoa_ref.file_size(1, count), "OCT": oct_field, "FNS": fns}
		got = {k: _define(header, "sound", k) for k in want}
		if got != want or len(data) != want["SIZE"]:
			fails.append(f"qoa {kind}: header {got}, file of {len(data)} bytes; expected {want}")
		if pcm[2] != expected:
			fails.append(f"qoa {kind}: the samples read are not the samples written")
		if qoa_ref.decode(data)[2] != dec[2]:
			fails.append(f"qoa {kind}: --wav is not what the format's specification decodes the file to")

	# 6. Through ffmpeg, where the machine has one: the stereo sound as an Ogg Vorbis and an MP3 file. Each comes
	# back at the SCSP's rate with its 1 kHz tone, less what its own coding took.
	if shutil.which("ffmpeg"):
		for ext, codec in (("ogg", "libvorbis"), ("mp3", "libmp3lame")):
			made = subprocess.run(["ffmpeg", "-v", "error", "-y", "-i", os.path.join(d, "stereo.wav"), "-c:a", codec,
				"-b:a", "192k", os.path.join(d, "stereo." + ext)], capture_output=True, text=True)
			if made.returncode:
				print(f"satasset_qoa: this ffmpeg has no {codec}: .{ext} is not checked")
				continue
			r = run("qoa", f"qoa/stereo.{ext}", f"qoa/{ext}.qoa", f"qoa/{ext}.h", "sound", "--pcm", f"qoa/{ext}.pcm.wav")
			if r.returncode:
				fails.append(f"qoa .{ext}: exit {r.returncode}: {r.stderr.strip()}")
				continue
			rate, channels, samples = _read_wav16(os.path.join(d, ext + ".pcm.wav"))
			got_level, _ = _fit(samples[0::2][EDGE * 2:-EDGE * 2], SCSP_RATE, 1000)
			if (rate, channels) != (SCSP_RATE, 2) or abs(len(samples) // 2 - SCSP_RATE) > 3000 or abs(20 * math.log10(got_level / LEVEL)) > 1.0:
				fails.append(f"qoa .{ext}: {rate} Hz, {channels} channels, {len(samples) // 2} samples, 1 kHz at {got_level:.3f}")
			if os.path.exists(os.path.join(d, ext + ".qoa.decoded.wav")):
				fails.append(f"qoa .{ext}: the WAV ffmpeg wrote was left beside the output")
	else:
		print("satasset_qoa: no ffmpeg on PATH: the formats it decodes (Ogg, MP3...) are not checked")

	# 7. What is refused. A file that is no sound: with ffmpeg it can't be decoded, without it nothing can read it.
	with open(os.path.join(d, "text.wav"), "wb") as f:
		f.write(b"not a sound at all, only some text\n")
	r = run("qoa", "qoa/text.wav", "qoa/x.qoa", "qoa/x.h", "sound")
	if r.returncode != 1 or not ("ffmpeg could not decode it" in r.stderr or "no ffmpeg on PATH" in r.stderr):
		fails.append(f"qoa: a file that is no sound: exit {r.returncode}, stderr {r.stderr.strip()!r}")
	_wav(os.path.join(d, "empty.wav"), 44100, 1, [])
	for args, code, what in (
			(("qoa", "qoa/missing.wav", "qoa/x.qoa", "qoa/x.h", "sound"), 1, "a missing input"),
			(("qoa", "qoa/empty.wav", "qoa/x.qoa", "qoa/x.h", "sound"), 1, "a WAV with no samples"),
			(("qoa", "qoa/stereo.wav", "qoa/x.qoa", "qoa/x.h", "9lives"), 2, "a symbol that is no C identifier"),
			(("qoa", "qoa/stereo.wav", "qoa/x.qoa", "qoa/x.h", "sound", "--rate", "50000"), 2, "a rate over the SCSP's"),
			(("qoa", "qoa/stereo.wav", "qoa/x.qoa", "qoa/x.h", "sound", "--rate", "100"), 2, "a rate under a slot's lowest"),
			(("qoa", "qoa/stereo.wav", "qoa/x.qoa", "qoa/x.h", "sound", "--channels", "3"), 2, "three channels"),
			(("qoa", "qoa/stereo.wav", "qoa/x.qoa", "qoa/x.h", "sound", "--rate"), 2, "an option without its value"),
			(("qoa", "qoa/stereo.wav", "qoa/x.qoa", "qoa/x.h", "sound", "--loud", "1"), 2, "an unknown option"),
			(("qoa", "qoa/stereo.wav", "qoa/x.qoa"), 2, "too few arguments"),
			(("qoa", "qoa/stereo.wav", "qoa/x.qoa", "qoa/x.h", "sound", "--rate", "44100"), 0, "the SCSP's own rate (the control)")):
		r = run(*args)
		if r.returncode != code:
			fails.append(f"qoa: {what}: exit {r.returncode}, expected {code}: {r.stderr.strip()!r}")
	return fails
