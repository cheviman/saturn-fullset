#!/usr/bin/env python3
"""
    Name:         cd_read.py
    Description:  The background read test's script (#682): writes the files the discs read, builds
                  sdk/tests/cd_read's discs, runs them on the emulator and checks their records.
    Version:      0.6.0
    Created:      10-12-2026
    Modified:     28-12-2026 (0.6.0: the disc video, reads into the VDPs' memories, #1120);
                  23-12-2026 (0.5.1: no sector under way at a V blank in bg and work, #982);
                  21-12-2026 (0.5.0: the disc order, a read that goes before another, #943);
                  21-12-2026 (0.4.0: the disc alt, and no starved sector in bg, cpu and work, #940);
                  21-12-2026 (0.3.0: the discs cpu and work, who copied the sectors, the master's and the DMAC's time a
                  sector, DRIVE's reads into each memory with a cartridge in the slot, #925);
                  21-12-2026 (0.2.0: the stats' late, #715);
                  20-12-2026 (0.2.0: the reads' windows and cost, the turn from a whole empty frame, the base
                  frames' work and draw, and the A-bus probe, #715); 10-12-2026
    Author:       Sebastian Toyos
"""

import argparse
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

# The discs, and the frames each runs: the BIOS starts the program near frame 664, then the reads at a 2x drive's
# 150 sectors a second.
FRAMES = {
	"bg": 1800,
	"cpu": 1800,
	"work": 1800,
	"alt": 2000,
	"order": 1800,
	"sync": 1800,
	"drive": 2800,
	"video": 2600,
}
# The cartridge DRIVE runs with, the native's --cart, and its bytes: the third memory a sector goes to. On a console the
# disc reads into the one it finds, or into none.
DRIVE_CART = "ram-4m"
DRIVE_CART_SIZE = 0x400000
# The discs' runs at a time: each is an emulator.
JOBS = 2

VDP2_VRAM_SIZE = 0x80000
SOUND_RAM_SIZE = 0x80000

# cd_read_stats_t's fields in their order.
STATS = ("sectors", "done", "cancelled", "failed", "ticks", "commands", "yielded", "resumed", "read_again",
	"slice_full", "frt", "windows", "cost", "late", "dma", "cpu", "transfer", "master", "starved",
	"before", "aside", "held", "behind", "blank")

# The FRT's divisor of the CPU's clock as Janus starts it (cpu_init.c: cpu_frt_init(CPU_FRT_CLOCK_DIV_8)).
FRT_DIVISOR = 8

# The file names in the order the record holds them.
FILE_NAMES = ("F64", "F300", "F1M")

# The memories DRIVE reads into, in the order the record holds them (CDR_MEMORY_*).
MEMORY_NAMES = ("high work RAM", "low work RAM", "cartridge")

# The discs' numbers (CDR_DISC): BG 1, SYNC 2, DRIVE 3, CPU 4, WORK 5, ALT 6, ORDER 7, VIDEO 8.
DISC_NUMBERS = {"bg": 1, "sync": 2, "drive": 3, "cpu": 4, "work": 5, "alt": 6, "order": 7, "video": 8}

