#!/usr/bin/env python3
"""
Name:         video_play.py
Description:  The video player (issue #400, codec/video_play.h) on the native emulator: makes videos with ffmpeg and
              satvideo, builds sdk/tests/video_play's discs, which play them, and checks the screen of every emulated
              frame against the PC's decoder, the sound that came out against the file's, and where in the sound each
              picture appeared.
Version:      0.4.0
Created:      22-12-2026
Modified:     24-12-2026 (0.4.0: the disc film, #1024);
              24-12-2026 (0.3.0: the disc trips, #1022); 24-12-2026 (0.2.0: the discs other, busy and pal, #984);
              22-12-2026
Author:       Sebastian Toyos

The videos are made here: ffmpeg's testsrc2, whose counter and moving pattern make every frame different, and noise for
the sound, so a place in the output is one place in the sound. The checks, each from outside the program:

1. The screen. Every emulated frame's picture (--frame-hashes) from the first of the video's is one of the file's
   frames as satvideo decodes it, or the back screen while nothing plays; the frames come in order, so none is torn,
   mixed or repeated out of turn. A frame shown is compared whole: its 320x224 pixels and its palette.
2. The sound (--audio), sample for sample, as audio_stream.py checks a stream: the file's decoded samples in order, a
   silence only where the player counts an underrun.
3. The sync. Frame n's time is sample n * 44100 / 15 of the source's sound. Its place in the file's sound is measured
   by correlating the source with the file's decoded sound, so a sound moved in the file is seen; the output where
   that sample came out is found by 2; and the frame's picture must appear within LIMIT_MS of it.
4. The figures the player counted: no late frame, none skipped, no underrun, every frame shown, where there must be.
5. "other" reads another file while the video plays: its data is the file's, the sound goes on without a gap, and the
   picture, which stops while the program waits for the drive, is on time again after it. "trips" is the same with one
   read of more than the video can have ahead, and the least ring the player asks for (#1022). "film" is the same with
   a FILM movie (codec/film.h, #1024), one of whose reads is of a file far from it: its sound without a gap, the reads'
   data, and by the program's count no picture shown past its end but the first after each read.
6. "busy" asks for a stream while the video plays, and for the video while a stream does: both must be told they are
   busy, and what played must go on. The video is checked whole, as "play"'s.
7. "pal" is "play" on a PAL console: the EUR BIOS, whatever --bios says.

The controls, each of which passes only when the check it's for fails for its own reason:
    --control late    the disc whose reads come late, checked as one whose don't: the sound's silences must fail it.
    --control shift   the video made with its sound SHIFT_MS later than the source's: the sync must fail.
    --control other   a byte of the other file changed on the disc only: the read's data must fail.
    --control busy    the stream asked for with the video ended: the answer, which isn't busy, must fail.
    --control film    a byte of the file far from the movie changed on the disc only: that read's data must fail.
    --control pal     the disc of a PAL console run on an NTSC one: the field's standard must fail.

    py sdk/tests/video_play.py <repository's build of the sdk> [--disc NAME]...
        [--control late|shift|other|film|busy|pal] [--build-only] [--keep FOLDER] [--emulator native|PATH]
        [--config INI] [--bios us|eur|jp|PATH] [--bios-dir DIR]

The disc "console" runs only when asked (--disc console): 20 s of a picture with noise, which takes all of the rate,
played by the master and then by both SH-2, with the figures on the screen; it takes some minutes to encode.

It needs ffmpeg on PATH; satvideo is taken from the build's SATURN_HOST_TOOLS. --build-only leaves the discs for a
console.
"""

import argparse
import os
import shutil
import struct
import subprocess
import sys
import tempfile
import wave
from pathlib import Path

import audio_stream
import buildlog
import buildtree
import framecheck
import pieces
import sgl_cpk
from audio_codecs import Run, read_header
from audio_hash import parse_wav
from frt_perf import read_cache

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "tools" / "tests"))
import qoa_ref  # noqa: E402

