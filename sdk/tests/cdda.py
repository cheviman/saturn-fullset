#!/usr/bin/env python3
"""
Name:         cdda.py
Description:  Builds sdk/tests/cdda with a 4-second audio track of known samples, runs the ten discs it
              makes in the native emulator, and checks the audio it writes against the track's own bytes in
              the disc image, and the CD block's status the program recorded every frame: the track plays
              whole and in order, twice with its repeat, at half the amplitude a level step down, stops at a
              pause, a stop and a data read, and the controls are silent; and a command whose reply goes through the
              status check returns 0 when the CD block's reports carry the repeat count in CR1's low byte (#236);
              and the track goes on after a data read from where it was, then repeats whole (#1092).
              The discs run in threads, each in its own folder, and print in their order (#612).
Version:      0.6.0
Created:      23-11-2026
Modified:     27-12-2026 (0.6.0: after a play's end or a read the drive is in PAUSE and then, once the standby time the
              program asked for has passed, in STANDBY, cheviman/saturn-chevoz#208; 0.5.0: the track taken up where a
              read left it, #1092),
              24-12-2026 (0.4.0: the audio placed by the fields the program counts, for a read blocks its loop; each
              control fails for its own reason, #1032),
              16-12-2026 (0.3.1: frames counted from power on with the console drive's boot, #832),
              09-12-2026 (0.3.0: the discs in threads, --jobs, the images dated DISC_DATE, #612; the tree's Janus,
              #622)
Author:       Sebastian Toyos

Why it is built this way (issue #108): the CD block sends an audio track's samples straight to the SCSP, so
the reference is the track itself, read back from the image the build wrote (its cue and its file), never
the program nor an earlier output: the output must be those samples, one for one, in order, times a gain.
The gain is fitted, since the emulator's mix scale is no value of the manual's; what the manual fixes is the
ratio between two levels (EFSDL a step down is 6 dB, ST-077-R2 p. 86, Table 4.29) and that each channel goes
to its own side (EFPAN, Table 4.30). The times (when the audio starts after a play, how long a repeat's seek
takes) come from no document: they are measured and printed, and checked only against loose bounds that a
wrong behaviour breaks (a pause that doesn't stop the audio within a frame or two). Two controls: the CD plays
with no level set (silent: the SCSP lets nothing through by itself), and the levels set with no play (silent:
nothing else sounds). Then the check's own controls: real runs checked against what they are not, each of
which must fail.

The test is native only: the native headless's --audio is the only one that writes the WAV. The emulator and
the BIOS come from sdk/tests/emulator.ini, and --emulator, --config, --bios and --bios-dir override it.

    py sdk/tests/cdda.py <repository's build of the sdk> [--emulator native|PATH] [--config INI]
        [--bios us|eur|jp|PATH] [--bios-dir DIR] [--keep <folder>] [--frames N] [--jobs N]

The sdk, the toolchain and the other settings come from the reference's CMakeCache.txt, as sound_pcm.py takes
them; the host tools too, so they must be a build with satdisc's track command (#177).
"""

import argparse
import os
import shutil
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

import buildlog
import buildtree
import cdda_analysis
import framecheck
import pieces
from sound_pcm import read_cache

# The WAV's reader is emu/tests/compare/audio_hash.py's (#105).
sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "emu" / "tests" / "compare"))
from audio_hash import parse_wav  # noqa: E402

# The frames the emulator runs: a Janus disc's program starts near frame 855 with BIOS 1.01a (U), and
# test 2 needs 570 frames of its loop.
RUN_FRAMES = 1980

# The track: 4 seconds, 300 sectors of 588 stereo samples, from a seeded LCG (the C library's constants), each
# sample a quarter of full scale so no gain the mix applies can clip it. Random samples make any shift, drop or
# repeat of one sample show (cdda_analysis.segments).
TRACK_SECTORS = 300
SECTOR_SAMPLES = 588
TRACK_SAMPLES = TRACK_SECTORS * SECTOR_SAMPLES
LCG_SEED = 0x1080
LCG_MUL = 1103515245
LCG_ADD = 12345
LCG_MASK = 0xFFFFFFFF
SAMPLE_CENTRE = 0x8000
SAMPLE_SHIFT = 2

# The disc: track 2 is the audio, after the data track and its 2-second pregap (#177).
TRACK_AUDIO = 2
FAD_BASE = 150
PREGAP_SECTORS = 150
ISO_SECTOR = 2048
# The data sector the read test reads: the ISO's sector 16, its primary volume descriptor (main.c's READ_FAD).
READ_LBA = 16

# The results, as main.c lays them out in VDP2 VRAM at VDP2_VRAM_ADDR(2, 0): vdp2-vram.bin's offset 0x40000.
RESULTS_OFFSET = 0x40000
RES_MAGIC, RES_TEST, RES_PHASE, RES_FRAME_NOW, RES_DONE_AT_END, RES_INIT = 0, 1, 2, 3, 4, 5
RES_READ_RET, RES_READ_FNV, RES_READ_HEAD0, RES_READ_HEAD1 = 6, 7, 8, 9
RES_EVENTS, RES_SENT, RES_FAILED = 10, 11, 12
# The CD block's report's low byte just before test 7's Reset Selector (main.c's RES_FLAGS_BEFORE_RESET, #236).
RES_FLAGS_BEFORE_RESET = 13
# The field loop frame FRAME_NOW started in, from loop frame 0's (#1032).
RES_FIELD_NOW = 14
# The loop frame cd_block_cdda_place_repeat() was done in (#1092).
RES_REPEAT_FRAME = 15
RES_EVENT_BASE = 16
EVENT_WORDS = 4
RES_FRAMES_BASE = 48
FRAMES_MAX = 640
# The field each loop frame started in: not the loop frame's own number after a command that blocked.
RES_FIELDS_BASE = RES_FRAMES_BASE + FRAMES_MAX
RESULTS_COUNT = RES_FIELDS_BASE + FRAMES_MAX
MAGIC = 0x43444131
PHASE_DONE = 0x00D0D0D0
NONE = 0xFFFFFFFF

