#!/usr/bin/env python3
"""
Name:         log.py
Description:  The log test (#26): builds sdk/tests/log in Debug, in Release, and in Release without libjanus's
              asserts, reads the binaries for the lines left out, and runs the discs on the native emulator with
              --sci-out: the levels, the FIFO, its overflow line and the time it takes, the log beside stdout and
              dbgio, the slave, the lines still in the FIFO when the program ends, an assert's text on the
              SCI and on the screen, the screen as a second output, a program with TE at 0, the lines going out as the
              saves start, and the log from C++.
Version:      0.5.0
Created:      30-11-2026
Modified:     28-12-2026 (0.5.0: log_save, #1117),
              27-12-2026 (0.4.4: a character at 320 dots' divisor, #1079),
              23-12-2026 (0.4.3: the control without _exit compared with the interrupt's lines apart),
              16-12-2026 (0.4.2: frames counted from power on with the console drive's boot, #832),
              09-12-2026 (0.4.0: the checks in threads after the builds, --jobs; the builds' -j is --build-jobs, #612;
              the tree's Janus where a build's options leave it the tree's, #622)
              13-12-2026 (0.4.1: log_buffer's fields compared within the handler's phase, #758)
Author:       Sebastian Toyos

Why it is built this way: what the SCI must send is worked out here from the test's own sources and the level
rules (sys/log.h), never from a run. levels.c is read a statement at a time, with the threshold of each disc and
of libjanus; an assert's line and expression come from libjanus's source. --sci-out is the emulator's record of
what left TxD, and sci_out.py and emu/tests/sh2/sci.cpp check it against the SH7604 manual (#149, #351). The
screen's text is read from the map dbgio writes in VDP2 VRAM (chipcheck.dbgio_text).

Each check has a control that must fail it, run every time: a disc built at another threshold, a binary whose
calls are kept, a stdout that writes TDR itself, a program that stops without _exit, a field whose text goes
through stdout, and the build that keeps libjanus's asserts.

The native emulator needs the SCI's interrupts (#351). htmlsaturn has neither them nor --sci-out.

After the builds, each check of each build is a piece run in a thread (#612), its discs in their own files, and the
checks print in their order; each check's failures are its own until they are added up in that order.

    py sdk/tests/log.py <reference> [--keep <folder>] [--jobs N] [--build-jobs N] [--emulator native|PATH]
        [--config INI] [--bios us|eur|jp|PATH] [--bios-dir DIR]
"""

import argparse
import os
import re
import shutil
import subprocess
import sys
import tempfile
import threading
from pathlib import Path

import buildlog
import buildtree
import chipcheck
import framecheck
import pieces
from sci_out import BITS_8N1, cycles_per_char, parse_sci_out, read_cache

HERE = Path(__file__).resolve().parent
PROJECT = HERE / "log"
JANUS = HERE.parent / "janus"
DBGIO_C = JANUS / "libjanus" / "kernel" / "dbgio" / "dbgio.c"

# The program starts near frame 855 with the US BIOS. log_buffer waits 3 x 80 and 32 fields and its stdout and its
# crash take some 100 more; log_order waits 5 x 80, and stdout's lines and the interrupt's some 80 more.
FRAMES = 1980

CHAR_CYCLES = cycles_per_char(0, 21, BITS_8N1)	# libjanus's N at 320 dots (cpu_sci.c, #1079)
assert CHAR_CYCLES == 28160

# sys/log.h.
LEVELS = {"error": 1, "warn": 2, "info": 3, "debug": 4, "trace": 5}
LEVEL_NONE = 0
LINE_SIZE = 160
CUT = "..."
ENOENT = 2	# picolibc's sys/errno.h

# cpu_sci_tx.c.
FIFO_SIZE = 1024
OVERFLOW = "error: log overflow, lines lost: %d\n"

# The columns an assert's text wraps at: the 320 dots __reset sets (VDP2_TVMD_HORZ_NORMAL_A), 8 a character.
SCREEN_COLUMNS = 320 // 8

# dbgio's SCI device (devices/sci.c).
DBGIO_PIECE = 160

