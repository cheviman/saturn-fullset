#!/usr/bin/env python3
"""
Name:         cd_load.py
Description:  The CD block and loading test (#392, #393, #394, #409) on the native emulator: writes the files, builds
              sdk/tests/cd_load's discs against a reference build of the SDK, runs them and checks their records.
              Against a reference of the SDK before those issues, --control checks that each disc's check fails as
              it must there.
Version:      0.2.3
Created:      01-12-2026
Modified:     24-12-2026 (0.2.3: the sectors taken with no Get Sector Number before them, #963),
              16-12-2026 (0.2.2: frames counted from power on with the console drive's boot, #832),
              09-12-2026 (0.2.1: the tree's Janus, buildtree.janus_args, #622)
Author:       Sebastian Toyos

The controls are the same discs built on the SDK before the fix; the reference for the filters and the 0x63 commands
is the native's CD block (its replies and its --events lines).
The first draft of this script was the local worker's, reviewed.
"""

import argparse
import math
import os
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
from sci_out import read_cache
from audio_codecs import read_header
from audio_stream import Lcg, sounds_make, fnv
from frt_perf import CLOCK_HZ

# The discs, and the frames each runs: SDK discs leave the BIOS near frame 855.
DISCS = {
	"filter": 1080,
	"sectors": 1680,
	"load": 2180,
	"noinit": 1380,
	"reinit": 1780,
	"inits": 1380,
	"bench": 2580,
}
# The discs' runs at a time: each is an emulator.
JOBS = 2

# Get Sector Number's code, CR1's high byte (cd-block_cmds.c's cd_block_cmd_sector_number_get()).
GET_SECTOR_NUMBER = 0x51
VDP2_VRAM_SIZE = 0x80000
SOUND_RAM_SIZE = 0x80000

# codec_stream_state_t's names.
STATES = ("STOPPED", "STARTING", "PLAYING", "FAILED", "PAUSED")
# codec_stream_stats_t's fields in theirs.
STATS = ("underruns", "silent_blocks", "samples_ahead", "samples_ahead_min", "sectors_ahead", "sectors_ahead_min",
	"sectors", "loops", "resumed", "read_again")

FS_LOAD_OK = 0
CODEC_STREAM_OK = 0
CODEC_STREAM_ERROR_SOUND = -5

# The first frame of the --events window for "sectors".
EVENTS_FROM = 780

# The master's clock in NTSC 320 mode, the discs' (frt_perf.py's CLOCK_HZ, from cpu/perf.h's table).
CPU_HZ = CLOCK_HZ[0]

# The files' generator's seed: any, the same on every machine.
SEED = 0x5EC7


def files_make(folder, satasset, sdk, h):
	"""LONG.QOA (audio_stream's), SECT.BIN and BIG.BIN in folder: SECT.BIN's and BIG.BIN's bytes."""
	folder.mkdir(parents=True, exist_ok=True)
	h_ast = read_header(sdk / "tests" / "audio_stream" / "audio_stream_test.h", "AST")
	sounds_make(folder, satasset, h_ast)

	rng = Lcg(SEED)
	sect = bytes(rng.next(256) for _ in range(h["SECT_SIZE"]))
	(folder / "SECT.BIN").write_bytes(sect)

	out = bytearray()
	alphabet = b"ETAOINSHRDLU"
	while len(out) < h["BIG_SIZE"]:
		if len(out) >= 64 and rng.next(4) == 0:
			start = len(out) - 1 - rng.next(min(len(out), 1024))
			length = 3 + rng.next(14)
			for i in range(length):
				out.append(out[(start + i) % len(out)])
		else:
			out.append(alphabet[rng.next(len(alphabet))])
	big = bytes(out[:h["BIG_SIZE"]])
	(folder / "BIG.BIN").write_bytes(big)
	return sect, big


