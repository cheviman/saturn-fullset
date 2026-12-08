"""
Name:         song_analysis.py
Description:  The analysis of the sequence test (#107), which song.py runs: every note of song.mid, as
              song_reference.py reads it with song.sf2, must key a slot on in the native emulator's record of the
              SCSP's key ons and offs (chevoz_headless --scsp-keys, #200) within a tick of its time, with the pitch,
              level, place, loop and sample the files ask for, and key it off within a tick of its end; a tempo set
              while the song plays scales the times after it, and a track turned off has its sounding note keyed off
              and none keyed on until it is on again. What changes a sounding note (#203): every pitch bend, fade and
              pan the reference works out must reach the slot of its note in the tick it is due in (the record's
              "set" lines), its release included until the slot's release ends (the record's "end" lines) or
              another note takes the slot (#208), and no other change may. With a stereo feed playing beside the
              song (#17) the same holds, and latencies() gives how far into its tick each key on and off came.
Version:      0.4.1
Created:      25-11-2026
Modified:     07-12-2026 (#515: the ticks' phase from the driver's set lines too)
Author:       Sebastian Toyos

The reference is the .mid and the .sf2 read by song_reference.py, the SCSP's manual for the slot's words, and the
song format's clock (scsp/song.h): never satasset's output nor an earlier run of the emulator.
"""

import math
import struct

# The driver's clock (scsp/song.h): timer A's request every 256 samples, never reloaded, so the ticks are 256 samples
# apart from the first; at each tick the driver executes the events due, those whose time the ticks before it reached,
# one after the other. So a note's key on (and off) comes in the tick it is due in, before the next tick: that is the
# check, with the ticks' phase taken from the record (every line comes after its tick, the first a few samples after).
TICK = 256
# The SCSP's output rate (ST-077-R2 p. 10).
RATE = 44100
# A frame of the native's NTSC field in samples, for the windows where a command the program sent at a frame takes
# effect: about 735 (a frame pushes 735 samples, audio_out.h); the window is wide enough not to care about its fraction.
FRAME_SAMPLES = 735
# The commands take effect within this many frames of the one the program sent them at: the frame's own, the
# driver's next pass, the next tick; the program counts its frames from its own loop, the emulator from power on.
COMMAND_FRAMES = 3
# The rate a slot plays at is 2^OCT * (1024 + FNS) / 1024 (ST-077-R2 p. 73): FNS rounds the asked rate to 1/1024 of
# the octave, half of it at most.
PITCH_TOLERANCE = 1.0 / 2048 + 1e-9
# Silence: the largest sample of the mix in a window with nothing playing.
SILENCE = 1e-4

# The slot's words in --scsp-keys's record (ST-077-R2 p. 25, Figure 4.2), and their bits: the positions are the ones
# sdk/sound/slot.h writes (the emulator's _decodeSlot; Figure 4.2's columns are lost in our copy, //?).
W_CONTROL, W_SA_LO, W_LSA, W_LEA, W_LEVEL, W_PITCH, W_DIRECT = 0, 1, 2, 3, 6, 8, 11
SA_HI_MASK = 0x000F		# $00 bits 3-0: SA[19:16] (p. 37)
PCM8B_BIT = 4			# $00 bit 4 (p. 37, Table 4.13)
LPCTL_SHIFT, LPCTL_MASK = 5, 0x3	# $00 bits 6-5 (p. 38, Table 4.14): 1 the normal loop
TL_MASK = 0x00FF		# $0C bits 7-0 (p. 72)
OCT_SHIFT, OCT_MASK, OCT_SIGN = 11, 0xF, 0x8	# $10 bits 14-11, two's complement (p. 73)
FNS_MASK = 0x03FF		# $10 bits 9-0
DISDL_SHIFT, DISDL_MASK = 13, 0x7	# $16 bits 15-13 (p. 86, Table 4.27)
DIPAN_SHIFT, DIPAN_MASK = 8, 0x1F	# $16 bits 12-8 (p. 86, Table 4.28)
DISDL_FULL = 7

