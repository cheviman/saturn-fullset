#!/usr/bin/env python3
"""
Name:         crash.py
Description:  The crash screen's test (#25, #368, #411): builds sdk/tests/crash and runs its discs on the native
              emulator.
              A program that fails on either SH-2 must show what failed, on which CPU, its registers, and the
              function and source line of the failure and of each caller, and send the same text through the SCI. A
              failure of the slave must be shown whatever the master is doing, and a job that only takes long isn't
              one.
Version:      0.3.2
Created:      30-11-2026
Modified:     31-12-2026 (0.3.2: an assert's file from sdk/, #1228),
              28-12-2026 (0.3.1: the MCP server is given its folder, cheviman/saturn-chevoz#357),
              21-12-2026 (0.3.0: the places by the access's half of its fetch longword, #679),
              16-12-2026 (0.2.6: frames counted from power on with the console drive's boot, #832),
              14-12-2026 (0.2.5: crash_slave_hold, #778)
              09-12-2026 (0.2.4: the tree's Janus, buildtree.janus_args, #622)
              05-12-2026 (#25: crash_slave_own_entry, the make build's discs)
Author:       Sebastian Toyos

Why it is built this way: what must be shown is worked out from the sources, never from a run.
- The title, the CPU and each frame's function, file and line come from the discs' sources: a line marked
  "CASE: frame N" is frame N, and the function around it is the frame's. The job system's own frame is found in
  Janus's source by its code.
- The addresses are the build's, so each one is given to binutils' addr2line, which must say the same file and line.
  A function GCC inlined is a frame of its own, at the same address as the frame after it (#398): addr2line -i says
  where each of an address's inlined calls is, innermost first, and a frame's is the one its place in that run of
  frames gives.
  The places an address error can come from (places.sx) are labels, and the addresses are compared with nm's.
- The registers are compared with what nounwind.sx puts in them, and with what the emulator printed when it took
  the error.
- The screen is read twice: the text out of VDP2 VRAM (chipcheck.dbgio_text), and the frame, dot by dot, against the
  text drawn here with dbgio's font. Text in VRAM that isn't displayed fails.

The controls run every time, and each one says what it must fail for:
- a program without symbols, one whose symbols were overwritten, and the same expectation a line off;
- a job that takes five seconds and ends, for each way the master waits, which must not be a crash;
- a program with its own NMI handler: the job system still shows the slave's failure, and the same failure outside a
  job isn't shown, so what shows it in every other program is the NMI; and (#25) with its own master entry too, the
  slave's last call, its notification, shows the crash and never reaches that entry (a tree from before it shows
  the entry's line);
- an NMI that isn't a crash's, which must go to the handler the vector had. The two discs at 352 dots need that too:
  the crash's screen changes the clock back, and the BIOS waits for that change's NMI;
- #411: the slave's NMI while the master is in its own crash's entry (copies of Janus's entries with a pause in
  them) must show both crashes; the control has the master wait as long in its own code before it fails, and shows
  the slave's alone. A tree from before #411, its entries with only the pause, shows the slave's alone on the three.
--sdk <sdk> builds the discs with another tree's sdk: one from before #25 and #368 must fail (the project leaves out
the three discs that need what this one has), and so must a copy of this one with a piece taken out. #778: the slave
failing inside an SMPC hold (crash_slave_hold) must show the master's screen; with a tree from before #778 (f090a341)
it must fail, as the slave's hold keeps the lock and the master's screen waits for it for good (--only
crash_slave_hold).

    py sdk/tests/crash.py <reference> [--keep <folder>] [--jobs N] [--only <name>...] [--sdk <sdk>]
        [--make <folder>] [--emulator native|PATH] [--config INI] [--bios us|eur|jp|PATH] [--bios-dir DIR]

--make runs the make build's program too (crash/make/Makefile, its header says how to build it), with its symbols
and without them, the control: the make build needs make and a POSIX shell, so it is built by hand and not here.

<reference> is a build of the sdk: the toolchain and the settings come from its CMakeCache.txt. Only the native
emulator takes the exceptions and has --sci-out.
"""

import argparse
import json
import os
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

import buildlog
import buildtree
import chipcheck
import framecheck
from sci_out import parse_sci_out, read_cache

HERE = Path(__file__).resolve().parent
PROJECT = HERE / "crash"
LIBJANUS = HERE.parent / "janus" / "libjanus"
CPU_JOB_C = LIBJANUS / "scu" / "bus" / "cpu" / "cpu_job.c"
CRASH_C = LIBJANUS / "kernel" / "crash" / "crash.c"
FONT_C = LIBJANUS / "kernel" / "dbgio" / "font" / "default_font.c"

# The program starts near frame 855. A crash's text takes a second on the SCI before the screen,
# and the stack overflow's, twice that. The slow job takes 300 frames.
FRAMES = 1040
FRAMES_LONG = 1330

# The screen: 320x224 in 8x8 characters (crash_screen.c).
COLUMNS = 40
ROWS = 28
CHAR_DOTS = 8
MORE = "... (the rest is on the serial line)"
CRASH_FRAMES = 24	# crash-internal.h's
BACK = (0, 7, 0)	# crash_screen.c's BACK_COLOR, 5 bits a colour

RUNNING = "the program runs"	# level.h's RUNNING_TEXT
ENDED = "the job ended"
SLOW_VALUE = 3			# job.c: what the slow job leaves

MARK_RE = re.compile(r"[/!]\s*(?:/\s*)?([A-Z]+): frame (\d+)\s*$")
C_FUNCTION_RE = re.compile(r"^(\w+)\(.*\)$")
FRAME_RE = re.compile(r"^((?:near |pr\? )?)([0-9A-F]{8}) (\S+)(?: (\S+))?$")
REGISTER_RE = re.compile(r"(\w+) +([0-9A-F]{8})")
REGISTERS = ["r%d" % n for n in range(15)] + ["sp", "pr", "pc", "sr", "gbr", "vbr", "mch", "mcl"]
REGISTER_ROWS = 8

failures = []


def check(ok, name, why=""):
	"""Prints the check's line and remembers a failure."""
	if ok:
		print("ok   %s" % name)
	else:
		print("FAIL %s%s" % (name, ": " + why if why else ""))
		failures.append(name)
	return ok


# ============================================================================
#   WHAT MUST BE SHOWN
# ============================================================================
def marks(source, cases):
	"""The frames a C source's marks give for the cases' names: [(function, file, line)], from frame 0."""
	function = None
	frames = {}
	for number, line in enumerate((PROJECT / source).read_text(encoding="utf-8").splitlines(), 1):
		m = C_FUNCTION_RE.match(line)
		if m:
			function = m.group(1)
		m = MARK_RE.search(line)
		if m and m.group(1) in cases:
			if int(m.group(2)) in frames:
				raise ValueError("%s:%d: frame %s twice for %s" % (source, number, m.group(2), cases))
			frames[int(m.group(2))] = (function, source, number)
	if sorted(frames) != list(range(len(frames))) or not frames:
		raise ValueError("%s: %s's marks are %s" % (source, cases, sorted(frames)))
	return [frames[n] for n in sorted(frames)]


