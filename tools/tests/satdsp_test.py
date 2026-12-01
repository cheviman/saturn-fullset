#!/usr/bin/env python3
"""
Name:         satdsp_test.py
Description:  Test satdsp (#49), the SCU DSP's assembler and disassembler, against the command formats of the SCU
              User's Manual: every command's word, the words of a program with labels, names, ORG and DW, the C and
              the header satdsp writes, the labels it refuses because their macros clash, the round trip through the
              disassembler, and its errors and warnings.
Version:      0.2.0
Created:      29-11-2026
Modified:     30-11-2026
Author:       Sebastian Toyos

Why the reference is this script's own model: the expected word of each command is built here from the manual's
figures (the field positions of Figures 4.5 to 4.12, ST-97-R5-072694 chapter 4), written apart from satdsp's C. The
model is checked first against words that don't come from it: the five of libjanus's scu_dsp_program_clear, which
libyaul's author encoded by hand, and words worked out by hand from the figures, written here in hexadecimal. A
test against satdsp's own output would fossilize its bugs.

The checker's control: a comparison against a word with one bit changed must fail, or the comparison proves
nothing.

    python3 tools/tests/satdsp_test.py <satdsp>
"""

import random
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

# --- The model: the manual's fields (ST-97-R5-072694, chapter 4).

# Figure 4.5 (p. 92): ALU control bits 29-26, X-bus control 25-20, Y-bus control 19-14, D1-bus control 13-0.
ALU = {"NOP": 0x0, "AND": 0x1, "OR": 0x2, "XOR": 0x3, "ADD": 0x4, "SUB": 0x5, "AD2": 0x6, "SR": 0x8, "RR": 0x9,
	"SL": 0xA, "RL": 0xB, "RL8": 0xF}
# The data RAM sources (p. 107): M0-M3 are 0 to 3, MC0-MC3 the same with bit 2.
RAM = {"M0": 0, "M1": 1, "M2": 2, "M3": 3, "MC0": 4, "MC1": 5, "MC2": 6, "MC3": 7}
# MOV [s],[d]'s other sources (p. 119).
D1_SOURCE = dict(RAM, ALL=0x9, ALH=0xA)
# The D1 bus's destinations (p. 118).
D1_DEST = {"MC0": 0, "MC1": 1, "MC2": 2, "MC3": 3, "RX": 4, "PL": 5, "RA0": 6, "WA0": 7, "LOP": 0xA, "TOP": 0xB,
	"CT0": 0xC, "CT1": 0xD, "CT2": 0xE, "CT3": 0xF}
# The load immediate's destinations (p. 121).
MVI_DEST = {"MC0": 0, "MC1": 1, "MC2": 2, "MC3": 3, "RX": 4, "PL": 5, "RA0": 6, "WA0": 7, "LOP": 0xA, "PC": 0xC}
# The status of a conditional MVI or JMP: bit 5 the flag's value, bits 3-0 the flags (p. 122, p. 143).
STATUS = {"Z": 0x21, "NZ": 0x01, "S": 0x22, "NS": 0x02, "C": 0x24, "NC": 0x04, "T0": 0x28, "NT0": 0x08, "ZS": 0x23,
	"NZS": 0x03}
# The DMA's address add numbers by their code (p. 133).
ADD_NUMBERS = [0, 1, 2, 4, 8, 16, 32, 64]
PROGRAM_WORDS = 256


def op_word(alu="NOP", x=None, p=None, y=None, a=None, d1=None):
	"""An operation command's word. x: the source of MOV s,X. p: "MUL" or the source of MOV s,P. y: the source of
	MOV s,Y. a: "CLR", "ALU" or the source of MOV s,A. d1: (number or source name, destination name)."""
	word = ALU[alu] << 26
	if x is not None:
		word |= (1 << 25) | (RAM[x] << 20)
	if p == "MUL":
		word |= 0x2 << 23
	elif p is not None:
		word |= (0x3 << 23) | (RAM[p] << 20)
	if y is not None:
		word |= (1 << 19) | (RAM[y] << 14)
	if a == "CLR":
		word |= 0x1 << 17
	elif a == "ALU":
		word |= 0x2 << 17
	elif a is not None:
		word |= (0x3 << 17) | (RAM[a] << 14)
	if d1 is not None:
		source, dest = d1
		if isinstance(source, int):
			word |= (0x1 << 12) | (D1_DEST[dest] << 8) | (source & 0xFF)
		else:
			word |= (0x3 << 12) | (D1_DEST[dest] << 8) | D1_SOURCE[source]
	return word