# The song image's header in sound RAM (scsp/song.h): VOICES and TRACKS words.
H_VOICES, H_TRACKS = 0x04, 0x06

# The program's results (sdk/tests/song/main.c), uint32_t words in VDP2 VRAM bank 2.
RES = dict(magic=0, test=1, free_before=2, err_load=3, song_addr=4, song_size=5, voices=6, tracks=7, free_after=8,
	frame_play=9, frame_change1=10, frame_change2=11, err_play=12, err_change1=13, err_change2=14, sent=15, phase=16,
	frame_now=17, done=18, feed_err=19, frame_feed=20, feed_underruns=21)
MAGIC = 0x534E4731
PHASE_DONE = 0x00D0D0D0
EVENT_NONE = 0xFFFFFFFF
RESULTS_WORDS = 22

# The tests (main.c): the frames after the play the program sends its other commands at, the tempo and the track.
TEMPO_FRAMES = 240
TEMPO_FAST = 0x0180 / 0x0100
TRACK_OFF_FRAMES = 200
TRACK_ON_FRAMES = 300
TRACK_LEAD = 1
# Test 5 (#17): the play, and the feed's open (a command a channel) and start (one for both).
SENT = {1: 1, 2: 2, 3: 3, 4: 0, 5: 4}
# Test 5's feed (main.c): its first slot; the song's voices must stay below it.
FEED_SLOT = 30


# --scsp-keys's kinds of line: a key on, a key off, a sounding slot's pitch, level or place written (#203), and a
# released slot's release ended (#208).
KINDS = ("on", "off", "set", "end")

# The driver's key on (sdk/sound/driver.c, slot_key_on) writes the slot's $0C (TL), $10 (OCT, FNS) and $16 (DISDL,
# DIPAN), then its control word with KYONEX, and nothing between: on a slot still in its release, the record has
# those three as set lines right before the key on. They are the key on's, not a change.
KEY_ON_SETS = 3


def parse_keys(text):
	"""--scsp-keys's lines: frame, sample, kind (on, off or set), slot and the 16 words."""
	out = []
	for line in text.splitlines():
		f = line.split()
		if len(f) != 20 or f[2] not in KINDS:
			raise ValueError("a --scsp-keys line of %d fields, kind %r: %r" % (len(f), f[2] if len(f) > 2 else None, line))
		out.append({"frame": int(f[0]), "sample": int(f[1]), "kind": f[2], "on": f[2] == "on", "slot": int(f[3]),
			"words": [int(w, 16) for w in f[4:]]})
	return out


def decode(words):
	"""The slot's fields a note sets, from its words (ST-077-R2 p. 35-38, 72-73, 86)."""
	oct_ = (words[W_PITCH] >> OCT_SHIFT) & OCT_MASK
	if oct_ & OCT_SIGN:
		oct_ -= OCT_MASK + 1
	fns = words[W_PITCH] & FNS_MASK
	return {"sa": ((words[W_CONTROL] & SA_HI_MASK) << 16) | words[W_SA_LO],
		"pcm8b": (words[W_CONTROL] >> PCM8B_BIT) & 1, "lpctl": (words[W_CONTROL] >> LPCTL_SHIFT) & LPCTL_MASK,
		"lsa": words[W_LSA], "lea": words[W_LEA], "tl": words[W_LEVEL] & TL_MASK,
		"ratio": 2.0 ** oct_ * (1024 + fns) / 1024, "disdl": (words[W_DIRECT] >> DISDL_SHIFT) & DISDL_MASK,
		"dipan": (words[W_DIRECT] >> DIPAN_SHIFT) & DIPAN_MASK}


def results_of(vram):
	return struct.unpack_from(">%dI" % RESULTS_WORDS, vram, 0)


