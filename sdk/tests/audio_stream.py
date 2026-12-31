#!/usr/bin/env python3
"""
Name:         audio_stream.py
Description:  Streamed sound (issue #17) on the native emulator: builds sdk/tests/audio_stream's discs, each of which
              plays a QOA file from the disc through codec/stream.h, and checks what they wrote to sound RAM, the
              sound that came out, the figures of each play, and what the other reads of the disc gave meanwhile.
Version:      0.12.1
Created:      30-11-2026
Modified:     31-12-2026 (0.12.1: the driver's clearing store that --control noclear takes out, indented as it is
              since feeds of 8-bit samples, #1265);
              29-12-2026 (0.12.0: --shared and --control priority, the drive shared with background reads, #1224);
              28-12-2026 (0.11.0: --paced and --control paced, how much one update does, #1122);
              27-12-2026 (0.10.1: --drive saroo, where the program starts some 150 frames sooner and the sound was
              looked for too late, cheviman/saturn-chevoz#333);
              27-12-2026 (0.10.0: sound RAM in the disc start, its plays by the DMA, and the control phase, #1078);
              26-12-2026 (0.9.0: --dma, the samples by the SCU's DMA, #1070; 0.8.0: the disc start, #1046);
              25-12-2026 (0.7.1: the late disc's first stall, 30 frames more for the discs that end near theirs (loop, 120: its
              hashes and a sized window's double pieces are more than a frame of the master), and the
              sample at LEA while the ring's first block is clear, #1026);
              24-12-2026 (0.7.0: the disc change, a sound for another with no silence, #1029; 0.6.0: --sized,
              #1026);
              23-12-2026 (0.5.2: the console's own drive's WAIT, as a model, #997);
              23-12-2026 (0.5.1: the disc two's steps, and the least each sound had ahead in them);
              23-12-2026 (0.5.0: the console's late CA and the SAROO's missing answers, as models, #990, #991);
              22-12-2026 (0.4.0: two sounds at once, and a CD command from an interrupt handler, #487, #951);
              16-12-2026 (0.3.6: frames counted from power on with the console drive's boot, #832;
              0.3.5: the flags found before each sector's transfer, #821)
              15-12-2026 (0.3.4: where the first bad header was; 0.3.3: the transfers answered WAIT;
              0.3.2: read_again by its reason, #821)
              09-12-2026 (0.3.1: the tree's Janus, buildtree.janus_args, #622)
Author:       Sebastian Toyos

Why it is built this way (issue #17): the reference is the files decoded here by the decoder written from QOA's
specification (tools/tests/qoa_ref.py), put in the order the sound must play: the file, then from the loop's sample to
the end, over and over. It's checked in this order:

1. Sound RAM, byte for byte. The disc reads each block back from sound RAM once it's written: the first ones are
   compared whole, all of them by a hash, and the blocks that are ahead of the slots when the run ends are compared
   in the emulator's own dump of sound RAM, which doesn't go through the disc's program.
2. The sound (--audio), sample for sample. LONG.QOA plays at the SCSP's own rate, so no sample that comes out is
   between two of its samples, and it needs no model of how the SCSP interpolates (#376). Each output is a sample times
   one gain, the whole play's, which is fitted to the first block: every output must be within 2 of 32768 of the
   file's sample times that gain, which leaves room for how the SCSP rounds to 16 bits and no more. How it rounds isn't
   modelled. The gain itself must be what the manual's level math gives for the play's settings (LEVEL_TL and
   gain_expected()), within half of TL's finest step (#17). VOICE.QOA plays at half the rate, so every second output is one of its samples. Only the key on's attack (its first 24 outputs, docs/decisions.md, #202) isn't compared.
   A silence is accepted only if the disc's figures count it, and what comes after it must be the next sample: so
   nothing can be lost, nor heard twice.
3. The figures: no underrun where there must be none, and each one counted where the disc makes it.
4. The sample at LEA (#408), one past the ring's last, which the slot reads as the one after it and whose data must be
   the ring's first (ST-077-R2 p. 38): in the dump of every ring that plays at the end of the run, and in the sound of
   the voice, which plays at half the rate, so the output halfway between the lap's last sample and the next is
   interpolated with the sample at LEA ("primary interpolation", p. 11). Every output halfway must be its two samples'
   mean.

The disc two (#487) plays LONG.QOA on sound 0 with VOICE32.QOA (mono, 32 kHz) over it on sound 1, three times, while
an HBlank-IN handler sends Get Status (#951) and the disc is read every other way. Sound 0 is found and followed as
above; what the output has over it must be nothing, or VOICE32.QOA output by output, so both sounds are checked and
sound 0 is checked unbroken. cost_two is the time of codec_stream_update() for the two. A 32 kHz sound is between two of
its samples in almost every output, so this check does model the interpolation: linear (ST-077-R2 p. 11) at the slot's
step (p. 73), with the fraction's 10 bits and the rounding down that the native has. //? The manual gives neither.

The disc change (#1029) plays LONG.QOA and changes it for SECOND.QOA, for LONG.QOA again, and, once all of that is in the
feed, for SECOND.QOA: codec_stream_change(). The disc keeps how many samples were written before each change, so the
sound must be the files' samples cut there and put one after the other, in sound RAM and in the output, with no silence;
and how late each change is heard is printed.

The disc start (#1046) begins LONG.QOA at a sample before its loop's and at one after it, pauses the second for two
seconds, and then changes it for SECOND.QOA from a sample of its own. Each play must be the file's samples from the one it
began at. What codec_stream_position_get() said is held against the last sample that came out before the stop and the
pause: at most a block after it (stream.h), and never before; and what came out after the pause must begin at it.
codec_stream_next_get() is held against the samples the feed had. The last play's blocks are compared in sound RAM too, as
1 says: the first file's samples, and from the change on the second's.

On the native's --drive saroo (cheviman/saturn-chevoz#333) the disc two is the console's runs with a SAROO: built
before #991's fix it stops at main.c's check of a CD command, before #995's it counts underruns in the big reads, and
with both it passes:
    py sdk/tests/audio_stream.py <build> --disc two --drive saroo

With --sized the same discs are built with CODEC_STREAM_BUFFERS (#1026), each sound's buffers the smallest for what the
disc plays on it, and every check is the same: the samples in sound RAM, the sound and the figures.

With --paced the same discs are built with one sector an update and a job's share kept to one update's
(codec_stream_config_t's update_sectors and one_share, #1122), and every check is the same. In the discs that keep up
(PACED) no update may also take more than one sector, nor write to the feed more than its share: what plays between two
updates, in whole slices, or for a job a frame's slices in equal parts (stream.h). Not with --sized: stereo in a window
of 4 sectors is behind with a block of room, and so decodes two shares about once a block (stream.h).

With --shared the same discs give each sound a buffer of its own to share the drive with the program's background reads
(codec_stream_config_t's shared, #1224), and reads of 8 KB of DATA.BIN go on all the time: the checks of the sound are the
same, the bytes of every read must be the file's, and the pictures that came late are printed (audio_stream_test.h). The
disc alone, run only with --shared, makes the same reads with no sound, for the pictures' count without one. The discs
whose check is the drive's own delays (late) aren't run, and the disc two has no HBlank-IN handler, which cd-block/read.h
forbids while reads are queued.

With --dma the same discs have the SCU's DMA write the samples to sound RAM (codec_stream_config_t's dma, #1070), and
every check is the same; a disc whose play had none written that way fails. In the disc start each of the plays must have
nearly all of its samples written that way, though they begin at odd ones (#1078, DMA_LEAST).

The controls, each of which passes only when the check it's for fails for its own reason:
    --control loop     the loop begins one sample later than it should: sound RAM must differ first in the block with
                       the sample where the second pass begins, and the sound exactly at that sample.
    --control late     the drive is held, so a read comes late, and the disc is checked as one that isn't late: the
                       underruns must be what fails, and the sound must stop matching where it goes silent.
    --control noclear  the same delays, with a sound driver that doesn't clear what was played (made here from
                       sdk/sound/driver.c): the sound must repeat an old lap where there should be silence.
    --control lea      the voice, with a libjanus whose feed writes a wrong sample at LEA (scsp_feed.c, made here):
                       the output halfway at the end of the lap must fail, naming LEA.
    --control lea_ram  the loop with that libjanus: the dump's sample at LEA must fail.
    --control level    the loop played at TL 0x10, 6 dB down (ST-077-R2 p. 72, Figure 4.50: half the wave), checked as
                       one played at TL 0: the gain must fail, and the same sound held to its own TL must pass.
    --control dma      the loop with a libjanus whose feed gives the DMA four bytes less than it should (scsp_feed.c, made
                       here): sound RAM must fail.
    --control phase    the disc start by the DMA with a libcodec that decodes every piece to the start of its buffer, as
                       before #1078 (qoa_feed.c, made here): the sound must be right and the DMA's count fail.
    --control priority the disc loop shared, built with the sound's reads below the program's: the sound must run out.
    --control paced    the disc cost_slave built without the options and checked as with --paced: an update must take two
                       sectors and write two updates' share.
    --control change   the disc change with a play in the place of each change: there must be a silence at the first.
    --control start    the disc start with every play from the file's first sample: the first must not be what is due.
    --control onevoice  the disc two with sound 1 never played: it must fail for the voice that isn't heard.
    --control handler  the disc two with a libjanus whose cd_block_cmd_execute() doesn't read a posted command's
                     answer first (cd-block_execute.c, made here), as before #951: it must fail.
    --control mslc     the disc two with a driver that reads a slot's CA right after it writes MSLC, as before #990, on
                     a model of the console, where that CA is still the slot's that MSLC had: it must fail.
    --control unanswered  the disc two with a libjanus that takes a SAROO's missing answer for a refusal, as before
                     #991, on a model of it, where nine commands leave the answer before theirs: it must fail.
    --control wait     the disc two with a libcodec whose reads for the program take a WAIT for an error, as before #997,
                     on a model of the console's own drive, which answers one Get Then Delete Sector Data in
                     WAIT_EVERY with WAIT and doesn't carry it out: it must fail.
Three more pass when the disc two passes: mslc_model, unanswered_model and wait_model, the same models and today's code.

The times, of the program and of the drive, are the native's. Its drive reads 150 sectors a second, as a 2x drive does,
but takes 7 ms to seek any distance: how long a real drive takes isn't measured (#634).

    py sdk/tests/audio_stream.py <repository's build of the sdk> [--disc NAME]...
        [--control loop|late|noclear|lea|lea_ram|level|dma|phase|change|start|paced|onevoice|handler|mslc|mslc_model|unanswered
                   |unanswered_model|wait|wait_model|priority] [--paced] [--shared]
        [--build-only] [--keep <folder>] [--emulator native|PATH] [--config INI] [--bios us|eur|jp|PATH]
        [--bios-dir DIR]

The sdk, the toolchain and the other settings come from the reference's CMakeCache.txt, so the project is built as
the reference was. CMAKE in the environment overrides its CMAKE_COMMAND. --build-only leaves the discs for a console.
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
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

import buildlog
import buildtree
import framecheck
from audio_codecs import read_header, wav_write
from frt_perf import read_cache

REPO = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(REPO / "tools" / "tests"))
sys.path.insert(0, str(REPO / "emu" / "tests" / "compare"))
import qoa_ref  # noqa: E402
from audio_hash import parse_wav  # noqa: E402

# The discs, and the frames each runs: a disc reaches main() near frame 855 with the US BIOS, and then come the
# frames of its test (audio_stream_test.h) and the sound's start.
DISCS = {
	"loop": 1800,
	"slave": 1710,
	"voice": 1710,
	"reads": 3080,
	"late": 3130,
	"broken": 1380,
	"cost_master": 1780,
	"cost_slave": 1780,
	"two": 4200,
	"cost_two": 1900,
	"change": 1800,
	"start": 1800,
}
# The discs of --shared, and the one only it runs: the reads with no sound.
ALONE = ("alone", 1780)
SHARED = ("loop", "slave", "voice", "reads", "broken", "change", "start", "two")
# The discs where no update falls behind once the feed is full, so --paced holds each update to its share; and their
# updates a second, main.c's, and whether a job decodes.
PACED = {"loop": False, "cost_master": False, "slave": True, "cost_slave": True}
PACED_UPDATES = 50
SLICE = 20
FRAME_SLICES = 256
# The control's disc, built and run only for it.
WRONG_LOOP = ("wrong_loop", 1680)
# The discs' runs at a time: each is an emulator.
JOBS = 2

VDP2_VRAM_SIZE = 0x80000
SOUND_RAM_SIZE = 0x80000
# A ring's block, in samples (scsp/sound.h's SCSP_SOUND_RING_BLOCK: CA's unit, ST-077-R2 p. 88).
RING_BLOCK = 4096

LONG_RATE = 44100
VOICE_RATE = 22050
VOICE32_RATE = 32000
SEED = 17

# The emulator's state names in codec_stream_state_t's order, and codec_stream_stats_t's fields in theirs.
STATES = ("stopped", "starting", "playing", "failed", "paused")
STATS = ("underruns", "silent_blocks", "samples_ahead", "samples_ahead_min", "sectors_ahead", "sectors_ahead_min",
	"sectors", "loops", "resumed", "read_again", "again_fewer", "again_more", "again_transfer", "again_frame",
	"again_count", "bad_header_0", "bad_header_1", "xfer_error", "xfer_hirq", "xfer_cr1", "xfer_cr2", "xfer_cr3",
	"xfer_cr4", "xfer_waits", "xfer_waits_most", "xfer_waits_end", "bad_where", "bad_get", "bad_slot",
	"bad_slot_before", "bad_slot_head_0", "bad_slot_head_1", "xfer_ehst_down", "xfer_drdy_up", "refills",
	"refill_wait_max")

def again_text(stats):
	"""read_again by its reason (#821), as the disc's screen shows it."""
	count = stats["again_count"]
	return (f"read again: {stats['again_fewer']} fewer, {stats['again_more']} more, {stats['again_transfer']} transfer, "
		f"{stats['again_frame']} frame; last count {count >> 16} against {count & 0xFFFF}, first bad header "
		f"{stats['bad_header_0']:08X} {stats['bad_header_1']:08X}; last failed transfer {stats['xfer_error']:08X}, HIRQ "
		f"{stats['xfer_hirq']:04X}, CR1-CR4 " + " ".join(f"{stats[f'xfer_cr{n}']:04X}" for n in range(1, 5))
		+ f"; {stats['xfer_waits']} waits ({stats['xfer_waits_end']} after the data), most "
		f"{stats['xfer_waits_most']} in a row; first bad header at {stats['bad_where']:08X}, get "
		f"{stats['bad_get']:08X}, slot {stats['bad_slot']:08X} before {stats['bad_slot_before']:08X}, head "
		f"{stats['bad_slot_head_0']:08X} {stats['bad_slot_head_1']:08X}; asked with EHST down {stats['xfer_ehst_down']}, "
		f"DRDY up {stats['xfer_drdy_up']}")


# A sound's first outputs, while the key on's attack lasts (sound_stream_analysis.py's ATTACK).
ATTACK = 24
# How far an output may be from its sample times the gain, in 16-bit steps: its rounding.
STEP = 1.0 / 32768
NEAR = 2 * STEP
# The samples the gain is fitted to, after the attack.
FIT = 4096
# The gain the level math of ST-077-R2 gives (#17): an output is the slot's sample times what each stage leaves of it,
# in dB: the envelope at the top of its fastest attack, which D1R and D2R at 0 hold there (slot.h, p. 40-41), 0; TL,
# each of its bits its own step down (p. 72, Table 4.18); DISDL 7, 0 (p. 86, Table 4.27); DIPAN on the slot's own side
# only, 0 there (p. 86, Table 4.28: the feed's 0x1F and 0x0F, scsp.h); and MVOL 15, 0.
# //? The manual gives no levels for MVOL (p. 88 says only that it's the master volume): 15, the loudest, is taken to
# take nothing off. A 16-bit sample at 0 dB is the same 16-bit output, STEP each.
TL_BIT_DB = (0.4, 0.8, 1.5, 3, 6, 12, 24, 48)	# bit 0 to bit 7
# main.c's play: TL 0 (AST_LEVEL, which --control level sets).
LEVEL_TL = 0
# How far the fitted gain may be from the level math: half of TL's finest step (bit 0, 0.4 dB), so the next level
# the slot could be set to is outside it.
GAIN_TOLERANCE_DB = TL_BIT_DB[0] / 2
# --control level's TL: bit 4, 6 dB down, half the wave (p. 72, Figure 4.50).
CONTROL_LEVEL = 0x10
# An output is silence under this, and a silence is this many of them in a row or more: no sound here has two
# samples of 0 together (sounds_make() makes sure of it).
SILENCE = 1e-9
SILENCE_RUN = 8
# What a place may be late besides its block (#1046): the driver's look at its slots, and the stop after the read, which
# waits for a job and for the drive. A frame.
POSITION_SLACK = LONG_RATE // 60
# The least of a play's samples the DMA writes with --dma (#1078). The CPU has the runs under 64 (scsp_feed.c): the ends a
# block cuts off a piece, and what is left of a frame after its last whole piece.
DMA_LEAST = 0.99
# The most outputs a key off's release takes to silence, at the driver's rate, the fastest.
TAIL = 2048
# Where a disc's own sound is looked for: after the BIOS's, whose last slot ends at output 407,272, and before
# main(), near frame 855 with the console's drive and near frame 700 with --drive saroo (735 outputs a frame). The BIOS's DSP program still gives a steady -1 of 32768 there, until
# scsp_sound_init() clears it, so the first silence after this place is the disc's.
BIOS_END = 640 * 735

# What --control noclear takes out of the driver: the store that clears, so the blocks are still counted.
CLEAR = "\t\tfor (uint16_t i = count / 2; i != 0; i--)\n\t\t\t*d++ = 0;\n\t}\n\tf->clear_done += count;\n"
CLEAR_LEFT_OUT = "\t\t(void)d;\n\t}\n\tf->clear_done += count;\n"


class Lcg:
	"""Numerical Recipes' 32-bit generator: the same numbers on every machine."""
	def __init__(self, seed):
		self.x = seed

	def next(self, below):
		self.x = (self.x * 1664525 + 1013904223) & 0xFFFFFFFF
		return (self.x >> 8) % below


def triangle(n, period, peak):
	"""A triangle wave's sample n, in integers."""
	phase = (n * 4 * peak // period) % (4 * peak)
	return phase - peak if phase < 2 * peak else 3 * peak - phase


def sounds_make(folder, satasset, h):
	"""LONG.QOA, VOICE.QOA, VOICE32.QOA, SECOND.QOA and BROKEN.QOA in folder: ({name: samples}, the channels in turn)."""
	out = {}
	rng = Lcg(SEED)
	folder.mkdir(parents=True, exist_ok=True)

	def make(name, rate, channels, count):
		# Two notes a channel that change every 1/5 s, over a little noise. Nothing in it repeats, so that a block
		# of the wrong lap can't pass for the right one.
		values = []
		notes = [(60, 47)] * channels
		for n in range(count):
			if n % (rate // 5) == 0:
				notes = [(40 + rng.next(300), 30 + rng.next(90)) for _ in range(channels)]
			for low, high in notes:
				values.append(triangle(n, low, 9000) + triangle(n, high, 5000) + rng.next(601) - 300 + 400)
		wav = folder.parent / f"{name}.wav"
		wav_write(wav, rate, channels, values)
		qoa = folder / f"{name}.QOA"
		r = subprocess.run([str(satasset), "qoa", str(wav), str(qoa), str(folder.parent / f"{name}.h"), "sound"],
			capture_output=True, text=True)
		if r.returncode:
			raise RuntimeError(f"satasset qoa {wav.name}: {r.stderr.strip()}")
		got_rate, got_channels, samples = qoa_ref.decode(qoa.read_bytes())
		if (got_rate, got_channels, len(samples)) != (rate, channels, count * channels):
			raise RuntimeError(f"{qoa.name}: {got_rate} Hz, {got_channels} channels, {len(samples)} samples")
		for c in range(channels):
			side = samples[c::channels]
			if any(a == 0 and b == 0 for a, b in zip(side, side[1:])):
				raise RuntimeError(f"{qoa.name}: two samples of 0 together, which would pass for a silence")
		out[name] = samples

	make("LONG", LONG_RATE, 2, h["LONG_SAMPLES"])
	make("VOICE", VOICE_RATE, 1, h["VOICE_SAMPLES"])
	make("VOICE32", VOICE32_RATE, 1, h["VOICE32_SAMPLES"])

	make("SECOND", LONG_RATE, 2, h["SECOND_SAMPLES"])

	# BROKEN.QOA: one frame's header says another rate. Its bytes are a good frame's, so only a check of the header
	# against the file's can find it.
	data = bytearray((folder / "LONG.QOA").read_bytes())
	at = qoa_ref.FILE_HEADER + h["BROKEN_FRAME"] * qoa_ref.frame_size(2, qoa_ref.FRAME_SAMPLES) + 3
	data[at] ^= 1
	(folder / "BROKEN.QOA").write_bytes(bytes(data))
	return out


def data_make(folder, h):
	"""DATA.BIN, which nothing can compress, and PACK.BIN, which can be: their bytes."""
	rng = Lcg(SEED + 1)
	data = bytes(rng.next(256) for _ in range(h["DATA_SIZE"]))
	phrases = [bytes(rng.next(256) for _ in range(5 + rng.next(60))) for _ in range(40)]
	pack = b""
	while len(pack) < h["PACK_SIZE"]:
		pack += phrases[rng.next(len(phrases))]
	pack = pack[:h["PACK_SIZE"]]
	(folder / "DATA.BIN").write_bytes(data)
	(folder / "PACK.BIN").write_bytes(pack)
	return data, pack


def fnv(h, data):
	"""audio_stream_test.h's hash, over 32-bit words, the last one filled up with zeros."""
	data += bytes(-len(data) % 4)
	digest = h["FNV_OFFSET"]
	for word in struct.unpack(f">{len(data) // 4}I", data):
		digest = ((digest ^ word) * h["FNV_PRIME"]) & 0xFFFFFFFF
	return digest


def sequence(samples, channels, count, loop_start=None):
	"""What each channel plays, count samples: the sound, then from loop_start over and over, or zeros."""
	sides = []
	for c in range(channels):
		side = samples[c::channels]
		if loop_start is None:
			side = side + [0] * max(0, count - len(side))
		else:
			while len(side) < count:
				side = side + samples[c::channels][loop_start:]
		sides.append(side[:count])
	return sides


def pack16(values):
	return struct.pack(f">{len(values)}h", *values)


class Disc:
	"""A disc's run: its record, its memory and its sound."""
	def __init__(self, run, cue, frames, folder, h):
		folder.mkdir(parents=True, exist_ok=True)
		wav = folder / "audio.wav"
		# An earlier run's sound goes first (#405): framecheck deletes the frame and the dump, --audio's is ours.
		wav.unlink(missing_ok=True)
		code, lines, stderr = framecheck.run_emulator(run, cue, frames, folder / "frame.png", None, folder / "dump",
			extra_args=["--audio", str(wav)])
		if code not in (0, 1) or not wav.is_file():
			raise RuntimeError(f"{cue.name}, {frames} frames (exit {code}): {stderr[-1000:]}")
		self.name, self.h, self.frames = cue.stem, h, frames
		vram = (folder / "dump" / "vdp2-vram.bin").read_bytes()
		self.copy = (folder / "dump" / "vdp1-vram.bin").read_bytes()
		self.sound_ram = (folder / "dump" / "sound-ram.bin").read_bytes()
		if len(vram) != VDP2_VRAM_SIZE or len(self.sound_ram) != SOUND_RAM_SIZE:
			raise RuntimeError(f"{cue.name}: a dump isn't the size of its memory")
		self.words = struct.unpack_from(f">{h['RECORD_WORDS']}I", vram, h["RECORD_OFFSET"])
		if self.word("W_MAGIC") != h["MAGIC"]:
			raise RuntimeError(f"{cue.name} left no record in {frames} frames")
		self.stats = dict(zip(STATS, self.words[h["W_STATS"]:]))
		data = parse_wav(wav)
		values = struct.unpack(f"<{len(data) // 4}f", data)
		self.sides = (values[0::2], values[1::2])

	def word(self, name, at=0):
		return self.words[self.h[name] + at]

	def state(self):
		state = self.word("W_STATE")
		return STATES[state] if state < len(STATES) else str(state)

	def check_record(self, state):
		"""What every disc must have: it finished, nothing it checked itself failed, and how its play is at the end."""
		fails = []
		if self.word("W_DONE") != self.h["DONE"]:
			fails.append(f"not done in {self.frames} frames, {self.state()}")
		if self.word("W_FAILED"):
			fails.append(f"main.c:{self.word('W_FAILED')} failed")
		if self.state() != state:
			fails.append(f"{self.state()} at the end, not {state}")
		return fails


def check_sound_ram(disc, sides, blocks_min):
	"""1: the blocks in sound RAM, as the disc read them and as the dump has them."""
	h, fails = disc.h, []
	channels = len(sides)
	block = RING_BLOCK
	seen = disc.word("W_SEEN")
	if disc.word("W_MISSED"):
		fails.append(f"sound RAM: {disc.word('W_MISSED')} blocks were gone before they were read back")
	if seen < blocks_min:
		fails.append(f"sound RAM: {seen} blocks written, fewer than {blocks_min}")
	if seen * block > len(sides[0]):
		return fails + [f"sound RAM: {seen} blocks written, more than this test works out"]

	copied = min(seen, len(disc.copy) // (2 * block * channels))
	hashed = min(seen, h["HASHES_MAX"] // channels)
	for n in range(seen):
		for c in range(channels):
			want = pack16(sides[c][n * block:(n + 1) * block])
			if n < copied:
				got = disc.copy[(n * channels + c) * 2 * block:][:2 * block]
				if got != want:
					values = struct.unpack(f">{block}h", got)
					first = next(i for i in range(block) if values[i] != sides[c][n * block + i])
					fails.append(f"sound RAM: channel {c} differs from sample {n * block + first} on: {values[first]}, "
						f"not {sides[c][n * block + first]}")
					return fails
			if n < hashed and disc.word("W_HASHES", n * channels + c) != fnv(h, want):
				return fails + [f"sound RAM: channel {c}'s block {n} (sample {n * block} on) isn't the sound's"]

	# The dump's blocks: those past the one the slots are in, and the one after it, which they may have come to since
	# the record, up to the one being written.
	feed, entered, writing = disc.word("W_FEED"), disc.word("W_ENTERED"), disc.word("W_BLOCK")
	blocks = h["BLOCKS"]
	part = 8 + 2 * block * blocks + 4
	checked = 0
	for n in range(entered + 2, writing):
		for c in range(channels):
			at = feed + c * part + 8 + (n % blocks) * 2 * block
			checked += 1
			if disc.sound_ram[at:at + 2 * block] != pack16(sides[c][n * block:(n + 1) * block]):
				fails.append(f"sound RAM: the dump's block {n} of channel {c} isn't the sound's")
	if checked == 0:
		fails.append(f"sound RAM: no block to compare in the dump (the slots in {entered}, the program in {writing})")

	# #408: the sample at each ring's LEA, one past its last block. The slot reads it as the sample after the ring's
	# last, and its data must be the same as at LSA (ST-077-R2 p. 38), the ring's first here: the sound's sample at
	# the start of the ring's block 0 when that block is one of the dump's compared above, or else the ring's first
	# as the dump has it: 0 once the driver has cleared it. It clears a block from its start and the one at LEA last, so a
	# dump in the middle has 0 there and at LEA still the sound's at the last block 0 written. //? A dump taken between
	# the SH-2's copy of block 0 and its write at LEA (scsp_feed.c, a few instructions apart) would show them different;
	# never seen.
	lea = blocks * block
	ring_first = [n for n in range(entered + 2, writing) if n % blocks == 0]
	for c in range(channels):
		ring = feed + c * part + 8
		got = struct.unpack_from(">h", disc.sound_ram, ring + 2 * lea)[0]
		if ring_first:
			want, what = sides[c][ring_first[-1] * block], f"the sound's sample {ring_first[-1] * block}, the ring's first"
		else:
			want, what = struct.unpack_from(">h", disc.sound_ram, ring)[0], "the ring's first in the dump"
			if want == 0 and writing > 0 and got == sides[c][(writing - 1) // blocks * blocks * block]:
				want = got
		if got != want:
			fails.append(f"sound RAM: channel {c}'s sample at LEA is {got}, not {want}, {what} (ST-077-R2 p. 38)")
	print(f"  sound RAM: {seen} blocks of {channels}, {copied} compared whole and {hashed} by their hash, {checked} in the "
		f"dump, the sample at LEA against {'the sound' if ring_first else 'the ring first in the dump'}")
	return fails


def gain_expected(tl):
	"""The gain of a slot at TL tl on its own side, DISDL 7 and MVOL 15, by the manual's level math (FIT's comment)."""
	db = sum(step for bit, step in enumerate(TL_BIT_DB) if tl & (1 << bit))
	return STEP * 10 ** (-db / 20)


class Player:
	"""2: the sound that came out, side by side with what it must be. at is the place in the output."""
	def __init__(self, disc, level=LEVEL_TL):
		self.disc, self.at, self.gain, self.level = disc, BIOS_END, None, level
		self.sound_skip()

	def silent(self, at):
		return all(abs(side[at]) < SILENCE for side in self.disc.sides)

	def silence_skip(self):
		"""Goes past the silence at this place: its length."""
		start = self.at
		end = len(self.disc.sides[0])
		while self.at < end and self.silent(self.at):
			self.at += 1
		return self.at - start

	def sound_skip(self):
		"""Goes to the next silence, or to the end: how far it was."""
		start = self.at
		end = len(self.disc.sides[0]) - SILENCE_RUN
		while self.at < end and not all(self.silent(self.at + i) for i in range(SILENCE_RUN)):
			self.at += 1
		return self.at - start

	def begin(self, sides, step=1):
		"""Finds a play's first sample, near where the sound starts: the gain, or what is wrong. sides are what the left
		and the right play, and step the outputs a sample takes."""
		self.silence_skip()
		heard = self.at
		if heard + (ATTACK + FIT) * step >= len(self.disc.sides[0]):
			return f"sound: nothing from output {heard} on"
		for start in range(max(0, heard - 8), heard + 2):
			# Least squares, over both sides.
			out = [(self.disc.sides[c][start + i * step], sides[c][i]) for c in range(2) for i in range(ATTACK, ATTACK + FIT)]
			gain = sum(o * v for o, v in out) / sum(v * v for _, v in out)
			if gain > 0 and all(abs(o - gain * v) < NEAR for o, v in out):
				self.at, self.gain = start, gain
				# The play's level (#17): the fit above takes any gain, so its value is checked on its own.
				db = 20 * math.log10(gain / STEP)
				want = 20 * math.log10(gain_expected(self.level) / STEP)
				if abs(db - want) > GAIN_TOLERANCE_DB:
					return (f"sound: gain {db:+.3f} dB, where the manual's level math gives {want:+.3f} dB for TL "
						f"0x{self.level:02X} (within {GAIN_TOLERANCE_DB} dB)")
				return None
		return f"sound: nothing like its start at output {heard}"

	def match(self, sides, first, count, step=1, attack=0):
		"""How many of count samples from first on come out from this place, and goes past them."""
		outputs = self.disc.sides
		end = len(outputs[0])
		for n in range(count):
			at = self.at + n * step
			if at >= end:
				break
			if n < attack:
				continue
			for c in range(2):
				if abs(outputs[c][at] - self.gain * sides[c][first + n]) >= NEAR:
					self.at = at
					return n
		else:
			self.at += count * step
			return count
		self.at = end
		return n

	def values(self, at):
		"""The samples the outputs at a place would be."""
		return tuple(round(side[at] / self.gain, 1) for side in self.disc.sides)


def check_loop_sound(disc, sides, underruns=0, silent_blocks=0, level=LEVEL_TL):
	"""The sound of a play that goes on to the end of the run, with its silences: what fails, and the silences. level is
	the TL it is held to."""
	player = Player(disc, level)
	fail = player.begin(sides)
	if fail:
		return [fail], []
	start = player.at
	total = len(disc.sides[0])
	done = player.match(sides, 0, len(sides[0]), attack=ATTACK)
	silences = []
	while player.at < total:
		where = player.at
		length = player.silence_skip()
		if length < SILENCE_RUN:
			got = player.values(where)
			want = tuple(side[done] for side in sides)
			# Whether what is heard there was heard a lap of the ring before: its next 64 outputs are.
			old = done - disc.h["BLOCKS"] * 4096
			player.at = where
			again = old >= 0 and player.match(sides, old, 64) == 64
			return [f"sound: sample {done} (output {where - start} of the play) is {got}, not {want}"
				+ (f": it's sample {old} again, from a lap of the ring before" if again else "")], silences
		silences.append((done, length))
		if player.at >= total:
			break
		# What comes after a silence is the very next sample.
		more = player.match(sides, done, len(sides[0]) - done)
		if more == 0:
			return [f"sound: after the silence at sample {done} comes {player.values(player.at)}, not the next sample, "
				f"{tuple(side[done] for side in sides)}"], silences
		done += more
	fails = []
	if len(silences) != underruns:
		fails.append(f"sound: {len(silences)} silences {silences}, where the play counts {underruns} underruns")
	elif sum((length + 4095) // 4096 for _, length in silences) != silent_blocks:
		fails.append(f"sound: silences {silences}, where the play counts {silent_blocks} silent blocks")
	print(f"  sound: {done} samples in order from output {start}, gain {player.gain / STEP:.6f} "
		f"({20 * math.log10(player.gain / STEP):+.4f} dB), silences {silences}")
	return fails, silences


def check_halfway(disc, gain, sides, start, count, ring):
	"""#408: the outputs halfway between two samples of a play at half the SCSP's rate, from the place start in the
	output on. The slot interpolates between the sample at its place and the next one ("primary interpolation",
	ST-077-R2 p. 11), so each of them is the two samples' mean times the play's gain. At the end of a lap of the ring
	the next one is the sample at LEA, which must be the ring's first again (p. 38): that is, the sound's next sample,
	which the SH-2 wrote there with the ring's block 0. Returns the FAIL texts."""
	outputs = disc.sides
	worst, fails = 0.0, []
	ends = [i for i in range(ring - 1, count - 1, ring)]
	for i in range(ATTACK, count - 1):
		at = start + 2 * i + 1
		for c in range(2):
			want = (sides[c][i] + sides[c][i + 1]) / 2
			off = abs(outputs[c][at] - gain * want)
			worst = max(worst, off)
			if off >= NEAR:
				got = round(outputs[c][at] / gain, 1)
				if i in ends:
					fails.append(f"sound: the output between samples {i} and {i + 1}, the end of a lap of the ring, is {got}, "
						f"not {want}: the sample at LEA isn't the ring's first (ST-077-R2 p. 38)")
				else:
					fails.append(f"sound: the output between samples {i} and {i + 1} is {got}, not their mean {want} "
						f"(ST-077-R2 p. 11)")
				break
		if fails:
			break
	if not ends:
		fails.append(f"sound: a play of {count} samples never ends a lap of the ring's {ring}: no sample at LEA is heard")
	if not fails:
		print(f"  sound: the {count - 1 - ATTACK} outputs halfway are their samples' mean, the end of the lap at samples "
			f"{ends} too, within {worst / STEP:.2f} of a 16-bit step")
	return fails


def check_plays(disc):
	"""Every disc's play goes without a delay: no underrun, and nothing but the sound."""
	fails = []
	if disc.stats["underruns"] or disc.stats["silent_blocks"]:
		fails.append(f"underruns: {disc.stats['underruns']}, with {disc.stats['silent_blocks']} silent blocks; there must be none")
	return fails


def long_sequence(h, sounds, extra=0):
	# As much as any of these discs plays.
	return sequence(sounds["LONG"], 2, LONG_RATE * 60, h["LOOP_START"] + extra)


def check_paced(disc, job):
	"""--paced (#1122): no update once the feed was full took more than a sector or wrote more than its share."""
	if job:
		share = -(-FRAME_SLICES // (FRAME_SLICES * SLICE * PACED_UPDATES // LONG_RATE)) * SLICE
	else:
		share = -(-(-(-LONG_RATE // PACED_UPDATES)) // SLICE) * SLICE
	samples, sectors = disc.word("W_MOST_SAMPLES"), disc.word("W_MOST_SECTORS")
	print(f"  once the feed was full, an update wrote {samples} samples at most (a share is {share}) and took {sectors} "
		"sectors")
	fails = []
	if not 0 < samples <= share:
		fails.append(f"an update wrote {samples} samples, not {share} at most")
	if sectors != 1:
		fails.append(f"an update took {sectors} sectors, not 1 at most")
	return fails


def check_shared(disc, h, files):
	"""--shared (#1224): the background reads' bytes, and the pictures that came late."""
	chunks, bad, pictures, late = (disc.word(w) for w in ("W_CHUNKS", "W_CHUNKS_BAD", "W_PICTURES", "W_LATE"))
	print(f"  background reads: {chunks} of {h['CHUNK']} bytes, {bad} wrong; pictures {pictures}, late {late}; waited at the "
		f"most: the sound for the reads {disc.word('W_HELD') / 1000:.0f} ms, they for it {disc.word('W_BEHIND') / 1000:.0f} ms"
		+ (f"; {disc.stats['refills']} reads of the sound's, one with nothing new for {disc.stats['refill_wait_max']} updates "
		f"at most, least ahead {disc.stats['sectors_ahead_min']} sectors and {disc.stats['samples_ahead_min']} samples"
		if disc.name != "audio_stream_alone" else ""))
	fails = []
	if bad:
		fails.append(f"{bad} background reads gave other bytes than the file's, or failed")
	# AST_BROKEN's program ends as its sound fails, before a read may have ended; AST_READS's and AST_TWO's wait in
	# blocking reads, which go before the background ones, most of their frames.
	least = {"audio_stream_broken": 0, "audio_stream_reads": 1, "audio_stream_two": 1}.get(disc.name, disc.frames // 60)
	if chunks < least:
		fails.append(f"only {chunks} background reads ended in {disc.frames} frames")
	want = fnv(h, files[0][:h["POOL"]])
	if disc.word("W_POOL_HASH") != want:
		fails.append(f"the bytes the reads are compared with are {disc.word('W_POOL_HASH'):08X}, not the file's {want:08X}")
	return fails


def check_alone(disc, h, sounds, files):
	fails = [] if disc.word("W_DONE") == h["DONE"] else [f"not done in {disc.frames} frames"]
	if disc.word("W_FAILED"):
		fails.append(f"main.c:{disc.word('W_FAILED')} failed")
	return fails


def check_loop(disc, h, sounds, _):
	sides = long_sequence(h, sounds)
	fails = disc.check_record("playing") + check_sound_ram(disc, sides, 120) + check_plays(disc)
	fails += check_loop_sound(disc, sides)[0]
	if disc.stats["loops"] < 1:
		fails.append("it never went back to the loop's sample")
	return fails


def check_voice(disc, h, sounds, _):
	"""The voice, the stopped play and the voice again, each with silence around it."""
	fails = disc.check_record("stopped") + check_plays(disc)
	# A mono sound in the centre comes out the same on both sides.
	voice = sequence(sounds["VOICE"], 1, h["VOICE_SAMPLES"]) * 2
	whole = sequence(sounds["LONG"], 2, LONG_RATE * 3)
	blocks = disc.word("W_SEEN")
	if blocks != h["VOICE_SAMPLES"] // 4096:
		fails.append(f"sound RAM: {blocks} whole blocks of the voice, not {h['VOICE_SAMPLES'] // 4096}")
	player = Player(disc)
	places = []
	for name, sides, count, step in (("the voice", voice, h["VOICE_SAMPLES"], 2), ("the stopped play", whole, None, 1),
			("the voice again", voice, h["VOICE_SAMPLES"], 2)):
		fail = player.begin(sides, step)
		if fail:
			return fails + [f"{name}: {fail}"]
		start = player.at
		done = player.match(sides, 0, count or len(sides[0]), step, attack=ATTACK)
		if count and done != count:
			return fails + [f"{name}: sound: sample {done} is {player.values(player.at)}, not {tuple(s[done] for s in sides)}"]
		if step == 2:
			fails += [f"{name}: {f}" for f in check_halfway(disc, player.gain, sides, start, count,
				h["VOICE_BLOCKS"] * RING_BLOCK)]
		# The stopped play ends in the key off's release, which fades what it was playing; the voice's last sample
		# goes on to 0 in the outputs after it. Then, silence.
		tail = player.sound_skip()
		if tail > TAIL:
			return fails + [f"{name}: sound: {tail} outputs more after its end"]
		places.append((start, done))
		if name == "the stopped play" and not 0.5 < done / (h["STOP_FRAMES"] * LONG_RATE / 60) < 1:
			fails.append(f"{name}: {done} samples in {h['STOP_FRAMES']} frames")
	player.silence_skip()
	if player.at != len(disc.sides[0]):
		fails.append(f"sound: something more at output {player.at}")
	print(f"  sound: (output, samples) {places}, then silence")
	return fails


def check_reads_bytes(disc, h, files):
	"""What every way of reading the disc gave while a sound played."""
	data, pack = files
	fails = []
	small = b"".join(data[i * h["SMALL_STEP"] * 2048:][:2048] for i in range(h["SMALL_READS"]))
	for at, what, want in (("READ_SECTORS", "cd_block_sectors_read()", data), ("READ_SMALL", "cd_block_sector_read()", small),
			("READ_FOPEN", "fopen() and fread()", data), ("READ_FS_LOAD", "fs_load()", pack)):
		got = disc.word("W_RESULTS", h[at])
		if got != fnv(h, want):
			fails.append(f"{what} gave other bytes than the file's: {got:08X}, not {fnv(h, want):08X}")
	return fails


def check_reads(disc, h, sounds, files):
	sides = long_sequence(h, sounds)
	fails = disc.check_record("playing") + check_plays(disc) + check_loop_sound(disc, sides)[0]
	fails += check_reads_bytes(disc, h, files)
	if not disc.word("W_SHARED") and disc.word("W_RESULTS", h["READ_EMPTIED"]) != 1:
		fails.append(f"the emptied partition was read again {disc.word('W_RESULTS', h['READ_EMPTIED'])} times, not once")
	print(f"  the other reads' bytes are the files'; resumed {disc.stats['resumed']}, read again {disc.stats['read_again']}, "
		f"least ahead {disc.stats['samples_ahead_min']} samples and {disc.stats['sectors_ahead_min']} sectors")
	print(f"  {again_text(disc.stats)}")
	return fails


def check_late(disc, h, sounds, _):
	after = [disc.word("W_RESULTS", s) for s in range(h["LATE_STAGES"])]
	fails = disc.check_record("playing")
	if after[0] != 0 or after[1] != 1 or after[2] != 1 or after[3] < 2 or disc.stats["underruns"] != after[3]:
		fails.append(f"underruns after each stage: {after}; there must be 0 after {h['LATE_STALL_SHORT']} frames without an "
			f"update, 1 after {h['LATE_STALL_LONG']}, still 1 with the drive held for {h['LATE_HOLD_SHORT']}, and more "
			f"for {h['LATE_HOLD_LONG']}")
	more, silences = check_loop_sound(disc, long_sequence(h, sounds), disc.stats["underruns"], disc.stats["silent_blocks"])
	print(f"  underruns after each stage {after}, silent blocks {disc.stats['silent_blocks']}")
	print(f"  {again_text(disc.stats)}")
	return fails + more


def check_broken(disc, h, sounds, _):
	fails = disc.check_record("failed")
	# It's read again three times, and fails the fourth (stream.c's FRAME_TRIES).
	if disc.stats["read_again"] != 3:
		fails.append(f"read again {disc.stats['read_again']} times, not 3")
	# The control of the reasons (#821): all four tries are the broken frame's, and nothing else is read again.
	print(f"  {again_text(disc.stats)}")
	reasons = tuple(disc.stats[k] for k in ("again_fewer", "again_more", "again_transfer", "again_frame"))
	if reasons != (0, 0, 0, 4) or (disc.stats["bad_header_0"], disc.stats["bad_header_1"]) == (0, 0):
		fails.append(f"read again by reason {reasons} and a bad header {disc.stats['bad_header_0']:08X} "
			f"{disc.stats['bad_header_1']:08X}: the broken frame's 4 tries alone, and its header, were expected")
	player = Player(disc)
	sides = long_sequence(h, sounds)
	fail = player.begin(sides)
	if fail is None:
		done = player.match(sides, 0, h["BROKEN_FRAME"] * 5120, attack=ATTACK)
		print(f"  sound: {done} samples in order, then it failed")
	player.at = len(disc.sides[0]) - LONG_RATE
	if player.silence_skip() != LONG_RATE:
		fails.append("sound: the last second isn't silence")
	return fails


def check_cost(disc, h, sounds, _):
	fails = disc.check_record("playing") + check_plays(disc) + check_loop_sound(disc, long_sequence(h, sounds))[0]
	return fails + check_times(disc, h, "")


def check_times(disc, h, what):
	fails = []
	calls, time, longest, wall = (disc.word(w) for w in ("W_CALLS", "W_TIME", "W_LONGEST", "W_WALL"))
	if calls != h["COST_FRAMES"] or not 0 < longest <= time < wall:
		return fails + [f"times that can't be: {calls} calls of {time} us in all, {longest} us the longest, in {wall} us"]
	print(f"  codec_stream_update(){what}: {100 * time / wall:.1f}% of the master, {time / calls:.0f} us a call, {longest} us the "
		f"longest, {calls} calls in {wall / 1e6:.2f} s; least ahead {disc.stats['samples_ahead_min']} samples and "
		f"{disc.stats['sectors_ahead_min']} sectors")
	return fails


def slot_step(rate):
	"""The slot's step for a sound of rate, in 1/1024 of a sample an output, from 22,050 to 44,099 Hz: OCT -1, and FNS by
	the manual's pitch (ST-077-R2 p. 73)."""
	return (1024 + round((2 * rate / 44100 - 1) * 1024)) // 2


def check_mix(disc, h, sounds):
	"""Two sounds in the output (#487): sound 0, LONG.QOA looping, from its start to the end, and over it sound 1's
	plays of VOICE32.QOA, found in what the output has over sound 0. Returns (fails, plays as (output after sound 0's
	start, outputs that matched), the outputs from sound 0's start to the recording's end)."""
	music = long_sequence(h, sounds)
	player = Player(disc)
	fail = player.begin(music)
	if fail:
		return [fail], [], 0
	start, gain = player.at, player.gain
	over = [[o - gain * m for o, m in zip(disc.sides[c][start:], music[c])] for c in range(2)]
	end = len(over[0])
	if end < len(disc.sides[0]) - start:
		return [f"sound: sound 0 plays past the {len(music[0])} samples this test works out"], [], end
	voice = sounds["VOICE32"]
	count = len(voice)
	step = slot_step(VOICE32_RATE)
	# Each slot rounds on its own, so their sum may be twice as far.
	near = 2 * NEAR
	left, right = over

	def is_voice(at, m):
		i, frac = divmod(m * step, 1024)
		a = voice[i % count]
		want = gain * (a + (((voice[(i + 1) % count] - a) * frac) >> 10))
		return abs(left[at] - want) < near and abs(right[at] - want) < near

	def quiet(at):
		return abs(left[at]) < near and abs(right[at]) < near

	plays, k = [], ATTACK
	while k < end:
		if quiet(k):
			k += 1
			continue
		s = next((s for s in range(max(0, k - ATTACK - 8), k + 3)
			if s + ATTACK + 2048 <= end and all(is_voice(s + m, m) for m in range(ATTACK, ATTACK + 2048))), None)
		if s is None:
			return [f"sound: at output {k} after sound 0's start, it has ({left[k] / gain:.1f}, {right[k] / gain:.1f}) over "
				f"sound 0, which is no start of the voice"], plays, end
		# The voice looping repeats; a play that doesn't ends at its last sample, and after it goes to 0.
		m = ATTACK
		while s + m < end and is_voice(s + m, m):
			m += 1
		plays.append((s, m))
		# Its end, or the key off's release, and then sound 0 alone again.
		k = s + m
		k = max((j + 1 for j in range(k, min(end, k + TAIL)) if not quiet(j)), default=k)
	print(f"  sound: sound 0 from output {start}, gain {gain / STEP:.6f}, {end} outputs to the end; over it the voice "
		f"at (output, outputs) {plays}, and nothing else")
	return [], plays, end


def check_second(disc):
	"""Sound 1 goes without a delay too."""
	stats = dict(zip(STATS, disc.words[disc.h["W_SECOND"]:]))
	ended = disc.word("W_SECOND_UNDERRUNS")
	print(f"  sound 1: least ahead {stats['samples_ahead_min']} samples and {stats['sectors_ahead_min']} sectors, "
		f"read again {stats['read_again']}")
	if ended or stats["underruns"]:
		return [f"sound 1: underruns: {ended} in the plays that ended, {stats['underruns']} in the last"]
	return []


def stages_print(disc, h):
	"""The steps of the other reads: ms, sound 1's underruns so far, the least samples ahead so far of the two sounds."""
	names = sorted(((v, k[6:].lower()) for k, v in h.items() if k.startswith("STAGE_") and k != "STAGE_WORDS"))
	for at, name in names:
		us, under, first, second = disc.words[h["W_STAGES"] + at * h["STAGE_WORDS"]:][:h["STAGE_WORDS"]]
		print(f"    {name:<11} {us / 1000:8.1f} ms, sound 1's underruns {under}, least ahead {first} and {second}")


def check_two(disc, h, sounds, files):
	stages_print(disc, h)
	fails = disc.check_record("playing") + check_plays(disc) + check_second(disc) + check_reads_bytes(disc, h, files)
	calls, inside, failed = (disc.word(w) for w in ("W_HANDLER", "W_HANDLER_INSIDE", "W_HANDLER_FAILED"))
	print(f"  the handler's Get Status: {calls} calls, {inside} inside codec_stream_update(), {failed} failed; sound 0 "
		f"read again {disc.stats['read_again']}, least ahead {disc.stats['samples_ahead_min']} samples and "
		f"{disc.stats['sectors_ahead_min']} sectors")
	if not disc.word("W_SHARED") and (not inside or failed):
		fails.append(f"the handler's Get Status: {calls} calls, {inside} inside codec_stream_update(), {failed} failed")
	mix, plays, end = check_mix(disc, h, sounds)
	fails += mix
	if mix:
		return fails
	if len(plays) != 3:
		return fails + [f"sound: the voice heard {len(plays)} times, not 3"]
	# The outputs up to the last sample, and the ones from it to the silence after it.
	step = slot_step(VOICE32_RATE)
	whole = (h["VOICE32_SAMPLES"] - 1) * 1024 // step
	if not whole <= plays[0][1] <= whole + 1024 // step + 2:
		fails.append(f"sound: the voice's first play, {plays[0][1]} outputs, not its {whole}")
	# How long it is heard depends on where the drive was: it may first end a range of sound 0's, up to 64 sectors
	# (CODEC_STREAM_SECTORS_AHEAD) or 427 ms at 150 a second, and three blocks take 160 ms more to decode, of the
	# stop's 667. The same library gave 14,905 outputs here, and 4,531 with the buffers sized (#1026).
	if not 0.1 < plays[1][1] / (h["TWO_STOP_FRAMES"] * LONG_RATE / 60) < 1:
		fails.append(f"sound: the voice stopped after {h['TWO_STOP_FRAMES']} frames played {plays[1][1]} outputs")
	if plays[2][1] <= whole or sum(plays[2]) < end - TAIL:
		fails.append(f"sound: the voice looping, {plays[2]}, doesn't go on to the end at {end}")
	return fails


def check_cost_two(disc, h, sounds, _):
	fails = disc.check_record("playing") + check_plays(disc) + check_second(disc)
	mix, plays, end = check_mix(disc, h, sounds)
	fails += mix
	if not mix and len(plays) != 1:
		fails.append(f"sound: the voice heard {len(plays)} times, not once")
	return fails + check_times(disc, h, " for two sounds")


def check_change(disc, h, sounds, _):
	"""#1029: each file goes on from the sample after the last one the feed had, with no silence."""
	written, ahead, least = ([disc.word("W_RESULTS", n * h["CHANGE_WORDS"] + h[at]) for n in range(h["CHANGES"])]
		for at in ("CHANGE_WRITTEN", "CHANGE_AHEAD", "CHANGE_LEAST"))
	fails = disc.check_record("playing") + check_plays(disc)
	if sorted(set([0] + written)) != [0] + written:
		return fails + [f"the changes came after {written} samples"]
	most = LONG_RATE * 60
	loops = [h["LOOP_START"], 0, None, 0]
	names = ["LONG", "SECOND", "LONG", "SECOND"]
	counts = [b - a for a, b in zip([0] + written, written + [most])]
	if counts[2] != h["LONG_SAMPLES"]:
		fails.append(f"the play with no loop had {counts[2]} samples written, not its {h['LONG_SAMPLES']}")
	sides = [[], []]
	for name, loop, count in zip(names, loops, counts):
		for side, more in zip(sides, sequence(sounds[name], 2, count, loop)):
			side += more
	fails += check_sound_ram(disc, sides, 60) + check_loop_sound(disc, sides)[0]
	print("  changed after " + ", ".join(f"{w} samples, heard {a * 1000 / LONG_RATE:.0f} ms later, "
		f"{m * 1000 / LONG_RATE:.0f} left at the least" for w, a, m in zip(written, ahead, least)))
	return fails


def check_start(disc, h, sounds, _):
	"""#1046: plays from a sample, their places, a pause and a change at a place."""
	fails = disc.check_record("playing") + check_plays(disc)
	if disc.word("W_RESULTS", h["START_UNDERRUNS"]):
		fails.append(f"underruns: {disc.word('W_RESULTS', h['START_UNDERRUNS'])} in the plays before the last")
	at = {k: disc.word("W_RESULTS", h["START_" + k]) for k in ("STOPPED_AT", "PAUSED_AT", "KEPT", "KEPT_END", "WRITTEN", "NEXT")}
	if not at["PAUSED_AT"] == at["KEPT"] == at["KEPT_END"] < h["LONG_SAMPLES"]:
		return fails + [f"the place wasn't kept: {at}"]
	turn = h["LONG_SAMPLES"] - h["LOOP_START"]

	def on(place, count):
		"""The file's sample count after place."""
		n = place + count
		return n if n < h["LONG_SAMPLES"] else h["LOOP_START"] + (n - h["LONG_SAMPLES"]) % turn

	whole = sequence(sounds["LONG"], 2, LONG_RATE * 30, h["LOOP_START"])
	second = sequence(sounds["SECOND"], 2, LONG_RATE * 30, 0)
	written = at["WRITTEN"]
	if at["NEXT"] != on(at["KEPT"], written):
		fails.append(f"the next sample was {at['NEXT']}, where the feed had {written} from {at['KEPT']} on")
	last = [side[at["KEPT"]:][:written] + more[h["START_SECOND"]:] for side, more in zip(whole, second)]
	fails += check_sound_ram(disc, last, 1)
	player = Player(disc)
	places = []
	for name, sides, start, place in (("before the loop's", [s[h["START_BEFORE"]:] for s in whole], h["START_BEFORE"], at["STOPPED_AT"]),
			("after the loop's", [s[h["START_AFTER"]:] for s in whole], h["START_AFTER"], at["PAUSED_AT"]),
			("paused", last, None, None)):
		fail = player.begin(sides)
		if fail:
			return fails + [f"{name}: {fail}"]
		done = player.match(sides, 0, len(sides[0]), attack=ATTACK)
		if place is None:
			if player.at != len(disc.sides[0]):
				fails.append(f"{name}: sound: sample {done} is {player.values(player.at)}, not {tuple(s[done] for s in sides)}")
			elif done <= written:
				fails.append(f"{name}: sound: {done} samples, and the change came after {written}")
			places.append(f"from {at['KEPT']}, {done} samples in order, {done - written} of them after the change")
			continue
		# The samples from place to the first that didn't come out: none is left out if it's 0 or more.
		late = next((n for n in range(disc.h["BLOCKS"] * RING_BLOCK) if on(place, n) == on(start, done)), None)
		if late is None or late > RING_BLOCK + POSITION_SLACK:
			fails.append(f"{name}: the place was {place}, and the last sample heard {on(start, done - 1)}")
		places.append(f"from {start}, {done} samples in order, its place {late} before its end")
		tail = player.sound_skip()
		if tail > TAIL:
			return fails + [f"{name}: sound: {tail} outputs more after its end"]
	print("  " + "; ".join(places))
	return fails


CHECKS = {
	"loop": check_loop,
	"slave": check_loop,
	"voice": check_voice,
	"reads": check_reads,
	"late": check_late,
	"broken": check_broken,
	"cost_master": check_cost,
	"cost_slave": check_cost,
	"two": check_two,
	"cost_two": check_cost_two,
	"change": check_change,
	"start": check_start,
	"alone": check_alone,
}


def control_priority(disc, h, sounds):
	"""--control priority (#1224): with the program's reads ahead of the sound's, the sound runs out."""
	underruns = disc.stats["underruns"]
	print(f"  underruns {underruns}, silent blocks {disc.stats['silent_blocks']}, {disc.word('W_CHUNKS')} background reads")
	if underruns == 0:
		return ["the sound never ran out with its priority taken away"]
	fails, silences = check_loop_sound(disc, long_sequence(h, sounds), underruns, disc.stats["silent_blocks"])
	if fails:
		return fails
	print(f"  the gap: silences at (sample, outputs) {silences[:4]}")
	return []


def control_loop(disc, h, sounds):
	"""The wrong loop point, checked as the right one, must fail in sound RAM and in the sound, at the loop's start."""
	sides = long_sequence(h, sounds)
	fails = disc.check_record("playing")
	first = h["LONG_SAMPLES"]
	# Past the samples that come first, which are the same, both differ at the first one that the two loops don't share.
	wrong = long_sequence(h, sounds, 1)
	first = next(i for i in range(first, len(sides[0])) if any(a[i] != b[i] for a, b in zip(sides, wrong)))
	ram = check_sound_ram(disc, sides, 1)
	block = first // 4096
	if not any(f.startswith("sound RAM") and (f"from sample {first} on" in f or f"block {block} (sample" in f) for f in ram):
		fails.append(f"control: sound RAM doesn't fail at sample {first} (block {block}): {ram}")
	sound = check_loop_sound(disc, sides)[0]
	if not any(f.startswith(f"sound: sample {first} ") for f in sound):
		fails.append(f"control: the sound doesn't fail at sample {first}: {sound}")
	if not fails:
		print(f"ok: the loop that begins a sample late fails in sound RAM ({ram[0]})\n    and in the sound ({sound[0]})")
	return fails


def control_late(disc, h, sounds):
	fails = disc.check_record("playing")
	plays = check_plays(disc)
	sound, silences = check_loop_sound(disc, long_sequence(h, sounds))
	if not plays or not plays[0].startswith("underruns: "):
		fails.append(f"control: the late reads don't show as underruns: {plays}")
	if not sound or "silences" not in sound[0] or not silences:
		fails.append(f"control: the late reads don't show as a silence in the sound: {sound}")
	if not fails:
		print(f"ok: the late reads fail as underruns ({plays[0]})\n    and in the sound ({sound[0]})")
	return fails


def control_noclear(disc, h, sounds):
	fails = disc.check_record("playing")
	sound = check_loop_sound(disc, long_sequence(h, sounds), disc.stats["underruns"], disc.stats["silent_blocks"])[0]
	if not sound or "again, from a lap of the ring before" not in sound[0]:
		fails.append(f"control: the driver that doesn't clear isn't heard repeating an old lap: {sound}")
	if not fails:
		print(f"ok: with a driver that doesn't clear, {sound[0]}")
	return fails


def control_lea(disc, h, sounds):
	"""#408: the SH-2 writes a wrong sample at LEA, so the voice's lap ends between its last sample and that one."""
	fails = disc.check_record("stopped")
	voice = sequence(sounds["VOICE"], 1, h["VOICE_SAMPLES"]) * 2
	player = Player(disc)
	fail = player.begin(voice, 2)
	if fail:
		return fails + [f"control: {fail}"]
	start = player.at
	player.match(voice, 0, h["VOICE_SAMPLES"], 2, attack=ATTACK)
	sound = check_halfway(disc, player.gain, voice, start, h["VOICE_SAMPLES"], h["VOICE_BLOCKS"] * RING_BLOCK)
	if not sound or "the sample at LEA isn't the ring's first" not in sound[0]:
		fails.append(f"control: a wrong sample at LEA isn't heard at the end of the lap: {sound}")
	if not fails:
		print(f"ok: with a wrong sample at LEA, {sound[0]}")
	return fails


def control_lea_ram(disc, h, sounds):
	"""#408: the SH-2 writes a wrong sample at LEA, and the loop's rings in the dump show it."""
	fails = disc.check_record("playing")
	ram = [f for f in check_sound_ram(disc, long_sequence(h, sounds), 1) if "sample at LEA" in f]
	if not ram:
		fails.append("control: a wrong sample at LEA isn't seen in the dump of sound RAM")
	if not fails:
		print(f"ok: with a wrong sample at LEA, {ram[0]}")
	return fails


def control_dma(disc, h, sounds):
	"""#1070: each of the DMA's transfers ends a longword early, and sound RAM shows it."""
	fails = disc.check_record("playing")
	ram = [f for f in check_sound_ram(disc, long_sequence(h, sounds), 1) if "sample at LEA" not in f]
	if not disc.word("W_DMA"):
		fails.append("control: no sample went by the DMA")
	if not ram:
		fails.append("control: a transfer four bytes short isn't seen in sound RAM")
	if not fails:
		print(f"ok: with each transfer four bytes short, {ram[0]}")
	return fails


def control_level(disc, h, sounds):
	"""#17: the loop played at CONTROL_LEVEL, held to LEVEL_TL, must fail at its gain; held to its own, it must pass."""
	sides = long_sequence(h, sounds)
	fails = disc.check_record("playing")
	held = check_loop_sound(disc, sides)[0]
	if not held or not held[0].startswith("sound: gain "):
		fails.append(f"control: the play at TL 0x{CONTROL_LEVEL:02X} held to TL 0x{LEVEL_TL:02X} doesn't fail at its gain: {held}")
	own = check_loop_sound(disc, sides, level=CONTROL_LEVEL)[0]
	if own:
		fails.append(f"control: the play at TL 0x{CONTROL_LEVEL:02X} held to its own TL fails: {own}")
	if not fails:
		print(f"ok: the play at TL 0x{CONTROL_LEVEL:02X} fails at TL 0x{LEVEL_TL:02X} ({held[0]}) and passes at its own")
	return fails


def control_change(disc, h, sounds):
	"""#1029: with a play in each change's place the first sound must stop, and not go on into the second."""
	fails = disc.check_record("playing")
	sides = sequence(sounds["LONG"], 2, LONG_RATE * 60, h["LOOP_START"])
	player = Player(disc)
	fail = player.begin(sides)
	if fail:
		return fails + [f"control: {fail}"]
	done = player.match(sides, 0, len(sides[0]), attack=ATTACK)
	player.sound_skip()
	silence = player.silence_skip()
	if silence < RING_BLOCK:
		fails.append(f"control: after {done} samples the play in a change's place leaves a silence of {silence} outputs")
	if not fails:
		print(f"ok: with a play in the change's place, {done} samples and then {silence} outputs of silence")
	return fails


def start_dma(disc, h):
	"""#1078: how much of each of the disc start's plays the DMA wrote."""
	counts = [disc.word("W_RESULTS", h["START_COUNTS"] + n) for n in range(4)]
	plays = {"before the loop's": counts[:2], "after the loop's": counts[2:],
		"paused": (disc.word("W_BLOCK") * RING_BLOCK + disc.word("W_OFFSET"), disc.word("W_DMA"))}
	fails = []
	for name, (written, dma) in plays.items():
		print(f"  {name}: {dma} of {written} samples by the DMA")
		if dma < DMA_LEAST * written or not written:
			fails.append(f"{name}: only {dma} of {written} samples went by the DMA")
	return fails


def control_phase(disc, h, sounds):
	"""#1078: with every piece decoded to its buffer's start, the sound is the same and the CPU copies the odd ones."""
	fails = check_start(disc, h, sounds, None)
	count = start_dma(disc, h)
	if not count:
		fails.append("control: pieces off the ring's phase aren't seen in the DMA's count")
	if not fails:
		print(f"ok: with the pieces off the ring's phase, {count[0]}")
	return fails


def control_paced(disc, h, sounds):
	fails = check_paced(disc, True)
	if len(fails) != 2:
		return [f"control: without the options an update passed for one with them: {fails}"]
	print(f"ok: without the options, {fails[0]}; {fails[1]}")
	return []


def control_start(disc, h, sounds):
	fails = check_start(disc, h, sounds, None)
	if not any(f.startswith("before the loop's: sound: nothing like its start") for f in fails):
		return [f"control: a play from the file's first sample passed for one from {h['START_BEFORE']}: {fails}"]
	print(f"ok: with the start left out, {fails[-1]}")
	return []


def control_onevoice(disc, h, sounds, files):
	fails = check_two(disc, h, sounds, files)
	if not any(f.startswith("sound: the voice heard 0 times") for f in fails) or len(fails) != 1:
		return [f"control: sound 1 never played must fail for that alone: {fails}"]
	print(f"ok: with sound 1 never played, {fails[0]}")
	return []


def control_handler(disc, h, sounds, files):
	fails = check_two(disc, h, sounds, files)
	if not fails:
		return ["control: with the posted command's answer not read first, the disc passes"]
	print(f"ok: with the posted command's answer not read first, {len(fails)} checks fail: {fails[0]}")
	return []


def control_before(what):
	"""The disc two on a model of the console or the SAROO, with the code as it was before: the check must fail."""
	def check(disc, h, sounds, files):
		fails = check_two(disc, h, sounds, files)
		if not fails:
			return [f"control: with {what}, the disc passes"]
		print(f"ok: with {what}, {len(fails)} checks fail: {fails[0]}")
		return []
	return check


# Each control: the disc, its frames, what of the SDK it replaces (None, "driver": the sound driver that doesn't clear,
# "feed": the SH-2's feed that writes a wrong sample at LEA, "dma": the one whose DMA ends early, "phase": libcodec's
# qoa_feed.c with every piece at its buffer's start, "level": the play's TL set to CONTROL_LEVEL, "change": each
# change a play, "start": every play from the first sample, "onevoice":
# sound 1 left out, "execute": cd_block_cmd_execute() as before #951, "mslc" and "mslc_model": the sound driver on the
# model of a late CA, as before #990 and as it is, "unanswered" and "unanswered_model": cd_block_cmd_execute() on the model
# of a SAROO's missing answers, as before #991 and as it is, "wait" and "wait_model": libcodec's drive.c on the model of
# the console's own drive's WAIT, as before #997 and as it is), and its check, which takes the files too for the disc two.
CONTROLS = {
	"loop": (*WRONG_LOOP, None, control_loop),
	"late": ("late", DISCS["late"], None, control_late),
	"noclear": ("late", DISCS["late"], "driver", control_noclear),
	"lea": ("voice", DISCS["voice"], "feed", control_lea),
	"lea_ram": ("loop", DISCS["loop"], "feed", control_lea_ram),
	"level": ("loop", DISCS["loop"], "level", control_level),
	"dma": ("loop", DISCS["loop"], "dma", control_dma),
	"phase": ("start", DISCS["start"], "phase", control_phase),
	"change": ("change", DISCS["change"], "change", control_change),
	"start": ("start", DISCS["start"], "start", control_start),
	"paced": ("cost_slave", DISCS["cost_slave"], "paced", control_paced),
	"onevoice": ("two", DISCS["two"], "onevoice", control_onevoice),
	"handler": ("two", DISCS["two"], "execute", control_handler),
	"mslc": ("two", DISCS["two"], "mslc", control_before("CA read right after MSLC, on the console's model")),
	"mslc_model": ("two", DISCS["two"], "mslc_model", check_two),
	"unanswered": ("two", DISCS["two"], "unanswered", control_before("a SAROO's missing answers taken as refusals")),
	"unanswered_model": ("two", DISCS["two"], "unanswered_model", check_two),
	"wait": ("two", DISCS["two"], "wait", control_before("a WAIT taken for an error")),
	"wait_model": ("two", DISCS["two"], "wait_model", check_two),
	"priority": ("loop", DISCS["loop"], "priority", control_priority),
}

# What --control lea and lea_ram add to the sample the SH-2 writes at LEA (scsp_feed.c): a quarter of the full scale,
# far past the rounding the checks leave room for.
WRONG_LEA = 0x2000
# scsp_feed.c's write at LEA, and its include of the folder's own header, which the copy takes by its full path.
FEED_LEA = re.compile(r"(SCSP_SOUND_FEED_LEA\(\(uint32_t\)feed->blocks\) \* WORD_SIZE\) =\s*)samples\[part\]\[done\];")
FEED_INCLUDE = '#include "scsp-internal.h"'


# scsp_feed.c's length of a transfer, and the one of --control dma (#1070).
FEED_DMA = re.compile(r"(\.len = body \* WORD_SIZE)(,)")


def feed_wrong_lea(sdk, folder):
	"""libjanus's scsp_feed.c with WRONG_LEA added to the sample it writes at LEA, and nothing else (#408)."""
	return feed_changed(sdk, folder, FEED_LEA, lambda m: f"{m.group(1)}(int16_t)(samples[part][done] + {WRONG_LEA:#x});")


def feed_short_dma(sdk, folder):
	"""libjanus's scsp_feed.c with a longword less in each of the DMA's transfers, and nothing else (#1070)."""
	return feed_changed(sdk, folder, FEED_DMA, r"\1 - 4\2")


# qoa_feed.c's place of a piece in its buffer, and the one of --control phase (#1078).
PIECE_FIRST = "piece->first = (uint16_t)((decoder->feed->offset + decoder->skip) & 1);"


def qoa_feed_no_phase(sdk, folder):
	"""libcodec's qoa_feed.c with every piece at its buffer's start, as before #1078, and nothing else."""
	source = sdk / "janus" / "libcodec" / "qoa_feed.c"
	text = source.read_text(encoding="utf-8")
	if text.count(PIECE_FIRST) != 1:
		raise RuntimeError("qoa_feed.c's place of a piece isn't there once to change")
	text = text.replace(PIECE_FIRST, "piece->first = 0;")
	for name in ("drive.h", "qoa_feed.h"):
		text = text.replace(f'#include "{name}"', f'#include "{(source.parent / name).as_posix()}"')
	folder.mkdir(parents=True, exist_ok=True)
	(folder / "qoa_feed.c").write_text(text, encoding="utf-8", newline="\n")
	return folder / "qoa_feed.c"


def feed_changed(sdk, folder, what, change):
	source = sdk / "janus" / "libjanus" / "scu" / "bus" / "b" / "scsp" / "scsp_feed.c"
	text = source.read_text(encoding="utf-8")
	text, writes = what.subn(change, text)
	if writes != 1 or text.count(FEED_INCLUDE) != 1:
		raise RuntimeError("scsp_feed.c's line to change, or its include, isn't there once")
	text = text.replace(FEED_INCLUDE, f'#include "{(source.parent / "scsp-internal.h").as_posix()}"')
	folder.mkdir(parents=True, exist_ok=True)
	(folder / "scsp_feed.c").write_text(text, encoding="utf-8", newline="\n")
	return folder / "scsp_feed.c"


def execute_changed(sdk, folder, changes):
	"""libjanus's cd-block_execute.c with each of changes, (what is there once, what goes in its place)."""
	source = sdk / "janus" / "libjanus" / "scu" / "bus" / "a" / "cs2" / "cd-block" / "cd-block_execute.c"
	text = source.read_text(encoding="utf-8")
	for old, new in changes:
		if text.count(old) != 1:
			raise RuntimeError(f"cd-block_execute.c doesn't have this once to change: {old!r}")
		text = text.replace(old, new)
	for name in ("cd-block-internal.h", "cd-block/cmd.h"):
		text = text.replace(f'#include "{name}"', f'#include "{(source.parent / name).as_posix()}"')
	folder.mkdir(parents=True, exist_ok=True)
	(folder / "cd-block_execute.c").write_text(text, encoding="utf-8", newline="\n")
	return folder / "cd-block_execute.c"


# #951: cd_block_cmd_execute() without its read of a posted command's answer.
WITHOUT_ANSWER = (("    _posted_answer();\n\n    /* A data command", "    /* A data command"),)
# #991: a SAROO's block, whose answer to a command of _unanswered()'s is the one the last command left.
UNANSWERED_MODEL = (
	("static void\n_answer_read(", "static cd_block_regs_t _left;\n\nstatic void\n_answer_read("),
	("    status->cr4 = MEMORY_READ(16, CD_BLOCK(CR4));\n",
		"    status->cr4 = MEMORY_READ(16, CD_BLOCK(CR4));\n    _left = *status;\n"),
	("    _answer_read(status);\n\n    return true;\n",
		"    if (_unanswered(regs->cr1)) {\n        *status = _left;\n    } else {\n        _answer_read(status);\n    }\n\n"
		"    return true;\n"),
)
# And cd_block_cmd_execute() as it was, which believes it.
UNANSWERED_BELIEVED = (("if ((error != 0) && _unanswered(regs->cr1)) {", "if (false) {"),)


# #997: the console's own block, which answers some Get Then Delete Sector Data with WAIT over its status and doesn't
# carry them out: CR2-CR4 a status report's, neither DRDY nor EHST in HIRQ (#821's photo: 8380 4101 0100 0159). Here a
# Get Status goes in the command's place, and its answer has the flag. //? What makes the block do it isn't known, nor
# how often: 42 to 130 times in a music run (#821), so one in WAIT_EVERY is a figure of ours.
WAIT_EVERY = 7
WAIT_MODEL = (
	("static void\n_answer_read(", "static uint32_t _takes;\nstatic bool _wait;\n\nstatic void\n_answer_read("),
	("    status->cr1 = MEMORY_READ(16, CD_BLOCK(CR1));\n",
		"    status->cr1 = MEMORY_READ(16, CD_BLOCK(CR1)) | (_wait ? (CD_STATUS_WAIT << 8) : 0);\n"),
	("    MEMORY_WRITE(16, CD_BLOCK(CR1), regs->cr1);\n",
		f"    _wait = ((regs->cr1 >> 8) == CODE_DATA_GET_DELETE) && ((++_takes % {WAIT_EVERY}) == 0);\n"
		"    if (_wait) {\n        MEMORY_WRITE(16, CD_BLOCK(CR1), CODE_STATUS << 8);\n"
		"        MEMORY_WRITE(16, CD_BLOCK(CR2), 0);\n        MEMORY_WRITE(16, CD_BLOCK(CR3), 0);\n"
		"        MEMORY_WRITE(16, CD_BLOCK(CR4), 0);\n        return;\n    }\n"
		"    MEMORY_WRITE(16, CD_BLOCK(CR1), regs->cr1);\n"),
)
# And drive.c's reads for the program as they were, for which a WAIT was an error.
WAIT_ASKED = "_transfer_waited(ret = cd_block_transfer_data(0, READ_PARTITION, out, size))"
WAIT_REFUSED = "((ret = cd_block_transfer_data(0, READ_PARTITION, out, size)), false)"


def drive_refused(sdk, folder):
	"""libcodec's drive.c with a WAIT taken for an error in the reads for the program, and nothing else (#997)."""
	source = sdk / "janus" / "libcodec" / "drive.c"
	text = source.read_text(encoding="utf-8")
	if text.count(WAIT_ASKED) != 1:
		raise RuntimeError("drive.c's transfer for the program's reads isn't there once to change")
	text = text.replace(WAIT_ASKED, WAIT_REFUSED)
	for name in ("drive.h", "stream.h"):
		text = text.replace(f'#include "{name}"', f'#include "{(source.parent / name).as_posix()}"')
	folder.mkdir(parents=True, exist_ok=True)
	(folder / "drive.c").write_text(text, encoding="utf-8", newline="\n")
	return folder / "drive.c"


def driver_model(sdk, folder, names):
	"""sdk/sound with driver.c's own names for a test defined, and nothing else (#990)."""
	shutil.copytree(sdk / "sound", folder, dirs_exist_ok=True)
	text = (folder / "driver.c").read_text(encoding="utf-8")
	for name in names:
		if f"defined({name})" not in text:
			raise RuntimeError(f"the driver has no {name}")
	(folder / "driver.c").write_text("".join(f"#define {n}\n" for n in names) + text, encoding="utf-8", newline="\n")
	return folder


def driver_without_clear(sdk, folder):
	"""sdk/sound with the driver's clearing taken out, and nothing else."""
	shutil.copytree(sdk / "sound", folder, dirs_exist_ok=True)
	text = (folder / "driver.c").read_text(encoding="utf-8")
	if text.count(CLEAR) != 1:
		raise RuntimeError("the driver's clearing isn't there once to take out")
	(folder / "driver.c").write_text(text.replace(CLEAR, CLEAR_LEFT_OUT), encoding="utf-8", newline="\n")
	return folder


def command(cmd):
	r = subprocess.run([str(c) for c in cmd], capture_output=True, text=True)
	if r.returncode:
		raise RuntimeError(buildlog.command_failure(cmd, r))


def main():
	parser = argparse.ArgumentParser(description="Streamed sound (#17) on the native emulator.")
	parser.add_argument("reference", help="the repository's build of the sdk (its CMakeCache.txt)")
	parser.add_argument("--disc", action="append", choices=[*DISCS, ALONE[0]], help="only this disc (may be repeated)")
	parser.add_argument("--control", choices=CONTROLS, help="a control, which passes when its check fails as it must")
	parser.add_argument("--sized", action="store_true", help="the discs with each sound's buffers sized for it (#1026)")
	parser.add_argument("--dma", action="store_true", help="the samples to sound RAM by the SCU's DMA (#1070)")
	parser.add_argument("--shared", action="store_true", help="the drive shared with background reads (#1224)")
	parser.add_argument("--paced", action="store_true", help="one sector an update and a job's share one update's (#1122)")
	parser.add_argument("--build-only", action="store_true", help="build the discs and stop, for a console")
	parser.add_argument("--keep", metavar="FOLDER", help="build and run in this folder and keep it")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()
	if args.control and args.disc:
		parser.error("--control has its own disc")
	run = None
	if not args.build_only:
		try:
			run = framecheck.resolve_run(args)
		except ValueError as e:
			print(f"audio_stream: {e}")
			return 2
		if run.kind != "native":
			print("audio_stream: --audio needs the native emulator")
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
	project = sdk / "tests" / "audio_stream"
	satasset = Path(entries["SATURN_HOST_TOOLS"]) / ("satasset.exe" if os.name == "nt" else "satasset")
	cmake = os.environ.get("CMAKE") or entries.get("CMAKE_COMMAND") or "cmake"

	keep = Path(args.keep).resolve() if args.keep else None
	base = keep or Path(tempfile.mkdtemp(prefix="janus-audio-stream-"))
	base.mkdir(parents=True, exist_ok=True)
	failures = []
	try:
		h = read_header(project / "audio_stream_test.h", "AST")
		sounds = sounds_make(base / "files", satasset, h)
		files = data_make(base / "files", h)
		shared = args.shared or args.control == "priority"
		names = [CONTROLS[args.control][0]] if args.control else args.disc or (
			[*SHARED, ALONE[0]] if shared else list(DISCS))

		configure = [cmake, "-S", project, "-B", base / "build", "-G", entries["CMAKE_GENERATOR"],
			"--toolchain", entries["CMAKE_TOOLCHAIN_FILE"], f"-DSATURN_SDK={sdk.as_posix()}",
			"-DSATURN_BUILD_SAMPLES=OFF", "-DSATURN_BUILD_TESTS=OFF", f"-DAST_FILES={(base / 'files').as_posix()}",
			f"-DAST_DISCS={';'.join(names)}"]
		if args.sized:
			configure.append("-DAST_SIZED=1")
		if shared:
			configure.append("-DAST_SHARED=1")
		if args.control == "priority":
			configure.append("-DAST_SHARED_LOW=1")
		if args.paced:
			configure.append("-DAST_PACED=1")
		replaced = CONTROLS[args.control][2] if args.control else None
		if args.dma or replaced in ("dma", "phase"):
			configure.append("-DAST_DMA=1")
		if replaced == "driver":
			configure.append(f"-DAST_DRIVER={driver_without_clear(sdk, base / 'driver').as_posix()}")
		elif replaced == "feed":
			configure.append(f"-DAST_FEED={feed_wrong_lea(sdk, base / 'feed').as_posix()}")
		elif replaced == "dma":
			configure.append(f"-DAST_FEED={feed_short_dma(sdk, base / 'feed').as_posix()}")
		elif replaced == "phase":
			configure.append(f"-DAST_QOA_FEED={qoa_feed_no_phase(sdk, base / 'qoa_feed').as_posix()}")
		elif replaced == "level":
			configure.append(f"-DAST_LEVEL={CONTROL_LEVEL}")
		elif replaced == "change":
			configure.append("-DAST_CHANGE_PLAYED=1")
		elif replaced == "start":
			configure.append("-DAST_START_LEFT_OUT=1")
		elif replaced == "onevoice":
			configure.append("-DAST_VOICE_LEFT_OUT=1")
		elif replaced == "execute":
			configure.append(f"-DAST_EXECUTE={execute_changed(sdk, base / 'execute', WITHOUT_ANSWER).as_posix()}")
		elif replaced in ("unanswered", "unanswered_model"):
			changes = UNANSWERED_MODEL + (UNANSWERED_BELIEVED if replaced == "unanswered" else ())
			configure.append(f"-DAST_EXECUTE={execute_changed(sdk, base / 'execute', changes).as_posix()}")
		elif replaced in ("wait", "wait_model"):
			configure.append(f"-DAST_EXECUTE={execute_changed(sdk, base / 'execute', WAIT_MODEL).as_posix()}")
			if replaced == "wait":
				configure.append(f"-DAST_DRIVE={drive_refused(sdk, base / 'drive').as_posix()}")
		elif replaced in ("mslc", "mslc_model"):
			model = ("SOUND_DRIVER_MODEL_CA_LATE",) + (("SOUND_DRIVER_TEST_CA_AT_ONCE",) if replaced == "mslc" else ())
			configure.append(f"-DAST_DRIVER={driver_model(sdk, base / 'driver', model).as_posix()}")
		for name in ("CMAKE_MAKE_PROGRAM", "CMAKE_BUILD_TYPE", "SATURN_HOST_TOOLS", "SATURN_TOOLCHAIN", "LIBYAUL_IP_DIR",
				"SATURN_M68K_TOOLCHAIN"):
			if entries.get(name):
				configure.append(f"-D{name}={entries[name]}")
		# The reference tree's Janus, built once per tree, unless these options change it (#622); never for the
		# controls that put their own code in Janus's place, which no option says to janus_args: AST_FEED changes the
		# janus target's sources and AST_DRIVER's driver waits on janus_stage, targets only a Janus of its own has.
		if replaced in (None, "level", "change", "start", "onevoice", "paced"):
			configure += buildtree.janus_args(entries["CMAKE_CACHEFILE_DIR"], configure)
		command(configure)
		command([cmake, "--build", base / "build"])
		if args.build_only:
			print("\n".join(f"audio_stream: {base / 'build' / f'audio_stream_{n}.cue'}" for n in names))
			return 0

		def one(name):
			frames = CONTROLS[args.control][1] if args.control else dict([*DISCS.items(), ALONE])[name]
			return Disc(run, base / "build" / f"audio_stream_{name}.cue", frames, base / f"run-{name}", h)

		with ThreadPoolExecutor(max_workers=JOBS) as executor:
			discs = [executor.submit(one, name) for name in names]
			for name, future in zip(names, discs):
				print(f"{name}:")
				disc = future.result()
				if args.control:
					extra = (files,) if CONTROLS[args.control][0] == "two" else ()
					fails = CONTROLS[args.control][3](disc, h, sounds, *extra)
				else:
					fails = CHECKS[name](disc, h, sounds, files)
					if disc.word("W_SHARED"):
						fails += check_shared(disc, h, files)
					if args.paced and not args.sized and name in PACED:
						fails += check_paced(disc, PACED[name])
					if args.dma:
						print(f"  {disc.word('W_DMA')} samples of the last play by the DMA")
						if not disc.word("W_DMA"):
							fails.append("no sample of the last play went by the DMA")
						if name == "start":
							fails += start_dma(disc, h)
				failures += [f"{name}: {f}" for f in fails]
	except (RuntimeError, OSError, ValueError) as e:
		print(f"FAIL: {e}")
		return 1
	finally:
		if not keep:
			shutil.rmtree(base, ignore_errors=True)
	for f in failures:
		print(f"FAIL: {f}")
	print("audio_stream: " + ("checks failed" if failures else "passed"))
	return 1 if failures else 0


if __name__ == "__main__":
	sys.exit(main())