def op_text(alu="NOP", x=None, p=None, y=None, a=None, d1=None):
	"""The same command's source line."""
	parts = []
	if alu != "NOP":
		parts.append(alu)
	if x is not None:
		parts.append(f"MOV {x},X")
	if p == "MUL":
		parts.append("MOV MUL,P")
	elif p is not None:
		parts.append(f"MOV {p},P")
	if y is not None:
		parts.append(f"MOV {y},Y")
	if a == "CLR":
		parts.append("CLR A")
	elif a == "ALU":
		parts.append("MOV ALU,A")
	elif a is not None:
		parts.append(f"MOV {a},A")
	if d1 is not None:
		parts.append(f"MOV {d1[0]},{d1[1]}")
	return " ".join(parts) if parts else "NOP"


def mvi_word(value, dest, status=None):
	word = (0x2 << 30) | (MVI_DEST[dest] << 26)
	if status is None:
		return word | (value & 0x1FFFFFF)
	return word | (1 << 25) | (STATUS[status] << 19) | (value & 0x7FFFF)


def dma_word(add, hold, to_d0, ram, count):
	"""ram: M0-M3 or PRG. count: a number, or a data RAM source's name."""
	word = (0xC << 28) | (ADD_NUMBERS.index(add) << 15)
	if hold:
		word |= 1 << 14
	if to_d0:
		word |= 1 << 12
	word |= (1 << 10) if ram == "PRG" else (RAM[ram] << 8)
	if isinstance(count, int):
		return word | count
	return word | (1 << 13) | RAM[count]


def dma_text(add, hold, to_d0, ram, count):
	mnemonic = "DMA" + ("H" if hold else "") + ("" if add == 1 else str(add))
	return f"{mnemonic} {ram},D0,{count}" if to_d0 else f"{mnemonic} D0,{ram},{count}"


def jmp_word(address, status=None):
	word = (0xD << 28) | address
	if status is not None:
		word |= (1 << 25) | (STATUS[status] << 19)
	return word


# Words that don't come from the model: (source line, word). The first five are libjanus's scu_dsp_program_clear
# (sdk/janus/libjanus/scu/scu_dsp.c, libyaul's), with libyaul's own comments as the source lines; the rest are
# worked out by hand from the manual's figures.
KNOWN = [
	("CLR A", 0x00020000),
	("MOV 1,PL", 0x00001501),
	("ADD", 0x10000000),
	("END", 0xF0000000),
	("NOP", 0x00000000),
	# AD2 0110 in 29-26; MOV MC0,X bit 25 and source 100 in 22-20; MOV MUL,P 10 in 24-23; MOV MC2,Y bit 19 and
	# source 110 in 16-14; MOV ALU,A 10 in 18-17; MOV ALL,MC1 11 in 13-12, destination 0001, source 1001.
	("AD2 MOV MC0,X MOV MUL,P MOV MC2,Y MOV ALU,A MOV ALL,MC1", 0x1B4DB109),
	# MVI to RA0 (0110 in 29-26), the address 0x06004000 in long words.
	("MVI 0x1801000,RA0", 0x99801000),
	# DMA from D0 to M0, 16 words, add mode 001.
	("DMA D0,M0,16", 0xC0008010),
	# DMAH, add 4 (mode 011), M1 to D0 (bit 12), the count in MC3 (bit 13, source 111).
	("DMAH4 M1,D0,MC3", 0xC001F107),
	# JMP NZ: bit 25 and status 000001 in 24-19, to address 5.
	("JMP NZ,5", 0xD2080005),
	# MVI to PC (1100) when Z or S: bit 25 and status 100011.
	("MVI 5,PC,ZS", 0xB3180005),
	("BTM", 0xE0000000),
	("LPS", 0xE8000000),
	("ENDI", 0xF8000000),
]


def model_of(line):
	"""The model's word for one of KNOWN's lines, by the same builders the cases use."""
	table = {
		"CLR A": op_word(a="CLR"),
		"MOV 1,PL": op_word(d1=(1, "PL")),
		"ADD": op_word(alu="ADD"),
		"END": 0xF << 28,
		"NOP": op_word(),
		"AD2 MOV MC0,X MOV MUL,P MOV MC2,Y MOV ALU,A MOV ALL,MC1": op_word("AD2", x="MC0", p="MUL", y="MC2",
			a="ALU", d1=("ALL", "MC1")),
		"MVI 0x1801000,RA0": mvi_word(0x1801000, "RA0"),
		"DMA D0,M0,16": dma_word(1, False, False, "M0", 16),
		"DMAH4 M1,D0,MC3": dma_word(4, True, True, "M1", "MC3"),
		"JMP NZ,5": jmp_word(5, "NZ"),
		"MVI 5,PC,ZS": mvi_word(5, "PC", "ZS"),
		"BTM": 0xE << 28,
		"LPS": (0xE << 28) | (1 << 27),
		"ENDI": (0xF << 28) | (1 << 27),
	}
	return table[line]


