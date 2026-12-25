#!/usr/bin/env python3
"""
Name:         sgl_registers.py
Description:  libsgl's register functions against spec/'s records (#18, #270): for each run of a record, a program
              makes its calls in order from slInitSystem's base state (spec/sgl/system.md, m224) and compares
              SGL's copy of the registers after each with what the record says differs from the base, every one
              of the 144 words. Built and run on the PC.
Version:      0.11.0
Created:      28-11-2026
Modified:     25-12-2026 (0.11.0: records/scroll_ktable.txt whole, slScrMatSet with a coefficient table, and
              the broken copies scroll.md counts over it, #947),
              25-12-2026 (0.10.0: records/slScrAutoDisp_places.txt whole, each screen's data in any bank, and the
              broken copies scroll.md counts over it, #1040),
              24-12-2026 (0.9.0: gamemath's own sources over sdk/host, #960),
              15-12-2026 (0.8.1: the controls on slScrMatSet's center by Janus's two calls, #825),
              15-12-2026 (0.8.0: records/slScrMatSet.txt's 480 tables whole, line 385's KAst, dKAst and dKAx among
              them, and records/slScrMatSet_wrap.txt's 639 and its center, written into SGL's copy; the controls on
              slScrMatSet's 32 bits with the cases scroll.md says each broken copy misses, #541),
              15-12-2026 (0.7.0: slColOffsetBUse's round 2 replayed with the call its section says each line made
              before it, slColOffsetOn(0), and no longer set aside; records/scroll_col_offset.txt's three parts, with
              slColOffsetOn's rule, #540; the source controls print every difference; DEGtoANG is sl_def.h's,
              #546),
              09-12-2026 (0.6.2: the base state is Janus's, first-state-base.inc, #584), 09-12-2026 (0.6.1:
              --janus, a copy of one of Janus's sources, and the controls that break Janus's vdp2_scrn_fields.c and
              vdp2_access.c, #613 to #616), 09-12-2026 (0.6.0: the controls in threads, --jobs, each a piece of
              pieces.py's, #612),
              08-12-2026 (0.5.1: math.c's sine is gamemath's, fix16_trig_trunc.c built on the PC, #576),
              08-12-2026 (0.5.0: SGL's copy is Janus's register shadow, and scroll.c's Janus setters are built
              with it on the PC, #571), 08-12-2026 (0.4.0: slScrAutoDisp's two records, forward and reversed, and its broken copies with the
              lines scroll.md says each misses, #531), 07-12-2026 (0.3.0: the rotation parameter functions, #380's
              rules, the bytes past 11FH and the controls on copies of scroll.c, #521)
Author:       Sebastian Toyos

The calls, their arguments and the expected values are read from spec/ at run time, never copied into this script
(the clean room, docs/cleanroom.md). The functions run on the PC with libsgl's copy of the registers in an array
(SGL_HOST_TEST, sgl_internal.h). The runs, each one a sequence from the base state where a line keeps what the
ones before it left:

- round 1 of a section: the calls in order, then "VDP2 REG: A to B" (and the VDP2 VRAM words, for a function that
  writes them);
- round 2 of a section: one line for each call, after the call the section says each of its lines made before it
  (slColOffsetBUse's slColOffsetOn(0), #540);
- records/scroll_col_offset.txt (#540): slColOffsetBUse after slColOffsetOn(0) and alone, and slColOffsetOn from
  CLOFEN and CLOFSL 5A5A, the state after each call;
- #270's, for its 14 functions: the section's lines, then records/<function>.txt's, then the section's under "The
  bytes" (spec/README.md and each section's "Measured (#270)"). A line is one or more statements: calls, a write
  to SGL's copy of a register (VDP2_RAMCTL = 0x1327) or to the work RAM a call reads (memcpy);
- records/scroll_mixed.txt, scroll_kept.txt and scroll_color_mode.txt: a run each, with several functions;
- the rules a section states without a file of records, over the sweep it describes (#380, #250, #521; OTHER_RUNS):
  slRparaInitSet, slCurRpara, slKtableRA/RB, slMapNbg2, slColOffsetAUse/BUse, and the numbers past 11FH of
  slBMPalette, slColRate, slPriority and slZoomMode, which must write nothing outside SGL's copy (guard words
  around it, sgl_internal.h); slMakeKtable's table against the SHA-256 scroll.md gives; and
  records/slScrMatSet.txt, for slScrMatSet and slScrMatConv, and records/slScrMatSet_wrap.txt (#541)
  and records/scroll_ktable.txt (#947) for slScrMatSet. The rotation tables are compared in VDP2 VRAM after
  the V-blank's copy (_sgl_rotation_commit);
- slScrAutoDisp (#522, #531): records/slScrAutoDisp.txt and slScrAutoDisp_banks.txt, every line from the base state
  (in the resolution it names), forward and reversed, its return as the header's bool and every register; a call
  that didn't return must fail and write nothing. And records/slScrAutoDisp_places.txt (#1040), in the order of its
  programs: the calls that say where each screen's data is, then slScrAutoDisp, its return, the eight cycle pattern
  registers and BGON, and that nothing else changes.

Nothing is left out in silence. These fail, with the file and the line: a section or a file of records that is
missing, a line that can't be read, a call the headers can't make, a run whose number of lines isn't the one spec/
gives for it, a file of #270's records no run replays, and a total that isn't spec/README.md's. A program that
checks fewer states than its run has fails too. What isn't replayed is in LEFT and LEFT_STEPS with its reason,
printed each time, and an entry that no longer applies fails. A run of an old record that a later rule of its
section contradicts is in SET_ASIDE with its reason, and the later rule has its own run.

    py sdk/tests/sgl_registers.py [--module scroll] [--function NAME] [--source FILE] [--cc gcc] [--keep DIR]
    py sdk/tests/sgl_registers.py --controls [--cc gcc]

--source compiles that file instead of libsgl's module; --spec reads another copy of spec/ (the controls'); --cc
is the PC's C compiler (cc, gcc or clang; cl is not taken: the test needs C11). --controls runs this script on
copies of spec/ with one thing wrong in each, and on copies of libsgl's scroll.c with one rule broken in each
(source_control), and every one must fail for its own reason; slScrAutoDisp's broken copies must miss as many
lines of its records as scroll.md says each of them misses.
"""

import argparse
import hashlib
import json
import os
import re
import shutil
import subprocess
import sys
import tempfile

import host_gamemath
import pieces

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.normpath(os.path.join(HERE, "..", ".."))
SPEC_ROOT = os.path.join(ROOT, "spec")
LIBSGL = os.path.join(ROOT, "sdk", "janus", "libsgl")
# Janus's base state, which slInitSystem sets (#584).
FIRST_STATE_BASE = os.path.join(ROOT, "sdk", "janus", "libjanus", "kernel", "sys", "first-state-base.inc")
JANUS_VDP = os.path.join(ROOT, "sdk", "janus", "libjanus", "scu", "bus", "b", "vdp")
VDP2_MAP = os.path.join(JANUS_VDP, "vdp2", "map.h")
SGL_REGISTERS_HOST = os.path.join(HERE, "sgl_registers", "host")
VDP2_TEST_HOST = os.path.join(HERE, "vdp2", "host")
MM_TEST_HOST = os.path.join(HERE, "mm", "host")
# Janus's VDP2 setters scroll.c calls, built with it on the PC (#571): they write the same shadow.
JANUS_SOURCES = ["vdp2_regs.c", "vdp2_scrn_cell.c", "vdp2_scrn_scroll.c", "vdp2_scrn_reduction.c", "vdp2_scrn_rotation.c",
	"vdp2_scrn_display.c", "vdp2_scrn_color_offset.c", "vdp2_scrn_cc.c", "vdp2_cram.c", "vdp2_vram_tables.c",
	"vdp2_scrn_fields.c", "vdp2_access.c"]

# Counters and status, read at the dump's moment, not part of SGL's copy (system.md).
SKIP_REGS = {"HCNT", "VCNT", "TVSTAT"}
REG_COUNT = 144

# #270's files of several functions (spec/README.md), and where each section says how many lines each one has.
SHARED = {
	"scroll_mixed": r"in the (\d+) lines of\s+\[`records/scroll_mixed\.txt`\]",
	"scroll_kept": r"in the (\d+) lines of\s+\[`records/scroll_kept\.txt`\]",
	"scroll_color_mode": r"gives every VDP2 register in its (\d+) lines",
}
RUN_LINES = r"gives every register it names in all (\d+) lines"
README_LINES = r"gives the registers of all (\d+)\s+lines"

# The functions libsgl doesn't have: what spec/ doesn't give for them, and the issue that asks for it.
LEFT = {
	"scroll": {},
}

# The runs of the old records that can't be replayed whole, by function and run, with the reason. None since #380
# put COL_TYPE_256 in interface.json, which slCharNbg3's round 1 names.
LEFT_STEPS = {}

# The runs of the old records that read, and that a later rule of the same section contradicts: libsgl follows the
# later rule, which has its own run, and the run of the old record isn't made. An entry whose run doesn't read fails.
# None since #540: slColOffsetBUse's round 2 had slColOffsetOn(0) before each call, which round2 now makes.
SET_ASIDE = {}

# What a record's call may name besides the headers' constants: C23's nullptr, and the probe's own conversions. toFIXED as the
# records use it cuts towards zero (math.md, slCalcPoint's toFIXED(-0.2) = FFFFCCCD). DEGtoANG is sl_def.h's (#546).
PRELUDE = """
#if !defined(__STDC_VERSION__) || __STDC_VERSION__ < 202311L
#define nullptr ((void *)0)	/* the records write C23's nullptr (slKtableRA's round 1) */
#endif
#define toFIXED(a) ((FIXED)((a) * 65536.0))
"""

# The work RAM the calls under "The bytes" read and write (from 001FFFFF to past 00208001): an array, aligned so
# that an address keeps what it is modulo 256. An address outside it ends the program.
WORK_RAM_START = 0x001FFF00
WORK_RAM_BYTES = 0x10000
WORK_RAM_ALIGN = 0x100
VDP2_VRAM_START = 0x25E00000
VDP2_VRAM_BYTES = 0x80000
# Where slInitSystem leaves the rotation parameter tables (system.md, RPTA 0001FF80) and the resolution of the base
# state (m224): libsgl's copy of the tables starts from them.
BASE_TABLES = 0x25E3FF00
BASE_WIDTH = 320
BASE_HEIGHT = 224
# What the words around SGL's copy hold, so that a write outside it is seen (#521, sgl_internal.h).
GUARD = 0xA55A


class SpecError(Exception):
	"""Something of spec/'s records that can't be replayed: where, and what."""


class Step:
	def __init__(self, where, text, code, expected, vram=None, check=None, files=None):
		self.where = where		# the file and line it was read from
		self.text = text		# as the record gives it
		self.code = code		# its C statements
		self.expected = expected	# {register offset: value}, or None: no state to compare here
		self.vram = vram or []		# [(address, old bytes, new bytes)]
		self.check = check		# C that checks one state of its own (checked++, and fails++ with a DIFF)
		self.files = files or []	# [(file the program writes, its SHA-256 as spec/ gives it)]

	def is_state(self):
		return self.expected is not None or self.check is not None


class Run:
	def __init__(self, name, label, steps, count=None, says=None, setup=None, unreached=None):
		self.name = name	# the function, or the file of several functions
		self.label = label
		self.steps = steps
		self.count = count	# how many states spec/ says it has, and where it says so
		self.says = says
		self.setup = setup or []	# C before the first step, after the base state
		self.unreached = unreached	# why a state may print UNREACHED instead of being checked, or None

	def states(self):
		return sum(step.is_state() for step in self.steps)


def offsets():
	return {m.group(1): int(m.group(2), 16)
		for m in re.finditer(r"#define\s+([A-Z0-9]+)\s+0x([0-9A-F]+)UL", open(VDP2_MAP, encoding="utf-8").read())}


def read_text(path, name):
	if not os.path.exists(path):
		raise SpecError(f"{name} is missing")
	return open(path, encoding="utf-8").read()


def sections(spec, module):
	"""{function: (first line's number, [lines])} of spec/sgl/<module>.md."""
	out = {}
	name = None
	for number, line in enumerate(read_text(os.path.join(spec, "sgl", f"{module}.md"), f"{module}.md").split("\n"), 1):
		if line.startswith("## "):
			m = re.match(r"## `(\w+)`", line)
			name = m.group(1) if m else None
			if name:
				out[name] = (number, [])
		if name:
			out[name][1].append(line)
	return out


def known_names(spec):
	"""Every name the headers give a program at file scope, from interface.json: functions, constants, macros,
	variables, types and enumerators (a structure's member, buf say, is not one)."""
	data = json.load(open(os.path.join(spec, "sgl", "interface.json"), encoding="utf-8"))
	names = set()
	for section in ("functions", "constants", "macros", "variables"):
		names |= set(data[section])
	for name, t in data["types"].items():
		names |= set(name.split())
		body = t.get("is", t)
		if isinstance(body, dict) and body.get("kind") == "enum":
			names |= {v for v, _ in body["values"]}
	return names | {"toFIXED", "DEGtoANG", "void", "int", "uint8_t", "uint16_t", "uint32_t", "int8_t",
		"int16_t", "int32_t", "nullptr", "NULL"}


def statements(text):
	"""A line's statements: what "; " parts outside parentheses and braces."""
	out = [""]
	depth = 0
	for char in text:
		depth += (char in "({") - (char in ")}")
		if char == ";" and depth == 0:
			out.append("")
		else:
			out[-1] += char
	return [s.strip() for s in out]


def statement_code(text, where, regs, known):
	"""One statement's C: a call, a register of SGL's copy written, or bytes put in work RAM."""
	m = re.fullmatch(r"VDP2_([A-Z0-9]+) = (0x[0-9A-F]+)", text)
	if m:
		if m.group(1) not in regs:
			raise SpecError(f"{where}: VDP2_{m.group(1)} names no VDP2 register")
		return f"*_sgl_vdp2_reg(0x{regs[m.group(1)]:03X}) = {m.group(2)}"
	m = re.fullmatch(r"memcpy\(\(void \*\)(0x[0-9A-F]+), (\(uint8_t\[(\d+)\]\)\{ ([0-9A-Fx, ]+) \}), (\d+)\)", text)
	if m:
		if not int(m.group(3)) == int(m.group(5)) == len(m.group(4).split(",")):
			raise SpecError(f"{where}: the bytes of a memcpy aren't as many as it says")
		return f"memcpy(work_ram({m.group(1)}, {m.group(5)}), {m.group(2)}, {m.group(5)})"
	m = re.fullmatch(r"(\w+)\((.*)\)", text)
	if not m:
		raise SpecError(f"{where}: can't be read: {text[:80]}")
	unknown = sorted(set(re.findall(r"\b[A-Za-z_]\w*\b", text)) - known)
	if unknown:
		raise SpecError(f"{where}: names {', '.join(unknown)}, which the headers don't have")
	# A pointer to bytes in work RAM is the one thing a call here reads through: the array's. The addresses that
	# are values (void *) stay as they are.
	return re.sub(r"\(uint8_t \*\)(0x[0-9A-F]+)", r"work_ram(\1, 16)", text)


def line_code(text, where, regs, known):
	return [statement_code(s, where, regs, known) for s in statements(text)]


def line_state(text, where, regs):
	"""{offset: value} of a record's "REG XXXX, REG XXXX" or "no VDP2 register differs"."""
	if text == "no VDP2 register differs":
		return {}
	out = {}
	for pair in text.split(", "):
		m = re.fullmatch(r"([A-Z][A-Z0-9]+) ([0-9A-F]{4})", pair)
		if not m or m.group(1) not in regs:
			raise SpecError(f"{where}: can't be read: {text[:80]}")
		out[regs[m.group(1)]] = int(m.group(2), 16)
	return out


def round1(name, start, lines, regs, known, notes):
	"""Round 1's calls in order and the state after the last one, or None."""
	end = next((k for k, line in enumerate(lines) if line.startswith("Measured: round 2")), len(lines))
	for k, line in enumerate(lines[:end]):
		m = re.search(r"the calls: (.*)\.$", line)
		if not m or not line.startswith("Measured:"):
			continue
		where = f"scroll.md:{start + k}"
		calls = re.findall(r"`([^`]+)`", m.group(1))
		state, vram, other = {}, [], []
		for n, bullet in enumerate(lines[k + 1:end], k + 1):
			if not bullet.startswith("- "):
				break
			reg = re.fullmatch(r"- VDP2 ([A-Z0-9]+): [0-9A-F]{4} to ([0-9A-F]{4})", bullet)
			mem = re.fullmatch(r"- VDP2 VRAM 0x([0-9a-f]+), (\d+) bytes: ([0-9A-F]+) to ([0-9A-F]+)", bullet)
			if reg and reg.group(1) in regs:
				state[regs[reg.group(1)]] = int(reg.group(2), 16)
			elif mem and len(mem.group(3)) == len(mem.group(4)) == 2 * int(mem.group(2)):
				vram.append((int(mem.group(1), 16), mem.group(3), mem.group(4)))
			elif bullet.startswith("- returned ("):
				other.append(bullet)
			else:
				raise SpecError(f"scroll.md:{start + n}: can't be read: {bullet[:80]}")
		if other:
			then = "its #380 rule is checked" if (name, "round 2") in SET_ASIDE else "its round 2 is replayed"
			notes.append(f"left {name} round 1: it printed values this function doesn't return; {then}")
			return None
		if not calls:
			raise SpecError(f"{where}: no call can be read")
		calls = earlier_calls(start, lines) + calls
		steps = [Step(where, c, line_code(c, where, regs, known), None) for c in calls]
		steps[-1].expected, steps[-1].vram = state, vram
		return Run(name, "round 1", steps)
	return None


NUMBER_WORDS = {"one": 1, "two": 2, "three": 3, "four": 4, "five": 5, "six": 6, "seven": 7, "eight": 8, "nine": 9}


def earlier_calls(start, lines):
	"""The calls a round-1 record's program made before the ones it lists, where its section says so (slMapNbg2,
	#380: "made three calls before the two it lists, `...`, `...` and `...`: ")."""
	for k, line in enumerate(lines):
		m = re.search(r"made (\w+) calls before the \w+ it lists, (.+?): ", line)
		if not m:
			continue
		calls = re.findall(r"`([^`]+)`", m.group(2))
		if NUMBER_WORDS.get(m.group(1)) != len(calls):
			raise SpecError(f"scroll.md:{start + k}: it says {m.group(1)} calls and lists {len(calls)}")
		return calls
	return []


# What a section says each line of its round 2 called before the function (scroll.md's slColOffsetBUse, #540:
# "each of its lines called slColOffsetOn(0) right before slColOffsetBUse").
ROUND2_BEFORE = r"each of its lines called (\w+\([^()]*\)) right before {name}\b"


def round2(name, start, lines, regs, known):
	"""Round 2's calls, each with its state, or None."""
	first = next((k for k, line in enumerate(lines) if line.startswith("Measured: round 2")), None)
	if first is None:
		return None
	before = re.search(ROUND2_BEFORE.format(name=name), section_text(lines))
	steps = []
	for k, line in enumerate(lines[first + 1:], first + 1):
		if not line.startswith("- "):
			break
		where = f"scroll.md:{start + k}"
		m = re.fullmatch(r"- `([^`]+)`: (.*)", line)
		if not m:
			raise SpecError(f"{where}: can't be read: {line[:80]}")
		# What is listed is what differs, so a line with the printed values alone has no register that does.
		registers = [p for p in m.group(2).split("; ") if not p.startswith("printed ")]
		state = line_state(registers[0], where, regs) if registers else {}
		text = m.group(1) if before is None else f"{before.group(1)}; {m.group(1)}"
		steps.append(Step(where, text, line_code(text, where, regs, known), state))
	if not steps:
		raise SpecError(f"scroll.md:{start + first}: round 2 has no lines")
	return Run(name, "round 2", steps)


