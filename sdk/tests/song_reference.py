"""
Name:         song_reference.py
Description:  The reference of the sequence test (#107): reads a Standard MIDI File and its SoundFont 2 by itself and
              works out what each note asks the SCSP for: its time through the tempo map, the zones its channel's
              bank and program, its key and its velocity play, and for each zone the rate the slot plays the sample
              at, its TL, its DIPAN, its loop and the points it plays; and what changes a note while it sounds
              (#203): the pitch bends (their range by RPN 0), volume, expression and pan changes it gets, its
              release included (#208), and the sustain pedal's release as its end. song_analysis.py checks the
              emulator's record against it.
Version:      0.3.0
Created:      25-11-2026
Modified:     27-11-2026
Author:       Sebastian Toyos

It reads the files itself and never satasset's output: the tool (tools/asset/song_build.c) and this module state the
song format's rules each on its own, from the SMF 1.0 and SoundFont 2.01 specifications and the SCSP's manual, so a
mistake in one shows as a difference. The local worker drafted the two readers (read_smf, read_sf2 and zones);
expected() puts them together.
"""

import math
import struct
from fractions import Fraction

# SMF 1.0 spec, section 3.1
MTHD_ID = b"MThd"
MTRK_ID = b"MTrk"
MTHD_LEN = 6
SMPTE_MASK = 0x8000
# SMF 1.0 spec, section 3.2.3
META_STATUS = 0xFF
META_TEMPO = 0x51
META_END = 0x2F
# SMF 1.0 spec, section 3.2.4
SYSEX_FULL = 0xF0
SYSEX_INC = 0xF7
# SMF 1.0 spec, section 3.2.5
TWO_DATA = (0x80, 0x90, 0xA0, 0xB0, 0xE0)
ONE_DATA = (0xC0, 0xD0)


def _read_vlq(buf, pos):
	result = 0
	while True:
		if pos >= len(buf):
			raise ValueError("truncated VLQ")
		b = buf[pos]; pos += 1
		result = (result << 7) | (b & 0x7F)
		if not (b & 0x80):
			break
	return result, pos


def _channel_data(buf, pos, end, status):
	ch, base = status & 0x0F, status & 0xF0
	if base in TWO_DATA:
		if pos + 2 > end:
			raise ValueError("truncated channel data")
		d1, d2 = buf[pos], buf[pos + 1]; pos += 2
		value = 0
		if base == 0x80 or (base == 0x90 and d2 == 0):
			kind = "note_off"
		elif base == 0x90:
			kind = "note_on"
		elif base == 0xE0:
			kind = "pitch_bend"; value = d1 | (d2 << 7)
		elif base == 0xB0:
			kind = "control"
		else:
			kind = "other"
		return kind, ch, d1, d2, value, pos
	elif base in ONE_DATA:
		if pos >= end:
			raise ValueError("truncated channel data")
		d1 = buf[pos]; pos += 1
		kind = "program" if base == 0xC0 else "other"	# 0xDn: channel pressure
		return kind, ch, d1, 0, 0, pos
	else:
		raise ValueError("unsupported channel status 0x%02X" % status)


def _read_mtrk(buf, pos):
	if pos + 8 > len(buf):
		raise ValueError("truncated chunk header")
	cid = buf[pos:pos + 4]
	if cid != MTRK_ID:
		return None, pos + 8 + struct.unpack(">I", buf[pos + 4:pos + 8])[0]
	clen = struct.unpack(">I", buf[pos + 4:pos + 8])[0]
	pos += 8; end = pos + clen
	if end > len(buf):
		raise ValueError("MTrk exceeds buffer")
	events, tick, running = [], 0, None
	while pos < end:
		dt, pos = _read_vlq(buf, pos)
		tick += dt
		if pos >= end:
			break
		b = buf[pos]
		if b == META_STATUS:
			pos += 1
			mt, pos = _read_vlq(buf, pos)
			ml, pos = _read_vlq(buf, pos)
			data = buf[pos:pos + ml]; pos += ml
			if mt == META_TEMPO:
				if len(data) != 3:
					raise ValueError("bad tempo data")
				events.append((tick, "tempo", 0, 0, 0,
					(data[0] << 16) | (data[1] << 8) | data[2]))
			elif mt == META_END:
				events.append((tick, "end", 0, 0, 0, 0)); pos = end
		elif b in (SYSEX_FULL, SYSEX_INC):
			pos += 1
			sl, pos = _read_vlq(buf, pos)
			pos += sl; running = None
		elif 0x80 <= b <= 0xEF:
			pos += 1; running = b
			kind, ch, d1, d2, val, pos = _channel_data(buf, pos, end, b)
			events.append((tick, kind, ch, d1, d2, val))
		elif b < 0x80:
			if running is None:
				raise ValueError("data byte without running status")
			kind, ch, d1, d2, val, pos = _channel_data(buf, pos, end, running)
			events.append((tick, kind, ch, d1, d2, val))
		else:
			raise ValueError("invalid status byte 0x%02X" % b)
	return events, end


