#!/usr/bin/env python3
"""
Name:         perf_meter.py
Description:  The performance meter's test (issue #29): builds sdk/tests/perf_meter, runs its discs on the native
              emulator and compares what the meter says with what the emulator measured, and checks that showing
              and hiding it leaves the program's planes, sprites and colours as they were. The discs run in
              threads, each in its own folder with its own report, and print in their order (#612).
Version:      0.7.3
Created:      30-11-2026
Modified:     31-12-2026 (0.7.3: a change of part's tolerance is what the change costs, measured, #1261),
              26-12-2026 (0.7.2: the walks control without Janus's own heap, which #1025 took out),
              26-12-2026 (0.7.1: the sprite draw end's latency from its own handler, #1069),
              26-12-2026 (0.7.0: the VDP1's time with the change held for the commit, #1068),
              24-12-2026 (0.6.0: the walks of the heaps one page makes, #605),
              24-12-2026 (0.5.0: each wait has its own marks, and an interrupt at a wait's edge is measured, #555),
              16-12-2026 (0.4.1: frames counted from power on with the console drive's boot, #832),
              09-12-2026 (0.4.0: the discs in threads, --jobs, the run's standard per thread, #612; the tree's Janus, #622)
Author:       Sebastian Toyos

THE REFERENCE is the emulator's own cycles, never the FRT, which is what the meter reads:
- the master's parts: the program writes a mark (a write to T0C, perf_meter_test.h) on each side of what the meter
  tells apart, and --events prints each with the master's cycles. The marks of Janus's handlers are just outside
  them, and the copy of the meter's text is taken from its SCU DMA level 2 accesses, which --events prints too. The
  parts are added up here from the marks, as perf_meter.h defines them;
- the slave's load: --events has no slave cycles, so the slave sends a character before its load and another after
  it, and --sci-out gives the slave's cycles at each one's end. Both take as long, so the difference is the load;
- the VDP1: from the write of 01B to PTMR, or VBLANK-OUT's interrupt in the automatic mode, to the sprite draw end
  interrupt, which the native raises when its list's time is up (#387). A drawing with no such interrupt was cut.
  //? The native charges a list no time until the console's figures are in (vdp1.h, #428): its interrupt comes at the
  //? start, and only the endless CUT list goes without one;
- the memory: the heaps' blocks, walked here in the work RAM --trace dumps, and VDP1 VRAM's regions, worked out from
  perf_meter_test.h. VDP2 VRAM and colour RAM (#388): what perf_meter_test.h says dbgio, the bit map's plane and the
  program take, each size from its own definition there. Sound RAM: the program fills it after the driver, so it
  is known and nothing is free; before the driver it isn't known, which the stale control reads. The cartridge
  (#388): the figures disc runs with the RAM cartridge --cart names in the slot (the native's machine.h
  CART_OPTIONS), and its heap's blocks are walked in the cartridge's DRAM --dump writes (cart-dram.bin), as the
  work RAM's are; the program's one block is TEST_CART's bytes. With --cart none there is none, and it isn't shown.
  //? The cartridge is the native's (cart.cpp, Yabause's and Mednafen's maps), measured on no console yet.

THE TOLERANCES, set from the FRT and the cost of reading it before any result was looked at. An interval's two ends
are each a tick (8 cycles) wide. The meter reads its count once for each change of part, between its own lines and
the program's marks. Each change can move that edge by the read and as much again. The read (C) is measured in the
same run, from its own pair of marks. So is a change of part (D, half of perf_meter_wait_begin and _end): it can't
move its edge by more than all it does. It was taken as 2C until #1261, 98 cycles where it costs 114, and the waits with
most changes were a few cycles inside it or out of it as the read took 50 or 49. So:
- a part: 16 cycles + D for each change: those of the frame's marks and UNMARKED_CHANGES more, which have none:
  two each in vdp1_sync_render's wait, the sprite draw end handler and the copy of the text;
- an interrupt with no mark (the list's DMA end, the sprite draw end) taken within 2C of a wait's mark, at its edge:
  the meter may have it on one side and the reference on the other. What it took, measured by the frame's own events
  (from the interrupt to the BIOS giving the SCU's mask back at its exit), is added to the work's and the wait's
  tolerance in that frame, and only in it (#555). //? The FRT's overflow interrupt isn't the SCU's and writes no
  mask: what it takes isn't measured, and a frame with it at an edge has no more tolerance. Nor is one taken inside
  vdp1_sync_render's own wait seen, some 140 cycles with no marks of the program's: none has been;
- the frame: 16 + 2 x 2C, as it has two edges;
- the slave: the same;
- the VDP1: 16 + 2 x 2C, plus the interrupt's own latency where an interrupt gives the edge (from the instant in
  the reference to the first mark in its own handler). The sprite draw end's mark is in the program's handler, which
  the meter's calls once it has read the count, so the latency holds the meter's read. Until #1069 it was the next V
  blank's mark, up to a field away, and a wrong time of a short list passed.
A read of FRC across a carry of its lower byte is 256 ticks low where the FRT has no TEMP register, or where an
interrupt reads FRC between the two bytes (#313, #837): the program looks for such reads (TEST_TORN_READS), and one
is a failure (#853).
The microseconds on the screen are exact: they are the recorded ticks', by the SMPC manual's clock (ST-169-R1 p. 3).

THE COMMIT (#1068). perf_meter_times_commit is the figures disc with VDP1_SYNC_CHANGE_COMMIT, which puts Janus's
handler in the sprite draw end's vector, over the meter's. Only the VDP1's times are compared: that handler's own work
has no mark, so the parts of the master have no reference there. Before the fix every frame with a drawing was unknown.

THE WALKS (#605). perf_meter_walks counts, in a copy of Janus's tlsf.c, how often one page of the meter walks each heap:
the three the page shows once each, and Janus's own never. It needs the cartridge, so it takes ram-1m if --cart is none.

THE CONTROLS. Each has to fail, and for its own reason, the lines CONTROLS names:
- stale: the load changes and the meter doesn't see it. The program keeps the first frame's times, and reads the
  memory before it takes any;
- wrong_counter: the library reads the FRT's FRC alone, 16 bits with no wraps. Every frame over 65536 ticks is a
  whole number of them short;
- colours: hiding the text doesn't give the program its 16 colours back;
- shown: the last dump is taken with the text still shown, as A isn't pressed again;
- vdp1_off: the program adds 4,000 cycles to each of the VDP1's times (#1069);
- walks: each memory row walks every heap, as before #605. Janus has none of its own to walk since #1025.

    py sdk/tests/perf_meter.py <repository's build of the sdk> [--control NAME] [--keep FOLDER] [--build-only]
        [--cart ram-1m|ram-4m|none] [--jobs N] [--emulator native|PATH] [--config INI] [--bios us|eur|jp|PATH]
        [--bios-dir DIR]

The sdk, the toolchain and the other settings come from the reference's CMakeCache.txt, as in frt_perf.py. It needs
the native emulator: htmlsaturn has no --sci-out. --build-only stops after the discs, the console's among them.
"""

import argparse
import ast
import json
import os
import re
import shutil
import statistics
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
from frt_perf import read_cache

PROJECT = "perf_meter"

# times.c reaches main() near frame 855, and ends before 900.
FRAMES = 1280
DUMP_FRAME = FRAMES - 1
# Where --events starts, by the TV standard (#29): the program's first mark comes at about the same time on both, 11.4
# and 11.6 s of master cycles on the native with the ODE (frame ~680 at 60 fields, ~582 at 50), and the console's drive
# adds about 2.9 s to both (#832): ~855 and ~727. A window of one start would miss PAL's first frames, so each starts
# before its own first mark: NTSC's 820, PAL's 680 (the 180 frames the tests moved by are 150 at 50 fields).
# The standard is the BIOS's: the EUR file is PAL, the others NTSC; the run's own region line is checked against it
# (the native's "detected region").
EVENTS_FROM = {False: 820, True: 680}
EVENTS_TO = 1180
REGION_RE = re.compile(r"detected region = \w+ \(esPal=(true|false)\)")