def song_lines(keys, res):
	"""The song's key ons (a slot of its voices keyed on with a sample inside the song's image), and the offs, the
	sets (#203) and the ends (#208) of those slots from the first of them on; the sets a key on writes itself
	(KEY_ON_SETS) left out."""
	addr, size, voices = res[RES["song_addr"]], res[RES["song_size"]], res[RES["voices"]]
	ons = [k for k in keys if k["on"] and k["slot"] < voices and addr <= decode(k["words"])["sa"] < addr + size]
	if not ons:
		return [], [], [], []
	first = ons[0]["sample"]
	own = set()
	for i, k in enumerate(keys):
		if k["on"]:
			j = i - 1
			while j >= 0 and i - j <= KEY_ON_SETS and keys[j]["kind"] == "set" and keys[j]["slot"] == k["slot"]:
				own.add(j)
				j -= 1
	offs = [k for k in keys if k["kind"] == "off" and k["slot"] < voices and k["sample"] >= first]
	sets = [k for i, k in enumerate(keys) if k["kind"] == "set" and k["slot"] < voices and k["sample"] >= first
		and i not in own]
	ends = [k for k in keys if k["kind"] == "end" and k["slot"] < voices and k["sample"] >= first]
	return ons, offs, sets, ends


def due_tick(t, change=None, scale=1.0):
	"""The tick (0 the first) an event at song time t (samples at the tempo as written) is due in: the first whose song
	time reached t. Every tick adds TICK samples of song time, scale * TICK from tick `change` on (the tempo set
	between ticks change - 1 and change)."""
	if change is None or t <= change * TICK:
		return math.ceil(t / TICK)
	return change + math.ceil((t - change * TICK) / (TICK * scale))


def latencies(keys, vram):
	"""Where each of the song's key ons and offs falls in its tick, in samples after the tick (#17): the 68000 polls
	timer A's request (scsp/song.h), so this is how long its loop took to come back to the song. In the record's order,
	with the slot and whether it is a key on."""
	res = results_of(vram)
	ons, offs, sets, _ = song_lines(keys, res)
	if not ons:
		return []
	origin = ons[0]["sample"]
	tick0 = origin + tick_phase(ons + offs + sets, origin)
	return [((k["sample"] - tick0) % TICK, k["slot"], k["on"]) for k in sorted(ons + offs, key=lambda k: (k["sample"], k["slot"]))]


def tick_phase(lines, origin):
	"""Where the ticks fall against the first line: right before the first line after the longest stretch of a tick
	where no line falls, the lines read modulo a tick (none comes before its tick, so the stretch before a tick has
	none). Until 05-12-2026 it was the earliest place within half a tick of the first line, which holds only while
	every line comes less than half a tick after its own: with a feed playing beside the song (#17) they spread over
	more, and a chord late in its tick was read as the next one's.

	The lines are every one the driver writes at a tick: the key ons and offs and the sets (#203), never the ends,
	which the chip makes on its own (#208). Until 07-12-2026 they were the key ons and offs alone, but a key on's line
	comes three register writes after a lone pitch change's would (KEY_ON_SETS: TL, OCT/FNS and DISDL/DIPAN, then the
	control word): with the 68000 at sample grain against the SH-2s too (#515), song_play's earliest key on or off
	came 2 samples after timer A's request and a pitch change 1 sample after it (a probe of the request, 07-12-2026),
	so the phase from the key ons and offs put that change in the tick before its own."""
	places = sorted({(k["sample"] - origin) % TICK for k in lines})
	gaps = [((places[(i + 1) % len(places)] - places[i]) % TICK or TICK, places[(i + 1) % len(places)])
		for i in range(len(places))]
	after = max(gaps)[1]
	return after - TICK if after > TICK // 2 else after


