"""
Name:         sound_console_analysis.py
Description:  The analysis of the sound disc for the console (#13), which sound_console.py runs on the native
              emulator's output: every part of the program's _parts[] table, its commands at its first frame, its
              hold, and the silence after it, must sound on the speakers as its kind says (a tone in both, one, or
              none of the speakers; the tones' level, place and pitch; the CD track's channels; the song's sound),
              and the program's results in VDP2 VRAM bank 2 must say it ran to the end with nothing refused.
Version:      0.1.0
Created:      27-11-2026
Modified:     27-11-2026
Author:       Sebastian Toyos

The reference is the program's results (main.c) and the SCSP's key ons (saturn_headless --scsp-keys, #200): the
origin is the tone16's key on, and each part's window is cut from the audio around its frames, never from the
emulator's clock. The kinds' numbers are main.c's, and the controls (KIND_PCM_MIX_SWAPPED, KIND_CD_SIDES_SWAPPED)
are kinds the program never writes, to check the sides are not exchanged.
"""

import math
import struct

from song_analysis import parse_keys, decode

# The SCSP's output rate (ST-077-R2 p. 10).
RATE = 44100
# A frame of the native's NTSC field in samples (audio_out.h, as song_analysis says).
FRAME_SAMPLES = 735

# The tones' frequencies (sdk/samples/pcm/make_tones.py): tone16 is a triangle of 48 samples at 22050 Hz, tone8
# an octave up (OCT +1, ST-077-R2 p. 73) of 24 samples at 11025 Hz.
TONE_HZ = 22050 / 48
TONE_UP_HZ = 2 * 11025 / 24

# The CD audio track's tones (sound_console.py writes them): a triangle of 144 samples on its left channel, of 36
# on its right, at the SCSP's rate.
CD_LOW_PERIOD = 144
CD_HIGH_PERIOD = 36
CD_LOW_HZ = RATE / CD_LOW_PERIOD
CD_HIGH_HZ = RATE / CD_HIGH_PERIOD

# The slots (main.c).
SLOT_TONE16 = 0

# A part's window starts this many frames after its commands and ends this many before the next part's: the driver
# takes a command within a few frames, and the CD starts within a second on the native.
MARGIN_FRAMES = 20
# The samples a check looks at, at most, from the middle of the window (pure Python is slow on 10 s of audio).
WINDOW_MAX = 2 * RATE

# A side that sounds has at least this RMS; a silent side's largest sample is under this.
SOUND_RMS = 1e-3
SILENCE = 1e-4

# Left RMS over right RMS for a centred sound (DIPAN 0, ST-077-R2 p. 86).
CENTRE_RATIO = (0.9, 1.1)
# A part's RMS over the part before's, on each side, for TL 10H (6.0 dB, p. 72 Table 4.18).
HALF_RATIO = (0.47, 0.53)
# A sound on one side alone leaves the other side under this fraction of its RMS (DIPAN 0FH and 1FH, p. 86 Table 4.28).
ALONE = 0.01
# A tone expected on a side has at least this times the power, at its frequency, of the other tone's frequency
# (Goertzel).
DOMINANCE = 100.0

# Kinds the program never writes, for the controls: the mix's and the CD's sides expected the other way round.
KIND_PCM_MIX_SWAPPED = 105
KIND_CD_SIDES_SWAPPED = 106

# The CD block's status: playing (Janus's cd-block/cmd.h CD_STATUS_PLAY).
CD_PLAY = 0x03

# The program's results (main.c), uint32_t words in VDP2 VRAM bank 2.
MAGIC = 0x53434E31
PHASE_DONE = 0x00D0D0D0
NONE = 0xFFFFFFFF
CD_STATUS_SHIFT = 24
CD_FAD_MASK = 0xFFFFFF
PART_WORDS = 8
# scsp_sound_done_get() counts the commands executed modulo 65536 (scsp/sound.h's DONE word).
DONE_MASK = 0xFFFF

RES_MAGIC = 0
RES_PART_COUNT = 1
RES_PHASE = 2
RES_CD_INIT = 3
RES_ERR_TONE16 = 4
RES_ERR_TONE8 = 5
RES_ERR_LONG = 6
RES_ERR_SONG = 7
RES_ADDR_TONE16 = 8
RES_ADDR_TONE8 = 9
RES_ADDR_LONG = 10
RES_RING_LONG = 11
RES_SONG_ADDR = 12
RES_SONG_SIZE = 13
RES_SONG_VOICES = 14
RES_SENT = 15
RES_DONE = 16
RES_REFUSED = 17
RES_FRAME = 18
RES_PARTS = 32