def cases():
	"""Every command the manual has, each a (source line, word): the single ones, each field over all its codes,
	and operation commands with their parts mixed (a fixed seed, so a failure is the same on every run)."""
	out = []
	for name in ALU:
		out.append((name, op_word(alu=name)))
	for s in RAM:
		out.append((f"MOV {s},X", op_word(x=s)))
		out.append((f"MOV {s},P", op_word(p=s)))
		out.append((f"MOV {s},Y", op_word(y=s)))
		out.append((f"MOV {s},A", op_word(a=s)))
		# One source field a bus: the same source to both of its registers.
		out.append((f"MOV {s},X MOV {s},P", op_word(x=s, p=s)))
		out.append((f"MOV {s},Y MOV {s},A", op_word(y=s, a=s)))
	out.append(("MOV MUL,P", op_word(p="MUL")))
	out.append(("CLR A", op_word(a="CLR")))
	out.append(("MOV ALU,A", op_word(a="ALU")))
	for d in D1_DEST:
		for s in D1_SOURCE:
			out.append((f"MOV {s},{d}", op_word(d1=(s, d))))
		for n in (-128, -1, 0, 1, 127):
			out.append((f"MOV {n},{d}", op_word(d1=(n, d))))

	rng = random.Random(49)
	for _ in range(300):
		kw = {"alu": rng.choice(list(ALU))}
		if rng.random() < 0.5:
			kw["x"] = rng.choice(list(RAM))
		pick = rng.random()
		if pick < 0.3:
			kw["p"] = "MUL"
		elif pick < 0.5:
			# MOV s,P shares the X bus's source field with MOV s,X.
			kw["p"] = kw.get("x", rng.choice(list(RAM)))
		if rng.random() < 0.5:
			kw["y"] = rng.choice(list(RAM))
		pick = rng.random()
		if pick < 0.2:
			kw["a"] = "CLR"
		elif pick < 0.4:
			kw["a"] = "ALU"
		elif pick < 0.6:
			kw["a"] = kw.get("y", rng.choice(list(RAM)))
		pick = rng.random()
		if pick < 0.3:
			kw["d1"] = (rng.randint(-128, 127), rng.choice(list(D1_DEST)))
		elif pick < 0.7:
			kw["d1"] = (rng.choice(list(D1_SOURCE)), rng.choice(list(D1_DEST)))
		out.append((op_text(**kw), op_word(**kw)))

	# The load immediate: a 25-bit immediate, signed or as an address, and 19 bits with a status.
	for d in MVI_DEST:
		for n in (0, 1, -1, 0xFFFFFF, -0x1000000, 0x1FFFFFF):
			out.append((f"MVI {n},{d}", mvi_word(n, d)))
		for status in STATUS:
			for n in (0, -1, 0x3FFFF, -0x40000, 0x7FFFF):
				out.append((f"MVI {n},{d},{status}", mvi_word(n, d, status)))

	for add in ADD_NUMBERS:
		for hold in (False, True):
			for ram in ("M0", "M1", "M2", "M3"):
				for count in (1, 255, "M0", "M3", "MC0", "MC3"):
					for to_d0 in (False, True):
						out.append((dma_text(add, hold, to_d0, ram, count), dma_word(add, hold, to_d0, ram, count)))
			for count in (1, 255, "M2", "MC1"):
				out.append((dma_text(add, hold, False, "PRG", count), dma_word(add, hold, False, "PRG", count)))

	for address in (0, 1, 128, 255):
		out.append((f"JMP {address}", jmp_word(address)))
		for status in STATUS:
			out.append((f"JMP {status},{address}", jmp_word(address, status)))
	out.append(("BTM", 0xE << 28))
	out.append(("LPS", (0xE << 28) | (1 << 27)))
	out.append(("END", 0xF << 28))
	out.append(("ENDI", (0xF << 28) | (1 << 27)))
	return out


# --- Running satdsp.

def run(satdsp, *args):
	# A refused character's byte comes back in the message, and needn't be text.
	return subprocess.run([satdsp, *[str(a) for a in args]], capture_output=True, text=True, errors="replace")


