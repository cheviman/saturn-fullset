#!/usr/bin/env python3
"""
Name:         pcm_stream.py
Description:  A stream of samples with nothing to decode (#1265, codec/stream.h's pcm) on the native emulator: makes the
              sounds, converts them with satasset's pcmfile, builds sdk/tests/pcm_stream's discs, runs them and judges
              what they printed, the sound that came out and the files themselves.
Version:      0.1.0
Created:      31-12-2026
Modified:     31-12-2026
Author:       Sebastian Toyos

    py sdk/tests/pcm_stream.py <repository's build of the sdk> [--disc NAME]... [--control loop|driver]
        [--keep <folder>] [--emulator native|PATH] [--config INI] [--bios us|eur|jp|PATH] [--bios-dir DIR]

The discs, main.c's: loop (8 bits, 32 kHz stereo, a loop at an odd sample from an odd start, a file read by blocking
reads meanwhile), shared (the same with the drive shared with cd-block/read.h's reads), change (16 bits by the SCU's
DMA, a pause and a change of sound), and cost8, cost16, costq, costqm (what codec_stream_update() takes of the master
and the slave: 8 and 16 bits of samples, and QOA decoded by the slave and by the master).

What is checked: the files hold the sources (each sample within a step of the file's, the header's level taken back);
in loop, shared and change every byte of every block written to sound RAM is the file's, in the order the sound must
play, with no underrun and nothing wrong in what was read meanwhile; in loop and shared the sound comes out with no
silence and at the source's level.

The controls, each of which passes only when the check it's for fails for its own reason:
    --control loop    the check expects the loop a sample later than it is played: sound RAM must differ first in the
                      block with the sample where the second pass begins.
    --control driver  a sound driver that doesn't take FEED_OPEN's PCM8B flag, as the one before (made here from
                      sdk/sound/driver.c): it clears twice the bytes, over the next channel's status words, so the loop
                      disc's sound must never get to play (the stream stays opening).
"""

import argparse
import math
import os
import re
import shutil
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

import buildlog
import buildtree
import framecheck
import sci_project
from audio_codecs import wav_write
from frt_perf import read_cache

REPO = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(REPO / "emu" / "tests" / "compare"))
from audio_hash import parse_wav  # noqa: E402

RATE = 32000
CHANNELS = 2
# The loop disc's sound goes round many times.
# Four seconds, so that the 16-bit file ends below the second sound in work RAM, and three.
SAMPLES_A = 128000
SAMPLES_B = 96000
DATA_SIZE = 65536
# The sources' peak is some 8,000 of 32768, so the raise is some 12 dB: the level has something to take back.
PEAK_TONE = 4600
PEAK_SECOND = 2600
NOISE = 301
# The discs and the frames each runs: the program starts some 855 frames from power on with the US BIOS, loads its
# files and plays. The run ends on the program's last line.
DISCS = {"loop": 3600, "shared": 2600, "change": 2600, "cost8": 2100, "cost16": 2100, "costq": 2100, "costqm": 2100}
CONTROLS = {"loop": "wrong_loop", "driver": "loop"}
# What the loop must have gone round, and the reads meanwhile.
LOOPS_LEAST = 2
READS_LEAST = 20
# The BIOS's sound ends at output 407,272, and main() comes near frame 855 (735 outputs a frame).
BIOS_END = 640 * 735
SILENCE_RUN = 8
ATTACK = 24
# The window of the level's check, a second of output, and how far it may be.
LEVEL_WINDOW = 44100
LEVEL_TOLERANCE_DB = 0.6
# The master's clock, for the cycles the figures are read as (ST-103-R1-040194 p. 9: 26.8 MHz in the 320 modes).
MASTER_MHZ = 26.8426


class Lcg:
	"""Numerical Recipes' 32-bit generator: the same numbers on every machine."""
	def __init__(self, seed):
		self.x = seed

	def next(self, below):
		self.x = (self.x * 1664525 + 1013904223) & 0xFFFFFFFF
		return (self.x >> 8) % below