# The CD block's status codes (cd-block/cmd.h).
CD_STATUS_BUSY = 0x00
CD_STATUS_PAUSE = 0x01
CD_STATUS_STANDBY = 0x02
CD_STATUS_PLAY = 0x03
CD_STATUS_SEEK = 0x04
STATUS_SHIFT = 24
FAD_MASK = 0xFFFFFF

# The standby time the program asks for: cd_block_init() sends Initialize CD System with 2 in CR2, seconds (#208). A
# drive that has been in PAUSE that long stops, STANDBY, after one report with status 0 (spec/cdblock/interface.md,
# 0x04: 2.007 s after the command with 2). That figure is the bench's, the CD block's firmware on a model of its board;
# //? the console's (cheviman/saturn-chevoz#208). The status is read once a frame, so STANDBY may show a frame under
# the time, and has to show by two frames over it.
STANDBY_SECONDS = 2
STANDBY_EARLIEST_FRAMES = 1
STANDBY_LATEST_FRAMES = 2
# Where a play or a read ends, the drive gives one or two reports with status 0 and then PAUSE (spec/cdblock/play.md,
# 0x10, "End of the play"; the bench's too, //? the console's).
END_REPORTS_MAX = 2

# main.c's frames (loop frames), the commands each test sends and the level commands it queues.
FRAME_PLAY = 10
FRAME_LEVEL_CHANGE = 130
FRAME_PAUSE = 100
FRAME_PLAY_AGAIN = 160
FRAME_STOP = 250
FRAME_READ = 100
# The status test (#236): the track played with two repeats, and in its third pass (main.c's FRAME_PAUSE_THIRD), when
# the reports carry the repeat count 2 in CR1's low byte (flags and repeat count: the native's MakeReport, from
# Mednafen's cdb.c, and SAROO's firmware put it there), a Reset Selector, whose reply goes through cd-block_cmds.c's
# status check, then the pause. The check took that byte for the status and tested it against CD_STATUS_FATAL's bits
# (0x0A) as a mask, so the reset returned -10; the status is CR1's high byte. (cd_block_cdda_*'s own commands don't go
# through that check.)
STATUS_TEST = 7
FRAME_PAUSE_THIRD = 590
STATUS_REPEATS = 2
REPEAT_COUNT_MASK = 0x0F
OLD_FATAL_BITS = 0x0A
# The reset is test 7's fourth command (main.c: the two levels, the play, the reset, the pause).
STATUS_RESET_EVENT = 3
# The track taken up where a read left it (#1092): the test, its control, which plays the track again with
# cd_block_cdda_play(), and the test whose repeat is asked for after the track's rest has ended (main.c's
# FRAME_REPEAT_LATE).
PLACE_TEST = 8
RESTART_TEST = 9
PLACE_LATE_TEST = 10
FRAME_REPEAT_LATE = 300
# The test whose disc reads a data sector (main.c's READ_FAD): its reference is its own image's sector (#186).
READ_TEST = 4
# The read's Play Disc is one sector, so its range ends at the FAD after the sector's, and the drive reports PLAY
# there until its next sector step, a sector time after the sector (1/150 s, 105 of a field's 263 lines): the
# first frame after the read sees it when the sector came in the field's last 105 lines (#223: measured on the
# native, the sector at line 202, the next frame's status at line 6, PAUSE at line 44). No document gives that
# time, so the bound is the frame after the read, and PAUSE from then on.
READ_END_PLAY_MAX = 1
READ_END_FAD = FAD_BASE + READ_LBA + 1
# The silent control's disc, whose image the read's control takes its sector 16 from.
SILENT_TEST = 5
# The images' date, satdisc's SOURCE_DATE_EPOCH (#336): 01-12-2026 00:00 UTC, any fixed one. Sector 16 holds the
# image's creation time, so without it the read's control printed FNVs of the second the discs were built and two
# runs of this script never printed the same (#612's comparison of one thread against several). The controls don't
# lean on the date: the silent disc's descriptor differs by its volume size.
DISC_DATE = 1796083200

TESTS = {
	1: {"disc": "cdda_play", "events": 3, "levels": 2},
	2: {"disc": "cdda_repeat", "events": 5, "levels": 4},
	3: {"disc": "cdda_pause", "events": 6, "levels": 2},
	4: {"disc": "cdda_read", "events": 4, "levels": 2},
	5: {"disc": "cdda_silent", "events": 1, "levels": 0},
	6: {"disc": "cdda_idle", "events": 2, "levels": 2},
	7: {"disc": "cdda_status", "events": 5, "levels": 2},
	8: {"disc": "cdda_place", "events": 6, "levels": 2},
	9: {"disc": "cdda_restart", "events": 6, "levels": 2},
	10: {"disc": "cdda_place_late", "events": 6, "levels": 2},
}

# A CD plays 75 sectors a second (the Red Book's rate: 44,100 stereo samples a second, 588 a sector); an NTSC
# frame is 1/59.94 s, so the track lasts 239.76 frames.
SECTORS_PER_SECOND = 75
FRAMES_PER_SECOND = 60000 / 1001

