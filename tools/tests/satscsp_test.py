#!/usr/bin/env python3
"""
Name:         satscsp_test.py
Description:  Test satscsp (#1240), the SCSP DSP's assembler: the echo and the CD's level meter written for it give the
              words the two programs written by hand give today; each check refuses a program that breaks it, with its
              line; and its C and its listing.
Version:      0.1.0
Created:      30-12-2026
Modified:     30-12-2026
Author:       Sebastian Toyos

The reference for the words isn't satscsp's own output: tools/tests/satscsp/reference.c compiles sdk/tests/dsp_effect/
echo.h and libjanus's scsp_cd_level.c as they are and prints what they write. The control: the same comparison with one
bit of the reference changed must fail.

    python3 tools/tests/satscsp_test.py <satscsp> [<reference>]

Without <reference> (the build of tools/tests/satscsp), only the checks and the output are tested.
"""

import re
import subprocess
import sys
import tempfile
from pathlib import Path

EXAMPLES = Path(__file__).resolve().parent.parent / "scsp_dsp" / "examples"
STEP_WORDS = 4
MPRO_WORDS = 128 * STEP_WORDS

failures = []


def fail(text):
	failures.append(text)


def run(tool, *args):
	return subprocess.run([str(tool), *map(str, args)], capture_output=True, text=True)


def assemble(tool, folder, source, symbol="p"):
	"""Runs asm on a source file. Returns (the header's text, {array: words}, the result)."""
	c, h = folder / f"{symbol}.c", folder / f"{symbol}.h"
	for path in (c, h):
		path.unlink(missing_ok=True)
	result = run(tool, "asm", source, c, h, symbol)
	if result.returncode != 0:
		return None, None, result
	arrays = {}
	for name, body in re.findall(rf"const uint16_t {symbol}_(\w+)\[[^\]]*\] = \{{(.*?)\}};", c.read_text(), re.S):
		arrays[name] = [int(w, 16) for w in re.findall(r"0x([0-9A-F]+)", body)]
	return h.read_text(), arrays, result


def macros(header):
	return {name: int(value) for name, value in re.findall(r"^#define P_(\w+) (\d+)$", header, re.M)}


def padded(words, count):
	return words + [0] * (count - len(words))


def compare(name, got, want):
	"""The first difference between two lists of words, or None."""
	if len(got) != len(want):
		return f"{name}: {len(got)} words, not {len(want)}"
	for i, (g, w) in enumerate(zip(got, want)):
		if g != w:
			return f"{name}: word {i} is {g:04X}, not {w:04X}"
	return None


# --- The programs written by hand.

def words_of_the_originals(tool, reference, folder):
	result = run(reference)
	if result.returncode != 0:
		fail(f"reference: exit {result.returncode}: {result.stdout}{result.stderr}")
		return
	want = {}
	for line in result.stdout.splitlines():
		name, *words = line.split()
		want[name] = [int(w, 16) for w in words]

	pairs = []
	header, got, r = assemble(tool, folder, EXAMPLES / "echo.scsp")
	if header is None:
		fail(f"echo.scsp: {r.stderr}")
		return
	for part in ("coef", "madrs", "steps"):
		pairs.append((f"echo {part}", got[part], want[f"echo_{part}"]))
		# What the build compiled, as the initializer of Janus's struct gives it.
		pairs.append((f"echo {part} compiled", want[f"generated_{part}"], want[f"echo_{part}"]))
	m = macros(header)
	if (m.get("COEF_GAIN"), m.get("ADDRESS_DELAY"), m.get("RBL"), m.get("STEPS")) != (1, 1, 0, 8):
		fail(f"echo.h: {m}")
	if "#define P_RING_SILENCE 0x0000\n" not in header:
		fail("echo.h: the ring is read as it is, and its silence is not 0")
	if want["generated_rbl"] != [0]:
		fail(f"echo: the compiled program's rbl is {want['generated_rbl']}")

	for source, name in (("cd_level_load.scsp", "load"), ("cd_level.scsp", "level")):
		header, got, r = assemble(tool, folder, EXAMPLES / source)
		if header is None:
			fail(f"{source}: {r.stderr}")
			continue
		pairs.append((f"{name} coef", padded(got["coef"], 64), want[f"{name}_coef"]))
		pairs.append((f"{name} steps", padded(got["steps"], MPRO_WORDS), want[f"{name}_steps"]))
		m = macros(header)
		if name == "load":
			pairs.append(("load madrs", padded(got["madrs"], 32), want["load_madrs"]))
			if m.get("SOUND_RAM") != 0 or m.get("TABLE_WORDS") != 512:
				fail(f"cd_level_load.h: {m}")
		# cd_level.h's SCSP_CD_LEVEL_STEPS(3) and a step more for each side taken alone.
		elif (m.get("STEPS"), m.get("ADDRESSES"), m.get("SOUND_RAM")) != (15 + 11 * 3 + 2, 0, 0):
			fail(f"cd_level.h: {m}")

	for name, got_words, want_words in pairs:
		difference = compare(name, got_words, want_words)
		if difference:
			fail(difference)
		changed = list(want_words)
		changed[0] ^= 1
		if compare(name, got_words, changed) is None:
			fail(f"control: {name} passes with a bit of the reference changed")
	print(f"{len(pairs)} parts of the programs written by hand compared")