# records/scroll_col_offset.txt's parts (#540): (part, the function its run is checked as, the call before the line's,
# the value both copies are written before each line or None, where scroll.md gives how many lines it has).
COL_OFFSET_PARTS = (
	("R", "slColOffsetBUse", "slColOffsetOn(0)", None, r"round 2's own (\d+) lines \(slColOffsetOn\(0\), then"),
	("N", "slColOffsetBUse", None, None, r", the same (\d+) calls without slColOffsetOn,"),
	("O", "slColOffsetOn", None, 0x5A5A, r"both set to 5A5A before each of (\d+) calls"),
)
COL_OFFSET_LINE = (r"([xy]) ([0-9A-F]{4}): before ([0-9A-F]{4}) ([0-9A-F]{4})(?: on ([0-9A-F]{4}) ([0-9A-F]{4}))?"
	r" after ([0-9A-F]{4}) ([0-9A-F]{4}) frames ([0-9A-F]{4}) ([0-9A-F]{4})")


def col_offset_runs(spec, name, start, lines, regs, known, secs):
	"""records/scroll_col_offset.txt (#540): a run for each of its parts, from the base state, each line's call (after
	slColOffsetOn(0) in part R) with CLOFEN and CLOFSL as the record reads them after it. The PC has no frames: a
	line whose reading two frames later isn't the one after the call can't be replayed and fails, and so does one
	whose reading before the call isn't the state the line before it left."""
	shown = "records/scroll_col_offset.txt"
	text = " ".join(section_text(secs["slColOffsetBUse"][1]).split()) + " " + " ".join(section_text(lines).split())
	en_reg, sl_reg = regs["CLOFEN"], regs["CLOFSL"]
	base = base_regs()
	parts, part = {}, None
	for number, line in enumerate(read_text(os.path.join(spec, "sgl", "records", "scroll_col_offset.txt"), shown)
			.split("\n"), 1):
		where = f"{shown}:{number}"
		m = re.match(r"# part (\w+): ", line)
		if m:
			part = parts.setdefault(m.group(1), [])
			continue
		if line.startswith("#") or not line:
			continue
		m = re.fullmatch(COL_OFFSET_LINE, line)
		if not m or part is None:
			raise SpecError(f"{where}: can't be read: {line[:80]}")
		part.append((where, m))
	runs = []
	for key, function, call_before, written, count in COL_OFFSET_PARTS:
		if key not in parts:
			raise SpecError(f"{shown} has no part {key}")
		said = search(count, text, f"scroll.md:{start}", f"how many lines part {key} of {shown} has")
		steps, state = [], (base[en_reg >> 1], base[sl_reg >> 1])
		for where, m in parts.pop(key):
			value = int(m.group(2), 16)
			before = (int(m.group(3), 16), int(m.group(4), 16))
			after = (int(m.group(7), 16), int(m.group(8), 16))
			if (int(m.group(9), 16), int(m.group(10), 16)) != after:
				raise SpecError(f"{where}: two frames later isn't the state after the call, and the PC has no frames")
			if (m.group(5) is None) != (call_before is None):
				raise SpecError(f"{where}: the reading after slColOffsetOn is part {key}'s only")
			code = []
			if written is not None:
				code += [f"*_sgl_vdp2_reg(0x{en_reg:X}) = 0x{written:04X}", f"*_sgl_vdp2_reg(0x{sl_reg:X}) = 0x{written:04X}"]
				state = (written, written)
			if before != state:
				raise SpecError(f"{where}: before the call it reads {before[0]:04X} {before[1]:04X}, and the line before"
					f" left {state[0]:04X} {state[1]:04X}")
			call = f"{function}(0x{value:X})"
			if call_before is not None:
				on = (int(m.group(5), 16), int(m.group(6), 16))
				steps.append(Step(where, f"{call_before}, then CLOFEN {on[0]:04X}, CLOFSL {on[1]:04X}",
					code + line_code(call_before, where, regs, known),
					{off: v for off, v in ((en_reg, on[0]), (sl_reg, on[1])) if v != base[off >> 1]}))
				code = []
			steps.append(Step(where, call, code + line_code(call, where, regs, known),
				{off: v for off, v in ((en_reg, after[0]), (sl_reg, after[1])) if v != base[off >> 1]}))
			state = after
		lines_read = len({step.where for step in steps})
		if lines_read != int(said.group(1)):
			raise SpecError(f"{shown}: part {key} has {lines_read} lines, and scroll.md says {said.group(1)}")
		runs.append(Run(function, f"scroll_col_offset part {key}", steps, len(steps), f"{shown}'s part {key}"))
	if parts:
		raise SpecError(f"{shown}: no run replays part {', '.join(sorted(parts))}")
	return runs


def record_file(spec, name, regs, known):
	"""The steps of records/<name>.txt."""
	shown = f"records/{name}.txt"
	steps = []
	for number, line in enumerate(read_text(os.path.join(spec, "sgl", "records", f"{name}.txt"), shown).split("\n"), 1):
		if line.startswith("#") or not line:
			continue
		where = f"{shown}:{number}"
		if line.count(" -> ") != 1:
			raise SpecError(f"{where}: can't be read: {line[:80]}")
		text, state = line.split(" -> ")
		steps.append(Step(where, text, line_code(text, where, regs, known), line_state(state, where, regs)))
	return steps


def run270(spec, name, start, lines, regs, known):
	"""#270's run of one function: its section's lines, its file's, and its section's under "The bytes"."""
	first = next(k for k, line in enumerate(lines) if line.startswith("Measured (#270)"))
	parts = [[], []]
	part = 0
	for k, line in enumerate(lines[first + 1:], first + 1):
		if line.startswith("The bytes:"):
			part = 1
		if not line.startswith("- "):
			continue
		where = f"scroll.md:{start + k}"
		m = re.fullmatch(r"- `([^`]+)`: (.*)", line)
		if not m:
			raise SpecError(f"{where}: can't be read: {line[:80]}")
		parts[part].append(Step(where, m.group(1), line_code(m.group(1), where, regs, known),
			line_state(m.group(2), where, regs)))
	if not parts[0]:
		raise SpecError(f"scroll.md:{start + first}: {name}'s section has no lines under \"Measured (#270)\"")
	count = re.search(RUN_LINES, "\n".join(lines))
	if not count:
		raise SpecError(f"scroll.md:{start + first}: {name}'s section doesn't say how many lines its run has")
	steps = parts[0] + record_file(spec, name, regs, known) + parts[1]
	return Run(name, "#270", steps, int(count.group(1)), f"its section in scroll.md (line {start + first})")


def hex_number(text):
	"""A number as spec/ writes it: 10H, 0x10 or 16."""
	text = text.strip()
	if text.endswith("H"):
		return int(text[:-1], 16)
	return int(text, 0)


def listed(text):
	"""The items of "a, b and c" or "a, b or c"."""
	return [t.strip() for t in re.split(r", | and | or ", text) if t.strip()]


def section_text(lines):
	return "\n".join(lines)


def search(pattern, text, where, what):
	m = re.search(pattern, text, re.S)
	if not m:
		raise SpecError(f"{where}: {what} can't be read")
	return m


# The rotation parameter table's members as scroll.md names them, and their names in interface.json's struct rdat,
# which gives each one's offset and size.
TABLE_NAMES = {"Xst": "XST", "Yst": "YST", "Zst": "ZST", "dXst": "DXST", "dYst": "DYST", "dX": "DX", "dY": "DY",
	"A": "MATA", "B": "MATB", "C": "MATC", "D": "MATD", "E": "MATE", "F": "MATF", "Px": "PX", "Py": "PY", "Pz": "PZ",
	"Cx": "CX", "Cy": "CY", "Cz": "CZ", "Mx": "MX", "My": "MY", "kx": "KX", "ky": "KY", "KAst": "KAST",
	"dKAst": "DKAST", "dKAx": "DKA"}
TABLE_LONGS = 24
TABLE_B = 0x80


def table_members(spec):
	"""{member: (offset, bytes)} of struct rdat (interface.json), the rotation parameter table."""
	data = json.load(open(os.path.join(spec, "sgl", "interface.json"), encoding="utf-8"))
	members = data["types"]["struct rdat"]["members"]
	return {m["name"]: (m["offset"], 2 if m["type"] in ("int16_t", "uint16_t") else 4) for m in members}


