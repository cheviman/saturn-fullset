#!/usr/bin/env python3
#	Name:         gen_vec_newton.py
#	Description:  Writes fix16_vec_newton.inc, the table of first guesses of gamemath's fast unit vector (#588): for
#	              each top-bits index of the scaled vector's squared length, a guess of 2^42 / sqrt(squared length)
#	              that two Newton steps refine; and holds the steps' arithmetic, which sdk/tests/fix16_vec_newton.py
#	              checks the SH-2 against
#	Version:      0.1.0
#	Created:      08-12-2026
#	Modified:     08-12-2026
#	Author:       Sebastian Toyos
#
#	    py sdk/janus/libjanus/gamemath/fix16/gen_vec_newton.py           writes the table
#	    py sdk/janus/libjanus/gamemath/fix16/gen_vec_newton.py --check   fails if it differs from what it would write
#
#	The rule (fix16_vec-internal.h): the scaled vector's squared length S (a raw fix16, its largest component in
#	[16.0, 32.0) since #136) is in [2^24, 3 * 2^26) for a 3-vector, [2^24, 2^27) for a 2-vector. Its index is
#	S >> 21, 8 to 95, so entry k (k = index - 8) covers S in [lo, hi) = [index * 2^21, (index + 1) * 2^21). The entry is
#	2^43 / (sqrt(lo) + sqrt(hi)) rounded to the nearest whole number: the guess y0 of y = 2^42 / sqrt(S) whose relative
#	error is the same at both ends of its range, +e at lo and -e at hi, so the largest after the Newton steps, which
#	square it (each step leaves about 3/2 e^2, low), is the least a constant guess can leave.
#
#	The values are worked out in integers: sqrt(lo) and sqrt(hi) as the integer roots of lo and hi times 2^(2 * BITS),
#	so the sum is short by under 2 / 2^BITS. A quotient within 2^-32 of a half would need more bits: the script stops
#	there (none is).

import argparse
import math
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(HERE, "fix16_vec_newton.inc")

# fix16_vec-internal.h's FIX16_VEC_NEWTON_* macros, the same numbers.
INDEX_SHIFT = 21		# the index is S >> 21: S in units of 32.0
INDEX_FIRST = 8			# 2^24 >> 21: the least S, a component of 16.0 alone
INDEX_END = 96			# 3 * 2^26 >> 21: past the largest S of a 3-vector
GUESS_SHIFT = 42		# y = 2^42 / sqrt(S)
STEP_SHIFT = 3			# s = S << 3, so h = s * a / 2^32 is 1.0 at 2^23
ONE = 1 << 23			# h's 1.0
DELTA_SHIFT = 8			# (1 - h) * 2^23 << 8 = (1 - h) / 2 * 2^32
RECIPROCAL_SHIFT = 2		# 2^40 / sqrt(S) = y >> 2, fix16_vec-internal.h's reciprocal
STEPS = 2

COUNT = INDEX_END - INDEX_FIRST
BITS = 96			# the working roots' fraction bits
WORD = 1 << 32


def table():
	"""The COUNT guesses, entry k for index INDEX_FIRST + k."""
	entries = []
	for index in range(INDEX_FIRST, INDEX_END):
		lo = index << INDEX_SHIFT
		hi = (index + 1) << INDEX_SHIFT
		# sqrt(lo) + sqrt(hi), times 2^BITS: each root is short by under 1, so the sum by under 2.
		root_sum = math.isqrt(lo << (2 * BITS)) + math.isqrt(hi << (2 * BITS))
		numerator = 1 << (GUESS_SHIFT + 1 + BITS)
		# Nearest: floor(n / d + 1/2). The true quotient is n / (root_sum + f), f in [0, 2): within that of a half,
		# the rounding could go either way.
		guess, remainder = divmod(2 * numerator + root_sum, 2 * root_sum)
		near_half = abs(remainder - root_sum) * WORD < 2 * root_sum
		if near_half:
			raise SystemExit(f"index {index}: the guess is within 2^-32 of a half, more bits are needed")
		if not 0 < guess < (1 << 31):
			raise SystemExit(f"index {index}: the guess {guess:#x} does not fit 31 bits")
		entries.append(guess)
	return entries


def mach(a, b):
	"""dmuls.l's MACH: the 64-bit product's high word, the product floored by 2^32 (both fit 32 signed bits)."""
	assert -(1 << 31) <= a < (1 << 31) and -(1 << 31) <= b < (1 << 31), (a, b)
	return (a * b) >> 32


def step(y, s):
	"""One Newton step on y ~ 2^42 / sqrt(S), as fix16_vec-internal.h's __fix16_vec_newton_step."""
	a = mach(y, y)
	b = mach(s, a)
	delta = ((ONE - b) << DELTA_SHIFT) & 0xFFFFFFFF
	delta -= WORD if delta & 0x80000000 else 0
	assert (ONE - b) << DELTA_SHIFT == delta, "the step's delta does not fit 32 bits"
	return y + mach(y, delta)


def reciprocal(sqr_length, entries, steps=STEPS, index_xor=0):
	"""2^40 / sqrt(S) as the SH-2 works it out: the table's guess and `steps` Newton steps. index_xor reads another
	entry (the test's control: 1 reads the neighbour)."""
	index = (sqr_length >> INDEX_SHIFT) ^ index_xor
	y = entries[index - INDEX_FIRST]
	s = sqr_length << STEP_SHIFT
	for _ in range(steps):
		y = step(y, s)
	return y >> RECIPROCAL_SHIFT


def write(entries):
	lines = ["/* -*- mode: c -*- */",
		"/* Written by gen_vec_newton.py (#588): edit the generator, not this file. */",
		"",
		f"/* 2^43 / (sqrt(lo) + sqrt(hi)) to the nearest, lo and hi the ends of the squared lengths S with S >> {INDEX_SHIFT}",
		f" * = index, for index {INDEX_FIRST} to {INDEX_END - 1}: the first guess of 2^42 / sqrt(S). */",
		f"const int32_t __fix16_vec_newton_table[{COUNT}] = {{"]
	for i in range(0, COUNT, 8):
		lines.append("\t" + ", ".join(f"0x{e:08X}" for e in entries[i:i + 8]) + ",")
	lines.append("};")
	return "\n".join(lines) + "\n"


def main():
	parser = argparse.ArgumentParser(description="Writes gamemath's fast unit vector table (#588).")
	parser.add_argument("--check", action="store_true", help="fail if the table differs from what it would write")
	args = parser.parse_args()

	text = write(table())
	if args.check:
		try:
			with open(OUT, encoding="utf-8", newline="") as f:
				current = f.read()
		except OSError as e:
			print(f"gen_vec_newton.py: {e}")
			return 1
		if current != text:
			print(f"gen_vec_newton.py: {OUT} differs from what the rule writes")
			return 1
		print(f"ok: {os.path.basename(OUT)} is the rule's ({COUNT} entries)")
		return 0
	with open(OUT, "w", encoding="utf-8", newline="\n") as f:
		f.write(text)
	print(f"wrote {OUT} ({COUNT} entries)")
	return 0


if __name__ == "__main__":
	sys.exit(main())