# buffer.c.
BURST_LINES = 40
FEW_LINES = 10
STDOUT_LINES = 2
BURST_LINE = "error: %s %02d .................................\n"
TIME_RE = re.compile(r"time (\w+): (\d+) fields, (\d+) ticks, work (\d+)\n")
TIME_NAMES = ["nothing", "first", "few", "print"]
# The lines of a burst the FIFO takes: the whole ones in its bytes. buffer.c says why what the SCI takes meanwhile
# can't let one more in.
BURST_FIT = FIFO_SIZE // len(BURST_LINE % ("first", 0))
# What two fields' ticks may differ by with the same work in them (#758). A field's ticks are read in the V-blank in
# callback, after Janus's handler: its read point moves with the handler's path, which on the native takes 509 to
# 519 cycles from the interrupt to its last register write, field to field, with the same code (the waits of its bus
# accesses by the bus's phase; --events over 350 fields, 13-12-2026). A field of 449,204 cycles is 56,150.5 ticks at
# phi/8; with both ends' reads moved by up to 10 cycles (1.25 ticks) and each read cut to a tick, a field reads
# 56,149 to 56,152: two fields differ by 3 at most. #556's SF take moved the phase and the release fields read 56,150
# against 56,152, past the 1 tick this was before. The control still fails by thousands: the field that prints waits
# for the SCI.
TICKS_TOLERANCE = 3

# order.c.
PRINTS = 12
PRINT_LINE = "<%02d abcdefghijklmnopqrstuvwxyz ABCDEFGHIJKLMNOPQRSTUVWXYZ >\n"
TICK_RE = re.compile(r"warn: tick (\d\d) from interrupt\n")
SLAVE_LINES = 5
EXIT_LINES = 5
BIG_SIZE = 1200

# screen.c.
FILL_LINES = 6
FILL_DIGITS = 152
LONG_DOTS = 100
SCREEN_BOTH = "error: both\n"
SCREEN_ONLY = "error: only the screen %s\n" % ("." * LONG_DOTS)
SCREEN_AFTER = "error: after the output\n"

# silent.c.
SILENT_LINES = 40

# save.c.
SAVE_LINES = 12
SAVE_AFTER = "after bup_init\n"

# cxx.cxx: what it sends, by the lines' levels, and whether the trace line's argument was evaluated.
CXX_LINES = [("error", "constructor 7"), ("warn", "member 7"), ("error", "template 42"), ("error", "template 8"),
	("trace", "trace 1")]
# What a stopped CPU's SCI still sends: the characters in TSR and TDR.
SCI_HOLDS = 2

# The builds: (folder, CMAKE_BUILD_TYPE, the rest of the configure, the thresholds of the program and of libjanus).
# LIBJANUS_LOG_LEVEL is given in the one that has no asserts, to save a fourth build: it is the only one whose
# libjanus threshold differs from its program's.
BUILDS = {
	"debug": ("Debug", [], "debug", "debug"),
	"release": ("Release", [], "warn", "warn"),
	"noassert": ("Release", ["-DLIBJANUS_DEBUG_RELEASE=0", "-DLIBJANUS_LOG_LEVEL=debug"], "warn", "debug"),
}

# Enough of libjanus's assert expressions for the control: hello's 72 members hold far more.
ASSERTS_MIN = 5
# Shorter expressions ("n > 0") may be somebody else's text.
ASSERT_LENGTH_MIN = 12

failures = []
# The failures of the check a thread runs (#612): its own list, added to failures in the checks' order after them.
_local = threading.local()


def check(ok, name, why=""):
	"""Prints the check's line and remembers a failure."""
	if ok:
		print("ok   %s" % name)
	else:
		print("FAIL %s%s" % (name, ": " + why if why else ""))
		getattr(_local, "failures", failures).append(name)
	return ok


def own_failures(work):
	"""Runs one check, a piece, and gives the failures it found."""
	_local.failures = []
	try:
		work()
		return _local.failures
	finally:
		del _local.failures


def kept(level, threshold):
	return LEVELS[level] <= LEVELS[threshold]


def difference(got, expected):
	"""Where two texts differ first, with what is around it."""
	if got is None:
		return "nothing sent"
	at = next((i for i, (a, b) in enumerate(zip(got, expected)) if a != b), min(len(got), len(expected)))
	start = max(0, at - 30)
	return "%d characters of %d, the first difference at %d: expected %r, got %r" \
		% (len(got), len(expected), at, expected[start:at + 60], got[start:at + 60])


# ============================================================================
#   WHAT MUST BE SENT
# ============================================================================
def assert_text(function, expression):
	"""What libc/exit/assert.c writes for the assert of `expression` in dbgio.c's `function`: the file as
	-fmacro-prefix-map leaves it (libjanus.cmake), and the line in the source."""
	lines = DBGIO_C.read_text(encoding="utf-8").splitlines()
	start = lines.index("%s(dbgio_dev_t dev)" % function)
	line = lines.index("    assert(%s);" % expression, start) + 1
	return 'Assertion "%s" failed: file "%s", line %d, function: %s\n' \
		% (expression, DBGIO_C.relative_to(JANUS).as_posix(), line, function)