def read_smf(path):
	with open(path, "rb") as f:
		buf = f.read()
	if len(buf) < 8:
		raise ValueError("file too short")
	if buf[0:4] != MTHD_ID:
		raise ValueError("missing MThd")
	mthd_len = struct.unpack(">I", buf[4:8])[0]
	if mthd_len < MTHD_LEN:
		raise ValueError("MThd too short")
	fmt, ntracks, division = struct.unpack(">HHH", buf[8:14])
	if fmt not in (0, 1):
		raise ValueError("unsupported format %d" % fmt)
	if division & SMPTE_MASK:
		raise ValueError("SMPTE division not supported")
	pos = 8 + mthd_len
	tracks = []
	for _ in range(ntracks):
		events, pos = _read_mtrk(buf, pos)
		if events is not None:
			tracks.append(events)
	return {"format": fmt, "ppq": division, "tracks": tracks}


# SoundFont 2.01 generator IDs
G_INSTRUMENT = 41
G_KEY_RANGE = 43
G_VEL_RANGE = 44
G_KEYNUM = 46
G_VELOCITY = 47
G_PAN = 17
G_INITIAL_ATTENUATION = 48
G_COARSE_TUNE = 51
G_FINE_TUNE = 52
G_SCALE_TUNING = 56
G_OVERRIDING_ROOT_KEY = 58
G_START_ADDENS = 0
G_END_ADDENS = 1
G_STARTLOOP_ADDENS = 2
G_ENDLOOP_ADDENS = 3
G_STARTADDENS = 4
G_ENDADDENS = 12
G_STARTLOOPADDENS = 45
G_ENDLOOPADDENS = 50
G_SAMPLEMODES = 54
G_SAMPLEID = 53
G_RELEASE_VOL_ENV = 38

DEF_SCALE_TUNING = 100
DEF_ROOT_KEY = -1
DEF_KEYNUM = -1
DEF_VELOCITY = -1
# A time generator's default (SoundFont 2.01, section 8.1.3): -12000 timecents, 1 ms.
DEF_TIMECENTS = -12000

PRESET_ADD = (G_PAN, G_INITIAL_ATTENUATION, G_COARSE_TUNE, G_FINE_TUNE, G_SCALE_TUNING)
TERMINAL_U16 = 0xFFFF
TERMINAL_U32 = 0xFFFFFFFF


def _parse_pgen(data):
	gens = []
	off = 0
	while off + 4 <= len(data):
		oper, raw = struct.unpack_from('<HH', data, off)
		if oper in (G_KEY_RANGE, G_VEL_RANGE, G_INSTRUMENT, G_SAMPLEID):
			amount = raw
		else:
			amount = raw if raw < 0x8000 else raw - 0x10000
		gens.append((oper, amount))
		off += 4
	return gens


def _parse_phdr(data):
	out = []
	off = 0
	while off + 38 <= len(data):
		name = data[off:off + 20].rstrip(b'\x00').decode('ascii', 'replace')
		preset, bank, bag, k0, k1, vel = struct.unpack_from('<HHHIII', data, off + 20)
		out.append({'name': name, 'preset': preset, 'bank': bank, 'bag': bag,
					'keylo': k0, 'keyhi': k1, 'vel': vel, 'zones': []})
		off += 38
	return out