# --- Each check: a program that breaks it, the line it is on, and what it says.

ADDR = ".address d = 4\n"
CHECKS = [
	# name, source, line, message
	("an access at an even step", ADDR + "nop\nnop\nread ring[d]\nnop\nmems0 = read\n", 4, "only an odd step"),
	("a read and a write in one step", ADDR + "acc = mixs0 * 1/2\nread ring[d], ring[d] = out\n", 3,
		"one access"),
	("MRT and MWT by fields", "nop\nmrt, mwt\n", 2, "one access"),
	("what a read takes, one step later", ADDR + "nop\nread ring[d]\nmems0 = read\n", 4, "two steps later"),
	("what was read, never taken", ADDR + "nop\nread ring[d]\nnop\nnop\n", 3, "no step takes it"),
	("a read the next one runs over",
		ADDR + "nop\nread ring[d]\nnop\nread ring[d]\nnop\nnop\nmems0 = read\n", 3, "no step takes it"),
	("two EFREG outputs", "acc = mixs0 * 1/2\nefreg0 = out, efreg1 = out\n", 2, "two uses of one field"),
	("two inputs", "acc = mixs0 * 1/2, yreg = mixs1\n", 1, "two uses of one field"),
	("two TEMP words read", "acc = temp[0] * 1/2 + temp[1]\n", 1, "two uses of one field"),
	("two coefficients", "acc = mixs0 * 1/2, coef=(1/4)\n", 1, "two uses of one field"),
	("two shifts", "acc = mixs0 * 1/2\ntemp[0] = out, efreg0 = out * 2\n", 2, "two uses of one field"),
	("two products", "acc = mixs0 * 1/2, acc = mixs0 * 1/4\n", 1, "two uses of one field"),
	("two fields of one name", "shift=1, shift=2\n", 1, "two uses of one field"),
	("INPUTS with none named", "xsel, ysel=1, zero\n", 1, "doesn't say which"),
	("INPUTS held after a step that names none", "nop\nacc = held * 1/2\n", 2, "holds MEMS 0"),
	("MEMS never written", "acc = mems3 * 1/2\n", 1, ".keeps mems3"),
	("SFT at step 0", "efreg0 = out\n", 1, "step 0 is after the program's last step"),
	("SFT after a step that computes nothing", "acc = mixs0 * 1/2\nnop\nefreg0 = out\n", 3, "computes nothing"),
	("acc as B after a step that computes nothing", "nop\nacc = mixs0 * 1/2 + acc\n", 2, "computes nothing"),
	("FRC never loaded", "acc = mixs0 * frc\n", 1, ".keeps frc"),
	("Y_REG never loaded", "acc = mixs0 * yreg_hi\n", 1, ".keeps yreg"),
	("ADRS never loaded", ADDR + "nop\nread ring[d] adr\nnop\nmems0 = read\n", 3, ".keeps adrs"),
	("ADRS from INPUTS with the shifter wrapping",
		"acc = mixs0 * 1/2\nadrs = mixs0, temp[0] = out wrap\n", 2, "takes its output"),
	("ADRS from the shifter not wrapping", "acc = mixs0 * 1/2\nadrs = out\n", 2, "only when the shifter"),
	("how an access goes, with none", "nop\nnofl\n", 2, "makes none"),
	("a coefficient of 1", "acc = mixs0 * 1\n", 1, "not a coefficient"),
	("a coefficient that is no number", "acc = mixs0 * (1e999 - 1e999)\n", 1, "not a coefficient"),
	("a coefficient the program hasn't", "xsel, ira=mixs0, ysel=1, zero, cra=5\n", 1, "no coefficient 5"),
	("too many coefficients", "".join(f"acc = mixs0 * {i}/128\n" for i in range(65)), 65, "more than 64"),
	("too many addresses", "".join(f".address a{i} = {i}\n" for i in range(33)) + "nop\n", 33, "more than 32"),
	("too many steps", "nop\n" * 129, 129, "more than 128 steps"),
	("a TEMP word past the last", "acc = temp[128] * 1/2\n", 1, "from 0 to 127"),
	("a MEMS past the last", "acc = mems32 * 1/2\n", 1, "there is no mems32"),
	("an EFREG past the last", "efreg16 = out\n", 1, "there is no efreg16"),
	("a ring too short", ".ring 8192\nacc = mixs0 * 1/2\nring[9000] = out\n", None, "shorter than"),
	("a ring that no RBL gives", ".ring 10000\nnop\n", 1, "8192, 16384"),
	("a word of no language", "nop\nefreg0 := out\n", 2, "expected"),
	("a field that isn't", "xyz, nop\n", 1, "no operation and no field"),
	("an error inside a macro",
		".macro m x\nnop\nacc = \\x * 1/2\n.endm\nm mems1\n", 3, ".keeps mems1"),
	("no step", "; nothing\n", None, "no step"),
]