class Disc:
	"""A disc's run: its record and its memory."""
	def __init__(self, run, cue, frames, folder, h):
		folder.mkdir(parents=True, exist_ok=True)
		code, lines, stderr = framecheck.run_emulator(run, cue, frames, folder / "frame.png", None, folder / "dump")
		if code not in (0, 1):
			raise RuntimeError(f"{cue.name}, {frames} frames (exit {code}): {stderr[-1000:]}")
		self.name, self.h, self.frames = cue.stem, h, frames
		vram_path = folder / "dump" / "vdp2-vram.bin"
		vdp1_path = folder / "dump" / "vdp1-vram.bin"
		sound_path = folder / "dump" / "sound-ram.bin"
		if not (vram_path.is_file() and vdp1_path.is_file() and sound_path.is_file()):
			raise RuntimeError(f"{cue.name}: a dump is missing")
		vram = vram_path.read_bytes()
		self.vdp1 = vdp1_path.read_bytes()
		self.sound_ram = sound_path.read_bytes()
		if len(vram) != VDP2_VRAM_SIZE or len(self.sound_ram) != SOUND_RAM_SIZE:
			raise RuntimeError(f"{cue.name}: a dump isn't the size of its memory")
		self.words = struct.unpack_from(f">{h['RECORD_WORDS']}I", vram, h["RECORD_OFFSET"])
		if self.word("W_MAGIC") != h["MAGIC"]:
			raise RuntimeError(f"{cue.name} left no record in {frames} frames")
		self.stats = dict(zip(STATS, self.words[h["W_STATS"]:]))

	def word(self, name, at=0):
		return self.words[self.h[name] + at]

	def result(self, at):
		return self.words[self.h["W_RESULTS"] + at]

	def signed(self, value):
		return value - 0x100000000 if value >= 0x80000000 else value

	def state(self):
		state = self.word("W_STATE")
		return STATES[state] if state < len(STATES) else str(state)

	def check_record(self, state=None):
		"""What every disc must have: it finished, nothing it checked itself failed, and how its play is at the end."""
		fails = []
		if self.word("W_DONE") != self.h["DONE"]:
			fails.append(f"not done in {self.frames} frames, {self.state()}")
		if self.word("W_FAILED"):
			fails.append(f"main.c:{self.word('W_FAILED')} failed")
		if state is not None and self.state() != state:
			fails.append(f"{self.state()} at the end, not {state}")
		return fails


def cd_commands(run, cue, frames):
	"""The CD block's commands in the native's --events: a list of (cr1, cr2, cr3, cr4) ints."""
	cmd = [str(run.path), str(cue), str(frames), run.bios, f"--events={EVENTS_FROM}-{frames}"]
	p = subprocess.Popen(cmd, stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, text=True)
	out = []
	for line in p.stdout:
		# "ev cmd cr=XXXX XXXX XXXX XXXX m=... mc=...": CR1 to CR4 (system_bus.cpp).
		if line.startswith("ev cmd cr="):
			words = line[len("ev cmd cr="):].split()[:4]
			out.append(tuple(int(w, 16) for w in words))
	p.wait()
	if p.returncode not in (0, 1):
		raise RuntimeError(f"cd_commands: exit {p.returncode}")
	return out


def mark_at(commands, h, name):
	"""Where the test's mark for this filter (cd_load_test.h's CDL_MARK_*) is in the commands, or None."""
	for i, cmd in enumerate(commands):
		if cmd[0] == h["GET_MODE"] and (cmd[2] >> 8) == h[name]:
			return i
	return None


def transfer_gets(commands, h):
	"""The 0x63 commands after the second mark: the cd_block_transfer_data() and _dmac() reads'. None with no mark."""
	at = mark_at(commands, h, "MARK_TRANSFER")
	if at is None:
		return None
	return [cmd for cmd in commands[at + 1:] if cmd[0] >> 8 == h["GET_DELETE"]]


def looks(commands, h):
	"""The reads' Get Sector Number commands, between the two marks, and how many of their sectors were taken with none
	since the sector before (#963)."""
	at, end = mark_at(commands, h, "MARK_FILTER"), mark_at(commands, h, "MARK_TRANSFER")
	if at is None or end is None:
		return 0, 0
	asked, unasked, since = 0, 0, 0
	for cmd in commands[at + 1:end]:
		if cmd[0] >> 8 == GET_SECTOR_NUMBER:
			asked += 1
			since += 1
		elif cmd[0] >> 8 == h["GET_DELETE"]:
			unasked += since == 0
			since = 0
	return asked, unasked