def job_frame():
	"""The job system's frame on the slave: where cpu_job.c's _slave_entry calls the job."""
	lines = CPU_JOB_C.read_text(encoding="utf-8").splitlines()
	start = lines.index("_slave_entry(void)")
	return ("_slave_entry", CPU_JOB_C.name, lines.index("\t\trun(arg);", start) + 1)


def assert_title(source, case, expression):
	"""What assert.c writes: the file as the build gives it, from sdk/ for a program of the repository (#1228)."""
	function, _, line = marks(source, [case])[0]
	return 'Assertion "%s" failed: file "%s", line %d, function: %s' \
		% (expression, (PROJECT / source).relative_to(HERE.parent).as_posix(), line, function)


def exception(name):
	return "Exception occurred: " + name


def frame_texts(frames):
	"""The lines of the frames, the address left as a blank."""
	return ["%s %s" % (f, "%s:%d" % (file, line) if file else "?") for (f, file, line) in frames]


class Expected:
	"""A disc's crash: its title, its CPU, its frames, and how the list ends ("" for a whole one)."""

	def __init__(self, title, cpu, frames, end=""):
		self.title = title
		self.cpu = cpu
		self.frames = frames
		self.end = end


# main.c's and slave.c's discs. The job discs are in job_expected.
ADDRESS = exception("CPU address error")
ILLEGAL = exception("Illegal instruction")


def expected_of(name):
	if name in ("crash_address", "crash_default"):
		return Expected(ADDRESS, "master", marks("main.c", ["ADDRESS"]))
	if name == "crash_broken":
		return Expected(ADDRESS, "master", marks("main.c", ["ADDRESS"])[:3] + [mark_line("main.c", "BROKEN")])
	if name == "crash_undefined":
		return Expected(ILLEGAL, "master", marks("main.c", ["UNDEFINED"]))
	if name == "crash_null":
		return Expected("abort() called", "master", marks("main.c", ["NULL"]))
	if name == "crash_assert":
		return Expected(assert_title("main.c", "ASSERT", "(value - 2) == _zero"), "master", marks("main.c", ["ASSERT"]))
	if name == "crash_unknown":
		return Expected(ADDRESS, "master", marks("main.c", ["UNKNOWN"]) + [("no_unwind_call", None, 0)], "?")
	if name == "crash_wild":
		return Expected(ADDRESS, "master", [("?", None, 0), mark_line("main.c", "WILD", 1), mark_line("main.c", "WILD", 2)])
	# #397: the callers past a function whose rows are in .eh_frame: assembly with .cfi lines, which has no source
	# lines, and C++ with exceptions.
	if name == "crash_cfi":
		return Expected(ADDRESS, "master", marks("main.c", ["ADDRESS"])[:3] + [("cfi_call", None, 0),
			mark_line("main.c", "CFI")])
	if name == "crash_cxx":
		return Expected(ADDRESS, "master", marks("main.c", ["ADDRESS"])[:3] + [mark_line("cxx_frame.cpp", "CXX"),
			mark_line("main.c", "CXX")])
	# #398: inline_read inlined into inline_sum, inlined into main: three frames at one address.
	if name == "crash_inline":
		return Expected(ADDRESS, "master", marks("inline.c", ["INLINE"]))
	if name == "crash_copy":
		return Expected(ADDRESS, "master", [("no_unwind_copy", None, 0), ("pr?",) + mark_line("main.c", "COPY", 1)], "?")
	m = re.fullmatch(r"crash_job_(assert|address)_(?:all|job|poll)", name)
	if m:
		frames = marks("job.c", [m.group(1).upper(), "ANY"]) + [job_frame()]
		if m.group(1) == "assert":
			return Expected(assert_title("job.c", "ASSERT", "value == _zero"), "slave", frames)
		return Expected(ADDRESS, "slave", frames)
	if name == "crash_interrupt":
		return Expected(ADDRESS, "master", marks("main.c", ["INTERRUPT"]), "?")
	if name in ("crash_slave_masked", "crash_slave_clock", "crash_slave_own_entry"):
		return Expected(ADDRESS, "slave", marks("slave.c", ["ADDRESS"]))
	# #778: in the slave's FRT handler, which came while its SMPC hold waited for the command: past the handler, as
	# crash_interrupt's, nothing to follow.
	if name == "crash_slave_hold":
		return Expected(ADDRESS, "slave", [mark_line("slave.c", "ADDRESS", 0), mark_line("slave.c", "HOLD", 1)], "?")
	if name == "crash_slave_own_nmi":
		return Expected(ADDRESS, "slave", [mark_line("slave.c", "ADDRESS", 0), mark_line("slave.c", "ANY", 1), job_frame()])
	if name == "crash_slave_abort":
		return Expected("abort() called", "slave",
			[mark_line("slave.c", "ABORT", 0), mark_line("slave.c", "ANY", 1), job_frame()])
	raise ValueError("no expectation for %s" % name)


def mark_line(source, case, frame=None):
	"""One mark's frame, for a disc whose frames are several cases'."""
	found = []
	function = None
	for number, line in enumerate((PROJECT / source).read_text(encoding="utf-8").splitlines(), 1):
		m = C_FUNCTION_RE.match(line)
		if m:
			function = m.group(1)
		m = MARK_RE.search(line)
		if m and m.group(1) == case and (frame is None or int(m.group(2)) == frame):
			found.append((function, source, number))
	if not found:
		raise ValueError("%s: no mark for %s, frame %s" % (source, case, frame))
	return found[0]


# The discs whose crash must be the one expected_of gives.
PLAIN = ["crash_address", "crash_undefined", "crash_null", "crash_assert", "crash_unknown", "crash_wild", "crash_copy",
	"crash_broken", "crash_interrupt", "crash_slave_masked", "crash_slave_clock", "crash_slave_own_entry",
	"crash_slave_own_nmi", "crash_slave_abort", "crash_cfi", "crash_cxx", "crash_inline", "crash_slave_hold"]
JOBS = ["crash_job_%s_%s" % (case, wait) for case in ("assert", "address") for wait in ("all", "job", "poll")]
SLOW = ["crash_job_slow_%s" % wait for wait in ("all", "job", "poll")]
PLACES = ["row", "loaded", "branch", "slot", "call", "call_slot", "ret", "ret_slot", "ret_tail", "not_taken", "two",
	# #679: by the access's half of its fetch longword, and what the next instruction does.
	"write", "write_branch", "write_call", "write_ret", "word",
	"write_second", "slot_second", "call_slot_second", "ret_slot_second"]