def match(notes, ons, offs, sound_ram, tick0, due, cut=None):
	"""Every expected note against a key on in its due tick, and its key off in its own; returns the failures. due(t) is
	the tick a song time is due in, tick0 the first tick's sample; cut, for the track test, (sample, track) of the
	track off: a note of that track sounding then ends there."""
	fails = []
	free = list(ons)
	# Where each note's key on and off were found, for match_changes (#203): this run's, never an earlier one's.
	for n in notes:
		n.pop("slot", None)
		n.pop("on_sample", None)
		n.pop("off_sample", None)
	for n in notes:
		want = tick0 + due(n["on_time"]) * TICK
		hit = None
		for k in free:
			if not want <= k["sample"] < want + TICK:
				continue
			d = decode(k["words"])
			data = list(struct.unpack_from(">%dh" % (d["lea"] + 1), sound_ram, d["sa"])) if d["sa"] + 2 * (d["lea"] + 1) <= len(sound_ram) else None
			if (abs(d["ratio"] / n["ratio"] - 1) <= PITCH_TOLERANCE and d["tl"] == n["tl"] and d["dipan"] == n["dipan"]
					and d["disdl"] == DISDL_FULL and d["pcm8b"] == 0 and d["lpctl"] == (1 if n["loop"] else 0)
					and d["lsa"] == n["lsa"] and d["lea"] == n["lea"] and data == list(n["data"])):
				hit = k
				break
		if hit is None:
			fails.append("track %d key %d at MIDI tick %d (driver tick %d): no key on in it with its pitch %.6f, TL %d, "
				"DIPAN 0x%02X and sample" % (n["track"], n["key"], n["on_tick"], due(n["on_time"]), n["ratio"], n["tl"],
				n["dipan"]))
			continue
		free.remove(hit)
		end = tick0 + due(n["off_time"]) * TICK
		window = (0, TICK)
		if cut is not None and n["track"] == cut[1] and hit["sample"] < cut[0] < end:
			end = cut[0]
			window = (-FRAME_SAMPLES * COMMAND_FRAMES, FRAME_SAMPLES * COMMAND_FRAMES)
		off = next((k for k in offs if k["slot"] == hit["slot"] and k["sample"] >= hit["sample"]), None)
		n["slot"], n["on_sample"] = hit["slot"], hit["sample"]
		n["off_sample"] = off["sample"] if off is not None else None
		if off is None or not window[0] <= off["sample"] - end < window[1]:
			fails.append("track %d key %d at MIDI tick %d: key off at sample %s, expected in the tick at %d (from the "
				"first tick)" % (n["track"], n["key"], n["on_tick"], None if off is None else off["sample"] - tick0,
				end - tick0))
	for k in free:
		fails.append("a key on nobody asked for: slot %d at sample %d from the first tick" % (k["slot"], k["sample"] - tick0))
	return fails