def check_filter(disc, h):
	fails = disc.check_record()
	for i, filt in enumerate((h["FILTER_A"], h["FILTER_B"])):
		def r(k):
			return disc.result(i * h["FILTER_WORDS"] + h[k])
		if r("F_MODE_AFTER") != h["FILTER_MODE"]:
			fails.append(f"filter {filt}: mode after {r('F_MODE_AFTER'):02X}, not {h['FILTER_MODE']:02X}")
		if r("F_MODE0_AFTER") != r("F_MODE0_BEFORE"):
			fails.append(f"filter {filt}: filter 0's mode changed to {r('F_MODE0_AFTER'):02X}")
		if r("F_CONN_AFTER") >> 8 != h["FILTER_PARTITION"]:
			fails.append(f"filter {filt}: connection after {r('F_CONN_AFTER'):04X}, not partition {h['FILTER_PARTITION']}")
		if r("F_CONN0_AFTER") != r("F_CONN0_BEFORE"):
			fails.append(f"filter {filt}: filter 0's connection changed to {r('F_CONN0_AFTER'):04X}")
		if r("F_CONN_BEFORE") >> 8 == h["FILTER_PARTITION"]:
			fails.append(f"filter {filt}: connection before was already partition {h['FILTER_PARTITION']}")
		print(f"  filter {filt}: mode {r('F_MODE_BEFORE'):02X} -> {r('F_MODE_AFTER'):02X}, "
			f"conn {r('F_CONN_BEFORE'):04X} -> {r('F_CONN_AFTER'):04X}")
	return fails


def check_sectors(disc, h, commands, sect):
	fails = disc.check_record()
	if disc.result(h["S_HASH"]) != fnv(h, sect):
		fails.append(f"sectors: whole file hash {disc.result(h['S_HASH']):08X}, not {fnv(h, sect):08X}")
	if disc.result(h["S_BUSY_HASH"]) != fnv(h, sect):
		fails.append(f"sectors: the busy read's hash {disc.result(h['S_BUSY_HASH']):08X}, not {fnv(h, sect):08X}")
	if disc.result(h["S_ABIN_HASH"]) != fnv(h, sect[:h["ABIN_SIZE"]]):
		fails.append(f"sectors: A.BIN size hash {disc.result(h['S_ABIN_HASH']):08X}, not {fnv(h, sect[:h['ABIN_SIZE']]):08X}")
	transfer = sect[:h["TRANSFER_SECTORS"] * 2048]
	for key, what in (("S_TRANSFER_HASH", "cd_block_transfer_data()"), ("S_DMAC_HASH", "cd_block_transfer_data_dmac()")):
		if disc.result(h[key]) != fnv(h, transfer):
			fails.append(f"sectors: {what}'s hash {disc.result(h[key]):08X}, not {fnv(h, transfer):08X}")

	mark = mark_at(commands, h, "MARK_FILTER")
	if mark is None:
		fails.append("sectors: the mark isn't in the --events")
		return fails

	gets = [cmd for cmd in commands[mark + 1:] if cmd[0] >> 8 == h["GET_DELETE"]]
	asked = sum(cmd[3] for cmd in gets)
	if any(cmd[3] != 1 for cmd in gets):
		fails.append(f"sectors: a Get Then Delete Sector Data asked for {max(cmd[3] for cmd in gets)} sectors")
	# The five reads: SECT.BIN, its first ABIN_SIZE bytes, SECT.BIN again with the busy VBLANK-IN, and the
	# TRANSFER_SECTORS of cd_block_transfer_data() and of cd_block_transfer_data_dmac().
	expected = 2 * h["SECT_SECTORS"] + math.ceil(h["ABIN_SIZE"] / 2048) + 2 * h["TRANSFER_SECTORS"]
	if asked != expected:
		fails.append(f"sectors: {asked} sectors asked, not {expected}")
	# The busy read finds several sectors ready at a time: the ones after the first are known, and not asked for (#963).
	asked_number, unasked = looks(commands, h)
	if unasked == 0:
		fails.append("sectors: every sector was asked for with a Get Sector Number, though several were ready")
	print(f"  sectors: the three reads sent {asked_number} Get Sector Number, and took {unasked} sectors with none")
	tgets = transfer_gets(commands, h)
	if tgets is None:
		fails.append("sectors: the second mark isn't in the --events")
		tgets = []
	elif len(tgets) != 2 * h["TRANSFER_SECTORS"]:
		fails.append(f"sectors: the two transfer calls sent {len(tgets)} 0x63, not {2 * h['TRANSFER_SECTORS']}")
	print(f"  sectors: {len(gets)} 0x63 commands, most {max((cmd[3] for cmd in gets), default=0)}, "
		f"{disc.result(h['S_US']) / 1000:.1f} ms and {disc.result(h['S_ABIN_US']) / 1000:.1f} ms, busy "
		f"{disc.result(h['S_BUSY_US']) / 1000:.1f} ms; the transfer calls' 0x63 counts {[cmd[3] for cmd in tgets]}")
	return fails