def _parse_pbag(data):
	out = []
	off = 0
	while off + 4 <= len(data):
		g, m = struct.unpack_from('<HH', data, off)
		out.append((g, m))
		off += 4
	return out


def _parse_inst(data):
	out = []
	off = 0
	while off + 22 <= len(data):
		name = data[off:off + 20].rstrip(b'\x00').decode('ascii', 'replace')
		bag = struct.unpack_from('<H', data, off + 20)[0]
		out.append({'name': name, 'bag': bag, 'zones': []})
		off += 22
	return out


def _parse_shdr(data):
	out = []
	off = 0
	while off + 46 <= len(data):
		name = data[off:off + 20].rstrip(b'\x00').decode('ascii', 'replace')
		start, end, sl, el, rate = struct.unpack_from('<IIIII', data, off + 20)
		op = data[off + 40]
		corr = struct.unpack_from('<b', data, off + 41)[0]
		link, stype = struct.unpack_from('<HH', data, off + 42)
		out.append({'name': name, 'start': start, 'end': end, 'startloop': sl,
					'endloop': el, 'rate': rate, 'original_pitch': op,
					'correction': corr, 'link': link, 'type': stype})
		off += 46
	return out


def _build_zones(bags, gens, starts):
	result = []
	for s, e in starts:
		entity = []
		for bi in range(s, e):
			entity.append(list(gens[bags[bi][0]:bags[bi + 1][0]]))
		result.append(entity)
	return result


def _starts(table, total):
	out = []
	for i in range(len(table) - 1):
		out.append((table[i]['bag'], table[i + 1]['bag']))
	return out


def read_sf2(path):
	with open(path, 'rb') as f:
		data = f.read()
	if data[0:4] != b'RIFF' or data[8:12] != b'sfbk':
		raise ValueError("Not a SoundFont 2.01 file")
	offset = 12
	points = []
	presets = []
	instruments = []
	samples = []
	pbags = []
	pgens = []
	ibags = []
	igen = []
	while offset + 8 <= len(data):
		cid = data[offset:offset + 4]
		csize = struct.unpack_from('<I', data, offset + 4)[0]
		cdata = data[offset + 8:offset + 8 + csize]
		offset += 8 + csize + (csize & 1)
		if cid != b'LIST':
			continue
		ltype = cdata[0:4]
		lo = 4
		while lo + 8 <= len(cdata):
			sid = cdata[lo:lo + 4]
			ssize = struct.unpack_from('<I', cdata, lo + 4)[0]
			sdata = cdata[lo + 8:lo + 8 + ssize]
			lo += 8 + ssize + (ssize & 1)
			if ltype == b'sdta' and sid == b'smpl':
				n = len(sdata) // 2
				points = list(struct.unpack('<%dh' % n, sdata[:n * 2]))
			elif ltype == b'pdta':
				if sid == b'phdr':
					presets = _parse_phdr(sdata)
				elif sid == b'pbag':
					pbags = _parse_pbag(sdata)
				elif sid == b'pgen':
					pgens = _parse_pgen(sdata)
				elif sid == b'inst':
					instruments = _parse_inst(sdata)
				elif sid == b'ibag':
					ibags = _parse_pbag(sdata)
				elif sid == b'igen':
					igen = _parse_pgen(sdata)
				elif sid == b'shdr':
					samples = _parse_shdr(sdata)
	if not presets or not instruments or not samples or not pbags or not ibags:
		raise ValueError("a pdta table is missing or has no terminal record")
	pz = _build_zones(pbags, pgens, _starts(presets, len(pbags)))
	iz = _build_zones(ibags, igen, _starts(instruments, len(ibags)))
	# The terminal records close the last entries' ranges and are not entries themselves.
	presets, instruments, samples = presets[:-1], instruments[:-1], samples[:-1]
	for i in range(len(presets)):
		presets[i]['zones'] = pz[i]
	for i in range(len(instruments)):
		instruments[i]['zones'] = iz[i]
	return {'points': points, 'presets': presets, 'instruments': instruments, 'samples': samples}