OTHERS = ["crash_registers", "crash_nosymbols", "crash_overwrite", "crash_nested", "crash_default", "crash_slave_both",
	"crash_slave_master", "crash_slave_clock_master", "crash_slave_late", "crash_slave_stack", "crash_slave_own_nmi_out", "crash_slave_nmi",
	"crash_oversize", "crash_heap", "crash_slave_entry", "crash_slave_entry_call", "crash_slave_entry_assert",
	"crash_slave_entry_out"]
# What a tree from before #25 has no symbols for.
NEW_ONLY = ["crash_broken", "crash_overwrite", "crash_slave_late", "crash_oversize", "crash_heap", "crash_cfi", "crash_cxx",
	"crash_inline",
	"crash_slave_entry", "crash_slave_entry_call", "crash_slave_entry_assert", "crash_slave_entry_out"]
# #410: the symbols' size crash_heap's disc is run with, past high work RAM's 1 MB and a multiple of jsym.h's
# JSYM_EMBED_ALIGN: the heap would start past its end, and the crash's sum would read past work RAM.
HEAP_PAST_SIZE = 0x00200000
# jsym.h's JSYM_EMBED_MARK, which ___crash_symbols starts with: then the size and the sum, big-endian.
EMBED_MARK = b"JSEM"
# #25: main.c's CRASH_STACK_PAINT. The discs whose stack below main is painted, and the disc each one's crash is.
PAINT_WORD = 0x5AA5C33C
STACK_DISCS = {"crash_stack_address": "crash_address", "crash_stack_assert": "crash_assert"}
# The native's read_memory reads at most this many bytes at once (emu/src/headless/mcp.cpp, kMaxReadBytes).
MCP_READ_MAX = 65536
MCP_SECONDS = 600
# #25: clock_vector.c's output, and what its control writes.
CLOCK_CHANGES = ("352", "320")
CLOCK_CONTROL = 0x0600FFFF
# #25: the make build's program (crash/make/Makefile), crash_address's case, built into --make's folder: with its
# symbols, and without them, the control. Each folder is that build's SH_BUILD_DIR.
MAKE_DISCS = ("crash_make", "crash_make_nosymbols")
MAKE_PROGRAM = "crash_make"
# What a disc folder holds beside IP.BIN and the program (build.post.iso-cue.mk writes them so): the native boots
# none without them.
DISC_TEXTS = ("ABS.TXT", "BIB.TXT", "CPY.TXT")


# ============================================================================
#   WHAT WAS SHOWN
# ============================================================================
class Shown:
	"""A disc's run: each CPU's SCI text, the screen's rows, the frame and the dump."""

	def __init__(self, run, build, name, base, frames, disc=None, elf=None):
		out = base / ("%s-%s" % (build.name, name))
		shutil.rmtree(out, ignore_errors=True)
		out.mkdir(parents=True)
		sci = out / "sci.txt"
		disc = disc or build / (name + ".cue")
		code, lines, stderr = framecheck.run_emulator(run, disc, frames, out / "frame.png",
			dump_dir=out, extra_args=["--sci-out", sci])
		if code != 0 or not sci.is_file():
			raise RuntimeError("%s: exit %d\n%s\n%s" % (name, code, "\n".join(lines), stderr[-2000:]))
		chars = parse_sci_out(sci)
		self.sci = {cpu: bytes(b for (_, c, _, b) in chars if c == cpu).decode("latin-1") for cpu in ("master", "slave")}
		self.rows = chipcheck.dbgio_text((out / "vdp2-vram.bin").read_bytes())
		self.regs = (out / "vdp2-regs.bin").read_bytes()
		self.width, self.height, self.rgba = framecheck.read_rgba(out / "frame.png")
		self.elf = elf or build / (name + ".elf")
		self.warnings = stderr


def font():
	"""dbgio's font, a list of 256 glyphs of 8 bytes, a row each, its left dot the lowest bit (font.c)."""
	text = FONT_C.read_text(encoding="utf-8")
	body = text[text.index("_default_font_cg[FONT_1BPP_CPD_SIZE]"):]
	body = body[body.index("{") + 1:body.index("};")]
	data = [int(b, 16) for b in re.findall(r"0x([0-9A-Fa-f]{2})\b", re.sub(r"/\*.*?\*/", "", body))]
	if len(data) != 2048:
		raise ValueError("%s: %d bytes of font" % (FONT_C, len(data)))
	return [data[i:i + CHAR_DOTS] for i in range(0, len(data), CHAR_DOTS)]


def screen_rows(text):
	"""The text as crash_screen.c lays it out: wrapped at the last column, and the last row said to be cut."""
	rows = []
	for line in text.rstrip("\n").split("\n"):
		rows += [line[i:i + COLUMNS] for i in range(0, len(line), COLUMNS)] or [""]
	if len(rows) > ROWS:
		rows = rows[:ROWS - 1] + [MORE]
	return [r.rstrip() for r in rows]