def check_load(disc, h, sect, big):
	fails = disc.check_record("PLAYING")
	if disc.result(h["L_STATUS"]) != FS_LOAD_OK:
		fails.append(f"load: fs_load() status {disc.result(h['L_STATUS'])}, not OK")
	if disc.result(h["L_SIZE"]) != h["BIG_SIZE"]:
		fails.append(f"load: fs_load() size {disc.result(h['L_SIZE'])}, not {h['BIG_SIZE']}")
	if disc.result(h["L_HASH"]) != fnv(h, big):
		fails.append(f"load: fs_load() hash {disc.result(h['L_HASH']):08X}, not {fnv(h, big):08X}")
	if disc.result(h["L_FREAD_HASH"]) != fnv(h, sect[:h["FREAD_SIZE"]]):
		fails.append(f"load: fread() hash {disc.result(h['L_FREAD_HASH']):08X}, not {fnv(h, sect[:h['FREAD_SIZE']]):08X}")
	if disc.result(h["L_AGAIN_AFTER"]) != disc.result(h["L_AGAIN_BEFORE"]):
		fails.append(f"load: fopen() emptied the sound's partition: read again {disc.result(h['L_AGAIN_AFTER']) - disc.result(h['L_AGAIN_BEFORE'])} more times")
	if disc.result(h["L_UNDERRUNS_AFTER"]) != disc.result(h["L_UNDERRUNS_LOAD"]):
		fails.append(f"load: fs_load() let the sound run out {disc.result(h['L_UNDERRUNS_AFTER']) - disc.result(h['L_UNDERRUNS_LOAD'])} times")
	if disc.result(h["L_UNDERRUNS_LOAD"]) != disc.result(h["L_UNDERRUNS_BEFORE"]):
		fails.append(f"load: sound ran out {disc.result(h['L_UNDERRUNS_LOAD']) - disc.result(h['L_UNDERRUNS_BEFORE'])} times before fs_load()")
	if disc.vdp1[:h["BIG_SIZE"]] != big:
		fails.append("load: VDP1 VRAM isn't BIG.BIN")
	print(f"  load: {disc.result(h['L_US']) / 1000:.1f} ms, underruns {disc.result(h['L_UNDERRUNS_AFTER'])}, "
		f"read again {disc.result(h['L_AGAIN_AFTER'])}, silent blocks {disc.result(h['L_SILENT_AFTER'])}")
	return fails


