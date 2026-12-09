#!/usr/bin/env python3
#	Name:         gen_sine.py
#	Description:  Writes sine_table.inc, the sine and cosine SGL's rotations use (#18, #256), from the rule
#	              spec/sgl/math.md gives ("The sine and cosine of the rotations"), and checks the 65536 pairs
#	              against the SHA-256 the spec gives for them before writing anything
#	Version:      0.2.0
#	Created:      28-11-2026
#	Modified:     08-12-2026 (0.2.0: gamemath's sine with SGL's exceptions over it, #576)
#	Author:       Sebastian Toyos
#
#	    py sdk/janus/libsgl/gen_sine.py           writes sine_table.inc
#	    py sdk/janus/libsgl/gen_sine.py --check   fails if sine_table.inc differs from what it would write
#
#	The rule (math.md): 32768 steps, i = angle >> 1; the sine is trunc(sin(2 pi i / 32768) x 65536) except at
#	two steps; the cosine is the sine a quarter turn on, plus one digit d per step in the last eighth. The
#	digits are read from math.md's block, never copied here.
#
#	The values themselves are gamemath's (#576): fix16_sincos_trunc_step with a step of 2 angles, the true sine and
#	cosine truncated toward zero, which this script reads from gamemath's fix16_sin_trunc.inc. What it writes is
#	SGL's exceptions over them, found by comparing math.md's table with gamemath's, never typed: the steps where
#	SGL's sine or cosine differs and SGL's value there, and in the cosine's last eighth what SGL adds. It checks that
#	gamemath's values with the exceptions rebuild math.md's whole table (its SHA-256) before writing anything.

import argparse
import hashlib
import math
import os
import re
import struct
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.normpath(os.path.join(HERE, "..", "..", ".."))
SPEC = os.path.join(ROOT, "spec", "sgl", "math.md")
OUT = os.path.join(HERE, "sine_table.inc")
# gamemath's quarter wave, 65536 steps a turn (gen_trig_trunc.py, #576).
GAMEMATH_SIN = os.path.join(HERE, "..", "libjanus", "gamemath", "fix16", "fix16_sin_trunc.inc")
GAMEMATH_QUARTER = 16384
# An addition of the last eighth: four bits, two to a byte.
DIGIT_BITS = 4
DIGIT_MASK = 0x0F

STEPS = 32768
QUARTER = STEPS // 4
EIGHTH = STEPS // 8
LAST_EIGHTH = STEPS - EIGHTH
ONE = 0x10000
# math.md's two steps where the sine is not the rule's, and the value there.
EXCEPTIONS = {0x3000: 0x0000B503, 0x7000: -0x0000B503}
SECTION = "## The sine and cosine of the rotations"


def spec_text():
	with open(SPEC, encoding="utf-8") as f:
		text = f.read()
	start = text.index(SECTION)
	end = text.index("\n## ", start + 1)
	return text[start:end]


def digits(section):
	block = re.search(r"```\n([0-9\n]+)```", section).group(1)
	d = [int(c) for c in block if c.isdigit()]
	if len(d) != EIGHTH:
		raise SystemExit(f"gen_sine: {len(d)} digits in math.md's block, the last eighth has {EIGHTH}")
	return d


def spec_sha(section):
	return re.search(r"SHA-256 of the 65536 pairs[^:]*: ([0-9a-f]{64})", section).group(1)


def sine_rule(i):
	if i in EXCEPTIONS:
		return EXCEPTIONS[i]
	return math.trunc(math.sin(2 * math.pi * i / STEPS) * ONE)


def table(d):
	sine = [sine_rule(i) for i in range(STEPS)]
	cosine = [sine[(i + QUARTER) % STEPS] + (d[i - LAST_EIGHTH] if i >= LAST_EIGHTH else 0) for i in range(STEPS)]
	return sine, cosine


def gamemath_quarter():
	"""gamemath's sine for the angles 0 to 16383 of 65536, from its fix16_sin_trunc.inc (gen_trig_trunc.py)."""
	with open(GAMEMATH_SIN, encoding="utf-8") as f:
		text = f.read()
	values = [int(v, 16) for v in re.findall(r"0x([0-9A-F]{4})\b", text.split("{", 1)[1])]
	if len(values) != GAMEMATH_QUARTER:
		raise SystemExit(f"gen_sine: {len(values)} values in fix16_sin_trunc.inc, its quarter has {GAMEMATH_QUARTER}")
	return values


def gamemath_sine(quarter, angle):
	"""gamemath's fix16_sin_trunc at the angle, rebuilt from its quarter wave as fix16_trig_trunc.c does."""
	angle %= 65536
	q, part = angle % GAMEMATH_QUARTER, angle // GAMEMATH_QUARTER
	if part % 2 == 0:
		v = quarter[q]
	else:
		v = ONE if q == 0 else quarter[GAMEMATH_QUARTER - q]
	return -v if part >= 2 else v


def ours(quarter):
	"""gamemath's fix16_sincos_trunc_step with a step of 2 angles, for SGL's 32768 steps: (sine, cosine) of 2i."""
	sine = [gamemath_sine(quarter, 2 * i) for i in range(STEPS)]
	cosine = [gamemath_sine(quarter, 2 * i + GAMEMATH_QUARTER) for i in range(STEPS)]
	return sine, cosine