# The bounds of what no document gives (see the docstring): the audio starts within START_MAX frames of the
# play, a pause, a stop or a read silences it within STOP_MAX frames, a level change takes effect within
# LEVEL_MAX frames of its command, and a repeat's second pass comes within REPEAT_GAP_MAX frames of the first's
# end. Generous on purpose: they catch a command that does nothing, not a cycle more or less.
START_MAX = 30
STOP_MAX = 3
LEVEL_MAX = 3
REPEAT_GAP_MAX = 30
# How far from where the read stopped it the track may go on (#1092's own bound): a tenth of a second of samples.
PLACE_MAX = 4410
# A segment's gain may vary this much between blocks (the samples are integers: the fit is exact but for the
# mix's rounding).
GAIN_SPREAD = 1e-3
# EFSDL a step down: 6 dB, an amplitude of 10^(-6/20) = 0.501 (Table 4.29); the emulator's shift gives 0.5.
LEVEL_STEP_RATIO = 10 ** (-6 / 20)
LEVEL_STEP_TOLERANCE = 0.01
RESIDUAL_MAX = 1e-3
# Where the loop's frame 0 falls in the audio is worked out from the run's last frame and the field the program counts
# there, whole fields, so a command may seem to act up to one early. The fields and not the loop's frames (#1032): the read
# test's cd_block_sector_read() waits for its sector with the loop stopped, 4,551,614 cycles of the master from its Play on
# cad81ca2, 10.1 fields, whose drive seeks as long as the console's; 349,828 on 29c9953e, 0.8.
ANCHOR_SLACK = 1
# The fields the control of that count leaves out: more than STOP_MAX and the slack.
CONTROL_FIELDS = 5


def track_samples():
	"""The track's samples, left and right, as the test's track file holds them."""
	x = LCG_SEED
	values = []
	for _ in range(TRACK_SAMPLES * 2):
		x = (x * LCG_MUL + LCG_ADD) & LCG_MASK
		values.append(((x >> 16) - SAMPLE_CENTRE) >> SAMPLE_SHIFT)
	return values


def write_track(path):
	values = track_samples()
	path.write_bytes(struct.pack(f"<{len(values)}h", *values))


def fnv1a(data):
	h = 0x811C9DC5
	for b in data:
		h = ((h ^ b) * 0x01000193) & 0xFFFFFFFF
	return h


def status_frames(results):
	"""The loop frames' (status, fad), None for a frame not reached or whose status read failed."""
	out = []
	for word in results[RES_FRAMES_BASE:RES_FRAMES_BASE + FRAMES_MAX]:
		out.append(None if word == NONE else (word >> STATUS_SHIFT, word & FAD_MASK))
	return out


def frames_with(frames, status):
	return [i for i, f in enumerate(frames) if f and f[0] == status]


def pause_start(frames, first):
	"""The loop frame of the PAUSE that a play or a read ended at loop frame `first` comes to, or None: at most
	END_REPORTS_MAX frames with status 0 before it, and nothing else."""
	for i in range(first, min(first + END_REPORTS_MAX + 1, FRAMES_MAX)):
		if not frames[i] or frames[i][0] not in (CD_STATUS_BUSY, CD_STATUS_PAUSE):
			return None
		if frames[i][0] == CD_STATUS_PAUSE:
			return i
	return None


def pause_after_plays(frames):
	"""pause_start() from the frame after the last PLAY."""
	plays = frames_with(frames, CD_STATUS_PLAY)
	return pause_start(frames, plays[-1] + 1) if plays else None


def rest_fault(frames, fields, first):
	"""What is wrong with the statuses from loop frame `first`, a PAUSE nothing interrupts, or None: PAUSE until
	STANDBY_SECONDS have passed, then STANDBY for good, which a run that goes on long enough has to show."""
	reached = [i for i in range(first, FRAMES_MAX) if fields[i] != NONE]
	earliest = STANDBY_SECONDS * FRAMES_PER_SECOND - STANDBY_EARLIEST_FRAMES
	latest = STANDBY_SECONDS * FRAMES_PER_SECOND + STANDBY_LATEST_FRAMES
	standby = False
	for k, i in enumerate(reached):
		if not frames[i]:
			return f"no status in loop frame {i}"
		status, waited = frames[i][0], fields[i] - fields[first]
		if status == CD_STATUS_STANDBY:
			if waited < earliest:
				return (f"STANDBY {waited / FRAMES_PER_SECOND:.2f} s after the pause began, before its "
					f"{STANDBY_SECONDS} s")
			standby = True
		elif standby:
			return f"status {status:#x} in loop frame {i}, after STANDBY"
		elif (status == CD_STATUS_BUSY and waited >= earliest and k + 1 < len(reached) and frames[reached[k + 1]]
				and frames[reached[k + 1]][0] == CD_STATUS_STANDBY):
			continue	# the one report with status 0 on the way there
		elif status != CD_STATUS_PAUSE:
			return f"status {status:#x} in loop frame {i}, neither PAUSE nor STANDBY"
		elif waited >= latest:
			return f"still PAUSE {waited / FRAMES_PER_SECOND:.2f} s after the pause began, not STANDBY"
	return None