def assemble(satdsp, tmp, text, name="t"):
	"""Assembles text with satdsp bin: (words, stderr), or (None, stderr) when it refused."""
	source = tmp / f"{name}.dsp"
	binary = tmp / f"{name}.bin"
	source.write_text(text, encoding="utf-8", newline="\n")
	if binary.exists():
		binary.unlink()
	r = run(satdsp, "bin", source, binary)
	if r.returncode != 0:
		return None, r.stderr
	data = binary.read_bytes()
	return list(struct.unpack(f">{len(data) // 4}I", data)), r.stderr


def assemble_lines(satdsp, tmp, lines):
	"""Assembles lines in programs of at most PROGRAM_WORDS: the words, or None with the error."""
	words = []
	for i in range(0, len(lines), PROGRAM_WORDS):
		part, stderr = assemble(satdsp, tmp, "\n".join(lines[i:i + PROGRAM_WORDS]) + "\n")
		if part is None:
			return None, stderr
		words += part
	return words, ""


def disassemble(satdsp, tmp, words):
	"""satdsp dis's text for each word, or None with the error."""
	texts = []
	for i in range(0, len(words), PROGRAM_WORDS):
		part = words[i:i + PROGRAM_WORDS]
		binary = tmp / "d.bin"
		binary.write_bytes(struct.pack(f">{len(part)}I", *part))
		r = run(satdsp, "dis", binary)
		if r.returncode != 0:
			return None, r.stderr
		for k, line in enumerate(r.stdout.splitlines()):
			address, word, text = line.split("  ", 2)
			if int(address, 16) != k or int(word, 16) != part[k]:
				return None, f"dis's line {line!r} is not address {k:02X}, word {part[k]:08X}"
			texts.append(text)
	return texts, ""


def compare(lines, expected, got):
	"""The lines whose word is not the expected one, as messages."""
	failures = []
	if len(got) != len(expected):
		return [f"{len(got)} words for {len(expected)} commands"]
	for line, want, have in zip(lines, expected, got):
		if want != have:
			failures.append(f"{line!r}: {have:08X}, expected {want:08X}")
	return failures


# A program that uses what a single command doesn't: labels before and after their use, names, expressions, ORG and
# DW, upper and lower case, brackets, comments. Its words, by the model.
PROGRAM = """; a comment alone
size = 16			; a name
base = 0x06004000 >> 2		; an expression
start:	mov 0,ct0		; lower case, a label on the command's line
	MVI base + size * 2,RA0
	DMA D0,[M0],size	; brackets, as the manual prints them
	MVI ($20 | 0b11) & ~1,LOP
again:
	ADD  MOV [MC0],X  MOV MUL,P
	JMP NZ,again
	JMP done
	MVI start,PC,Z
	ORG 14
done:	DW 0xDEADBEEF
	DW -1
last:	ENDI
"""
PROGRAM_WORDS_EXPECTED = [
	op_word(d1=(0, "CT0")),
	mvi_word((0x06004000 >> 2) + 32, "RA0"),
	dma_word(1, False, False, "M0", 16),
	mvi_word((0x20 | 3) & ~1, "LOP"),
	op_word("ADD", x="MC0", p="MUL"),
	jmp_word(4, "NZ"),
	jmp_word(14),
	mvi_word(0, "PC", "Z"),
] + [0xF << 28] * 6 + [0xDEADBEEF, 0xFFFFFFFF, (0xF << 28) | (1 << 27)]
PROGRAM_LABELS = [("START", 0), ("AGAIN", 4), ("DONE", 14), ("LAST", 16)]

