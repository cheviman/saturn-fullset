#!/usr/bin/env python3
"""
Name:         draw_list_work.py
Description:  liblayer2d's draw_list_work (#579), each of its options on the PC: the commands built in the caller's
              memory (an entry size, two halves alternating each frame), the SCU's indirect table in the caller's
              memory and its length, the words the caller gives the only ones sent (the 16th never), the head tables
              the caller gives written word by word, a near limit as a shift of a distance the caller keeps, a
              command limit and a window's far limit. Each run's output is compared with what this script works
              out from the options, line by line.
Version:      0.2.0
Created:      08-12-2026
Modified:     25-12-2026 (0.2.0: records drawn before the close, run ready and its controls, #1043, #1044),
              21-12-2026 (0.1.2: keys of more than 8 bits; the transfers' controls follow their two rules'
              functions, #929),
              10-12-2026 (0.1.1: the head words control follows the loop that shifts the mask, #624)
Author:       Sebastian Toyos

    py sdk/tests/draw_list_work.py [--cc gcc] [--keep DIR]
    py sdk/tests/draw_list_work.py --controls [--cc gcc]

draw_list_work/host.c is the program: it reads the operations below, calls draw_list_work.h for each and prints
what each gave, every word written to VDP1 VRAM and every transfer of the SCU's table with the words it carries,
read when the transfer is sent (the bus, in draw_list_work_bus.c's place). What this script expects is worked out
from what the options say (draw_list_work.h), not from a run: the k-th command taken is the half's k-th entry from
its last, the half is the frame's (the first frame's 0, then 1, 0...), a key is (z - near) >> 16 with near the
distance >> the shift, a window's order is sorted from the greatest key down with equal keys in call order, and a
transfer carries the entry's first sent_words words as the memory holds them: the pattern host.c fills it with,
over which only the words the caller gave were written.

--controls breaks one option at a time in a copy of draw_list_work.c (CONTROLS) and checks that the run then
differs, and that the copy's object isn't the original's (a control that changed nothing proves nothing).
"""

import argparse
import os
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parent.parent
# Janus's VDP headers: vdp1/corners.h, plain C.
JANUS_VDP = ROOT / "sdk" / "janus" / "libjanus" / "scu" / "bus" / "b" / "vdp"
LIBLAYER2D = ROOT / "sdk" / "janus" / "liblayer2d"
HOST = HERE / "draw_list_work" / "host.c"

# host.c's memory (its header).
MEMORY_WORDS = 8192
MEMORY_LEAD = 4096
MEMORY_PATTERN = 0x9E37
MEMORY_START = 0x1234
HEAD_STEP = 0x1000
WORDS_BASE = 0x0C00
END_BASE = 0xE000
END_MASK = 0x7FFF
DMA_LEVEL = 1
# host.c's records: drawn by the run (RECORD_NONE), and the words a record's commands are given.
RECORD_NONE = 2
# host.c's records drawn with draw_list_work_record_ready, whose k-th command has the key K + k.
RECORD_READY = 3
# host.c's command over the screen: words 0E00H + w, the first 15.
CLEAR_BASE = 0x0E00
CLEAR_MASK = 0x7FFF
RECORD_BASE = 0xD000
RECORD_STEP = 0x10
# A transfer of the SCU's table (SCU User's Manual, Figure 2.8: three longwords).
TRANSFER_BYTES = 12

# draw_list_work.h's.
TABLE_WORDS = 16
TABLE_BYTES = 32
HEAD_TABLE = 1
FAR_NONE = 0x7FFFFFFF
SHIFT_MAX = 31
FIXED_SHIFT = 16
FROM_LAST = 0
FROM_FIRST = 1
VDP1_VRAM = 0x25C00000

# The two tables of a window after the first (draw_list_work.c, ST-013-R3 §7.2, p. 112; §7.3, p. 116).
CTRL_USER_CLIP = 0x0008
CTRL_LOCAL = 0x000A

# A command's words: the take's number k gives each word 0A000H + 10H k + w.
COMMAND_BASE = 0xA000
COMMAND_STEP = 0x10
FULL = 0x7FFF

