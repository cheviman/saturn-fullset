#!/usr/bin/env python3
"""
Name:         sgl_registers.py
Description:  libsgl's register functions against spec/'s records (#18, #270): for each run of a record, a program
              makes its calls in order from slInitSystem's base state (spec/sgl/system.md, m224) and compares
              SGL's copy of the registers after each with what the record says differs from the base, every one
              of the 144 words. Built and run on the PC.
Version:      0.2.1
Created:      28-11-2026
Modified:     06-12-2026 (0.2.1: slCharNbg3's round 1 replays, COL_TYPE_256 being in interface.json since #380)
Author:       Sebastian Toyos

The calls, their arguments and the expected values are read from spec/ at run time, never copied into this script
(the clean room, docs/cleanroom.md). The functions run on the PC with libsgl's copy of the registers in an array
(SGL_HOST_TEST, sgl_internal.h). The runs, each one a sequence from the base state where a line keeps what the
ones before it left:

- round 1 of a section: the calls in order, then "VDP2 REG: A to B" (and the VDP2 VRAM words, for a function that
  writes them);
- round 2 of a section: one line for each call;
- #270's, for its 14 functions: the section's lines, then records/<function>.txt's, then the section's under "The
  bytes" (spec/README.md and each section's "Measured (#270)"). A line is one or more statements: calls, a write
  to SGL's copy of a register (VDP2_RAMCTL = 0x1327) or to the work RAM a call reads (memcpy);
- records/scroll_mixed.txt, scroll_kept.txt and scroll_color_mode.txt: a run each, with several functions.

Nothing is left out in silence. These fail, with the file and the line: a section or a file of records that is
missing, a line that can't be read, a call the headers can't make, a run whose number of lines isn't the one spec/
gives for it, a file of #270's records no run replays, and a total that isn't spec/README.md's. A program that
checks fewer states than its run has fails too. What isn't replayed is in LEFT and LEFT_STEPS with its reason,
printed each time, and an entry that no longer applies fails.

    py sdk/tests/sgl_registers.py [--module scroll] [--function NAME] [--source FILE] [--cc gcc] [--keep DIR]
    py sdk/tests/sgl_registers.py --controls [--cc gcc]

--source compiles that file instead of libsgl's module; --spec reads another copy of spec/ (the controls'); --cc
is the PC's C compiler (cc, gcc or clang; cl is not taken: the test needs C11). --controls runs this script on
copies of spec/ with one thing wrong in each, and every one must fail for its own reason (CONTROLS).
"""

import argparse
import json
import os
import re
import shutil
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.normpath(os.path.join(HERE, "..", ".."))
SPEC_ROOT = os.path.join(ROOT, "spec")
LIBSGL = os.path.join(ROOT, "sdk", "janus", "libsgl")
VDP2_MAP = os.path.join(ROOT, "sdk", "janus", "libjanus", "scu", "bus", "b", "vdp", "vdp2", "map.h")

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
	"scroll": {
		"slCurRpara": "no record (#250)",
		"slKtableRA": "KTCTL, KTAOF and RAMCTL are in its record, the table address it writes in VDP2 VRAM isn't (#380)",
		"slKtableRB": "as slKtableRA (#380)",
		"slMakeKtable": "its record is the first bytes of the table it writes, without a rule (#380)",
		"slMapNbg2": "its record is the state after two calls, and PNCN2 goes to 0 in it without a rule (#380)",
		"slRparaInitSet": "no record (#250)",
		"slScrAutoDisp": "its record has one screen at a time, and the cycle patterns come from all of them (#380)",
		"slScrMatConv": "its record is the rotation table after one state, without a rule (#380)",
		"slScrMatSet": "as slScrMatConv (#380)",
	},
}

# The runs of the old records that can't be replayed whole, by function and run, with the reason. None since #380
# put COL_TYPE_256 in interface.json, which slCharNbg3's round 1 names.
LEFT_STEPS = {}

# What a record's call may name besides the headers' constants: the probe's own conversions. toFIXED as the
# records use it cuts towards zero (math.md, slCalcPoint's toFIXED(-0.2) = FFFFCCCD); DEGtoANG likewise.
# //? DEGtoANG's value is not in spec/ (#256).
PRELUDE = """
#define toFIXED(a) ((FIXED)((a) * 65536.0))
#define DEGtoANG(d) ((ANGLE)((d) * 65536.0 / 360.0))
"""