# ALT's parts in the record's order (CDR_PART_*): the file each reads, the fields its frames must take, and the most
# frames it may.
ALT_PARTS = (
	("ALTERNATE", "F300", lambda frames: frames + frames // 2, "ALTERNATE_FRAMES_MAX"),
	("HELD", "F64", lambda frames: 2 * frames, "HELD_FRAMES_MAX"),
	("FULL", "F64", lambda frames: frames, "FULL_FRAMES_MAX"),
)

# ORDER's parts of two readers in the record's order (CDR_ORDER_*): the most sectors the low one may take once the high
# one waits for it.
ORDER_PARTS = (
	("CUT", "CUT_SECTORS"),
	("PASS", "PASS_SECTORS"),
)

# VIDEO's parts in the record's order (CDR_VPART_*), and the one each is compared with.
VIDEO_PARTS = (("work RAM", 0), ("VDP2, shown bank", 0), ("VDP2, bank no screen uses", 0), ("VDP1 VRAM", 0),
	("work RAM, small", 4), ("colour RAM", 4))
# What a part may take over its work RAM's: missed frames (the native's reads lose some by themselves, #982), and time, a
# tenth and two fields.
VIDEO_MISSED_SLACK = 2
VIDEO_TIME_SLACK = 0.10
# A 60 Hz frame in microseconds.
FRAME_US = 16683


def files_make(folder, satasset, h_ast, h):
	"""LONG.QOA (audio_stream's), F64.BIN, F300.BIN, F1M.BIN and BIG.BIN in folder: their bytes."""
	folder.mkdir(parents=True, exist_ok=True)
	sounds_make(folder, satasset, h_ast)

	files = {}
	for name, size_key, seed_key in (("F64", "F64_SIZE", "F64_SEED"), ("F300", "F300_SIZE", "F300_SEED"),
			("F1M", "F1M_SIZE", "F1M_SEED")):
		rng = Lcg(h[seed_key])
		data = bytes(rng.next(256) for _ in range(h[size_key]))
		(folder / f"{name}.BIN").write_bytes(data)
		files[f"{name}.BIN"] = data

	rng = Lcg(h["PACKED_SEED"])
	alphabet = b"ETAOINSHRDLU"
	out = bytearray()
	while len(out) < h["PACKED_SIZE"]:
		if len(out) >= 64 and rng.next(4) == 0:
			start = len(out) - 1 - rng.next(min(len(out), 1024))
			length = 3 + rng.next(14)
			for i in range(length):
				out.append(out[(start + i) % len(out)])
		else:
			out.append(alphabet[rng.next(len(alphabet))])
	big = bytes(out[:h["PACKED_SIZE"]])
	(folder / "BIG.BIN").write_bytes(big)
	files["BIG.BIN"] = big
	return files


class Disc:
	"""A disc's run: its record and its memory."""
	def __init__(self, run, cue, frames, folder, h, extra_args=None):
		folder.mkdir(parents=True, exist_ok=True)
		code, lines, stderr = framecheck.run_emulator(run, cue, frames, folder / "frame.png", None, folder / "dump",
			extra_args)
		if code not in (0, 1):
			raise RuntimeError(f"{cue.name}, {frames} frames (exit {code}): {stderr[-1000:]}")
		self.name, self.h, self.frames = cue.stem, h, frames
		vram_path = folder / "dump" / "vdp2-vram.bin"
		vdp1_path = folder / "dump" / "vdp1-vram.bin"
		sound_path = folder / "dump" / "sound-ram.bin"
		if not (vram_path.is_file() and vdp1_path.is_file() and sound_path.is_file()):
			raise RuntimeError(f"{cue.name}: a dump is missing")
		self.vram = vram = vram_path.read_bytes()
		self.vdp1 = vdp1_path.read_bytes()
		self.sound_ram = sound_path.read_bytes()
		if len(vram) != VDP2_VRAM_SIZE or len(self.sound_ram) != SOUND_RAM_SIZE:
			raise RuntimeError(f"{cue.name}: a dump isn't the size of its memory")
		self.words = struct.unpack_from(f">{h['RECORD_WORDS']}I", vram, h["RECORD_OFFSET"])

	def word(self, name, at=0):
		return self.words[self.h[name] + at]

	def signed(self, name, at=0):
		value = self.word(name, at)
		return value - 0x100000000 if value >= 0x80000000 else value

	def stat(self, name):
		return self.words[self.h["W_STATS"] + STATS.index(name)]

	def us(self, counts):
		"""FRT counts in microseconds, 0 with no FRT's rate in the record."""
		rate = self.word("W_FRT_1MS")
		return counts * 1000 / rate if rate else 0


def check_record(disc, h, name):
	"""What every disc must have: it finished and nothing it checked itself failed."""
	fails = []
	if disc.word("W_MAGIC") != h["MAGIC"]:
		fails.append("no record in VDP2 VRAM")
		return fails
	if disc.word("W_DISC") != DISC_NUMBERS[name]:
		fails.append(f"disc number {disc.word('W_DISC')}, not {DISC_NUMBERS[name]}")
	if disc.word("W_DONE") != h["DONE"]:
		fails.append(f"not done in {disc.frames} frames")
	if disc.word("W_FAILED"):
		fails.append(f"main.c:{disc.word('W_FAILED')} failed")
	return fails


def check_copies(disc, name):
	"""Who copied the sectors: the CPU in its own disc, the DMAC every one in the others."""
	sectors, dma, cpu = disc.stat("sectors"), disc.stat("dma"), disc.stat("cpu")
	wanted = (0, sectors) if name == "cpu" else (sectors, 0)
	if sectors == 0 or (dma, cpu) != wanted:
		return [f"{sectors} sectors, {dma} copied by the DMAC and {cpu} by the CPU: not {wanted[0]} and {wanted[1]}"]
	# The native gives a transfer no time of its own, so there this says what the console's missed frames would (#982).
	# The CPU's copy lets the V blank's interrupt in between two words, so its sectors don't wait.
	if name != "cpu" and disc.stat("blank"):
		return [f"{disc.stat('blank')} V blanks came with a sector's take under way"]
	return []


def _print_stats(disc, h):
	"""The cd_read_stats_t words, by name, and the ticks' CPU time (frt at W_FRT_1MS counts a millisecond)."""
	base = h["W_STATS"]
	stats = {STATS[i]: disc.words[base + i] for i in range(len(STATS))}
	print(f"  stats: {', '.join(f'{name} {value}' for name, value in stats.items())}")
	if stats["sectors"] and disc.word("W_FRT_1MS"):
		cpu_us = stats["frt"] * 1000 / disc.word("W_FRT_1MS")
		print(f"  ticks' cpu: {cpu_us / 1000:.1f} ms, {cpu_us / stats['sectors']:.1f} us/sector, "
			f"{cpu_us / stats['ticks']:.1f} us/tick")
	if disc.word("W_FRT_1MS"):
		print(f"  windows {stats['windows']}, a take's cost {stats['cost'] * 1000 / disc.word('W_FRT_1MS'):.1f} us "
			"(from GET THEN DELETE to the copy's end, the largest decayed); "
			f"compares set again for being late {stats['late']}")
		print(f"  copied by the DMAC {stats['dma']}, by the CPU {stats['cpu']}; the master "
			f"{disc.us(stats['master']):.1f} us a sector, the DMAC's transfer {disc.us(stats['transfer']):.1f} us "
			"(the last sectors', the largest decayed)")


def _print_timing(disc, h, base_idle_sum, base_idle_min, base_frames, idle_sum, idle_min, read_us, read_sectors):
	"""The timing block shared by bg and sync."""
	# A turn's time from the calibration: a whole empty frame's microseconds over its turns.
	turns = disc.word("W_CALIBRATE_TURNS")
	turn_us = disc.word("W_CALIBRATE_US") / turns if turns else 0
	base_avg = base_idle_sum / base_frames if base_frames else 0
	read_avg = idle_sum / disc.word("W_FRAMES") if disc.word("W_FRAMES") else 0
	rate = read_sectors * 1e6 / read_us if read_us else 0

	print(f"  base: {base_frames} frames, fields {disc.word('W_BASE_FIELDS')}, idle min {base_idle_min} "
		f"avg {base_avg:.1f} turns")
	print(f"  read: {disc.word('W_FRAMES')} frames, fields {disc.word('W_FIELDS')}, missed {disc.word('W_MISSED')}, "
		f"max fields {disc.word('W_FIELDS_MAX')}")
	print(f"  read idle: min {idle_min} avg {read_avg:.1f} turns")
	print(f"  read: {read_us} us, {read_sectors} sectors, {rate:.1f} sectors/s")
	print(f"  turn: {turn_us:.4f} us (an empty frame: {disc.word('W_CALIBRATE_US')} us, {turns} turns); "
		f"the base frames' free time {base_avg * turn_us:.0f} us")
	if base_frames:
		print(f"  base frame: work {disc.word('W_BASE_WORK_US') / base_frames:.0f} us, "
			f"draw {disc.word('W_BASE_DRAW_US') / base_frames:.0f} us")
	if disc.word("W_READ_WORK_US") and disc.word("W_FRAMES"):
		print(f"  read frame: work {disc.word('W_READ_WORK_US') / disc.word('W_FRAMES'):.0f} us, "
			f"draw {disc.word('W_READ_DRAW_US') / disc.word('W_FRAMES'):.0f} us")
	return base_avg, read_avg, turn_us


def _print_files(disc, h, expect):
	"""Each file's hash, bytes and state."""
	for i, name in enumerate(FILE_NAMES):
		at = h["W_FILES"] + i * h["FILE_WORDS"]
		hash_val = disc.words[at + h["FILE_HASH"]]
		bytes_val = disc.words[at + h["FILE_BYTES"]]
		state_val = disc.words[at + h["FILE_STATE"]]
		frame_val = disc.words[at + h["FILE_FRAME"]]
		ok = "ok" if hash_val == expect[name] else "BAD"
		print(f"  {name}.BIN: {hash_val:08X} {ok}, {bytes_val} bytes, state {state_val}, frame {frame_val}")


def check_bg(disc, h, expect, name="bg"):
	"""bg, cpu and work: the files read in the background."""
	fails = check_record(disc, h, name) + check_copies(disc, name)
	if disc.word("W_BASE_FIELDS") != disc.word("W_BASE_FRAMES"):
		fails.append(f"the workload took {disc.word('W_BASE_FIELDS')} fields for {disc.word('W_BASE_FRAMES')} "
			"frames with no read: it doesn't fit a field")
	if not 0 < disc.word("W_CALIBRATE_US") <= h["CALIBRATE_US_MAX"]:
		fails.append(f"the calibration's empty frame took {disc.word('W_CALIBRATE_US')} us, not in "
			f"(0, {h['CALIBRATE_US_MAX']}]")
	_print_files(disc, h, expect)

	for i, name in enumerate(FILE_NAMES):
		at = h["W_FILES"] + i * h["FILE_WORDS"]
		if disc.words[at + h["FILE_HASH"]] != expect[name]:
			fails.append(f"{name}.BIN hash {disc.words[at + h['FILE_HASH']]:08X}, not {expect[name]:08X}")
		if disc.words[at + h["FILE_BYTES"]] != h[f"{name}_SIZE"]:
			fails.append(f"{name}.BIN bytes {disc.words[at + h['FILE_BYTES']]}, not {h[f'{name}_SIZE']}")
		if disc.words[at + h["FILE_STATE"]] != h["STATE_DONE"]:
			fails.append(f"{name}.BIN state {disc.words[at + h['FILE_STATE']]}, not DONE")

	if disc.word("W_MISSED") != 0:
		fails.append(f"missed {disc.word('W_MISSED')} frames")
	if disc.word("W_FIELDS") != disc.word("W_FRAMES"):
		fails.append(f"fields {disc.word('W_FIELDS')}, not frames {disc.word('W_FRAMES')}")
	# The reads took sectors in windows: the ones cd_read_idle() opened in the frames' free time, or work's whole frames.
	if disc.words[h["W_STATS"] + STATS.index("windows")] == 0:
		fails.append("no window opened: the reads didn't go by the frames")
	# Every frame has an idle several takes long, so no read starves (#940).
	if disc.stat("starved"):
		fails.append(f"{disc.stat('starved')} sectors taken with no window, in frames with room for them")

	read_us = disc.word("W_READ_US")
	read_sectors = disc.word("W_READ_SECTORS")
	rate = read_sectors * 1e6 / read_us if read_us else 0
	min_rate = h["DRIVE_SECTORS_PER_SECOND"] * h["THROUGHPUT_MIN_PERCENT"] / 100
	if rate < min_rate:
		fails.append(f"rate {rate:.1f} sectors/s, not {min_rate:.1f}")

	base_avg, read_avg, turn_us = _print_timing(disc, h,
		disc.word("W_BASE_IDLE_SUM"), disc.word("W_BASE_IDLE_MIN"), disc.word("W_BASE_FRAMES"),
		disc.word("W_IDLE_SUM"), disc.word("W_IDLE_MIN"), read_us, read_sectors)

	cost_us_per_frame = (base_avg - read_avg) * turn_us
	pct = cost_us_per_frame / FRAME_US * 100
	cost_us_per_sector = cost_us_per_frame * disc.word("W_FRAMES") / read_sectors if read_sectors else 0
	print(f"  cost: {cost_us_per_frame:.1f} us/frame ({pct:.1f}% of a frame), {cost_us_per_sector:.1f} us/sector")

	_print_stats(disc, h)
	return fails


def check_alt(disc, h, expect):
	"""alt: reads under frames of one and two fields in turn, frames held to two, and frames with no idle (#940)."""
	fails = check_record(disc, h, "alt") + check_copies(disc, "alt")
	for part, (name, file, fields_of, frames_max) in enumerate(ALT_PARTS):
		at = h["W_PARTS"] + part * h["PART_WORDS"]

		def p(key):
			return disc.words[at + h[f"PART_{key}"]]

		frames, size = p("FRAMES"), h[f"{file}_SIZE"]
		print(f"  {name}: {p('BYTES')} of {size} bytes in {frames} frames (at most {h[frames_max]}), "
			f"{p('FIELDS')} fields, {p('STARVED')} sectors with no window, state {p('STATE')}, {p('HASH'):08X}")
		if p("FIELDS") != fields_of(frames):
			fails.append(f"{name}: {frames} frames took {p('FIELDS')} fields, not {fields_of(frames)}")
		if p("STATE") != h["STATE_DONE"] or p("BYTES") != size:
			fails.append(f"{name}: {p('BYTES')} of {size} bytes in {frames} frames, state {p('STATE')}: not DONE")
		elif p("HASH") != expect[file]:
			fails.append(f"{name}: {file}.BIN hash {p('HASH'):08X}, not {expect[file]:08X}")
		if name == "FULL":
			sectors = (size + 2047) // 2048
			if p("STARVED") != sectors:
				fails.append(f"FULL: {p('STARVED')} sectors taken with no window, not all {sectors}")
			if frames < h["FULL_FRAMES_MIN"]:
				fails.append(f"FULL: {frames} frames, not {h['FULL_FRAMES_MIN']} at least: a sector before its time")
	_print_stats(disc, h)
	return fails


def check_order(disc, h, expect):
	"""order: a long low read into sound RAM and a short high one started before what is left of it; and the queue's
	order (#943)."""
	fails = check_record(disc, h, "order") + check_copies(disc, "order")
	held = []
	for part, (name, most_key) in enumerate(ORDER_PARTS):
		at = h["W_ORDER"] + part * h["OPART_WORDS"]

		def p(key):
			return disc.words[at + h[f"OPART_{key}"]]

		most = h[most_key] * 2048
		took, during = p("BEGAN") - p("FROM"), p("ENDED") - p("BEGAN")
		held.append(p("HELD"))
		print(f"  {name}: the low read took {took} bytes before the high one's first (at most {most}) and {during} "
			f"during it, its state then {p('STATE_THEN')}; {p('FRAMES')} frames to the high one's end, held "
			f"{disc.us(p('HELD')) / 1000:.1f} ms; the DMAC's transfer into sound RAM {disc.us(p('TRANSFER')):.1f} us a "
			"sector")
		if p("FROM") < h["HIGH_AT"] or not p("FRAMES"):
			fails.append(f"{name}: the high read didn't start and end inside the low one")
			continue
		if not 0 <= took <= most:
			fails.append(f"{name}: the low read took {took} bytes before the high one's first, not {most} at most")
		if during:
			fails.append(f"{name}: the low read took {during} bytes while the high one was read")
		if p("STATE_THEN") != h["STATE_READING"]:
			fails.append(f"{name}: the low read's state was {p('STATE_THEN')} at the high one's end, not READING")
		if p("LOW_STATE") != h["STATE_DONE"]:
			fails.append(f"{name}: the low read's state is {p('LOW_STATE')} at the part's end, not DONE")
		for read, file in (("HIGH", "F64"), ("LOW", "LOW")):
			if p(f"{read}_HASH") != expect[file]:
				fails.append(f"{name}: the {read.lower()} read's hash {p(f'{read}_HASH'):08X}, not {expect[file]:08X}")
		if not p("GUARD"):
			fails.append(f"{name}: the low read wrote sound RAM beside its own bytes")
	if not 0 < held[0] < held[1]:
		fails.append(f"held {held[0]} counts in CUT and {held[1]} in PASS: cut must wait less")

	# The last part's bytes, in the emulator's own sound RAM: nothing of the test's reads them first.
	low = fnv(h, disc.sound_ram[h["LOW_AT"]:h["LOW_AT"] + h["LOW_LENGTH"]])
	if low != expect["LOW"]:
		fails.append(f"sound RAM's dump holds {low:08X}, not {expect['LOW']:08X}")

	order = disc.word("W_QUEUE_ORDER")
	print(f"  QUEUE: ended in the order {order:X}; {disc.stat('before')} reads went first, "
		f"{disc.stat('aside')} set aside, {disc.us(disc.stat('behind')) / 1000:.1f} ms the longest behind another")
	if order != h["QUEUE_ORDER"]:
		fails.append(f"QUEUE: ended in the order {order:X}, not {h['QUEUE_ORDER']:X}")
	if not disc.word("W_QUEUE_SAME"):
		fails.append("QUEUE: its bytes aren't the ones a blocking read gives")
	if (disc.stat("before"), disc.stat("aside")) != (h["ORDER_BEFORE"], h["ORDER_ASIDE"]):
		fails.append(f"the stats' before and aside {disc.stat('before')} and {disc.stat('aside')}, not "
			f"{h['ORDER_BEFORE']} and {h['ORDER_ASIDE']}")
	if not disc.stat("behind"):
		fails.append("the stats' behind is 0: the low reads waited for nothing")
	_print_stats(disc, h)
	return fails


def check_sync(disc, h, expect):
	fails = check_record(disc, h, "sync")
	if disc.word("W_BASE_FIELDS") != disc.word("W_BASE_FRAMES"):
		fails.append(f"the workload took {disc.word('W_BASE_FIELDS')} fields for {disc.word('W_BASE_FRAMES')} "
			"frames with no read: it doesn't fit a field")
	if not 0 < disc.word("W_CALIBRATE_US") <= h["CALIBRATE_US_MAX"]:
		fails.append(f"the calibration's empty frame took {disc.word('W_CALIBRATE_US')} us, not in "
			f"(0, {h['CALIBRATE_US_MAX']}]")
	_print_files(disc, h, expect)

	for i, name in enumerate(FILE_NAMES):
		at = h["W_FILES"] + i * h["FILE_WORDS"]
		if disc.words[at + h["FILE_HASH"]] != expect[name]:
			fails.append(f"{name}.BIN hash {disc.words[at + h['FILE_HASH']]:08X}, not {expect[name]:08X}")
		if disc.words[at + h["FILE_BYTES"]] != h[f"{name}_SIZE"]:
			fails.append(f"{name}.BIN bytes {disc.words[at + h['FILE_BYTES']]}, not {h[f'{name}_SIZE']}")
		if disc.words[at + h["FILE_STATE"]] != h["STATE_DONE"]:
			fails.append(f"{name}.BIN state {disc.words[at + h['FILE_STATE']]}, not DONE")

	if disc.word("W_MISSED") == 0:
		fails.append("missed no frames, expected blocking reads to miss")

	read_us = disc.word("W_READ_US")
	read_sectors = disc.word("W_READ_SECTORS")
	_print_timing(disc, h,
		disc.word("W_BASE_IDLE_SUM"), disc.word("W_BASE_IDLE_MIN"), disc.word("W_BASE_FRAMES"),
		disc.word("W_IDLE_SUM"), disc.word("W_IDLE_MIN"), read_us, read_sectors)

	_print_stats(disc, h)
	return fails


def check_drive(disc, h, expect):
	fails = check_record(disc, h, "drive") + check_copies(disc, "drive")
	base = h["W_DRIVE"]

	def d(key):
		return disc.words[base + h[key]]

	# A byte range.
	if d("D_RANGE_HASH") != expect["RANGE"]:
		fails.append(f"range hash {d('D_RANGE_HASH'):08X}, not {expect['RANGE']:08X}")
	if d("D_RANGE_STATE") != h["STATE_DONE"]:
		fails.append(f"range state {d('D_RANGE_STATE')}, not DONE")

	# Cancelled halfway.
	if d("D_CANCEL_STATE") != h["STATE_CANCELLED"]:
		fails.append(f"cancel state {d('D_CANCEL_STATE')}, not CANCELLED")
	if not (h["CANCEL_AT"] <= d("D_CANCEL_BYTES") < h["F1M_SIZE"]):
		fails.append(f"cancel bytes {d('D_CANCEL_BYTES')}, not in [{h['CANCEL_AT']}, {h['F1M_SIZE']})")

	# Another read after the cancel.
	if d("D_AFTER_HASH") != expect["F300"]:
		fails.append(f"after hash {d('D_AFTER_HASH'):08X}, not {expect['F300']:08X}")
	if d("D_AFTER_STATE") != h["STATE_DONE"]:
		fails.append(f"after state {d('D_AFTER_STATE')}, not DONE")

	# A blocking read in the middle.
	if d("D_MIDDLE_RET") != 0:
		fails.append(f"middle read returned {d('D_MIDDLE_RET')}, not 0")
	if d("D_MIDDLE_HASH") != expect["F64"]:
		fails.append(f"middle hash {d('D_MIDDLE_HASH'):08X}, not {expect['F64']:08X}")
	if d("D_BIG_HASH") != expect["F1M"]:
		fails.append(f"big hash {d('D_BIG_HASH'):08X}, not {expect['F1M']:08X}")
	if d("D_BIG_STATE") != h["STATE_DONE"]:
		fails.append(f"big state {d('D_BIG_STATE')}, not DONE")
	if d("D_YIELDED") < 1:
		fails.append(f"yielded {d('D_YIELDED')}, not >= 1")

	# A sound from the disc.
	if d("D_STREAM_PLAY") != h["STREAM_PLAYING"]:
		fails.append(f"stream play {d('D_STREAM_PLAY')}, not PLAYING")
	start_stream = disc.signed("W_DRIVE", h["D_START_STREAM"])
	if start_stream != h["ERROR_STREAM"]:
		fails.append(f"start while a sound plays {start_stream}, not ERROR_STREAM")
	if d("D_START_AFTER") != 0:
		fails.append(f"start after the sound's stop {disc.signed('W_DRIVE', h['D_START_AFTER'])}, not 0")
	play_busy = disc.signed("W_DRIVE", h["D_PLAY_BUSY"])
	if play_busy != h["ERROR_BUSY"]:
		fails.append(f"play while a read is queued {play_busy}, not ERROR_BUSY")

	# Packed file.
	if d("D_PACKED_STATUS") != 0:
		fails.append(f"packed status {d('D_PACKED_STATUS')}, not 0")
	if d("D_LOAD_STATUS") != 0:
		fails.append(f"load status {d('D_LOAD_STATUS')}, not 0")
	if d("D_PACKED_HASH") != expect["PACKED"]:
		fails.append(f"packed hash {d('D_PACKED_HASH'):08X}, not {expect['PACKED']:08X}")
	if d("D_PACKED_HASH") != d("D_LOAD_HASH"):
		fails.append(f"packed hash {d('D_PACKED_HASH'):08X} != load hash {d('D_LOAD_HASH'):08X}")

	# A read into each memory, its lines loaded into the cache all along.
	if d("D_CART_SIZE") != DRIVE_CART_SIZE:
		fails.append(f"the cartridge's DRAM {d('D_CART_SIZE'):#x} bytes, not {DRIVE_CART_SIZE:#x}")
	for i, memory in enumerate(MEMORY_NAMES):
		at = base + h["D_MEMORIES"] + i * h["MEMORY_WORDS"]
		stale = disc.words[at + h["MEMORY_STALE"]]
		hash_val = disc.words[at + h["MEMORY_HASH"]]
		print(f"  into {memory}: {hash_val:08X}, {stale} words the cache gave otherwise than the memory")
		if stale:
			fails.append(f"{memory}: {stale} words the cache gave otherwise than the memory")
		if hash_val != expect["F64"]:
			fails.append(f"{memory}: hash {hash_val:08X}, not {expect['F64']:08X}")

	# Done calls, the cartridge's read among them.
	calls = h["DRIVE_DONE_CALLS"] + (1 if d("D_CART_SIZE") else 0)
	if d("D_DONE_CALLS") != calls:
		fails.append(f"done calls {d('D_DONE_CALLS')}, not {calls}")

	print(f"  drive: cancel {d('D_CANCEL_BYTES')} bytes, yielded {d('D_YIELDED')}")
	# The probe: PROBE_READS word reads of each address, every interrupt masked, in FRT counts. Past the cached
	# word's loop, in the CPU's cycles a read (chevoz#268: the native charges the A-bus nothing).
	cached = d("D_PROBE_CACHED")
	if cached == 0 or d("D_PROBE_WRAM") <= cached:
		fails.append(f"probe cached {cached}, wram {d('D_PROBE_WRAM')}: the cache-through reads must cost more")
	for name in ("WRAM", "HIRQ"):
		count = d(f"D_PROBE_{name}")
		cycles = (count - cached) * FRT_DIVISOR / h["PROBE_READS"]
		print(f"  probe {name.lower()}: {count} counts, {cycles:.2f} cycles a read past the loop's "
			f"({cached} counts)")
	print(f"  drive: range {d('D_RANGE_HASH'):08X}, after {d('D_AFTER_HASH'):08X}, middle {d('D_MIDDLE_HASH'):08X}, "
		f"big {d('D_BIG_HASH'):08X}, packed {d('D_PACKED_HASH'):08X}")
	_print_stats(disc, h)
	return fails


def check_video(disc, h, expect, files):
	"""video: reads into the VDP2's and the VDP1's memory, against the same reads into work RAM (#1120)."""
	fails = check_record(disc, h, "video")
	# check_copies() without its blank: a take under way at a V blank is the reads' own matter, not the buffer's.
	sectors, dma, cpu = disc.stat("sectors"), disc.stat("dma"), disc.stat("cpu")
	if not sectors or (dma, cpu) != (sectors, 0):
		fails.append(f"{sectors} sectors, {dma} copied by the DMAC and {cpu} by the CPU: not all by the DMAC")

	def part(p, mode, key):
		return disc.words[h["W_VIDEO"] + (p * h["VMODES"] + mode) * h["VPART_WORDS"] + h[f"VPART_{key}"]]

	f64 = files["F64.BIN"]
	odd = fnv(h, f64[h["VODD_OFFSET"]:h["VODD_OFFSET"] + h["VODD_LENGTH"]])
	small = fnv(h, f64[h["VODD_OFFSET"]:h["VODD_OFFSET"] + h["VSMALL_LENGTH"]])
	for mode, mode_name in ((h["MODE_BG"], "in the background"), (h["MODE_WAIT"], "blocking")):
		print(f"  {mode_name}:")
		for p, (name, ref) in enumerate(VIDEO_PARTS):
			us, missed, frames = part(p, mode, "US"), part(p, mode, "MISSED"), part(p, mode, "FRAMES")
			ref_us, ref_missed = part(ref, mode, "US"), part(ref, mode, "MISSED")
			print(f"    {name}: {us / 1000:.1f} ms, {frames} frames, {missed} of them missed, "
				f"{part(p, mode, 'FIELDS')} fields, a take {disc.us(part(p, mode, 'COST')):.0f} us")
			if part(p, mode, "STATE") != h["STATE_DONE"]:
				fails.append(f"{name}, {mode_name}: state {part(p, mode, 'STATE')}, not DONE")
			is_small = p >= h["VPART_WRAM_SMALL"]
			want = (small, 0) if is_small else (expect["F64"], odd)
			got = (part(p, mode, "HASH"), part(p, mode, "HASH_ODD"))
			if got != want:
				fails.append(f"{name}, {mode_name}: hashes {got[0]:08X} {got[1]:08X}, not {want[0]:08X} {want[1]:08X}")
			if not part(p, mode, "GUARD"):
				fails.append(f"{name}, {mode_name}: the read wrote beside its own bytes")
			if not part(p, mode, "OWN"):
				fails.append(f"{name}, {mode_name}: the program's own words aren't as it wrote them")
			if missed > ref_missed + VIDEO_MISSED_SLACK:
				fails.append(f"{name}, {mode_name}: {missed} frames missed, work RAM's {ref_missed}")
			if us > ref_us * (1 + VIDEO_TIME_SLACK) + 2 * FRAME_US:
				fails.append(f"{name}, {mode_name}: {us} us, work RAM's {ref_us}")
	refusals = [disc.signed("W_VIDEO_REFUSALS", i) for i in range(h["REFUSALS"])]
	print(f"  cd_read_start() with a buffer in the frame buffer: {refusals[:-1]}; ending where it begins: {refusals[-1]}")
	if refusals != [-1] * (h["REFUSALS"] - 1) + [0]:
		fails.append(f"the frame buffer's refusals {refusals}, not {[-1] * (h['REFUSALS'] - 1) + [0]}")

	# The emulator's own memory at the end, read by nothing of the disc's: the last part's bytes in each.
	vram = disc.vram
	texture = disc.word("W_VIDEO_TEXTURE") - 0x25C00000
	for name, memory, at in (("VDP2 bank A0", vram, 0), ("VDP2 bank A1", vram, 0x20000), ("VDP1 VRAM", disc.vdp1, texture)):
		if memory[at:at + len(f64)] != f64:
			fails.append(f"{name}: the dump doesn't hold F64.BIN")
		start = at + h["VODD_AT"]
		if memory[start:start + h["VODD_LENGTH"]] != f64[h["VODD_OFFSET"]:h["VODD_OFFSET"] + h["VODD_LENGTH"]]:
			fails.append(f"{name}: the dump doesn't hold the odd read's bytes")
	_print_stats(disc, h)
	return fails


def check_master(discs):
	"""What a sector costs the master with the DMAC's copy (bg) and with the CPU's (cpu), when both ran."""
	if "bg" not in discs or "cpu" not in discs:
		return []
	dma, cpu = (discs[name].us(discs[name].stat("master")) for name in ("bg", "cpu"))
	print(f"the master, a sector: {dma:.1f} us with the DMAC's copy, {cpu:.1f} us with the CPU's")
	if not 0 < dma < cpu:
		return [f"the DMAC's copy holds the master {dma:.1f} us a sector, the CPU's {cpu:.1f}: not less"]
	return []


def command(cmd):
	r = subprocess.run([str(c) for c in cmd], capture_output=True, text=True)
	if r.returncode:
		raise RuntimeError(buildlog.command_failure(cmd, r))


def main():
	parser = argparse.ArgumentParser(description="The background read test's script (#682).")
	parser.add_argument("reference", help="the repository's build of the sdk (its CMakeCache.txt)")
	parser.add_argument("--discs", default="bg,cpu,work,alt,order,sync,drive,video",
		help="the discs to build and run, comma-separated")
	parser.add_argument("--tag", default="local", help="the build's name for the photo")
	parser.add_argument("--build-only", action="store_true", help="build the discs and stop, for a console")
	parser.add_argument("--keep", metavar="FOLDER", help="build and run in this folder and keep it")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()
	run = None
	if not args.build_only:
		try:
			run = framecheck.resolve_run(args)
		except ValueError as e:
			print(f"cd_read: {e}")
			return 2
		if run.kind != "native":
			print("cd_read: the record is read from the native emulator's dumps")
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
	project = Path(__file__).resolve().parent / "cd_read"
	satasset = Path(entries["SATURN_HOST_TOOLS"]) / ("satasset.exe" if os.name == "nt" else "satasset")
	cmake = os.environ.get("CMAKE") or entries.get("CMAKE_COMMAND") or "cmake"

	keep = Path(args.keep).resolve() if args.keep else None
	base = keep or Path(tempfile.mkdtemp(prefix="janus-cd-read-"))
	base.mkdir(parents=True, exist_ok=True)
	failures = []
	try:
		h = read_header(project / "cd_read_test.h", "CDR")
		h_ast = read_header(sdk / "tests" / "audio_stream" / "audio_stream_test.h", "AST")
		if h_ast["LONG_SAMPLES"] != h["LONG_SAMPLES"] or h_ast["LOOP_START"] != h["LOOP_START"]:
			raise ValueError("the audio_stream and cd_read headers disagree on LONG.QOA")

		files = files_make(base / "files", satasset, h_ast, h)

		expect = {
			"F64": fnv(h, files["F64.BIN"]),
			"F300": fnv(h, files["F300.BIN"]),
			"F1M": fnv(h, files["F1M.BIN"]),
			"RANGE": fnv(h, files["F1M.BIN"][h["RANGE_OFFSET"]:h["RANGE_OFFSET"] + h["RANGE_LENGTH"]]),
			"LOW": fnv(h, files["F1M.BIN"][h["LOW_OFFSET"]:h["LOW_OFFSET"] + h["LOW_LENGTH"]]),
			"PACKED": fnv(h, files["BIG.BIN"]),
		}

		names = [n.strip() for n in args.discs.split(",")]
		for n in names:
			if n not in FRAMES:
				print(f"cd_read: unknown disc {n}")
				return 2

		configure = [cmake, "-S", project, "-B", base / "build", "-G", entries["CMAKE_GENERATOR"],
			"--toolchain", entries["CMAKE_TOOLCHAIN_FILE"], f"-DSATURN_SDK={sdk.as_posix()}",
			"-DSATURN_BUILD_SAMPLES=OFF", "-DSATURN_BUILD_TESTS=OFF", f"-DCDR_FILES={(base / 'files').as_posix()}",
			f"-DCDR_DISCS={';'.join(names)}", f"-DCDR_TAG={args.tag}",
			f"-DCDR_EXPECT_F64=0x{expect['F64']:08X}UL",
			f"-DCDR_EXPECT_F300=0x{expect['F300']:08X}UL",
			f"-DCDR_EXPECT_F1M=0x{expect['F1M']:08X}UL",
			f"-DCDR_EXPECT_RANGE=0x{expect['RANGE']:08X}UL",
			f"-DCDR_EXPECT_LOW=0x{expect['LOW']:08X}UL",
			f"-DCDR_EXPECT_PACKED=0x{expect['PACKED']:08X}UL"]
		for name in ("CMAKE_MAKE_PROGRAM", "CMAKE_BUILD_TYPE", "SATURN_HOST_TOOLS", "SATURN_TOOLCHAIN", "LIBYAUL_IP_DIR",
				"SATURN_M68K_TOOLCHAIN"):
			if entries.get(name):
				configure.append(f"-D{name}={entries[name]}")
		configure += buildtree.janus_args(entries["CMAKE_CACHEFILE_DIR"], configure)
		command(configure)
		command([cmake, "--build", base / "build"])
		if args.build_only:
			print("\n".join(f"cd_read: {base / 'build' / f'cd_read_{n}.cue'}" for n in names))
			return 0

		def one(name):
			frames = FRAMES[name]
			return Disc(run, base / "build" / f"cd_read_{name}.cue", frames, base / f"run-{name}", h,
				["--cart", DRIVE_CART] if name == "drive" else None)

		with ThreadPoolExecutor(max_workers=JOBS) as executor:
			futures = {name: executor.submit(one, name) for name in names}
			discs = {}
			for name, future in futures.items():
				print(f"{name}:")
				disc = discs[name] = future.result()
				if name in ("bg", "cpu", "work"):
					fails_disc = check_bg(disc, h, expect, name)
				elif name == "alt":
					fails_disc = check_alt(disc, h, expect)
				elif name == "order":
					fails_disc = check_order(disc, h, expect)
				elif name == "sync":
					fails_disc = check_sync(disc, h, expect)
				elif name == "drive":
					fails_disc = check_drive(disc, h, expect)
				elif name == "video":
					fails_disc = check_video(disc, h, expect, files)
				else:
					fails_disc = []
				failures += [f"{name}: {f}" for f in fails_disc]
			failures += check_master(discs)
	except (RuntimeError, OSError, ValueError) as e:
		print(f"FAIL: {e}")
		return 1
	finally:
		if not keep:
			shutil.rmtree(base, ignore_errors=True)
	for f in failures:
		print(f"FAIL: {f}")
	print("cd_read: " + ("passed" if not failures else "checks failed"))
	return 1 if failures else 0


if __name__ == "__main__":
	sys.exit(main())