def check_noinit(disc, h, sect, big):
	fails = disc.check_record()
	if disc.result(h["L_FREAD_HASH"]) != fnv(h, sect[:h["FREAD_SIZE"]]):
		fails.append(f"noinit: fread() hash {disc.result(h['L_FREAD_HASH']):08X}, not {fnv(h, sect[:h['FREAD_SIZE']]):08X}")
	if disc.result(h["L_STATUS"]) != FS_LOAD_OK:
		fails.append(f"noinit: fs_load() status {disc.result(h['L_STATUS'])}, not OK")
	if disc.result(h["L_HASH"]) != fnv(h, big):
		fails.append(f"noinit: fs_load() hash {disc.result(h['L_HASH']):08X}, not {fnv(h, big):08X}")
	return fails


def check_reinit(disc, h):
	fails = disc.check_record("PLAYING")
	if disc.result(h["R_RAM_HASH"]) != disc.result(h["R_SAMPLE_HASH"]):
		fails.append("reinit: the sample's sound RAM was written over")
	if disc.result(h["R_STATE_AFTER"]) != 0:
		fails.append(f"reinit: the stream went on after scsp_sound_init(), state {disc.result(h['R_STATE_AFTER'])}")
	if disc.signed(disc.result(h["R_PLAY_AFTER"])) != CODEC_STREAM_ERROR_SOUND:
		fails.append(f"reinit: play after init returned {disc.signed(disc.result(h['R_PLAY_AFTER']))}, not ERROR_SOUND")
	if disc.signed(disc.result(h["R_INIT_AGAIN"])) != CODEC_STREAM_OK:
		fails.append(f"reinit: init again returned {disc.signed(disc.result(h['R_INIT_AGAIN']))}, not OK")
	if disc.result(h["R_STATE_AGAIN"]) != 2:
		fails.append(f"reinit: state after play again {disc.result(h['R_STATE_AGAIN'])}, not PLAYING")
	if disc.result(h["R_RAM_HASH_END"]) != disc.result(h["R_SAMPLE_HASH"]):
		fails.append("reinit: the sample's sound RAM was written over again")
	if disc.result(h["R_FEED_AGAIN"]) <= disc.result(h["R_SAMPLE_ADDRESS"]):
		fails.append("reinit: the new feed isn't after the sample")
	print(f"  reinit: feed {disc.result(h['R_FEED_BEFORE']):08X}, sample {disc.result(h['R_SAMPLE_ADDRESS']):08X}, "
		f"new feed {disc.result(h['R_FEED_AGAIN']):08X}, states {disc.result(h['R_STATE_AFTER'])} -> {disc.result(h['R_STATE_AGAIN'])}")
	return fails


def check_inits(disc, h):
	fails = disc.check_record("PLAYING")
	if disc.result(h["I_OK"]) != h["INITS_COUNT"]:
		fails.append(f"inits: {disc.result(h['I_OK'])} inits OK, not {h['INITS_COUNT']}")
	if disc.result(h["I_FREE_ALL"]) != disc.result(h["I_FREE_FIRST"]):
		fails.append("inits: each codec_stream_init() took more sound RAM")
	if disc.signed(disc.result(h["I_OTHER"])) != CODEC_STREAM_ERROR_SOUND:
		fails.append(f"inits: init with more blocks returned {disc.signed(disc.result(h['I_OTHER']))}, not ERROR_SOUND")
	if disc.result(h["I_FREE_OTHER"]) != disc.result(h["I_FREE_FIRST"]):
		fails.append("inits: the refused init took sound RAM")
	if disc.result(h["I_STATE"]) != 2:
		fails.append(f"inits: state at the end {disc.result(h['I_STATE'])}, not PLAYING")
	print(f"  inits: free {disc.result(h['I_FREE_BEFORE'])} -> {disc.result(h['I_FREE_FIRST'])} -> {disc.result(h['I_FREE_ALL'])}, "
		f"{disc.result(h['I_OK'])} OK")
	return fails