# The runs. Each one starts from a fresh program: its init, then its operations.
RUNS = {
	# 20 entries of 36 bytes a half, 15 words sent, room for 40 transfers, 30 commands and two windows. Three
	# frames: halves 0, 1 and 0, the third one's command over the first one's words.
	"options": [
		"init 1440 2 36 15 480 30 100 2 0 31 4 0 0 0 320 224 0 -1",
		"near 5242880 1",
		("take", 0x300000, FULL),
		("take", 0x280000, FULL),	# z = near: none
		("take", 0x290000, FULL),
		("take", 0x500000, FULL),
		("take", 0x300000, FULL),	# the same key as the first: after it
		("take", 0x400000, 0x0003),	# two words given, the rest the memory's
		"win 10 20 300 200 160 112 4",
		("take", 0x2B0000, FULL),
		("take", 0x2D0000, FULL),	# past the window's far: none
		"far 1 2621440",
		"win 0 0 319 223 0 0 2147483647",	# no third window
		"reserve 2 60 2 0 0",	# drawn by the run, below
		"reserve 1 41 2 0 0",	# past the points: none
		"place 5",
		("drawn", FROM_FIRST, 0, 30, FULL),
		("drawn", FROM_LAST, 0, 8, 0x00FF),
		("take", 0x2B0000, FULL),	# after a command drawn from the last end: none
		"close 3 32767 193 32767",
		"send",
		"shift 3",
		"distance 6291456",
		("take", 0x100000, FULL),
		("take", 0x0C0000, FULL),	# z = near: none
		"reserve 0 50 2 0 0",	# the points are the frame's: the first one's 60 aren't counted
		"close 2 32767 32767",
		"send",
		("take", 0x200000, 0x0001),	# half 0 again: the words not given are the first frame's
		"close 2 32767 32767",
		"send",
		"words 9 4369",
	],
	# Keys of more than 8 bits, which the sort takes in two passes: the lower bits' order is the other way from the
	# upper ones'. Then a frame whose keys share their upper bits, which needs the first pass alone (#929).
	"depths": [
		"init 1440 2 36 15 480 30 100 2 0 31 4 0 0 0 320 224 0 -1",
		"near 0 0",
		("take", 0x01020000, FULL),
		("take", 0x02010000, FULL),
		("take", 0x00030000, FULL),
		("take", 0x02000000, FULL),
		("take", 0x01020000, FULL),	# the same key as the first: after it
		("take", 0x7F000000, FULL),
		"close 1 32767",
		"send",
		("take", 0x03050000, FULL),
		("take", 0x03010000, FULL),
		("take", 0x03090000, FULL),
		("take", 0x03010000, FULL),
		"close 1 32767",
		"send",
	],
	# 10 entries of 40 bytes a half, 13 words sent, 3 transfers, 4 commands and one window.
	"limits": [
		"init 400 1 40 13 44 4 10 1 0 5 8 0 0 0 320 224 0 -1",
		"near 0 0",
		("take", 0x10000, FULL),
		("take", 0x30000, FULL),
		("take", 0x20000, 0x0F0F),
		("take", 0x40000, FULL),
		("take", 0x50000, FULL),	# past the command limit: none
		"reserve 1 0 2 0 0",
		"win 0 0 100 100 0 0 2147483647",	# one window only
		"shift 32",
		"shift 6",	# past shift_max
		"shift 5",
		"close 1 32767",
		"send",
		"near 65536 0",
		("take", 0x10000, FULL),
		("take", 0x10001, FULL),	# key 0
		"close 0",
		"send",
		"reserve 0 10 2 0 0",
		"reserve 0 1 2 0 0",
		"close 0",
		"send",
		"long 3 305419896 32769",
		"long 14 2147483648 0",
		"screen 320 224",
		"screen 321 225",	# odd: the center is the dot left of and above the middle
		"cover 160 112 320 224 3",
		"cover -5 7 1 2 0",
	],
	# The corner a command starts at: the first inside its window, or as given. Window 0 is the screen's from
	# (160, 112), window 1 a clip of 100..200 from (150, 150).
	"corners": [
		"init 1440 2 36 15 480 30 100 2 0 31 2 0 1 0 320 224 0 -1",
		"near 0 0",
		"win 0 0 319 223 160 112 2147483647",
		("take", 0x10000, 0x3FC1, [0x0002, 0, 0, 0, 0, 0, -200, -200, 10, -10, 10, 10, -10, 10]),	# B inside
		"start 0",
		("take", 0x10000, 0x3FC1, [0x0032, 0, 0, 0, 0, 0, -200, -200, 300, -200, 0, 0, -200, 200]),	# C inside
		"start 0",
		("take", 0x10000, 0x3FC1, [0x0002, 0, 0, 0, 0, 0, -200, -200, 300, -200, 300, 300, 0, 0]),	# D inside
		"start 0",
		("take", 0x10000, 0x3FC1, [0x0012, 0, 0, 0, 0, 0, 0, 0, 1, 1, 2, 2, 3, 3]),	# A inside: as given
		"start 0",
		("take", 0x10000, 0x3FC1, [0x0002, 0, 0, 0, 0, 0, -200, -200, 300, -200, 300, 300, -200, 300]),	# none
		"start 0",
		("take", 0x10000, 0x3FC1, [0x0002, 0, 0, 0, 0, 0, -161, 0, 160, -113, 160, 111, -160, -112]),	# edges: D
		"start 0",
		"win 100 100 200 200 150 150 2147483647",
		("take", 0x10000, 0x3FC1, [0x0002, 0, 0, 0, 0, 0, -51, 0, 51, 0, 50, 50, 0, -50]),	# C, in window 1
		"start 1",
		"close 2 32767 32767",
		"send",
	],
	"as given": [
		"init 1440 2 36 15 480 30 100 2 0 31 2 0 0 0 320 224 0 -1",
		"near 0 0",
		("take", 0x10000, 0x3FC1, [0x0002, 0, 0, 0, 0, 0, -200, -200, 10, -10, 10, 10, -10, 10]),	# B inside
		"start 0",
		"close 2 32767 32767",
		"send",
	],
	# The command over the screen at each frame's start: from the first window's local coordinates, after the head,
	# in mode 3; and in a frame with no call, the last first window's.
	"clear": [
		"init 1440 2 36 15 480 30 100 2 0 31 2 0 0 1 320 224 3 5",
		"near 0 0",
		"win 0 0 319 223 160 112 2147483647",
		("take", 0x10000, FULL),
		"close 2 32767 32767",
		"send",
		"win 10 10 100 100 40 30 2147483647",
		("take", 0x10000, FULL),
		"win 0 0 50 50 25 25 2147483647",	# the second window: the first's coordinates stay
		("take", 0x10000, FULL),
		"close 1 32767",
		"send",
		"close 2 32767 32767",
		"send",
	],
	# Mode 5 skipped.
	"clear skipped": [
		"init 1440 2 36 15 480 30 100 2 0 31 2 0 0 1 320 224 5 5",
		"near 0 0",
		("take", 0x10000, FULL),
		"close 2 32767 32767",
		"send",
	],
	# Records drawn at the close by the program's function, and a later window refused: 2 records, 12 commands.
	"records": [
		"init 1440 2 36 15 480 12 100 2 0 31 2 1 0 0 320 224 0 -1",
		"near 0 0",
		"win 0 0 319 223 160 112 2147483647",
		"win 0 0 100 100 50 50 2147483647",	# the first window, no command yet: replaced
		("take", 0x30000, FULL),
		f"reserve 2 8 {FROM_FIRST} 5 32767",
		("take", 0x50000, FULL),	# key 5 as the record's: after its commands
		"win 10 10 200 200 100 100 2147483647",	# the second window
		"win 0 0 1 1 0 0 2147483647",	# refused: a later window is set
		("take", 0x20000, 0x00F0),
		f"reserve 3 0 {FROM_LAST} 2 15",	# key 2, after the take of key 2
		f"reserve 1 0 {FROM_LAST} 9 32767",	# no record left: none
		("take", 0x40000, FULL),
		("take", 0x50000, FULL),
		("take", 0x60000, FULL),
		("take", 0x70000, FULL),
		("take", 0x80000, FULL),	# past the command limit: none
		"refused",
		"close 2 32767 32767",
		"send",
		"refused",	# the frame's, until the next one's first call
		("take", 0x30000, FULL),
		"refused",
		"win 0 0 50 50 25 25 2147483647",	# the second window of this frame
		"win 0 0 60 60 30 30 2147483647",	# refused
		f"reserve 1 0 {FROM_FIRST} 7 3",
		"close 2 32767 32767",
		"send",
	],
	# Records drawn before the close, in parts of 3 commands (draw_list_work_record_ready): by the slave in the call, or
	# with no slave at a finish or at the close; mixed with takes, a record drawn at the close and another window.
	"ready": [
		"init 2880 2 36 15 480 40 100 2 0 31 8 0 0 0 320 224 0 -1",
		"near 0 0",
		("take", 0x30000, FULL),
		"ready 7 8 3 32767 0",	# its first key the take's: after it
		("take", 0x50000, FULL),	# key 5 as one of the record's: after it
		f"reserve 2 0 {FROM_LAST} 4 15",	# at the close: after the ready ones' entries, in its place in the order
		"ready 0 4 1 32767 0",	# none of its own
		"win 0 0 100 100 50 50 2147483647",
		"ready 3 0 2 240 1",
		("take", 0x20000, FULL),
		"slave 0",
		"ready 4 0 2 32767 0",	# waits
		"run 3",
		"finish",	# drawn here
		"ready 2 0 9 32767 1",	# waits for the close
		"slave 1",
		"ready 1 0 8 32767 0",	# with the one that waits
		"close 2 32767 32767",
		"send",
		"slave 0",
		"ready 4 100 2 15 0",	# half 1, every one at the close
		f"reserve 2 0 {FROM_FIRST} 4 15",	# after the ready one's entries, though drawn between them in the calls
		"ready 5 0 3 32767 0",
		"ready 1 1 3 32767 0",	# past the points: none
		"close 2 32767 32767",
		"send",
		"slave 1",
		"close 2 32767 32767",	# a frame with no call
		"send",
		"run 1",
		"ready 2 0 3 1 0",	# half 0 again: the words not given are the first frame's
		"run 4",
		"close 1 32767",
		"send",
	],
}