ASSERT_FUNCTION, ASSERT_EXPRESSION = "dbgio_dev_default_init", "dev < DBGIO_DEV_COUNT"


# What follows an assert's line since #25: the CPU, the registers, and the calls, which sdk/tests/crash.py checks.
CRASH_REST_RE = re.compile(r"On the master SH-2:\n(?:(?:\w+ +[0-9A-F]{8} ?)+\n){8}.*\Z", re.S)


def crash_cut(text):
	"""The text up to a crash's CPU, registers and calls, or all of it when it doesn't end with them."""
	return CRASH_REST_RE.sub("", text)


def log_text(level, text):
	"""A log line as log.c sends it, cut to LINE_SIZE."""
	line = "%s: %s" % (level, text)
	if len(line) + 1 > LINE_SIZE:
		line = line[:LINE_SIZE - 1 - len(CUT)] + CUT
	return line + "\n"


def levels_expected(program, libjanus):
	"""What levels.c's main must send with these thresholds, a statement at a time. Raises on one it doesn't
	know, so that the source and this can't part."""
	source = (PROJECT / "levels.c").read_text(encoding="utf-8")
	body = source[source.index("main(void)\n{\n") + len("main(void)\n{\n"):]
	body = body[:body.index("\n}")]
	out = []
	runtime = LEVELS["trace"]
	evaluated = 0
	for statement in (line.strip() for line in body.splitlines()):
		if not statement:
			continue
		m = re.fullmatch(r'log_(\w+)\("([^"]*)"(?:, (.*))?\);', statement)
		if m:
			level, text, argument = m.groups()
			if not kept(level, program):
				continue
			if argument is not None:
				a = re.fullmatch(r"evaluate\(LOG_LEVEL_(\w+)\)", argument)
				value = LEVELS[a.group(1).lower()] if a else int(argument)
				if a:
					evaluated |= 1 << value
				text = text % value
			if LEVELS[level] <= runtime:
				out.append(log_text(level, text))
			continue
		m = re.fullmatch(r"log_level_set\(LOG_LEVEL_(\w+)\);", statement)
		if m:
			runtime = LEVEL_NONE if m.group(1) == "NONE" else LEVELS[m.group(1).lower()]
			continue
		if statement == r'printf("evaluated %02x\n", _evaluated);':
			out.append("evaluated %02x\n" % evaluated)
			continue
		m = re.fullmatch(r'open\("([^"]*)", O_RDONLY\);', statement)
		if m:
			if kept("debug", libjanus) and LEVELS["debug"] <= runtime:
				out.append(log_text("debug", "open: %s: errno %d" % (m.group(1), ENOENT)))
			continue
		if statement == "%s(DBGIO_DEV_COUNT);" % ASSERT_FUNCTION:
			return "".join(out) + assert_text(ASSERT_FUNCTION, ASSERT_EXPRESSION)
		raise ValueError("levels.c: a statement levels_expected doesn't know: %s" % statement)
	raise ValueError("levels.c: no assert")


def burst(name, count):
	return "".join(BURST_LINE % (name, i) for i in range(count))


def buffer_expected():
	"""What buffer.c must send, its times (TIME_RE) taken out."""
	lost = BURST_LINES - BURST_FIT
	return (
		# one more line lost than the burst's: the short one, which would fit
		burst("first", BURST_FIT) + OVERFLOW % (lost + 1) + "error: newer\n"
		+ burst("fewer", FEW_LINES)
		+ burst("print", STDOUT_LINES)
		+ burst("alone", BURST_FIT) + OVERFLOW % lost
		+ burst("crash", BURST_FIT) + OVERFLOW % lost
		+ assert_text(ASSERT_FUNCTION, ASSERT_EXPRESSION))


def order_before_ticks(libjanus):
	"""What order.c's master must send before the interrupt logs."""
	opened = log_text("debug", "open: NOFILE.TXT: errno %d" % ENOENT) if kept("debug", libjanus) else ""
	# The pieces the FIFO takes of dbgio's text with no newline, and the ones it loses: the last piece is shorter,
	# and lost too, since the overflow line has to go before it. Then the overflow line takes a newline first.
	pieces = [min(DBGIO_PIECE, BIG_SIZE - at) for at in range(0, BIG_SIZE, DBGIO_PIECE)]
	fit = FIFO_SIZE // DBGIO_PIECE
	return (opened
		+ "warn: one\ntwo\nerror: three\nwarn: four\nfive\n"
		+ "warn: masked one\nmasked two\nwarn: masked three\n"
		+ "warn: before dbgio\ndbgio 1 of two\ndbgio two\nand more\nwarn: after dbgio\n"
		+ "b" * sum(pieces[:fit]) + "\n" + OVERFLOW % (len(pieces) - fit))