# A tick of the FRT at phi/8, in cycles, and the two ends of an interval.
TICK = 8
EDGES = 2 * TICK
# FRC is 16 bits (SH7604 hardware manual 11.2.1, p. 298).
FRC_WRAP = 0x10000
# How near a whole number of wraps a missing total is: 1/8 of one, far over any tolerance of a frame's.
WRAP_EDGE = FRC_WRAP // 8
# What a change of part can move its edge by, in reads of the count.
READS_A_CHANGE = 2
# Changes of part with no mark, two each: vdp1_sync_render's wait, the sprite draw end handler and the copy of the text.
# Until #555 the two calls of each of the program's two waits had none between them, four more: an interrupt there was
# the reference's wait and the meter's work, 480 cycles that no change's tolerance is for.
UNMARKED_CHANGES = 6

# The clock at 320 dots, the mode the discs set, NTSC's and PAL's (ST-169-R1 p. 3, table 1.1; cpu/frt.h's
# CPU_CLOCK_NTSC_320_HZ and CPU_CLOCK_PAL_320_HZ): the meter turns ticks into microseconds by the console's own.
CLOCK_HZ = {False: 26874100, True: 26687500}


class _Standard(threading.local):
	"""The run's standard: pal is True for PAL. Set by run_times from the BIOS and checked against the run, and read
	by us() in the same disc's checks. Per thread, as the discs run in threads (#612)."""
	pal = False


_standard = _Standard()

# The addresses --events prints (27 bits): T0C, DMA level 2's registers and DSTA (SCU map.h), and PTMR.
T0C = 0x05FE0090
DMA2_FIRST, DMA2_LAST = 0x05FE0040, 0x05FE005F
DSTA = 0x05FE007C
# The SCU's interrupt mask: the BIOS writes it as it takes one of the SCU's interrupts and gives it back at its exit.
IMS = 0x05FE00A0
PTMR = 0x05D00004
PTMR_PLOT, PTMR_AUTO = 1, 2
# The SCU's vectors (the SCU manual's Table 2.1).
VBLANK_IN, VBLANK_OUT, SPRITE_END = 0x40, 0x41, 0x4D
SCU_VECTORS = range(0x40, 0x60)

# perf_meter_mark_t and the character each shows (perf_meter.h).
UNKNOWN, NONE, EXACT, AT_MOST, AT_LEAST = range(5)
MARK_NAMES = ["unknown", "none", "exact", "at most", "at least"]
MARK_CHARS = {EXACT: "", AT_MOST: "<", AT_LEAST: ">"}
TIMES = ["total", "work", "sync", "wait", "meter", "slave", "vdp1"]
ZONES = ["WRAM-H", "WRAM-L", "VDP1", "VDP2", "COLOUR", "SOUND", "CART"]
ZONE_SIZES = [0x100000, 0x100000, 0x80000, 0x80000, 0x1000, 0x80000]
# The RAM cartridges --cart can put in the slot, by their bytes: dram_cart_size_get's for the two IDs Janus knows
# (dram-cart.c), which are the sizes of the native's buffers (cart.cpp's CART_SPECS). //? No manual Sebas allows gives
# them; the 8 Mbit and the 32 Mbit cartridge are named by their chips.
CART_SIZES = {"ram-1m": 0x100000, "ram-4m": 0x400000, "none": 0}
# TLSF rounds a block up to 4 bytes on a 32-bit CPU (kernel/mm/tlsf.c, ALIGN_SIZE).
TLSF_ALIGN = 4

# TLSF's layout on a 32-bit CPU (kernel/mm/tlsf.c): the pool is after the control block, which is the null block (16
# bytes), the first level's bitmap, the second level's 24 and 24 x 32 list heads. A block's size word holds two
# flags, the free one in bit 0, and its bytes follow it. The last block's size is 0.
TLSF_FIRST_LEVELS = 24
TLSF_CONTROL = 16 + 4 + 4 * TLSF_FIRST_LEVELS + 4 * TLSF_FIRST_LEVELS * 32
TLSF_FREE = 1
TLSF_FLAGS = 3
HWRAM = 0x06000000
# Where satsym embed writes the symbols' size: the symbol, and the bytes of its mark before the size (crash.c).
CRASH_SYMBOLS = "___crash_symbols"
SYMBOLS_MARK = 4

# VDP1 VRAM (vdp1/vram.h, liblayer2d/sprite_vram.h): a table of 32 bytes is Janus's own, and the regions' entries.
VDP1_TABLE = 32
VDP1_GOURAUD = 8
VDP1_CLUT = 32
VDP1_CHAR_BLOCK = 32

# The control's loop and how near its cost has to be: 8 cycles an iteration less 1 (frt_perf_test.h), and the call.
LOOP_CYCLES = 8
LOOP_TOLERANCE = 0.01

# The walks of one page by heap, in mm_stats_type_t's order (mm/mm_stats.h): Janus's own isn't on the page. walks.c shows
# one page and is done well before this frame.
WALKS = [("Janus's own heap", 0), ("the program's heap", 1), ("low work RAM's heap", 1), ("the cartridge's heap", 1)]
WALKS_FRAME = 1000

# screen.c's dumps, by the frames they are taken at, and the presses of A between them.
SCREEN_BEFORE, SCREEN_SHOWN, SCREEN_AFTER = 1180, 1300, 1420
SCREEN_PRESSES = (1190, 1310)
PRESS_FRAMES = 10
# The pad's active-low first byte: A is bit 2 (ST-169-R1 table 3.10).
PAD_RELEASED = 0xFF
PAD_A = 0xFB
# What the meter writes while shown (perf_meter.h): its page, of the 16 KB dbgio has (kernel/dbgio/devices/vdp2.c),
# the half of it dbgio keeps, and colour RAM's 16 colours; and the bit of BGON (ST-058-R2 p. 49).
PAGE_BYTES = range(0x7E000, 0x7F000)
COLOUR_BYTES = range(0xFE0, 0x1000)
BGON = 0x20
BGON_N3ON = 0x0008

# The figures disc with the change held for the commit: only its VDP1's times are compared.
COMMIT_DISC = "perf_meter_times_commit"

# Each control: its disc, and what its FAIL lines have to say, every one of them.
CONTROLS = {
	"stale": ("perf_meter_times_stale", [
		r"FAIL load light to heavier: the master's work changed by \d+ cycles, and the meter's by 0$",
		r"FAIL load light_marked to heavier: the slave's load changed by \d+ cycles, and the meter's by 0$",
		r"FAIL memory WRAM-H: the meter's free is \d+, the heap's blocks \d+$",
		r"FAIL memory VDP1: the meter's free is \d+ \(not known\), the program's own \d+$",
		r"FAIL memory VDP2: the meter's free is \d+, dbgio's, the bit map and the program's own \d+$",
		r"FAIL memory COLOUR: the meter's free is \d+, dbgio's, the palette and the program's own \d+$",
		r"FAIL memory SOUND: the meter's free is \d+ \(not known\), the driver and the samples 0$",
		r"FAIL memory CART: the meter shows none, and the slot has a cartridge of \d+ bytes$"]),
	# Each list that ends, the two short ones among them, and by its time: a field's 448,000 cycles in the tolerance would
	# have six digits.
	"vdp1_off": ("perf_meter_times_vdp1_off", [
		r"FAIL vdp1 " + step + r": frame \d+: meter \d+, emulator \d+, tolerance \d{1,4};" for step in
		("light", "many", "end_only", "automatic")]),
	"wrong_counter": ("perf_meter_times_wrong_counter", [
		r"FAIL counter: (\d+) of \1 frames over 65536 ticks are short by whole wraps of FRC$"]),
	"colours": ("perf_meter_screen_colours", [
		r"FAIL screen: hidden again, colour RAM: \d+ bytes differ, from FE0H to FFFH$",
		r"FAIL screen: hidden again, the frame: \d+ dots differ$"]),
	"shown": ("perf_meter_screen", [
		r"FAIL screen: hidden again, the VDP2's registers: \d+ bytes differ, from 21H to 21H$",
		r"FAIL screen: hidden again, colour RAM: \d+ bytes differ, from FE0H to FFFH$"]),
	# Janus's own heap isn't among them: there is none since #1025, so a walk of every heap finds nothing there.
	"walks": ("perf_meter_walks_all", [
		r"FAIL walks: a page walks the program's heap 3 times, not 1$",
		r"FAIL walks: a page walks low work RAM's heap 3 times, not 1$",
		r"FAIL walks: a page walks the cartridge's heap 3 times, not 1$"]),
}