# Each option broken in a copy of draw_list_work.c (or the file named): the text, what it becomes. The run must then
# differ.
CONTROLS = [
	("entry size", "(intptr_t)number * _work.work->entry_bytes))", "(intptr_t)number * DRAW_LIST_WORK_ENTRY_MIN_BYTES))"),
	("half's entries", "/ work->entry_bytes) - 1;", "/ DRAW_LIST_WORK_ENTRY_MIN_BYTES) - 1;"),
	("halves alternating", "\tif (++_work.half >= work->halves) {", "\tif (++_work.half >= 1) {"),
	("one half", "\tif (++_work.half >= work->halves) {", "\tif (++_work.half >= 2) {"),
	("half size", "_work.half_bytes = work->entries_bytes / work->halves;", "_work.half_bytes = work->entries_bytes / 2;"),
	("the 16th word", "return _work.work->sent_words * (uint32_t)sizeof(uint16_t);",
		"return DRAW_LIST_WORK_TABLE_WORDS * (uint32_t)sizeof(uint16_t);"),
	("the SCU's table length", "(count < limit); count++", "(count <= limit); count++"),
	("a transfer's 12 bytes", "\tuint32_t source;\n} draw_list_transfer_t;", "\tuintptr_t source;\n} draw_list_transfer_t;",
		"draw_list_work.h"),
	("head words given", "if ((mask & 1U) != 0) {", "if (mask != 0) {"),
	("head tables given", "_work.first_table = DRAW_LIST_WORK_HEAD_TABLE + head_count + (",
		"_work.first_table = DRAW_LIST_WORK_HEAD_TABLE + 2 + ("),
	("entry words kept", "\tcommand[DRAW_LIST_WORK_KEY_WORD] = key;\n",
		"\tcommand[DRAW_LIST_WORK_KEY_WORD] = key;\n\tcommand[1] = 0;\n"),
	("near shift", "_work.near = distance >> _work.shift;", "_work.near = distance >> 1;"),
	("near kept past a new shift", "	_work.near_distance = 0;\n	_work.near = 0;\n", ""),
	("one pass for keys whose upper bits differ", "if ((differ >> _SORT_BITS) != 0) {", "if (differ == 0) {"),
	("near distance kept", "return draw_list_work_near_set(_work.distance, shift);",
		"return draw_list_work_near_set(&_distance_none, shift);"),
	("command limit", "return count <= (_work.work->command_limit - _work.commands);",
		"return count <= (UINT16_MAX - _work.commands);"),
	("point limit", "!(points <= (work->point_limit - _work.points))", "!(points <= (UINT16_MAX - _work.points))"),
	("points a frame", "\t_work.points = 0;\n", "\n"),
	("shift range", "if ((shift < _work.work->shift_min) || (shift > _work.work->shift_max) ||", "if ("),
	("a longword's upper word first", "words->words[word] = (uint16_t)(value >> _LONG_UPPER_SHIFT);\n\twords->words[word + 1] = (uint16_t)value;",
		"words->words[word + 1] = (uint16_t)(value >> _LONG_UPPER_SHIFT);\n\twords->words[word] = (uint16_t)value;"),
	("the screen's center", ".local_x = (int16_t)(width / 2),", ".local_x = (int16_t)((width + 1) / 2),"),
	("the cover's display width less 1", "words->words[_WORD_XB] = (uint16_t)(width - 1);", "words->words[_WORD_XB] = (uint16_t)width;"),
	("far limit", "(near + ((int64_t)far << _FIXED_SHIFT))", "(near + (int64_t)far)"),
	("window table", "clip[_WORD_YC] = (uint16_t)slot->window.clip_bottom;",
		"clip[_WORD_YC] = (uint16_t)slot->window.clip_top;"),
	("no take after drawn", " || (_work.from_last != _work.taken)) {", ") {"),
	("slot count", "if (_work.slots_open == _work.work->slot_count) {", "if (_work.slots_open > _work.work->slot_count) {"),
	("clear each frame", "\tif (work->clear != DRAW_LIST_WORK_CLEAR_EACH_FRAME) {\n\t\treturn false;",
		"\tif (false) {\n\t\treturn false;"),
	("modes skipped", "if (work->clear_skip_modes[k] == work->mode) {", "if (false) {"),
	("the clear after the head", "draw_list_work_words_write(DRAW_LIST_WORK_HEAD_TABLE + _work.head_count, &_work.clear);",
		"draw_list_work_words_write(DRAW_LIST_WORK_HEAD_TABLE + _work.head_count + 1, &_work.clear);"),
	("the commands after the clear", "head_count + (_work.clears ? 1 : 0);", "head_count;"),
	("the first window's coordinates", "draw_list_words_screen_cover_set(&_work.clear, first->local_x, first->local_y,",
		"draw_list_words_screen_cover_set(&_work.clear, 0, first->local_y,"),
	("first inside", "\tif (_work.work->corners == DRAW_LIST_WORK_CORNERS_AS_GIVEN) {", "\tif (true) {"),
	("as given", "\tif (_work.work->corners == DRAW_LIST_WORK_CORNERS_AS_GIVEN) {", "\tif (false) {"),
	("the window's local coordinates", "const int32_t left = window->clip_left - window->local_x;",
		"const int32_t left = window->clip_left;"),
	("the first of A to D", "\t\t\tvdp1_corners_start_at(command, k);\n\t\t\treturn true;\n",
		"\t\t\tvdp1_corners_start_at(command, k);\n\t\t\tif (k > 0) return true;\n"),
	("a later window refused", "if ((_work.slot > 0) && (_work.work->window_later == DRAW_LIST_WORK_WINDOW_LATER_REFUSES)) {",
		"if (false) {"),
	("records in call order", "\t\t\tdraw_list_work_place(record->taken);\n", "\t\t\tdraw_list_work_place(_work.taken);\n"),
	("the record limit", "!(_work.records < records)", "!(_work.records <= records)"),
	("a record's commands", "\trecord->commands = (uint16_t)commands;\n", "\trecord->commands = 1;\n"),
	("the records a frame", "\t_work.records = 0;\n", "\n"),
	("a ready record in its place", "\t\t\tif (record->first != _ENTRY_NONE) {\n\t\t\t\t_order_append(record);",
		"\t\t\tif (record->first != _ENTRY_NONE) {\n\t\t\t\trecord->slot = 0;\n\t\t\t\t_order_append(record);"),
	("a ready record's last link", "\t*_entry_link(record->last) = _ENTRY_NONE;\n", ""),
	("a ready record's first entry", "\tif (part->number == 0) {\n", "\tif (true) {\n"),
	("the parts' entries in a row", "_draw_list_work_shared.from_first = end;", "_draw_list_work_shared.from_first = end + 1;"),
	("every part of a record", "const bool last = ((number + 1) == parts);", "const bool last = ((number + 2) >= parts);"),
	("the slave asked", "\t_draw_list_work_shared.ready = _work.records;\n", "\t_draw_list_work_shared.ready = _work.records - 1;\n"),
	("the records left at the close", "\t\tdraw_list_work_records_finish();\n\t\t_records_restart();", "\t\t_records_restart();"),
	("the next frame's records from the first", "\t\t_records_restart();\n", ""),
	("the finish", "draw_list_work_records_finish(void)\n{\n\t_records_draw(false);\n", "draw_list_work_records_finish(void)\n{\n"),
	("every part run", "const bool some = (part < _draw_list_work_shared.run_parts);",
		"const bool some = ((part + 1) < _draw_list_work_shared.run_parts);"),
	("refusals counted", "\tif (!_room(1)) {\n\t\t_work.refused++;\n", "\tif (!_room(1)) {\n"),
]