ORDER_PRINTS = "".join(PRINT_LINE % i for i in range(PRINTS))
ORDER_EXIT = "".join("error: exit line %d\n" % i for i in range(EXIT_LINES))
ORDER_SLAVE = "".join("warn: slave line %d\n" % i for i in range(SLAVE_LINES)) + "slave stdout\nerror: slave end\n"


def screen_rows(text):
	"""The rows a text takes on dbgio's screen, a line at a time, wrapped at SCREEN_COLUMNS."""
	return [line[at:at + SCREEN_COLUMNS].rstrip() for line in text.splitlines()
		for at in range(0, len(line), SCREEN_COLUMNS)]


def screen_expected():
	"""What screen.c must send, and what its screen must hold. The line too long for the FIFO is only on the screen,
	and the overflow line counts it."""
	fill = "".join(log_text("error", "%0*d" % (FILL_DIGITS, i)) for i in range(FILL_LINES))
	assert len(fill) + len(SCREEN_BOTH) <= FIFO_SIZE < len(fill) + len(SCREEN_BOTH) + len(SCREEN_ONLY) - LONG_DOTS // 2
	return fill + SCREEN_BOTH + OVERFLOW % 1 + SCREEN_AFTER, screen_rows(SCREEN_BOTH + SCREEN_ONLY)


def silent_expected():
	"""What silent.c must send: the lines written with TE at 1, and nothing of the assert's, made with TE at 0."""
	return "error: with the transmitter\nerror: transmitter back\n"


def cxx_expected(threshold):
	lines = "".join(log_text(level, text) for level, text in CXX_LINES if kept(level, threshold))
	return lines + log_text("error", "evaluated %d" % kept("trace", threshold))


# ============================================================================
#   WHAT WAS SENT
# ============================================================================
def sent(lines, cpu):
	"""A CPU's text and each character's cycle."""
	chars = [(c, b) for (_, which, c, b) in lines if which == cpu]
	return bytes(b for (_, b) in chars).decode("latin-1"), [c for (c, _) in chars]


def order_problem(text, libjanus):
	"""Why the master's text isn't order.c's, or None: what is before the ticks, the interrupt's lines whole and in
	order, stdout's text whole once they are taken out of it, at least one of them inside a line of stdout's, and
	the exit lines."""
	before = order_before_ticks(libjanus)
	if not text.startswith(before):
		return "before the ticks: " + difference(text, before)
	if not text.endswith(ORDER_EXIT):
		return "the end: expected %r, got %r" % (ORDER_EXIT, text[-len(ORDER_EXIT):])
	middle = text[len(before):-len(ORDER_EXIT)]
	ticks = list(TICK_RE.finditer(middle))
	prints = TICK_RE.sub("", middle)
	if prints != ORDER_PRINTS:
		return "stdout's lines without the interrupt's: " + difference(prints, ORDER_PRINTS)
	if [int(m.group(1)) for m in ticks] != list(range(len(ticks))):
		return "the interrupt's lines are out of order: %s" % [m.group(1) for m in ticks]
	if not any(m.start() > 0 and middle[m.start() - 1] != "\n" for m in ticks):
		return "none of the interrupt's %d lines came inside a line of stdout's: nothing was tested" % len(ticks)
	return None


def timing_problem(cycles):
	"""Why these can't be a line at CHAR_CYCLES a character, or None."""
	gaps = [b - a for a, b in zip(cycles, cycles[1:])]
	if not gaps or min(gaps) != CHAR_CYCLES:
		return "the shortest gap is %s cycles, not %d" % (min(gaps) if gaps else "none", CHAR_CYCLES)
	return None