def _get_gen(zone, oper):
	for o, a in zone:
		if o == oper:
			return a
	return None


def _get_range(zone, gzone, oper):
	v = _get_gen(zone, oper)
	if v is not None:
		return (v & 0xFF, (v >> 8) & 0xFF)
	if gzone is not None:
		v = _get_gen(gzone, oper)
		if v is not None:
			return (v & 0xFF, (v >> 8) & 0xFF)
	return (0, 127)


def _split_zones(zones, marker):
	if not zones:
		return None, []
	first = zones[0]
	if not first or first[-1][0] != marker:
		gz = first
		rz = [z for z in zones[1:] if any(o == marker for o, _ in z)]
		return gz, rz
	gz = None
	rz = [z for z in zones if any(o == marker for o, _ in z)]
	return gz, rz


def _inst_val(zone, gz, oper):
	v = _get_gen(zone, oper)
	if v is not None:
		return v
	if gz is not None:
		v = _get_gen(gz, oper)
		if v is not None:
			return v
	if oper == G_SCALE_TUNING:
		return DEF_SCALE_TUNING
	if oper == G_OVERRIDING_ROOT_KEY:
		return DEF_ROOT_KEY
	if oper == G_KEYNUM:
		return DEF_KEYNUM
	if oper == G_VELOCITY:
		return DEF_VELOCITY
	if oper == G_RELEASE_VOL_ENV:
		return DEF_TIMECENTS
	return 0


def _preset_val(zone, gz, oper):
	v = _get_gen(zone, oper)
	if v is not None:
		return v
	if gz is not None:
		v = _get_gen(gz, oper)
		if v is not None:
			return v
	return 0