def command_words(k):
	return [(COMMAND_BASE + COMMAND_STEP * k + w) & 0xFFFF for w in range(TABLE_WORDS)]


def operations(run):
	"""The run's lines for host.c: a take's or drawn's words are its number's."""
	lines = []
	k = 0
	for op in run:
		if isinstance(op, str):
			lines.append(op)
			continue
		words = " ".join(str(x) for x in command_words(k))
		if op[0] == "take" and len(op) > 3:	# a take with the first words given: the rest are the number's
			given = [x & 0xFFFF for x in op[3]] + command_words(k)[len(op[3]):]
			words = " ".join(str(x) for x in given)
		if op[0] == "take":
			lines.append(f"take {op[1]} {op[2]} {words}")
		else:
			lines.append(f"drawn {op[1]} {op[2]} {op[3]} {op[4]} {words}")
		k += 1
	return lines


def expected(lines):
	"""What host.c must print for these lines, worked out from what the options say."""
	out = []
	memory = [(MEMORY_START + k * MEMORY_PATTERN) & 0xFFFF for k in range(MEMORY_WORDS)]
	o = {}
	distance = 0
	shift = 0
	half = 0
	frame = None
	sent = None	# what the last close made: (head tables, transfers)
	record_drawn = 0	# the run's commands drawn by records (host.c's)
	last_command = None
	last_refused = 0
	last_taken = 0
	k = 0

	def near():
		return distance >> shift

	def entry_word(number):
		return (MEMORY_LEAD + half * o["half"] + number * o["entry"]) // 2

	def last():
		return o["half"] // o["entry"] - 1

	def open_frame():
		nonlocal frame
		# A frame's first window is the one before's (draw_list_work.c keeps slot 0's).
		if frame is None:
			frame = {"commands": 0, "points": 0, "taken": [], "placed": 0, "from_last": 0, "from_first": 0, "records": [],
				"refused": 0,
				"slots": [{"window": windows[0], "commands": 0, "order": [], "taken": 0}]}
		return frame

	windows = [(0, 0, 0, 0, 0, 0, FAR_NONE)]
	keys = {}
	slave = True

	def draw_record(i, record):
		"""A record's commands, at the call, at a finish or at the close: their numbers, which go in the order at the close."""
		nonlocal record_drawn
		numbers = []
		for c in range(record["commands"]):
			if record["end"] == FROM_LAST:
				number = last() - frame["from_last"]
				frame["from_last"] += 1
			else:
				number = frame["from_first"]
				frame["from_first"] += 1
			keys[number] = record["key"] + (c if record["end"] == RECORD_READY else 0)
			numbers.append(number)
			out.append(f"record {i} m {entry_word(number)}")
			write(number, record["mask"], [(RECORD_BASE + RECORD_STEP * record_drawn + w) & 0xFFFF for w in range(TABLE_WORDS)])
			record_drawn += 1
		record["numbers"] = numbers

	def draw_ready():
		for i, record in enumerate(frame["records"] if frame is not None else []):
			if record["end"] == RECORD_READY and "numbers" not in record:
				draw_record(i, record)

	def write(number, mask, words):
		base = entry_word(number)
		for w in range(TABLE_WORDS):
			if mask & (1 << w):
				memory[base + w] = words[w]

	def far_of(slot, n):
		far = frame["slots"][slot]["window"][6] if frame else windows[0][6]
		return 0x7FFFFFFF if far == FAR_NONE else n + (far << FIXED_SHIFT)

	def place(count):
		while frame["placed"] < count:
			number, slot = frame["taken"][frame["placed"]]
			frame["slots"][slot]["order"].append(number)
			frame["placed"] += 1

	for line in lines:
		f = line.split()
		op, a = f[0], [int(x) for x in f[1:]]
		if op == "init":
			o = {"half": a[0] // a[1], "halves": a[1], "entry": a[2], "sent": a[3], "transfers": a[4] // TRANSFER_BYTES,
				"limit": a[5], "points": a[6], "slots": a[7], "shift_min": a[8], "shift_max": a[9], "records": a[10],
				"later_refuses": a[11] == 1, "corners": a[12], "clears": a[13] == 1 and a[16] != a[17],
				"clear_size": (a[14], a[15])}
			record_drawn = 0
			distance, shift, half, frame, sent = 0, 0, 0, None, None
			windows = [(0, 0, 0, 0, 0, 0, FAR_NONE)]
			keys = {}
		elif op in ("near", "shift"):
			d, s = (a[0], a[1]) if op == "near" else (None, a[0])
			if (s < o["shift_min"]) or (s > o["shift_max"]) or (s > SHIFT_MAX):
				out.append(f"{op} 0 {near()}")
			else:
				if d is not None:
					distance = d
				shift = s
				out.append(f"{op} 1 {near()}")
		elif op == "distance":
			distance = a[0]
		elif op == "win":
			fr = open_frame()
			slot = len(fr["slots"]) - 1
			if slot > 0 and o["later_refuses"]:
				out.append(f"win 0 {slot}")
				continue
			if fr["slots"][slot]["commands"] > 0:
				if len(fr["slots"]) == o["slots"]:
					out.append(f"win 0 {slot}")
					continue
				fr["slots"].append({"window": None, "commands": 0, "order": [], "taken": len(fr["taken"])})
				slot += 1
			fr["slots"][slot]["window"] = tuple(a[:7])
			windows[0] = fr["slots"][0]["window"]
			out.append(f"win 1 {slot}")
		elif op == "take":
			fr = open_frame()
			slot = len(fr["slots"]) - 1
			n = near()
			if (a[0] <= n) or (a[0] > far_of(slot, n)) or (fr["from_last"] != len(fr["taken"])):
				out.append("take none")
			elif fr["commands"] >= o["limit"]:
				fr["refused"] += 1
				out.append("take none")
			else:
				fr["commands"] += 1
				fr["slots"][slot]["commands"] += 1
				number = last() - fr["from_last"]
				fr["from_last"] += 1
				fr["taken"].append((number, slot))
				last_command = number
				keys[number] = ((a[0] - n) >> FIXED_SHIFT) & 0xFFFF
				out.append(f"take m {entry_word(number)}")
				write(number, a[1], a[2:])
			k += 1
		elif op == "slave":
			slave = a[0] != 0
		elif op == "finish":
			draw_ready()
		elif op == "run":
			out.extend(f"part {p}" for p in range(a[0]))
		elif op in ("reserve", "ready"):
			if op == "ready":
				a = [a[0], a[1], RECORD_READY, a[2], a[3]]
			fr = open_frame()
			slot = len(fr["slots"]) - 1
			if (a[0] <= o["limit"] - fr["commands"]) and (a[1] <= o["points"] - fr["points"]) and \
					(len(fr["records"]) < o["records"]):
				fr["commands"] += a[0]
				fr["points"] += a[1]
				fr["slots"][slot]["commands"] += a[0]
				fr["records"].append({"taken": len(fr["taken"]), "commands": a[0], "end": a[2], "key": a[3],
					"mask": a[4], "slot": slot})
				out.append(f"reserve {len(fr['records']) - 1} {len(fr['taken'])}")
				if op == "ready" and slave:
					draw_ready()
			else:
				fr["refused"] += 1
				out.append("reserve none")
		elif op == "refused":
			out.append(f"refused {last_refused if frame is None else frame['refused']}")
		elif op == "place":
			place(a[0])
		elif op == "drawn":
			fr = frame
			if a[0] == FROM_LAST:
				number = last() - fr["from_last"]
				fr["from_last"] += 1
			else:
				number = fr["from_first"]
				fr["from_first"] += 1
			keys[number] = a[2]
			fr["slots"][a[1]]["order"].append(number)
			out.append(f"drawn m {entry_word(number)}")
			write(number, a[3], a[4:])
			k += 1
		elif op == "start":
			# The last command taken, started at its first corner inside window a[0]: the corners in that window's
			# local coordinates against its clip, edges included (ST-013-R3 §7.3, p. 117). B first trades A with B and
			# D with C and turns Dir's across bit over; D first trades A with D and B with C and turns the down bit
			# over; C first both (§7.6, p. 124).
			number = last_command
			base = entry_word(number)
			left, top, right, bottom, x, y, _ = (frame["slots"][a[0]]["window"] if frame else windows[0])
			inside = None
			if o["corners"] == 1:
				for c in range(4):
					cx = memory[base + 6 + 2 * c]
					cy = memory[base + 7 + 2 * c]
					cx = cx - 0x10000 if cx & 0x8000 else cx
					cy = cy - 0x10000 if cy & 0x8000 else cy
					if (left - x) <= cx <= (right - x) and (top - y) <= cy <= (bottom - y):
						inside = c
						break
			if inside in (1, 2):
				for a_, b_ in ((0, 1), (3, 2)):
					for w in range(2):
						memory[base + 6 + 2 * a_ + w], memory[base + 6 + 2 * b_ + w] = \
							memory[base + 6 + 2 * b_ + w], memory[base + 6 + 2 * a_ + w]
				memory[base] ^= 0x0010
			if inside in (2, 3):
				for a_, b_ in ((0, 3), (1, 2)):
					for w in range(2):
						memory[base + 6 + 2 * a_ + w], memory[base + 6 + 2 * b_ + w] = \
							memory[base + 6 + 2 * b_ + w], memory[base + 6 + 2 * a_ + w]
				memory[base] ^= 0x0020
			out.append(f"start {0 if (o['corners'] == 1 and inside is None) else 1}")
		elif op == "far":
			out.append(f"far {far_of(a[0], a[1])}")
		elif op == "close":
			# The records asked for before the close first; then each in the order they were reserved, after the commands
			# taken before it.
			if frame is not None:
				draw_ready()
				for i, record in enumerate(frame["records"]):
					place(record["taken"])
					if record["commands"] == 0 or record["end"] == RECORD_NONE:
						continue
					if record["end"] != RECORD_READY:
						draw_record(i, record)
					frame["slots"][record["slot"]]["order"].extend(record["numbers"])
			out.append(f"wait {DMA_LEVEL}")
			heads = [((h + 1, [((h + 1) * HEAD_STEP + w) & 0xFFFF for w in range(TABLE_WORDS)], a[1 + h]))
				for h in range(a[0])]
			if o["clears"]:
				# The program's words, its corners over the screen from the first window's local coordinates.
				x, y = (frame["slots"][0]["window"] if frame is not None else windows[0])[4:6]
				width, height = o["clear_size"]
				words = [(CLEAR_BASE + w) & 0xFFFF for w in range(TABLE_WORDS)]
				words[6], words[7], words[8], words[9] = -x & 0xFFFF, -y & 0xFFFF, (width - 1) & 0xFFFF, \
					(height - 1) & 0xFFFF
				heads.append((len(heads) + 1, words, CLEAR_MASK | 0x3C0))
			transfers = []
			if frame is not None:
				place(len(frame["taken"]))
				for s, slot in enumerate(frame["slots"]):
					order = sorted(slot["order"], key=lambda number: -keys[number])
					if s > 0 and order:
						left, top, right, bottom, x, y, _ = slot["window"]
						clip = [0] * TABLE_WORDS
						clip[0], clip[6], clip[7], clip[10], clip[11] = CTRL_USER_CLIP, left, top, right, bottom
						local = [0] * TABLE_WORDS
						local[0], local[6], local[7] = CTRL_LOCAL, x, y
						transfers.append((f"s {s} 0", clip))
						transfers.append((f"s {s} 1", local))
					for number in order:
						transfers.append((number, half))
			transfers = transfers[:o["transfers"]]
			taken = len(frame["taken"]) if frame is not None else last_taken
			last_taken = taken
			last_refused = frame["refused"] if frame is not None else 0
			sent = (heads, transfers)
			out.append(f"closed {taken}")
			frame = None
			half = (half + 1) % o["halves"]
		elif op == "send":
			heads, transfers = sent
			for table, words, mask in heads:
				out += [f"w {VDP1_VRAM + table * TABLE_BYTES + 2 * w:08X} {words[w]:04X}" for w in range(TABLE_WORDS)
					if mask & (1 << w)]
			end = HEAD_TABLE + len(heads) + len(transfers)
			out += [f"w {VDP1_VRAM + end * TABLE_BYTES + 2 * w:08X} {(END_BASE + w):04X}" for w in range(TABLE_WORDS)
				if END_MASK & (1 << w)]
			if transfers:
				out.append(f"dma {DMA_LEVEL} {len(transfers)}")
				for i, (source, other) in enumerate(transfers):
					destination = VDP1_VRAM + (HEAD_TABLE + len(heads) + i) * TABLE_BYTES
					if isinstance(source, str):
						where, words = source, other[:o["sent"]]
					else:
						base = (MEMORY_LEAD + other * o["half"] + source * o["entry"]) // 2
						where, words = f"m {base}", memory[base:base + o["sent"]]
					out.append(f"t {2 * o['sent']} {destination:08X} {where} " + " ".join(f"{x:04X}" for x in words))
		elif op == "words":
			out += [f"w {VDP1_VRAM + a[0] * TABLE_BYTES + 2 * w:08X} {(WORDS_BASE + w):04X}" for w in range(TABLE_WORDS)
				if a[1] & (1 << w)]
		elif op in ("long", "cover"):
			# A longword big-endian in two words; the cover: A at minus the local origin, B the screen's last dot.
			words = [(WORDS_BASE + w) & 0xFFFF for w in range(TABLE_WORDS)]
			if op == "long":
				word, value, mask = a
				words[word], words[word + 1] = (value >> 16) & 0xFFFF, value & 0xFFFF
				mask |= (1 << word) | (1 << (word + 1))
			else:
				x, y, width, height, mask = a
				words[6], words[7], words[8], words[9] = -x & 0xFFFF, -y & 0xFFFF, (width - 1) & 0xFFFF, (height - 1) & 0xFFFF
				mask |= 0x3C0
			out.append(op + " " + " ".join(f"{x:04X}" for x in words) + f" {mask & 0xFFFF:04X}")
		elif op == "screen":
			width, height = a
			out.append(f"screen 0 0 {width - 1} {height - 1} {width // 2} {height // 2} {FAR_NONE}")
	return out