def run_disc(run, build, name, base, dump=False):
	"""Runs a disc and returns its --sci-out lines, and the screen's text with `dump`."""
	out = base / ("%s-%s.sci.txt" % (build.name, name))
	out.unlink(missing_ok=True)
	extra = ["--sci-out", out]
	dump_dir = base / ("%s-%s.dump" % (build.name, name)) if dump else None
	if dump_dir:
		dump_dir.mkdir(exist_ok=True)
	code, lines, stderr = framecheck.run_emulator(run, build / (name + ".cue"), FRAMES,
		base / ("%s-%s.png" % (build.name, name)), dump_dir=dump_dir, extra_args=extra)
	# No frame to write (code 1) is a display that is off: a disc that shows nothing.
	if code not in ((0,) if dump else (0, 1)) or not out.is_file():
		raise RuntimeError("%s %s: exit %d\n%s\n%s" % (build.name, name, code, "\n".join(lines), stderr[-2000:]))
	screen = None
	if dump:
		screen = chipcheck.dbgio_text((dump_dir / "vdp2-vram.bin").read_bytes())
	return parse_sci_out(out), screen


# ============================================================================
#   THE CHECKS
# ============================================================================
def check_levels(run, build, config, base):
	"""The levels' streams, the assert's text on the screen, and the texts in each binary."""
	_, _, program, libjanus = BUILDS[config]
	texts = {}
	for name, threshold in (("log_levels", program), ("log_levels_error", "error"), ("log_levels_trace", "trace")):
		lines, screen = run_disc(run, build, name, base, dump=(name == "log_levels"))
		text, cycles = sent(lines, "master")
		text = crash_cut(text)
		texts[name] = text
		expected = levels_expected(threshold, libjanus)
		label = "%s %s (%s, libjanus %s)" % (config, name, threshold, libjanus)
		check(text == expected, label + ": the lines and the assert", difference(text, expected))
		problem = timing_problem(cycles)
		check(problem is None, label + ": the rate", problem)
		if screen is not None:
			message = assert_text(ASSERT_FUNCTION, ASSERT_EXPRESSION).rstrip("\n")
			rows = [message[i:i + SCREEN_COLUMNS].rstrip() for i in range(0, len(message), SCREEN_COLUMNS)]
			check(screen[:len(rows) + 1] == rows + ["On the master SH-2:"], label + ": the assert on the screen",
				"expected %r, got %r" % (rows, [r for r in screen if r]))
		# The binary: each level's own text, and no other level's.
		binary = (build / (name + ".bin")).read_bytes()
		wrong = [level for level in LEVELS
			for word in ("first", "restored")
			if (("%s %s" % (word, level)).encode() in binary) != kept(level, threshold)]
		check(not wrong, label + ": the binary has the texts of its levels and no others", "wrong: %s" % wrong)
	# The controls: the same checks on a disc with another threshold.
	expected = levels_expected(program, libjanus)
	for name in ("log_levels_error", "log_levels_trace"):
		check(texts[name] != expected, "control: %s %s is not log_levels'" % (config, name))


def check_quiet(build, config):
	"""A program whose calls are all left out is the one with no calls."""
	binary = {name: (build / (name + ".bin")).read_bytes() for name in ("log_quiet", "log_quiet_empty", "log_quiet_control")}
	linked = {name: "libjanus.a(log.c" in (build / (name + ".map")).read_text(encoding="utf-8", errors="replace")
		for name in binary}
	check(binary["log_quiet"] == binary["log_quiet_empty"], "%s: the calls left out change no byte (%d)"
		% (config, len(binary["log_quiet"])), "%d bytes against %d" % (len(binary["log_quiet"]), len(binary["log_quiet_empty"])))
	check(not linked["log_quiet"], "%s: they link no log.o" % config)
	check(binary["log_quiet_control"] != binary["log_quiet_empty"] and linked["log_quiet_control"]
		and all(b"quiet line for %s" % level in binary["log_quiet_control"] for level in (b"warn", b"info", b"debug", b"trace")),
		"control: %s with the calls kept, they and log.o are there" % config)