P_KIND = 0
P_START = 1
P_FRAMES = 2
P_ERR = 3
P_SENT = 4
P_DONE = 5
P_REFUSED = 6
P_CD = 7

# The kinds (main.c's kind_t).
KIND_SILENT = 0
KIND_CENTRE = 1
KIND_HALF = 2
KIND_LEFT = 3
KIND_RIGHT = 4
KIND_PCM_MIX = 5
KIND_CD_SIDES = 6
KIND_CD_LOW = 7
KIND_CD_HIGH = 8
KIND_SOUND = 9

KIND_NAMES = {
	KIND_SILENT: "silent",
	KIND_CENTRE: "centre",
	KIND_HALF: "half",
	KIND_LEFT: "left",
	KIND_RIGHT: "right",
	KIND_PCM_MIX: "pcm mix",
	KIND_CD_SIDES: "cd sides",
	KIND_CD_LOW: "cd low",
	KIND_CD_HIGH: "cd high",
	KIND_SOUND: "sound",
	KIND_PCM_MIX_SWAPPED: "pcm mix swapped",
	KIND_CD_SIDES_SWAPPED: "cd sides swapped",
}


def results_of(vram):
	"""The program's results, from its words in VDP2 VRAM bank 2 (main.c's RES_* and P_*)."""
	if len(vram) < RES_PARTS * 4:
		raise ValueError("vram is too short for the results header: %d bytes, need %d" %
			(len(vram), RES_PARTS * 4))
	words = struct.unpack_from(">%dI" % RES_PARTS, vram, 0)
	res = {
		"magic": words[RES_MAGIC],
		"part_count": words[RES_PART_COUNT],
		"phase": words[RES_PHASE],
		"cd_init": words[RES_CD_INIT],
		"err_tone16": words[RES_ERR_TONE16],
		"err_tone8": words[RES_ERR_TONE8],
		"err_long": words[RES_ERR_LONG],
		"err_song": words[RES_ERR_SONG],
		"addr_tone16": words[RES_ADDR_TONE16],
		"addr_tone8": words[RES_ADDR_TONE8],
		"addr_long": words[RES_ADDR_LONG],
		"ring_long": words[RES_RING_LONG],
		"song_addr": words[RES_SONG_ADDR],
		"song_size": words[RES_SONG_SIZE],
		"song_voices": words[RES_SONG_VOICES],
		"sent": words[RES_SENT],
		"done": words[RES_DONE],
		"refused": words[RES_REFUSED],
		"frame": words[RES_FRAME],
	}
	n = res["part_count"]
	need = (RES_PARTS + n * PART_WORDS) * 4
	if len(vram) < need:
		raise ValueError("vram is too short for %d parts: %d bytes, need %d" % (n, len(vram), need))
	parts_words = struct.unpack_from(">%dI" % (n * PART_WORDS), vram, RES_PARTS * 4)
	parts = []
	for i in range(n):
		base = i * PART_WORDS
		parts.append({
			"kind": parts_words[base + P_KIND],
			"start": parts_words[base + P_START],
			"frames": parts_words[base + P_FRAMES],
			"err": parts_words[base + P_ERR],
			"sent": parts_words[base + P_SENT],
			"done": parts_words[base + P_DONE],
			"refused": parts_words[base + P_REFUSED],
			"cd": parts_words[base + P_CD],
		})
	res["parts"] = parts
	return res


def origin(keys, res):
	"""The audio sample at which the program's frame 0 is: the first key on of slot SLOT_TONE16 whose sample address
	is the tone16's, its sample minus the part's start in frames. None if there is no such key on."""
	addr = res["addr_tone16"]
	for k in keys:
		if k["on"] and k["slot"] == SLOT_TONE16 and decode(k["words"])["sa"] == addr:
			return k["sample"] - res["parts"][0]["start"] * FRAME_SAMPLES
	return None