def exceptions(sgl, mine):
	"""SGL's exceptions over gamemath's values: the sine's steps and values where they differ; the cosine's outside
	the last eighth the same way, and in the last eighth what SGL adds to gamemath's, which must be 0 to 15."""
	sine_list = [(i, sgl[0][i]) for i in range(STEPS) if sgl[0][i] != mine[0][i]]
	cosine_list = [(i, sgl[1][i]) for i in range(LAST_EIGHTH) if sgl[1][i] != mine[1][i]]
	add = [sgl[1][i] - mine[1][i] for i in range(LAST_EIGHTH, STEPS)]
	if any(a < 0 or a > DIGIT_MASK for a in add):
		raise SystemExit("gen_sine: an addition in the cosine's last eighth is outside 0 to 15")
	return sine_list, cosine_list, add


def rebuilt(mine, sine_list, cosine_list, add):
	"""The sine and cosine as math.c rebuilds them: gamemath's, SGL's exceptions over them."""
	sine, cosine = list(mine[0]), list(mine[1])
	for i, v in sine_list:
		sine[i] = v
	for i, v in cosine_list:
		cosine[i] = v
	for k, a in enumerate(add):
		cosine[LAST_EIGHTH + k] += a
	return sine, cosine


def sha_of(sine, cosine):
	h = hashlib.sha256()
	for angle in range(65536):
		i = angle >> 1
		h.update(struct.pack(">ii", cosine[i], sine[i]))
	return h.hexdigest()


def write_text(sine_list, cosine_list, add):
	added = sum(1 for a in add if a)
	cosine_count = len(cosine_list) + added
	lines = ["/* -*- mode: c -*- */",
		"/* Written by gen_sine.py from spec/sgl/math.md (#256, #576): edit the generator, not this file. */",
		"",
		"/* SGL exception: SGL's sine and cosine over gamemath's (fix16_sincos_trunc_step, 32768 steps a turn), where",
		f" * SGL's are wrong. The sine differs at {len(sine_list)} of the 32768 steps, the cosine at {cosine_count}: "
		f"{len(cosine_list)} outside the last",
		f" * eighth and {added} of its {EIGHTH} steps, where SGL's cosine is gamemath's plus 1 to 9. */",
		"",
		f"#define SGL_SINE_EXCEPTION_COUNT\t{len(sine_list)}",
		f"#define SGL_COSINE_EXCEPTION_COUNT\t{len(cosine_list)}",
		"",
		"/* The steps (angle >> 1) where SGL's sine is not gamemath's, and SGL's value there. */",
		"static const uint16_t _sgl_sine_exception_step[SGL_SINE_EXCEPTION_COUNT] = { "
		+ ", ".join(f"0x{i:04X}" for i, _v in sine_list) + " };",
		"static const FIXED _sgl_sine_exception_value[SGL_SINE_EXCEPTION_COUNT] = { "
		+ ", ".join(f"(FIXED)0x{v & 0xFFFFFFFF:08X}" for _i, v in sine_list) + " };",
		"",
		"/* The steps before the last eighth where SGL's cosine is not gamemath's, and SGL's value there. */",
		"static const uint16_t _sgl_cosine_exception_step[SGL_COSINE_EXCEPTION_COUNT] = { "
		+ ", ".join(f"0x{i:04X}" for i, _v in cosine_list) + " };",
		"static const FIXED _sgl_cosine_exception_value[SGL_COSINE_EXCEPTION_COUNT] = { "
		+ ", ".join(f"(FIXED)0x{v & 0xFFFFFFFF:08X}" for _i, v in cosine_list) + " };",
		"",
		"/* What SGL's cosine adds to gamemath's at each step of the last eighth, two to a byte, the first in the low",
		" * four bits. */"]
	packed = [add[k] | (add[k + 1] << DIGIT_BITS) for k in range(0, EIGHTH, 2)]
	lines.append(f"static const uint8_t _sgl_cosine_last_eighth_add[{EIGHTH // 2}] = {{")
	for k in range(0, len(packed), 16):
		lines.append("\t" + ", ".join(f"0x{v:02X}" for v in packed[k:k + 16]) + ",")
	lines.append("};")
	return "\n".join(lines) + "\n"


def main():
	parser = argparse.ArgumentParser()
	parser.add_argument("--check", action="store_true")
	args = parser.parse_args()
	section = spec_text()
	d = digits(section)
	sgl = table(d)
	want = spec_sha(section)
	got = sha_of(*sgl)
	if got != want:
		print(f"gen_sine: the rule's SHA-256 is {got}, math.md gives {want}", file=sys.stderr)
		return 1
	mine = ours(gamemath_quarter())
	sine_list, cosine_list, add = exceptions(sgl, mine)
	if sha_of(*rebuilt(mine, sine_list, cosine_list, add)) != want:
		print("gen_sine: gamemath's values with SGL's exceptions don't rebuild math.md's table", file=sys.stderr)
		return 1
	text = write_text(sine_list, cosine_list, add)
	old = open(OUT, encoding="utf-8").read() if os.path.exists(OUT) else None
	if args.check:
		if old != text:
			print("gen_sine: sine_table.inc is out of date", file=sys.stderr)
			return 1
		return 0
	with open(OUT, "w", encoding="utf-8", newline="\n") as f:
		f.write(text)
	print(f"sine_table.inc written; gamemath's values with SGL's exceptions give math.md's SHA-256 {got}")
	return 0


if __name__ == "__main__":
	sys.exit(main())