def picture_problem(shown, text, glyphs):
	"""Why the frame isn't the text drawn with the font over the back screen, or None."""
	if (shown.width, shown.height) != (COLUMNS * CHAR_DOTS, ROWS * CHAR_DOTS):
		return "the frame is %dx%d" % (shown.width, shown.height)
	rows = screen_rows(text)
	rows += [""] * (ROWS - len(rows))
	colours = {True: set(), False: set()}
	for y in range(shown.height):
		row = rows[y // CHAR_DOTS].ljust(COLUMNS, "\0")
		for x in range(shown.width):
			glyph = glyphs[ord(row[x // CHAR_DOTS])] if row[x // CHAR_DOTS] != "\0" else [0] * CHAR_DOTS
			ink = bool((glyph[y % CHAR_DOTS] >> (x % CHAR_DOTS)) & 1)
			at = (y * shown.width + x) * 4
			colours[ink].add(tuple(shown.rgba[at:at + 3]))
			if len(colours[ink]) > 1:
				return "dot %d,%d is %s, and it is %s" % (x, y, tuple(shown.rgba[at:at + 3]), "ink" if ink else "back")
	back = next(iter(colours[False]))
	if tuple(c >> 3 for c in back) != BACK:
		return "the back screen is %s" % (back,)
	if colours[True] and colours[True] == colours[False]:
		return "the text is the back screen's colour"
	return None


class Report:
	"""A crash's text, taken apart."""

	def __init__(self, text, title_lines=1):
		lines = text.rstrip("\n").split("\n")
		self.title = "\n".join(lines[:title_lines])
		self.cpu = None
		self.registers = {}
		self.frames = []
		rest = lines[title_lines:]
		m = re.fullmatch(r"On the (master|slave) SH-2:", rest[0]) if rest else None
		if not m:
			return
		self.cpu = m.group(1)
		for line in rest[1:1 + REGISTER_ROWS]:
			for (name, value) in REGISTER_RE.findall(line):
				self.registers[name] = int(value, 16)
		self.frames = rest[1 + REGISTER_ROWS:]


def addr2line(tools, elf, address, level=0):
	"""The file and line of an address, or with a level, of its level-th inlined call out (addr2line -i's lines, the
	innermost first; #398)."""
	r = subprocess.run([str(tools) + "addr2line", "-i", "-e", str(elf), "%x" % address], capture_output=True,
		text=True)
	lines = r.stdout.strip().splitlines()
	if level >= len(lines):
		return None, 0
	path, _, line = lines[level].split(" (")[0].rpartition(":")
	return path.replace("\\", "/").rpartition("/")[2], int(line) if line.isdigit() else 0


def nm(tools, elf):
	r = subprocess.run([str(tools) + "nm", str(elf)], capture_output=True, text=True)
	return {p[2]: int(p[0], 16) for p in (line.split() for line in r.stdout.splitlines()) if len(p) == 3}


def frames_problem(report, expected, tools, elf):
	"""Why the frames aren't the expected ones, or None."""
	got = list(report.frames)
	if expected.end:
		if not got or got[-1] != expected.end:
			return "the list ends with %r, not %r" % (got[-1] if got else None, expected.end)
		got = got[:-1]
	if len(got) != len(expected.frames):
		return "%d frames, not %d: %s" % (len(got), len(expected.frames), got)
	previous, level = None, 0
	for line, want in zip(got, expected.frames):
		prefix = ""
		if len(want) == 4:
			prefix, want = want[0] + " ", want[1:]
		function, file, number = want
		where = "%s:%d" % (file, number) if file else ("?" if function != "?" else None)
		m = FRAME_RE.match(line)
		if not m or (m.group(1), m.group(3), m.group(4)) != (prefix, function, where):
			return "%r isn't %r" % (line, "%sXXXXXXXX %s%s" % (prefix, function, " " + where if where else ""))
		# A frame at the address of the one before is the call that one was inlined in (#398).
		level = level + 1 if m.group(2) == previous else 0
		previous = m.group(2)
		if file and addr2line(tools, elf, int(m.group(2), 16), level) != (file, number):
			return "addr2line -i says %s for %r" % (addr2line(tools, elf, int(m.group(2), 16), level), line)
	return None


def registers_problem(report, shown, cpu):
	"""Why the registers can't be the crash's, or None: what the emulator printed as it took the error, less the
	ones the instruction that still runs may change (R0 to R7), and each one there once."""
	if sorted(report.registers) != sorted(REGISTERS):
		return "the registers shown are %s" % sorted(report.registers)
	m = re.search(r"\[sh2 %s\] warn.*?(?=\[sh2 |\Z)" % cpu, shown.warnings, re.S)
	if m:
		printed = {n.lower(): int(v, 16) for (n, v) in re.findall(r"\b(R\d+|PR|VBR)=0x([0-9A-F]{8})", m.group(0))}
		for name in ["r%d" % n for n in range(8, 15)] + ["pr", "vbr"]:
			if printed[name] != report.registers[name]:
				return "%s is %08X, and the emulator had %08X" % (name, report.registers[name], printed[name])
		if printed["r15"] != report.registers["sp"]:
			return "sp is %08X, and the emulator had %08X" % (report.registers["sp"], printed["r15"])
	return None


def screen_problem(shown, text, glyphs):
	rows = screen_rows(text)
	got = [r for r in shown.rows]
	while got and not got[-1]:
		got.pop()
	if got != rows:
		at = next((i for i, (a, b) in enumerate(zip(got, rows)) if a != b), min(len(got), len(rows)))
		return "row %d of the screen is %r, not %r" % (at, got[at] if at < len(got) else None,
			rows[at] if at < len(rows) else None)
	return picture_problem(shown, text, glyphs)


def check_text(name, shown, glyphs, cpu, start=""):
	"""The text is the same on the master's SCI, on the screen, and, for the slave's crash, on the slave's SCI. The
	text, or None. With a start, the text is from there: what was sent before it was cut by another failure."""
	text = shown.sci["master"]
	text = text[max(text.find(start), 0):]
	ok = check(bool(text), name + ": the master sent the crash's text", "nothing was sent; the screen starts %r"
		% shown.rows[0])
	if not ok:
		return None
	if cpu == "slave":
		check(shown.sci["slave"] == text, name + ": the slave sent the same text", "%r" % shown.sci["slave"][:120])
	problem = screen_problem(shown, text, glyphs)
	check(problem is None, name + ": the screen shows the same text", problem)
	check(not chipcheck.check_dbgio_reads(shown.regs), name + ": the VDP2 reads NBG3 and nothing else")
	return text


def check_crash(name, shown, expected, glyphs, tools):
	text = check_text(name, shown, glyphs, expected.cpu)
	if text is None:
		return None
	report = Report(text)
	check((report.title, report.cpu) == (expected.title, expected.cpu), name + ": what failed and on which SH-2",
		"%r on the %s, not %r on the %s" % (report.title, report.cpu, expected.title, expected.cpu))
	problem = registers_problem(report, shown, expected.cpu)
	check(problem is None, name + ": the registers", problem)
	problem = frames_problem(report, expected, tools, shown.elf)
	check(problem is None, name + ": the function and line of the failure and of each caller", problem)
	return report


# ============================================================================
#   THE OTHER DISCS
# ============================================================================
def check_place(name, shown, glyphs, tools):
	"""An address error's access: its frames' addresses are the labels'."""
	label = "crash_place_" + name
	text = check_text(label, shown, glyphs, "master")
	if text is None:
		return
	symbols = nm(tools, shown.elf)
	main = mark_main()
	calls = ["_place_run_call"]
	if name in ("ret", "ret_slot", "ret_tail", "write_ret", "ret_slot_second"):
		calls = ["_place_do_call"] + calls
	want = [("near " if name == "two" else "", symbols["_place_near" if name == "two" else "_place_access"])]
	want += [("", symbols[c]) for c in calls]
	report = Report(text)
	got = [(m.group(1), int(m.group(2), 16)) for m in (FRAME_RE.match(line) for line in report.frames) if m]
	check(got[:-1] == want, label + ": the access, or near it when it can't be told, and its callers",
		"%s, not %s" % ([(p, "%08X" % a) for (p, a) in got[:-1]], [(p, "%08X" % a) for (p, a) in want]))
	check(bool(report.frames) and report.frames[-1].endswith(" main main.c:%d" % main), label + ": up to main",
		"%r" % report.frames[-1:])


def mark_main():
	lines = (PROJECT / "main.c").read_text(encoding="utf-8").splitlines()
	return next(i for i, line in enumerate(lines, 1) if line.endswith("// PLACE: main's"))


def check_registers(shown, glyphs):
	"""nounwind.sx's values."""
	text = check_text("crash_registers", shown, glyphs, "master")
	if text is None:
		return
	report = Report(text)
	want = {"r%d" % n: n * 0x01010101 for n in range(15)}
	want.update({"mch": 0x21212121, "mcl": 0x22222222, "gbr": 0x23232323, "pr": 0x24242424, "sr": 0x00000001,
		"vbr": 0x06000000})
	wrong = ["%s is %08X, not %08X" % (n, report.registers.get(n, 0), v) for n, v in want.items()
		if report.registers.get(n) != v]
	check(not wrong, "crash_registers: every register has its own value", "; ".join(wrong))
	fault = FRAME_RE.match(report.frames[0]) if report.frames else None
	check(fault is not None and int(fault.group(2), 16) == report.registers["pc"] and fault.group(3) == "registers_set",
		"crash_registers: the frame is at pc", "%r" % report.frames[:1])


def running_problem(shown, more=()):
	"""Why the screen isn't a program that goes on, or None."""
	rows = [r for r in shown.rows if r]
	return None if rows == [RUNNING] + list(more) else "the screen has %r" % rows[:3]


def check_slow(name, shown):
	"""The control of every check above: a job that takes five seconds isn't a failure."""
	check(shown.sci["master"] == "the job ended with %d\n" % SLOW_VALUE and not shown.sci["slave"],
		"control: %s ends, with its value and no crash" % name, "%r and %r" % (shown.sci["master"][:80], shown.sci["slave"][:80]))
	problem = running_problem(shown, [ENDED])
	check(problem is None, "control: %s's screen goes on" % name, problem)


def check_unnamed(name, shown, glyphs, reason, tools):
	"""A program whose symbols can't be used: it shows its crash, says why it has no names, and fails the check of
	the names for that alone."""
	text = check_text(name, shown, glyphs, "master")
	if text is None:
		return
	report = Report(text)
	expected = expected_of("crash_address")
	check((report.title, report.cpu) == (expected.title, "master"), name + ": what failed and on which SH-2",
		"%r, %s" % (report.title, report.cpu))
	check(len(report.frames) == 2 and re.fullmatch(r"[0-9A-F]{8} \?", report.frames[0]) is not None
		and report.frames[1] == "? (%s)" % reason, "control: %s says why it has no names" % name, "%r" % report.frames)
	problem = frames_problem(report, expected, tools, shown.elf)
	check(problem is not None and problem.startswith("2 frames, not 4"),
		"control: %s fails the check of the functions and lines for its frames" % name, "%s" % problem)


def check_nested(shown, glyphs):
	"""An assert whose text takes an address error: the second failure is said, and the first one's registers and
	frames are there, with no names."""
	text = check_text("crash_nested", shown, glyphs, "master", start="This crash's text")
	if text is None:
		return
	report = Report(text)
	check(re.fullmatch(r"This crash's text failed too: CPU address error, pc [0-9A-F]{8}", report.title) is not None
		and report.cpu == "master" and sorted(report.registers) == sorted(REGISTERS),
		"crash_nested: the failure of the text, and the first one's CPU and registers", "%r" % report.title)
	check(report.registers.get("r4") == 0xFFFFFF00 and report.registers.get("r5") == 1,
		"crash_nested: the registers are the assert's", "r4 %08X" % report.registers.get("r4", 0))
	check(len(report.frames) == 3 and all(re.fullmatch(r"[0-9A-F]{8} \?", f) for f in report.frames),
		"crash_nested: its three frames, with no names", "%r" % report.frames)


def check_both(shown, glyphs, name="crash_slave_both", case="CASE_BOTH", title=ILLEGAL, mark="MASTER"):
	"""Both CPUs fail: the master's crash, whole, and the slave's title and frames after it. #411's discs have the
	slave's NMI come while the master is in its crash's entry (slave.c's CASE_ENTRY)."""
	text = check_text(name, shown, glyphs, "master")
	if text is None:
		return
	tail = "The slave SH-2 failed too:"
	lines = text.rstrip("\n").split("\n")
	at = lines.index(tail) if tail in lines else len(lines)
	report = Report("\n".join(lines[:at]))
	want = frame_texts([mark_line("slave.c", mark, 0), master_call("SLAVE_CASE == " + case)])
	got = [line.partition(" ")[2] for line in report.frames]
	check((report.title, report.cpu) == (title, "master") and got == want, name + ": the master's crash",
		"%r, %s, %r, not %r" % (report.title, report.cpu, got, want))
	want = [ADDRESS] + frame_texts(marks("slave.c", ["ADDRESS"]))
	got = lines[at + 1:at + 2] + [line.partition(" ")[2] for line in lines[at + 2:]]
	check(got == want, name + ": and the slave's after it", "%r, not %r" % (got, want))
	check(shown.sci["slave"].startswith(ADDRESS + "\nOn the slave SH-2:\n"), name + ": the slave sent its own",
		"%r" % shown.sci["slave"][:80])


def check_entry_out(shown, glyphs, tools):
	"""#411's control: the master waits in its own code as long as the entry's pause, and the slave's NMI comes
	before it fails. The slave's crash is shown alone, as the entry's discs would show it if the NMI's entry took it
	there."""
	name = "crash_slave_entry_out"
	report = check_crash(name, shown, Expected(ADDRESS, "slave", marks("slave.c", ["ADDRESS"])), glyphs, tools)
	check(report is not None and "The slave SH-2 failed too:" not in shown.sci["master"]
		and "On the master SH-2:" not in shown.sci["master"],
		"control: %s: the slave's crash alone, the master's never came" % name, "%r" % shown.sci["master"][:120])


def check_master(name, shown, glyphs):
	"""The master fails with the slave busy, or asking for an NMI late: its crash, and nothing of the slave's. A
	late NMI that got to the BIOS's handler would have started the console again."""
	text = check_text(name, shown, glyphs, "master")
	if text is None:
		return
	report = Report(text)
	case = "CASE_LATE" if name == "crash_slave_late" else "CASE_MASTER"
	want = frame_texts([mark_line("slave.c", "MASTER", 0), master_call("SLAVE_CASE == " + case)])
	got = [line.partition(" ")[2] for line in report.frames]
	check((report.title, report.cpu) == (ILLEGAL, "master") and got == want and not shown.sci["slave"],
		name + ": the master's crash alone", "%r, %s, %r" % (report.title, report.cpu, got))


def master_call(case):
	"""slave.c's call of master_fails under that case."""
	lines = (PROJECT / "slave.c").read_text(encoding="utf-8").splitlines()
	start = next(i for i in range(lines.index("main(void)"), len(lines)) if re.fullmatch("#(el)?if " + case, lines[i]))
	return ("main", "slave.c", next(i for i in range(start, len(lines)) if "master_fails(_zero)" in lines[i]) + 1)


def check_stack(shown, glyphs):
	"""A stack overflow in a job: its bounds, and more frames than the report holds, on the SCI and cut on the
	screen."""
	text = check_text("crash_slave_stack", shown, glyphs, "slave")
	if text is None:
		return
	report = Report(text, title_lines=2)
	check(re.fullmatch(r"Exception occurred: Stack overflow \(slave\)\n"
		r"stack 0x06000E00-0x06001E00, sp = 0x[0-9A-F]{8}, pc = 0x[0-9A-F]{8}", report.title) is not None
		and report.cpu == "slave", "crash_slave_stack: what failed, the stack's bounds and the slave", "%r" % report.title)
	source = (PROJECT / "slave.c").read_text(encoding="utf-8").splitlines()
	call = next(i for i, line in enumerate(source, 1) if "value += slave_fails(value + 1)" in line)
	frames = [line.partition(" ")[2] for line in report.frames]
	check(len(frames) == CRASH_FRAMES + 1 and report.frames[0].startswith("near ") and report.frames[-1] == "..."
		and frames[1:-1] == ["slave_fails slave.c:%d" % call] * (CRASH_FRAMES - 1),
		"crash_slave_stack: the frames the report holds, and that there were more", "%r" % report.frames[:3])
	check(shown.rows[ROWS - 1] == MORE, "crash_slave_stack: the screen says it is cut", "%r" % shown.rows[ROWS - 1])


def check_quiet(name, shown, more, why):
	"""A control with no crash to show: the program's screen stays."""
	problem = running_problem(shown, more)
	check(problem is None and not shown.sci["master"], "control: %s: %s" % (name, why),
		"%s, %r" % (problem, shown.sci["master"][:80]))


def stack_room():
	"""CRASH_STACK_ROOM, the stack kernel/crash/crash.c lets the crash take below its registers."""
	m = re.search(r"#define CRASH_STACK_ROOM\s+(\d+)UL", CRASH_C.read_text(encoding="utf-8"))
	if m is None:
		raise ValueError("%s: no CRASH_STACK_ROOM" % CRASH_C)
	return int(m.group(1))


def memory_after(run, cue, frames, reads):
	"""The native's memory after `frames` frames of the disc, through its MCP server (#11): the bytes of each
	(address, length). --dump has no work RAM. The server opens only files inside --files, so the BIOS, which is outside the
	build, is given as its own option (cheviman/saturn-chevoz#357)."""
	process = subprocess.Popen([str(run.path), "--mcp", "--bios", str(run.bios), "--files", str(Path(cue).parent)],
		stdin=subprocess.PIPE, stdout=subprocess.PIPE,
		stderr=subprocess.DEVNULL)
	count = [0]

	def call(method, params=None):
		count[0] += 1
		message = {"jsonrpc": "2.0", "id": count[0], "method": method}
		if params is not None:
			message["params"] = params
		process.stdin.write(json.dumps(message).encode("utf-8") + b"\n")
		process.stdin.flush()
		reply = json.loads(process.stdout.readline().decode("utf-8"))
		if reply.get("id") != count[0] or "error" in reply:
			raise RuntimeError("mcp %s: %s" % (method, json.dumps(reply)[:300]))
		return reply["result"]

	def tool(name, arguments):
		result = call("tools/call", {"name": name, "arguments": arguments})
		if result.get("isError"):
			raise RuntimeError("mcp %s: %s" % (name, json.dumps(result)[:300]))
		return result["content"][0]["text"]

	try:
		call("initialize", {"protocolVersion": "2025-06-18", "capabilities": {},
			"clientInfo": {"name": "crash.py", "version": "0.2.2"}})
		process.stdin.write(json.dumps({"jsonrpc": "2.0", "method": "notifications/initialized"}).encode("utf-8") + b"\n")
		tool("load", {"disc": str(cue)})
		tool("run", {"frames": frames})
		out = []
		for (address, length) in reads:
			data = bytearray()
			while len(data) < length:
				n = min(MCP_READ_MAX, length - len(data))
				data += bytes.fromhex(json.loads(tool("read_memory", {"address": "%08X" % (address + len(data)),
					"length": n}))["hex"])
			out.append(bytes(data))
		return out
	finally:
		process.stdin.close()
		process.wait(timeout=MCP_SECONDS)


def check_stack_room(run, build, name, glyphs, tools, config):
	"""#25: the stack a crash takes, from the paint main.c's CRASH_STACK_PAINT leaves below main: the lowest word
	written over, from the failing code's stack pointer (the report's sp, which the crash's registers are below), and
	it must fit in CRASH_STACK_ROOM. The figure is a bound: the registers' block is in it. Its controls: the crash
	is the plain disc's, the paint was reached and not used up, and Release's figure is the ~650 bytes the unwind
	rows gave in #368's round (docs/decisions.md)."""
	shown = Shown(run, build, name, build.parent, FRAMES)
	report = check_crash(name, shown, expected_of(STACK_DISCS[name]), glyphs, tools)
	if report is None or "sp" not in report.registers:
		return None
	symbols = nm(tools, shown.elf)
	places = [symbols["_crash_paint_top"], symbols["_crash_paint_bottom"]]
	words = memory_after(run, build / (name + ".cue"), FRAMES, [(a, 4) for a in places])
	top, bottom = (int.from_bytes(w, "big") for w in words)
	paint = memory_after(run, build / (name + ".cue"), FRAMES, [(bottom, top - bottom)])[0]
	lowest = next((bottom + i for i in range(0, len(paint), 4)
		if int.from_bytes(paint[i:i + 4], "big") != PAINT_WORD), None)
	sp = report.registers["sp"]
	if not check(lowest is not None and bottom < lowest < sp <= top, "%s (%s): the paint was reached and not used up"
		% (name, config), "paint %08X-%08X, lowest written %s, sp %08X" % (bottom, top,
		"%08X" % lowest if lowest is not None else "none", sp)):
		return None
	used = sp - lowest
	room = stack_room()
	check(used <= room, "%s (%s): the crash took %d bytes of stack below the failure's sp, within CRASH_STACK_ROOM's %d"
		% (name, config, used, room), "%d bytes" % used)
	return used


def check_clock_vector(shown):
	"""#25: what the boot ROM's clock change did to the master's vector table (clock_vector.c). Vector 11 must still
	be Janus's NMI entry after each change, or a slave's crash after a clock change would go to the ROM's handler.
	Its control: the program's own write of vector 11 is read back. The screen has the same text, for the console."""
	name = "crash_clock_vector"
	text = shown.sci["master"]
	print("\n".join("  " + line for line in text.rstrip("\n").split("\n")))
	m = re.search(r"^nmi entry ([0-9A-F]{8}), 11 is ([0-9A-F]{8})$", text, re.M)
	if not check(m is not None and m.group(1) == m.group(2), name + ": vector 11 is Janus's NMI entry before", "%r" % text[:120]):
		return
	entry = m.group(1)
	m = re.search(r"^control: 11 written ([0-9A-F]{8}), read ([0-9A-F]{8})$", text, re.M)
	check(m is not None and int(m.group(1), 16) == int(m.group(2), 16) == CLOCK_CONTROL,
		"control: %s: a write of vector 11 is read back" % name, "%r" % (m.group(0) if m else text[-120:]))
	for change in CLOCK_CHANGES:
		m = re.search(r"^%s: (\d+) changed, 11 is ([0-9A-F]{8})$" % change, text, re.M)
		check(m is not None and m.group(2) == entry, "%s: vector 11 is still Janus's NMI entry after the change to %s dots"
			% (name, change), "%r" % (m.group(0) if m else text[-120:]))


# ============================================================================
#   THE RUN
# ============================================================================
def run_make(run, folder, tools, base):
	"""#25: the make build's discs. crash/make/Makefile built each into its folder under --make, by hand, with
	Janus installed by make (sdk/janus/Makefile): the make build needs make and a POSIX shell, which this test doesn't.
	Each is put on a disc folder as the iso step would (build.post.iso-cue.mk) and must show crash_address's crash,
	its functions and lines checked as the CMake disc's are; the one without symbols must say it has none."""
	glyphs = font()
	for name in MAKE_DISCS:
		built = folder / name
		program = built / (MAKE_PROGRAM + ".bin")
		ip = built / "IP.BIN"
		if not (program.is_file() and ip.is_file()):
			check(False, name + ": the make build's output", "no %s or %s: build crash/make/Makefile with "
				"SH_BUILD_DIR=%s first" % (program, ip, built))
			continue
		disc = base / ("disc-" + name)	# Shown runs in <folder name>-<name>
		shutil.rmtree(disc, ignore_errors=True)
		disc.mkdir(parents=True)
		shutil.copyfile(ip, disc / "IP.BIN")
		shutil.copyfile(program, disc / "A.BIN")
		for text in DISC_TEXTS:
			(disc / text).write_text("empty\n")
		shown = Shown(run, folder, name, base, FRAMES, disc=disc, elf=built / (MAKE_PROGRAM + ".elf"))
		if name == MAKE_PROGRAM:
			check_crash(name, shown, expected_of("crash_address"), glyphs, tools)
		else:
			check_unnamed(name, shown, glyphs, "this program has no symbols", tools)


def has_symbols(sdk):
	"""Whether that sdk knows CRASH_SYMBOLS: one from before #25 doesn't."""
	return "CRASH_SYMBOLS" in (sdk / "cmake" / "saturn.cmake").read_text(encoding="utf-8")


def build_project(reference, base, jobs, config, sdk):
	"""A build of the project with the reference's toolchain and settings. Its folder and the toolchain's prefix,
	or None."""
	cache = reference / "CMakeCache.txt"
	if not cache.is_file():
		print("not found: %s" % cache)
		return None
	entries = read_cache(cache)
	for name in ("CMAKE_TOOLCHAIN_FILE", "CMAKE_GENERATOR", "CMAKE_OBJCOPY"):
		if not entries.get(name):
			print("FAIL: %s not in CMakeCache.txt" % name)
			return None
	cmake = os.environ.get("CMAKE") or entries.get("CMAKE_COMMAND") or "cmake"
	build = base / config.lower()
	configure = [cmake, "-S", str(PROJECT), "-B", str(build), "-G", entries["CMAKE_GENERATOR"],
		"--toolchain", str(sdk / "cmake" / "sh2eb-elf.cmake"), "-DCMAKE_BUILD_TYPE=" + config,
		"-DSATURN_SDK=" + sdk.as_posix(), "-DSATURN_BUILD_SAMPLES=OFF", "-DSATURN_BUILD_TESTS=OFF",
		"-DCRASH_OLD_SDK=" + ("OFF" if has_symbols(sdk) else "ON")]
	for name in ("CMAKE_MAKE_PROGRAM", "SATURN_HOST_TOOLS", "SATURN_TOOLCHAIN", "LIBYAUL_IP_DIR"):
		if entries.get(name):
			configure.append("-D%s=%s" % (name, entries[name]))
	# The reference tree's Janus, built once per tree (#622), and once per set of Janus options, as Debug's (#675).
	configure += buildtree.janus_args(entries["CMAKE_CACHEFILE_DIR"], configure)
	for cmd in (configure, [cmake, "--build", str(build)] + (["-j", str(jobs)] if jobs else [])):
		r = subprocess.run(cmd, capture_output=True, text=True)
		if r.returncode:
			print(buildlog.command_failure(cmd, r))
			return None
	print("built %s" % build.name)
	objcopy = Path(entries["CMAKE_OBJCOPY"])
	return build, objcopy.parent / objcopy.name.split("objcopy")[0]


def heap_past(build, base, name):
	"""#410: a copy of the disc name's image, its symbols' size HEAP_PAST_SIZE, in a folder of its own with the ELF
	beside it: the folder, which Shown takes as its build. The image holds the program's binary as it is, so its
	___crash_symbols word is the one place in it with the mark and the size satsym embed wrote."""
	cue = (build / (name + ".cue")).read_text(encoding="utf-8")
	files = re.findall(r'^\s*FILE\s+"([^"]+)"', cue, re.M)
	if len(files) != 1:
		raise RuntimeError("%s.cue: %d files, not 1" % (name, len(files)))
	image = bytearray((build / files[0]).read_bytes())
	size = (build / (name + ".bin")).stat().st_size
	words = [m.start() for m in re.finditer(re.escape(EMBED_MARK), bytes(image))
		if int.from_bytes(image[m.start() + 4:m.start() + 8], "big") not in (0, HEAP_PAST_SIZE)
		and int.from_bytes(image[m.start() + 4:m.start() + 8], "big") < size]
	if len(words) != 1:
		raise RuntimeError("%s: %d places with the symbols' mark and a size, not 1" % (name, len(words)))
	image[words[0] + 4:words[0] + 8] = HEAP_PAST_SIZE.to_bytes(4, "big")
	folder = base / "heap_past"
	shutil.rmtree(folder, ignore_errors=True)
	folder.mkdir(parents=True)
	(folder / files[0]).write_bytes(bytes(image))
	(folder / (name + ".cue")).write_text(cue, encoding="utf-8", newline="")
	shutil.copyfile(build / (name + ".elf"), folder / (name + ".elf"))
	return folder


def run_release(run, build, tools, base, only, old):
	glyphs = font()
	wanted = lambda name: (not only or name in only) and not (old and name in NEW_ONLY)
	show = lambda name, frames=FRAMES: Shown(run, build, name, base, frames)

	for name in PLAIN + JOBS:
		if wanted(name):
			expected = expected_of(name)
			shown = show(name)
			report = check_crash(name, shown, expected, glyphs, tools)
			if name == "crash_address" and report:
				off = Expected(expected.title, expected.cpu, [(f, s, n + 1) for (f, s, n) in expected.frames])
				problem = frames_problem(report, off, tools, shown.elf)
				check(problem is not None and "isn't" in problem, "control: the expectation a line off fails for its line",
					"%s" % problem)
				problem = picture_problem(shown, shown.sci["master"].replace("main", "niam"), glyphs)
				check(problem is not None and problem.startswith("dot "), "control: another text fails for its dots",
					"%s" % problem)
	for name in PLACES:
		if wanted("crash_place_" + name):
			check_place(name, show("crash_place_" + name), glyphs, tools)
	for name in SLOW:
		if wanted(name):
			check_slow(name, show(name, FRAMES_LONG))
	others = {
		"crash_registers": lambda s: check_registers(s, glyphs),
		"crash_nosymbols": lambda s: check_unnamed("crash_nosymbols", s, glyphs, "this program has no symbols", tools),
		"crash_default": lambda s: check_unnamed("crash_default", s, glyphs, "this program has no symbols", tools),
		"crash_overwrite": lambda s: check_unnamed("crash_overwrite", s, glyphs, "the symbols were overwritten", tools),
		# #410: the size written over before the crash, and a disc whose size puts the heap's start past its end, so
		# that malloc gives nothing: each shows its crash, and says why it has no names.
		"crash_oversize": lambda s: check_unnamed("crash_oversize", s, glyphs, "the symbols' size was overwritten", tools),
		"crash_heap": lambda s: check_unnamed("crash_heap", s, glyphs, "the symbols' size was overwritten", tools),
		"crash_nested": lambda s: check_nested(s, glyphs),
		"crash_slave_both": lambda s: check_both(s, glyphs),
		# #411: the slave's NMI with the master in its crash's entry, at its first instruction, before its call to C
		# and in an assert's; and the control, the master waiting in its own code.
		"crash_slave_entry": lambda s: check_both(s, glyphs, "crash_slave_entry", "CASE_ENTRY"),
		"crash_slave_entry_call": lambda s: check_both(s, glyphs, "crash_slave_entry_call", "CASE_ENTRY"),
		"crash_slave_entry_assert": lambda s: check_both(s, glyphs, "crash_slave_entry_assert", "CASE_ENTRY_ASSERT",
			assert_title("slave.c", "ENTRYASSERT", "value == (_zero + 1)"), "ENTRYASSERT"),
		"crash_slave_entry_out": lambda s: check_entry_out(s, glyphs, tools),
		"crash_slave_master": lambda s: check_master("crash_slave_master", s, glyphs),
		"crash_slave_clock_master": lambda s: check_master("crash_slave_clock_master", s, glyphs),
		"crash_slave_late": lambda s: check_master("crash_slave_late", s, glyphs),
		"crash_slave_stack": lambda s: check_stack(s, glyphs),
		"crash_slave_own_nmi_out": lambda s: check_quiet("crash_slave_own_nmi_out", s, [],
			"with its own NMI handler and no job to wait for, the slave's failure isn't shown"),
		"crash_slave_nmi": lambda s: check_quiet("crash_slave_nmi", s, ["NMIs the first handler took: 2"],
			"the NMIs that aren't a crash's go to the handler the vector had"),
	}
	assert sorted(others) == sorted(OTHERS)
	if wanted("crash_clock_vector"):
		check_clock_vector(show("crash_clock_vector", FRAMES))
	for name in STACK_DISCS:
		if wanted(name):
			check_stack_room(run, build, name, glyphs, tools, "Release")
	for name, judge in others.items():
		if wanted(name) and name == "crash_heap":
			judge(Shown(run, heap_past(build, base, name), name, base, FRAMES))
		elif wanted(name):
			judge(show(name, FRAMES_LONG if name in ("crash_slave_stack", "crash_slave_both") or name.startswith(
				"crash_slave_entry") else FRAMES))


def main():
	parser = argparse.ArgumentParser(description="The crash screen's test (#25, #368) on the native emulator.")
	parser.add_argument("reference", help="the reference build of the sdk (its CMakeCache.txt)")
	parser.add_argument("--keep", metavar="FOLDER", help="build and run in this folder and keep it")
	parser.add_argument("--jobs", type=int, metavar="N", help="cmake --build's -j")
	parser.add_argument("--only", nargs="+", metavar="NAME", help="the Release discs to run; none of the Debug's")
	parser.add_argument("--sdk", metavar="SDK", help="another tree's sdk to build the discs with, and no Debug build")
	parser.add_argument("--make", metavar="FOLDER", help="also run the make build's discs, built by crash/make/Makefile "
		"into FOLDER/crash_make and, with CRASH_SYMBOLS=0, FOLDER/crash_make_nosymbols")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()

	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print("crash.py: %s" % e)
		return 2
	print("emulator: %s" % run)
	if run.kind != "native":
		print("crash.py: the exceptions and --sci-out are the native emulator's (#72, #149)", file=sys.stderr)
		return 2

	base = Path(args.keep).resolve() if args.keep else Path(tempfile.mkdtemp(prefix="janus-crash-"))
	base.mkdir(parents=True, exist_ok=True)
	try:
		reference = Path(args.reference).resolve()
		sdk = Path(args.sdk).resolve() if args.sdk else HERE.parent
		built = build_project(reference, base, args.jobs, "Release", sdk)
		if built is None:
			return 1
		run_release(run, built[0], built[1], base, args.only, not has_symbols(sdk))
		if args.make:
			run_make(run, Path(args.make).resolve(), built[1], base)
		if not args.only and not args.sdk:
			# Debug has the symbols without being asked, and its own code (-Og). Not crash_null's: GCC looks for a
			# NULL dereference at -O2, and at -Og the program reads the BIOS's ROM and goes on.
			built = build_project(reference, base, args.jobs, "Debug", sdk)
			if built is None:
				return 1
			glyphs = font()
			for name in ("crash_default", "crash_undefined", "crash_assert", "crash_job_address_all"):
				shown = Shown(run, built[0], name, base, FRAMES)
				check_crash(name, shown, expected_of(name), glyphs, built[1])
			# #25: Debug's code (-Og) takes more stack than Release's.
			for name in STACK_DISCS:
				check_stack_room(run, built[0], name, glyphs, built[1], "Debug")
	except (RuntimeError, ValueError, OSError, KeyError) as e:
		print("FAIL: %s: %s" % (type(e).__name__, e))
		return 1
	finally:
		if not args.keep:
			shutil.rmtree(base, ignore_errors=True)

	if failures:
		print("crash: %d checks failed: %s" % (len(failures), "; ".join(failures)))
		return 1
	print("crash: every check passed, and every control failed its own")
	return 0


if __name__ == "__main__":
	sys.exit(main())