def triangle(n, period, peak):
	phase = (n * 4 * peak // period) % (4 * peak)
	return phase - peak if phase < 2 * peak else 3 * peak - phase


def sound(seed, count):
	"""A sound's samples, the channels in turn: two notes a channel that change every 1/5 s over a little noise, and
	nothing that repeats, so that a block of another place can't pass for the right one."""
	rng = Lcg(seed)
	values = []
	notes = []
	for n in range(count):
		if n % (RATE // 5) == 0:
			notes = [(70 + rng.next(300), 40 + rng.next(90)) for _ in range(CHANNELS)]
		for low, high in notes:
			values.append(triangle(n, low, PEAK_TONE) + triangle(n, high, PEAK_SECOND) + rng.next(NOISE) - NOISE // 2)
	return values


def run_tool(cmd):
	r = subprocess.run([str(c) for c in cmd], capture_output=True, text=True)
	if r.returncode:
		raise RuntimeError(f"{' '.join(str(c) for c in cmd[:3])}: {r.stderr.strip()}")
	return r.stdout


def files_make(folder, satasset):
	"""The discs' files in folder: {name: the source's samples}."""
	folder.mkdir(parents=True, exist_ok=True)
	work = folder.parent / "sources"
	work.mkdir(exist_ok=True)
	out = {}
	for name, seed, count in (("A", 1265, SAMPLES_A), ("B", 5621, SAMPLES_B)):
		out[name] = sound(seed, count)
		wav_write(work / f"{name}.wav", RATE, CHANNELS, out[name])
	for target, source, bits in (("A.PCM", "A", 8), ("A16.PCM", "A", 16), ("B16.PCM", "B", 16)):
		run_tool([satasset, "pcmfile", work / f"{source}.wav", folder / target, work / f"{target}.h", "sound",
			"--bits", bits])
	run_tool([satasset, "qoa", work / "A.wav", folder / "A.QOA", work / "A.QOA.h", "sound"])
	(folder / "DATA.BIN").write_bytes(bytes((i * 7 + (i >> 8) * 13) & 0xFF for i in range(DATA_SIZE)))
	return out


def check_file(path, source, bits):
	"""The file holds the source: its header, and each sample within a step of the file's once the level is taken
	back."""
	data = path.read_bytes()
	magic, version, got_bits, channels, level, rate, samples = struct.unpack_from(">4sBBBBII", data)
	count = len(source) // CHANNELS
	unit = 2048 // (bits // 8)
	units = (count - 1) // unit + 1
	want = (b"JPCM", 1, bits, CHANNELS, RATE, count, 2048 * (1 + units * CHANNELS))
	got = (magic, version, got_bits, channels, rate, samples, len(data))
	if got != want:
		return [f"{path.name}: header and size {got}, not {want}"], level
	gain = 2 ** (level / 16)
	# The file's step in the source's 16 bits.
	step = (256 if bits == 8 else 1) / gain
	for c in range(CHANNELS):
		for i in range(count):
			at = 2048 * (1 + (i // unit) * CHANNELS + c) + (i % unit) * (bits // 8)
			value = (data[at] - ((data[at] & 0x80) << 1)) * 256 if bits == 8 else struct.unpack_from(">h", data, at)[0]
			if abs(value / gain - source[i * CHANNELS + c]) > step / 2 + 1:
				return [f"{path.name}: sample {i} of channel {c} is {value / gain:.1f}, the source's {source[i * CHANNELS + c]}"], level
	# The raise is all a whole number of TL's steps allows: one more would go past full scale.
	peak = max(abs(v) for v in source) / 32768
	full = (127 / 128) if bits == 8 else (32767 / 32768)
	if level != int(math.floor(16 * math.log2(full / peak))):
		return [f"{path.name}: level {level} for a peak of {peak:.3f}"], level
	return [], level


def fields(lines, start):
	for line in lines:
		words = line.split()
		if words and words[0] == start:
			return {words[i]: words[i + 1] for i in range(1, len(words) - 1, 2)}
	return None


def check_sound(wav, source):
	"""The sound that came out: no silence once it starts, and the source's level."""
	data = parse_wav(wav)
	values = struct.unpack(f"<{len(data) // 4}f", data)
	left, right = values[0::2], values[1::2]
	start = next((i for i in range(BIOS_END, len(left)) if left[i] != 0.0 and right[i] != 0.0), None)
	# The first silence after the BIOS's output is before the disc's sound: what is there until then is the BIOS's.
	silence = next((i for i in range(BIOS_END, len(left) - SILENCE_RUN) if not any(left[i:i + SILENCE_RUN])), None)
	if silence is None or start is None:
		return ["the sound: the disc's was not found"]
	start = next((i for i in range(silence, len(left)) if left[i] != 0.0), None)
	if start is None:
		return ["the sound: nothing came out"]
	fails = []
	run = 0
	for i in range(start + ATTACK, len(left)):
		run = run + 1 if left[i] == 0.0 and right[i] == 0.0 else 0
		if run == SILENCE_RUN:
			fails.append(f"the sound: silent at output {i}, {(i - start) / 44100:.2f} s after it began")
			break
	# The sound's first second, against the source's from the play's start: the same level, whatever the slot plays
	# between two samples.
	out = left[start + ATTACK:start + ATTACK + LEVEL_WINDOW]
	src = source[12345 * CHANNELS:(12345 + RATE) * CHANNELS:CHANNELS]
	if len(out) < LEVEL_WINDOW:
		return fails + ["the sound: under a second of it"]
	rms = lambda v: math.sqrt(sum(x * x for x in v) / len(v))
	db = 20 * math.log10(rms(out) / (rms(src) / 32768))
	print(f"  the sound's level against the source's: {db:+.2f} dB")
	if abs(db) > LEVEL_TOLERANCE_DB:
		fails.append(f"the sound: {db:+.2f} dB from the source's level")
	return fails


def judge(name, lines):
	"""What a disc's lines must say."""
	fails = []
	end = fields(lines, "end")
	if end is None or not any(line == "done" for line in lines):
		return [f"{name}: the disc didn't finish: {lines[-4:]}"]
	if int(end["failed"]):
		fails.append(f"{name}: main.c:{end['failed']} failed")
	if int(end["state"]) != 2:
		fails.append(f"{name}: state {end['state']} at the end, not playing")
	if int(end["underruns"]):
		fails.append(f"{name}: {end['underruns']} underruns")
	if name.startswith("cost"):
		return fails + ([] if fields(lines, "cost") else [f"{name}: no cost line"])
	got = fields(lines, "sound")
	reads = fields(lines, "reads")
	if got is None or reads is None:
		return fails + [f"{name}: no sound or reads line"]
	if int(got["bad"]):
		fails.append(f"{name}: sound RAM differs in {got['bad']} of {got['blocks']} blocks, first {got['first']}")
	if int(got["silent"]):
		fails.append(f"{name}: {got['silent']} silent blocks")
	if int(reads["wrong"]):
		fails.append(f"{name}: {reads['wrong']} reads with wrong bytes")
	if int(reads["count"]) < READS_LEAST:
		fails.append(f"{name}: {reads['count']} reads, fewer than {READS_LEAST}")
	if name != "change" and int(got["loops"]) < LOOPS_LEAST:
		fails.append(f"{name}: {got['loops']} loops, fewer than {LOOPS_LEAST}")
	if name == "change" and int(reads["dma"]) == 0:
		fails.append(f"{name}: nothing went by the DMA")
	return fails


def costs_print(costs):
	print("  codec_stream_update(), 32 kHz stereo, a second of sound:")
	print("  disc     master cycles  slave cycles  longest call us")
	for name, c in costs.items():
		seconds = int(c["wall_us"]) / 1e6
		print(f"  {name:8} {int(c['master_us']) * MASTER_MHZ / seconds / 1e6:11.2f} M  "
			f"{int(c['slave_us']) * MASTER_MHZ / seconds / 1e6:10.2f} M  {c['longest_us']:>8}")


def driver_without_pcm8(sdk, folder):
	"""sdk/sound with the driver taking no FEED_OPEN's PCM8B, and nothing else."""
	shutil.copytree(sdk / "sound", folder, dirs_exist_ok=True)
	text = (folder / "driver.c").read_text(encoding="utf-8")
	line = "f->pcm8b = entry[SCSP_SOUND_E_FLAGS / 2] & SCSP_SOUND_F_PCM8B;"
	if text.count(line) != 1:
		raise RuntimeError("the driver's flag isn't there once to take out")
	(folder / "driver.c").write_text(text.replace(line, "f->pcm8b = 0;"), encoding="utf-8", newline="\n")
	return folder


def main():
	parser = argparse.ArgumentParser(description="A stream of samples (#1265) on the native emulator.")
	parser.add_argument("reference", help="the repository's build of the sdk (its CMakeCache.txt)")
	parser.add_argument("--disc", action="append", choices=list(DISCS), help="only this disc (may be repeated)")
	parser.add_argument("--control", choices=list(CONTROLS), help="a control, which passes when its check fails as it must")
	parser.add_argument("--keep", metavar="FOLDER", help="build and run in this folder and keep it")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()
	if args.control and args.disc:
		parser.error("--control has its own disc")
	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(f"pcm_stream: {e}")
		return 2
	if run.kind != "native":
		print("pcm_stream: --audio needs the native emulator")
		return 2
	print(f"emulator: {run}")

	cache = Path(args.reference).resolve() / "CMakeCache.txt"
	if not cache.is_file():
		print(f"FAIL: {cache} not found")
		return 1
	entries = read_cache(cache)
	for name in ("CMAKE_HOME_DIRECTORY", "CMAKE_TOOLCHAIN_FILE", "CMAKE_GENERATOR", "SATURN_HOST_TOOLS"):
		if not entries.get(name):
			print(f"FAIL: {name} not in CMakeCache.txt")
			return 1
	sdk = Path(entries["CMAKE_HOME_DIRECTORY"])
	satasset = Path(entries["SATURN_HOST_TOOLS"]) / ("satasset.exe" if os.name == "nt" else "satasset")

	keep = Path(args.keep).resolve() if args.keep else None
	base = keep or Path(tempfile.mkdtemp(prefix="janus-pcm-stream-"))
	base.mkdir(parents=True, exist_ok=True)
	fails = []
	try:
		sources = files_make(base / "files", satasset)
		for target, source, bits in (("A.PCM", "A", 8), ("A16.PCM", "A", 16), ("B16.PCM", "B", 16)):
			fails += check_file(base / "files" / target, sources[source], bits)[0]
		if args.control:
			names = [CONTROLS[args.control] if args.control == "loop" else "loop"]
		else:
			names = args.disc or list(DISCS)
		extra = [f"-DPS_FILES={(base / 'files').as_posix()}", f"-DPS_DISCS={';'.join(names)}"]
		# Said always: a kept folder's cache would hold the control's driver for the next run.
		driver = driver_without_pcm8(sdk, base / 'driver').as_posix() if args.control == "driver" else ""
		extra.append(f"-DPS_DRIVER={driver}")
		sci_project.build(entries, sdk / "tests" / "pcm_stream", base, extra)

		costs = {}
		for name in names:
			wav = base / f"{name}.wav"
			wav.unlink(missing_ok=True)
			lines = sci_project.run_disc(run, base, f"pcm_stream_{name}", DISCS.get(name, DISCS["loop"]),
				extra=["--audio", str(wav)], until="done")
			print(f"{name}:")
			for line in lines:
				if line.split(" ")[0] in ("file", "sound", "reads", "cost", "end"):
					print(f"  {line}")
			judged = "loop" if name == "wrong_loop" else name
			problems = judge(judged, lines)
			if judged in ("loop", "shared") and not args.control:
				problems += check_sound(wav, sources["A"])
			fails += problems
			if name.startswith("cost") and fields(lines, "cost"):
				costs[name] = fields(lines, "cost")
		if costs:
			costs_print(costs)

		if args.control:
			got = fields(lines, "sound")
			# Where the second pass begins: the sample of the sequence after the file's last from the play's start.
			second = (SAMPLES_A - 12345) // 4096
			end = fields(lines, "end")
			if args.control == "driver":
				# 1 is CODEC_STREAM_OPENING.
				if end is None or int(end["state"]) != 1:
					print(f"FAIL: control driver: the sound didn't stay opening: {fails}")
					return 1
				print("ok control driver: the sound never got to play")
				return 0
			if got is None or int(got["bad"]) == 0 or int(got["first"]) != second:
				print(f"FAIL: control loop: sound RAM doesn't differ first in block {second}: {fails}")
				return 1
			print(f"ok control loop: sound RAM differs in {got['bad']} blocks, first {got['first']}")
			return 0
		for fail in fails:
			print(f"FAIL: {fail}")
		if fails:
			return 1
		print("pcm_stream: passed")
		return 0
	except (RuntimeError, sci_project.ProjectError) as e:
		print(f"FAIL: {e}")
		return 1
	finally:
		if not keep:
			shutil.rmtree(base, ignore_errors=True)


if __name__ == "__main__":
	sys.exit(main())