# The work RAM the calls under "The bytes" read and write (from 001FFFFF to past 00208001): an array, aligned so
# that an address keeps what it is modulo 256. An address outside it ends the program.
WORK_RAM_START = 0x001FFF00
WORK_RAM_BYTES = 0x10000
WORK_RAM_ALIGN = 0x100
VDP2_VRAM_START = 0x25E00000
VDP2_VRAM_BYTES = 0x80000


class SpecError(Exception):
	"""Something of spec/'s records that can't be replayed: where, and what."""


class Step:
	def __init__(self, where, text, code, expected, vram=None):
		self.where = where		# the file and line it was read from
		self.text = text		# as the record gives it
		self.code = code		# its C statements
		self.expected = expected	# {register offset: value}, or None: no state to compare here
		self.vram = vram or []		# [(address, old bytes, new bytes)]


class Run:
	def __init__(self, name, label, steps, count=None, says=None):
		self.name = name	# the function, or the file of several functions
		self.label = label
		self.steps = steps
		self.count = count	# how many states spec/ says it has, and where it says so
		self.says = says

	def states(self):
		return sum(step.expected is not None for step in self.steps)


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
		return f"_sgl_vdp2_copy[0x{regs[m.group(1)]:03X} >> 1] = {m.group(2)}"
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
			notes.append(f"left {name} round 1: it printed values this function doesn't return; its round 2 is replayed")
			return None
		if not calls:
			raise SpecError(f"{where}: no call can be read")
		steps = [Step(where, c, line_code(c, where, regs, known), None) for c in calls]
		steps[-1].expected, steps[-1].vram = state, vram
		return Run(name, "round 1", steps)
	return None


def round2(name, start, lines, regs, known):
	"""Round 2's calls, each with its state, or None."""
	first = next((k for k, line in enumerate(lines) if line.startswith("Measured: round 2")), None)
	if first is None:
		return None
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
		steps.append(Step(where, m.group(1), line_code(m.group(1), where, regs, known), state))
	if not steps:
		raise SpecError(f"scroll.md:{start + first}: round 2 has no lines")
	return Run(name, "round 2", steps)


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


def read_runs(spec, module, regs, known, only):
	"""Every run of the module's records, what isn't replayed ([notes]) and what is wrong ([errors])."""
	runs, notes, errors = [], [], []
	secs = sections(spec, module)
	for name in only or []:
		if name not in secs:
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
			if run:
				runs.append(run)
				found.append(run)
		if not found:
			errors.append(f"{module}.md:{start}: {name} has no record of registers")
	for name in left:
		if name not in secs:
			errors.append(f"{name}, in LEFT, has no section in {module}.md")
	if module != "scroll":
		return runs, notes, errors, None

	# The files of several functions, and #270's total.
	texts = {name: "\n".join(secs[name][1]) for name in named}
	total = None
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
	text = open(os.path.join(LIBSGL, "base_state.inc"), encoding="utf-8").read()
	body = re.search(r"_sgl_base_vdp2_regs\[\d+\] = \{(.*?)\};", text, re.S).group(1)
	return [int(v, 16) for v in re.findall(r"0x([0-9A-F]{4})", body)]


def c_string(text):
	return text.replace("\\", "\\\\").replace('"', '\\"').replace("%", "%%")