class Report:
	"""The lines printed, and the FAIL ones."""

	def __init__(self):
		self.fails = []

	def ok(self, text):
		print("ok   " + text)

	def fail(self, text):
		line = "FAIL " + text
		self.fails.append(line)
		print(line)

	def check(self, good, text, bad=None):
		if good:
			self.ok(text)
		else:
			self.fail(bad or text)


# ============================================================================
#   THE HEADER AND THE BUILD
# ============================================================================
def number(node, names):
	"""A define's value from its parsed expression: integers, the defines before it, +, -, * and a / that divides
	exactly (TEST_BITMAP_BYTES, #388). KeyError or ValueError for anything else, which isn't a number."""
	if isinstance(node, ast.Constant) and isinstance(node.value, int):
		return node.value
	if isinstance(node, ast.Name):
		return names[node.id]
	if isinstance(node, ast.BinOp) and isinstance(node.op, (ast.Add, ast.Sub, ast.Mult, ast.Div)):
		left, right = number(node.left, names), number(node.right, names)
		if isinstance(node.op, ast.Div):
			if right == 0 or left % right:
				raise ValueError(ast.dump(node))
			return left // right
		return {ast.Add: left + right, ast.Sub: left - right, ast.Mult: left * right}[type(node.op)]
	raise ValueError(ast.dump(node))


def read_header(path):
	"""perf_meter_test.h's numbers by name, and its steps as dicts."""
	text = path.read_text(encoding="utf-8")
	names = {}
	for name, value in re.findall(r"^#define\s+(TEST_\w+)\s+([^\n]+)", text, re.M):
		value = re.sub(r"(?<=[0-9A-Fa-f])UL\b", "", value.split("//")[0].split("/*")[0]).strip()
		try:
			names[name] = number(ast.parse(value, mode="eval").body, names)
		except (KeyError, SyntaxError, ValueError):
			pass
	fields = ["name", "interval", "list", "before", "after", "slave", "iterations", "shown", "frames"]
	steps = []
	for args in re.findall(r"^\tSTEP\(([^)]*)\)", text, re.M):
		step = dict(zip(fields, [a.strip() for a in args.split(",")]))
		for field in ("interval", "before", "after", "iterations", "shown", "frames"):
			step[field] = int(step[field])
		steps.append(step)
	return names, steps


def build(args, base):
	"""Configures and builds the project as the reference was; returns its build folder, or None."""
	cache = Path(args.build).resolve() / "CMakeCache.txt"
	if not cache.is_file():
		print(f"not found: {cache}")
		return None, None
	entries = read_cache(cache)
	for name in ("CMAKE_HOME_DIRECTORY", "CMAKE_TOOLCHAIN_FILE", "CMAKE_GENERATOR"):
		if not entries.get(name):
			print(f"FAIL: {name} not in CMakeCache.txt")
			return None, None
	sdk = Path(entries["CMAKE_HOME_DIRECTORY"])
	cmake = os.environ.get("CMAKE") or entries.get("CMAKE_COMMAND") or "cmake"
	out = base / "build"
	configure = [cmake, "-S", str(sdk / "tests" / PROJECT), "-B", str(out), "-G", entries["CMAKE_GENERATOR"],
		"--toolchain", entries["CMAKE_TOOLCHAIN_FILE"], f"-DSATURN_SDK={sdk.as_posix()}",
		"-DSATURN_BUILD_SAMPLES=OFF", "-DSATURN_BUILD_TESTS=OFF"]
	for name in ("CMAKE_MAKE_PROGRAM", "CMAKE_BUILD_TYPE", "SATURN_HOST_TOOLS", "SATURN_TOOLCHAIN", "LIBYAUL_IP_DIR"):
		if entries.get(name):
			configure.append(f"-D{name}={entries[name]}")
	# The reference tree's Janus, built once per tree, unless these options change it (#622).
	configure += buildtree.janus_args(entries["CMAKE_CACHEFILE_DIR"], configure)
	for cmd in (configure, [cmake, "--build", str(out), "-j", "2"]):
		r = subprocess.run(cmd, capture_output=True, text=True)
		if r.returncode:
			print(buildlog.command_failure(cmd, r))
			return None, None
	return out, entries


# ============================================================================
#   THE EMULATOR'S SIDE
# ============================================================================
def run_times(run, cue, out, cart):
	"""Runs a figures disc, with that cartridge in the slot. The events that count, in order: (mc, kind, value),
	kind one of "frame" (the frame's end), "irq", "mark", "ims", "ptmr" and "dma2". --events prints every register access,
	some hundred megabytes, so it is read as it comes."""
	out.mkdir(parents=True, exist_ok=True)
	pal = _standard.pal = Path(run.bios).name == framecheck.BIOS_FILES["eur"]
	cmd = [str(run.path), str(cue), str(FRAMES), run.bios, "--trace", str(DUMP_FRAME),
		f"--events={EVENTS_FROM[pal]}-{EVENTS_TO}", "--png", str(out / "frame.png"), "--dump", str(out / "dump"),
		"--sci-out", str(out / "sci.txt"), "--cart", cart]
	events = []
	access = re.compile(r"ev ([rw])\d a=([0-9a-f]+) v=([0-9a-f]+) .*mc=(\d+)")
	irq = re.compile(r"ev irq l=\d+ v=([0-9a-f]+) .*mc=(\d+)")
	with open(out / "stderr.txt", "w", encoding="utf-8") as err:
		proc = subprocess.Popen(cmd, stdout=subprocess.PIPE, stderr=err, text=True, cwd=out)
		for line in proc.stdout:
			if line.startswith("f="):
				m = re.match(r"f=(\d+) .*?mc=(\d+)", line)
				events.append((int(m.group(2)), "frame", int(m.group(1))))
			elif line.startswith("ev irq"):
				m = irq.match(line)
				events.append((int(m.group(2)), "irq", int(m.group(1), 16)))
			elif "a=05fe" in line or "a=05d00004" in line:
				m = access.match(line)
				address, value, mc = int(m.group(2), 16), int(m.group(3), 16), int(m.group(4))
				if address == T0C and m.group(1) == "w":
					events.append((mc, "mark", value))
				elif address == IMS and m.group(1) == "w":
					events.append((mc, "ims", value))
				elif address == PTMR and m.group(1) == "w":
					events.append((mc, "ptmr", value))
				elif DMA2_FIRST <= address <= DMA2_LAST or address == DSTA:
					events.append((mc, "dma2", address))
		code = proc.wait()
	if code != 0:
		raise RuntimeError(f"the emulator exited {code}: see {out / 'stderr.txt'}")
	region = REGION_RE.search((out / "stderr.txt").read_text(encoding="utf-8", errors="replace"))
	if region is None or (region.group(1) == "true") != pal:
		raise RuntimeError(f"the run's region is {region.group(0) if region else 'not printed'}, and the BIOS "
			f"{Path(run.bios).name} was taken for {'PAL' if pal else 'NTSC'}: see {out / 'stderr.txt'}")
	return events