def table_longs(spec, values):
	"""The 24 longwords of a table from {member: value}: an int16_t in its half of its longword."""
	longs = [0] * TABLE_LONGS
	for name, (offset, size) in table_members(spec).items():
		value = values.get(name, 0)
		if size == 2:
			longs[offset // 4] |= (value & 0xFFFF) << (16 if offset % 4 == 0 else 0)
		else:
			longs[offset // 4] = value & 0xFFFFFFFF
	return longs


def tv_size(tv):
	m = re.fullmatch(r"TV_(\d+)x(\d+)", tv)
	return int(m.group(1)), int(m.group(2))


def system_code(width, height):
	"""SGL's state slInitSystem leaves for this resolution, as scroll.md's rules read it: the screen's size, and the
	screen's distance half its width (slRparaInitSet, math.md's slConvert3Dto2DFX)."""
	return [f"_sgl_system.width = {width}", f"_sgl_system.height = {height}",
		f"_sgl_system.screen_dist = {width // 2} << 16"]


def compare_tables(address, want, kept=None, saved_from=0, skip=()):
	"""C that compares the table at address (after the V-blank's copy) with want's 24 longwords; the indices in kept
	are compared with saved[] instead, what they held before the call."""
	out = ["_sgl_rotation_commit();", "checked++;", f"static const uint32_t want[{TABLE_LONGS}] = {{ "
		+ ", ".join(f"0x{v:08X}" for v in want) + " };"]
	kept_list = ", ".join(str(k) for k in (kept or [])) or "-1"
	out += [f"static const int kept[] = {{ {kept_list} }};",
		f"for (int k = 0; k < {TABLE_LONGS}; k++) {{"]
	out += [f"\tif (k == {k}) continue;" for k in skip]
	out += [
		"\tuint32_t expected = want[k];",
		"\tfor (unsigned j = 0; j < sizeof(kept) / sizeof(kept[0]); j++) if (kept[j] == k)"
		f" expected = saved[{saved_from} + k];",
		f"\tconst uint32_t got = long_at(0x{address:X} + 4 * k);",
		"\tif (got != expected) {",
		"\t\tfails++;",
		f'\t\tprintf("DIFF %s: the table at {address:08X}, longword %d, is %08X where the rule gives %08X\\n",'
		" label, k, (unsigned)got, (unsigned)expected);",
		"\t\tbreak;",
		"\t}",
		"}"]
	return out


def rpara_init_runs(spec, name, start, lines, regs, known, secs):
	"""slRparaInitSet (#250, #380): RPTAU and RPTAL for the addresses its section gives, then both tables in each
	resolution it names, with KAst, dKAst and dKAx kept from what slScrMatSet left in them."""
	text = section_text(lines)
	where = f"scroll.md:{start}"
	pairs = re.findall(r"(0x[0-9A-F]{8}) gives ([0-9A-F]{4}) and ([0-9A-F]{4})", text)
	if not pairs:
		raise SpecError(f"{where}: slRparaInitSet's RPTA values can't be read")
	steps = []
	for address, high, low in pairs:
		call = f"slRparaInitSet((ROTSCROLL *){address})"
		steps.append(Step(where, call, line_code(call, where, regs, known),
			{regs["RPTAU"]: int(high, 16), regs["RPTAL"]: int(low, 16)}))
	m = search(r"Both tables get the same values: (.+?) are 1\.0; Px and Cx are half the screen's width and Py and Cy"
		r" half its height \((.+?)\); Pz and Cz are the screen's distance \((.+?)\); and the rest is 0, but (.+?),"
		r" which the call doesn't write", text, where, "slRparaInitSet's table rule")
	ones, sizes, distance, kept = m.group(1), m.group(2), m.group(3), m.group(4)
	unknown = [n for n in listed(ones) + listed(kept) if n not in TABLE_NAMES]
	if unknown:
		raise SpecError(f"{where}: names {', '.join(unknown)}, which aren't the table's")
	sizes = re.findall(r"(\d+) and (\d+) in (TV_\d+x\d+)", sizes)
	example = search(r"half the width after slInitSystem, so (\d+) in (TV_\d+x\d+)", distance, where,
		"the screen's distance")
	if int(example.group(1)) != tv_size(example.group(2))[0] // 2:
		raise SpecError(f"{where}: the distance's example isn't half the width")
	members = table_members(spec)
	kept_index = sorted(members[TABLE_NAMES[n]][0] // 4 for n in listed(kept))
	address = int(pairs[0][0], 16)
	for px, py, tv in sizes:
		width, height = tv_size(tv)
		if (int(px), int(py)) != (width // 2, height // 2):
			raise SpecError(f"{where}: {px} and {py} aren't half of {tv}")
		values = {TABLE_NAMES[n]: 0x10000 for n in listed(ones)}
		values.update({"PX": int(px), "CX": int(px), "PY": int(py), "CY": int(py), "PZ": width // 2, "CZ": width // 2})
		want = table_longs(spec, values)
		call = f"slRparaInitSet((ROTSCROLL *)0x{address:08X})"
		code = system_code(width, height) + [f"slRparaInitSet((ROTSCROLL *)0x{BASE_TABLES:X})",
			"slLoadMatrix(matrix)", "slCurRpara(0)", "slScrMatSet()", "slCurRpara(1)", "slScrMatSet()",
			"_sgl_rotation_commit()",
			f"for (int k = 0; k < 2 * {TABLE_LONGS}; k++) saved[k] = long_at(0x{BASE_TABLES:X} + 4 * (k % {TABLE_LONGS})"
			f" + 0x{TABLE_B:X} * (k / {TABLE_LONGS}))",
			call]
		for table in (0, TABLE_B):
			check = compare_tables(address + table, want, kept_index, TABLE_LONGS * (table // TABLE_B))
			steps.append(Step(where, f"{tv}: {call}, table {'AB'[table // TABLE_B]}", code if table == 0 else [],
				None, check=check))
	# A matrix whose third column isn't 0, so that slScrMatSet gives KAst, dKAst and dKAx values of its own.
	setup = ["static FIXED matrix[4][3] = { { 0x10000, 0, 0 }, { 0, 0xFEC4, 0x1917 },"
		" { 0, 0xFFFFE6E9, 0xFEC4 }, { 0x30000, 0x50000, 0 } };"]
	return Run(name, "#250, #380", steps, setup=setup)


def cur_rpara_runs(spec, name, start, lines, regs, known, secs):
	"""slCurRpara (#250, #380): which table slScrMatSet writes, before any call and after each value the section
	names."""
	text = section_text(lines)
	where = f"scroll.md:{start}"
	m = search(r"before any slCurRpara, slScrMatSet writes table (A|B); after slCurRpara with (.+?) it writes (A|B),"
		r" and with (.+?) it writes (A|B)", text, where, "slCurRpara's tables")
	cases = [(None, m.group(1))] + [(hex_number(v), m.group(3)) for v in listed(m.group(2))] + \
		[(hex_number(v), m.group(5)) for v in listed(m.group(4))]
	steps = []
	for k, (value, table) in enumerate(cases, 1):
		code = ["_sgl_rotation_commit()", f"memcpy(snap, &vram[0x{BASE_TABLES - VDP2_VRAM_START:X}], 0xE0)"]
		code += [] if value is None else [f"slCurRpara(0x{value:X})"]
		code += [f"matrix[3][0] = {k} << 16", "slLoadMatrix(matrix)", "slScrMatSet()"]
		want_a, want_b = table == "A", table == "B"
		check = ["_sgl_rotation_commit();", "checked++;",
			f"const int a = memcmp(snap, &vram[0x{BASE_TABLES - VDP2_VRAM_START:X}], 0x60) != 0;",
			f"const int b = memcmp(snap + 0x80, &vram[0x{BASE_TABLES - VDP2_VRAM_START + TABLE_B:X}], 0x60) != 0;",
			f"if (a != {int(want_a)} || b != {int(want_b)}) {{",
			"\tfails++;",
			'\tprintf("DIFF %s: table A %s and table B %s, where slScrMatSet must write table ' + table + '\\n",'
			' label, a ? "changed" : "stayed", b ? "changed" : "stayed");',
			"}"]
		text_call = "slScrMatSet() before any slCurRpara" if value is None else f"slCurRpara(0x{value:X}); slScrMatSet()"
		steps.append(Step(where, text_call, code, None, check=check))
	setup = ["static uint8_t snap[0xE0];", "static FIXED matrix[4][3] = { { 0x10000, 0, 0 }, { 0, 0x10000, 0 },"
		" { 0, 0, 0x10000 }, { 0, 0, 0 } };"]
	return Run(name, "#250, #380", steps, setup=setup)


def make_ktable_runs(spec, name, start, lines, regs, known, secs):
	"""slMakeKtable (#250, #380): the table's SHA-256 as its section gives it, at both addresses it names, and the
	bytes around the second one left as they were."""
	text = section_text(lines)
	where = f"scroll.md:{start}"
	digest = search(r"the SHA-256 of its (\d+) bytes is `([0-9a-f]{64})`", text, where, "the table's SHA-256")
	size = int(digest.group(1))
	first = search(r"a table written at (0x[0-9A-F]{8})", text, where, "the table's address")
	other = search(r"and at (0x[0-9A-F]{8}), [0-9A-F]+H past a bank's start, as at (0x[0-9A-F]{8})\. The ([0-9A-F]+)H"
		r" bytes before and after the table, marked ([0-9A-F]{8}), stayed", text, where, "the second address")
	if other.group(2) != first.group(1):
		raise SpecError(f"{where}: the second address isn't compared with the first")
	margin = int(other.group(3), 16)
	marker = int(other.group(4), 16)
	steps = []
	for k, address in enumerate((int(first.group(1), 16), int(other.group(1), 16))):
		offset = address - VDP2_VRAM_START
		fill = f"for (uint32_t k = 0x{offset - margin:X}; k < 0x{offset + size + margin:X}; k++) " \
			f"vram[k] = (uint8_t)(0x{marker:08X}UL >> (8 * (3 - (k & 3))))"
		call = f"slMakeKtable((void *)0x{address:08X})"
		check = [f'save("ktable_{k}.bin", 0x{address:X}, {size});', "checked++;",
			f"for (uint32_t k = 0x{offset - margin:X}; k < 0x{offset + size + margin:X}; k++) {{",
			f"\tif (k >= 0x{offset:X} && k < 0x{offset + size:X}) continue;",
			f"\tif (vram[k] != (uint8_t)(0x{marker:08X}UL >> (8 * (3 - (k & 3))))) {{",
			"\t\tfails++;",
			'\t\tprintf("DIFF %s: VDP2 VRAM %08X, outside the table, is %02X\\n", label,'
			f" (unsigned)(0x{VDP2_VRAM_START:X} + k), vram[k]);",
			"\t\tbreak;",
			"\t}",
			"}"]
		steps.append(Step(where, call, [fill, call], None, check=check, files=[(f"ktable_{k}.bin", digest.group(2))]))
	return Run(name, "#250, #380", steps)


def matset_cases(spec):
	"""records/slScrMatSet.txt: [(where, kind, before, after or None, table)], and the resolution its header names."""
	shown = "records/slScrMatSet.txt"
	text = read_text(os.path.join(spec, "sgl", "records", "slScrMatSet.txt"), shown)
	tv = re.search(r"\b(TV_\d+x\d+)\b", text)
	if not tv:
		raise SpecError(f"{shown}: its resolution can't be read")
	cases = []
	for number, line in enumerate(text.split("\n"), 1):
		if not line or line.startswith("#"):
			continue
		where = f"{shown}:{number}"
		m = re.fullmatch(r"(set|conv) ((?:[0-9A-F]{8} (?:\| )?)+)-> ((?:[0-9A-F]{8} ?)+)", line.strip())
		words = m and m.group(2).replace("|", " ").split()
		table = m and m.group(3).split()
		if not m or len(table) != TABLE_LONGS or len(words) != (12 if m.group(1) == "set" else 24):
			raise SpecError(f"{where}: can't be read: {line[:80]}")
		words = [int(w, 16) for w in words]
		cases.append((where, m.group(1), words[:12], words[12:] or None, [int(w, 16) for w in table]))
	return cases, tv_size(tv.group(1))


def matset_counts(secs):
	start, lines = secs["slScrMatSet"]
	m = search(r"(\d+) cases, (\d+) with slScrMatSet alone and (\d+) with slScrMatConv before it",
		section_text(lines), f"scroll.md:{start}", "how many cases records/slScrMatSet.txt has")
	return int(m.group(1)), int(m.group(3)), f"slScrMatSet's section in scroll.md (line {start})"


def fixed_matrix(words):
	return "{ " + ", ".join("{ " + ", ".join(f"(FIXED)0x{w:08X}" for w in words[r * 3:r * 3 + 3]) + " }"
		for r in range(4)) + " }"


# slScrMatSet's cases start from slRparaInitSet in the record's resolution: the tables' Px, Py, Cx and Cy are half
# the screen's (A0H and 70H in TV_320x224, slRparaInitSet's rule), and slCurRpara(RA) as the header says.
def matset_setup(width, height):
	return [f"{c};" for c in system_code(width, height)] + [f"slRparaInitSet((ROTSCROLL *)0x{BASE_TABLES:X});",
		"slCurRpara(0);", "static FIXED matrix[4][3];", "static FIXED got[4][3];"]


# What scroll.md's slScrMatSet says the 32-bit rule gives (#541): every longword of records/slScrMatSet_wrap.txt's
# part 1 and of records/slScrMatSet.txt, the line past 2^31 among them.
MATSET_ALL = r"The rule gives every longword of the (\d+) and of slScrMatSet\.txt's (\d+), line (\d+) among them"


def matset_runs(spec, name, start, lines, regs, known, secs):
	"""slScrMatSet (#250, #380, #541): every table of records/slScrMatSet.txt, from the matrix the case gave
	slScrMatSet (for a "conv" case, the one slScrMatConv left, so that this run doesn't depend on slInversMatrix,
	#256), whole: the case past 2^31 too, by #541's rule; and records/slScrMatSet_wrap.txt's run."""
	cases, (width, height) = matset_cases(spec)
	count, _conv, says = matset_counts(secs)
	start, lines = secs["slScrMatSet"]
	where = f"scroll.md:{start}"
	text = " ".join(section_text(lines).split())
	m = search(r"in the other one (\d+) \|x\| \+ (\d+) \|y\| passes 2\^31", text, where, "the case past 2^31")
	w, h = int(m.group(1)), int(m.group(2))
	if (w, h) != (width - 1, height - 1):
		raise SpecError(f"{where}: {w} and {h} aren't the last dot and line of the record's resolution")
	ruled = search(MATSET_ALL, text, where, "the cases #541's rule gives")
	steps, past = [], []
	for where, kind, before, after, table in cases:
		given = after if kind == "conv" else before
		signed = [v - (1 << 32) if v & 0x80000000 else v for v in given]
		if w * abs(signed[2]) + h * abs(signed[5]) >= 1 << 31:
			past.append(where)
		code = [f"memcpy(matrix, (FIXED[4][3]){fixed_matrix(given)}, sizeof(matrix))", "slLoadMatrix(matrix)",
			"slScrMatSet()"]
		steps.append(Step(where, f"{kind}: slScrMatSet()", code, None, check=compare_tables(BASE_TABLES, table)))
	if int(ruled.group(2)) != len(cases) or [f"records/slScrMatSet.txt:{ruled.group(3)}"] != past:
		raise SpecError(f"scroll.md:{start}: #541's rule names {ruled.group(2)} cases and line {ruled.group(3)} past"
			f" 2^31, and records/slScrMatSet.txt has {len(cases)} with {', '.join(past) or 'none'} past it")
	print(f"     slScrMatSet: {past[0]}, past 2^31, checked whole (#541)")
	return [Run(name, "records/slScrMatSet.txt", steps, count, says, setup=matset_setup(width, height)),
		matset_wrap_run(spec, name, start, text, int(ruled.group(1)))] + matset_ktable_runs(spec, name, start, text)


# slScrMatSet with a coefficient table (#947): a run's head and its lines in records/scroll_ktable.txt.
KTABLE_HEAD = r"## (TV_\d+x\d+)(?: after slPerspective\(DEGtoANG\((\d+)\.0\)\))?, mode ([0-9A-F]{4})(?: \(1 word\))?"
KTABLE_FIXED = r"(\d+) ((?:[0-9A-F]{8} ){12})-> ((?:[0-9A-F]{8} ?){9})"
KTABLE_WRITTEN = (r"(\d+) ((?:[0-9A-F]{8} ){12})-> ([0-9A-F]{8}) ([0-9A-F]{8}) ([0-9A-F]{8}); (\d+) longwords, (\d+) at"
	r" 80000000, first ([0-9A-F]{8}), at (\d+) ([0-9A-F]{8}), last ([0-9A-F]{8}), sum ([0-9A-F]{8})")
KTABLE_ROOM = 520		# longwords filled at each table's address: the record's 512 and 8 past them
KTABLE_A_TO_F = range(7, 13)	# A to F, Mx and My, and KAst, dKAst and dKAx in the table (ST-058-R2 Figure 6.3)
KTABLE_MX = 17
KTABLE_KAST = 21


def matset_ktable_runs(spec, name, start, text):
	"""records/scroll_ktable.txt (#947): a run for each of its programs, from slRparaInitSet, slKtableRA and slKtableRB
	with the record's addresses and the program's mode, each matrix in the table its number's parity gives: A to F,
	KAst, dKAst and dKAx as the record has them, Mx and My the translation less half the screen, the other longwords
	as slRparaInitSet left them, and the coefficients: none written with K_FIX (40H), and without it the table the
	line describes, whole where the record has it. Every line is compared, those with tz at 80000000H too, which
	scroll.md's rule leaves out: they are counted against what it says."""
	shown = "records/scroll_ktable.txt"
	where = f"scroll.md:{start}"
	record = read_text(os.path.join(spec, "sgl", "records", "scroll_ktable.txt"), shown)
	head = " ".join(line[1:].strip() for line in record.split("\n") if re.match(r"# ", line))
	at = re.search(r"slKtableRA\((0x[0-9A-F]+), mode\) and slKtableRB\((0x[0-9A-F]+), mode\)", head)
	fill = re.search(r"512 longwords were filled with ([0-9A-F]{8}) before the call", head)
	fixed = search(r"With K_FIX, (\d+) matrices .*? the rule gives the nine longwords of the (\d+) whose tz isn't"
		r" -32768\.0\. Without K_FIX, (\d+) tables .*? the rule gives every coefficient of the (\d+) whose tz", text, where,
		"how many matrices the coefficient tables' rule gives")
	distance = search(r"(\d+) in (TV_\d+x\d+) after (\d+)\)", text, where, "the screen's distance after slPerspective")
	if not at or not fill:
		raise SpecError(f"{shown}'s head can't be read: the tables' addresses and the filling")
	tables, filling = [int(v, 16) for v in at.groups()], int(fill.group(1), 16)
	fill_code = [f"for (uint32_t k = 0; k < {4 * KTABLE_ROOM}; k++) vram[0x{table - VDP2_VRAM_START:X} + k] ="
		f" (uint8_t)(0x{filling:08X}UL >> (8 * (3 - (k & 3))))" for table in tables]
	runs, run, counts = [], None, {True: [0, 0], False: [0, 0]}
	lines = record.split("\n")
	for number, line in enumerate(lines, 1):
		at_line = f"{shown}:{number}"
		if not line or re.match(r"# |  ", line):
			continue
		m = re.fullmatch(KTABLE_HEAD, line)
		if m:
			width, height = tv_size(m.group(1))
			mode = int(m.group(3), 16)
			setup = matset_setup(width, height)
			if m.group(2):
				if (m.group(1), m.group(2)) != (distance.group(2), distance.group(3)):
					raise SpecError(f"{at_line}: scroll.md gives no distance for {line[3:]}")
				setup.insert(0, f"_sgl_system.screen_dist = {distance.group(1)} << 16;")
				setup[1:4] = [c for c in setup[1:4] if "screen_dist" not in c]
			setup += [f"slKtableRA((void *)0x{tables[0]:X}, 0x{mode:X});", f"slKtableRB((void *)0x{tables[1]:X}, 0x{mode:X});",
				"_sgl_rotation_commit();", f"for (int k = 0; k < {2 * TABLE_LONGS}; k++) saved[k] = long_at(0x{BASE_TABLES:X}"
				f" + 4 * (k % {TABLE_LONGS}) + 0x{TABLE_B:X} * (k / {TABLE_LONGS}));"]
			run = Run(name, f"{shown}, {line[3:]}", [], None, setup=setup)
			runs.append(run)
			continue
		k_fix = run is not None and bool(mode & 0x40)
		m = run and re.fullmatch(KTABLE_FIXED if k_fix else KTABLE_WRITTEN, line.strip())
		if not m:
			raise SpecError(f"{at_line}: can't be read: {line[:80]}")
		which = int(m.group(1)) & 1
		given = [int(v, 16) for v in m.group(2).split()]
		ruled = given[11] != 0x80000000
		counts[k_fix][0] += 1
		counts[k_fix][1] += ruled
		want = [0] * TABLE_LONGS
		if k_fix:
			nine = [int(v, 16) for v in m.group(3).split()]
		else:
			nine = [given[k] for k in (0, 3, 6, 1, 4, 7)] + [int(m.group(k), 16) for k in (3, 4, 5)]
		written = list(KTABLE_A_TO_F) + [KTABLE_KAST, KTABLE_KAST + 1, KTABLE_KAST + 2]
		for k, value in zip(written, nine):
			want[k] = value
		want[KTABLE_MX] = (given[9] - (width // 2 << 16)) & 0xFFFFFFFF
		want[KTABLE_MX + 1] = (given[10] - (height // 2 << 16)) & 0xFFFFFFFF
		kept = [k for k in range(TABLE_LONGS) if k not in written + [KTABLE_MX, KTABLE_MX + 1]]
		code = [] if k_fix and run.steps else list(fill_code)
		code += [f"memcpy(matrix, (FIXED[4][3]){fixed_matrix(given)}, sizeof(matrix))", "slLoadMatrix(matrix)",
			f"slCurRpara({which})", "slScrMatSet()"]
		check = compare_tables(BASE_TABLES + TABLE_B * which, want, kept, TABLE_LONGS * which)
		check += ["{", "\tuint32_t changed = 0, transparent = 0, sum = 0;",
			f"\tfor (uint32_t k = 0; k < {2 * KTABLE_ROOM}; k++) {{",
			f"\t\tconst uint32_t got = long_at((k < {KTABLE_ROOM} ? 0x{tables[which]:X} : 0x{tables[1 - which]:X})"
			f" + 4 * (k % {KTABLE_ROOM}));", f"\t\tchanged += got != 0x{filling:08X}UL;",
			f"\t\tif (k < {KTABLE_ROOM} && got != 0x{filling:08X}UL) {{",
			"\t\t\ttransparent += got == 0x80000000UL;", "\t\t\tsum += got * (k + 1);", "\t\t}", "\t}"]
		if k_fix:
			check += ["\tif (changed != 0) {", "\t\tfails++;",
				'\t\tprintf("DIFF %s: %u longwords written where the coefficients were, transparent %u, sum %08X\\n", label,'
				" (unsigned)changed, (unsigned)transparent, (unsigned)sum);", "\t}", "}"]
			run.steps.append(Step(at_line, "slScrMatSet()", code, None, check=check))
			continue
		longs, count80 = int(m.group(6)), int(m.group(7))
		places = [(0, m.group(8)), (int(m.group(9)), m.group(10)), (longs - 1, m.group(11))]
		check += [f"\tif (changed != {longs}) {{", "\t\tfails++;", f'\t\tprintf("DIFF %s: %u coefficient longwords written'
			f' where the record has {longs}\\n", label, (unsigned)changed);', "\t}"]
		whole = []
		for row in lines[number:]:
			if not row.startswith("  "):
				break
			whole += row.split()
		if whole and len(whole) != longs:
			raise SpecError(f"{at_line}: {len(whole)} coefficients under it, not {longs}")
		places = [(k, v) for k, v in enumerate(whole)] or places
		check += [f"\tif (transparent != {count80} || sum != 0x{m.group(12)}UL) {{", "\t\tfails++;",
			f'\t\tprintf("DIFF %s: the coefficients: %u at 80000000 and the sum %08X where the record has {count80} and'
			f' {m.group(12)}\\n", label, (unsigned)transparent, (unsigned)sum);', "\t}",
			"\tstatic const struct { uint32_t k, value; } places[] = { " + ", ".join(f"{{ {k}, 0x{v}UL }}"
			for k, v in places) + " };",
			"\tfor (uint32_t k = 0; k < sizeof(places) / sizeof(places[0]); k++) {",
			f"\t\tconst uint32_t got = long_at(0x{tables[which]:X} + 4 * places[k].k);",
			"\t\tif (got != places[k].value) {", "\t\t\tfails++;",
			'\t\t\tprintf("DIFF %s: coefficient longword %u is %08X where the record has %08X\\n", label,'
			" (unsigned)places[k].k, (unsigned)got, (unsigned)places[k].value);", "\t\t\tbreak;", "\t\t}", "\t}"]
		check += ["}"]
		run.steps.append(Step(at_line, "slScrMatSet()", code, None, check=check))
	got = counts[True] + counts[False]
	if got != [int(v) for v in fixed.groups()]:
		raise SpecError(f"{where}: its rule gives {', '.join(fixed.groups())}, and {shown} has {got}")
	print(f"     slScrMatSet: {shown}, {got[1]} of {got[0]} matrices with K_FIX and {got[3]} of {got[2]} tables without it"
		" under scroll.md's rule; the rest have tz at 80000000H, and all are compared (#947)")
	return runs


def matset_wrap_run(spec, name, start, text, ruled):
	"""records/slScrMatSet_wrap.txt (#541): part 1's tables, each from its matrix loaded with slLoadMatrix, then part
	2's: the unit matrix, Cx and Cy written into SGL's copy of table A (_sgl_rotation_table, sgl_internal.h), and the
	translation its head names, slScrMatSet after it taking Mx and My from the center kept beside the tables."""
	shown = "records/slScrMatSet_wrap.txt"
	record = read_text(os.path.join(spec, "sgl", "records", "slScrMatSet_wrap.txt"), shown)
	head = " ".join(line[1:].strip() for line in record.split("\n") if line.startswith("#"))
	tv = re.search(r"\b(TV_\d+x\d+)\b", head)
	at = re.search(r"slRparaInitSet with table A at 0x([0-9A-F]+)", head)
	written = re.search(r"that copy's longword (\d+) \(Cx and Cy\) was written ([0-9A-F]{8})H", head)
	moved = re.search(r"then slTranslate\(([^)]*)\) and slScrMatSet", head)
	if not (tv and at and written and moved) or int(at.group(1), 16) != BASE_TABLES:
		raise SpecError(f"{shown}'s head can't be read: its resolution, table A's address, the copy's write and the"
			" translation")
	width, height = tv_size(tv.group(1))
	translate = ", ".join(f"toFIXED({v.strip()})" for v in moved.group(1).split(","))
	steps, part1 = [], 0
	for number, line in enumerate(record.split("\n"), 1):
		if not line or line.startswith("#"):
			continue
		where = f"{shown}:{number}"
		m = re.fullmatch(r"(unit|copy|moved|(?:[0-9A-F]{8} ){11}[0-9A-F]{8}) -> ((?:[0-9A-F]{8} ?)+)", line.strip())
		table = m and [int(v, 16) for v in m.group(2).split()]
		if not m or len(table) != TABLE_LONGS:
			raise SpecError(f"{where}: can't be read: {line[:80]}")
		kind = m.group(1).strip()
		if kind == "unit":
			code = ["memcpy(matrix, (FIXED[4][3]){ { 1 << 16, 0, 0 }, { 0, 1 << 16, 0 }, { 0, 0, 1 << 16 },"
				" { 0, 0, 0 } }, sizeof(matrix))", "slLoadMatrix(matrix)", "slScrMatSet()"]
		elif kind == "copy":
			code = [f"_sgl_rotation_table(0)[{written.group(1)}] = 0x{written.group(2)}"]
		elif kind == "moved":
			code = [f"slTranslate({translate})", "slScrMatSet()"]
		else:
			part1 += 1
			given = [int(v, 16) for v in kind.split()]
			code = [f"memcpy(matrix, (FIXED[4][3]){fixed_matrix(given)}, sizeof(matrix))", "slLoadMatrix(matrix)",
				"slScrMatSet()"]
			kind = "slScrMatSet()"
		steps.append(Step(where, kind, code, None, check=compare_tables(BASE_TABLES, table)))
	if part1 != ruled:
		raise SpecError(f"scroll.md:{start}: #541's rule names {ruled} matrices, and {shown}'s part 1 has {part1}")
	return Run(name, shown, steps, len(steps), f"{shown}, its {ruled} matrices and part 2",
		setup=matset_setup(width, height))


def matconv_runs(spec, name, start, lines, regs, known, secs):
	"""slScrMatConv (#250): the matrix it leaves in every "conv" case of records/slScrMatSet.txt, where libsgl's
	slInversMatrix gives the case's inverse (the matrix after slScrMatConv with its third row's signs changed
	back). In the others what differs is slInversMatrix's arithmetic, which math.md doesn't reach yet (#256): those
	cases print UNREACHED and are counted, not checked."""
	cases, (width, height) = matset_cases(spec)
	_count, conv, says = matset_counts(secs)
	steps = []
	for where, kind, before, after, _table in cases:
		if kind != "conv":
			continue
		inverse = after[:6] + [(-w) & 0xFFFFFFFF for w in after[6:9]] + after[9:]
		code = [f"memcpy(matrix, (FIXED[4][3]){fixed_matrix(before)}, sizeof(matrix))", "slLoadMatrix(matrix)",
			"slInversMatrix()", "slGetMatrix(got)"]
		check = [f"static const FIXED inverse[4][3] = {fixed_matrix(inverse)};",
			f"static const FIXED after[4][3] = {fixed_matrix(after)};",
			"if (memcmp(got, inverse, sizeof(got)) != 0) {",
			'	printf("UNREACHED %d\\n", current_run);',
			"} else {",
			"	slLoadMatrix(matrix);",
			"	slScrMatConv();",
			"	slGetMatrix(got);",
			"	checked++;",
			"	for (int k = 0; k < 12; k++) {",
			"		if (got[k / 3][k % 3] != after[k / 3][k % 3]) {",
			"			fails++;",
			'			printf("DIFF %s: element %d of the matrix is %08X where the record has %08X\\n", label, k,'
			" (unsigned)got[k / 3][k % 3], (unsigned)after[k / 3][k % 3]);",
			"			break;",
			"		}",
			"	}",
			"}"]
		steps.append(Step(where, "conv: slScrMatConv()", code, None, check=check))
	return Run(name, "records/slScrMatSet.txt", steps, conv, says, setup=matset_setup(width, height),
		unreached="libsgl's slInversMatrix doesn't give the record's inverse there (#256)")


def past_copy_runs(spec, name, start, lines, regs, known, secs):
	"""Past 11FH (#521): the numbers #380 swept past the copy's last register and before its first. SGL writes
	there, in its own memory; libsgl writes nothing (Sebas, 06-12-2026: scroll.c, _sgl_byte_or), and the
	numbers that still name the copy write its byte by the section's rule. Every state also checks the guard
	words around the copy (sgl_internal.h)."""
	text = section_text(lines)
	where = f"scroll.md:{start}"
	m = search(r"The number, past the registers \(#380\): the call writes the argument's low byte(.*?) to the byte at"
		r" SGL's copy of the registers \(the `VDP2_\*` symbols\) \+ ([0-9A-F]+)H \+ the number", text, where,
		"the byte the number names")
	base = int(m.group(2), 16)
	keep = 0
	if m.group(1).strip():
		keep_text = search(r"becomes \(old byte AND ([0-9A-F]+)H\) OR the argument's low byte", text, where,
			"the bits the byte keeps")
		keep = int(keep_text.group(1), 16)
	sweep = search(r"offsets (.+?), each with ([0-9A-F]+)H and then ([0-9A-F]+)H", text, where, "the offsets")
	offsets = []
	for item in listed(sweep.group(1)):
		ends = [int(e[:-1], 16) for e in item.split(" to ")]
		offsets += list(range(ends[0], ends[-1] + 1))
	before = re.search(r"lands before the copy: (.+?) bytes before it got the argument", text)
	offsets += [-hex_number(b) for b in listed(before.group(1))] if before else []
	values = [int(sweep.group(2), 16), int(sweep.group(3), 16)]
	state = base_regs()
	steps = []
	for offset in offsets:
		for value in values:
			number = offset - base
			call = f"{name}({number}, 0x{value:02X})"
			if 0 <= offset < 2 * REG_COUNT:
				shift = 8 if offset % 2 == 0 else 0
				old = (state[offset // 2] >> shift) & 0xFF
				new = (old & keep) | value
				state[offset // 2] = (state[offset // 2] & ~(0xFF << shift)) | (new << shift)
			expected = {2 * k: v for k, v in enumerate(state) if v != base_regs()[k]}
			steps.append(Step(where, call, line_code(call, where, regs, known), expected))
	return Run(name, "past 11FH (#521)", steps)


# The rules of #380 for CLOFEN and CLOFSL, as scroll.md words them, and what each gives from (CLOFEN, CLOFSL, the
# argument). A section whose rule reads otherwise fails: the rule changed and this test must follow it.
CLOF_RULES = {
	"slColOffsetAUse": ("CLOFEN gets the argument's bits ORed in, and CLOFSL loses them (CLOFSL AND NOT the argument):"
		" a screen given to offset A is taken off offset B; every other bit of both stays.",
		lambda en, sl, a: (en | a, sl & ~a & 0xFFFF)),
	"slColOffsetBUse": ("CLOFEN and CLOFSL both get the argument's bits ORed in; every other bit of both stays.",
		lambda en, sl, a: (en | a, sl | a)),
}


def clof_runs(spec, name, start, lines, regs, known, secs):
	"""slColOffsetAUse and slColOffsetBUse (#380): every line of the sweep the section describes, CLOFEN and CLOFSL set
	before each call to each pair of the values it names, with the argument 0 and each of its bits alone."""
	text = section_text(lines)
	where = f"scroll.md:{start}"
	m = search(r"The rule \(#380\): (.+?) Measured \(#380\): [^:]+: (\d+) lines, CLOFEN and CLOFSL set before each"
		r" call to (.+?) each \((\w+) pairs\), each with the argument 0 and each of its bits alone", text, where,
		f"{name}'s rule and its sweep")
	sentence, rule = CLOF_RULES[name]
	if m.group(1) != sentence:
		raise SpecError(f"{where}: {name}'s rule reads \"{m.group(1)}\", where this test has \"{sentence}\"")
	values = [int(v, 16) for v in listed(m.group(3))]
	pairs = [(en, sl) for en in values for sl in values]
	if NUMBER_WORDS.get(m.group(4)) != len(pairs) and m.group(4) != str(len(pairs)):
		raise SpecError(f"{where}: it says {m.group(4)} pairs, and {len(values)} values make {len(pairs)}")
	steps = []
	for en, sl in pairs:
		for arg in [0] + [1 << b for b in range(16)]:
			call = f"{name}(0x{arg:X})"
			code = [f"*_sgl_vdp2_reg(0x{regs['CLOFEN']:X}) = 0x{en:04X}", f"*_sgl_vdp2_reg(0x{regs['CLOFSL']:X}) = 0x{sl:04X}"]
			code += line_code(call, where, regs, known)
			new_en, new_sl = rule(en, sl, arg)
			base = base_regs()
			expected = {off: v for off, v in ((regs["CLOFEN"], new_en), (regs["CLOFSL"], new_sl)) if v != base[off >> 1]}
			steps.append(Step(where, f"CLOFEN {en:04X}, CLOFSL {sl:04X}: {call}", code, expected))
	return Run(name, "#380", steps, int(m.group(2)), f"its section in scroll.md (line {start})")


# The rule of #380 for slKtableRA and slKtableRB, as scroll.md words it: the words each section must have, and what
# they give. (KTCTL, KTAOF, the high byte's shift, the mode's mask, the table's index.)
KTABLE_WORDS = {
	"slKtableRA": ["KTCTL = (old KTCTL AND FF00H) OR the mode, all 16 bits of the mode",
		"KTAOF = (old KTAOF AND FF00H) OR the offset.", "In SGL's copy of rotation parameter table A"],
	"slKtableRB": ["KTCTL = (old KTCTL AND 00FFH) OR the mode shifted left by 8, in 16 bits",
		"KTAOF = (old KTAOF AND 00FFH) OR the offset shifted left by 8.",
		"In SGL's copy of rotation parameter table B"],
}
KTABLE_SHARED = ["(address >> 18) AND 7 with 2-word coefficients, and (address >> 17) AND 7 when the mode's bit 1 is set",
	"RAMCTL changes only when the mode's bit 5 is set: of its four 2-bit bank fields, the one of bank (address >> 17)"
	" AND 3 gets 01 (coefficient table), any other that held 01 gets 00, and bits 15 to 8 stay",
	"KAst becomes ((address >> 2) AND FFFFH) << 16 with 2-word coefficients and ((address >> 1) AND FFFFH) << 16 with"
	" 1-word ones", "Nothing else in either table changes."]


def ktable_rule(name, ramctl, ktctl, ktaof, address, mode):
	"""(RAMCTL, KTCTL, KTAOF, KAst) after the call, by the rule KTABLE_WORDS reads."""
	one_word = mode & 0x2
	offset = (address >> (17 if one_word else 18)) & 7
	if name == "slKtableRA":
		ktctl = (ktctl & 0xFF00) | mode
		ktaof = (ktaof & 0xFF00) | offset
	else:
		ktctl = ((ktctl & 0x00FF) | (mode << 8)) & 0xFFFF
		ktaof = (ktaof & 0x00FF) | (offset << 8)
	if mode & 0x20:
		bank = (address >> 17) & 3
		for f in range(4):
			field = (ramctl >> (2 * f)) & 3
			if f == bank:
				field = 1
			elif field == 1:
				field = 0
			ramctl = (ramctl & ~(3 << (2 * f))) | (field << (2 * f))
	kast = ((address >> (1 if one_word else 2)) & 0xFFFF) << 16
	return ramctl, ktctl, ktaof, kast


def ktable_rule_runs(spec, name, start, lines, regs, known, secs):
	"""slKtableRA and slKtableRB (#380): the rule over the sweep its section describes: from each starting RAMCTL,
	KTCTL and KTAOF it names, the mode 0, each bit alone and every combination of bits 6 to 0 at 0x25E00000, then
	each address it names with each 2-word and 1-word mode. After each call the registers, and both tables in VRAM
	after the V-blank's copy: the call's table with the KAst the rule gives, the rest as slInitSystem left it."""
	text = section_text(lines)
	where = f"scroll.md:{start}"
	for words in KTABLE_WORDS[name] + KTABLE_SHARED:
		if words not in text:
			raise SpecError(f"{where}: {name}'s rule doesn't say \"{words}\" any more: this test must follow it")
	m = search(r"each starting from RAMCTL ([0-9A-F]{4}), KTCTL 0 and KTAOF 0 \(or from RAMCTL (.+?), or KTCTL and"
		r" KTAOF (.+?)\): the mode 0 and each bit alone, every combination of its bits 6 to 0, and the address"
		r" (0x[0-9A-F]{8}) with each of its bits (\d+) to (\d+) alone and (.+?) with modes (.+?);"
		r" then \d+ lines in a program of \d+ with 1-word modes \((.+?)\)", text, where, f"{name}'s sweep")
	first = int(m.group(1), 16)
	starts = [(int(v, 16), 0, 0) for v in [m.group(1)] + listed(m.group(2))]
	starts += [(first, int(v, 16), int(v, 16)) for v in listed(m.group(3))]
	base_address = int(m.group(4), 16)
	addresses = [base_address | (1 << b) for b in range(int(m.group(5)), int(m.group(6)) + 1)]
	addresses += [int(v, 16) for v in listed(m.group(7))]
	modes = [int(v, 16) for v in listed(m.group(8))] + [int(v, 16) for v in listed(m.group(9))]
	calls = [(base_address, mode) for mode in sorted(set([0] + [1 << b for b in range(16)] + list(range(128))))]
	calls += [(address, mode) for address in addresses for mode in modes]
	table = 0 if name == "slKtableRA" else 1
	kast = table * TABLE_LONGS + table_members(spec)["KAST"][0] // 4
	tables = base_vram0()
	base = base_regs()
	steps = []
	for ramctl, ktctl, ktaof in starts:
		for address, mode in calls:
			call = f"{name}((void *)0x{address:08X}, 0x{mode:04X})"
			code = [f"*_sgl_vdp2_reg(0x{regs[r]:X}) = 0x{v:04X}" for r, v in
				(("RAMCTL", ramctl), ("KTCTL", ktctl), ("KTAOF", ktaof))] + line_code(call, where, regs, known)
			r, c, o, k = ktable_rule(name, ramctl, ktctl, ktaof, address, mode)
			expected = {regs[n]: v for n, v in (("RAMCTL", r), ("KTCTL", c), ("KTAOF", o)) if v != base[regs[n] >> 1]}
			text_step = f"RAMCTL {ramctl:04X}, KTCTL {ktctl:04X}, KTAOF {ktaof:04X}: {call}"
			steps.append(Step(where, text_step, code, expected))
			want = []
			for t in range(2):
				for j in range(TABLE_LONGS):
					b = tables[t * TABLE_B + 4 * j:t * TABLE_B + 4 * j + 4]
					want.append((b[0] << 24) | (b[1] << 16) | (b[2] << 8) | b[3])
			want[kast] = k
			check = ["_sgl_rotation_commit();", "checked++;",
				f"static const uint32_t want[{2 * TABLE_LONGS}] = {{ " + ", ".join(f"0x{v:08X}" for v in want) + " };",
				f"for (int k = 0; k < {2 * TABLE_LONGS}; k++) {{",
				f"\tconst uint32_t got = long_at(0x{BASE_TABLES:X} + 4 * (k % {TABLE_LONGS}) + 0x{TABLE_B:X} * (k / {TABLE_LONGS}));",
				"\tif (got != want[k]) {",
				"\t\tfails++;",
				'\t\tprintf("DIFF %s: longword %d is %08X where the rule gives %08X\\n", label, k,'
				" (unsigned)got, (unsigned)want[k]);",
				"\t\tbreak;",
				"\t}",
				"}"]
			steps.append(Step(where, text_step + ", the tables", [], None, check=check))
	return Run(name, "#380 rule", steps)


# slMapNbg0's rule (scroll.md), which slMapNbg2's names with NBG2's registers: the page size from the pattern name
# size and the cell size, the words each section must have.
MAP_WORDS = {
	"slMapNbg0": ["plane = (address / page size) & 63, B and A in the high and low byte of MPABN0, D and C in MPCDN0",
		"The map offset (bits 2 to 0 of MPOFN) is bits 2 to 0 of A / page size / 64; B, C and D don't reach it; bit 3"
		" goes to 0 and the other bits of MPOFN stay",
		"2000H bytes with 1-word pattern names (bit 15 of PNCN0 at 1) and 1 by 1 cells (bit 0 of CHCTLA at 0), 4000H"
		" with 2 words and 1 by 1, 800H with 1 word and 2 by 2, 1000H with 2 words and 2 by 2"],
	"slMapNbg2": ["The rule (#380): slMapNbg0's, with NBG2's registers: the page size from PNCN2's bit 15 (the pattern"
		" name size) and CHCTLB's bit 0 (the cell size) as SGL keeps them, the map offset in MPOFN's bits 10 to 8,"
		" and the four planes in MPABN2 and MPCDN2. The call never writes PNCN2."],
}


def map_nbg2_rule(pncn, chctlb, mpofn, a, b, c, d):
	"""(MPABN2, MPCDN2, MPOFN) by slMapNbg0's rule with NBG2's registers."""
	page = {(True, False): 0x2000, (False, False): 0x4000, (True, True): 0x800, (False, True): 0x1000}[
		(bool(pncn & 0x8000), bool(chctlb & 0x1))]
	plane = lambda address: (address // page) & 63
	offset = (a // page // 64) & 7
	return (plane(b) << 8) | plane(a), (plane(d) << 8) | plane(c), (mpofn & ~0x0F00) | (offset << 8)


def map_nbg2_runs(spec, name, start, lines, regs, known, secs):
	"""slMapNbg2 (#380): its two calls from the base state, as the section gives them, and slMapNbg0's rule with
	NBG2's registers over SGL's copies of PNCN2 and CHCTLB set to each value the section names before them, with
	those two calls and slMapNbg0's example address (25E00000H), the one of them that reaches the map offset."""
	text = section_text(lines)
	where = f"scroll.md:{start}"
	for words in MAP_WORDS[name]:
		if words not in text:
			raise SpecError(f"{where}: {name}'s rule doesn't say \"{words}\" any more: this test must follow it")
	n0_start, n0_lines = secs["slMapNbg0"]
	for words in MAP_WORDS["slMapNbg0"]:
		if words not in section_text(n0_lines):
			raise SpecError(f"scroll.md:{n0_start}: slMapNbg0's rule doesn't say \"{words}\" any more")
	# The example of slMapNbg0's section, the one address that reaches the map offset: given as A, B, C and D.
	example = search(r"with ([0-9A-F]+)H-byte pages ([0-9A-F]{8})H gives the offset (\d+)", section_text(n0_lines),
		f"scroll.md:{n0_start}", "slMapNbg0's example of the map offset")
	example_address = int(example.group(2), 16)
	if (example_address // int(example.group(1), 16) // 64) & 7 != int(example.group(3)):
		raise SpecError(f"scroll.md:{n0_start}: the rule doesn't give slMapNbg0's example")
	calls = re.findall(r"`(slMapNbg2\(\(void\*\)0x[0-9A-F]+, \(void\*\)0x[0-9A-F]+, \(void\*\)0x[0-9A-F]+,"
		r" \(void\*\)0x[0-9A-F]+\))`", text)
	if len(calls) != 2:
		raise SpecError(f"{where}: slMapNbg2's two calls can't be read")
	args = [[int(v, 16) for v in re.findall(r"0x([0-9A-F]+)", call)] for call in calls]
	sweep_calls = calls + [f"slMapNbg2((void*)0x{example_address:08X}, (void*)0x{example_address:08X},"
		f" (void*)0x{example_address:08X}, (void*)0x{example_address:08X})"]
	sweep_args = args + [[example_address] * 4]
	m = search(r"from the base state \(PNCN2 ([0-9A-F]{4}), ([0-9A-F]+)H pages\) the same two calls give ([0-9A-F]{4})"
		r" and ([0-9A-F]{4})", text, where, "the two calls from the base state")
	base = base_regs()
	pncn, chctlb, mpofn = (base[regs[r] >> 1] for r in ("PNCN2", "CHCTLB", "MPOFN"))
	if int(m.group(1), 16) != pncn:
		raise SpecError(f"{where}: the base state's PNCN2 is {pncn:04X}, not {m.group(1)}")
	steps = []
	for k, call in enumerate(calls):
		ab, cd, of = map_nbg2_rule(pncn, chctlb, mpofn, *args[k])
		if k == len(calls) - 1 and (ab, cd) != (int(m.group(3), 16), int(m.group(4), 16)):
			raise SpecError(f"{where}: the rule gives {ab:04X} and {cd:04X} from the base state, not {m.group(3)}"
				f" and {m.group(4)}")
		expected = {regs[n]: v for n, v in (("MPABN2", ab), ("MPCDN2", cd), ("MPOFN", of)) if v != base[regs[n] >> 1]}
		steps.append(Step(where, f"from the base state: {call}", line_code(call, where, regs, known), expected))
	m = search(r"with SGL's copies of PNCN2 \((.+?)\) and CHCTLB \((.+?)\) set before the call", text, where,
		"the PNCN2 and CHCTLB values")
	for p in [int(v, 16) for v in listed(m.group(1))]:
		for c in [int(v, 16) for v in listed(m.group(2))]:
			for k, call in enumerate(sweep_calls):
				code = [f"*_sgl_vdp2_reg(0x{regs['PNCN2']:X}) = 0x{p:04X}", f"*_sgl_vdp2_reg(0x{regs['CHCTLB']:X}) = 0x{c:04X}"]
				code += line_code(call, where, regs, known)
				ab, cd, of = map_nbg2_rule(p, c, mpofn, *sweep_args[k])
				values = (("PNCN2", p), ("CHCTLB", c), ("MPABN2", ab), ("MPCDN2", cd), ("MPOFN", of))
				expected = {regs[n]: v for n, v in values if v != base[regs[n] >> 1]}
				steps.append(Step(where, f"PNCN2 {p:04X}, CHCTLB {c:04X}: {call}", code, expected))
	return Run(name, "#380", steps)


# The resolutions records/slScrAutoDisp_banks.txt's lines name, as TVMD's fields (ST-058-R2 2.4, TV Screen Mode
# Register: HRESO, bits 2 to 0, 0 to 3 for 320, 352, 640 and 704 dots; LSMD, bits 7 and 6, 3 for double-density
# interlace, 448 lines with VRESO 0), set over the base state's TVMD (m224, 8100H: HRESO, LSMD and VRESO 0). What
# the call reads of TVMD is HRESO (scroll.md); the other registers a resolution's base state has (SPCTL) are left as
# m224's in both the copy and what it is compared with.
TVMD_HRESO_MASK = 0x0007
TVMD_LSMD_SHIFT = 6
TVMD_LSMD_MASK = 0x00C0
RESOLUTIONS = {"TV_320x224": (0, 0), "TV_352x224": (1, 0), "TV_640x224": (2, 0), "TV_704x224": (3, 0),
	"TV_320x448": (0, 3)}
AUTO_FILES = ("slScrAutoDisp", "slScrAutoDisp_banks")
AUTO_RETURNS = {"00000000": "false", "FFFFFFFF": "true"}
AUTO_NO_RETURN = "did not return within 120 frames"


def auto_disp_line(line, where, regs, known, base):
	"""One line of slScrAutoDisp's records: (its text, C, the registers that differ from the base state). Each line
	starts from the base state; the call's 32 bits are checked as the header's bool (FFFFFFFFH true, 0 false), and a
	call that didn't return must fail (true) and write nothing (scroll.md: the rule fails every one)."""
	m = re.fullmatch(r"(?:\[(\w+)\] )?(.*) -> (.*)", line)
	if not m or (m.group(1) and m.group(1) not in RESOLUTIONS):
		raise SpecError(f"{where}: can't be read: {line[:80]}")
	parts = statements(m.group(2))
	call = parts[-1]
	if not re.fullmatch(r"slScrAutoDisp\(0x[0-9A-F]+\)", call):
		raise SpecError(f"{where}: its last statement isn't a call of slScrAutoDisp: {call[:80]}")
	code = ["base_load() /* the base state before every line */"]
	expected = {}
	tvmd = base[regs["TVMD"] >> 1]
	if m.group(1):
		hreso, lsmd = RESOLUTIONS[m.group(1)]
		tvmd = (tvmd & ~(TVMD_HRESO_MASK | TVMD_LSMD_MASK)) | hreso | (lsmd << TVMD_LSMD_SHIFT)
		code.append(f"*_sgl_vdp2_reg(0x{regs['TVMD']:03X}) = 0x{tvmd:04X} /* {m.group(1)} */")
	code += [statement_code(s, where, regs, known) for s in parts[:-1]]
	if m.group(3) == AUTO_NO_RETURN:
		want = "true"
		for s in parts[:-1]:
			w = re.fullmatch(r"VDP2_([A-Z0-9]+) = 0x([0-9A-F]+)", s)
			if not w:
				raise SpecError(f"{where}: a statement this test can't follow: {s[:80]}")
			expected[regs[w.group(1)]] = int(w.group(2), 16)
	else:
		r = re.fullmatch(r"returns ([0-9A-F]{8})(?:; (.*))?", m.group(3))
		if not r or r.group(1) not in AUTO_RETURNS:
			raise SpecError(f"{where}: can't be read: {m.group(3)[:80]}")
		want = AUTO_RETURNS[r.group(1)]
		# Two lines of the banks' record say "no register differs" where the others say "no VDP2 register differs".
		state = r.group(2) or "no VDP2 register differs"
		expected = line_state("no VDP2 register differs" if state == "no register differs" else state, where, regs)
	if tvmd != base[regs["TVMD"] >> 1]:
		expected.setdefault(regs["TVMD"], tvmd)
	expected = {off: v for off, v in expected.items() if v != base[off >> 1]}
	label = c_string(f"{where}: {call}")
	code.append(f'{{ const bool r = {call}; if (r != {want}) {{ fails++; printf("DIFF slScrAutoDisp {label}: returns'
		f' %d where the record gives {want}\\n", (int)r); }} }}')
	return line, code, expected


def auto_disp_runs(spec, name, start, lines, regs, known, secs):
	"""slScrAutoDisp (#522, #531): each line of its two records from the base state, forward and reversed, the
	return and every register compared. How many lines each has is what its section says."""
	text = section_text(lines)
	where = f"scroll.md:{start}"
	first = int(search(r"The record has the (\d+) distinct lines", text, where, "records/slScrAutoDisp.txt's lines")
		.group(1))
	both = int(search(r"and the (\d+) lines of the two records", text, where, "the two records' lines").group(1))
	counts = {"slScrAutoDisp": first, "slScrAutoDisp_banks": both - first}
	base = base_regs()
	runs = []
	for file in AUTO_FILES:
		shown = f"records/{file}.txt"
		steps = []
		for number, line in enumerate(read_text(os.path.join(spec, "sgl", "records", f"{file}.txt"), shown)
				.split("\n"), 1):
			if line.startswith("#") or not line:
				continue
			text_, code, expected = auto_disp_line(line, f"{shown}:{number}", regs, known, base)
			steps.append(Step(f"{shown}:{number}", text_, code, expected))
		for label, order in (("forward", steps), ("reversed", steps[::-1])):
			runs.append(Run(name, f"{file} {label}", list(order), counts[file], f"its section in scroll.md"
				f" (line {start})"))
	return runs + places_runs(spec, name, regs, base, where, text)


# records/slScrAutoDisp_places.txt (#934, #1040): where the screens' data is, by the calls that give it. The file's
# parts by the first words of their "##" lines, and the words its lines are made of.
PLACES_FILE = "slScrAutoDisp_places"
PLACES_BANKS = {"A0": 0x25E00000, "A1": 0x25E20000, "B0": 0x25E40000, "B1": 0x25E60000}
PLACES_CELLS_AT = 0x2000	# "a bank's name is its address plus 2000H"
PLACES_COLORS = {"16": 0, "256": 1, "2048": 2, "32768": 3, "16M": 4, "1M": 4}	# NxCHCN
PLACES_SIZES = {"512x256": 0, "512x512": 1, "1024x256": 2, "1024x512": 3}	# NxBMSZ
PLACES_REDUCTIONS = {"1": 0, "1/2": 1, "1/4": 2}	# ZMCTL's bits of a screen
PLACES_CRAM = 0x25F00000
PLACES_RESULT = r"([0F]) ([0-9A-F]{8}) ([0-9A-F]{8}) ([0-9A-F]{8}) ([0-9A-F]{8})"


def places_page(nbg, address, data="PNB_1WORD"):
	return f"slPageNbg{nbg}((void *)0x{address:08X}, (void *)0x{PLACES_CRAM:X}, {data})"


def places_map(nbg, addresses):
	return f"slMapNbg{nbg}({', '.join(f'(void *)0x{a:08X}' for a in addresses)})"


def places_colors(nbg, colors):
	return f"slCharNbg{nbg}(0x{PLACES_COLORS[colors] << 4:X}, CHAR_SIZE_1x1)"


def places_bitmap(nbg, colors, size, address):
	return (f"slBitMapNbg{nbg}(0x{PLACES_COLORS[colors] << 4:X}, 0x{PLACES_SIZES[size] << 2 | 2:X},"
		f" (void *)0x{address:08X})")


def places_bits(regs, name, mask, value):
	"""Bits of SGL's copy of a register, as a program writes them."""
	reg = f"*_sgl_vdp2_reg(0x{regs[name]:03X})"
	return f"{reg} = (uint16_t)(({reg} & ~0x{mask:X}) | 0x{value:X})"


def places_split(regs, text):
	return places_bits(regs, "RAMCTL", 0x300, (0x100 if "A" in text else 0) | (0x200 if "B" in text else 0))


def places_address(text):
	"""An address of the record: a bank's name, a place in VRAM or a whole address."""
	if text in PLACES_BANKS:
		return PLACES_BANKS[text]
	return int(text, 16) + (0 if len(text) == 8 else PLACES_BANKS["A0"])


def places_step(text, regs, kept):
	"""One line of the second or the fourth part: (its C statements, the screens' bits). kept is what the lines before
	it leave that a line doesn't repeat, the bit map's address."""
	def bitmap(nbg, colors, size, banks, at):
		if banks or at:
			kept["bitmap"] = places_address(at or banks.split()[0])
		return [places_bitmap(nbg, colors, size, kept["bitmap"])]

	size = r"(\d+x\d+)"
	banks = r"((?: [AB][01])*)"
	color = r"(\d+M?)"
	rules = [
		(rf"NBG([01]) bit map {size} {color} colors by CHCTLA's copy alone", lambda n, s, c: (
			[places_bits(regs, "CHCTLA", 0x7E << (8 * int(n)), (PLACES_COLORS[c] << 4 | PLACES_SIZES[s] << 2 | 2)
				<< (8 * int(n)))], 1 << int(n))),
		(rf"the same with {size} in CHCTLA's copy", lambda s: (
			[places_bits(regs, "CHCTLA", 0xC, PLACES_SIZES[s] << 2)], 1)),
		(rf"the same with {color} colors in CHCTLA's copy", lambda c: (
			[places_bits(regs, "CHCTLA", 0x70, PLACES_COLORS[c] << 4)], 1)),
		(r"cells ([AB][01]), map ([AB][01])", lambda c, m: ([places_colors(0, "16"),
			places_page(0, PLACES_BANKS[c] + PLACES_CELLS_AT), places_map(0, [PLACES_BANKS[m]] * 4)], 1)),
		(rf"(?:NBG([01]) )?bitmap {size} {color} colors at ([0-9A-F]+)(?: again)?", lambda n, s, c, at: (
			bitmap(int(n or 0), c, s, "", at), 1 << int(n or 0))),
		(rf"bitmap {color} {size}{banks}", lambda c, s, b: (bitmap(0, c, s, b, ""), 1)),
		(rf"slCharNbg0 {color} colors", lambda c: ([places_colors(0, c)], 1)),
		(r"(1 )?map ([AB][01])(?: with the bit map on)?", lambda n, b: (
			[places_map(1 if n else 0, [PLACES_BANKS[b]] * 4)], 2 if n else 1)),
		(r"map ([AB][01]) ([AB][01]) ([AB][01]) ([AB][01])", lambda *b: (
			[places_map(0, [PLACES_BANKS[x] for x in b])], 1)),
		(rf"(?:{color} )?page ([AB][01])(?: (CN_12BIT|2WORD)| with the bit map on)?", lambda c, b, w: (
			([places_colors(0, c)] if c else []) + [places_page(0, PLACES_BANKS[b] + PLACES_CELLS_AT,
			{None: "PNB_1WORD", "CN_12BIT": "PNB_1WORD | CN_12BIT", "2WORD": "PNB_2WORD"}[w])], 1)),
		(r"page ([0-9A-F]{5}|[0-9A-F]{8})", lambda a: ([places_page(0, places_address(a))], 1)),
		(color, lambda c: ([places_colors(0, c)], 1)),
		(r"1 page ([AB][01]), map default", lambda b: ([places_page(1, PLACES_BANKS[b] + PLACES_CELLS_AT)], 2)),
		(r"1(?: page ([AB][01]))?, (no bank split|no split|A split|B split|both)", lambda b, s: (
			([places_page(1, PLACES_BANKS[b] + PLACES_CELLS_AT)] if b else []) +
			[places_split(regs, "A B" if s == "both" else s.split(" ")[0] if s[1] == " " else "")], 2)),
	]
	for pattern, statements_of in rules:
		m = re.fullmatch(pattern, text)
		if m:
			return statements_of(*m.groups())
	return None


def places_layout(text, regs):
	"""One random layout: (its C statements, the screens' bits)."""
	code, screens = [], 0
	parts = text.split("; ")
	split = parts.pop() if parts[-1].startswith("split") else ""
	for part in parts:
		m = re.fullmatch(r"NBG([0-3]) (?:c ([AB][01])/([AB][01])|b ([AB][01]) (\d+x\d+)) (\w+) (1|1/2|1/4)", part)
		if not m:
			return None
		nbg, cells, map_, first, size, colors, reduction = m.groups()
		if first:
			code.append(places_bitmap(nbg, colors, size, PLACES_BANKS[first]))
		else:
			code += [places_colors(nbg, colors), places_page(nbg, PLACES_BANKS[cells] + PLACES_CELLS_AT),
				places_map(nbg, [PLACES_BANKS[map_]] * 4)]
		if int(nbg) < 2:
			code.append(places_bits(regs, "ZMCTL", 3 << (8 * int(nbg)), PLACES_REDUCTIONS[reduction] << (8 * int(nbg))))
		elif reduction != "1":
			return None
		screens |= 1 << int(nbg)
	return code + [places_split(regs, split[len("split"):])], screens


def places_check(where, text, regs, base, code, screens, result):
	"""A line's step: its calls, slScrAutoDisp, the return and every register of SGL's copy against what the line
	gives, BGON's by scroll.md's rule. A call that fails, or that didn't return, must change nothing."""
	m = re.fullmatch(PLACES_RESULT, result)
	if not m and result != "no return":
		raise SpecError(f"{where}: can't be read: {result[:80]}")
	found = bool(m) and m.group(1) == "0"
	cyc = regs["CYCA0L"] >> 1
	bgon = regs["BGON"] >> 1
	check = [f"static uint16_t now[{REG_COUNT}];", "checked++;",
		f"for (int k = 0; k < {REG_COUNT}; k++) now[k] = *_sgl_vdp2_reg((uint32_t)k * 2);",
		f"const bool r = slScrAutoDisp(0x{screens:X});", "bool same = true;"]
	if found:
		words = [m.group(g)[at:at + 4] for g in range(2, 6) for at in (0, 4)]
		check += [f"now[{cyc + k}] = 0x{w};" for k, w in enumerate(words)]
		check.append(f"now[{bgon}] = (uint16_t)((now[{bgon}] & 0xFF00) | 0x{screens:X});")
	check += [f"for (int k = 0; k < {REG_COUNT}; k++) same = same && (*_sgl_vdp2_reg((uint32_t)k * 2) == now[k]);",
		f"if (r != {'false' if found else 'true'} || !same) {{", "\tfails++;",
		f"\tconst int c = {cyc};",
		'\tprintf("DIFF %s: returns %d and gives %04X%04X %04X%04X %04X%04X %04X%04X\\n", label, (int)r, '
		+ ", ".join(f"*_sgl_vdp2_reg((uint32_t)(c + {k}) * 2)" for k in range(8)) + ");", "}"]
	return Step(where, text, code, None, check=check)


def places_runs(spec, name, regs, base, where, text):
	"""records/slScrAutoDisp_places.txt: its parts in the order the programs made them. Each run starts from
	slInitSystem's state, as a program of its own; the random layouts' nine end at the calls that didn't return."""
	m = search(r"each screen with its cells and its maps in each pair of banks \((\d+) cases\).*?not split \((\d+) steps\),"
		r" and (\d+) random layouts of one to four screens in (\w+) runs", text, where, "the places' record")
	last = search(r"the (\d+) steps at the record's end", text, where, "the places' last steps")
	if m.group(4) != "nine":
		raise SpecError(f"{where}: the random layouts are in {m.group(4)} runs, not nine")
	shown = f"records/{PLACES_FILE}.txt"
	parts = []
	for number, line in enumerate(read_text(os.path.join(spec, "sgl", "records", f"{PLACES_FILE}.txt"), shown)
			.split("\n"), 1):
		if line.startswith("## "):
			parts.append([])
		elif line and not line.startswith("#"):
			parts[-1].append((f"{shown}:{number}", line))
	if len(parts) != 4:
		raise SpecError(f"{shown}: {len(parts)} parts, not 4")
	cases = []
	for part, lines in enumerate(parts):
		kept = {"bitmap": PLACES_BANKS["A0"]}
		steps = []
		for at, line in lines:
			words, _, result = line.partition(" -> ")
			if part == 0:
				one = re.fullmatch(r"NBG([0-3]): cells ([AB][01]), map ([AB][01])", words)
				read = one and ([places_colors(one.group(1), "16"),
					places_page(one.group(1), PLACES_BANKS[one.group(2)] + PLACES_CELLS_AT),
					places_map(one.group(1), [PLACES_BANKS[one.group(3)]] * 4)], 1 << int(one.group(1)))
			else:
				read = places_layout(words, regs) if part == 2 else places_step(words, regs, kept)
			if not read:
				raise SpecError(f"{at}: can't be read: {words[:80]}")
			steps.append(places_check(at, line, regs, base, read[0], read[1], result))
		cases.append(steps)
	says = f"slScrAutoDisp's section in scroll.md ({where})"
	runs = [Run(name, "places, one screen", cases[0], int(m.group(1)), says),
		Run(name, "places, step by step", cases[1], int(m.group(2)), says,
			# The record says NBG0 began with 16 colors; for NBG1 it says nothing, and its eight lines have one
			# character read each, 16 colors' (Table 3.3), where slInitSystem's state has 256.
			setup=[f"{places_colors(0, '16')};", f"{places_page(0, PLACES_BANKS['A0'] + PLACES_CELLS_AT)};",
				f"{places_colors(1, '16')};"])]
	nine = [[]]
	for step in cases[2]:
		nine[-1].append(step)
		if step.text.endswith("no return"):
			nine.append([])
	if nine.pop() or len(nine) != 9:
		raise SpecError(f"{shown}: the random layouts don't end each run at a call that didn't return, nine times")
	returned = sum(len(run) - 1 for run in nine)
	if returned != int(m.group(3)):
		raise SpecError(f"{shown}: {returned} random layouts that returned, where scroll.md says {m.group(3)}")
	runs += [Run(name, f"places, random {k}", run, len(run), says) for k, run in enumerate(nine, 1)]
	runs.append(Run(name, "places, which call moves which", cases[3], int(last.group(1)), says))
	return runs


# What a control of #947 puts in scroll.c: the largest depth in size among the screen's four corners alone.
CORNERS_REACH = """static int64_t
corners_reach(const fix16_screen_depth_t *depth, uint32_t width, uint32_t height)
{
	int64_t reach = 0;

	for (uint32_t i = 0; i < 4; i++) {
		const int64_t at = depth->start + ((i & 1) * (int64_t)(width - 1) * depth->dot) +
		    ((i >> 1) * (int64_t)(height - 1) * depth->line);

		reach = (((at < 0) ? -at : at) > reach) ? ((at < 0) ? -at : at) : reach;
	}
	return reach;
}

"""


# What some functions have besides round 1 and round 2: (label, reader).
OTHER_RUNS = {
	"slScrAutoDisp": auto_disp_runs,
	"slRparaInitSet": rpara_init_runs,
	"slCurRpara": cur_rpara_runs,
	"slMakeKtable": make_ktable_runs,
	"slScrMatSet": matset_runs,
	"slScrMatConv": matconv_runs,
	"slBMPalette": past_copy_runs,
	"slColRate": past_copy_runs,
	"slPriority": past_copy_runs,
	"slZoomMode": past_copy_runs,
	"slColOffsetAUse": clof_runs,
	"slKtableRA": ktable_rule_runs,
	"slMapNbg2": map_nbg2_runs,
	"slKtableRB": ktable_rule_runs,
	"slColOffsetBUse": clof_runs,
	"slColOffsetOn": col_offset_runs,
}


def read_runs(spec, module, regs, known, only):
	"""Every run of the module's records, what isn't replayed ([notes]) and what is wrong ([errors])."""
	runs, notes, errors = [], [], []
	secs = sections(spec, module)
	for name in only or []:
		# A file of several functions (SHARED) may be named too: its run alone (sgl_exceptions.py, #614).
		if name not in secs and name not in SHARED:
			errors.append(f"{module}.md has no section of {name}")
	named = []		# the functions of #270
	left = LEFT.get(module, {})
	for name in sorted(secs):
		start, lines = secs[name]
		is270 = any(line.startswith("Measured (#270)") for line in lines)
		if is270:
			named.append(name)
		if only and name not in only:
			continue
		if name in left:
			notes.append(f"left {name}: {left[name]}")
			continue
		found = []
		# A run of its own for each of them, so one that can't be read doesn't hide another's error.
		readers = [lambda: run270(spec, name, start, lines, regs, known)] if is270 else [
			lambda: round1(name, start, lines, regs, known, notes), lambda: round2(name, start, lines, regs, known)]
		for label, reader in zip(("#270",) if is270 else ("round 1", "round 2"), readers):
			key = (name, label)
			try:
				run = reader()
			except SpecError as error:
				if key in LEFT_STEPS:
					notes.append(f"left {name} {label}: {LEFT_STEPS[key]}")
				else:
					errors.append(str(error))
				found.append(None)
				continue
			if key in LEFT_STEPS:
				errors.append(f"{name} {label} can be replayed, and LEFT_STEPS leaves it out")
			if run and key in SET_ASIDE:
				notes.append(f"set aside {name} {label}: {SET_ASIDE[key]}")
				found.append(run)
				continue
			if run:
				runs.append(run)
				found.append(run)
		if name in OTHER_RUNS and module == "scroll":
			try:
				run = OTHER_RUNS[name](spec, name, start, lines, regs, known, secs)
				# A reader gives one run, or several (slScrAutoDisp's two records, forward and reversed).
				more = run if isinstance(run, list) else [run]
				runs += more
				found += more
			except SpecError as error:
				errors.append(str(error))
				found.append(None)
		if not found:
			errors.append(f"{module}.md:{start}: {name} has no record of registers")
	for name in left:
		if name not in secs:
			errors.append(f"{name}, in LEFT, has no section in {module}.md")
	for name, label in SET_ASIDE:
		if not any(f"set aside {name} {label}:" in note for note in notes) and (not only or name in only) \
				and module == "scroll":
			errors.append(f"{name} {label}, in SET_ASIDE, isn't a run that reads")
	if module != "scroll":
		return runs, notes, errors, None

	# The files of several functions, and #270's total.
	texts = {name: "\n".join(secs[name][1]) for name in named}
	total = None
	# A file of several functions named alone (--function scroll_kept): its run as below (sgl_exceptions.py, #614).
	for shared in [name for name in SHARED if only and name in only]:
		runs.append(Run(shared, "#270", record_file(spec, shared, regs, known),
			max({int(n) for text in texts.values() for n in re.findall(SHARED[shared], text)}), "the sections in scroll.md"))
	if not only:
		for shared, says in SHARED.items():
			counts = {int(n) for text in texts.values() for n in re.findall(says, text)}
			try:
				if len(counts) != 1:
					raise SpecError(f"scroll.md says {sorted(counts) or 'nothing'} for records/{shared}.txt's lines")
				runs.append(Run(shared, "#270", record_file(spec, shared, regs, known), counts.pop(),
					"the sections in scroll.md"))
			except SpecError as error:
				errors.append(str(error))
		m = re.search(README_LINES, read_text(os.path.join(spec, "README.md"), "spec/README.md"))
		if not m:
			errors.append("spec/README.md doesn't say how many lines #270's records have")
		total = int(m.group(1)) if m else None
		used = set(named) | set(SHARED)
		folder = os.path.join(spec, "sgl", "records")
		for file in sorted(os.listdir(folder)):
			text = open(os.path.join(folder, file), encoding="utf-8").read()
			head = [line for line in text.split("\n") if line.startswith("#")]
			if any("#270" in line for line in head) and file[:-len(".txt")] not in used:
				errors.append(f"records/{file} is one of #270's, and no run replays it")
	for run in runs:
		if run.count is not None and run.states() != run.count:
			errors.append(f"{run.name}'s run ends early or late: {run.states()} lines, where {run.says} says"
				f" {run.count}")
	return runs, notes, errors, total


def base_regs():
	text = open(FIRST_STATE_BASE, encoding="utf-8").read()
	body = re.search(r"first_state_base_vdp2_regs\[\d+\] = \{(.*?)\};", text, re.S).group(1)
	return [int(v, 16) for v in re.findall(r"0x([0-9A-F]{4})", body)]


def base_vram0():
	"""The 224 bytes slInitSystem leaves at 0x25E3FF00 in m224: both rotation parameter tables (system.md)."""
	text = open(FIRST_STATE_BASE, encoding="utf-8").read()
	body = re.search(r"_first_state_base_vdp2_vram_0\[\d+\][^=]*= \{(.*?)\};", text, re.S).group(1)
	return [int(v, 16) for v in re.findall(r"0x([0-9A-F]{2})", body)]


def c_string(text):
	return text.replace("\\", "\\\\").replace('"', '\\"').replace("%", "%%")


def harness(runs, regs):
	"""The program that makes the runs' calls: it prints each difference and, for each run, how many states it
	checked."""
	inv = {v: k for k, v in regs.items()}
	skip = {regs[r] for r in SKIP_REGS}
	tables = base_vram0()
	# fopen is the C standard's: MSVC's headers mark it deprecated, which the test doesn't follow.
	lines = ["#define _CRT_SECURE_NO_WARNINGS", "#include <stdint.h>", "#include <stdio.h>", "#include <stdlib.h>", "#include <string.h>",
		"#include <stddef.h>", '#include "sgl.h"', '#include "sgl_internal.h"', "#include <vdp2/map.h>",
		"#include <scu/map.h>", "#include <cpu/dmac.h>", PRELUDE,
		f"static uint8_t vram[{VDP2_VRAM_BYTES}], vram_want[{VDP2_VRAM_BYTES}];",
		"static int fails, checked;",
		"static __attribute__((unused)) int current_run;",
		f"static __attribute__((unused)) uint32_t saved[2 * {TABLE_LONGS}];",
		# Aligned for the shadow's 32-bit members, which Janus's setters write whole (#571).
		f"_Alignas(8) uint16_t _sgl_host_vdp2_memory[SGL_HOST_GUARD_WORDS + {REG_COUNT} + SGL_HOST_GUARD_WORDS];",
		f"uint8_t _sgl_host_word[{REG_COUNT}];",
		"/* VDP2's registers themselves, where a Janus setter that writes them during the call writes (sdk/tests/vdp2's",
		" * host/scu/map.h): scroll.md's functions write the copy alone, so every word stays 0 (#571). */",
		"uint64_t vdp2_test_ioregs[VDP2_TEST_IOREGS_WORDS];",
		"/* The Saturn's word k at the PC's word k, but in a 32-bit member of vdp2_ioregs_t, which the PC stores low half",
		" * first (sgl_internal.h): those pairs swapped. The members are vdp2/map.h's (sgl_registers.py reads them). */",
		"static void host_words(void) {",
		"\tstatic const size_t wide[][2] = {",
		*[f"\t\t{{ offsetof(vdp2_ioregs_t, {name}), sizeof(((vdp2_ioregs_t *)0)->{name}) }}," for name in wide_members()],
		"\t};",
		f"\tfor (int k = 0; k < {REG_COUNT}; k++) _sgl_host_word[k] = (uint8_t)k;",
		"\tfor (size_t m = 0; m < sizeof(wide) / sizeof(wide[0]); m++) {",
		"\t\tif ((wide[m][0] % 4) != 0 || (wide[m][1] % 4) != 0) {",
		'\t\t\tprintf("DIFF a 32-bit member of vdp2_ioregs_t at %u, %u bytes, is not whole longs\\n",'
		" (unsigned)wide[m][0], (unsigned)wide[m][1]);",
		"\t\t\texit(4);",
		"\t\t}",
		"\t\tfor (size_t w = wide[m][0] / 2; w < (wide[m][0] + wide[m][1]) / 2; w += 2) {",
		"\t\t\t_sgl_host_word[w] = (uint8_t)(w + 1);",
		"\t\t\t_sgl_host_word[w + 1] = (uint8_t)w;",
		"\t\t}",
		"\t}",
		"}",
		"sgl_system_t _sgl_system;",
		f"static const uint16_t base[{REG_COUNT}] = {{ {', '.join(f'0x{v:04X}' for v in base_regs())} }};",
		"/* sdk/tests/vdp2/host/assert.h's: a Janus setter's assert, which would stop the Saturn, is a difference */",
		"void vdp2_test_assert_failed(const char *file, int line, const char *expression) {",
		'\tprintf("DIFF a Janus assert failed, %s:%d: %s\\n", file, line, expression);',
		"\tfails++;",
		"}",
		"/* sdk/tests/vdp2/host/cpu/dmac.h's, which only vdp2_cram.c's __vdp2_cram_init calls: libsgl never does */",
		"void cpu_dmac_memset(cpu_dmac_channel_t ch, void *dst, uint32_t value, size_t size) {",
		"\t(void)ch, (void)dst, (void)value, (void)size;",
		'\tprintf("DIFF cpu_dmac_memset, which no SGL function calls, was called\\n");',
		"\tfails++;",
		"}",
		"static void base_load(void) {",
		f"\tfor (int k = 0; k < {REG_COUNT}; k++) *_sgl_vdp2_reg((uint32_t)k * 2) = base[k];",
		"}",
		f"static const uint8_t base_tables[{len(tables)}] = {{ {', '.join(f'0x{v:02X}' for v in tables)} }};",
		"static __attribute__((unused)) uint32_t long_at(uint32_t address) {",
		f"\tconst uint8_t *b = &vram[address - 0x{VDP2_VRAM_START:X}];",
		"\treturn ((uint32_t)b[0] << 24) | ((uint32_t)b[1] << 16) | ((uint32_t)b[2] << 8) | b[3];",
		"}",
		"static __attribute__((unused)) void save(const char *name, uint32_t address, uint32_t count) {",
		'\tFILE *f = fopen(name, "wb");',
		f"\tif (!f || fwrite(&vram[address - 0x{VDP2_VRAM_START:X}], 1, count, f) != count) {{",
		'\t\tprintf("DIFF %s is not written\\n", name);',
		"\t\tfails++;",
		"\t}",
		"\tif (f) fclose(f);",
		"}",
		f"static _Alignas({WORK_RAM_ALIGN}) uint8_t work_ram_bytes[{WORK_RAM_BYTES}];",
		"static __attribute__((unused)) uint8_t *work_ram(uint32_t address, uint32_t count) {",
		f"\tif (address < 0x{WORK_RAM_START:X} || address + count > 0x{WORK_RAM_START + WORK_RAM_BYTES:X}) {{",
		'\t\tprintf("DIFF work RAM address %08X is outside the array\\n", (unsigned)address);',
		"\t\texit(4);",
		"\t}",
		f"\treturn &work_ram_bytes[address - 0x{WORK_RAM_START:X}];",
		"}",
		"/* sgl_internal.h's, for a function that writes VDP2 VRAM: the Saturn's big-endian words in the array */",
		"void _sgl_host_write16(uint32_t address, uint16_t value) {",
		f"\tif (address < 0x{VDP2_VRAM_START:X} || address >= 0x{VDP2_VRAM_START + VDP2_VRAM_BYTES:X}) {{",
		'\t\tprintf("DIFF a write to %08X, outside VDP2 VRAM\\n", (unsigned)address);',
		"\t\tfails++;",
		"\t\treturn;",
		"\t}",
		f"\tvram[address - 0x{VDP2_VRAM_START:X}] = value >> 8;",
		f"\tvram[address - 0x{VDP2_VRAM_START:X} + 1] = (uint8_t)value;",
		"}",
		"static void guards(const char *label) {",
		f"\tfor (int k = 0; k < {REG_COUNT}; k++) {{",
		"\t\tif (((const uint16_t *)vdp2_test_ioregs)[k] != 0) {",
		"\t\t\tfails++;",
		'\t\t\tprintf("DIFF %s: VDP2\'s register %03X was written during the call\\n", label, k * 2);',
		"\t\t\t((uint16_t *)vdp2_test_ioregs)[k] = 0;",
		"\t\t}",
		"\t}",
		"\tfor (int k = 0; k < SGL_HOST_GUARD_WORDS; k++) {",
		"\t\tconst int after = SGL_HOST_GUARD_WORDS + " + str(REG_COUNT) + " + k;",
		f"\t\tif (_sgl_host_vdp2_memory[k] != 0x{GUARD:04X}) {{",
		"\t\t\tfails++;",
		'\t\t\tprintf("DIFF %s: the word %03XH before the copy is %04X: written outside it\\n", label,'
		" (SGL_HOST_GUARD_WORDS - k) * 2, _sgl_host_vdp2_memory[k]);",
		"\t\t}",
		f"\t\tif (_sgl_host_vdp2_memory[after] != 0x{GUARD:04X}) {{",
		"\t\t\tfails++;",
		'\t\t\tprintf("DIFF %s: the byte %03XH of the copy, past 11FH, is %04X: written outside it\\n", label,'
		f" {REG_COUNT * 2} + k * 2, _sgl_host_vdp2_memory[after]);",
		"\t\t}",
		"\t}",
		"}",
		"static void expect(const char *label, const uint16_t *want) {",
		"\tchecked++;",
		"\tguards(label);",
		f"\tfor (int k = 0; k < {REG_COUNT}; k++) {{",
		f"\t\tif ({' || '.join(f'k == {o >> 1}' for o in sorted(skip))}) continue;",
		"\t\tif (*_sgl_vdp2_reg((uint32_t)k * 2) != want[k]) {",
		"\t\t\tfails++;",
		'\t\t\tprintf("DIFF %s: register 0x%03X is %04X where the record has %04X\\n", label, k * 2,'
		" *_sgl_vdp2_reg((uint32_t)k * 2), want[k]);",
		"\t\t}", "\t}", "}"]
	for index, run in enumerate(runs):
		lines += [f"static void run{index}(void) {{", f"\tuint16_t want[{REG_COUNT}];",
			"\tfails = checked = 0;",
			f"\tcurrent_run = {index};",
			f"\tfor (int k = 0; k < SGL_HOST_GUARD_WORDS * 2 + {REG_COUNT}; k++) _sgl_host_vdp2_memory[k] = 0x{GUARD:04X};",
			f"\tbase_load(); /* {run.name}, {run.label} */",
			"\tmemset(vram, 0, sizeof(vram));",
			f"\tmemcpy(&vram[0x{BASE_TABLES - VDP2_VRAM_START:X}], base_tables, sizeof(base_tables));",
			f"\t_sgl_rotation_init(0x{BASE_TABLES:X}, &vram[0x{BASE_TABLES - VDP2_VRAM_START:X}]);",
			"\t_sgl_banks_init();",
			f"\t_sgl_system.width = {BASE_WIDTH};",
			f"\t_sgl_system.height = {BASE_HEIGHT};",
			f"\t_sgl_system.screen_dist = {BASE_WIDTH // 2} << 16;"]
		vram = [entry for step in run.steps for entry in step.vram]
		for address, old, _new in vram:
			for k in range(len(old) // 2):
				lines.append(f"\tvram[0x{address - VDP2_VRAM_START + k:X}] = 0x{old[2 * k:2 * k + 2]};")
		lines.append("\tmemcpy(vram_want, vram, sizeof(vram));")
		lines += [f"\t{code}" for code in run.setup]
		for step in run.steps:
			lines += [f"\t{code};" for code in step.code]
			if step.check is not None:
				label = c_string(f"{run.name} {run.label} {step.where}: {step.text[-110:]}")
				lines += ["\t{", f'\t\tconst char *label = "{label}";', "\t\tguards(label);"]
				lines += [f"\t\t{code}" for code in step.check] + ["\t}"]
				continue
			if step.expected is None:
				continue
			lines.append("\tmemcpy(want, base, sizeof(base));")
			lines += [f"\twant[{off >> 1}] = 0x{val:04X}; /* {inv[off]} */" for off, val in sorted(step.expected.items())]
			lines.append(f'\texpect("{c_string(f"{run.name} {run.label} {step.where}: {step.text[-110:]}")}", want);')
			if step.vram:
				lines.append("\t_sgl_rotation_commit(); /* the V-blank before the record's frames */")
				for address, _old, new in step.vram:
					for k in range(len(new) // 2):
						lines.append(f"\tvram_want[0x{address - VDP2_VRAM_START + k:X}] = 0x{new[2 * k:2 * k + 2]};")
				lines += ["\tfor (uint32_t k = 0; k < sizeof(vram); k++) {",
					"\t\tif (vram[k] != vram_want[k]) {", "\t\t\tfails++;",
					f'\t\t\tprintf("DIFF {run.name} {run.label} {step.where}: VDP2 VRAM %08X is %02X where the'
					' record has %02X\\n", '
					f"(unsigned)(0x{VDP2_VRAM_START:X} + k), vram[k], vram_want[k]);",
					"\t\t}", "\t}"]
		lines += [f'\tprintf("RUN {index} %d %d\\n", checked, fails);', "}"]
	lines += ["int main(void) {", "\thost_words();"] + [f"\trun{index}();" for index in range(len(runs))] + ["\treturn 0;", "}"]
	return "\n".join(lines) + "\n"


def write_host_map(folder, regs):
	"""The register offsets alone: vdp2/map.h itself includes the rest of Janus, which the PC doesn't build."""
	lines = [f"#define {name} 0x{off:04X}UL" for name, off in sorted(regs.items(), key=lambda kv: kv[1])]
	open(os.path.join(folder, "sgl_host_map.h"), "w", encoding="utf-8").write("\n".join(lines) + "\n")


def wide_members():
	"""vdp2_ioregs_t's 32-bit members, from vdp2/map.h: the ones Janus writes as one long (#571)."""
	text = open(VDP2_MAP, encoding="utf-8").read()
	body = re.search(r"typedef union vdp2_ioregs \{(.*?)\n\} vdp2_ioregs_t;", text, re.S).group(1)
	names = re.findall(r"^\s*(?:uint32_t|int32_t|fix16_t|fix16_vec2_t)\s+(\w+)(?:\[\d+\])?;", body, re.M)
	if not names:
		raise SpecError("vdp2/map.h: vdp2_ioregs_t has no 32-bit member, which the PC's word order needs")
	return names


# The copies --janus gives of Janus's sources, by name: a control's broken copy of slScrAutoDisp's placement (#616).
JANUS_COPIES = {}


def janus_sources(folder):
	"""Janus's setters scroll.c may call, copied beside the harness: each includes "vdp-internal.h" in quotes, which
	the compiler looks for beside the source first, where Janus's real one sits (as sdk/tests/vdp2 does)."""
	copies = []
	for name in JANUS_SOURCES:
		copy = os.path.join(folder, name)
		shutil.copyfile(JANUS_COPIES.get(name, os.path.join(JANUS_VDP, name)), copy)
		copies.append(copy)
	return copies


def compile_and_run(cc, folder, sources):
	exe = os.path.join(folder, "t.exe" if os.name == "nt" else "t")
	# Janus's setters (#571): this test's vdp-internal.h first, then sdk/host's sys/cdefs.h and gamemath's own headers
	# (host_gamemath.py, #960), sdk/tests/vdp2's host stubs (assert.h, scu/map.h), then Janus's headers.
	inc = ["-I", os.path.join(LIBSGL, "include"), "-I", LIBSGL, "-I", folder, "-I", SGL_REGISTERS_HOST,
		*host_gamemath.flags(), "-I", VDP2_TEST_HOST, "-I", MM_TEST_HOST, "-I", JANUS_VDP]
	# The records' addresses are 32 bits, the PC's pointers usually 64.
	# Windows' C runtime has the maths in it, and its linker has no libm to take (clang there links with MSVC's).
	libm = [] if os.name == "nt" else ["-lm"]
	# vdp2_ioregs_t laid out as on the Saturn, 288 bytes, also where the PC's own rule is MSVC's
	# (host/vdp-internal.h checks it). glibc's _FORTIFY_SOURCE is its only C use of __always_inline, which
	# sdk/tests/mm/host/sys/cdefs.h gives Janus's meaning (as sdk/tests/vdp2 does).
	cmd = [cc, "-std=c11", "-DSGL_HOST_TEST", "-mno-ms-bitfields", "-U_FORTIFY_SOURCE", "-Wall",
		"-Wno-int-to-pointer-cast", "-o", exe] + inc + sources + janus_sources(folder) + libm
	r = subprocess.run(cmd, capture_output=True, text=True)
	if r.returncode:
		return 2, (r.stdout + r.stderr)[-3000:]
	r = subprocess.run([exe], capture_output=True, text=True, cwd=folder)
	return r.returncode, r.stdout + r.stderr


def check_group(args, folder, source, regs, runs):
	"""Builds and runs one program with these runs: ([(run, states checked, differences)], [its other lines])."""
	h = os.path.join(folder, f"h_{runs[0].name}.c")
	open(h, "w", encoding="utf-8").write(harness(runs, regs))
	code, out = compile_and_run(args.cc, folder, [h, source, os.path.join(LIBSGL, "math.c"), *args.gamemath_objects])
	done = {int(i): (int(c), int(f)) for i, c, f in re.findall(r"^RUN (\d+) (\d+) (\d+)$", out, re.M)}
	unreached = {}
	for i in re.findall(r"^UNREACHED (\d+)$", out, re.M):
		unreached[int(i)] = unreached.get(int(i), 0) + 1
	other = [line for line in out.strip().splitlines() if not line.startswith(("RUN ", "UNREACHED "))]
	for index, run in enumerate(runs):
		checked_states, fails = done.get(index, (0, 0))
		if unreached.get(index) and not run.unreached:
			other.append(f"{run.label}: {unreached[index]} states printed UNREACHED, which nothing allows")
		elif run.unreached:
			reached = checked_states + unreached.get(index, 0)
			done[index] = (reached, fails)
			if not checked_states:
				other.append(f"{run.label}: none of its states could be checked")
			print(f"     {run.name} {run.label}: {checked_states} checked, {unreached.get(index, 0)} not: {run.unreached}")
		for step in run.steps:
			for file, digest in step.files:
				path = os.path.join(folder, file)
				got = hashlib.sha256(open(path, "rb").read()).hexdigest() if os.path.exists(path) else "no file"
				if got != digest:
					done[index] = (done.get(index, (0, 0))[0], done.get(index, (0, 0))[1] + 1)
					other.append(f"DIFF {run.name} {run.label} {step.where}: {file}'s SHA-256 is {got}, where spec/"
						f" gives {digest}")
	if code == 2:
		other = ["it doesn't build:"] + other
	elif code:
		other.append(f"the program ended with code {code}")
	return [(run, *done.get(index, (0, 0))) for index, run in enumerate(runs)], other, code


def main():
	parser = argparse.ArgumentParser(description="libsgl's register functions against spec/'s records")
	parser.add_argument("--module", default="scroll")
	parser.add_argument("--function", action="append", help="only this one's runs (no totals then)")
	parser.add_argument("--source", help="compile this file instead of libsgl's <module>.c")
	parser.add_argument("--spec", default=SPEC_ROOT, help="read this copy of spec/")
	parser.add_argument("--cc", default=os.environ.get("CC", "cc"))
	parser.add_argument("--keep")
	parser.add_argument("--errors", type=int, default=12)
	parser.add_argument("--controls", action="store_true", help="run the controls")
	parser.add_argument("--janus", action="append", default=[], help="compile this copy of one of Janus's sources")
	pieces.add_jobs_arg(parser)
	args = parser.parse_args()
	JANUS_COPIES.update({os.path.basename(p): p for p in args.janus})
	if args.controls:
		return controls(args)
	regs = offsets()
	source = args.source or os.path.join(LIBSGL, f"{args.module}.c")
	try:
		runs, notes, errors, total = read_runs(args.spec, args.module, regs, known_names(args.spec), args.function)
	except SpecError as error:
		runs, notes, errors, total = [], [], [str(error)], None
	for note in notes:
		print(note)
	text = open(source, encoding="utf-8").read()
	for name in LEFT.get(args.module, {}):
		if re.search(rf"^{name}\(", text, re.M):
			errors.append(f"{name} is in {os.path.basename(source)}, and LEFT says libsgl doesn't have it")
	if errors:
		# Nothing is built: a run with a part of its records missing starts from the wrong state after it.
		for error in errors:
			print(f"FAIL {error}")
		print(f"FAIL {len(errors)} of spec/'s records can't be replayed as they are")
		return 2

	folder = args.keep or tempfile.mkdtemp(prefix="sgl-registers-")
	os.makedirs(folder, exist_ok=True)
	write_host_map(folder, regs)
	groups = {}
	for run in runs:
		groups.setdefault(run.name, []).append(run)
	bad = 0
	checked270 = 0
	by_function = {}
	try:
		objects, log = host_gamemath.objects(args.cc, folder)
		if objects is None:
			print(f"FAIL gamemath doesn't build on the PC:\n{log}")
			return 1
		args.gamemath_objects = objects + host_gamemath.libraries()
		for name, group in groups.items():
			results, other, code = check_group(args, folder, source, regs, group)
			short = [f"{run.label} checked {states} of its {run.states()} states" for run, states, _f in results
				if states != run.states()]
			states = sum(s for _run, s, _f in results)
			differences = sum(f for _run, _s, f in results)
			fail = bool(code or short or differences or other or not states)
			says = "".join(f", of the {run.count} {run.says} gives" for run in group if run.count is not None)
			print(f"{'FAIL' if fail else 'ok  '} {name}: {states} states checked ("
				+ ", ".join(f"{run.label} {s}" for run, s, _f in results) + f"){says}, {differences} differences")
			for line in (short + other)[:args.errors]:
				print("     " + line)
			bad += fail
			for run, s, _f in results:
				if run.label != "#270":
					continue
				checked270 += s
				for step in run.steps:
					# The function of #270 a line is about is its last call.
					subject = re.findall(r"\b(sl\w+)\(", step.text)[-1]
					counts = by_function.setdefault(subject, {})
					counts[run.name] = counts.get(run.name, 0) + 1
	finally:
		if not args.keep:
			shutil.rmtree(folder, ignore_errors=True)
	if total is not None:
		print("#270's states by function (its own run + the files of several functions):")
		for name, counts in sorted(by_function.items()):
			print(f"     {name}: {sum(counts.values())} = " + " + ".join(
				f"{n} {'its run' if where == name else where}" for where, n in counts.items()))
		print(f"#270: {checked270} states checked, of the {total} lines spec/README.md gives")
		if checked270 != total:
			print("FAIL the total isn't spec/README.md's")
			bad += 1
	print("ok" if bad == 0 else f"FAIL {bad}")
	return 1 if bad else 0


# One argument's bit for each of #270's functions, that its section's rule takes to a register whatever the state
# before the call: (the argument's hex value in the call, the bit).
ARGUMENT_BIT = {
	"slMapNbg0": (0, 0x10000), "slMapNbg1": (0, 0x10000), "slMapNbg3": (0, 0x10000),	# plane A's number
	"sl1MapRA": (0, 0x10000), "sl1MapRB": (0, 0x10000),
	"sl16MapRA": (5, 0x10), "sl16MapRB": (5, 0x10),						# plane F's byte
	"slBitMapNbg0": (2, 0x20000), "slBitMapNbg1": (2, 0x20000), "slBitMapRbg0": (2, 0x20000),	# the map offset
	"slPageNbg0": (2, 0x1000), "slPageNbg1": (2, 0x1000), "slPageNbg2": (2, 0x1000), "slPageRbg0": (2, 0x1000),
}


def break_value(line, _name):
	"""The last register's value with its bit 0 turned over (a line where no register differs stays as it is)."""
	head, value = line[:-4], line[-4:]
	if not re.fullmatch("[0-9A-F]{4}", value):
		return line
	return f"{head}{int(value, 16) ^ 1:04X}"


def break_argument(line, name):
	"""One bit of one argument of the line's last call, whose function must be one of #270's."""
	calls, sep, state = line.rpartition("`: ") if line.startswith("- `") else line.rpartition(" -> ")
	start = calls.rindex("sl16Map" if "sl16Map" in calls else "sl")
	subject = re.match(r"\w+", calls[start:]).group(0)
	which, bit = ARGUMENT_BIT[subject]
	values = list(re.finditer(r"0x([0-9A-F]+)", calls[start:]))
	m = values[which]
	new = f"0x{int(m.group(1), 16) ^ bit:0{len(m.group(1))}X}"
	return calls[:start + m.start()] + new + calls[start + m.end():] + sep + state


def controls(args):
	"""Copies of spec/, one thing wrong in each: this script must fail on each one for its own reason."""
	regs = offsets()
	secs = sections(SPEC_ROOT, "scroll")
	functions = sorted(name for name, (_s, lines) in secs.items() if any(l.startswith("Measured (#270)") for l in lines))
	files = functions + sorted(SHARED)
	# Each control is a piece of its own (#612): a run of this script on a copy in a folder of its own, all of them in
	# threads (pieces.py), each returning 1 if it didn't fail as it must; they print in this order whichever ends first.
	pending = []

	def later(work, *a, **kw):
		pending.append(lambda: work(*a, **kw))

	def run_on(*a, **kw):
		later(spec_control, *a, **kw)

	def spec_control(name, change, expect, count=None, code=None):
		folder = tempfile.mkdtemp(prefix="sgl-registers-control-")
		try:
			spec = os.path.join(folder, "spec")
			shutil.copytree(SPEC_ROOT, spec)
			expect = change(spec) or expect
			changed = subprocess.run([sys.executable, os.path.abspath(__file__), "--spec", spec, "--cc", args.cc,
				"--errors", "1000000"], capture_output=True, text=True)
			out = changed.stdout + changed.stderr
			missing = [e for e in expect if not re.search(e, out, re.M)]
			problems = [f"nothing says {e}" for e in missing[:3]]
			if code is not None and changed.returncode != code:
				problems.append(f"it ended with code {changed.returncode}, not {code}")
			differences = len(re.findall(r"^ +DIFF ", out, re.M))
			if count is not None and differences != count:
				problems.append(f"{differences} differences, not {count}")
			print(f"{'FAIL' if problems else 'ok  '} control {name}: " + ("; ".join(problems) or
				f"it fails as it must, for {len(expect)} of {len(expect)} reasons"
				+ (f", {differences} differences" if differences else "")))
			return int(bool(problems))
		finally:
			shutil.rmtree(folder, ignore_errors=True)

	def change_one(lines, numbers, pick, change, name):
		"""Changes the pick-th of these lines, or the first one after it that change changes. Gives its number."""
		for k in numbers[pick:]:
			new = change(lines[k], name)
			if new != lines[k]:
				lines[k:k + 1] = [] if new is None else [new]
				return k + 1
		raise AssertionError(f"{name}: no line to change")

	def edit(spec, name, pick, change):
		"""Changes one line of a record file (change gives None: the line goes away). Gives its number."""
		path = os.path.join(spec, "sgl", "records", f"{name}.txt")
		lines = open(path, encoding="utf-8").read().split("\n")
		numbers = [k for k, line in enumerate(lines) if line and not line.startswith("#")]
		number = change_one(lines, numbers, pick, change, name)
		open(path, "w", encoding="utf-8", newline="\n").write("\n".join(lines))
		return number

	def edit_section(spec, name, find, pick, change):
		"""Changes one line of a function's section, the pick-th of the ones find matches."""
		path = os.path.join(spec, "sgl", "scroll.md")
		lines = open(path, encoding="utf-8").read().split("\n")
		start, section = secs[name]
		numbers = [start - 1 + k for k, line in enumerate(section) if re.search(find, line)]
		number = change_one(lines, numbers, pick, change, name)
		open(path, "w", encoding="utf-8", newline="\n").write("\n".join(lines))
		return number

	# A wrong value in a middle line of each file (one register differs there and nowhere else) and in a line of
	# each section, and a wrong argument.
	def wrong_values(spec):
		out = [rf"DIFF \w+ #270 records/{f}\.txt:{edit(spec, f, 41, break_value)}:" for f in files]
		return out + [rf"DIFF {f} #270 scroll\.md:{edit_section(spec, f, '^- `', 9, break_value)}:" for f in functions]
	run_on("a wrong register value in each of #270's 17 files and 14 sections", wrong_values, [],
		len(files) + len(functions), 1)
	run_on("a wrong argument in each of #270's 17 files",
		lambda spec: [rf"DIFF \w+ #270 records/{f}\.txt:{edit(spec, f, 41, break_argument)}:" for f in files], [], None, 1)
	run_on("a wrong register value in slCharNbg0's round 2",
		lambda spec: [rf"DIFF slCharNbg0 round 2 scroll\.md:{edit_section(spec, 'slCharNbg0', '^- `', 9, break_value)}:"],
		[], 1, 1)
	for file in files:
		run_on(f"records/{file}.txt left out",
			lambda spec, f=file: os.remove(os.path.join(spec, "sgl", "records", f"{f}.txt")),
			[rf"^FAIL records/{file}\.txt is missing$"], 0, 2)
	run_on("a line that can't be read in each of #270's 17 files",
		lambda spec: [rf"^FAIL records/{f}\.txt:{edit(spec, f, 41, lambda l, n: l.replace(' -> ', ' => '))}: can't be read"
			for f in files], [], 0, 2)
	run_on("a line cut in the middle at the end of each of #270's 17 files",
		lambda spec: [rf"^FAIL records/{f}\.txt:{edit(spec, f, -1, lambda l, n: l[:len(l) // 2].rstrip('-> '))}: "
			for f in files], [], 0, 2)
	run_on("each of #270's 17 files without its last line",
		lambda spec: [edit(spec, f, -1, lambda l, n: None) and rf"^FAIL {f}'s run ends early or late: \d+ lines, where "
			for f in files], [], 0, 2)
	run_on("each of #270's 14 sections without its first line",
		lambda spec: [edit_section(spec, f, "^- `", 0, lambda l, n: None) and rf"^FAIL {f}'s run ends early or late: "
			for f in sorted(functions, key=lambda f: -secs[f][0])], [], 0, 2)
	run_on("a call the headers don't have in records/slMapNbg0.txt",
		lambda spec: [rf"^FAIL records/slMapNbg0\.txt:"
			rf"{edit(spec, 'slMapNbg0', 41, lambda l, n: l.replace('slMapNbg0', 'slMapNbgX'))}: names slMapNbgX"], [], 0, 2)
	run_on("a file of #270's that no run replays",
		lambda spec: shutil.copy(os.path.join(spec, "sgl", "records", "scroll_kept.txt"),
			os.path.join(spec, "sgl", "records", "scroll_more.txt")) and None,
		[r"^FAIL records/scroll_more\.txt is one of #270's, and no run replays it$"], 0, 2)
	# #540: slColOffsetBUse's round 2 without the call before each line, and a wrong value in part O of
	# records/scroll_col_offset.txt.
	run_on("slColOffsetBUse's round 2 without slColOffsetOn(0) before each line",
		lambda spec: edit_section(spec, "slColOffsetBUse", "^Why round 2 shows CLOFEN", 0,
			lambda l, n: l.replace("each of its lines called slColOffsetOn(0) right before", "each of its lines called"
			" nothing right before")) and None, [r"DIFF slColOffsetBUse round 2 scroll\.md:"], None, 1)
	run_on("a wrong CLOFEN in part O of records/scroll_col_offset.txt",
		lambda spec: edit(spec, "scroll_col_offset", 37, lambda l, n: l.replace("after 0001 5A5A frames 0001 5A5A",
			"after 0003 5A5A frames 0003 5A5A")) and None,
		[r"DIFF slColOffsetOn scroll_col_offset part O records/scroll_col_offset\.txt:"], None, 1)
	run_on("slPlaneNbg1's section without its records",
		lambda spec: [edit_section(spec, "slPlaneNbg1", "^Measured: round 2", 0, lambda l, n: "Round 2:")
			and edit_section(spec, "slPlaneNbg1", "^Measured: native", 0, lambda l, n: "Round 1:")
			and r"^FAIL scroll\.md:\d+: slPlaneNbg1 has no record of registers$"], [], 0, 2)

	# Copies of libsgl's scroll.c with one rule broken in each (#521): the runs of the function must find it.
	def source_control(*a, **kw):
		later(source_copy_control, *a, **kw)

	def source_copy_control(name, functions, old, new, expect, lines=None, janus=None, misses=None, before=None):
		"""lines: how many distinct lines of slScrAutoDisp's records the broken copy must miss, as scroll.md
		gives it for that copy. janus: the Janus source the copy breaks instead of scroll.c (#616). misses: (a
		pattern whose group is a record's line, how many distinct lines spec/ says the copy misses). before: (a text of
		the source, code the copy needs in front of it)."""
		folder = tempfile.mkdtemp(prefix="sgl-registers-source-")
		try:
			path = os.path.join(JANUS_VDP, janus) if janus else os.path.join(LIBSGL, "scroll.c")
			text = open(path, encoding="utf-8").read()
			problems = []
			if text.count(old) != 1:
				problems.append(f"{os.path.basename(path)} has {text.count(old)} of the text it changes")
			source = os.path.join(folder, os.path.basename(path))
			text = text.replace(old, new)
			if before is not None:
				if text.count(before[0]) != 1:
					problems.append(f"{os.path.basename(path)} has {text.count(before[0])} of the text its code goes before")
				text = text.replace(before[0], before[1] + before[0])
			open(source, "w", encoding="utf-8", newline="\n").write(text)
			command = [sys.executable, os.path.abspath(__file__), "--janus" if janus else "--source", source, "--cc",
				args.cc]
			for function in functions:
				command += ["--function", function]
			# Every difference printed: the runs that must find the copy may come after others of the same
			# function that use up the print limit (#540's parts of records/scroll_col_offset.txt).
			command += ["--errors", "1000000"]
			changed = subprocess.run(command, capture_output=True, text=True)
			out = changed.stdout + changed.stderr
			problems += [f"nothing says {e}" for e in expect if not re.search(e, out, re.M)][:3]
			if lines is not None:
				missed = set(re.findall(r"^ +DIFF .*?(records/slScrAutoDisp(?:_banks)?\.txt:\d+):", out, re.M))
				if len(missed) != lines:
					problems.append(f"it misses {len(missed)} lines of the records, where scroll.md says {lines}")
			if misses is not None:
				missed = set(re.findall(misses[0], out, re.M))
				if len(missed) != misses[1]:
					problems.append(f"it misses {len(missed)} lines, where spec/ gives {misses[1]}")
			if changed.returncode != 1:
				problems.append(f"it ended with code {changed.returncode}, not 1")
			differences = len(re.findall(r"^ +DIFF ", out, re.M))
			print(f"{'FAIL' if problems else 'ok  '} control {name}: " + ("; ".join(problems) or
				f"it fails as it must, {differences} differences"))
			return int(bool(problems))
		finally:
			shutil.rmtree(folder, ignore_errors=True)

	source_control("slKtableRA and RB leave RAMCTL alone", ["slKtableRA", "slKtableRB"],
		"\t\tvdp2_scrn_rotation_bank_set((vdp2_vram_t)address, VDP2_VRAM_USAGE_TYPE_COEFF_TBL, VDP2_SCRN_BANK_MOVE);"
		"\n\t}\n\t_sgl_rotation[table]",
		"\t}\n\t_sgl_rotation[table]",
		[r"DIFF slKtableRA .*register 0x00E", r"DIFF slKtableRB .*register 0x00E"])
	source_control("slKtableRA and RB with the word size turned over", ["slKtableRA", "slKtableRB"],
		"(mode & VDP2_FIELDS_KTCTL_KDBS) != 0)) << shift);", "(mode & VDP2_FIELDS_KTCTL_KDBS) == 0)) << shift);",
		[r"DIFF slKtableRA .*(register 0x0B6|longword 21 is)", r"DIFF slKtableRB .*(register 0x0B6|longword 45 is)"])
	source_control("slKtableRB writing the mode in KTCTL's low byte", ["slKtableRB"],
		"VDP2_FIELDS_KTCTL_RB_SHIFT,\n\t    SGL_BYTE_MASK, address, mode);", "0,\n\t    SGL_BYTE_MASK, address, mode);",
		[r"DIFF slKtableRB .*register 0x0B4"])
	source_control("slMakeKtable's line colour one step off", ["slMakeKtable"],
		"value = _sgl_ktable_floor(value, i);",
		"value = _sgl_ktable_floor(value, i) + (1UL << VDP2_FIELDS_COEFF_LINE_SHIFT);",
		[r"DIFF slMakeKtable .*ktable_0\.bin's SHA-256", r"DIFF slMakeKtable .*ktable_1\.bin's SHA-256"])
	source_control("slMakeKtable writing past its table", ["slMakeKtable"],
		"i < SGL_KTABLE_LONGS;", "i <= SGL_KTABLE_LONGS;", [r"DIFF slMakeKtable .*outside the table"])
	source_control("slMapNbg2 with NBG3's map offset field", ["slMapNbg2"],
		"_sgl_map_nbg(VDP2_SCRN_NBG2, VDP2_FIELDS_MPOFN_SHIFT(2),", "_sgl_map_nbg(VDP2_SCRN_NBG2, VDP2_FIELDS_MPOFN_SHIFT(3),",
		[r"DIFF slMapNbg2 .*register 0x03C"])
	source_control("slRparaInitSet writing KAst, dKAst and dKAx", ["slRparaInitSet"],
		"\t\t    _sgl_system.screen_dist);\n",
		"\t\t    _sgl_system.screen_dist);\n"
		"\t\tfor (uint32_t k = VDP2_FIELDS_RPT_KAST; k < VDP2_FIELDS_RPT_LONGS; k++) {\n"
		"\t\t\t_sgl_rotation[t][k] = 0;\n\t\t}\n",
		[r"DIFF slRparaInitSet .*longword 2[123],"])
	source_control("slRparaInitSet without the screen's distance", ["slRparaInitSet"],
		"_sgl_system.height,\n\t\t    _sgl_system.screen_dist);", "_sgl_system.height,\n\t\t    0);",
		[r"DIFF slRparaInitSet .*longword 14,"])
	source_control("slCurRpara taking 2 for table A", ["slCurRpara"],
		"(which == 0) ? SGL_RPARA_A", "(which != 1) ? SGL_RPARA_A",
		[r"DIFF slCurRpara .*must write table B"])
	source_control("slScrMatConv without the third row's sign", ["slScrMatConv"],
		"\tfix16_screen_plane_mirror_z(&plane);\n", "",
		[r"DIFF slScrMatConv .*element [678] "])
	source_control("slScrMatSet with q one more", ["slScrMatSet"],
		"/ SGL_KTABLE_SPAN;", "/ SGL_KTABLE_SPAN + 1;", [r"DIFF slScrMatSet .*longword 2[123],"])
	source_control("slScrMatSet without tz's sign", ["slScrMatSet"],
		"if ((tz > 0) || (tz == SGL_KTABLE_LOW)) {", "if (0) {", [r"DIFF slScrMatSet .*longword 2[123],"])
	source_control("slScrMatSet taking the translation's y for Mx", ["slScrMatSet"],
		"plane.translation.x, plane.translation.y, _sgl_rotation_center);",
		"plane.translation.y, plane.translation.y, _sgl_rotation_center);",
		[r"DIFF slScrMatSet .*longword 17,"])
	# #947: the broken copies scroll.md names, each with how many lines of records/scroll_ktable.txt it says they miss.
	# scroll.md counts over the lines whose tz isn't at 80000000H, matrix 13 of each program: their lines are left out
	# by number.
	coeffs = (r"DIFF slScrMatSet records/scroll_ktable\.txt, TV_\d+x\d+, mode 000[01] (records/scroll_ktable\.txt:"
		r"(?!969:|1270:|1587:)\d+): slScrMatSet\(\): (?:the coefficients:|coefficient longword)")
	numbers = r"DIFF slScrMatSet records/scroll_ktable\.txt, .*mode 00[46][0-9A-F] (records/scroll_ktable\.txt:(?!22:|372:|625:)\d+):"
	source_control("slScrMatSet with a shift of -1 kept (#947)", ["slScrMatSet"],
		"\tif (shift == -1) {", "\tif (0) {", [numbers], misses=(numbers, 20))
	source_control("slScrMatSet with the reach from the four corners alone (#947)", ["slScrMatSet"],
		"\t    fix16_screen_plane_depth_reach(depth, width, height), largest,",
		"\t    fix16_screen_plane_depth_reach(&(fix16_screen_depth_t){ corners_reach(depth, width, height), 0, 0, 0 }, 2, 2),"
		" largest,", [numbers], misses=(numbers, 69), before=("static inline int32_t\n_sgl_ktable_shift(", CORNERS_REACH))
	source_control("slScrMatSet with no base for table B (#947)", ["slScrMatSet"],
		"_sgl_ktable_base(table, mode, SGL_KTABLE_MIDDLE)", "_sgl_ktable_base(NULL, mode, SGL_KTABLE_MIDDLE)",
		[numbers], misses=(numbers, 467))
	source_control("slScrMatSet with the quotient not cut to 23 bits (#947)", ["slScrMatSet"],
		"\t\treturn (uint32_t)scale & VDP2_FIELDS_COEFF_SCALE_MAX;", "\t\treturn (uint32_t)scale;",
		[coeffs], misses=(coeffs, 23))
	source_control("slScrMatSet with the coefficients' step from 512 (#947)", ["slScrMatSet"],
		"\tspan -= span % SGL_KTABLE_SPAN;", "\tspan = span / 512 * SGL_KTABLE_SPAN;", [coeffs], misses=(coeffs, 60))
	# #541: the broken copies scroll.md names, each with the lines of records/slScrMatSet_wrap.txt's 639 it says the
	# copy misses (S divided as unsigned 178, N from the signs of x and y 349, the three 7FFFFFFF whenever q is 0 3);
	# N read as unsigned in the dividend (47, this side's: scroll.md says "in 32 bits"); no saturation past 32 bits;
	# and Mx and My from the table's own Cx and Cy, which the "moved" line must see.
	wrap = r"DIFF slScrMatSet records/slScrMatSet_wrap\.txt (records/slScrMatSet_wrap\.txt:\d+):"
	source_control("slScrMatSet with S divided as unsigned", ["slScrMatSet"],
		"(int32_t)(a + b) / SGL_KTABLE_SPAN;", "(int32_t)((a + b) / SGL_KTABLE_SPAN);", [wrap], misses=(wrap, 178))
	source_control("slScrMatSet with N from the signs of x and y", ["slScrMatSet"],
		"((p < 0) ? a : 0) + ((s < 0) ? b : 0)", "((x < 0) ? a : 0) + ((y < 0) ? b : 0)", [wrap], misses=(wrap, 349))
	source_control("slScrMatSet with the three 7FFFFFFF whenever q is 0", ["slScrMatSet"],
		"return (uint32_t)((dividend >= 0) ? SGL_KTABLE_HIGH : SGL_KTABLE_LOW);", "return (uint32_t)SGL_KTABLE_HIGH;",
		[wrap], misses=(wrap, 3))
	source_control("slScrMatSet with N unsigned in the dividend", ["slScrMatSet"],
		"(int64_t)n * SGL_FIXED_ONE_UNIT", "(int64_t)(uint32_t)n * SGL_FIXED_ONE_UNIT", [wrap], misses=(wrap, 47))
	source_control("slScrMatSet without the saturation past 32 bits", ["slScrMatSet"],
		"\tif (quotient > SGL_KTABLE_HIGH) {\n\t\treturn (uint32_t)SGL_KTABLE_HIGH;\n\t}\n", "",
		[wrap + r" .*longword 2[123],"])
	source_control("slScrMatSet with Mx and My from the table's Cx and Cy (Janus's other center, #825)", ["slScrMatSet"],
		"vdp2_scrn_rotation_matrix_center_set(r, rows, plane.translation.x, plane.translation.y, _sgl_rotation_center);",
		"vdp2_scrn_rotation_matrix_set(r, rows, plane.translation.x, plane.translation.y);",
		[r"DIFF slScrMatSet records/slScrMatSet_wrap\.txt records/slScrMatSet_wrap\.txt:\d+: moved: .*longword 17,"])
	source_control("past 11FH written into the memory after the copy",
		["slBMPalette", "slColRate", "slPriority", "slZoomMode"],
		"if ((offset < 0) || (offset >= SGL_COPY_BYTES)) {", "if (offset < 0) {",
		[r"DIFF slBMPalette .*written outside it", r"DIFF slColRate .*written outside it",
			r"DIFF slPriority .*written outside it", r"DIFF slZoomMode .*written outside it"])
	source_control("slColOffsetAUse leaving CLOFSL's screens alone", ["slColOffsetAUse"],
		"\tvdp2_regs_field_bits_set(CLOFSL, VDP2_FIELDS_CLOF_SCREENS, screens, 0);\n", "",
		[r"DIFF slColOffsetAUse #380 .*register 0x112"])
	# slColOffsetBUse with CLOFEN replaced by the argument: round 2 can't see it (slColOffsetOn(0) clears CLOFEN
	# before each call, #540), #380's run and records/scroll_col_offset.txt's part N must.
	source_control("slColOffsetBUse with CLOFEN the argument alone", ["slColOffsetBUse", "slColOffsetOn"],
		"\tvdp2_regs_field_bits_set(CLOFEN, VDP2_FIELDS_CLOF_SCREENS, screens, SGL_WORD_MASK);\n"
		"\tvdp2_regs_field_bits_set(CLOFSL, VDP2_FIELDS_CLOF_SCREENS, screens, SGL_WORD_MASK);",
		"\tvdp2_regs_word_set(CLOFEN, screens);\n"
		"\tvdp2_regs_field_bits_set(CLOFSL, VDP2_FIELDS_CLOF_SCREENS, screens, SGL_WORD_MASK);",
		[r"DIFF slColOffsetBUse #380 .*register 0x110", r"DIFF slColOffsetBUse scroll_col_offset part N "])
	# #540: a copy of slColOffsetBUse that leaves CLOFSL alone misses all 18 lines of round 2 (scroll.md), and one of
	# slColOffsetOn that ORs the argument into CLOFEN misses 17 of part O's 19.
	source_control("slColOffsetBUse leaving CLOFSL alone", ["slColOffsetBUse", "slColOffsetOn"],
		"\tvdp2_regs_field_bits_set(CLOFSL, VDP2_FIELDS_CLOF_SCREENS, screens, SGL_WORD_MASK);\n"
		"\t/* SGL exception, past the field: the argument's bits past the screens' are set in both too\n"
		"\t * (a copy without it misses 102). */\n"
		"\t_sgl_past_field(CLOFEN, VDP2_FIELDS_CLOF_SCREENS, 0, screens);\n"
		"\t_sgl_past_field(CLOFSL, VDP2_FIELDS_CLOF_SCREENS, 0, screens);",
		"\t_sgl_past_field(CLOFEN, VDP2_FIELDS_CLOF_SCREENS, 0, screens);",
		[r"DIFF slColOffsetBUse round 2 ", r"DIFF slColOffsetBUse scroll_col_offset part R "])
	source_control("slColOffsetOn ORing the argument into CLOFEN", ["slColOffsetOn"],
		"\tvdp2_regs_field_set(CLOFEN, VDP2_FIELDS_CLOF_SCREENS, 0, screens);\n",
		"\tvdp2_regs_bits_set(CLOFEN, screens, screens);\n",
		[r"DIFF slColOffsetOn scroll_col_offset part O "])
	# slScrAutoDisp (#531): the broken copies of its rule that scroll.md's "Measured (#522)" names, each with the
	# number of lines of the two records it says that copy misses.
	auto = section_text(secs["slScrAutoDisp"][1])

	def auto_misses(words):
		m = re.search(re.escape(words) + r", (\d+)", auto)
		if not m:
			raise AssertionError(f"scroll.md's slScrAutoDisp doesn't say \"{words}\" any more")
		return int(m.group(1))

	auto_diff = [r"DIFF slScrAutoDisp .*records/slScrAutoDisp"]
	places_diff = [r"DIFF slScrAutoDisp places, random"]

	def places_missed(words):
		"""The random layouts scroll.md says a broken copy misses, in "Measured (#934)", as source_control's misses."""
		measured = auto[auto.index("Measured (#934):"):]
		m = re.search(re.escape(words) + r"[ ,]+(\d+)", measured)
		if not m:
			raise AssertionError(f"scroll.md's slScrAutoDisp doesn't say \"{words}\" of #934's layouts any more")
		# Of the layouts that returned, which are the 619 it counts over.
		return (r"^ +DIFF slScrAutoDisp places, random \d+ (records/\w+\.txt:\d+):(?!.*-> no return)", int(m.group(1)))
	# Since #616 the rule is Janus's placement (vdp2_access.c) under scroll.c's options and exceptions: a copy
	# breaks the one that holds the step. Since #1040 the table goes by screen, not by VRAM: with slInitSystem's
	# places, which the two old records have, VRAM-B's screens are NBG0 and NBG1.
	source_control("slScrAutoDisp, VRAM-B with the manual's table", ["slScrAutoDisp"],
		"after[nbg] = (nbg < SGL_AUTO_T0_FREE_NBGS) ? t0_free : NULL;", "after[nbg] = NULL;",
		auto_diff, auto_misses("VRAM-B with the manual's table"))
	source_control("slScrAutoDisp, VRAM-A with VRAM-B's table", ["slScrAutoDisp"],
		"after[nbg] = (nbg < SGL_AUTO_T0_FREE_NBGS) ? t0_free : NULL;", "after[nbg] = t0_free;",
		auto_diff, auto_misses("VRAM-A with VRAM-B's table"))
	source_control("slScrAutoDisp, a character read against its screen's last pattern name read", ["slScrAutoDisp"],
		"(int32_t)(first_pnd + rank)", "(int32_t)(first_pnd + pnd - 1)", auto_diff,
		auto_misses("or against the last one"), "vdp2_access.c")
	source_control("slScrAutoDisp, a timing a read leaves set back to E", ["slScrAutoDisp"],
		"\t_sgl_auto_tried(&pattern, &tried);\n", "",
		auto_diff, auto_misses("a timing a read leaves set back to E"))
	# "no F" counted two ways, by what the rule had when each was measured: #522's rows had no F after the last read
	# (one bank of a VRAM had all of it, and the other's F were not the row's), #934's no F at all.
	source_control("slScrAutoDisp without the F after the last read", ["slScrAutoDisp"],
		"if ((fill == VDP2_ACCESS_FILL_NO_ACCESS) && (after_last < VDP2_ACCESS_TIMINGS)) {",
		"if ((fill == VDP2_ACCESS_FILL_NO_ACCESS) && (after_last > VDP2_ACCESS_TIMINGS)) {", auto_diff,
		auto_misses("no F"), "vdp2_access.c")
	source_control("slScrAutoDisp without F", ["slScrAutoDisp"],
		"\tvdp2_access_halves_fill(&pattern, setup.split, VDP2_ACCESS_FILL_NO_ACCESS);\n", "", places_diff,
		misses=places_missed("no F"))
	source_control("slScrAutoDisp with VRAM-B's row in CYCB0", ["slScrAutoDisp"],
		"(nbg < SGL_BANKS_FIRST_NBG_A) ? VDP2_ACCESS_HALF_B1 :",
		"(nbg < SGL_BANKS_FIRST_NBG_A) ? VDP2_ACCESS_HALF_B0 :", auto_diff,
		auto_misses("VRAM-B's row in CYCB0"))
	source_control("slScrAutoDisp with 1/2 winning over 1/4", ["slScrAutoDisp"],
		"screen->reduction = quarter ? VDP2_ACCESS_REDUCTION_QUARTER : (half ? VDP2_ACCESS_REDUCTION_HALF :",
		"screen->reduction = half ? VDP2_ACCESS_REDUCTION_HALF : (quarter ? VDP2_ACCESS_REDUCTION_QUARTER :",
		auto_diff, auto_misses("the reduction bit for 1/2 winning over the one for 1/4"), "vdp2_access.c")
	source_control("slScrAutoDisp with eight timings whatever the width", ["slScrAutoDisp"],
		"\tvdp2_access_setup_get(screens, &setup);\n",
		"\tvdp2_access_setup_get(screens, &setup);\n\tsetup.timings = VDP2_ACCESS_TIMINGS;\n",
		auto_diff, auto_misses("eight timings whatever the width"))
	source_control("slScrAutoDisp with the blocks interleaved", ["slScrAutoDisp"],
		"(int32_t)(first_pnd + rank)", "(int32_t)(first_pnd + ((k - pnd) % pnd))", auto_diff,
		auto_misses("the blocks interleaved (character read k to pattern name read k mod n)"), "vdp2_access.c")
	# #1040: the broken copies of "Measured (#934)", each with the random layouts of slScrAutoDisp_places.txt it
	# misses.
	source_control("slScrAutoDisp, the map's reads in the cells' bank", ["slScrAutoDisp"],
		"data.pnd = (uint8_t)(1U << _sgl_banks[nbg].map);", "data.pnd = (uint8_t)(1U << _sgl_banks[nbg].cells);",
		places_diff, misses=places_missed("the map's reads in the cells' bank"))
	source_control("slScrAutoDisp with slInitSystem's places", ["slScrAutoDisp"],
		"\tvdp2_access_setup_get(screens, &setup);\n", "\t_sgl_banks_init();\n\tvdp2_access_setup_get(screens, &setup);\n",
		places_diff, misses=places_missed("slInitSystem's places"))
	source_control("slScrAutoDisp, a bit map in its first bank only", ["slScrAutoDisp"],
		"vdp2_access_bitmap_halves(_sgl_banks[nbg].map, screen->chcn, screen->size)", "(1U << _sgl_banks[nbg].map)",
		places_diff, misses=places_missed("a bit map in its first bank only"))
	#? scroll.md counts 116 for "the table's exception for any character read in VRAM-B instead of for NBG0's and
	#? NBG1's"; this copy, that reading of it, misses 115 and none of seven others 116 (25-12-2026). The other four
	#? give scroll.md's counts, so the count isn't asked for here until the spec side says what its copy did.
	source_control("slScrAutoDisp, the table's exception by VRAM-B's cells", ["slScrAutoDisp"],
		"(nbg < SGL_AUTO_T0_FREE_NBGS) ?", "(_sgl_banks[nbg].cells >= VDP2_ACCESS_HALF_B0) ?", places_diff)
	# The controls' runs take gamemath's objects from here instead of building them each.
	shared = tempfile.mkdtemp(prefix="gamemath-objects-")
	try:
		log = host_gamemath.share(args.cc, shared)
		if log:
			print(f"FAIL gamemath doesn't build on the PC:\n{log}")
			return 1
		bad = sum(pieces.run("sgl_registers controls", pending, lambda work: work(), args.jobs))
	finally:
		shutil.rmtree(shared, ignore_errors=True)
	print("ok" if bad == 0 else f"FAIL {bad} controls")
	return 1 if bad else 0


if __name__ == "__main__":
	sys.exit(main())