# Sources satdsp must refuse, each with what its message must hold. Each goes after a line with a NOP, so a source
# of one line fails on line 2; one of two lines gives the line it must fail on before the message.
ERRORS = [
	("ADD SUB", "two ALU operations"),
	("MOV 1,PL MOV 2,RX", "two transfers on the D1 bus"),
	("MOV M0,X MOV M1,P", "two sources on the X bus"),
	("MOV M0,Y MOV MC0,A", "two sources on the Y bus"),
	("MOV MUL,P MOV M0,P", "two transfers into P"),
	("CLR A MOV ALU,A", "two operations on A"),
	("MOV 128,PL", "MVI takes a longer one"),
	("MOV -129,PL", "MVI takes a longer one"),
	("MOV M0,PC", "data RAM moves to"),
	("MOV ALL,X", "ALL and ALH move to"),
	("MOV MUL,A", "MOV MUL goes to P"),
	("MVI 0x2000000,RA0", "does not fit in 25 bits"),
	("MVI -0x1000001,PL", "does not fit in 25 bits"),
	("MVI 0x80000,PL,Z", "does not fit in 19 bits"),
	("MVI 1,TOP", "MVI moves to"),
	("MVI 1,PL,X", "a status expected"),
	("JMP 256", "JMP's address 256"),
	("JMP nowhere", "'nowhere' is not defined"),
	("JMP Q,1", "'Q' is not defined"),
	("DMA3 D0,M0,1", "the address add number 3"),
	("DMA D0,M0,256", "a DMA's count 256"),
	("DMA D0,MC0,1", "a DMA from D0 goes to"),
	("DMA PRG,D0,1", "a DMA is D0,ram,count"),
	("DMA M0,M1,1", "goes to D0"),
	("FOO", "'FOO' is not a command"),
	("END END", "after the end of the command"),
	("ADD: END", "'ADD' is a word of the language"),
	("count = 1\ncount = 2", "3: 'count' is defined twice"),
	("ORG nowhere", "'nowhere' is not defined above this line"),
	("first = second\nsecond = 1", "2: 'second' is not defined above this line"),
	("DW 0x100000000", "over 32 bits"),
	("MVI 1 / 0,PL", "a division by zero"),
	("MVI 1 @ 2,PL", "'@' is not part of the language"),
	("MVI 12abc,PL", "a number that is not one"),
]

# #370: labels whose macros clash, as C symbol dsp_prog's. Each program assembles (names are as written, and bin takes
# it), but asm must refuse it and write nothing: its message names the line, the label, the macro and what it clashes
# with. (text, line, label, macro, what it clashes with)
SIZE = "the program's size"
GUARD = "the header's include guard"
CLASHES = [
	("loop: NOP\nLoop: ENDI\n", 2, "Loop", "DSP_PROG_LOOP", "the label 'loop', line 1"),
	("loop: Loop: ENDI\n", 1, "Loop", "DSP_PROG_LOOP", "the label 'loop', line 1"),
	("NOP\nstart: NOP\nloop: NOP\nlast: NOP\nLOOP: ENDI\n", 5, "LOOP", "DSP_PROG_LOOP", "the label 'loop', line 3"),
	("a.b: NOP\na_b: ENDI\n", 2, "a_b", "DSP_PROG_A_B", "the label 'a.b', line 1"),
	(".x: NOP\n_X: ENDI\n", 2, "_X", "DSP_PROG__X", "the label '.x', line 1"),
	(".1st: NOP\n_1ST: ENDI\n", 2, "_1ST", "DSP_PROG__1ST", "the label '.1st', line 1"),
	("NOP\nwords: ENDI\n", 2, "words", "DSP_PROG_WORDS", SIZE),
	("WORDS: ENDI\n", 1, "WORDS", "DSP_PROG_WORDS", SIZE),
	("dsp_h: ENDI\n", 1, "dsp_h", "DSP_PROG_DSP_H", GUARD),
	("NOP\nNOP\nDSP.h: ENDI\n", 3, "DSP.h", "DSP_PROG_DSP_H", GUARD),
]
# The control: names that come near a clash and have none, with each label's macro. A name for a number has no macro,
# so words = 5 is free.
NO_CLASH = """	words = 5
	dsp_h = words + 1
.loop:	MOV dsp_h,CT0
loop:	NOP
loop_:	NOP
.1:	NOP
_words:	NOP
words.:	NOP
word:	NOP
wordsy:	NOP
dsp:	NOP
dsp_h_: ENDI
"""
NO_CLASH_LABELS = ["_LOOP", "LOOP", "LOOP_", "_1", "_WORDS", "WORDS_", "WORD", "WORDSY", "DSP", "DSP_H_"]
# The characters of a name that aren't letters or digits: the ones the macro has an underscore for.
NAME_PUNCTUATION = "._"