def check_buffer(run, build, config, base):
	"""The FIFO: which lines go out, the overflow lines, and the time."""
	lines, _ = run_disc(run, build, "log_buffer", base)
	text, cycles = sent(lines, "master")
	text = crash_cut(text)
	times = {name: tuple(int(v) for v in values) for name, *values in TIME_RE.findall(text)}
	expected = buffer_expected()
	got = TIME_RE.sub("", text)
	if not check(got == expected, "%s log_buffer: the lines, the overflow lines and the assert" % config,
			difference(got, expected)):
		return
	check(got.count(OVERFLOW[:OVERFLOW.index("%")]) == 3
		and (burst("fewer", FEW_LINES) + burst("print", STDOUT_LINES)) in got,
		"control: %s the burst that fits lost none" % config)
	# With no newer line, the burst and its overflow line are one run with no gap: TXI kept TDR full.
	alone = burst("alone", BURST_FIT) + OVERFLOW % (BURST_LINES - BURST_FIT)
	at = text.index(alone)
	run_cycles = cycles[at:at + len(alone)]
	gaps = {b - a for a, b in zip(run_cycles, run_cycles[1:])}
	check(gaps == {CHAR_CYCLES}, "%s log_buffer: %d characters with no gap, the overflow line's among them"
		% (config, len(alone)), "gaps %s" % sorted(gaps))

	if not check(list(times) == TIME_NAMES, "%s log_buffer: the times" % config, "got %s" % times):
		return
	for name in TIME_NAMES:
		print("     %-8s %d fields, %d ticks, work %d" % ((name,) + times[name]))
	fields, ticks, _ = times["nothing"]
	for name in ("first", "few"):
		check(times[name][0] == fields == 1 and abs(times[name][1] - ticks) <= TICKS_TOLERANCE,
			"%s log_buffer: the field with %s takes what the one with nothing does" % (config, name),
			"%s against %s" % (times[name], times["nothing"]))
	check(times["print"][0] > 1, "control: %s the field that prints waits for the SCI (%d fields)"
		% (config, times["print"][0]))


def check_order(run, build, config, base):
	"""The log beside stdout, dbgio and the slave, and the lines in the FIFO at the end."""
	libjanus = BUILDS[config][3]
	lines, _ = run_disc(run, build, "log_order", base)
	text, cycles = sent(lines, "master")
	problem = order_problem(text, libjanus)
	check(problem is None, "%s log_order: the master (libjanus %s)" % (config, libjanus), problem)
	problem = timing_problem(cycles)
	check(problem is None, "%s log_order: the master's rate" % config, problem)
	slave, slave_cycles = sent(lines, "slave")
	check(slave == ORDER_SLAVE, "%s log_order: the slave" % config, difference(slave, ORDER_SLAVE))
	problem = timing_problem(slave_cycles)
	check(problem is None, "%s log_order: the slave's rate" % config, problem)

	lines, _ = run_disc(run, build, "log_order_control_stdout", base)
	problem = order_problem(sent(lines, "master")[0], libjanus)
	check(problem is not None, "control: %s a stdout that writes TDR itself is seen" % config)
	if problem:
		print("     %s" % problem)

	lines, _ = run_disc(run, build, "log_order_control_exit", base)
	# The interrupt's lines apart: they cut stdout's wherever the interrupt came, a character sooner or later in one program
	# than in the other (one character, in one build of 22-12-2026), and what is asked here is what was sent.
	control = TICK_RE.sub("", sent(lines, "master")[0])
	whole = TICK_RE.sub("", text[:-len(ORDER_EXIT)])
	left = control[len(whole):]
	check(control.startswith(whole) and len(left) <= SCI_HOLDS and ORDER_EXIT.startswith(left),
		"control: %s without _exit the last lines stay in the FIFO (%d characters sent)" % (config, len(left)),
		difference(control, whole))


def check_screen(run, build, config, base):
	"""log_output_set: the screen gets the lines too, the SCI still does, and not once the output is taken away."""
	sci, rows = screen_expected()
	for name, there in (("log_screen", True), ("log_screen_control", False)):
		lines, screen = run_disc(run, build, name, base, dump=True)
		text = sent(lines, "master")[0]
		shown = [row for row in screen if row]
		label = "%s %s" % (config, name)
		if there:
			check(text == sci, label + ": the SCI has the lines the FIFO took and the overflow line", difference(text, sci))
			check(shown == rows, label + ": the screen has the lines given to it, the discarded one too",
				"expected %r, got %r" % (rows, shown))
		else:
			check(text == sci, "control: " + label + " sends the same", difference(text, sci))
			check(not shown, "control: " + label + " with no output set shows none of them", "got %r" % shown)


def check_silent(run, build, config, base):
	"""TE at 0: nothing goes out and nothing waits, and an assert still reaches the screen."""
	message = assert_text(ASSERT_FUNCTION, ASSERT_EXPRESSION).rstrip("\n")
	rows = [message[i:i + SCREEN_COLUMNS].rstrip() for i in range(0, len(message), SCREEN_COLUMNS)]
	lines, screen = run_disc(run, build, "log_silent", base, dump=True)
	text = sent(lines, "master")[0]
	check(text == silent_expected(), "%s log_silent: only the lines written with TE at 1" % config,
		difference(text, silent_expected()))
	check(screen[:len(rows) + 1] == rows + ["On the master SH-2:"], "%s log_silent: the assert on the screen" % config,
		"expected %r, got %r" % (rows, [r for r in screen if r]))
	lines, _ = run_disc(run, build, "log_silent_control", base)
	control = sent(lines, "master")[0]
	check(control != silent_expected() and "error: silent 00\n" in control and "silent stdout\n" in control
		and "Assertion \"" in control, "control: %s log_silent_control, TE at 1, sends them and the assert" % config,
		difference(control, silent_expected()))