def check_bench(disc, h, big):
	fails = disc.check_record()
	if disc.word("W_NEW") != 1:
		fails.append("bench: built without the new functions")
	for w in range(h["BENCH_WAYS"]):
		if disc.result(h["B_HASHES"] + w) != fnv(h, big):
			fails.append(f"bench: way {w} hash {disc.result(h['B_HASHES'] + w):08X}, not {fnv(h, big):08X}")
	way_names = ("plain HWRAM", "service HWRAM", "plain VDP1", "service VDP1")
	for w in range(h["BENCH_WAYS"]):
		times = [disc.result(h["B_US"] + w * h["BENCH_REPS"] + r) for r in range(h["BENCH_REPS"])]
		median = sorted(times)[h["BENCH_REPS"] // 2]
		cycles = median * CPU_HZ / 1e6 / h["BIG_SIZE"]
		print(f"  bench {way_names[w]}: {median / 1000:.1f} ms, {cycles:.2f} cycles a byte")
	for a, b in ((0, 1), (2, 3)):
		diffs = []
		for r in range(h["BENCH_REPS"]):
			ta = disc.result(h["B_US"] + a * h["BENCH_REPS"] + r)
			tb = disc.result(h["B_US"] + b * h["BENCH_REPS"] + r)
			diffs.append(tb - ta)
		plain = sorted(disc.result(h["B_US"] + a * h["BENCH_REPS"] + r) for r in range(h["BENCH_REPS"]))
		median_diff = sorted(diffs)[h["BENCH_REPS"] // 2]
		percent = 100 * median_diff / plain[h["BENCH_REPS"] // 2]
		signs = "".join("+" if d > 0 else "-" for d in diffs)
		print(f"  bench {way_names[b]} vs {way_names[a]}: {signs}, median {percent:.1f}%")
	crc_cycles = disc.result(h["B_CRC_US"]) * CPU_HZ / 1e6 / disc.result(h["B_STREAM"])
	print(f"  bench CRC: {crc_cycles:.2f} cycles a byte, service calls {disc.result(h['B_CALLS'])}")
	return fails


def control_done(disc):
	"""A control's disc must have run to its end: one that stopped half way controls nothing."""
	return [] if disc.word("W_DONE") == disc.h["DONE"] else [f"control: not done in {disc.frames} frames"]


def control_filter(disc, h):
	fails = control_done(disc)
	r = disc.result(h["F_MODE_AFTER"])
	r0 = disc.result(h["F_MODE0_AFTER"])
	if not (r != h["FILTER_MODE"] and r0 == h["FILTER_MODE"]):
		fails.append(f"control: filter A mode after {r:02X}, filter 0 after {r0:02X}; expected old code behavior")
	print(f"  control filter: filter {h['FILTER_A']}'s mode after {r:02X}, filter 0's {r0:02X}")
	return fails


def control_sectors(disc, h, commands, sect):
	fails = control_done(disc)
	mark = mark_at(commands, h, "MARK_FILTER")
	if mark is None:
		fails.append("control: the mark isn't in the --events")
		return fails
	gets = [cmd for cmd in commands[mark + 1:] if cmd[0] >> 8 == h["GET_DELETE"]]
	if not any(cmd[3] > 1 for cmd in gets):
		fails.append("control: no 0x63 command asked for more than 1 sector")
	# Before #392's second change each transfer call took its TRANSFER_SECTORS with one 0x63. A control SDK from
	# before #392's first (0e13c17f) has that too; it has the busy read's commands of 2 as well.
	tgets = transfer_gets(commands, h)
	counts = [cmd[3] for cmd in tgets] if tgets is not None else None
	if counts != [h["TRANSFER_SECTORS"]] * 2:
		fails.append(f"control: the transfer calls' 0x63 counts {counts}, not one of {h['TRANSFER_SECTORS']} each")
	print(f"  control sectors: {len(gets)} 0x63 commands, most {max((cmd[3] for cmd in gets), default=0)}, "
		f"{disc.result(h['S_US']) / 1000:.1f} ms and {disc.result(h['S_ABIN_US']) / 1000:.1f} ms, busy "
		f"{disc.result(h['S_BUSY_US']) / 1000:.1f} ms; the transfer calls' 0x63 counts {counts}")
	return fails


def control_load(disc, h, sect, big):
	fails = control_done(disc)
	if not (disc.result(h["L_UNDERRUNS_AFTER"]) > disc.result(h["L_UNDERRUNS_LOAD"]) and
			disc.result(h["L_AGAIN_AFTER"]) > disc.result(h["L_AGAIN_BEFORE"])):
		fails.append(f"control: underruns {disc.result(h['L_UNDERRUNS_AFTER'])} vs {disc.result(h['L_UNDERRUNS_LOAD'])}, "
			f"read again {disc.result(h['L_AGAIN_AFTER'])} vs {disc.result(h['L_AGAIN_BEFORE'])}")
	print(f"  control load: {disc.result(h['L_US']) / 1000:.1f} ms, underruns {disc.result(h['L_UNDERRUNS_LOAD'])} -> "
		f"{disc.result(h['L_UNDERRUNS_AFTER'])}, silent blocks {disc.result(h['L_SILENT_AFTER'])}, read again "
		f"{disc.result(h['L_AGAIN_BEFORE'])} -> {disc.result(h['L_AGAIN_AFTER'])}")
	return fails


def control_reinit(disc, h):
	fails = control_done(disc)
	# Before #409 the stream goes on as if it played (its new driver opens no feed, so nothing is written yet), and a
	# play then opens its old feed, over the sample.
	if not (disc.result(h["R_STATE_AFTER"]) != 0 and disc.result(h["R_RAM_HASH_END"]) != disc.result(h["R_SAMPLE_HASH"])):
		fails.append(f"control: RAM hash {disc.result(h['R_RAM_HASH'])} vs {disc.result(h['R_SAMPLE_HASH'])}, "
			f"state after {disc.result(h['R_STATE_AFTER'])}")
	print(f"  control reinit: sample {disc.result(h['R_SAMPLE_HASH']):08X}, in sound RAM {disc.result(h['R_RAM_HASH']):08X}, "
		f"at the end {disc.result(h['R_RAM_HASH_END']):08X}, state after scsp_sound_init() {disc.result(h['R_STATE_AFTER'])}")
	return fails


def control_inits(disc, h):
	fails = control_done(disc)
	if disc.result(h["I_OK"]) >= h["INITS_COUNT"]:
		fails.append(f"control: {disc.result(h['I_OK'])} inits OK, expected fewer")
	print(f"  control inits: {disc.result(h['I_OK'])} of {h['INITS_COUNT']} OK, free {disc.result(h['I_FREE_FIRST'])} after "
		f"the first, {disc.result(h['I_FREE_ALL'])} after all")
	return fails


def command(cmd):
	r = subprocess.run([str(c) for c in cmd], capture_output=True, text=True)
	if r.returncode:
		raise RuntimeError(buildlog.command_failure(cmd, r))


def main():
	parser = argparse.ArgumentParser(description="The CD block and loading test (#392, #393, #394, #409).")
	parser.add_argument("reference", help="the repository's build of the sdk (its CMakeCache.txt)")
	parser.add_argument("--disc", action="append", choices=DISCS, help="only this disc (may be repeated)")
	parser.add_argument("--control", action="store_true", help="the reference is the SDK before #392-#409")
	parser.add_argument("--build-only", action="store_true", help="build the discs and stop, for a console")
	parser.add_argument("--keep", metavar="FOLDER", help="build and run in this folder and keep it")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()
	run = None
	if not args.build_only:
		try:
			run = framecheck.resolve_run(args)
		except ValueError as e:
			print(f"cd_load: {e}")
			return 2
		if run.kind != "native":
			print("cd_load: the --events need the native emulator")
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
	project = Path(__file__).resolve().parent / "cd_load"
	satasset = Path(entries["SATURN_HOST_TOOLS"]) / ("satasset.exe" if os.name == "nt" else "satasset")
	cmake = os.environ.get("CMAKE") or entries.get("CMAKE_COMMAND") or "cmake"

	keep = Path(args.keep).resolve() if args.keep else None
	base = keep or Path(tempfile.mkdtemp(prefix="janus-cd-load-"))
	base.mkdir(parents=True, exist_ok=True)
	failures = []
	try:
		h = read_header(project / "cd_load_test.h", "CDL")
		h_ast = read_header(sdk / "tests" / "audio_stream" / "audio_stream_test.h", "AST")
		if h_ast["LONG_SAMPLES"] != h["LONG_SAMPLES"] or h_ast["LOOP_START"] != h["LOOP_START"]:
			raise ValueError("the audio_stream and cd_load headers disagree on LONG.QOA")
		sect, big = files_make(base / "files", satasset, sdk, h)
		names = list(DISCS) if not args.disc else args.disc
		if args.control:
			names = [n for n in names if n != "bench"]

		configure = [cmake, "-S", project, "-B", base / "build", "-G", entries["CMAKE_GENERATOR"],
			"--toolchain", entries["CMAKE_TOOLCHAIN_FILE"], f"-DSATURN_SDK={sdk.as_posix()}",
			"-DSATURN_BUILD_SAMPLES=OFF", "-DSATURN_BUILD_TESTS=OFF", f"-DCDL_FILES={(base / 'files').as_posix()}",
			f"-DCDL_DISCS={';'.join(names)}"]
		for name in ("CMAKE_MAKE_PROGRAM", "CMAKE_BUILD_TYPE", "SATURN_HOST_TOOLS", "SATURN_TOOLCHAIN", "LIBYAUL_IP_DIR",
				"SATURN_M68K_TOOLCHAIN"):
			if entries.get(name):
				configure.append(f"-D{name}={entries[name]}")
		# The reference tree's Janus, built once per tree, unless these options change it (#622).
		configure += buildtree.janus_args(entries["CMAKE_CACHEFILE_DIR"], configure)
		command(configure)
		command([cmake, "--build", base / "build"])
		if args.build_only:
			print("\n".join(f"cd_load: {base / 'build' / f'cd_load_{n}.cue'}" for n in names))
			return 0

		def one(name):
			frames = DISCS[name]
			disc = Disc(run, base / "build" / f"cd_load_{name}.cue", frames, base / f"run-{name}", h)
			if name == "sectors":
				cmds = cd_commands(run, base / "build" / f"cd_load_{name}.cue", frames)
				return disc, cmds
			return disc, None

		with ThreadPoolExecutor(max_workers=JOBS) as executor:
			futures = {name: executor.submit(one, name) for name in names}
			for name, future in futures.items():
				print(f"{name}:")
				disc, cmds = future.result()
				if args.control:
					if name == "filter":
						fails = control_filter(disc, h)
					elif name == "sectors":
						fails = control_sectors(disc, h, cmds, sect)
					elif name == "load":
						fails = control_load(disc, h, sect, big)
					elif name == "reinit":
						fails = control_reinit(disc, h)
					elif name == "inits":
						fails = control_inits(disc, h)
					elif name == "noinit":
						fails = check_noinit(disc, h, sect, big)
					else:
						fails = []
				else:
					if name == "filter":
						fails = check_filter(disc, h)
					elif name == "sectors":
						fails = check_sectors(disc, h, cmds, sect)
					elif name == "load":
						fails = check_load(disc, h, sect, big)
					elif name == "noinit":
						fails = check_noinit(disc, h, sect, big)
					elif name == "reinit":
						fails = check_reinit(disc, h)
					elif name == "inits":
						fails = check_inits(disc, h)
					elif name == "bench":
						fails = check_bench(disc, h, big)
					else:
						fails = []
				failures += [f"{name}: {f}" for f in fails]
	except (RuntimeError, OSError, ValueError) as e:
		print(f"FAIL: {e}")
		return 1
	finally:
		if not keep:
			shutil.rmtree(base, ignore_errors=True)
	for f in failures:
		print(f"FAIL: {f}")
	if args.control:
		print("cd_load: " + ("the controls control" if not failures else "a control didn't control"))
	else:
		print("cd_load: " + ("passed" if not failures else "checks failed"))
	return 1 if failures else 0


if __name__ == "__main__":
	sys.exit(main())