def main():
	if len(sys.argv) != 2:
		print(__doc__)
		return 2
	# Resolved: Windows' CreateProcess doesn't find a relative path written with forward slashes.
	satdsp = str(Path(sys.argv[1]).resolve())
	failures = []

	# The model against the words that don't come from it.
	for line, word in KNOWN:
		if model_of(line) != word:
			failures.append(f"the model gives {model_of(line):08X} for {line!r}, known as {word:08X}")
	if failures:
		print("\n".join(f"FAIL: {f}" for f in failures))
		return 1
	print(f"ok: the model gives the {len(KNOWN)} known words")

	with tempfile.TemporaryDirectory(prefix="satdsp-") as folder:
		tmp = Path(folder)

		# 1. The known words, then every command against the model.
		for what, pairs in (("known", KNOWN), ("model", cases())):
			lines = [line for line, _ in pairs]
			expected = [word for _, word in pairs]
			got, stderr = assemble_lines(satdsp, tmp, lines)
			if got is None:
				failures.append(f"{what}: satdsp refused: {stderr.strip()}")
				continue
			bad = compare(lines, expected, got)
			failures += [f"{what}: {b}" for b in bad[:20]]
			if not bad:
				print(f"ok: {len(lines)} commands assemble into the {what} words")

			# The checker's control: one bit of one expected word changed must be reported.
			changed = list(expected)
			changed[len(changed) // 2] ^= 1 << 8
			if len(compare(lines, changed, got)) != 1:
				failures.append(f"{what}: the control, an expected word with a bit changed, was not reported")

			# 2. The round trip: the disassembly of each word assembles into the word again.
			texts, error = disassemble(satdsp, tmp, expected)
			if texts is None:
				failures.append(f"{what}: dis: {error.strip()}")
				continue
			again, stderr = assemble_lines(satdsp, tmp, texts)
			if again is None:
				failures.append(f"{what}: satdsp refused its own disassembly: {stderr.strip()}")
				continue
			bad = compare(texts, expected, again)
			failures += [f"{what}: round trip: {b}" for b in bad[:20]]
			if not bad:
				print(f"ok: {len(texts)} disassembled commands assemble into the same words ({what})")

		# 3. Words that are no command: DW, and the same word back. Class 01; ALU code 7; D1 control 10; MVI to an
		# unused destination; a JMP with a status the manual doesn't have; D1 destination 8. And commands with a bit
		# outside their fields: the DW, with the command and the stray bits as a comment: a source with no transfer
		# on the X bus; a DMA with bit 11; END with a low bit; and the BIOS's own (1.00a, U, its program's address
		# 5), the X bus's choice of P's source without the bit that moves it.
		strays = [0x40000000, 0x1C000000, 0x00002000, 0xA0000001, 0xD2800000, 0x00001800,
			0x00100000, 0xC0000801, 0xF0000001, 0x00861540]
		comments = {
			0x00100000: "NOP, and 0x00100000",
			0xC0000801: "DMA0 D0,M0,1, and 0x00000800",
			0xF0000001: "END, and 0x00000001",
			0x00861540: "MOV M0,A  MOV 64,PL, and 0x00800000",
		}
		texts, error = disassemble(satdsp, tmp, strays)
		if texts is None:
			failures.append(f"strays: dis: {error.strip()}")
		else:
			for word, text in zip(strays, texts):
				want = f"DW 0x{word:08X}" + (" ; " + comments[word] if word in comments else "")
				if text != want:
					failures.append(f"strays: {word:08X} disassembles as {text!r}, not as {want!r}")
			again, stderr = assemble_lines(satdsp, tmp, texts)
			if again != strays:
				failures.append(f"strays: the DWs assemble into {again}, {stderr.strip()}")
			else:
				print(f"ok: {len(strays)} words that are no command are DW, and assemble back")

		# 4. A program with labels, names, ORG and DW; its header and its C.
		got, stderr = assemble(satdsp, tmp, PROGRAM, "program")
		if got is None:
			failures.append(f"program: satdsp refused: {stderr.strip()}")
		else:
			lines = [f"address {i}" for i in range(len(PROGRAM_WORDS_EXPECTED))]
			bad = compare(lines, PROGRAM_WORDS_EXPECTED, got)
			failures += [f"program: {b}" for b in bad]
			if not bad:
				print(f"ok: the program with labels, names, ORG and DW is its {len(got)} words")
		out_c = tmp / "prog.c"
		out_h = tmp / "prog.h"
		r = run(satdsp, "asm", tmp / "program.dsp", out_c, out_h, "dsp_prog")
		if r.returncode != 0:
			failures.append(f"asm: exit {r.returncode}: {r.stderr.strip()}")
		else:
			n = len(PROGRAM_WORDS_EXPECTED)
			header = "/* Generated by satdsp from program.dsp: the build writes it again, do not edit. */\n"
			want_h = header + "#ifndef DSP_PROG_DSP_H\n#define DSP_PROG_DSP_H\n\n#include <stdint.h>\n\n" \
				+ "/* The program's commands, from address 0. */\n" + f"#define DSP_PROG_WORDS {n}\n" \
				+ "\n/* Each label's address: what the DSP's program counter is set to. */\n" \
				+ "".join(f"#define DSP_PROG_{name} {address}\n" for name, address in PROGRAM_LABELS) \
				+ "\nextern const uint32_t dsp_prog[DSP_PROG_WORDS];\n\n#endif\n"
			rows = []
			for i in range(0, n, 4):
				row = ", ".join(f"0x{w:08X}" for w in PROGRAM_WORDS_EXPECTED[i:i + 4])
				rows.append("\t" + row + ("," if i + 4 < n else "") + "\n")
			want_c = header + '#include "prog.h"\n\nconst uint32_t dsp_prog[DSP_PROG_WORDS] = {\n' + "".join(rows) + "};\n"
			# Read as bytes: satdsp writes the same ones on every platform.
			if out_h.read_bytes() != want_h.encode():
				failures.append(f"asm: the header is\n{out_h.read_bytes().decode()}\nnot\n{want_h}")
			elif out_c.read_bytes() != want_c.encode():
				failures.append(f"asm: the C is\n{out_c.read_bytes().decode()}\nnot\n{want_c}")
			else:
				print("ok: asm writes the header with the labels and the C, byte for byte")

		# The listing has each command's address and word beside its line.
		r = run(satdsp, "list", tmp / "program.dsp")
		listing = r.stdout.splitlines()
		want = ["0E  DEADBEEF  done:\tDW 0xDEADBEEF", "08  F0000000  ; (ORG's gap)", "04  13400000  \tADD  MOV [MC0],X  MOV MUL,P"]
		missing = [w for w in want if w not in listing]
		if r.returncode != 0 or missing:
			failures.append(f"list: exit {r.returncode}, without {missing}")
		else:
			print("ok: list gives each command's address and word beside its line")

		# 5. The errors: exit 1, the line and what is wrong.
		for text, expect in ERRORS:
			got, stderr = assemble(satdsp, tmp, "NOP\n" + text + "\n", "error")
			where = "error.dsp:" + ("" if "\n" in text else "2: ")
			if got is not None:
				failures.append(f"error: {text!r} assembled")
			elif where not in stderr or expect not in stderr or (where + expect not in stderr and "\n" in text):
				failures.append(f"error: {text!r} gave {stderr.strip()!r}, not {where!r} with {expect!r}")
		got, stderr = assemble(satdsp, tmp, "NOP\n" * (PROGRAM_WORDS + 1), "long")
		if got is not None or f"long.dsp:{PROGRAM_WORDS + 1}: " not in stderr or "longer than the DSP's program RAM" not in stderr:
			failures.append(f"error: a program of {PROGRAM_WORDS + 1} commands gave {stderr.strip()!r}")
		got, stderr = assemble(satdsp, tmp, "NOP\n" * PROGRAM_WORDS, "full")
		if got is None or len(got) != PROGRAM_WORDS:
			failures.append(f"a program of {PROGRAM_WORDS} commands, the control, was refused: {stderr.strip()!r}")
		got, stderr = assemble(satdsp, tmp, "NOP\nNOP\nORG 1\n", "back")
		if got is not None or "back.dsp:3: ORG 1 is not from this address, 2" not in stderr:
			failures.append(f"error: an ORG backwards gave {stderr.strip()!r}")
		got, stderr = assemble(satdsp, tmp, "; nothing\n", "empty")
		if got is not None or "no command" not in stderr:
			failures.append(f"error: a source with no command gave {stderr.strip()!r}")
		if not any(f.startswith("error:") for f in failures):
			print(f"ok: {len(ERRORS) + 3} wrong sources are refused, each naming its line and what is wrong")

		# 5b. The labels whose macros clash (#370).
		bad = []
		for text, line, label, macro, other in CLASHES:
			out_c, out_h = tmp / "clash.c", tmp / "clash.h"
			got, stderr = assemble(satdsp, tmp, text, "clash")
			if got is None:
				bad.append(f"clash: {text!r} doesn't assemble, so it shows nothing about the macros: {stderr.strip()!r}")
			r = run(satdsp, "asm", tmp / "clash.dsp", out_c, out_h, "dsp_prog")
			want = f"clash.dsp:{line}: the label '{label}' gives the C macro {macro}, as {other}"
			if r.returncode != 1 or want not in r.stderr:
				bad.append(f"clash: {text!r} gave exit {r.returncode}, {r.stderr.strip()!r}, not {want!r}")
			for out in (out_c, out_h):
				if out.exists():
					bad.append(f"clash: {text!r} wrote {out.name}")
					out.unlink()
		failures += bad
		if not bad:
			print(f"ok: {len(CLASHES)} programs whose labels' macros clash assemble, and asm refuses them with the line")
		(tmp / "near.dsp").write_bytes(NO_CLASH.encode())
		r = run(satdsp, "asm", tmp / "near.dsp", tmp / "near.c", tmp / "near.h", "dsp_prog")
		want = [f"#define DSP_PROG_{name} {address}" for address, name in enumerate(NO_CLASH_LABELS)]
		got_lines = (tmp / "near.h").read_text().splitlines() if r.returncode == 0 else []
		if r.returncode != 0 or [g for g in got_lines if g.startswith("#define DSP_PROG_")][2:] != want:
			failures.append(f"clash control: names with no clash gave exit {r.returncode}, {r.stderr.strip()!r}, {got_lines}")
		else:
			print(f"ok: the control, {len(want)} labels near a clash, is written with each one's macro")
		# Every character but the line's end: where a<c>b: is one name, its macro is DSP_PROG_A_B only when c is one
		# of NAME_PUNCTUATION, which CLASHES covers.
		taken = ""
		for c in range(1, 256):
			if c == ord("\n"):
				continue
			(tmp / "char.dsp").write_bytes(b"a" + bytes([c]) + b"b: ENDI\n")
			r = run(satdsp, "asm", tmp / "char.dsp", tmp / "char.c", tmp / "char.h", "dsp_prog")
			if r.returncode == 0 and "#define DSP_PROG_A_B 0\n" in (tmp / "char.h").read_text():
				taken += chr(c)
		if taken != NAME_PUNCTUATION:
			failures.append(f"the characters a macro has an underscore for are {taken!r}, not {NAME_PUNCTUATION!r}")
		else:
			print(f"ok: of all 254 characters, only {' and '.join(taken)} are in a name and an underscore in its macro")
		# No label starts with a digit: a token that does is a number.
		for text, expect in (("1a: ENDI\n", "a number that is not one"), ("1: ENDI\n", "a command expected")):
			got, stderr = assemble(satdsp, tmp, "NOP\n" + text, "digit")
			if got is not None or "digit.dsp:2: " + expect not in stderr:
				failures.append(f"digit: {text!r} gave {got}, {stderr.strip()!r}")

		# 6. The warnings: assembled, and said.
		got, stderr = assemble(satdsp, tmp, "DMA D0,M0,0\n", "warn")
		if got != [dma_word(1, False, False, "M0", 0)] or "warn.dsp:1: warning: a DMA count of 0" not in stderr:
			failures.append(f"warning: a DMA count of 0 gave {got}, {stderr.strip()!r}")
		got, stderr = assemble(satdsp, tmp, "NOP\nDMA4 D0,M0,MC1\nDMAH2 D0,M1,3\nDMA4 D0,M0,3\n", "warn")
		if got is None or stderr.count("warning: the manual gives this DMA the address add numbers 0 and 1 only") != 2 \
				or "warn.dsp:2: " not in stderr or "warn.dsp:3: " not in stderr:
			failures.append(f"warning: the add numbers gave {got}, {stderr.strip()!r}")
		else:
			print("ok: a DMA count of 0 and an add number the manual doesn't give a DMA are warned about")

		# 7. Usage errors: exit 2, and a symbol that is no C identifier.
		for args in ([], ["asm"], ["bin", "a"], ["dis"], ["what", "a", "b"]):
			r = run(satdsp, *args)
			if r.returncode != 2 or "usage: satdsp" not in r.stderr:
				failures.append(f"usage: {args} gave exit {r.returncode}")
		r = run(satdsp, "asm", tmp / "program.dsp", tmp / "x.c", tmp / "x.h", "9lives")
		if r.returncode != 2:
			failures.append(f"usage: a symbol that is no C identifier gave exit {r.returncode}")
		r = run(satdsp, "bin", tmp / "missing.dsp", tmp / "x.bin")
		if r.returncode != 1 or "cannot read" not in r.stderr:
			failures.append(f"a missing source gave exit {r.returncode}: {r.stderr.strip()!r}")
		(tmp / "odd.bin").write_bytes(b"\x00" * 5)
		r = run(satdsp, "dis", tmp / "odd.bin")
		if r.returncode != 1:
			failures.append(f"dis of 5 bytes gave exit {r.returncode}")

	if failures:
		print("\n".join(f"FAIL: {f}" for f in failures))
		print(f"satdsp_test: {len(failures)} failed")
		return 1
	print("satdsp_test: passed")
	return 0


if __name__ == "__main__":
	sys.exit(main())
