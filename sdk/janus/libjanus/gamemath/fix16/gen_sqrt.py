#!/usr/bin/env python3
#	Name:         gen_sqrt.py
#	Description:  Writes fix16_sqrt.inc, the table of first guesses of gamemath's square root (#927): for each top byte
#	              of a value scaled into [2^30, 2^32), a guess of 1 / sqrt(value) that one Newton step refines
#	Version:      0.1.0
#	Created:      21-12-2026
#	Modified:     21-12-2026
#	Author:       Sebastian Toyos
#
#	    py sdk/janus/libjanus/gamemath/fix16/gen_sqrt.py           writes the table
#	    py sdk/janus/libjanus/gamemath/fix16/gen_sqrt.py --check   fails if it differs from what it would write
#
#	The rule (fix16_sqrt-internal.h): the scaled value V is in [2^30, 2^32) and its top byte, V >> 24, is 64 to 255, so
#	entry k (k = top byte - 64) covers V in [lo, hi) = [byte * 2^24, (byte + 1) * 2^24). The entry is
#	2^31 / (sqrt(lo) + sqrt(hi)) rounded to the nearest whole number: the guess of 2^30 / sqrt(V) whose relative error is
#	the same at both ends of its range, +e at lo and -e at hi, so the largest after the Newton step, which leaves about
#	3/2 e^2, low, is the least a constant guess can leave. Every entry is in (2^14, 2^15), a positive 16-bit word that
#	mov.w reads with nothing to clear after it.
#
#	The values are worked out in integers: sqrt(lo) and sqrt(hi) as the integer roots of lo and hi times 2^(2 * BITS),
#	so the sum is short by under 2 / 2^BITS. A quotient within 2^-32 of a half would need more bits: the script stops
#	there (none is).

import argparse
import math
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(HERE, "fix16_sqrt.inc")

# fix16_sqrt-internal.h's FIX16_SQRT_TABLE_* macros, the same numbers.
INDEX_SHIFT = 24		# the index is V >> 24, the scaled value's top byte
INDEX_FIRST = 64		# 2^30 >> 24
INDEX_END = 256			# 2^32 >> 24
GUESS_SHIFT = 30		# the guess of 2^30 / sqrt(V)

COUNT = INDEX_END - INDEX_FIRST
BITS = 96			# the working roots' fraction bits
WORD = 1 << 32
ENTRY_LIMIT = 1 << 15		# a positive signed 16-bit word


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
		if not 0 < guess < ENTRY_LIMIT:
			raise SystemExit(f"index {index}: the guess {guess:#x} does not fit a signed 16-bit word")
		entries.append(guess)
	return entries


def write(entries):
	lines = ["/* -*- mode: c -*- */",
		"/* Written by gen_sqrt.py (#927): edit the generator, not this file. */",
		"",
		f"/* 2^31 / (sqrt(lo) + sqrt(hi)) to the nearest, lo and hi the ends of the scaled values V with V >> {INDEX_SHIFT}",
		f" * = index, for index {INDEX_FIRST} to {INDEX_END - 1}: the first guess of 2^30 / sqrt(V). */",
		f"const int16_t __fix16_sqrt_table[{COUNT}] = {{"]
	for i in range(0, COUNT, 12):
		lines.append("\t" + ", ".join(f"0x{e:04X}" for e in entries[i:i + 12]) + ",")
	lines.append("};")
	return "\n".join(lines) + "\n"


def main():
	parser = argparse.ArgumentParser(description="Writes gamemath's square root table (#927).")
	parser.add_argument("--check", action="store_true", help="fail if the table differs from what it would write")
	args = parser.parse_args()

	text = write(table())
	if args.check:
		try:
			with open(OUT, encoding="utf-8", newline="") as f:
				current = f.read()
		except OSError as e:
			print(f"gen_sqrt.py: {e}")
			return 1
		if current != text:
			print(f"gen_sqrt.py: {OUT} differs from what the rule writes")
			return 1
		print(f"ok: {os.path.basename(OUT)} is the rule's ({COUNT} entries)")
		return 0
	with open(OUT, "w", encoding="utf-8", newline="\n") as f:
		f.write(text)
	print(f"wrote {OUT} ({COUNT} entries)")
	return 0


if __name__ == "__main__":
	sys.exit(main())