class Reference:
	"""What the emulator measured, from its events: each frame's parts, the drawings and the calls' costs."""

	def __init__(self, names, events):
		self.n = names
		self.kinds = {names["TEST_MARK_" + k]: k for k in
			("WAIT_IN", "WAIT_OUT", "UPDATE_IN", "UPDATE_OUT", "IRQ_IN", "IRQ_OUT", "COST")}
		self.draw_end = (names["TEST_MARK_DRAW_END"] << names["TEST_MARK_SHIFT"]) | names["TEST_DRAW_END_NUMBER"]
		self.costs = self._costs(events)
		self.edges = self._edges(events)
		# Only _edges reads the SCU's mask, and only _drawings the draw end's mark, which is on no change of part: the
		# rest looks at what follows an interrupt or a mark.
		events = [e for e in events if e[1] != "ims"]
		self.drawings = self._drawings(events)
		events = [e for e in events if e[1:] != ("mark", self.draw_end)]
		first = next(i for i, e in enumerate(events) if e[1] == "mark" and self.kind(e) == "UPDATE_IN")
		self.all = events
		self.frames = self._frames(events[first:])
		self.entry_without = self._entry(events[:first])
		self.entry_with = self._entry(events[first:])

	def kind(self, event):
		return self.kinds.get(event[2] >> self.n["TEST_MARK_SHIFT"])

	def number(self, event):
		return event[2] & ((1 << self.n["TEST_MARK_SHIFT"]) - 1)

	@staticmethod
	def _copy_end(events, i):
		"""After Janus's VBLANK-IN handler (the IRQ_OUT at i), the end of the copy of the meter's text, if it
		made one: its accesses to DMA level 2, up to the next mark or interrupt."""
		end, wrote = None, False
		for mc, kind, value in events[i + 1:i + 400]:
			if kind != "dma2":
				break
			wrote = wrote or value != DSTA
			end = mc
		return end if wrote else None

	def _edges(self, events):
		"""The interrupts with no mark taken at a wait's edge, within a change's 2C of its mark: (when, what it took)."""
		near = READS_A_CHANGE * self.costs[self.n["TEST_COST_COUNT_GET"]]
		found, wait_in, irq = [], None, None
		# An interrupt that has ended and whose mark may still come: its end and what it took.
		ended = None
		for mc, kind, value in events:
			if kind == "irq":
				# One inside another is in the first one's time.
				if irq is None and value in SCU_VECTORS and value not in (VBLANK_IN, VBLANK_OUT):
					irq = [mc, 0]
			elif kind == "ims" and irq is not None:
				irq[1] += 1
				if irq[1] == 2:
					start, took = irq[0], mc - irq[0]
					ended = (mc, took)
					if wait_in is not None and start - wait_in <= near:
						found.append((start, took))
						ended = None
					irq = None
			elif kind == "mark":
				name = self.kind((mc, kind, value))
				if name == "WAIT_OUT" and ended is not None and mc - ended[0] <= near:
					found.append((ended[0], ended[1]))
				if name in ("WAIT_IN", "WAIT_OUT"):
					wait_in, ended = mc if name == "WAIT_IN" else None, None
		return found

	def _frames(self, events):
		frames = []
		frame = None
		part, depth, last, vector = "work", 0, None, None
		for i, event in enumerate(events):
			mc, kind, value = event
			if kind == "irq":
				if value in (VBLANK_IN, VBLANK_OUT):
					vector = value
					if value == VBLANK_IN and frame is not None:
						frame["fields"] += 1
				continue
			if kind != "mark":
				continue
			name = self.kind(event)
			if name == "COST":
				break
			if frame is not None:
				frame["sync" if depth else part] += mc - last
				frame["marks"] += 1
			last = mc
			if name == "IRQ_IN":
				depth += 1
			elif name == "IRQ_OUT":
				depth -= 1
				end = self._copy_end(events, i) if depth == 0 and vector == VBLANK_IN else None
				if end is not None and frame is not None:
					frame["meter"] += end - mc
					frame["copy"] = end - mc
					last = end
			elif name == "WAIT_IN":
				part = "wait"
			elif name == "UPDATE_IN":
				part = "meter"
				if frame is not None:
					frame["end"] = mc
					frame["total"] = mc - frame["start"]
					frame["edge"] = sum(took for at, took in self.edges if frame["start"] < at <= mc)
					frames.append(frame)
				frame = {"start": mc, "number": self.number(event), "fields": 0, "marks": 0, "copy": None,
					"work": 0, "sync": 0, "wait": 0, "meter": 0}
			else:
				part = "work"
		return frames

	def _drawings(self, events):
		"""The VDP1's drawings: dicts with start, end, seen (when the program could know of the end), how ("drawn"
		or "cut") and the interrupts' latency in the two edges."""
		drawings = []
		automatic, start, start_latency = False, None, 0
		irq_in = None

		# To the first mark in the interrupt's own handler: each has its own (#1069).
		def latency(i, mc, own):
			for e in events[i:i + 400]:
				if e[1] == "mark" and own(e):
					return e[0] - mc
			return 0

		blank = lambda e: self.kind(e) == "IRQ_IN"
		draw_end = lambda e: e[2] == self.draw_end

		for i, (mc, kind, value) in enumerate(events):
			if kind == "ptmr":
				if value & PTMR_PLOT:
					automatic, start, start_latency = False, mc, 0
				elif value & PTMR_AUTO:
					automatic = True
				else:
					# Janus stops what hasn't ended at the VBLANK-IN where it asks for the change.
					if start is not None and irq_in is not None:
						drawings.append({"start": start, "end": irq_in[0], "seen": mc, "how": "cut",
							"latency": irq_in[1]})
					automatic, start = False, None
			elif kind == "irq" and value == VBLANK_IN:
				irq_in = (mc, latency(i, mc, blank))
			elif kind == "irq" and value == VBLANK_OUT and automatic:
				start, start_latency = mc, latency(i, mc, blank)
			elif kind == "irq" and value == SPRITE_END and start is not None:
				# The native draws on its clock since #387: the drawing ends at its sprite draw end interrupt.
				drawings.append({"start": start, "end": mc, "seen": mc, "how": "drawn",
					"latency": start_latency + latency(i, mc, draw_end)})
				start = None
		return drawings

	def _entry(self, events):
		"""The least cycles from VBLANK-IN's interrupt to the first mark, in Janus's handler."""
		least = None
		for (mc, kind, value), after in zip(events, events[1:]):
			if kind == "irq" and value == VBLANK_IN and after[1] == "mark" and self.kind(after) == "IRQ_IN":
				least = min(least or 1 << 60, after[0] - mc)
		return least

	def _costs(self, events):
		costs, start = {}, None
		for event in events:
			if event[1] != "mark" or self.kind(event) != "COST":
				continue
			number = self.number(event)
			if number < self.n["TEST_COST_END"]:
				start = event[0]
			else:
				cost = number - self.n["TEST_COST_END"]
				costs[cost] = min(costs.get(cost, 1 << 60), event[0] - start)
		empty = costs.get(self.n["TEST_COST_EMPTY"], 0)
		return {k: v - empty for k, v in costs.items()}


def slave_loads(path):
	"""The slave's loads in its own cycles, from --sci-out, in order, and the cost of its two calls."""
	loads, begin, costs = [], None, []
	for line in path.read_text(encoding="utf-8").splitlines():
		_, cpu, cycle, byte = line.split()
		if cpu != "slave":
			continue
		if byte == "62":
			begin = int(cycle)
		elif byte == "65" and begin is not None:
			loads.append(int(cycle) - begin)
			begin = None
		elif byte == "63":
			costs.append(int(cycle))
	# The last three characters: the calls' cost is what the second space has over the first.
	cost = costs[-1] - 2 * costs[-2] + costs[-3] if len(costs) == 6 else None
	return loads, cost


def heap_blocks(memory, pool):
	"""The TLSF pool at an offset of a memory dump: its free bytes, and the sizes of its used blocks."""
	free, used, at = 0, [], pool
	while True:
		word = int.from_bytes(memory[at:at + 4], "big")
		size = word & ~TLSF_FLAGS
		if size == 0:
			return free, used
		if word & TLSF_FREE:
			free += size
		else:
			used.append(size)
		at += 4 + size


def heap_free(memory, pool):
	"""The free bytes of the TLSF pool at an offset of a memory dump."""
	return heap_blocks(memory, pool)[0]


def symbol(entries, elf, name):
	out = subprocess.run([entries["CMAKE_NM"], str(elf)], capture_output=True, text=True, check=True).stdout
	m = re.search(r"^([0-9a-f]+) \w " + re.escape(name) + "$", out, re.M)
	if m is None:
		raise RuntimeError(f"{elf}: no symbol {name}")
	return int(m.group(1), 16)