RATE = 44100
CHANNELS = 2
# The picture's KB a second: with the sound's 35, what a console's 2x drive leaves margin for (video_play's notes).
KBPS = 170
# How far from its time in the sound a picture may appear: a field and a half, the player's half field and the
# emulator's frame.
LIMIT_MS = 25.0
# The same on PAL, whose field is 20 ms.
LIMIT_PAL_MS = 30.0
# After an underrun's silence, for the time the drive and the feed take to fill again, frames may be this late: the
# player counts them.
CATCH_UP_S = 4.0
CATCH_UP_MS = 100.0
SHIFT_MS = 100.0
# The disc film's reads: after each the picture that was waiting may be shown past its end.
FILM_READS = 3
NOISE = 12000
SEED = 400
SECTOR = 2048
# The frames each disc runs: it reaches main() near frame 855 with the US BIOS.
DISCS = {"play": 1500, "cpus": 1500, "slave": 1500, "rgb": 1500, "stop": 1780, "late": 2400, "broken": 2100,
	"console": 3900, "other": 1900, "busy": 1600, "free": 1600, "pal": 1500, "trips": 2600, "film": 2600}
# The console's disc takes minutes of the PC to encode.
ON_REQUEST = ("console",)
# Only for its control.
FOR_CONTROL = ("free",)
# The answers of the calls (codec/stream.h, codec/video_play.h), as the record's words.
OK, BUSY = 0, 0xFFFFFFFA
# The player's states and figures, as video_play.h has them.
STATES = ("stopped", "starting", "playing", "ended", "failed")
STATS = ("frame", "frames", "shown", "late", "skipped", "late_max_us", "underruns", "silent_blocks", "waits",
	"sectors_ahead_min", "samples_ahead_min", "sectors", "read_again")
VDP2_VRAM_BANK_SIZE = 0x20000
# The back screen's colour, RGB1555(1, 0, 0, 8), as the native shows it: each of 5 bits times 8.
BACK = bytes((0, 0, 64, 255))


def noise(count, seed):
	lcg = audio_stream.Lcg(seed)
	return [lcg.next(2 * NOISE) - NOISE for _ in range(count)]


def video_make(ffmpeg, satvideo, folder, name, frames, h, delay=0, picture="", colours="p8"):
	"""A video of so many frames, its sound delay samples later than the source's: the file and the source's left."""
	samples = frames * RATE // h["FPS"]
	sides = [noise(samples, SEED + c) for c in range(CHANNELS)]
	wav = folder / f"{name}.wav"
	with wave.open(str(wav), "wb") as w:
		w.setnchannels(CHANNELS)
		w.setsampwidth(2)
		w.setframerate(RATE)
		moved = [([0] * delay + side)[:samples] for side in sides]
		w.writeframes(struct.pack(f"<{samples * CHANNELS}h", *(v for pair in zip(*moved) for v in pair)))
	movie = folder / f"{name}.mkv"
	Run.out(ffmpeg, "-v", "error", "-y", "-f", "lavfi", "-i",
		f"testsrc2=size={h['WIDTH']}x{h['HEIGHT']}:rate={h['FPS']}:duration={frames / h['FPS']}{picture}", "-i", wav,
		"-c:v", "ffv1",
		"-c:a", "pcm_s16le", movie)
	file = folder / f"{name}.svid"
	Run.out(satvideo, "encode", movie, file, "--format", colours, "--rate", KBPS)
	return file, sides[0]