def build(cc, folder, layer2d, name):
	exe = os.path.join(folder, name + (".exe" if os.name == "nt" else ""))
	obj = os.path.join(folder, name + ".o")
	flags = ["-std=c11", "-Wall", "-Werror", "-O1", "-I", str(layer2d), "-I", str(JANUS_VDP)]
	r = subprocess.run([cc] + flags + ["-c", "-o", obj, str(Path(layer2d) / "draw_list_work.c")],
		capture_output=True, text=True)
	if r.returncode:
		return None, None, (r.stdout + r.stderr)[-3000:]
	r = subprocess.run([cc] + flags + ["-o", exe, str(HOST), obj], capture_output=True, text=True)
	if r.returncode:
		return None, None, (r.stdout + r.stderr)[-3000:]
	return exe, obj, ""


def check(exe, errors=20):
	"""The runs' differences: [(run, line, got, expected)]."""
	found = []
	for name, run in RUNS.items():
		lines = operations(run)
		r = subprocess.run([exe], input="\n".join(lines) + "\n", capture_output=True, text=True)
		got = r.stdout.splitlines()
		want = expected(lines)
		if r.returncode:
			found.append((name, 0, f"exit {r.returncode}", "exit 0"))
		for i in range(max(len(got), len(want))):
			g = got[i] if i < len(got) else "(nothing)"
			w = want[i] if i < len(want) else "(nothing)"
			if g != w:
				found.append((name, i + 1, g, w))
		print(f"{name}: {len(want)} lines, {sum(1 for f in found if f[0] == name)} differences")
	for name, i, g, w in found[:errors]:
		print(f"  {name} line {i}: got '{g}', expected '{w}'")
	return found