# ============================================================================
#   THE FIGURES
# ============================================================================
def read_record(names, vram):
	def word(i):
		at = names["TEST_RECORD_OFFSET"] + 4 * i
		return int.from_bytes(vram[at:at + 4], "big")

	if word(names["TEST_W_DONE"]) != names["TEST_DONE"]:
		raise RuntimeError("the program never wrote its record")
	torn = word(names["TEST_W_TORN"])
	zones = []
	for z in range(names["TEST_ZONES"]):
		size, used, free, flags = (word(names["TEST_W_ZONES"] + names["TEST_ZONE_WORDS"] * z + k) for k in range(4))
		zones.append({"size": size, "used": used, "free": free, "present": flags & 2 != 0, "known": flags & 1 != 0})
	frames = []
	for f in range(word(names["TEST_W_FRAMES"])):
		at = names["TEST_W_TIMES"] + names["TEST_FRAME_WORDS"] * f
		frame = {}
		for t, name in enumerate(TIMES):
			info = word(at + 2 * t + 1)
			frame[name] = {"ticks": word(at + 2 * t), "mark": info >> 8, "div": info & 0xFF}
		frame["fields"] = word(at + 2 * len(TIMES))
		frames.append(frame)
	return zones, frames, torn


def cycles(time):
	return time["ticks"] * (TICK << (2 * time["div"]))


def us(time):
	clock = CLOCK_HZ[_standard.pal]
	return (cycles(time) * 1000000 * 2 + clock) // (2 * clock)


def check_counter(report, reference, frames):
	"""Whether the totals are short by whole wraps of FRC, which only a counter without them gives."""
	long, short = 0, 0
	for ref, frame in zip(reference.frames, frames):
		expected = ref["total"] // TICK
		if expected <= FRC_WRAP:
			continue
		long += 1
		# The meter's ticks are 32 bits: a count that goes back gives almost 2^32.
		missing = (expected - frame["total"]["ticks"] + (1 << 31)) % (1 << 32) - (1 << 31)
		wraps = round(missing / FRC_WRAP)
		short += wraps >= 1 and abs(missing - wraps * FRC_WRAP) <= WRAP_EDGE
	report.check(short == 0 and long != 0, f"counter: {long} frames over 65536 ticks, none short by a wrap of FRC",
		f"counter: {short} of {long} frames over 65536 ticks are short by whole wraps of FRC")