def check(test, left, right, results, ctx):
	"""(failures, info) for one disc's run: its results and its audio against the track and the image."""
	failures = []
	info = {}
	spec = TESTS[test]
	fail = failures.append

	if results[RES_MAGIC] != MAGIC:
		return [f"MAGIC is {results[RES_MAGIC]:#x}: the program didn't run or didn't write its results"], info
	if results[RES_TEST] != test:
		fail(f"TEST is {results[RES_TEST]}, not {test}")
	if results[RES_PHASE] != PHASE_DONE:
		fail(f"PHASE is {results[RES_PHASE]:#x}: not done by the run's last frame (loop frame {results[RES_FRAME_NOW]})")
		return failures, info
	if results[RES_INIT] != 0:
		fail(f"cd_block_init() returned {results[RES_INIT]:#x}")
	if (results[RES_EVENTS], results[RES_SENT], results[RES_FAILED]) != (spec["events"], spec["events"], 0):
		fail(f"EVENTS {results[RES_EVENTS]}, SENT {results[RES_SENT]}, FAILED {results[RES_FAILED]}: "
			f"want {spec['events']} commands, all returning 0")
	if results[RES_DONE_AT_END] != spec["levels"]:
		fail(f"the driver executed {results[RES_DONE_AT_END]} commands, not the {spec['levels']} level commands sent")

	# Where the program's loop starts in the audio: the run's last frame is the field FIELD_NOW of the loop.
	spf = ctx["samples_per_frame"]
	fields = results[RES_FIELDS_BASE:RES_FIELDS_BASE + FRAMES_MAX]
	reached = [f for f in fields if f != NONE]
	if fields[:len(reached)] != reached or reached[:1] != [0] or any(b <= a for a, b in zip(reached, reached[1:])):
		fail("the loop frames' fields aren't counted from 0, each after the one before")
		return failures, info
	loop0 = (ctx["frames"] - 1 - results[RES_FIELD_NOW]) * spf
	info["loop0"] = loop0

	def at(frame):
		return round(loop0 + fields[frame] * spf)

	frames = status_frames(results)
	plays = frames_with(frames, CD_STATUS_PLAY)
	info["play_frames"] = len(plays)
	track_fads = TRACK_SECTORS / SECTORS_PER_SECOND * FRAMES_PER_SECOND

	segs = cdda_analysis.segments(left, right, ctx["track_left"], ctx["track_right"])
	# Only what the program played: the BIOS's own sounds come before its loop.
	segs = [s for s in segs if s["start"] >= loop0]
	window_left = left[round(loop0):]
	window_right = right[round(loop0):]
	shifted = [dict(s, start=s["start"] - round(loop0)) for s in segs]
	stray = cdda_analysis.stray_samples(window_left, window_right, shifted)
	info["segments"] = [(round((s["start"] - loop0) / spf, 1), s["track_start"], s["length"]) for s in segs]
	info["stray"] = stray
	if stray:
		fail(f"{stray} samples sound in the program's run outside the track's stretches")

	def whole(s, name):
		if s["track_start"] != 0 or s["length"] != TRACK_SAMPLES:
			fail(f"{name}: the track's samples {s['track_start']} to {s['track_start'] + s['length']}, not 0 to {TRACK_SAMPLES}")

	def steady(s, name):
		for side in ("gains_left", "gains_right"):
			g = s[side]
			if not g or min(g) <= 0 or (max(g) - min(g)) / max(g) > GAIN_SPREAD:
				fail(f"{name}: the {side[6:]} gain varies from {min(g, default=0):.6g} to {max(g, default=0):.6g}")
		if s["max_residual"] > RESIDUAL_MAX:
			fail(f"{name}: residual {s['max_residual']:.3g}, over {RESIDUAL_MAX}")

	def starts_after(s, frame, name):
		delay = (s["start"] - at(frame)) / spf
		info[f"{name}_delay"] = round(delay, 2)
		if not -ANCHOR_SLACK <= delay <= START_MAX:
			fail(f"{name}: the audio starts {delay:.1f} frames after the command, not within 0-{START_MAX}")

	def ends_at(s, frame, name):
		late = (s["start"] + s["length"] - at(frame)) / spf
		info[f"{name}_end"] = round(late, 2)
		if not -ANCHOR_SLACK <= late <= STOP_MAX:
			fail(f"{name}: the audio ends {late:.1f} frames after the command, not within {STOP_MAX}")

	if test in (5, 6):
		if segs:
			fail(f"a control sounds: {len(segs)} stretches of the track")
		if test == 5 and abs(len(plays) - track_fads) > 2:
			fail(f"the CD played {len(plays)} frames, not the track's {track_fads:.1f}: the control shows nothing")
		if test == 6 and plays:
			fail(f"the CD reports PLAY on {len(plays)} frames with no play sent")
		return failures, info

	if test == 1:
		if len(segs) != 1:
			fail(f"{len(segs)} stretches of the track, not 1")
		if segs:
			whole(segs[0], "the play")
			steady(segs[0], "the play")
			starts_after(segs[0], FRAME_PLAY, "the play")
			info["gain_left"] = cdda_analysis.median(segs[0]["gains_left"])
		if abs(len(plays) - track_fads) > 2:
			fail(f"PLAY on {len(plays)} frames, not the track's {track_fads:.1f}")
		if plays:
			paused = pause_after_plays(frames)
			if paused is None:
				fail("the drive doesn't pause after the track")
			elif fault := rest_fault(frames, fields, paused):
				fail(f"after the track: {fault}")
			start_fad, end_fad = ctx["track_fad"], ctx["track_fad"] + TRACK_SECTORS
			first, last = frames[plays[0]][1], frames[plays[-1]][1]
			info["fads"] = (first, last, start_fad, end_fad)
			if not (start_fad <= first <= start_fad + SECTORS_PER_SECOND // 10 and end_fad - SECTORS_PER_SECOND // 10 <= last <= end_fad):
				fail(f"the FAD goes {first} to {last} while it plays, not track 2's {start_fad} to {end_fad}")

	if test == 2:
		if len(segs) != 2:
			fail(f"{len(segs)} stretches of the track, not 2 (the track and its repeat)")
		else:
			whole(segs[0], "the first pass")
			whole(segs[1], "the repeat")
			starts_after(segs[0], FRAME_PLAY, "the first pass")
			gap = (segs[1]["start"] - segs[0]["start"] - segs[0]["length"]) / spf
			info["repeat_gap"] = round(gap, 2)
			if not 0 <= gap <= REPEAT_GAP_MAX:
				fail(f"the repeat starts {gap:.1f} frames after the first pass, not within 0-{REPEAT_GAP_MAX}")
			# The level step: the blocks before the change at their gain, after it at 0.501 of it.
			change = at(FRAME_LEVEL_CHANGE)
			for side in ("gains_left", "gains_right"):
				g = segs[0][side]
				starts = [segs[0]["start"] + i * SECTOR_SAMPLES for i in range(len(g))]
				before = [x for x, b in zip(g, starts) if b + SECTOR_SAMPLES <= change]
				after = [x for x, b in zip(g, starts) if b >= change + LEVEL_MAX * spf]
				full = cdda_analysis.median(before) if before else 0
				half = cdda_analysis.median(after + segs[1][side]) if after else 0
				ratio = half / full if full else 0
				info[f"step_{side[6:]}"] = round(ratio, 5)
				if abs(ratio - LEVEL_STEP_RATIO) > LEVEL_STEP_TOLERANCE:
					fail(f"the {side[6:]} level a step down is {ratio:.4f} of before, not {LEVEL_STEP_RATIO:.4f}")
				if before and after and (max(g[len(before):len(g) - len(after)] or [0]) > full * (1 + GAIN_SPREAD)):
					fail(f"the {side[6:]} gain rises at the level change")
				if any(abs(x - half) / half > GAIN_SPREAD for x in segs[1][side]):
					fail(f"the {side[6:]} gain varies in the repeat")
		if abs(len(plays) - 2 * track_fads) > 2 + REPEAT_GAP_MAX:
			fail(f"PLAY on {len(plays)} frames, not about the two passes' {2 * track_fads:.1f}")
		paused = pause_after_plays(frames)
		if paused is None:
			fail("the drive doesn't pause after the repeat")
		elif fault := rest_fault(frames, fields, paused):
			fail(f"after the repeat: {fault}")

	if test == 3:
		if len(segs) != 2:
			fail(f"{len(segs)} stretches of the track, not 2 (before the pause, and the play after it)")
		else:
			for s, name, frame_start, frame_end in ((segs[0], "before the pause", FRAME_PLAY, FRAME_PAUSE),
					(segs[1], "the play after it", FRAME_PLAY_AGAIN, FRAME_STOP)):
				steady(s, name)
				starts_after(s, frame_start, name)
				ends_at(s, frame_end, name)
				if s["track_start"] != 0:
					fail(f"{name}: starts at the track's sample {s['track_start']}, not 0 (a play starts over)")
		paused = [f for f in frames[FRAME_PAUSE + 1:FRAME_PLAY_AGAIN] if f]
		if any(f[0] != CD_STATUS_PAUSE for f in paused):
			fail("the drive leaves PAUSE before the next play")
		stopped = [f for f in frames[FRAME_STOP + STOP_MAX:] if f]
		if not stopped or any(f[0] != CD_STATUS_STANDBY for f in stopped):
			fail("the drive isn't in STANDBY after the stop")

	if test == STATUS_TEST:
		flags = results[RES_FLAGS_BEFORE_RESET]
		info["flags_before_reset"] = f"{flags:#x}"
		reset_ret = results[RES_EVENT_BASE + STATUS_RESET_EVENT * EVENT_WORDS + 1]
		info["reset_returned"] = reset_ret - (1 << 32) if reset_ret & (1 << 31) else reset_ret
		# What makes the test: the reset's reply carries bits the old check misread. Without them it proves nothing.
		if flags == NONE or (flags & REPEAT_COUNT_MASK) != STATUS_REPEATS or not (flags & OLD_FATAL_BITS):
			fail(f"the report before the reset has {flags:#x} in CR1's low byte, not the repeat count {STATUS_REPEATS}")
		if len(segs) != 3:
			fail(f"{len(segs)} stretches of the track, not 3 (two whole passes and the third up to the pause)")
		else:
			whole(segs[0], "the first pass")
			whole(segs[1], "the first repeat")
			starts_after(segs[0], FRAME_PLAY, "the first pass")
			for s, name in ((segs[0], "the first pass"), (segs[1], "the first repeat"), (segs[2], "the third pass")):
				steady(s, name)
			if segs[2]["track_start"] != 0:
				fail(f"the third pass starts at the track's sample {segs[2]['track_start']}, not 0")
			ends_at(segs[2], FRAME_PAUSE_THIRD, "the third pass")
		paused = next((i for i in range(FRAME_PAUSE_THIRD, FRAME_PAUSE_THIRD + STOP_MAX + 1)
			if frames[i] and frames[i][0] == CD_STATUS_PAUSE), None)
		if paused is None:
			fail("the drive isn't in PAUSE after the pause")
		elif fault := rest_fault(frames, fields, paused):
			fail(f"after the pause: {fault}")

	if test in (PLACE_TEST, RESTART_TEST, PLACE_LATE_TEST):
		repeat_frame = results[RES_REPEAT_FRAME]
		if test != RESTART_TEST:
			info["repeat_frame"] = repeat_frame
			if repeat_frame == NONE or (test == PLACE_LATE_TEST) != (repeat_frame >= FRAME_REPEAT_LATE):
				fail(f"cd_block_cdda_place_repeat() was done in loop frame {repeat_frame:#x}")
		if len(segs) != 3:
			fail(f"{len(segs)} stretches of the track, not 3 (before the read, after it, and the repeat)")
		else:
			for s, name in ((segs[0], "before the read"), (segs[1], "after the read"), (segs[2], "the repeat")):
				steady(s, name)
			starts_after(segs[0], FRAME_PLAY, "before the read")
			ends_at(segs[0], FRAME_READ, "before the read")
			stopped = segs[0]["track_start"] + segs[0]["length"]
			moved = segs[1]["track_start"] - stopped
			info["goes_on"] = moved
			if test == RESTART_TEST:
				whole(segs[1], "after the read")
			else:
				if abs(moved) > PLACE_MAX:
					fail(f"after the read the track goes on {moved} samples from where it stopped, not within {PLACE_MAX}")
				if segs[1]["track_start"] + segs[1]["length"] != TRACK_SAMPLES:
					fail(f"after the read the track plays to its sample {segs[1]['track_start'] + segs[1]['length']}, "
						f"not to its end, {TRACK_SAMPLES}")
			whole(segs[2], "the repeat")
			gap = (segs[2]["start"] - segs[1]["start"] - segs[1]["length"]) / spf
			info["repeat_gap"] = round(gap, 2)
			if not 0 <= gap <= REPEAT_GAP_MAX + (FRAME_REPEAT_LATE - FRAME_READ if test == PLACE_LATE_TEST else 0):
				fail(f"the repeat starts {gap:.1f} frames after the track's end")
		if results[RES_READ_RET] != 0:
			fail(f"cd_block_sector_read() returned {results[RES_READ_RET]:#x}")
		paused = pause_after_plays(frames)
		if paused is None:
			fail("the drive isn't in PAUSE after the repeat")
		elif fault := rest_fault(frames, fields, paused):
			fail(f"after the repeat: {fault}")

	if test == 4:
		if len(segs) != 1:
			fail(f"{len(segs)} stretches of the track, not 1 (before the read; it doesn't come back)")
		else:
			steady(segs[0], "before the read")
			starts_after(segs[0], FRAME_PLAY, "before the read")
			ends_at(segs[0], FRAME_READ, "before the read")
			if segs[0]["track_start"] != 0:
				fail(f"starts at the track's sample {segs[0]['track_start']}, not 0")
		if results[RES_READ_RET] != 0:
			fail(f"cd_block_sector_read() returned {results[RES_READ_RET]:#x}")
		sector = ctx["read_sector"]
		head = struct.unpack(">2I", sector[:8])
		if (results[RES_READ_FNV], results[RES_READ_HEAD0], results[RES_READ_HEAD1]) != (fnv1a(sector),) + head:
			fail(f"the sector read isn't the ISO's sector {READ_LBA}: FNV {results[RES_READ_FNV]:#x} against "
				f"{fnv1a(sector):#x}, head {results[RES_READ_HEAD0]:#x} {results[RES_READ_HEAD1]:#x}")
		after = [f for f in frames[FRAME_READ + 1:] if f]
		info["status_after_read"] = sorted({f[0] for f in after})
		# The frames still in PLAY at the read's end, up to READ_END_PLAY_MAX: the one-sector range ending.
		info["read_fields"] = fields[FRAME_READ + 1] - fields[FRAME_READ]
		ending = 0
		while ending < min(READ_END_PLAY_MAX, len(after)) and after[ending] == (CD_STATUS_PLAY, READ_END_FAD):
			ending += 1
		info["play_at_read_end"] = ending
		rest = pause_start(frames, FRAME_READ + 1 + ending)
		if rest is None:
			fail(f"after the read the status isn't PAUSE throughout: {info['status_after_read']}")
		elif fault := rest_fault(frames, fields, rest):
			fail(f"after the read the status isn't PAUSE throughout: {fault}")
		if any(f[0] == CD_STATUS_PLAY and f[1] >= ctx["track_fad"] for f in after):
			fail("the track comes back after the read")

	return failures, info


def checker_controls(runs, ctx):
	"""(name, its reason, failures) for each control of the check: a real run checked as what it is not. The reason is
	what the FAIL that proves it says; another one alone doesn't (#1032)."""
	controls = []
	if 1 in runs:
		left, right, results = runs[1]
		controls.append(("test 1's audio with its channels swapped", "outside the track's stretches", check(1, right, left, results, ctx)[0]))
		shifted = dict(ctx, track_left=ctx["track_left"][1:] + [0], track_right=ctx["track_right"][1:] + [0])
		controls.append(("test 1 against the track one sample on", "1 samples sound", check(1, left, right, results, shifted)[0]))
		if 5 in runs:
			controls.append(("test 1's audio where the silent control should be", "a control sounds",
				check(5, left, right, runs[5][2], ctx)[0]))
			controls.append(("the silent control's audio where test 1 should sound", "0 stretches of the track",
				check(1, runs[5][0], runs[5][1], results, ctx)[0]))
		if 2 in runs:
			controls.append(("test 1's audio as the repeat", "1 stretches of the track", check(2, left, right, runs[2][2], ctx)[0]))
	if 1 in runs:
		left, right, results = runs[1]
		fields = results[RES_FIELDS_BASE:RES_FIELDS_BASE + FRAMES_MAX]
		paused = pause_after_plays(status_frames(results))
		if paused is None:
			controls.append(("the standby controls: test 1's run has a PAUSE after the track", "PAUSE", []))
		else:
			def altered(status_of):
				r = list(results)
				for i in range(paused + 1, FRAMES_MAX):
					if fields[i] != NONE:
						status = status_of(i, fields[i] - fields[paused])
						if status is not None:
							r[RES_FRAMES_BASE + i] = status << STATUS_SHIFT
				return check(1, left, right, r, ctx)[0]
			early = (STANDBY_SECONDS - 1) * FRAMES_PER_SECOND
			controls.append(("test 1 with STANDBY a second before its time", f"before its {STANDBY_SECONDS} s",
				altered(lambda i, waited: CD_STATUS_STANDBY if waited >= early else None)))
			controls.append(("test 1 with a SEEK while the drive rests", "neither PAUSE nor STANDBY",
				altered(lambda i, waited: CD_STATUS_SEEK if i == paused + 30 else None)))
			end = frames_with(status_frames(results), CD_STATUS_PLAY)[-1] + 1
			r = list(results)
			r[RES_FRAMES_BASE + end] = CD_STATUS_SEEK << STATUS_SHIFT
			controls.append(("test 1 with a SEEK where the track ends", "doesn't pause after the track",
				check(1, left, right, r, ctx)[0]))
			controls.append(("test 1 with no STANDBY", "not STANDBY", altered(lambda i, waited: CD_STATUS_PAUSE)))
	if 2 in runs and 1 in runs:
		controls.append(("the repeat's audio as test 1", "2 stretches of the track", check(1, runs[2][0], runs[2][1], runs[1][2], ctx)[0]))
	if 4 in runs and 1 in runs:
		controls.append(("the read's audio as test 1", "the play: the track's samples 0 to", check(1, runs[4][0], runs[4][1], runs[1][2], ctx)[0]))
	if 1 in runs and 4 in runs:
		controls.append(("test 1's audio as the read (the track goes on)", "before the read: the audio ends",
			check(4, runs[1][0], runs[1][1], runs[4][2], ctx)[0]))
	if 3 in runs:
		left, right, results = runs[3]
		r = list(results)
		r[RES_FRAMES_BASE + FRAME_STOP + STOP_MAX + 5] = (CD_STATUS_PAUSE << STATUS_SHIFT)
		controls.append(("the pause test with a frame after the stop in PAUSE", "isn't in STANDBY after the stop",
			check(3, left, right, r, ctx)[0]))
	if READ_TEST in runs:
		left, right, results = runs[READ_TEST]
		r = list(results)
		r[RES_FRAMES_BASE + FRAME_READ + 1] = (CD_STATUS_PLAY << STATUS_SHIFT) | ctx["track_fad"]
		controls.append(("the read test with the track playing the frame after the read",
			"the track comes back after the read", check(READ_TEST, left, right, r, ctx)[0]))
		r = list(results)
		for frame in range(FRAME_READ + 1, FRAME_READ + 2 + READ_END_PLAY_MAX):
			r[RES_FRAMES_BASE + frame] = (CD_STATUS_PLAY << STATUS_SHIFT) | READ_END_FAD
		controls.append(("the read test in PLAY at the read's end a frame past the bound",
			"the status isn't PAUSE throughout",
			check(READ_TEST, left, right, r, ctx)[0]))
		r = list(results)
		r[RES_FIELD_NOW] -= CONTROL_FIELDS
		controls.append((f"the read test with {CONTROL_FIELDS} of its fields not counted", "before the read: the audio ends",
			check(READ_TEST, left, right, r, ctx)[0]))
	if STATUS_TEST in runs:
		left, right, results = runs[STATUS_TEST]
		r = list(results)
		r[RES_FLAGS_BEFORE_RESET] = 0
		controls.append(("the status test with no repeat count in the report before the reset",
			"not the repeat count",
			check(STATUS_TEST, left, right, r, ctx)[0]))
		r = list(results)
		r[RES_FAILED], r[RES_SENT] = 1, results[RES_SENT] - 1
		controls.append(("the status test with the reset failing, as the old check made it", "commands, all returning 0",
			check(STATUS_TEST, left, right, r, ctx)[0]))
	if PLACE_TEST in runs and RESTART_TEST in runs:
		controls.append(("the track started over after the read as the one that goes on", "after the read the track goes on",
			check(PLACE_TEST, runs[RESTART_TEST][0], runs[RESTART_TEST][1], runs[PLACE_TEST][2], ctx)[0]))
		controls.append(("the track that goes on as the one started over", "after the read: the track's samples",
			check(RESTART_TEST, runs[PLACE_TEST][0], runs[PLACE_TEST][1], runs[RESTART_TEST][2], ctx)[0]))
	if READ_TEST in runs and ctx.get("other_sector") is not None:
		left, right, results = runs[READ_TEST]
		controls.append(("the read against another image's sector 16 (the silent disc's)", "isn't the ISO's sector",
			check(READ_TEST, left, right, results, dict(ctx, read_sector=ctx["other_sector"]))[0]))
	return controls


def main():
	parser = argparse.ArgumentParser(description="The CD-DA test (issue #108) on the native emulator.")
	parser.add_argument("build", help="the repository's build of the sdk (its CMakeCache.txt)")
	parser.add_argument("--keep", metavar="FOLDER", help="build and run in this folder and keep it")
	parser.add_argument("--frames", type=int, default=RUN_FRAMES, help=f"the frames to run (default {RUN_FRAMES})")
	framecheck.add_emulator_args(parser)
	pieces.add_jobs_arg(parser)
	args = parser.parse_args()
	keep = Path(args.keep).resolve() if args.keep else None
	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(f"cdda: {e}")
		return 2
	if run.kind != "native":
		print("cdda: --audio needs the native emulator")
		return 2
	print(f"emulator: {run}")

	build = Path(args.build).resolve()
	cache = build / "CMakeCache.txt"
	if not cache.is_file():
		print(f"not found: {cache}")
		return 1
	entries = read_cache(cache)
	for name in ("CMAKE_HOME_DIRECTORY", "CMAKE_TOOLCHAIN_FILE", "CMAKE_GENERATOR"):
		if not entries.get(name):
			print(f"FAIL: {name} not in CMakeCache.txt")
			return 1
	sdk = Path(entries["CMAKE_HOME_DIRECTORY"])
	project = sdk / "tests" / "cdda"
	cmake = os.environ.get("CMAKE") or entries.get("CMAKE_COMMAND") or "cmake"

	base = keep if keep else Path(tempfile.mkdtemp(prefix="janus-cdda-"))
	base.mkdir(parents=True, exist_ok=True)
	try:
		track = base / "track.raw"
		write_track(track)
		configure = [cmake, "-S", str(project), "-B", str(base / "build"),
			"-G", entries["CMAKE_GENERATOR"],
			"--toolchain", entries["CMAKE_TOOLCHAIN_FILE"],
			f"-DSATURN_SDK={sdk.as_posix()}", f"-DCDDA_TRACK={track.as_posix()}",
			"-DSATURN_BUILD_SAMPLES=OFF", "-DSATURN_BUILD_TESTS=OFF"]
		for name in ("CMAKE_MAKE_PROGRAM", "CMAKE_BUILD_TYPE", "SATURN_HOST_TOOLS", "SATURN_TOOLCHAIN", "LIBYAUL_IP_DIR"):
			if entries.get(name):
				configure.append(f"-D{name}={entries[name]}")
		# The reference tree's Janus, built once per tree, unless these options change it (#622).
		configure += buildtree.janus_args(entries["CMAKE_CACHEFILE_DIR"], configure)
		dated = dict(os.environ, SOURCE_DATE_EPOCH=str(DISC_DATE))
		for cmd in (configure, [cmake, "--build", str(base / "build")]):
			r = subprocess.run(cmd, capture_output=True, text=True, env=dated)
			if r.returncode:
				print(buildlog.command_failure(cmd, r))
				return 1

		failed = False
		runs = {}
		ctx = None
		# The reference is worked out once, before the discs run, from the first disc that was built; its FAIL line
		# is printed in that disc's place, where the loop printed it (#612).
		first, track_bad = None, False
		for test, spec in TESTS.items():
			cue = base / "build" / f"{spec['disc']}.cue"
			if cue.is_file():
				first = test
				# The reference, from the image the build wrote: track 2's samples as its cue and its file give
				# them, and the data sector the read test reads, from the ISO.
				track_left, track_right = cdda_analysis.read_track(cue, TRACK_AUDIO)
				written = track_samples()
				track_bad = list(track_left) != written[0::2] or list(track_right) != written[1::2]
				iso = (base / "build" / f"{spec['disc']}.iso").read_bytes()
				# The sector the read test reads comes from that test's own image: sector 16 is the primary
				# volume descriptor, which holds the image's creation time (ECMA-119, byte 813), so two discs
				# built a second apart differ there (#186: the read test failed on Linux against the first disc's).
				read_iso = (base / "build" / f"{TESTS[READ_TEST]['disc']}.iso").read_bytes()
				ctx = {"track_left": list(track_left), "track_right": list(track_right), "frames": args.frames,
					"track_fad": FAD_BASE + len(iso) // ISO_SECTOR + PREGAP_SECTORS,
					"read_sector": read_iso[READ_LBA * ISO_SECTOR:(READ_LBA + 1) * ISO_SECTOR]}
				# The control's: another image's sector 16, the silent disc's: its program is smaller (it plays
				# nothing), so its volume is 66 sectors to the others' 68 and the descriptor's volume size differs
				# whatever the times (measured on Linux).
				other = base / "build" / f"{TESTS[SILENT_TEST]['disc']}.iso"
				if other.is_file():
					other_sector = other.read_bytes()[READ_LBA * ISO_SECTOR:(READ_LBA + 1) * ISO_SECTOR]
					ctx["other_sector"] = other_sector if other_sector != ctx["read_sector"] else None
				break

		# A disc is a piece (#612): its run in its own run-<disc> folder, and its own copy of the reference, as each
		# run sets the samples a frame its audio has. Returns (failed, its run or None, its samples a frame or None).
		def one(item):
			test, spec = item
			cue = base / "build" / f"{spec['disc']}.cue"
			if not cue.is_file():
				print(f"FAIL: {cue} was not built")
				return True, None, None
			bad = False
			if test == first and track_bad:
				print("FAIL: the image's track 2 isn't the track the build was given")
				bad = True
			out = base / f"run-{spec['disc']}"
			out.mkdir(parents=True, exist_ok=True)
			code, lines, stderr = framecheck.run_emulator(run, cue, args.frames, out / "frame.png", None, out / "dump",
				extra_args=["--audio", str(out / "audio.wav")])
			if code not in (0, 1):
				print(f"FAIL: {run.kind} on {cue.name}, {args.frames} frames (exit {code})\n" + "\n".join(lines) + f"\n{stderr[-2000:]}")
				return True, None, None
			try:
				data = parse_wav(out / "audio.wav")
			except (OSError, ValueError) as e:
				print(f"FAIL: {spec['disc']}: the audio: {e}")
				return True, None, None
			values = struct.unpack(f"<{len(data) // 4}f", data)
			left, right = list(values[0::2]), list(values[1::2])
			own = dict(ctx, samples_per_frame=len(left) / args.frames)
			vram = (out / "dump" / "vdp2-vram.bin").read_bytes()
			results = list(struct.unpack(f">{RESULTS_COUNT}I", vram[RESULTS_OFFSET:RESULTS_OFFSET + RESULTS_COUNT * 4]))
			failures, info = check(test, left, right, results, own)
			print(f"{spec['disc']}: " + ", ".join(f"{k} {v:.6g}" if isinstance(v, float) else f"{k} {v}" for k, v in info.items()))
			for failure in failures:
				print(f"FAIL: {spec['disc']}: {failure}")
			return bad or bool(failures), (left, right, results), own["samples_per_frame"]

		for (test, _), (bad, got, per_frame) in zip(TESTS.items(), pieces.run("cdda discs", TESTS.items(), one,
				args.jobs)):
			failed = failed or bad
			if got is not None:
				runs[test] = got
			if per_frame is not None:
				# The check's controls read the last run's, as when the loop set it on the one reference.
				ctx["samples_per_frame"] = per_frame

		if len(runs) == len(TESTS):
			for name, reason, failures in checker_controls(runs, ctx):
				proof = next((failure for failure in failures if f" {reason}" in f" {failure}"), None)
				if proof:
					print(f"control: {name}: fails as it must: {proof}")
				else:
					print(f"FAIL: control: {name}: " + (f"it fails for another reason: {failures[0]}" if failures else
						"the check passed it"))
					failed = True
		else:
			print("FAIL: the check's controls need every test's run")
			failed = True

		if failed:
			return 1
		print("cdda: the CD block plays the track's own samples, the API's commands do what it says, and the controls are silent")
		return 0
	finally:
		if not keep:
			shutil.rmtree(base, ignore_errors=True)


if __name__ == "__main__":
	sys.exit(main())