def checks(tool, folder):
	source = folder / "bad.scsp"
	for name, text, line, message in CHECKS:
		source.write_text(text, newline="\n")
		header, _, result = assemble(tool, folder, source)
		where = "bad.scsp:" if line is None else f"bad.scsp:{line}"
		said = result.stderr.strip()
		if result.returncode != 1:
			fail(f"{name}: exit {result.returncode}, not 1: {said}")
		elif not re.search(re.escape(where) + ("" if line is None else r"(:| \(in )"), said) or message not in said:
			fail(f"{name}: said \"{said}\", not {where} ... {message}")
	print(f"{len(CHECKS)} programs that break a check refused")


# --- What the checks must let through, and the output.

def output(tool, folder):
	source = folder / "out.scsp"
	source.write_text(
		".coef a = 0.5\n"
		".address d = 8191\n"
		"n = 3\n"
		"acc = mixs[n] * a\n"
		"ring[d] = out, temp[n + 1] = out, acc = mixs0 * 0.5\n"
		"acc = temp[4] * 0.5 + acc\n"
		"read ring[d + 1] nofl next\n"		# 8193 of the ring: RBL 1
		"nop\n"
		"mems[n] = read\n"
		"acc = mems3 * -1\n"
		"efreg15 = out * 2 wrap, frc = out * 2 wrap,\n"
		"acc = mems3 * frc, adrs = mems3\n"
		"nop\n"
		"read table[100] adr\n"
		"nop\n"
		"mems4 = read\n", newline="\n")
	header, arrays, result = assemble(tool, folder, source)
	if header is None:
		fail(f"out.scsp: {result.stderr}")
		return
	m = macros(header)
	# Two coefficients: a, and 0.5 and -1 as numbers, one each however many times they are written.
	expected = {"COEFS": 3, "ADDRESSES": 3, "STEPS": 12, "RBL": 1, "SOUND_RAM": 1, "COEF_A": 0, "ADDRESS_D": 0,
		"TABLE_WORDS": 101}
	for key, value in expected.items():
		if m.get(key) != value:
			fail(f"out.scsp: P_{key} is {m.get(key)}, not {value}")
	if arrays["coef"] != [0x4000, 0x4000, 0x8000]:
		fail(f"out.scsp: coefficients {arrays['coef']}")
	if arrays["madrs"] != [8191, 8192, 100]:
		fail(f"out.scsp: addresses {arrays['madrs']}")
	for text in ('.coef = p_coef', '.madrs = p_madrs', '.steps = p_steps', '.step_count = P_STEPS',
			"extern const uint16_t p_steps[P_STEPS * 4];", "#ifndef P_SCSP_DSP_H"):
		if text not in header:
			fail(f"out.h has no '{text}'")

	if "#define P_RING_SILENCE 0x0000\n" not in header:
		fail("out.h: a read with nofl and one of the table ask for no float silence")
	source.write_text("nop\nread ring[9]\nnop\nmems0 = read\n", newline="\n")
	header, _, result = assemble(tool, folder, source)
	if header is None or "#define P_RING_SILENCE 0x6000\n" not in header:
		fail(f"a ring read as floats: not the float 0 {result.stderr}")

	# A program with no coefficient and no address: no empty array.
	source.write_text("nop\n", newline="\n")
	header, arrays, result = assemble(tool, folder, source)
	if header is None or set(arrays) != {"steps"} or ".coef = 0," not in header or ".madrs = 0," not in header:
		fail(f"a program of one empty step: {arrays} {result.stderr}")

	# Names that differ only in case would give one macro.
	source.write_text(".coef a = 0\n.coef A = 0.5\nnop\n", newline="\n")
	_, _, result = assemble(tool, folder, source)
	if result.returncode != 1 or "same C macro" not in result.stderr:
		fail(f"names that differ in case: {result.returncode} {result.stderr}")

	result = run(tool, "list", EXAMPLES / "echo.scsp")
	total = "steps 8 of 128, coefficients 2 of 64, addresses 2 of 32, ring 8192 words (RBL 0, 16384 bytes)"
	for text in ("   1  0000 0000 4000 0100", "ring[write] = out nofl", "   1  F000  -0.125000  gain",
			"   1  03E8   1000  delay", total, "sound RAM: written"):
		if text not in result.stdout:
			fail(f"list of echo.scsp has no '{text}':\n{result.stdout}")
			break
	for args in ((), ("asm",), ("bin", source)):
		if run(tool, *args).returncode != 2:
			fail(f"satscsp {args}: not a usage error")
	print("the C and the listing checked")


def main():
	if len(sys.argv) not in (2, 3):
		print(f"usage: {sys.argv[0]} <satscsp> [<reference>]")
		return 2
	tool = Path(sys.argv[1]).resolve()
	with tempfile.TemporaryDirectory() as tmp:
		folder = Path(tmp)
		if len(sys.argv) == 3:
			words_of_the_originals(tool, Path(sys.argv[2]).resolve(), folder)
		checks(tool, folder)
		output(tool, folder)
	for text in failures:
		print(f"FAIL: {text}")
	if failures:
		return 1
	print("ok: satscsp (#1240)")
	return 0


if __name__ == "__main__":
	sys.exit(main())