def zones(sf2, bank, program, key, velocity):
	presets = sf2['presets']
	instruments = sf2['instruments']
	samples = sf2['samples']
	preset = None
	for p in presets:
		if p['bank'] == bank and p['preset'] == program:
			preset = p
			break
	if preset is None:
		return None
	pgz, pzones = _split_zones(preset['zones'], G_INSTRUMENT)
	gkr = _get_range(pgz, None, G_KEY_RANGE) if pgz is not None else (0, 127)
	gvr = _get_range(pgz, None, G_VEL_RANGE) if pgz is not None else (0, 127)
	result = []
	for pz in pzones:
		kr = _get_range(pz, pgz, G_KEY_RANGE)
		vr = _get_range(pz, pgz, G_VEL_RANGE)
		if not (kr[0] <= key <= kr[1] and vr[0] <= velocity <= vr[1]):
			continue
		ii = _get_gen(pz, G_INSTRUMENT)
		if ii is None or ii < 0 or ii >= len(instruments):
			continue
		inst = instruments[ii]
		igz, izones = _split_zones(inst['zones'], G_SAMPLEID)
		ikr = _get_range(igz, None, G_KEY_RANGE) if igz is not None else (0, 127)
		ivr = _get_range(igz, None, G_VEL_RANGE) if igz is not None else (0, 127)
		for iz in izones:
			ikr2 = _get_range(iz, igz, G_KEY_RANGE)
			ivr2 = _get_range(iz, igz, G_VEL_RANGE)
			if not (ikr2[0] <= key <= ikr2[1] and ivr2[0] <= velocity <= ivr2[1]):
				continue
			si = _get_gen(iz, G_SAMPLEID)
			if si is None or si < 0 or si >= len(samples):
				continue
			smp = samples[si]
			g0 = _inst_val(iz, igz, G_START_ADDENS)
			g1 = _inst_val(iz, igz, G_END_ADDENS)
			g2 = _inst_val(iz, igz, G_STARTLOOP_ADDENS)
			g3 = _inst_val(iz, igz, G_ENDLOOP_ADDENS)
			g4 = _inst_val(iz, igz, G_STARTADDENS)
			g12 = _inst_val(iz, igz, G_ENDADDENS)
			g45 = _inst_val(iz, igz, G_STARTLOOPADDENS)
			g50 = _inst_val(iz, igz, G_ENDLOOPADDENS)
			g54 = _inst_val(iz, igz, G_SAMPLEMODES)
			g58 = _inst_val(iz, igz, G_OVERRIDING_ROOT_KEY)
			g46 = _inst_val(iz, igz, G_KEYNUM)
			g47 = _inst_val(iz, igz, G_VELOCITY)
			g51 = _inst_val(iz, igz, G_COARSE_TUNE)
			g52 = _inst_val(iz, igz, G_FINE_TUNE)
			g56 = _inst_val(iz, igz, G_SCALE_TUNING)
			g48 = _inst_val(iz, igz, G_INITIAL_ATTENUATION)
			g17 = _inst_val(iz, igz, G_PAN)
			g38 = _inst_val(iz, igz, G_RELEASE_VOL_ENV) + _preset_val(pz, pgz, G_RELEASE_VOL_ENV)
			for op in PRESET_ADD:
				g17 += _preset_val(pz, pgz, G_PAN) if op == G_PAN else 0
				g48 += _preset_val(pz, pgz, G_INITIAL_ATTENUATION) if op == G_INITIAL_ATTENUATION else 0
				g51 += _preset_val(pz, pgz, G_COARSE_TUNE) if op == G_COARSE_TUNE else 0
				g52 += _preset_val(pz, pgz, G_FINE_TUNE) if op == G_FINE_TUNE else 0
				g56 += _preset_val(pz, pgz, G_SCALE_TUNING) if op == G_SCALE_TUNING else 0
			start = smp['start'] + g0 + 32768 * g4
			end = smp['end'] + g1 + 32768 * g12
			loop_start = smp['startloop'] + g2 + 32768 * g45
			loop_end = smp['endloop'] + g3 + 32768 * g50
			sm = g54 & 3
			if sm == 2:
				sm = 0
			if 0 <= g58 <= 127:
				rk = g58
			elif 0 <= smp['original_pitch'] <= 127:
				rk = smp['original_pitch']
			else:
				rk = 60
			zk = g46 if 0 <= g46 <= 127 else key
			zv = g47 if 0 <= g47 <= 127 else velocity
			tune = g51 * 100 + g52 + smp['correction']
			result.append({
				'sample': si, 'start': start, 'end': end,
				'loop_start': loop_start, 'loop_end': loop_end,
				'sample_modes': sm, 'root_key': rk, 'key': zk, 'velocity': zv,
				'tune': tune, 'scale_tuning': g56,
				'attenuation': max(0, min(1440, g48)),
				'pan': max(-500, min(500, g17)), 'rate': smp['rate'],
				'release': _release_samples(g38),
			})
	return result


# The SCSP's output rate (ST-077-R2 p. 10), and microseconds in a second for the tempo map (SMF 1.0's tempo is in
# microseconds per quarter note, 500000 when the file sets none).
SCSP_RATE = 44100
MICROSECONDS = 1000000
TEMPO_DEFAULT = 500000
# General MIDI's percussion channel (10, 9 from 0), whose notes SoundFont players take from bank 128.
PERCUSSION_CHANNEL = 9
PERCUSSION_BANK = 128
# The controllers read at a note-on (MIDI 1.0) and what a channel starts with (General MIDI).
CC_BANK, CC_VOLUME, CC_PAN, CC_EXPRESSION = 0, 7, 10, 11
VOLUME_DEFAULT, EXPRESSION_DEFAULT, PAN_CENTRE = 100, 127, 64
MIDI_MAX = 127
# The song format's rule for TL: each step 1/16 of the halving TL bit 4 is (ST-077-R2 p. 72, Table 4.18), 255 the most.
TL_STEPS_PER_HALVING = 16
TL_MAX = 255
CENTIBELS_PER_DECADE = 200
# The song format's rule for DIPAN: 3 dB a step, 15 steps the side silent; 0x10 the left half (ST-077-R2 p. 86,
# Table 4.28). The SoundFont's pan is -500 to 500 (0.1 %).
DIPAN_STEP_DB = 3
DIPAN_STEPS_MAX = 15
DIPAN_LEFT = 0x10
SF2_PAN_RANGE = 500
CENTS_OCTAVE = 1200