def main():
	parser = argparse.ArgumentParser(description=__doc__.split("\n")[3].strip(), formatter_class=argparse.RawDescriptionHelpFormatter)
	parser.add_argument("--cc", default=os.environ.get("CC", "cc"))
	parser.add_argument("--layer2d", default=str(LIBLAYER2D), help="this copy of liblayer2d (a control's)")
	parser.add_argument("--keep", help="work in this folder and keep it")
	parser.add_argument("--controls", action="store_true", help="break each option in a copy: each run must differ")
	args = parser.parse_args()

	folder = os.path.abspath(args.keep or tempfile.mkdtemp(prefix="draw_list_work_"))
	os.makedirs(folder, exist_ok=True)
	try:
		exe, obj, log = build(args.cc, folder, args.layer2d, "t")
		if exe is None:
			print(log)
			print("FAIL draw_list_work: doesn't build")
			return 2
		if not args.controls:
			found = check(exe)
			print("FAIL draw_list_work" if found else "ok draw_list_work")
			return 1 if found else 0

		failed = 0
		original = open(obj, "rb").read()
		for i, (name, old, new, *where) in enumerate(CONTROLS):
			file = where[0] if where else "draw_list_work.c"
			source = (Path(args.layer2d) / file).read_text(encoding="utf-8")
			if source.count(old) != 1:
				print(f"FAIL control {name}: its text is in {file} {source.count(old)} times")
				failed += 1
				continue
			copy = Path(folder) / f"control{i}"
			shutil.copytree(args.layer2d, copy, dirs_exist_ok=True)
			(copy / file).write_text(source.replace(old, new), encoding="utf-8", newline="\n")
			exe_c, obj_c, log = build(args.cc, str(copy), copy, "c")
			if exe_c is None:
				print(log)
				print(f"FAIL control {name}: doesn't build")
				failed += 1
				continue
			if open(obj_c, "rb").read() == original:
				print(f"FAIL control {name}: its object is the original's, it changed nothing")
				failed += 1
				continue
			found = check(exe_c, errors=2)
			if found:
				print(f"ok control {name}: {len(found)} differences")
			else:
				print(f"FAIL control {name}: no difference")
				failed += 1
		print("FAIL draw_list_work controls" if failed else f"ok draw_list_work controls: {len(CONTROLS)}")
		return 1 if failed else 0
	finally:
		if not args.keep:
			shutil.rmtree(folder, ignore_errors=True)


if __name__ == "__main__":
	sys.exit(main())