def check_save(run, build, config, base):
	"""The lines going out when bup_init takes the SCI: whole, then the BIOS's own characters, then stdout."""
	text = sent(run_disc(run, build, "log_save", base)[0], "master")[0]
	expected = "".join("error: save line %02d\n" % i for i in range(SAVE_LINES))
	check(text.startswith(expected) and text.endswith(SAVE_AFTER), "%s log_save: the lines whole before the BIOS's" % config,
		difference(text, expected))


def check_cxx(run, build, config, base):
	"""The log from C++: its lines at the build's threshold."""
	program = BUILDS[config][2]
	texts = {}
	for name, threshold in (("log_cxx", program), ("log_cxx_trace", "trace")):
		texts[name] = sent(run_disc(run, build, name, base)[0], "master")[0]
		check(texts[name] == cxx_expected(threshold), "%s %s (%s): the C++ program's lines" % (config, name, threshold),
			difference(texts[name], cxx_expected(threshold)))
	check(texts["log_cxx_trace"] != cxx_expected(program), "control: %s log_cxx_trace is not log_cxx's" % config)


def assert_expressions():
	"""The expressions of libjanus's asserts of a line, as they are in the source and so in a binary."""
	found = set()
	for path in sorted((JANUS / "libjanus").rglob("*.[ch]")):
		for expression in re.findall(r"^\s*assert\((.*)\);$", path.read_text(encoding="utf-8", errors="replace"), re.M):
			if len(expression) >= ASSERT_LENGTH_MIN and '"' not in expression:
				found.add(expression)
	return sorted(found)


def check_asserts(builds):
	"""A game without libjanus's asserts has no trace of them; the same one with them does."""
	expressions = assert_expressions()
	for config, there in (("noassert", False), ("release", True)):
		build = builds[config]
		binary = (build / "log_order.bin").read_bytes()
		# assert.o and, since #25, assert_entry.o, where __assert_func is.
		member = "libjanus.a(assert" in (build / "log_order.map").read_text(encoding="utf-8", errors="replace")
		texts = [e for e in expressions if e.encode() in binary]
		files = re.findall(rb"libjanus/[\w./-]+\.[ch]\0", binary)
		if there:
			check(member and len(texts) >= ASSERTS_MIN and files and b"Assertion \"" in binary,
				"control: %s log_order has libjanus's asserts (assert.o, %d expressions, %d files)"
				% (config, len(texts), len(files)), "assert.o %s, %d expressions, %d files" % (member, len(texts), len(files)))
		else:
			check(not member and not texts and not files and b"Assertion \"" not in binary,
				"%s log_order has no assert.o, none of the %d expressions, no file and no message"
				% (config, len(expressions)), "assert.o %s, %s, %s" % (member, texts, files))


# ============================================================================
#   THE BUILDS
# ============================================================================
def build_all(reference, base, jobs):
	"""The three builds, with the reference's toolchain and settings. The folders, or None."""
	cache = reference / "CMakeCache.txt"
	if not cache.is_file():
		print("not found: %s" % cache)
		return None
	entries = read_cache(cache)
	for name in ("CMAKE_HOME_DIRECTORY", "CMAKE_TOOLCHAIN_FILE", "CMAKE_GENERATOR"):
		if not entries.get(name):
			print("FAIL: %s not in CMakeCache.txt" % name)
			return None
	cmake = os.environ.get("CMAKE") or entries.get("CMAKE_COMMAND") or "cmake"
	# The sdk is this script's: the expected texts come from its sources.
	common = ["-G", entries["CMAKE_GENERATOR"], "--toolchain", entries["CMAKE_TOOLCHAIN_FILE"],
		"-DSATURN_SDK=" + HERE.parent.as_posix(), "-DSATURN_BUILD_SAMPLES=OFF", "-DSATURN_BUILD_TESTS=OFF"]
	for name in ("CMAKE_MAKE_PROGRAM", "SATURN_HOST_TOOLS", "SATURN_TOOLCHAIN", "LIBYAUL_IP_DIR"):
		if entries.get(name):
			common.append("-D%s=%s" % (name, entries[name]))
	builds = {}
	for config, (build_type, options, _, _) in BUILDS.items():
		build = base / config
		build_command = [cmake, "--build", str(build)] + (["-j", str(jobs)] if jobs else [])
		configure = [cmake, "-S", str(PROJECT), "-B", str(build), "-DCMAKE_BUILD_TYPE=" + build_type] + common + options
		# The reference tree's Janus, built once per tree (#622), and once per set of Janus options (#675): the whole
		# line, its type and options too, as debug's Debug and noassert's LIBJANUS_ options are another Janus.
		configure += buildtree.janus_args(entries["CMAKE_CACHEFILE_DIR"], configure)
		for cmd in (configure, build_command):
			r = subprocess.run(cmd, capture_output=True, text=True)
			if r.returncode:
				print(buildlog.command_failure(cmd, r))
				return None
		print("built %s" % config)
		builds[config] = build
	return builds