def match_changes(changes, notes, sets, ends, tick0, due):
	"""What changes a sounding note (#203): every change of the reference whose note is among notes and keyed on in
	this run must have a set line on that note's slot, in the tick the change is due in, with the pitch (pitch) or the
	TL and DIPAN (level) it asks for; and every set line on the song's slots must be one of them: a LEVEL writes TL and
	then DIPAN, two lines, so the lines in the matched one's tick on that slot are its.

	A change reaches its note in its release too (#208), until the slot's release ends (its end line: a change due in
	the tick the release ends in, or later, need not come, as the slot may be silent before the driver writes it) or
	another note takes the slot: a change at or after that note's time is the other note's to have or not, and a line
	on the slot from that note's key on is never the first note's. Returns the failures."""
	fails = []
	used = set()
	ids = {id(n) for n in notes}
	# Each keyed note's taker: the next note keyed on its slot in this run.
	taker = {}
	by_slot = {}
	for n in notes:
		if "slot" in n:
			by_slot.setdefault(n["slot"], []).append(n)
	for slot_notes in by_slot.values():
		slot_notes.sort(key=lambda n: n["on_sample"])
		for a, b in zip(slot_notes, slot_notes[1:]):
			taker[id(a)] = b
	for c in changes:
		n = c["note"]
		if id(n) not in ids or "slot" not in n:
			continue
		t = taker.get(id(n))
		if t is not None and c["time"] >= t["on_time"]:
			continue
		until = t["on_sample"] if t is not None else math.inf
		end = None
		if n.get("off_sample") is not None:
			end = next((k["sample"] for k in ends if k["slot"] == n["slot"] and n["off_sample"] <= k["sample"] < until),
				None)
		want = tick0 + due(c["time"]) * TICK
		hit = None
		for i, k in enumerate(sets):
			if k["slot"] != n["slot"] or not want <= k["sample"] < want + TICK or k["sample"] >= until:
				continue
			d = decode(k["words"])
			if c["kind"] == "pitch":
				ok = abs(d["ratio"] / c["ratio"] - 1) <= PITCH_TOLERANCE
			else:
				ok = d["tl"] == c["tl"] and d["dipan"] == c["dipan"] and d["disdl"] == DISDL_FULL
			if ok:
				hit = k
				break
		if hit is None and end is not None and end < want + TICK:
			continue
		if hit is None:
			what = ("pitch %.6f" % c["ratio"]) if c["kind"] == "pitch" else ("TL %d, DIPAN 0x%02X" % (c["tl"], c["dipan"]))
			fails.append("track %d key %d (MIDI tick %d): its change at MIDI tick %d (driver tick %d) to %s didn't reach its "
				"slot %d in that tick" % (n["track"], n["key"], n["on_tick"], c["tick"], due(c["time"]), what, n["slot"]))
			continue
		for i, k in enumerate(sets):
			if k["slot"] == n["slot"] and want <= k["sample"] < want + TICK and k["sample"] < until:
				used.add(i)
	for i, k in enumerate(sets):
		if i not in used:
			fails.append("a change nobody asked for: slot %d at sample %d from the first tick" % (k["slot"], k["sample"] - tick0))
	return fails


def check_results(test, res, sound_ram):
	fails = []
	want = {"magic": MAGIC, "test": test, "err_load": 0, "phase": PHASE_DONE, "sent": SENT[test], "done": SENT[test],
		"err_play": 0 if test != 4 else EVENT_NONE}
	for k, v in want.items():
		if k == "err_play" and test == 4:
			continue
		if res[RES[k]] != v:
			fails.append("result %s is 0x%X, expected 0x%X" % (k, res[RES[k]], v))
	addr = res[RES["song_addr"]]
	voices, tracks = struct.unpack_from(">HH", sound_ram, addr + H_VOICES)
	if (voices, tracks) != (res[RES["voices"]], res[RES["tracks"]]):
		fails.append("the image in sound RAM has %d voices and %d tracks, the load said %d and %d" % (voices, tracks,
			res[RES["voices"]], res[RES["tracks"]]))
	if test == 5:
		# The feed (#17): keyed on before the song's play, with no error, never ran out, and on slots the song
		# doesn't use.
		if res[RES["feed_err"]] != 0:
			fails.append("the feed's alloc, open or start failed: %d" % (res[RES["feed_err"]] - (1 << 32)))
		if res[RES["frame_feed"]] == EVENT_NONE or res[RES["frame_feed"]] > res[RES["frame_play"]]:
			fails.append("the feed was keyed on at frame 0x%X, the song played at %d: the feed must play first"
				% (res[RES["frame_feed"]], res[RES["frame_play"]]))
		if res[RES["feed_underruns"]] != 0:
			fails.append("the feed ran out %d times: it must play all along" % res[RES["feed_underruns"]])
		if res[RES["voices"]] > FEED_SLOT:
			fails.append("the song's %d voices reach the feed's slot %d" % (res[RES["voices"]], FEED_SLOT))
	if res[RES["free_before"]] - res[RES["free_after"]] != (res[RES["song_size"]] + 3) & ~3:
		fails.append("the load took %d bytes of sound RAM for a %d-byte song" % (res[RES["free_before"]] -
			res[RES["free_after"]], res[RES["song_size"]]))
	return fails


def loudest(audio, start, end):
	l, r = audio
	return max((max(abs(x) for x in l[start:end]), max(abs(x) for x in r[start:end]))) if end > start else 0.0