def film_make(ffmpeg, folder, h, file):
	"""The FILM movie in file, near the drive's rate, with ffmpeg's encoder and muxer as sgl_cpk.py: its sound."""
	frames, rate = h["FILM_FRAMES"], RATE // h["FILM_STEP"]
	sound = noise(frames * rate // h["FPS"], SEED)
	pcm = folder / "film.s16"
	pcm.write_bytes(struct.pack(f"<{len(sound)}h", *sound))
	Run.out(ffmpeg, "-v", "error", "-y", "-f", "lavfi", "-i", f"testsrc2=size={h['FILM_WIDTH']}x{h['FILM_HEIGHT']}:"
		f"rate={h['FPS']}:duration={frames / h['FPS']},noise=alls=40:allf=t", "-f", "s16le", "-ar", rate, "-ac", 1,
		"-i", pcm, *sgl_cpk.CODEC, *sgl_cpk.TWO, "-c:a", "pcm_s16be_planar", "-f", "film_cpk", file)
	print(f"film: {file.stat().st_size * h['FPS'] / frames / SECTOR:.0f} sectors a second")
	return sound


def other_bytes(first, sectors, h):
	"""The other files' words, from their first."""
	words = sectors * SECTOR // 4
	return bytearray(struct.pack(f">{words}I", *((n * h["OTHER_STEP"] + first) & 0xFFFFFFFF for n in range(words))))


def chunks_of(data):
	"""A video file's chunks: (offset, first frame, frames, sound bytes)."""
	at, sectors = SECTOR, struct.unpack_from(">H", data, 36)[0]
	while sectors:
		magic, first, frames, _, size, next_sectors, sound_at, sound_size = struct.unpack_from(">4sIHHHHII", data, at)
		if magic != b"SVCK" or size != sectors:
			raise RuntimeError(f"a chunk at {at} is not one")
		yield at, first, frames, data[at + sound_at:at + sound_at + sound_size]
		at += sectors * SECTOR
		sectors = next_sectors


def fnv(data):
	h = 0x811C9DC5
	for b in data:
		h = ((h ^ b) * 0x01000193) & 0xFFFFFFFF
	return h


class Video:
	"""What the PC knows of a video: each frame's hash as the screen shows it, and its sound."""
	# The outputs each sample of the sound takes.
	step = 1

	def __init__(self, satvideo, folder, file, source, h):
		data = file.read_bytes()
		rgb = folder / f"{file.stem}.rgb"
		Run.out(satvideo, "decode", file, "--rgb", rgb)
		pixels = rgb.read_bytes()
		rgb.unlink()
		size = h["WIDTH"] * h["HEIGHT"]

		def picture(n):
			out = bytearray(b"\xff" * (4 * size))
			one = pixels[n * 3 * size:(n + 1) * 3 * size]
			for c in range(3):
				# The VDP2 has 5 bits of each, and the native shows each times 8.
				out[c::4] = bytes(v & 0xF8 for v in one[c::3])
			return fnv(out)

		self.hashes = pieces.run(f"{file.stem}'s frames", range(len(pixels) // (3 * size)), picture, 16)
		sound = b"".join(c[3] for c in chunks_of(data))
		samples = struct.unpack_from(">I", data, 24)[0]
		rate, channels, values = qoa_ref.decode(b"qoaf" + struct.pack(">I", samples) + sound)
		if (rate, channels) != (RATE, CHANNELS):
			raise RuntimeError(f"{file.name}: its sound is {channels} channels at {rate} Hz")
		self.sides = (values[0::2], values[1::2])
		# Where the source's sample is in the file's sound: the delay that correlates best.
		start, count = 20000, 600
		window = source[start:start + count]
		self.delta = max(range(-8000, 8001),
			key=lambda d: sum(a * b for a, b in zip(window, self.sides[0][start + d:start + d + count])))


class Film:
	"""What the PC knows of a FILM movie: its sound, which is PCM, the same on both sides."""
	def __init__(self, source, h):
		self.step = h["FILM_STEP"]
		self.sides = (source, source)


class Disc:
	"""A disc's run: its record, its screens and its sound."""
	def __init__(self, run, cue, frames, folder, h):
		folder.mkdir(parents=True, exist_ok=True)
		wav, hashes = folder / "audio.wav", folder / "frames.txt"
		for path in (wav, hashes):
			path.unlink(missing_ok=True)
		code, _, stderr = framecheck.run_emulator(run, cue, frames, folder / "frame.png", None, folder / "dump",
			extra_args=["--audio", str(wav), "--frame-hashes", str(hashes)])
		if code not in (0, 1) or not wav.is_file() or not hashes.is_file():
			raise RuntimeError(f"{cue.name}, {frames} frames (exit {code}): {stderr[-1000:]}")
		vram = (folder / "dump" / "vdp2-vram.bin").read_bytes()
		offset = h["RECORD_BANK"] * VDP2_VRAM_BANK_SIZE + h["RECORD_OFFSET"]
		self.words = struct.unpack_from(f">{h['RECORD_WORDS']}I", vram, offset)
		self.h, self.frames = h, frames
		if self.words[h["W_MAGIC"]] != h["MAGIC"]:
			raise RuntimeError(f"{cue.name} left no record in {frames} frames")
		data = parse_wav(wav)
		values = struct.unpack(f"<{len(data) // 4}f", data)
		self.sides = (values[0::2], values[1::2])
		self.screens = [int(line.split()[1], 16) for line in hashes.read_text().splitlines() if line.strip()]
		# The outputs of an emulated frame.
		self.per_frame = len(self.sides[0]) / frames

	def play(self, n):
		words = self.words[self.h["W_PLAY"] + n * self.h["W_PLAY_WORDS"]:]
		state = words[self.h["P_STATE"]]
		figures = dict(zip(STATS, words[self.h["P_STATS"]:]))
		return STATES[state] if state < len(STATES) else str(state), words[self.h["P_FIELDS"]], figures

	def check_done(self, plays):
		h = self.h
		fails = []
		if self.words[h["W_DONE"]] != h["DONE"]:
			fails.append(f"not done in {self.frames} frames")
		if self.words[h["W_FAILED"]]:
			fails.append(f"main.c:{self.words[h['W_FAILED']]} failed")
		if self.words[h["W_PLAYS"]] != plays:
			fails.append(f"{self.words[h['W_PLAYS']]} plays, not {plays}")
		return fails


def screen_runs(disc, video, back):
	"""The video's plays as the screen showed them: a list of plays, each [(emulated frame, video frame)] at each frame
	change; and what fails."""
	number = {value: n for n, value in enumerate(video.hashes)}
	if len(number) != len(video.hashes):
		return [], ["two of the video's frames look the same"]
	plays, current = [], None
	for e, value in enumerate(disc.screens):
		n = number.get(value)
		if n is None:
			if current is not None:
				if value != back:
					return plays, [f"screen at frame {e}: not a frame of the video's, after its frame {current[-1][1]}"]
				plays.append(current)
				current = None
		elif current is None:
			current = [(e, n)]
		elif n != current[-1][1]:
			if n < current[-1][1]:
				return plays, [f"screen at frame {e}: the video's frame {n} after its frame {current[-1][1]}"]
			current.append((e, n))
	if current is not None:
		plays.append(current)
	return plays, []


def sound_segments(disc, video, plays):
	"""Where each play's sound came out: for each, [(output, sample, count)], and the silences in it."""
	player = audio_stream.Player(disc)
	total, size = len(disc.sides[0]), len(video.sides[0])
	found, fails = [], []
	# A sound that begins silent (the control's, moved) is found by its first sample that isn't.
	quiet = NOISE // 8
	lead = next(i for i in range(size) if abs(video.sides[0][i]) > quiet or abs(video.sides[1][i]) > quiet)
	# The same threshold at the output, by the manual's level math, so that both find the same sample.
	loud = quiet * audio_stream.gain_expected(audio_stream.LEVEL_TL)
	for p in range(plays):
		if lead:
			# The quiet the codec made of the silence isn't nothing: past it, to where the sound is loud.
			while player.at < total and max(abs(disc.sides[0][player.at]), abs(disc.sides[1][player.at])) <= loud:
				player.at += 1
		fail = player.begin([side[lead:] for side in video.sides], video.step)
		if fail:
			return found, [f"play {p}: {fail}"]
		start = player.at - lead * video.step
		done = lead + player.match(video.sides, lead, size - lead, video.step, audio_stream.ATTACK)
		segments, silences = [(start, 0, done)], []
		while done < size and player.at < total:
			where = player.at
			length = player.silence_skip()
			if length < audio_stream.SILENCE_RUN:
				player.at = where
				# A stopped play's slots fade out as they are keyed off: past that, before the next play.
				if p + 1 < plays:
					player.sound_skip()
				break
			# With more than one output a sample, those from the silence to the first sample are heard before it.
			for at in range(player.at, player.at + video.step):
				player.at = at
				more = player.match(video.sides, done, size - done, video.step)
				if more >= 64:
					break
			if more < 64:
				# Another play's start, or the end.
				player.at = at
				break
			silences.append((done, length))
			segments.append((at, done, more))
			done += more
		found.append((segments, silences, done))
	return found, fails


def output_of(segments, sample):
	for start, first, count in segments:
		if first <= sample < first + count:
			return start + sample - first
	return None


def check_sync(disc, video, shown, segments, play, fps):
	"""Each frame's picture against its sample's output: what fails. In the CATCH_UP_S after a silence, the limit is
	CATCH_UP_MS."""
	limit = LIMIT_PAL_MS if disc.words[disc.h["W_PAL"]] else LIMIT_MS
	errors = []
	for e, n in shown:
		at = output_of(segments, max(0, n * RATE // fps + video.delta))
		if at is None:
			continue
		after = any(0 <= at - start < CATCH_UP_S * RATE for start, _, _ in segments[1:])
		errors.append(((e * disc.per_frame - at) * 1000.0 / RATE, n, CATCH_UP_MS if after else limit))
	if not errors:
		return [f"play {play}: no frame's time was found in the sound"]
	print(f"  play {play}: {len(shown)} frames on the screen; from their time in the sound "
		f"{min(x[0] for x in errors):+.1f} to {max(x[0] for x in errors):+.1f} ms, mean "
		f"{sum(x[0] for x in errors) / len(errors):+.1f} ms")
	past = [x for x in errors if abs(x[0]) > x[2]]
	if past:
		worst = max(past, key=lambda x: abs(x[0]))
		return [f"play {play}: {len(past)} frames past their limit; frame {worst[1]} appeared {worst[0]:+.1f} ms from "
			f"its time in the sound, past {worst[2]} ms"]
	return []


def check_whole(disc, video, play, shown, sound, fps):
	"""A play to the end, with nothing late: what fails."""
	state, _, figures = disc.play(play)
	count = len(video.hashes)
	segments, silences, done = sound
	fails = []
	if state != "ended":
		fails.append(f"play {play}: {state}, not ended")
	want = {"frames": count, "shown": count, "late": 0, "skipped": 0, "underruns": 0}
	for name, value in want.items():
		if figures[name] != value:
			fails.append(f"play {play}: {name} {figures[name]}, not {value}")
	if [n for _, n in shown] != list(range(count)):
		fails.append(f"play {play}: {len(set(n for _, n in shown))} of the {count} frames were on the screen")
	if silences or done != len(video.sides[0]):
		fails.append(f"play {play}: {done} of {len(video.sides[0])} samples in order, silences {silences}")
	return fails + check_sync(disc, video, shown, segments, play, fps)


def check_reads(disc, count, sound, samples, underruns):
	"""The reads of another file while the disc's one play goes on, and that play: what fails."""
	h = disc.h
	state, _, figures = disc.play(0)
	_, silences, done = sound
	fails = []
	reads = {h["TRIPS"]: (h["TRIPS_SECTORS"],), h["FILM"]: (h["OTHER_SHORT"], h["OTHER_LONG"], h["OTHER_LONG"])}.get(
		disc.words[h["W_DISC"]], (h["OTHER_SHORT"], h["OTHER_LONG"]))
	for n, sectors in enumerate(reads):
		answer, wrong, us, after = disc.words[h["W_OTHER"] + n * h["W_OTHER_WORDS"]:][:h["W_OTHER_WORDS"]]
		after = STATES[after] if after < len(STATES) else str(after)
		print(f"  read {n}: {sectors} sectors in {us / 1000:.0f} ms, answer {answer}, {wrong} words wrong; the video "
			f"{after}")
		if answer != OK or wrong or after != "playing":
			fails.append(f"read {n}: answer {answer}, {wrong} words that aren't the file's, the video {after}")
	if state != "ended" or figures["shown"] + figures["skipped"] != count:
		fails.append(f"play 0: {state}, shown {figures['shown']} and skipped {figures['skipped']} of {count}")
	if silences or underruns or done != samples:
		fails.append(f"play 0: {done} of {samples} samples in order, {underruns} underruns, silences {silences}")
	return fails


def check_other(disc, video, shown, sound, fps):
	"""The video with another file read while it plays: what fails."""
	segments = sound[0]
	fails = check_reads(disc, len(video.hashes), sound, len(video.sides[0]), disc.play(0)[2]["underruns"])
	# A read's frames, held while it lasts, are past their time: the ones on time are looked at, before and after.
	late = [e for e, n in shown if (at := output_of(segments, max(0, n * RATE // fps + video.delta))) is not None and
		(e * disc.per_frame - at) * 1000.0 / RATE > LIMIT_MS]
	print(f"  play 0: {len(shown)} frames on the screen, {len(late)} past {LIMIT_MS:.0f} ms, all in "
		f"{(late[-1] - late[0] + 1) if late else 0} frames of the emulator")
	return fails, late


def check_busy(disc):
	"""What the calls were told: what fails."""
	h = disc.h
	words = disc.words[h["W_BUSY"]:]
	fails = []
	for name, word, want in (("the stream asked for while the video played was told", h["BUSY_STREAM_ANSWER"], BUSY),
			("the video went on", h["BUSY_VIDEO_ON"], 1), ("the stream alone was told", h["BUSY_STREAM_ALONE"], OK),
			("the video asked for while the stream played was told", h["BUSY_VIDEO_ANSWER"], BUSY),
			("the stream went on", h["BUSY_STREAM_ON"], 1)):
		value = struct.unpack(">i", struct.pack(">I", words[word]))[0]
		print(f"  {name}: {value}")
		if words[word] != want:
			fails.append(f"{name} {value}, not {struct.unpack('>i', struct.pack('>I', want))[0]}")
	return fails


def check_film(disc, film, h):
	"""The movie with other files read while it plays: what fails."""
	sounds, fails = sound_segments(disc, film, 1)
	if not sounds:
		return fails
	# The player's own underruns aren't public: a silence in the sound is one.
	fails += check_reads(disc, h["FILM_FRAMES"], sounds[0], len(film.sides[0]), len(sounds[0][1]))
	late = disc.play(0)[2]["late"]
	if late > FILM_READS:
		fails.append(f"play 0: {late} pictures shown past their end, more than one for each read")
	return fails


def check(name, disc, videos, h):
	back = fnv(BACK * (h["WIDTH"] * h["HEIGHT"]))
	fps = h["FPS"]
	video = videos[{"late": "LONG", "other": "LONG", "console": "CONSOLE", "rgb": "RGB",
		"trips": "TRIPS", "film": "FILM"}.get(name, "VIDEO")]
	plays = {"stop": 2, "broken": 3, "console": 2}.get(name, 1)
	fails = disc.check_done(plays)
	for p in range(plays):
		state, fields, figures = disc.play(p)
		words = disc.words[h["W_PLAY"] + p * h["W_PLAY_WORDS"]:]
		print(f"  play {p}: {state} after {fields} fields; " + ", ".join(f"{k} {v}" for k, v in figures.items())
			+ f"; update {words[h['P_US_SUM']] // max(fields, 1)} us a field, {words[h['P_US_MAX']]} the longest")
	if name == "film":
		return fails + check_film(disc, video, h)
	shown, more = screen_runs(disc, video, back)
	fails += more
	if name == "broken":
		# The damaged files' frames are the video's too, as far as they go: three runs of the screen.
		for p in range(2):
			state, fields, _ = disc.play(p)
			if state != "failed" or fields >= h["FIELDS_MAX"]:
				fails.append(f"play {p}: {state} after {fields} fields, not failed")
	if len(shown) != plays:
		return fails + [f"the screen showed {len(shown)} plays, not {plays}"]
	sounds, more = sound_segments(disc, video, plays)
	fails += more
	if len(sounds) != plays:
		return fails
	if name == "console":
		return fails + [f for p in range(plays) for f in check_whole(disc, video, p, shown[p], sounds[p], fps)]
	if name == "broken":
		return fails + check_whole(disc, video, 2, shown[2], sounds[2], fps)
	if name == "stop":
		first = [n for _, n in shown[0]]
		print(f"  play 0: stopped after frame {first[-1]}")
		if first != list(range(len(first))) or not 0 < len(first) < len(video.hashes):
			fails.append(f"play 0: {len(first)} frames before the stop")
		fails += check_sync(disc, video, shown[0], sounds[0][0], 0, fps)
		return fails + check_whole(disc, video, 1, shown[1], sounds[1], fps)
	if name in ("other", "trips"):
		return fails + check_other(disc, video, shown[0], sounds[0], fps)[0]
	if name in ("busy", "free"):
		fails += check_busy(disc)
	if name == "pal" and not disc.words[h["W_PAL"]]:
		fails.append("the field isn't PAL's")
	if name == "late":
		state, _, figures = disc.play(0)
		segments, silences, done = sounds[0]
		if state != "ended" or done != len(video.sides[0]):
			fails.append(f"play 0: {state}, {done} of {len(video.sides[0])} samples")
		if figures["underruns"] == 0 or len(silences) != figures["underruns"]:
			fails.append(f"play 0: {figures['underruns']} underruns counted, silences {silences}: the drive held "
				"must make one")
		if figures["shown"] + figures["skipped"] != len(video.hashes) or len(shown[0]) != figures["shown"]:
			fails.append(f"play 0: shown {figures['shown']} and skipped {figures['skipped']} of {len(video.hashes)}, "
				f"{len(shown[0])} on the screen")
		print(f"  play 0: silences {silences}")
		return fails + check_sync(disc, video, shown[0], segments, 0, fps)
	return fails + check_whole(disc, video, 0, shown[0], sounds[0], fps)


def main():
	parser = argparse.ArgumentParser(description="The video player on the native emulator (issue #400).")
	parser.add_argument("build", help="the repository's build of the sdk (its CMakeCache.txt)")
	parser.add_argument("--disc", action="append", choices=[n for n in DISCS if n not in FOR_CONTROL], help="only this disc")
	parser.add_argument("--control", choices=["late", "shift", "other", "film", "busy", "pal"])
	parser.add_argument("--build-only", action="store_true", help="build the discs and stop: for a console")
	parser.add_argument("--keep", metavar="FOLDER", help="build and run in this folder and keep it")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()
	try:
		run = None if args.build_only else framecheck.resolve_run(args)
	except ValueError as e:
		print(f"video_play: {e}")
		return 2
	if run is not None:
		if run.kind != "native":
			print("video_play: --audio and --frame-hashes need the native emulator")
			return 2
		print(f"emulator: {run}")

	cache = Path(args.build).resolve() / "CMakeCache.txt"
	if not cache.is_file():
		print(f"not found: {cache}")
		return 1
	entries = read_cache(cache)
	for name in ("CMAKE_HOME_DIRECTORY", "CMAKE_TOOLCHAIN_FILE", "CMAKE_GENERATOR", "SATURN_HOST_TOOLS"):
		if not entries.get(name):
			print(f"FAIL: {name} not in CMakeCache.txt")
			return 1
	ffmpeg = shutil.which("ffmpeg")
	satvideo = shutil.which("satvideo", path=entries["SATURN_HOST_TOOLS"])
	if ffmpeg is None or satvideo is None:
		print("video_play: no ffmpeg on PATH, or no satvideo in the build's host tools")
		return 2

	sdk = Path(entries["CMAKE_HOME_DIRECTORY"])
	project = sdk / "tests" / "video_play"
	h = read_header(project / "video_play_test.h", "AVT")
	cmake = os.environ.get("CMAKE") or entries.get("CMAKE_COMMAND") or "cmake"
	names = args.disc or [n for n in DISCS if n not in ON_REQUEST + FOR_CONTROL]
	if args.control:
		names = [{"shift": "play", "busy": "free"}.get(args.control, args.control)]
	pal = None
	if run is not None and "pal" in names:
		# A PAL console is its BIOS's.
		args.bios = "eur" if args.control != "pal" else args.bios
		try:
			pal = framecheck.resolve_run(args)
		except ValueError as e:
			print(f"video_play: the disc pal: {e}")
			return 2
	keep = Path(args.keep).resolve() if args.keep else None
	base = keep or Path(tempfile.mkdtemp(prefix="janus-video-play-"))
	failures = []
	try:
		files = base / "files"
		files.mkdir(parents=True, exist_ok=True)
		delay = int(SHIFT_MS * RATE / 1000) if args.control == "shift" else 0
		# The long one has noise, so that it takes all of its rate and a held drive runs out of it.
		noisy = ",noise=alls=40:allf=t"
		made = {"VIDEO": video_make(ffmpeg, satvideo, base, "video", h["FRAMES"], h, delay),
			"LONG": video_make(ffmpeg, satvideo, base, "long", h["LONG_FRAMES"], h, picture=noisy)}
		if "rgb" in names:
			made["RGB"] = video_make(ffmpeg, satvideo, base, "rgb", h["FRAMES"], h, colours="rgb555")
		if "trips" in names:
			made["TRIPS"] = video_make(ffmpeg, satvideo, base, "trips", h["TRIPS_FRAMES"], h, picture=noisy)
		if "console" in names:
			made["CONSOLE"] = video_make(ffmpeg, satvideo, base, "console", h["CONSOLE_FRAMES"], h, picture=noisy)
			print(f"console video: {made['CONSOLE'][0].stat().st_size * h['FPS'] / h['CONSOLE_FRAMES'] / 1024:.0f} "
				"KB/s with its sound")
		for name, (file, _) in made.items():
			shutil.copyfile(file, files / f"{name}.SVD")
		data = bytearray((files / "VIDEO.SVD").read_bytes())
		offsets = [c[0] for c in chunks_of(bytes(data))]
		(files / "CUT.SVD").write_bytes(bytes(data[:offsets[len(offsets) // 2] + SECTOR]))
		data[offsets[len(offsets) // 2]] ^= 0xFF
		(files / "BROKEN.SVD").write_bytes(bytes(data))

		data = other_bytes(h["OTHER_FIRST"], h["TRIPS_SECTORS"], h)
		if args.control == "other":
			# In the middle of the long read.
			data[h["OTHER_LONG"] * SECTOR // 2] ^= 0xFF
		(files / "OTHER.BIN").write_bytes(bytes(data))
		if "film" in names:
			film = Film(film_make(ffmpeg, base, h, files / "FILM.CPK"), h)
			data = other_bytes(h["OTHER_FIRST"] + 1, h["OTHER_LONG"], h)
			if args.control == "film":
				data[len(data) // 2] ^= 0xFF
			(files / "FAR.BIN").write_bytes(bytes(data))
			with open(files / "MID.BIN", "wb") as f:
				f.truncate(h["FILM_MID"] * SECTOR)
		# The stream's file is the video's own sound.
		data = (files / "VIDEO.SVD").read_bytes()
		(files / "SONG.QOA").write_bytes(b"qoaf" + data[24:28] + b"".join(c[3] for c in chunks_of(data)))

		configure = [cmake, "-S", str(project), "-B", str(base / "build"), "-G", entries["CMAKE_GENERATOR"],
			"--toolchain", entries["CMAKE_TOOLCHAIN_FILE"], f"-DSATURN_SDK={sdk.as_posix()}",
			"-DSATURN_BUILD_SAMPLES=OFF", "-DSATURN_BUILD_TESTS=OFF", f"-DAVT_FILES={files.as_posix()}",
			f"-DAVT_DISCS={';'.join(names)}"]
		for name in ("CMAKE_MAKE_PROGRAM", "CMAKE_BUILD_TYPE", "SATURN_HOST_TOOLS", "SATURN_TOOLCHAIN", "LIBYAUL_IP_DIR",
				"SATURN_M68K_TOOLCHAIN"):
			if entries.get(name):
				configure.append(f"-D{name}={entries[name]}")
		configure += buildtree.janus_args(entries["CMAKE_CACHEFILE_DIR"], configure)
		for cmd in (configure, [cmake, "--build", str(base / "build")]):
			r = subprocess.run(cmd, capture_output=True, text=True)
			if r.returncode:
				print(buildlog.command_failure(cmd, r))
				return 1
		if args.build_only:
			print("\n".join(f"video_play: {base / 'build' / f'video_play_{n}.cue'}" for n in names))
			return 0

		videos = {name: Video(satvideo, base, files / f"{name}.SVD", source, h) for name, (_, source) in made.items()
			if name != "LONG" or "late" in names or "other" in names}
		print("sound's place in the file: " + ", ".join(f"{n} {v.delta:+d} samples" for n, v in videos.items()))
		if "film" in names:
			videos["FILM"] = film
		for name in names:
			disc = Disc(pal if name == "pal" else run, base / "build" / f"video_play_{name}.cue", DISCS[name], base / f"run-{name}", h)
			print(f"{name}:")
			if args.control == "late":
				got = check("play", disc, {"VIDEO": videos["LONG"]}, h)
				if not any("silences" in f for f in got):
					failures.append(f"the control late didn't fail for the silences: {got}")
				else:
					print("ok: the drive held fails the check of a play that isn't late: " + "; ".join(got))
			elif args.control == "shift":
				got = check(name, disc, videos, h)
				if not any("from its time in the sound" in f for f in got):
					failures.append(f"the control shift didn't fail the sync: {got}")
				else:
					print("ok: the sound moved fails the sync: " + "; ".join(got))
			elif args.control:
				got = check(name, disc, videos, h)
				reason = {"other": "read 1: answer 0, 1 words", "film": "read 2: answer 0, 1 words",
					"busy": "the stream asked for while the video played was told",
					"pal": "the field isn't PAL's"}[args.control]
				if not any(reason in f for f in got):
					failures.append(f"the control {args.control} didn't fail for its reason: {got}")
				else:
					print(f"ok: the control {args.control} fails its check: " + "; ".join(got))
			else:
				failures += [f"{name}: {f}" for f in check(name, disc, videos, h)]
	except (RuntimeError, OSError, ValueError) as e:
		print(f"FAIL: {e}")
		return 1
	finally:
		if not keep:
			shutil.rmtree(base, ignore_errors=True)
	for f in failures:
		print(f"FAIL: {f}")
	print("video_play: " + ("checks failed" if failures else "passed"))
	return 1 if failures else 0


if __name__ == "__main__":
	sys.exit(main())