def harness(runs, regs):
	"""The program that makes the runs' calls: it prints each difference and, for each run, how many states it
	checked."""
	inv = {v: k for k, v in regs.items()}
	skip = {regs[r] for r in SKIP_REGS}
	lines = ["#include <stdint.h>", "#include <stdio.h>", "#include <stdlib.h>", "#include <string.h>",
		'#include "sgl.h"', PRELUDE,
		f"uint16_t _sgl_vdp2_copy[{REG_COUNT}];",
		f"static const uint16_t base[{REG_COUNT}] = {{ {', '.join(f'0x{v:04X}' for v in base_regs())} }};",
		f"static _Alignas({WORK_RAM_ALIGN}) uint8_t work_ram_bytes[{WORK_RAM_BYTES}];",
		f"static uint8_t vram[{VDP2_VRAM_BYTES}], vram_want[{VDP2_VRAM_BYTES}];",
		"static int fails, checked;",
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
		"static void expect(const char *label, const uint16_t *want) {",
		"\tchecked++;",
		f"\tfor (int k = 0; k < {REG_COUNT}; k++) {{",
		f"\t\tif ({' || '.join(f'k == {o >> 1}' for o in sorted(skip))}) continue;",
		"\t\tif (_sgl_vdp2_copy[k] != want[k]) {",
		"\t\t\tfails++;",
		'\t\t\tprintf("DIFF %s: register 0x%03X is %04X where the record has %04X\\n", label, k * 2,'
		" _sgl_vdp2_copy[k], want[k]);",
		"\t\t}", "\t}", "}"]
	for index, run in enumerate(runs):
		lines += [f"static void run{index}(void) {{", f"\tuint16_t want[{REG_COUNT}];",
			"\tfails = checked = 0;",
			f"\tmemcpy(_sgl_vdp2_copy, base, sizeof(base)); /* {run.name}, {run.label} */",
			"\tmemset(vram, 0, sizeof(vram));"]
		vram = [entry for step in run.steps for entry in step.vram]
		for address, old, _new in vram:
			for k in range(len(old) // 2):
				lines.append(f"\tvram[0x{address - VDP2_VRAM_START + k:X}] = 0x{old[2 * k:2 * k + 2]};")
		lines.append("\tmemcpy(vram_want, vram, sizeof(vram));")
		for step in run.steps:
			lines += [f"\t{code};" for code in step.code]
			if step.expected is None:
				continue
			lines.append("\tmemcpy(want, base, sizeof(base));")
			lines += [f"\twant[{off >> 1}] = 0x{val:04X}; /* {inv[off]} */" for off, val in sorted(step.expected.items())]
			lines.append(f'\texpect("{c_string(f"{run.name} {run.label} {step.where}: {step.text[-110:]}")}", want);')
			if step.vram:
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
	lines += ["int main(void) {"] + [f"\trun{index}();" for index in range(len(runs))] + ["\treturn 0;", "}"]
	return "\n".join(lines) + "\n"


def write_host_map(folder, regs):
	"""The register offsets alone: vdp2/map.h itself includes the rest of Janus, which the PC doesn't build."""
	lines = [f"#define {name} 0x{off:04X}UL" for name, off in sorted(regs.items(), key=lambda kv: kv[1])]
	open(os.path.join(folder, "sgl_host_map.h"), "w", encoding="utf-8").write("\n".join(lines) + "\n")


def compile_and_run(cc, folder, sources):
	exe = os.path.join(folder, "t.exe" if os.name == "nt" else "t")
	inc = ["-I", os.path.join(LIBSGL, "include"), "-I", LIBSGL, "-I", folder]
	# The records' addresses are 32 bits, the PC's pointers usually 64.
	cmd = [cc, "-std=c11", "-DSGL_HOST_TEST", "-Wall", "-Wno-int-to-pointer-cast", "-o", exe] + inc + sources + ["-lm"]
	r = subprocess.run(cmd, capture_output=True, text=True)
	if r.returncode:
		return 2, (r.stdout + r.stderr)[-3000:]
	r = subprocess.run([exe], capture_output=True, text=True)
	return r.returncode, r.stdout + r.stderr


def check_group(args, folder, source, regs, runs):
	"""Builds and runs one program with these runs: ([(run, states checked, differences)], [its other lines])."""
	h = os.path.join(folder, f"h_{runs[0].name}.c")
	open(h, "w", encoding="utf-8").write(harness(runs, regs))
	code, out = compile_and_run(args.cc, folder, [h, source])
	done = {int(i): (int(c), int(f)) for i, c, f in re.findall(r"^RUN (\d+) (\d+) (\d+)$", out, re.M)}
	other = [line for line in out.strip().splitlines() if not line.startswith("RUN ")]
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
	args = parser.parse_args()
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
	bad = 0

	def run_on(name, change, expect, count=None, code=None):
		nonlocal bad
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
			bad += bool(problems)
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
	run_on("slPlaneNbg1's section without its records",
		lambda spec: [edit_section(spec, "slPlaneNbg1", "^Measured: round 2", 0, lambda l, n: "Round 2:")
			and edit_section(spec, "slPlaneNbg1", "^Measured: native", 0, lambda l, n: "Round 1:")
			and r"^FAIL scroll\.md:\d+: slPlaneNbg1 has no record of registers$"], [], 0, 2)
	print("ok" if bad == 0 else f"FAIL {bad} controls")
	return 1 if bad else 0


if __name__ == "__main__":
	sys.exit(main())