def window(o, part, silent):
	"""(first, end) sample indices of a part's window: from o + (start + MARGIN_FRAMES) * FRAME_SAMPLES to
	o + (start + frames - MARGIN_FRAMES) * FRAME_SAMPLES; for a silent part the first is the middle (the release of
	what stopped has died away). Cut to WINDOW_MAX samples around the middle when longer."""
	if silent:
		first = o + (part["start"] + part["frames"] // 2) * FRAME_SAMPLES
	else:
		first = o + (part["start"] + MARGIN_FRAMES) * FRAME_SAMPLES
	end = o + (part["start"] + part["frames"] - MARGIN_FRAMES) * FRAME_SAMPLES
	mid = (first + end) // 2
	half = WINDOW_MAX // 2
	first = max(first, mid - half)
	end = min(end, mid + half)
	return first, end


def rms(x):
	"""The root mean square of a list of samples."""
	if not x:
		return 0.0
	return math.sqrt(sum(s * s for s in x) / len(x))


def peak(x):
	"""The largest absolute value in a list of samples."""
	return max((abs(s) for s in x), default=0.0)


def goertzel(x, hz):
	"""The power at hz (Hz, at RATE) of a list of samples, by the standard Goertzel recurrence over the whole list."""
	if not x:
		return 0.0
	w = 2.0 * math.pi * hz / RATE
	c = 2.0 * math.cos(w)
	s0 = s1 = s2 = 0.0
	for s in x:
		s0 = s + c * s1 - s2
		s2 = s1
		s1 = s0
	return s1 * s1 + s2 * s2 - c * s1 * s2


# The kinds that are a tone on each side, and the tone each side must carry (left, right); the other side's tone is the
# one it must not.
TONES = {
	KIND_PCM_MIX: (TONE_HZ, TONE_UP_HZ),
	KIND_PCM_MIX_SWAPPED: (TONE_UP_HZ, TONE_HZ),
	KIND_CD_SIDES: (CD_LOW_HZ, CD_HIGH_HZ),
	KIND_CD_SIDES_SWAPPED: (CD_HIGH_HZ, CD_LOW_HZ),
	KIND_CD_LOW: (CD_LOW_HZ, CD_LOW_HZ),
	KIND_CD_HIGH: (CD_HIGH_HZ, CD_HIGH_HZ),
}
# The tone a side must not carry, for the kinds whose two sides carry the same one.
OTHER_TONE = {TONE_HZ: TONE_UP_HZ, TONE_UP_HZ: TONE_HZ, CD_LOW_HZ: CD_HIGH_HZ, CD_HIGH_HZ: CD_LOW_HZ}


def _tone(prefix, side, samples, hz, other_hz):
	"""The failures of one side that must sound with the tone at hz, DOMINANCE times stronger than the other tone
	(OTHER_TONE's when both sides carry the same one)."""
	if other_hz == hz:
		other_hz = OTHER_TONE[hz]
	r = rms(samples)
	if r < SOUND_RMS:
		return ["%s%s rms %.6f < %.6f" % (prefix, side, r, SOUND_RMS)]
	p_main = goertzel(samples, hz)
	p_other = goertzel(samples, other_hz)
	if p_main < DOMINANCE * p_other:
		return ["%s%s power at %.1f Hz %.6f < %.0f * power at %.1f Hz %.6f" %
			(prefix, side, hz, p_main, DOMINANCE, other_hz, p_other)]
	return []


def signed(word):
	"""A 32-bit word the program wrote from an int32_t, as the number it was (the errors are negative)."""
	return word - (1 << 32) if word & (1 << 31) else word


def check_part(i, kind, left, right, prev):
	"""The failures of a part's window: left and right are the window's samples, prev is (rms_left, rms_right) of
	the part before (None for the first). Each failure starts with the part's number and kind name."""
	name = KIND_NAMES.get(kind, "kind %d" % kind)
	prefix = "part %d (%s): " % (i + 1, name)
	fails = []
	if kind == KIND_SILENT:
		for side, samples in (("left", left), ("right", right)):
			p = peak(samples)
			if p >= SILENCE:
				fails.append("%s%s peak %.6f >= %.6f" % (prefix, side, p, SILENCE))
	elif kind == KIND_CENTRE:
		rms_l = rms(left)
		rms_r = rms(right)
		if rms_l < SOUND_RMS:
			fails.append("%sleft rms %.6f < %.6f" % (prefix, rms_l, SOUND_RMS))
		if rms_r < SOUND_RMS:
			fails.append("%sright rms %.6f < %.6f" % (prefix, rms_r, SOUND_RMS))
		if rms_l >= SOUND_RMS and rms_r >= SOUND_RMS:
			ratio = rms_l / rms_r
			if not (CENTRE_RATIO[0] <= ratio <= CENTRE_RATIO[1]):
				fails.append("%sleft/right ratio %.3f outside (%.2f, %.2f)" % (prefix, ratio, *CENTRE_RATIO))
	elif kind == KIND_HALF:
		if prev is None:
			fails.append("%sno previous part to compare" % prefix)
		else:
			for side, samples, prev_rms in (("left", left, prev[0]), ("right", right, prev[1])):
				r = rms(samples)
				if prev_rms < SOUND_RMS:
					fails.append("%s%s previous rms %.6f < %.6f" % (prefix, side, prev_rms, SOUND_RMS))
				else:
					ratio = r / prev_rms
					if not (HALF_RATIO[0] <= ratio <= HALF_RATIO[1]):
						fails.append("%s%s ratio %.3f outside (%.2f, %.2f)" % (prefix, side, ratio, *HALF_RATIO))
	elif kind == KIND_LEFT:
		rms_l = rms(left)
		rms_r = rms(right)
		if rms_l < SOUND_RMS:
			fails.append("%sleft rms %.6f < %.6f" % (prefix, rms_l, SOUND_RMS))
		elif rms_r >= ALONE * rms_l:
			fails.append("%sright rms %.6f >= %.6f * left" % (prefix, rms_r, ALONE * rms_l))
	elif kind == KIND_RIGHT:
		rms_l = rms(left)
		rms_r = rms(right)
		if rms_r < SOUND_RMS:
			fails.append("%sright rms %.6f < %.6f" % (prefix, rms_r, SOUND_RMS))
		elif rms_l >= ALONE * rms_r:
			fails.append("%sleft rms %.6f >= %.6f * right" % (prefix, rms_l, ALONE * rms_r))
	elif kind in TONES:
		f_left, f_right = TONES[kind]
		fails.extend(_tone(prefix, "left", left, f_left, f_right))
		fails.extend(_tone(prefix, "right", right, f_right, f_left))
	elif kind == KIND_SOUND:
		for side, samples in (("left", left), ("right", right)):
			r = rms(samples)
			if r < SOUND_RMS:
				fails.append("%s%s rms %.6f < %.6f" % (prefix, side, r, SOUND_RMS))
	else:
		fails.append("%sunknown kind %d" % (prefix, kind))
	return fails


def analyse(res, keys, left, right, kinds=None):
	"""The failures of the run: the results' magic, phase, errors, and each part's window. kinds, when given,
	replaces each part's kind (the controls). left and right are the WAV's channels, sample 0 at power on."""
	fails = []
	parts = res["parts"]
	if res["magic"] != MAGIC:
		fails.append("magic 0x%08X != 0x%08X" % (res["magic"], MAGIC))
	if res["phase"] != PHASE_DONE:
		fails.append("phase 0x%08X != 0x%08X" % (res["phase"], PHASE_DONE))
	if not parts:
		fails.append("no parts")
		return fails
	if res["cd_init"] != 0:
		fails.append("cd_init %d != 0" % signed(res["cd_init"]))
	for name, err in (("tone16", res["err_tone16"]), ("tone8", res["err_tone8"]),
		("long", res["err_long"]), ("song", res["err_song"])):
		if err != 0:
			fails.append("err_%s %d != 0" % (name, signed(err)))
	cd_kinds = (KIND_CD_SIDES, KIND_CD_LOW, KIND_CD_HIGH, KIND_CD_SIDES_SWAPPED)
	for i, p in enumerate(parts):
		kind = kinds[i] if kinds is not None else p["kind"]
		if p["start"] == NONE:
			fails.append("part %d start NONE" % (i + 1))
		if p["err"] != 0:
			fails.append("part %d err %d != 0" % (i + 1, signed(p["err"])))
		if p["done"] != (p["sent"] & DONE_MASK):
			fails.append("part %d done %d != sent %d modulo 65536" % (i + 1, p["done"], p["sent"]))
		if p["refused"] != 0:
			fails.append("part %d refused 0x%08X != 0" % (i + 1, p["refused"]))
		if kind in cd_kinds:
			if p["cd"] == NONE:
				fails.append("part %d cd NONE" % (i + 1))
			elif (p["cd"] >> CD_STATUS_SHIFT) != CD_PLAY:
				fails.append("part %d cd status %d != %d" % (i + 1, p["cd"] >> CD_STATUS_SHIFT, CD_PLAY))
	o = origin(keys, res)
	if o is None:
		fails.append("no origin: no key on of slot %d at addr 0x%08X" % (SLOT_TONE16, res["addr_tone16"]))
		return fails
	prev = None
	for i, p in enumerate(parts):
		kind = kinds[i] if kinds is not None else p["kind"]
		silent = kind == KIND_SILENT
		first, end = window(o, p, silent)
		if end > len(left):
			fails.append("part %d window ends at %d past %d samples" % (i + 1, end, len(left)))
			prev = (0.0, 0.0)
			continue
		left_w = left[first:end]
		right_w = right[first:end]
		fails.extend(check_part(i, kind, left_w, right_w, prev))
		prev = (rms(left_w), rms(right_w))
	return fails