def check_bad_level(base, builds):
	"""A level that isn't one stops the configure, and the message names them."""
	build = builds["release"]
	entries = read_cache(build / "CMakeCache.txt")
	bad = base / "badlevel"
	shutil.rmtree(bad, ignore_errors=True)
	cmd = [entries.get("CMAKE_COMMAND", "cmake"), "-S", str(PROJECT), "-B", str(bad), "-G", entries["CMAKE_GENERATOR"],
		"--toolchain", entries["CMAKE_TOOLCHAIN_FILE"], "-DLIBJANUS_LOG_LEVEL=loud",
		"-DSATURN_BUILD_SAMPLES=OFF", "-DSATURN_BUILD_TESTS=OFF"]
	for name in ("CMAKE_MAKE_PROGRAM", "SATURN_SDK", "SATURN_HOST_TOOLS", "SATURN_TOOLCHAIN", "LIBYAUL_IP_DIR"):
		if entries.get(name):
			cmd.append("-D%s=%s" % (name, entries[name]))
	# No Janus of the tree's (#622): the configure must stop on the level, before any Janus is built.
	r = subprocess.run(cmd, capture_output=True, text=True)
	message = " ".join((r.stdout + r.stderr).split())
	check(r.returncode != 0 and "the log level is 'loud', not one of error, warn, info, debug, trace" in message,
		"a level that isn't one stops the configure", "exit %d: %s" % (r.returncode, message[-300:]))


def main():
	parser = argparse.ArgumentParser(description="The log test (#26) on the native emulator.")
	parser.add_argument("reference", help="the reference build of the sdk (its CMakeCache.txt)")
	parser.add_argument("--keep", metavar="FOLDER", help="build and run in this folder and keep it")
	parser.add_argument("--build-jobs", type=int, metavar="N", help="cmake --build's -j")
	pieces.add_jobs_arg(parser)
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()

	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print("log.py: %s" % e)
		return 2
	print("emulator: %s" % run)
	if run.kind != "native":
		print("log.py: --sci-out and the SCI's interrupts are the native emulator's (#149, #351)", file=sys.stderr)
		return 2

	base = Path(args.keep).resolve() if args.keep else Path(tempfile.mkdtemp(prefix="janus-log-"))
	base.mkdir(parents=True, exist_ok=True)
	try:
		builds = build_all(Path(args.reference).resolve(), base, args.build_jobs)
		if builds is None:
			return 1
		# Each check of each build is a piece, in the order they ran one after another (#612).
		checks = [lambda: check_bad_level(base, builds)]
		for config in ("debug", "release"):
			checks.append(lambda config=config: check_quiet(builds[config], config))
			for one in (check_levels, check_buffer, check_order, check_screen, check_silent, check_save, check_cxx):
				checks.append(lambda one=one, config=config: one(run, builds[config], config, base))
		checks.append(lambda: check_order(run, builds["noassert"], "noassert", base))
		checks.append(lambda: check_asserts(builds))
		for found in pieces.run("log checks", checks, own_failures, args.jobs):
			failures.extend(found)
	except (RuntimeError, ValueError, OSError) as e:
		print("FAIL: %s" % e)
		return 1
	finally:
		if not args.keep:
			shutil.rmtree(base, ignore_errors=True)

	if failures:
		print("log: %d checks failed: %s" % (len(failures), "; ".join(failures)))
		return 1
	print("log: every check passed, and every control failed its own")
	return 0


if __name__ == "__main__":
	sys.exit(main())