def part_tolerance(names, reference, frame):
	"""What a part of the frame may be off by: its two edges, and for each change of part what one costs."""
	change = -(-reference.costs[names["TEST_COST_WAIT_PAIR"]] // 2)
	return EDGES + (reference.frames[frame]["marks"] + UNMARKED_CHANGES) * change


def check_parts(report, names, steps, reference, frames, read):
	"""Every compared frame's total and parts, a line a step with its worst error."""
	at = 0
	for step in steps:
		compared = range(at + names["TEST_SKIP"], at + step["frames"])
		at += step["frames"]
		texts, bad, worst = [], [], {}
		for f in compared:
			ref = reference.frames[f]
			for part in TIMES[:5]:
				time = frames[f][part]
				tolerance = EDGES + 2 * READS_A_CHANGE * read if part == "total" else part_tolerance(names, reference, f)
				if part in ("work", "wait"):
					tolerance += ref["edge"]
				error = cycles(time) - ref[part]
				if time["mark"] != EXACT:
					bad.append(f"frame {f}'s {part} is {MARK_NAMES[time['mark']]}")
				elif abs(error) > tolerance:
					bad.append(f"frame {f}'s {part}: meter {cycles(time)}, emulator {ref[part]}, tolerance {tolerance}")
				if abs(error) > worst.get(part, (-1,))[0]:
					worst[part] = (abs(error), cycles(time), ref[part], tolerance)
		for part, (_, meter, emulator, tolerance) in worst.items():
			texts.append(f"{part} {meter}/{emulator} (+-{tolerance})")
		for f in compared:
			if frames[f]["fields"] != reference.frames[f]["fields"]:
				bad.append(f"frame {f}'s fields: meter {frames[f]['fields']}, emulator {reference.frames[f]['fields']}")
			parts = sum(frames[f][p]["ticks"] for p in TIMES[1:5])
			if parts != frames[f]["total"]["ticks"]:
				bad.append(f"frame {f}'s parts add up to {parts} ticks, not {frames[f]['total']['ticks']}")
		if bad:
			report.fail(f"master {step['name']}: " + "; ".join(bad[:4]) + (f"; {len(bad) - 4} more" if len(bad) > 4 else ""))
		else:
			report.ok(f"master {step['name']}, {reference.frames[compared[0]]['fields']} fields, the worst of "
				f"{len(compared)} frames, meter/emulator in cycles: " + ", ".join(texts)
				+ ("; interrupts at a wait's edge, cycles by frame: "
				+ ", ".join(f"{f}: {reference.frames[f]['edge']}" for f in compared if reference.frames[f]["edge"])
				if any(reference.frames[f]["edge"] for f in compared) else ""))


def jobs_unknown(names, steps, frames):
	"""#390: the frames of a JOB step that the comparison skips are known too, all but the first one after a
	cpu_jobs_init (times.c's _step_run: a JOB step after one of another kind), whose jobs ran with the counters off
	and that the meter can't know. What isn't as it must be."""
	problems, at, previous = [], 0, "NONE"
	for step in steps:
		if step["slave"] == "JOB":
			for k in range(min(names["TEST_SKIP"], step["frames"])):
				mark = frames[at + k]["slave"]["mark"]
				if mark != EXACT and not (k == 0 and previous != "JOB"):
					problems.append(f"frame {at + k} ({step['name']}) is {MARK_NAMES[mark]}")
		previous = step["slave"]
		at += step["frames"]
	return problems


def check_jobs_unknown(report, names, steps, frames):
	"""jobs_unknown on the run, and its control: the same frames with the second one after a cpu_jobs_init not known
	either, which it must find."""
	problems = jobs_unknown(names, steps, frames)
	report.check(not problems, "slave: after each cpu_jobs_init only the first frame's jobs aren't known (#390)",
		"slave after a cpu_jobs_init: " + "; ".join(problems[:3]))
	at, previous, second = 0, "NONE", None
	for step in steps:
		if second is None and step["slave"] == "JOB" and previous != "JOB" and step["frames"] > 1:
			second = at + 1
		previous = step["slave"]
		at += step["frames"]
	if second is None:
		report.fail("control: no JOB step after a cpu_jobs_init to break")
		return
	broken = [dict(frame, slave=dict(frame["slave"])) for frame in frames]
	broken[second]["slave"]["mark"] = UNKNOWN
	report.check(bool(jobs_unknown(names, steps, broken)),
		f"control: frame {second} not known too, the second after a cpu_jobs_init, is found",
		f"control: frame {second} not known too isn't found")


def check_slave(report, names, steps, frames, loads, read):
	tolerance = EDGES + 2 * READS_A_CHANGE * read
	load, at = iter(loads), 0
	seen = {}
	for step in steps:
		bad, values, both = [], [], []
		for k in range(step["frames"]):
			time = frames[at + k]["slave"]
			expected = next(load, None) if step["iterations"] else 0
			if k < names["TEST_SKIP"]:
				continue
			mark = UNKNOWN if step["slave"] == "NONE" else EXACT
			if time["mark"] != mark:
				bad.append(f"frame {at + k} is {MARK_NAMES[time['mark']]}, not {MARK_NAMES[mark]}")
			elif mark == EXACT:
				if expected is None:
					bad.append("--sci-out has too few characters")
				elif abs(cycles(time) - expected) > tolerance:
					bad.append(f"frame {at + k}: meter {cycles(time)}, emulator {expected}")
				values.append(f"{cycles(time)}/{expected}")
			both.append((expected or 0, cycles(time) if time["mark"] == EXACT else 0))
		at += step["frames"]
		seen[step["name"]] = [statistics.median_low(values) for values in zip(*both)]
		if bad:
			report.fail(f"slave {step['name']} (+-{tolerance}): " + "; ".join(bad[:3]))
		else:
			report.ok(f"slave {step['name']} ({step['slave']}), meter/emulator in cycles (+-{tolerance}): "
				+ (", ".join(values[:4]) if values else "not known, as it must be"))
	check_jobs_unknown(report, names, steps, frames)
	return seen


def check_vdp1(report, names, steps, reference, frames, read):
	at = 0
	for step in steps:
		bad, values = [], []
		for f in range(at + names["TEST_SKIP"], at + step["frames"]):
			time = frames[f]["vdp1"]
			ref = reference.frames[f]
			ended = [d for d in reference.drawings if ref["start"] < d["seen"] <= ref["end"]]
			if not ended:
				if step["list"] != "NOTHING":
					bad.append(f"frame {f}: the emulator has no drawing")
				if time["mark"] != NONE:
					bad.append(f"frame {f} is {MARK_NAMES[time['mark']]}, not none")
				values.append("none")
				continue
			drawing = ended[-1]
			expected = drawing["end"] - drawing["start"]
			tolerance = EDGES + 2 * READS_A_CHANGE * read + drawing["latency"]
			if step["list"] == "NOTHING" or (drawing["how"] == "cut") != (step["list"] == "CUT"):
				bad.append(f"frame {f}: the emulator's drawing was {drawing['how']}")
			marks = (AT_LEAST,) if drawing["how"] == "cut" else (EXACT, AT_MOST)
			if time["mark"] not in marks:
				bad.append(f"frame {f} is {MARK_NAMES[time['mark']]}, and the drawing was {drawing['how']}")
			elif abs(cycles(time) - expected) > tolerance:
				bad.append(f"frame {f}: meter {cycles(time)}, emulator {expected}, tolerance {tolerance}")
			values.append(f"{MARK_CHARS.get(time['mark'], '?')}{cycles(time)}/{expected} (+-{tolerance})")
		at += step["frames"]
		if bad:
			report.fail(f"vdp1 {step['name']}: " + "; ".join(bad[:3]))
		else:
			report.ok(f"vdp1 {step['name']} ({step['list']}), meter/emulator in cycles: " + ", ".join(values[:3]))


def check_load(report, names, steps, reference, frames, read, slave):
	"""Between two steps whose load differs, the meter's figure has to change as the emulator's does."""
	compared, at = {}, 0
	for step in steps:
		compared[step["name"]] = range(at + names["TEST_SKIP"], at + step["frames"])
		at += step["frames"]

	def one(what, a, b, refs, meters, tolerance):
		changed, seen = refs[1] - refs[0], meters[1] - meters[0]
		report.check(abs(changed) > 4 * tolerance and abs(seen - changed) <= 2 * tolerance,
			f"load {a} to {b}: {what} changed by {changed} cycles, and the meter's by {seen}",
			f"load {a} to {b}: {what} changed by {abs(changed)} cycles, and the meter's by {seen}")

	for a, b in (("light", "heavier"), ("heavier", "late_list"), ("job", "long_frame")):
		# A step's middle frame, so that one read 256 ticks low doesn't count (#313).
		pair = (compared[a], compared[b])
		tolerance = part_tolerance(names, reference, pair[1][0])
		one("the master's work", a, b, [statistics.median_low(reference.frames[i]["work"] for i in fs) for fs in pair],
			[statistics.median_low(cycles(frames[i]["work"]) for i in fs) for fs in pair], tolerance)
	for a, b in (("light_marked", "heavier"), ("job", "longer_job")):
		one("the slave's load", a, b, [slave[a][0], slave[b][0]], [slave[a][1], slave[b][1]],
			EDGES + 2 * READS_A_CHANGE * read)


def check_memory(report, names, zones, hwram_free, lwram_free, cart_size, cart_heap):
	"""Each zone's figures against the memory or what the program took. cart_heap is the cartridge's (free, used
	blocks) walked in its DRAM, or None with no cartridge in the slot."""
	n = names
	cut = (n["TEST_VDP1_CMDTS"] + 1) * VDP1_TABLE
	used = cut + -(-n["TEST_VDP1_CHARS"] // VDP1_CHAR_BLOCK) * VDP1_CHAR_BLOCK \
		+ n["TEST_VDP1_LUTS"] * VDP1_CLUT + n["TEST_VDP1_TABLES"] * VDP1_GOURAUD
	# #388: dbgio's 16 KB, the bit map and the program's ranges, the back screen's inside dbgio's; colour RAM's
	# palettes, dbgio's 16 colours and the program's bytes; sound RAM full.
	vdp2_used = n["TEST_DBGIO_VRAM"] + n["TEST_BITMAP_BYTES"] + 4 * n["TEST_RECORD_WORDS"] + n["TEST_VDP2_OWN"]
	cram_used = n["TEST_DBGIO_CRAM"] + n["TEST_PALETTE_BYTES"] + n["TEST_CRAM_OWN"]
	expected = {
		"WRAM-H": (hwram_free, "the heap's blocks"),
		"WRAM-L": (lwram_free, "the heap's blocks"),
		"VDP1": (ZONE_SIZES[2] - used, "the program's own"),
		"VDP2": (ZONE_SIZES[3] - vdp2_used, "dbgio's, the bit map and the program's own"),
		"COLOUR": (ZONE_SIZES[4] - cram_used, "dbgio's, the palette and the program's own"),
		"SOUND": (0, "the driver and the samples")}
	for z, zone in enumerate(ZONES):
		got = zones[z]
		if zone == "CART":
			check_cart(report, n, got, cart_size, cart_heap)
			continue
		if not got["present"] or got["size"] != ZONE_SIZES[z]:
			report.fail(f"memory {zone}: size {got['size']}, not {ZONE_SIZES[z]}")
		elif zone not in expected:
			report.check(not got["known"], f"memory {zone}: {got['size']} bytes, what is used isn't known")
		else:
			free, what = expected[zone]
			good = got["known"] and got["free"] == free and got["used"] == got["size"] - free
			report.check(good, f"memory {zone}: used {got['used']}, free {got['free']}, as {what}",
				f"memory {zone}: the meter's free is {got['free']}{'' if got['known'] else ' (not known)'}, {what} {free}")


def check_cart(report, names, got, size, heap):
	"""The cartridge's row (#388): shown only with a cartridge, its size the cartridge's, its free the heap's
	blocks walked in its DRAM, and the one used block the program's TEST_CART bytes, rounded as TLSF rounds them."""
	if not size:
		report.check(not got["present"], "memory CART: there is none, and it isn't shown",
			f"memory CART: the slot is empty, and the meter shows {got['size']} bytes")
		return
	if not got["present"]:
		report.fail(f"memory CART: the meter shows none, and the slot has a cartridge of {size} bytes")
		return
	free, used = heap
	block = -(-names["TEST_CART"] // TLSF_ALIGN) * TLSF_ALIGN
	report.check(got["size"] == size, f"memory CART: size {size}, the cartridge's",
		f"memory CART: size {got['size']}, not the cartridge's {size}")
	report.check(used == [block], f"memory CART: the heap's one used block is the program's {block} bytes",
		f"memory CART: the heap's used blocks are {used}, not the program's one of {block} bytes")
	good = got["known"] and got["free"] == free and got["used"] == got["size"] - free
	report.check(good, f"memory CART: used {got['used']}, free {got['free']}, as the heap's blocks",
		f"memory CART: the meter's free is {got['free']}{'' if got['known'] else ' (not known)'}, the heap's blocks "
		f"{free}")


def check_text(report, names, steps, frames, zones, vram):
	"""The text on the screen: one frame of the last step's, with its microseconds, and the memory."""
	lines = chipcheck.dbgio_text(vram)[names["TEST_SCREEN_ROW"]:]

	def time(t):
		if t["mark"] in (UNKNOWN, NONE):
			return "?" if t["mark"] == UNKNOWN else "-"
		return f"{MARK_CHARS[t['mark']]}{us(t)}"

	def rows(f):
		return [["FRAME", time(f["total"]), "us", str(f["fields"]), "fields"],
			["MASTER", "work", time(f["work"]), "sync", time(f["sync"])],
			["wait", time(f["wait"]), "self", time(f["meter"])],
			["SLAVE", time(f["slave"])],
			["VDP1", time(f["vdp1"])]]

	# '<' and '>' are in the first column of a figure, and its digits at the end of it.
	got = [re.sub(r"([<>]) +", r"\1", line).split() for line in lines]
	first = len(frames) - steps[-1]["frames"]
	match = [f for f in range(first + names["TEST_SKIP"], len(frames)) if rows(frames[f]) == got[:5]]
	report.check(len(match) >= 1, f"text: the five rows of times are frame {match[0] if match else '-'}'s, "
		f"{rows(frames[match[0]]) if match else ''}",
		f"text: the rows of times are no frame's: {got[:5]}, the first of the step is {rows(frames[first])}")
	want = [["BYTES", "used", "free"]]
	for zone, z in zip(ZONES, zones):
		if z["present"]:
			want.append([zone, str(z["used"]), str(z["free"])] if z["known"] else [zone, "?", "?"])
	report.check(got[5:5 + len(want)] == want, f"text: the memory's {len(want) - 1} rows are its figures",
		f"text: the memory's rows are {got[5:5 + len(want)]}, not {want}")


def check_costs(report, names, steps, reference, frames):
	"""The control of the costs first, the loop, and then their table."""
	costs = reference.costs
	loop = costs[names["TEST_COST_LOOP"]]
	expected = LOOP_CYCLES * names["TEST_COST_LOOP_ITERATIONS"] - 1
	report.check(abs(loop - expected) <= LOOP_TOLERANCE * expected,
		f"costs: the loop of {expected} cycles measures {loop}",
		f"costs: the loop of {expected} cycles measures {loop}, over 1% off")
	cost = lambda name: costs[names["TEST_COST_" + name]]
	print(f"cost: cpu_perf_count_get {cost('COUNT_GET')} cycles")
	print(f"cost: perf_meter_init {cost('INIT')}, once; perf_meter_shown_set twice {cost('SHOWN_PAIR')}")
	print(f"cost: perf_meter_wait_begin and _end {cost('WAIT_PAIR')}")
	print(f"cost: a call the meter times, {cost('SYNC_WAIT') - cost('SYNC_WAIT_REAL')} more "
		f"({cost('SYNC_WAIT')} against {cost('SYNC_WAIT_REAL')})")
	print(f"cost: perf_meter_frame_get {cost('FRAME_GET')}, perf_meter_us_get {cost('US_GET')}")
	print(f"cost: perf_meter_memory_get, high work RAM {cost('HWRAM')}, low {cost('LWRAM')}, "
		f"VDP1 VRAM {cost('VDP1_VRAM')}")
	print(f"cost: the entry to Janus's VBLANK-IN handler, {reference.entry_with - reference.entry_without} more "
		f"({reference.entry_with} against {reference.entry_without} before perf_meter_init)")
	at, hidden, shown = 0, [], []
	for step in steps:
		for f in range(at + names["TEST_SKIP"], at + step["frames"]):
			(shown if step["shown"] else hidden).append(f)
		at += step["frames"]
	meter = lambda fs: [reference.frames[f]["meter"] for f in fs]
	copies = [reference.frames[f]["copy"] for f in shown if reference.frames[f]["copy"]]
	print(f"cost: perf_meter_update hidden, {min(meter(hidden))} to {max(meter(hidden))} cycles a frame")
	print(f"cost: perf_meter_update shown, {min(meter(shown))} to {max(meter(shown))} cycles a frame, "
		f"{sum(meter(shown)) // len(shown)} on average, the copies of the text among them: {copies}")


def times(report, names, steps, run, disc, out, build_dir, entries, cart):
	events = run_times(run, build_dir / (disc + ".cue"), out, cart)
	reference = Reference(names, events)
	vram = (out / "dump" / "vdp2-vram.bin").read_bytes()
	zones, frames, torn = read_record(names, vram)
	want = sum(step["frames"] for step in steps)
	if len(frames) != want or len(reference.frames) < want:
		raise RuntimeError(f"{len(frames)} frames recorded and {len(reference.frames)} in the events, not {want}")
	for f in range(1, want):
		if reference.frames[f]["number"] != f - 1:
			raise RuntimeError(f"the events' frame {f} starts at update {reference.frames[f]['number']}")
	read = reference.costs[names["TEST_COST_COUNT_GET"]]
	print(f"the count's read is {read} cycles; the events' frames {reference.frames[0]['start']} to "
		f"{reference.frames[want - 1]['end']}")

	if disc == COMMIT_DISC:
		check_vdp1(report, names, steps, reference, frames, read)
		return

	check_counter(report, reference, frames)
	check_parts(report, names, steps, reference, frames, read)
	loads, slave_cost = slave_loads(out / "sci.txt")
	slave = check_slave(report, names, steps, frames, loads, read)
	check_vdp1(report, names, steps, reference, frames, read)
	check_load(report, names, steps, reference, frames, read, slave)

	report.check(torn == 0, f"torn reads (#313): none of {names['TEST_TORN_READS']} reads of FRC went back",
		f"torn reads (#313): {torn} of {names['TEST_TORN_READS']} reads of FRC went back")

	end = symbol(entries, build_dir / (disc + ".elf"), "___end") - HWRAM
	high = (out / f"wh_cpp_{DUMP_FRAME}.bin").read_bytes()
	# The heap starts after the program's symbols when `satsym embed` added them (CRASH_SYMBOLS, on in Debug): their
	# size is the word after ___crash_symbols' 4-byte mark (kernel/crash/crash.c's symbols_t), which satsym writes and
	# __mm_init adds to __end (kernel/mm/internal.c). 0 without them (#29: the Debug run walked the symbols).
	symbols = symbol(entries, build_dir / (disc + ".elf"), CRASH_SYMBOLS) - HWRAM + SYMBOLS_MARK
	end += int.from_bytes(high[symbols:symbols + 4], "big")
	low = (out / f"wl_cpp_{DUMP_FRAME}.bin").read_bytes()
	cart_heap = None
	if CART_SIZES[cart]:
		dram = (out / "dump" / "cart-dram.bin").read_bytes()
		if len(dram) != CART_SIZES[cart]:
			raise RuntimeError(f"cart-dram.bin is {len(dram)} bytes, not {cart}'s {CART_SIZES[cart]}")
		# The heap's pool starts at dram_cart_area_get, the buffer's first byte for both (cart.cpp's pages).
		cart_heap = heap_blocks(dram, TLSF_CONTROL)
	check_memory(report, names, zones, heap_free(high, end + TLSF_CONTROL), heap_free(low, TLSF_CONTROL),
		CART_SIZES[cart], cart_heap)
	check_text(report, names, steps, frames, zones, vram)
	check_costs(report, names, steps, reference, frames)
	print(f"cost: perf_meter_slave_begin and _end {slave_cost} of the slave's")


# ============================================================================
#   SHOWING AND HIDING IT
# ============================================================================
def run_screen(run, cue, out, frames, presses):
	"""Runs a disc of screen.c, with A pressed at those frames; its dump by name, and its frame's dots."""
	out.mkdir(parents=True, exist_ok=True)
	steps = [{"frame": 0, "set": {"pad1a": PAD_RELEASED}}]
	for press in presses:
		steps.append({"frame": press, "set": {"pad1a": PAD_A}})
		steps.append({"frame": press + PRESS_FRAMES, "set": {"pad1a": PAD_RELEASED}})
	pressed = out / "input.json"
	pressed.write_text(json.dumps([s for s in steps if s["frame"] < frames]), encoding="utf-8")
	code, lines, stderr = framecheck.run_emulator(run, cue, frames, out / "frame.png", pressed, out / "dump")
	if code != 0:
		raise RuntimeError(f"{cue.name}, {frames} frames: exit {code}: " + " ".join(lines) + stderr[-500:])
	dump = {name: (out / "dump" / (name + ".bin")).read_bytes()
		for name in ("vdp1-vram", "vdp2-vram", "cram", "vdp2-regs")}
	width, height, dots = framecheck.read_rgba(out / "frame.png")
	dump["frame"] = (width, height, bytes(dots))
	return dump


def screen(report, run, disc, out, build_dir, control):
	cue = build_dir / (disc + ".cue")
	presses = SCREEN_PRESSES[:1] if control == "shown" else SCREEN_PRESSES
	before = run_screen(run, cue, out / "before", SCREEN_BEFORE, presses)
	shown = run_screen(run, cue, out / "shown", SCREEN_SHOWN, presses)
	after = run_screen(run, cue, out / "after", SCREEN_AFTER, presses)
	mode0 = "mode0" in disc
	bare = "perf_meter_screen_mode0_without" if mode0 else "perf_meter_screen_without"
	colour_bytes = [*COLOUR_BYTES, *(i - 0x800 for i in COLOUR_BYTES)] if mode0 else COLOUR_BYTES
	without = run_screen(run, build_dir / (bare + ".cue"), out / "without", SCREEN_BEFORE, ())

	def same(when, what, a, b, skip=()):
		differ = [i for i in range(max(len(a), len(b))) if a[i:i + 1] != b[i:i + 1] and i not in skip]
		report.check(not differ, f"screen: {when}, {what}: as before",
			f"screen: {when}, {what}: {len(differ)} bytes differ, from {min(differ, default=0):X}H "
			f"to {max(differ, default=0):X}H")

	def dots(a, b):
		return sum(a[2][i:i + 4] != b[2][i:i + 4] for i in range(0, len(a[2]), 4))

	# Hidden again: everything but the page, which isn't the program's.
	same("hidden again", "VDP1 VRAM", before["vdp1-vram"], after["vdp1-vram"])
	same("hidden again", "VDP2 VRAM but the meter's page", before["vdp2-vram"], after["vdp2-vram"], PAGE_BYTES)
	same("hidden again", "colour RAM", before["cram"], after["cram"])
	same("hidden again", "the VDP2's registers", before["vdp2-regs"], after["vdp2-regs"])
	differ = dots(before["frame"], after["frame"])
	report.check(differ == 0, "screen: hidden again, the frame: as before",
		f"screen: hidden again, the frame: {differ} dots differ")

	# Shown: NBG3's bit, the 16 colours and the page, and no more.
	same("shown", "VDP1 VRAM", before["vdp1-vram"], shown["vdp1-vram"])
	same("shown", "VDP2 VRAM but the meter's page", before["vdp2-vram"], shown["vdp2-vram"], PAGE_BYTES)
	same("shown", "colour RAM but dbgio's 16 colours", before["cram"], shown["cram"], colour_bytes)
	same("shown", "the VDP2's registers but BGON", before["vdp2-regs"], shown["vdp2-regs"], range(BGON, BGON + 2))
	bgon = [int.from_bytes(d["vdp2-regs"][BGON:BGON + 2], "big") for d in (before, shown)]
	report.check(bgon[1] == bgon[0] | BGON_N3ON and not bgon[0] & BGON_N3ON,
		f"screen: shown, BGON goes from {bgon[0]:04X} to {bgon[1]:04X}: NBG3")
	colours = sum(before["cram"][i] != shown["cram"][i] for i in colour_bytes)
	text = [line for line in chipcheck.dbgio_text(shown["vdp2-vram"]) if line]
	report.check(colours > 0 and any("MASTER work" in line for line in text),
		f"screen: shown, {colours} bytes of the 16 colours change, and the page has {len(text)} rows of text")

	# Hidden, the picture is the one of the program with no meter, and it isn't blank.
	differ = dots(before["frame"], without["frame"])
	distinct = len({before["frame"][2][i:i + 4] for i in range(0, len(before["frame"][2]), 4)})
	report.check(differ == 0 and distinct > 16, f"screen: hidden, the frame is the program's with no meter "
		f"({distinct} colours)", f"screen: hidden, the frame: {differ} dots differ from the program's with no "
		f"meter ({distinct} colours)")


# ============================================================================
#   THE WALKS OF THE HEAPS
# ============================================================================
def walks(report, names, run, disc, out, build_dir, cart):
	out.mkdir(parents=True, exist_ok=True)
	code, lines, stderr = framecheck.run_emulator(run, build_dir / (disc + ".cue"), WALKS_FRAME, out / "frame.png", None,
		out / "dump", extra_args=["--cart", cart if CART_SIZES[cart] else "ram-1m"])
	if code != 0:
		raise RuntimeError(f"{disc}: exit {code}: " + " ".join(lines) + stderr[-500:])
	vram = (out / "dump" / "vdp2-vram.bin").read_bytes()

	def word(i):
		at = names["TEST_RECORD_OFFSET"] + 4 * i
		return int.from_bytes(vram[at:at + 4], "big")

	if word(names["TEST_W_DONE"]) != names["TEST_DONE"]:
		raise RuntimeError(f"{disc} never wrote its record in {WALKS_FRAME} frames")
	for t, (heap, want) in enumerate(WALKS):
		got, blocks = (word(names["TEST_W_WALKS"] + names["TEST_WALK_WORDS"] * t + k) for k in range(2))
		report.check(got == want, f"walks: a page walks {heap} {got} times, {blocks} blocks",
			f"walks: a page walks {heap} {got} times, not {want}")


def main():
	parser = argparse.ArgumentParser(description="The performance meter's test (issue #29).")
	parser.add_argument("build", help="the repository's build of the sdk (its CMakeCache.txt)")
	parser.add_argument("--keep", metavar="FOLDER", help="build and run in this folder and keep it")
	parser.add_argument("--control", choices=sorted(CONTROLS), help="a control: it has to fail for its own reason")
	parser.add_argument("--build-only", action="store_true", help="stop after building the discs")
	parser.add_argument("--cart", choices=sorted(CART_SIZES), default="ram-1m",
		help="the cartridge in the slot for the figures disc (#388; default ram-1m)")
	framecheck.add_emulator_args(parser)
	pieces.add_jobs_arg(parser)
	args = parser.parse_args()
	keep = Path(args.keep).resolve() if args.keep else None

	run = None
	if not args.build_only:
		try:
			run = framecheck.resolve_run(args)
		except ValueError as e:
			print(f"perf_meter: {e}")
			return 2
		if run.kind != "native":
			print("perf_meter: it needs the native emulator")
			return 2
		print(f"emulator: {run}")

	header = Path(__file__).resolve().parent / PROJECT / "perf_meter_test.h"
	names, steps = read_header(header)
	base = keep if keep else Path(tempfile.mkdtemp(prefix="janus-meter-"))
	base.mkdir(parents=True, exist_ok=True)
	try:
		build_dir, entries = build(args, base)
		if build_dir is None:
			return 1
		if args.build_only:
			print(f"the discs are in {build_dir}")
			return 0

		discs = [CONTROLS[args.control][0]] if args.control else [
			"perf_meter_times", COMMIT_DISC, "perf_meter_walks", "perf_meter_screen", "perf_meter_screen_mode0"]

		# A disc is a piece (#612): its own folder (run-<disc>) and its own report, the reports' FAIL lines added up
		# in the discs' order. A disc that can't be read ends the test, as the loop's return did.
		def one(disc):
			print(f"== {disc}")
			out = base / ("run-" + disc)
			own = Report()
			try:
				if disc.startswith("perf_meter_screen"):
					screen(own, run, disc, out, build_dir, args.control)
				elif disc.startswith("perf_meter_walks"):
					walks(own, names, run, disc, out, build_dir, args.cart)
				else:
					times(own, names, steps, run, disc, out, build_dir, entries, args.cart)
			except (RuntimeError, OSError, StopIteration) as e:
				print(f"perf_meter: {disc}: {e!r}")
				raise pieces.Stop(2)
			return own

		try:
			reports = pieces.run("perf_meter discs", discs, one, args.jobs)
		except pieces.Stop as stop:
			return stop.code
		report = Report()
		for own in reports:
			report.fails += own.fails

		if args.control:
			missing = [p for p in CONTROLS[args.control][1] if not any(re.search(p, f) for f in report.fails)]
			for pattern in missing:
				print(f"control {args.control}: no line as {pattern}")
			print(f"control {args.control}: " + ("not caught" if missing else "caught"))
			return 1 if missing else 0
		print("perf_meter: " + (f"{len(report.fails)} failed" if report.fails else "passed"))
		return 1 if report.fails else 0
	finally:
		if not keep:
			shutil.rmtree(base, ignore_errors=True)


if __name__ == "__main__":
	sys.exit(main())