def analyse(test, ref, keys, sound_ram, vram, audio, expect=None):
	"""Every check of one run; returns the failures. expect is the test whose expectations the run is held to (the
	run's own unless a control of the check gives another)."""
	expect = expect or test
	if expect == 5:
		# The song as written, with a feed beside it (#17).
		expect = 1
	res = results_of(vram)
	fails = check_results(test, res, sound_ram)
	ons, offs, sets, ends = song_lines(keys, res)
	notes = ref["notes"]
	changes = ref.get("changes", [])
	if expect == 4:
		if ons or sets:
			fails.append("the control keyed %d of the song's notes on and changed %d" % (len(ons), len(sets)))
		tail = len(audio[0]) - FRAME_SAMPLES * 600
		if loudest(audio, max(tail, 0), len(audio[0])) > SILENCE:
			fails.append("the control is not silent in its last 600 frames")
		return fails
	if not ons:
		return fails + ["no note of the song keyed on"]
	origin = ons[0]["sample"]
	tick0 = origin + tick_phase(ons + offs + sets, origin)
	length = ref["length"]
	if expect == 1:
		fails += match(notes, ons, offs, sound_ram, tick0, due_tick)
		fails += match_changes(changes, notes, sets, ends, tick0, due_tick)
	elif expect == 2:
		# The tempo took effect at a tick in the window of the frame the program sent it: every tick before it adds a
		# tick of song time, every one from it 1.5.
		lo = (TEMPO_FRAMES - COMMAND_FRAMES) * FRAME_SAMPLES // TICK
		hi = (TEMPO_FRAMES + COMMAND_FRAMES) * FRAME_SAMPLES // TICK + 1
		best = None
		for k in range(lo, hi + 1):
			due = lambda t, c=k: due_tick(t, c, TEMPO_FAST)
			f = match(notes, ons, offs, sound_ram, tick0, due)
			f += match_changes(changes, notes, sets, ends, tick0, due)
			if best is None or len(f) < len(best):
				best = f
			if not f:
				break
		fails += best
		length = lo * TICK + (length - lo * TICK) / TEMPO_FAST
	elif expect == 3:
		off_lo = origin + (TRACK_OFF_FRAMES - COMMAND_FRAMES) * FRAME_SAMPLES
		off_hi = origin + (TRACK_OFF_FRAMES + COMMAND_FRAMES) * FRAME_SAMPLES
		on_lo = origin + (TRACK_ON_FRAMES - COMMAND_FRAMES) * FRAME_SAMPLES
		on_hi = origin + (TRACK_ON_FRAMES + COMMAND_FRAMES) * FRAME_SAMPLES
		lead = [n for n in notes if n["track"] == TRACK_LEAD]
		for n in lead:
			t = origin + n["on_time"]
			if off_lo <= t <= off_hi or on_lo <= t <= on_hi:
				fails.append("the test's frames put the lead's note at tick %d in a command's window" % n["on_tick"])
		kept = [n for n in notes if n["track"] != TRACK_LEAD or origin + n["on_time"] < off_lo or origin + n["on_time"] > on_hi]
		# The note the track off cut: the lead's last before the window, still sounding in it.
		cut_notes = [n for n in lead if origin + n["on_time"] < off_lo and origin + n["off_time"] > off_hi]
		if len(cut_notes) != 1:
			fails.append("%d of the lead's notes sound through the track off's window, the test is built for 1" % len(cut_notes))
		cut_off = next((k for k in offs if any(origin + n["on_time"] <= k["sample"] for n in cut_notes)
			and off_lo <= k["sample"] <= off_hi), None)
		cut = ((cut_off["sample"] if cut_off else (off_lo + off_hi) // 2), TRACK_LEAD)
		fails += match(kept, ons, offs, sound_ram, tick0, due_tick, cut)
		fails += match_changes(changes, kept, sets, ends, tick0, due_tick)
	if loudest(audio, origin, origin + int(length)) <= SILENCE:
		fails.append("the audio is silent while the song plays")
	return fails
