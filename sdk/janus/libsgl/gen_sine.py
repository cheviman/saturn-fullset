#!/usr/bin/env python3
#	Name:         gen_sine.py
#	Description:  Writes sine_table.inc, the sine and cosine SGL's rotations use (#18, #256), from the rule
#	              spec/sgl/math.md gives ("The sine and cosine of the rotations"), and checks the 65536 pairs
#	              against the SHA-256 the spec gives for them before writing anything
#	Version:      0.1.0
#	Created:      28-11-2026
#	Modified:     28-11-2026
#	Author:       Sebastian Toyos
#
#	    py sdk/janus/libsgl/gen_sine.py           writes sine_table.inc
#	    py sdk/janus/libsgl/gen_sine.py --check   fails if sine_table.inc differs from what it would write
#
#	The rule (math.md): 32768 steps, i = angle >> 1; the sine is trunc(sin(2 pi i / 32768) x 65536) except at
#	two steps; the cosine is the sine a quarter turn on, plus one digit d per step in the last eighth. The
#	digits are read from math.md's block, never copied here. What is written is the quarter wave of the sine
#	(steps 0 to 8191; step 8192 is 1.0) and the digits packed two to a byte: sgl_sine.c rebuilds the rest
#	by the symmetries the rule keeps, and this script checks that rebuild too.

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


def rebuilt(quarter, d):
	"""The sine and cosine as sgl_sine.c rebuilds them from the quarter wave and the digits."""
	def sine(i):
		i %= STEPS
		if i in EXCEPTIONS:
			return EXCEPTIONS[i]
		half = i % (STEPS // 2)
		q = half if half <= QUARTER else STEPS // 2 - half
		v = ONE if q == QUARTER else quarter[q]
		return v if i < STEPS // 2 else -v

	def cosine(i):
		return sine(i + QUARTER) + (d[i - LAST_EIGHTH] if i >= LAST_EIGHTH else 0)

	return [sine(i) for i in range(STEPS)], [cosine(i) for i in range(STEPS)]


def sha_of(sine, cosine):
	h = hashlib.sha256()
	for angle in range(65536):
		i = angle >> 1
		h.update(struct.pack(">ii", cosine[i], sine[i]))
	return h.hexdigest()


def write_text(quarter, d):
	lines = ["/* -*- mode: c -*- */",
		"/* Written by gen_sine.py from spec/sgl/math.md (#256): edit the generator, not this file. */",
		"",
		"/* The sine of steps 0 to 8191 of 32768, 16.16, below 1.0 so 16 bits each. */",
		f"static const uint16_t _sgl_sine_quarter[{QUARTER}] = {{"]
	for k in range(0, QUARTER, 8):
		lines.append("\t" + ", ".join(f"0x{v:04X}" for v in quarter[k:k + 8]) + ",")
	lines.append("};")
	lines.append("")
	lines.append(f"/* The cosine's digit d of each step of the last eighth, two to a byte, the first in the low four bits. */")
	packed = [d[k] | (d[k + 1] << 4) for k in range(0, EIGHTH, 2)]
	lines.append(f"static const uint8_t _sgl_cosine_digits[{EIGHTH // 2}] = {{")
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
	sine, cosine = table(d)
	want = spec_sha(section)
	got = sha_of(sine, cosine)
	if got != want:
		print(f"gen_sine: the rule's SHA-256 is {got}, math.md gives {want}", file=sys.stderr)
		return 1
	quarter = [sine[i] for i in range(QUARTER)]
	if rebuilt(quarter, d) != (sine, cosine):
		print("gen_sine: the quarter wave and the digits don't rebuild the table", file=sys.stderr)
		return 1
	text = write_text(quarter, d)
	old = open(OUT, encoding="utf-8").read() if os.path.exists(OUT) else None
	if args.check:
		if old != text:
			print("gen_sine: sine_table.inc is out of date", file=sys.stderr)
			return 1
		return 0
	with open(OUT, "w", encoding="utf-8", newline="\n") as f:
		f.write(text)
	print(f"sine_table.inc written; SHA-256 {got} as math.md's")
	return 0


if __name__ == "__main__":
	sys.exit(main())