# The SCSP's envelope as the console runs it (docs/decisions.md, 26-11-2026, #202), with KRS off as satasset writes it:
# at rate R the attenuation moves a step every 2^(13 - R/2) samples for even R, 2/3 of the even rate below for odd R,
# 1FH as fast as 1EH, 00H never; a whole fall is its 1024 steps. A zone's release (releaseVolEnv, timecents, the time
# of a whole fall) is the RR whose whole fall is nearest by ratio (the song format's rule, #202).
EG_STEPS = 1024
EG_SLOWEST_SHIFT = 13
EG_RATE_FASTEST_FALL = 0x1E
EG_RATE_MAX = 0x1F


def _step_samples(r):
	r = min(r, EG_RATE_FASTEST_FALL)
	if r & 1:
		return Fraction(2, 3) * _step_samples(r - 1)
	return Fraction(2) ** (EG_SLOWEST_SHIFT - r // 2)


def _release_samples(timecents):
	"""The samples a zone's release takes to end after its key off (#208): a whole fall at its RR, the longest the
	release takes (from the loudest, as a key off past a sustain at DL 0 finds it)."""
	want = SCSP_RATE * 2 ** (timecents / CENTS_OCTAVE)
	best = None
	for r in range(1, EG_RATE_MAX + 1):
		d = abs(math.log(float(EG_STEPS * _step_samples(r)) / want))
		if best is None or d < best[0]:
			best = (d, r)
	return EG_STEPS * _step_samples(best[1])


def _tl(gain):
	if gain <= 0:
		return TL_MAX
	return max(0, min(TL_MAX, round(-TL_STEPS_PER_HALVING * math.log2(gain))))


def _steps(x):
	if x >= 1:
		return DIPAN_STEPS_MAX
	return min(DIPAN_STEPS_MAX, round(-20 * math.log10(1 - x) / DIPAN_STEP_DB))


def _dipan(p):
	p = max(-1.0, min(1.0, p))
	if p > 0:
		return _steps(p)
	if p < 0 and _steps(-p) > 0:
		return DIPAN_LEFT | _steps(-p)
	return 0


# What changes a sounding note (#203, MIDI 1.0 and General MIDI): RPN select (101 the MSB, 100 the LSB, 7 bits each),
# data entry (6 the MSB, 38 the LSB) for the selected RPN, RPN 0 the pitch bend's range (its MSB the semitones, its LSB
# the cents; 2 semitones until it is set, General MIDI's), 0x3FFF no RPN; the sustain pedal (64), down from 64 on; the
# bend 14 bits, 8192 the centre.
CC_DATA_ENTRY_MSB, CC_DATA_ENTRY_LSB, CC_SUSTAIN, CC_RPN_LSB, CC_RPN_MSB = 6, 38, 64, 100, 101
RPN_BITS = 7
RPN_LOW_MASK = (1 << RPN_BITS) - 1
RPN_PITCH_BEND_RANGE = 0
RPN_NONE = 0x3FFF
SUSTAIN_DOWN = 64
BEND_CENTRE = 8192
BEND_SEMITONES_DEFAULT = 2
CENTS_SEMITONE = 100
# OCT is 4-bit two's complement, -8 to 7, and FNS 10 bits, 1024 steps in the octave (ST-077-R2 p. 73).
OCT_MIN, OCT_MAX = -8, 7
FNS_ONE = 1024


def _slot_word(ratio):
	"""The slot's (OCT, FNS) for a rate ratio (ST-077-R2 p. 73: 2^OCT * (1024 + FNS) / 1024), FNS rounded half to even,
	OCT clamped to its range: a change is written only when this differs (#203)."""
	oct_ = math.floor(math.log2(ratio))
	fns = round((ratio / 2 ** oct_ - 1) * FNS_ONE)
	if fns == FNS_ONE:
		oct_, fns = oct_ + 1, 0
	if oct_ < OCT_MIN:
		return OCT_MIN, 0
	if oct_ > OCT_MAX:
		return OCT_MAX, FNS_ONE - 1
	return oct_, fns


def expected(mid_path, sf2_path):
	"""What every note of the .mid asks the SCSP for, with the .sf2's zones: see the module's docstring. And what
	changes a note while it sounds (#203): "changes", every pitch bend, fade and pan as it reaches each (note, zone)
	then sounding, in the order they come."""
	smf = read_smf(mid_path)
	sf2 = read_sf2(sf2_path)
	ppq = smf["ppq"]
	points = sf2["points"]
	# The tempo map: (tick, microseconds before it, tempo), from every track's tempo events.
	tempos = sorted((e[0], e[5]) for t in smf["tracks"] for e in t if e[1] == "tempo")
	segments = [(0, 0, TEMPO_DEFAULT)]
	for tick, tempo in tempos:
		t0, us, tp = segments[-1]
		if tick == t0:
			segments[-1] = (t0, us, tempo)
		else:
			segments.append((tick, us + (tick - t0) * tp, tempo))

	def time(tick):
		t0, us, tp = [s for s in segments if s[0] <= tick][-1]
		return Fraction((us + (tick - t0) * tp) * SCSP_RATE, ppq * MICROSECONDS)

	def gain_of(z, ch):
		return (z["velocity"] / MIDI_MAX) ** 2 * (volume[ch] / MIDI_MAX) ** 2 * (expression[ch] / MIDI_MAX) ** 2 \
			* 10 ** (-z["attenuation"] / CENTIBELS_PER_DECADE)

	def place_of(z, ch):
		return _dipan(z["pan"] / SF2_PAN_RANGE + (pan[ch] - PAN_CENTRE) / PAN_CENTRE)

	def bend_of(ch):
		return (bend[ch] - BEND_CENTRE) * (bend_semitones[ch] * CENTS_SEMITONE + bend_cents[ch]) / BEND_CENTRE

	def ratio_of(z, ch):
		cents = z["scale_tuning"] * (z["key"] - z["root_key"]) + z["tune"] + bend_of(ch)
		return 2 ** (cents / CENTS_OCTAVE) * z["rate"] / SCSP_RATE

	events = sorted(((e[0], ti, i, e) for ti, t in enumerate(smf["tracks"]) for i, e in enumerate(t)))
	end_tick = max(e[0] for t in smf["tracks"] for e in t if e[1] == "end")
	bank = [0] * 16
	program = [0] * 16
	volume = [VOLUME_DEFAULT] * 16
	expression = [EXPRESSION_DEFAULT] * 16
	pan = [PAN_CENTRE] * 16
	bend = [BEND_CENTRE] * 16
	bend_semitones = [BEND_SEMITONES_DEFAULT] * 16
	bend_cents = [0] * 16
	rpn = [RPN_NONE] * 16
	sustain = [False] * 16
	# every note: [track, channel, key, velocity, on_tick, off_tick, entries, held]; an entry is the dict that goes in
	# "notes", made at the note-on so a change can point at it, with its zone and its current words.
	notes = []
	changes = []
	unplayed = 0

	def end(n, tick):
		n[5] = tick
		n[7] = False

	def sounding(ch, tick):
		"""The entries of channel ch's notes still sounding at tick: their key down, the pedal holding them, or in their
		release until it ends (#208). Which of them another note's key on takes the voice from is the record's to say
		(song_analysis.py): the reference doesn't give voices."""
		t = time(tick)
		return [en for n in notes if n[1] == ch for en in n[6]
			if n[5] is None or t < time(n[5]) + en["zone"]["release"]]

	def pitch_changes(ch, tick):
		for en in sounding(ch, tick):
			r = ratio_of(en["zone"], ch)
			w = _slot_word(r)
			if w != en["_word"]:
				en["_word"] = w
				changes.append({"note": en, "tick": tick, "time": time(tick), "kind": "pitch", "ratio": r})

	def level_changes(ch, tick):
		for en in sounding(ch, tick):
			tl, dipan = _tl(gain_of(en["zone"], ch)), place_of(en["zone"], ch)
			if (tl, dipan) != en["_level"]:
				en["_level"] = (tl, dipan)
				changes.append({"note": en, "tick": tick, "time": time(tick), "kind": "level", "tl": tl, "dipan": dipan})

	for tick, ti, _, e in events:
		kind, ch, d1, d2 = e[1], e[2], e[3], e[4]
		if kind == "program":
			program[ch] = d1
		elif kind == "pitch_bend":
			bend[ch] = e[5]
			pitch_changes(ch, tick)
		elif kind == "control":
			if d1 == CC_BANK:
				bank[ch] = d2
			elif d1 in (CC_VOLUME, CC_EXPRESSION, CC_PAN):
				if d1 == CC_VOLUME:
					volume[ch] = d2
				elif d1 == CC_EXPRESSION:
					expression[ch] = d2
				else:
					pan[ch] = d2
				level_changes(ch, tick)
			elif d1 == CC_RPN_MSB:
				rpn[ch] = (rpn[ch] & RPN_LOW_MASK) | (d2 << RPN_BITS)
			elif d1 == CC_RPN_LSB:
				rpn[ch] = (rpn[ch] & ~RPN_LOW_MASK) | d2
			elif d1 in (CC_DATA_ENTRY_MSB, CC_DATA_ENTRY_LSB) and rpn[ch] == RPN_PITCH_BEND_RANGE:
				if d1 == CC_DATA_ENTRY_MSB:
					bend_semitones[ch] = d2
				else:
					bend_cents[ch] = d2
				pitch_changes(ch, tick)
			elif d1 == CC_SUSTAIN:
				down = d2 >= SUSTAIN_DOWN
				if sustain[ch] and not down:
					# The pedal's release ends the notes it held.
					for n in notes:
						if n[7] and n[1] == ch:
							end(n, tick)
				sustain[ch] = down
		elif kind == "note_on":
			b = PERCUSSION_BANK if ch == PERCUSSION_CHANNEL else bank[ch]
			zs = zones(sf2, b, program[ch], d1, d2)
			entries = []
			if not zs:
				unplayed += 1
			for z in zs or []:
				loop = z["sample_modes"] in (1, 3) and z["loop_end"] > z["loop_start"]
				if loop:
					data = points[z["start"]:z["loop_end"] + 1]
					data[-1] = points[z["loop_start"]]
					lsa, lea = z["loop_start"] - z["start"], z["loop_end"] - z["start"]
				else:
					data = points[z["start"]:z["end"]]
					lsa, lea = 0, len(data) - 1
				r = ratio_of(z, ch)
				tl, dipan = _tl(gain_of(z, ch)), place_of(z, ch)
				entries.append({"zone": z, "ratio": r, "tl": tl, "dipan": dipan, "loop": loop, "data": data, "lsa": lsa,
					"lea": lea, "track": ti, "channel": ch, "key": d1, "velocity": d2, "on_tick": tick,
					"on_time": time(tick), "_word": _slot_word(r), "_level": (tl, dipan)})
			notes.append([ti, ch, d1, d2, tick, None, entries, False])
		elif kind == "note_off":
			# The earliest note of the same track, channel and key whose key is still down is released: it ends, or
			# with the pedal down goes on, held, until the pedal's release (#203).
			for n in notes:
				if n[5] is None and not n[7] and n[0] == ti and n[1] == ch and n[2] == d1:
					if sustain[ch]:
						n[7] = True
					else:
						end(n, tick)
					break
	out = []
	for ti, ch, key, vel, on, off, entries, held in notes:
		off = end_tick if off is None else off
		for en in entries:
			en["off_tick"] = off
			en["off_time"] = time(off)
			del en["_word"], en["_level"]
			out.append(en)
	out.sort(key=lambda n: (n["on_time"], n["track"], n["key"]))
	# A change reaches a note in its release too (#208), a change at the time it ends included: at one time the key
	# offs go first, then the key ons, then the changes.
	return {"ppq": ppq, "tracks": len(smf["tracks"]), "notes": out, "length": time(end_tick), "unplayed": unplayed,
		"changes": changes}
