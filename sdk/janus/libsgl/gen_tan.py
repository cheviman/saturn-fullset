#!/usr/bin/env python3
#	Name:         gen_tan.py
#	Description:  Writes tan_table.inc, the tangent slPerspective divides by (#506), from spec/sgl/polygon.md's rule
#	              and spec/sgl/records/slPerspective.txt, and checks the 65535 distances it gives against the SHA-256
#	              the record gives before it writes anything
#	Version:      0.1.0
#	Created:      07-12-2026
#	Modified:     07-12-2026
#	Author:       Sebastian Toyos
#
#	    py sdk/janus/libsgl/gen_tan.py           writes tan_table.inc
#	    py sdk/janus/libsgl/gen_tan.py --check   fails if tan_table.inc differs from what it would write
#
#	The rule (polygon.md, slPerspective, #386): slPerspective(a) takes j = (a + 4) >> 3, the half angle 4j in steps
#	of 8, and T(j), in 16.16, the tangent SGL's slTan gives for 4j. For j up to 2048 (45 degrees) T is the true
#	tangent of pi j / 8192 times 65536, rounded down; from 2049 to 8192 no rule was found, so T is the record's, read
#	from slPerspective.txt here and never copied by hand. MsScreenDist is then (W << 32) / |T| rounded down, or
#	7FFFFFFFH when that is larger or T is 0. The record gives the SHA-256 of the 65535 distances with W 160 (a from
#	0001H to FFFFH, TV_320x224, each a big-endian 32-bit word): the table is written only when it gives that hash.
#
#	The true tangent is worked out in decimal to 60 digits, not in double: tan(pi / 4) is 0.9999999999999999 in
#	double, which rounds j = 2048 down to 0000FFFF where the record and the rule give 00010000.

import argparse
import decimal
import hashlib
import os
import re
import struct
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.normpath(os.path.join(HERE, "..", "..", ".."))
RECORD = os.path.join(ROOT, "spec", "sgl", "records", "slPerspective.txt")
OUT = os.path.join(HERE, "tan_table.inc")

# polygon.md: the half angle in steps of 8, so j from 0 to 65535 + 4 >> 3.
STEPS = 8192
RULE_LAST = 2048		# up to 45 degrees, the true tangent
ONE = 0x10000
WIDTH_HALF = 160		# the record's hash is TV_320x224's (polygon.md, slPerspective)
DIST_MAX = 0x7FFFFFFF
ANGLES = 0x10000
DIGITS = 60
# Only tan(0) and tan(pi / 4) are whole numbers of steps here (Niven's theorem: the tangent of a rational multiple
# of pi is rational only at 0 and +-1): any other j this close to a whole step would need more digits.
NEAR = decimal.Decimal(10) ** -(DIGITS // 2)


def pi():
	"""pi to the context's precision (Machin's formula)."""
	def arctan_inverse(x):
		x = decimal.Decimal(x)
		total, term, n, sign = decimal.Decimal(0), 1 / x, 1, 1
		x2 = x * x
		while term != 0:
			total += sign * term / n
			term /= x2
			n += 2
			sign = -sign
		return total
	return 16 * arctan_inverse(5) - 4 * arctan_inverse(239)


def sin_cos(x):
	s, c, term, n = decimal.Decimal(0), decimal.Decimal(0), decimal.Decimal(1), 0
	while True:
		if n % 4 == 0:
			c += term
		elif n % 4 == 1:
			s += term
		elif n % 4 == 2:
			c -= term
		else:
			s -= term
		n += 1
		term = term * x / n
		if abs(term) < decimal.Decimal(10) ** -(DIGITS + 5):
			return s, c


def rule_part():
	"""T(j) for j from 0 to 2048: the true tangent of pi j / 8192 times 65536, rounded down."""
	decimal.getcontext().prec = DIGITS + 10
	p = pi()
	values = []
	for j in range(RULE_LAST + 1):
		s, c = sin_cos(p * j / STEPS)
		v = s / c * ONE
		whole = int(v.to_integral_value(rounding=decimal.ROUND_HALF_EVEN))
		if abs(v - whole) < NEAR:
			if j not in (0, RULE_LAST):
				raise SystemExit(f"gen_tan: j = {j} is within 1e-{DIGITS // 2} of a whole step: more digits are needed")
			values.append(whole)
		else:
			values.append(int(v.to_integral_value(rounding=decimal.ROUND_FLOOR)))
	return values


def record():
	"""The record's T(j) for j from 2049 to 8192, and the SHA-256 it gives."""
	with open(RECORD, encoding="utf-8") as f:
		text = f.read()
	sha = re.search(r"^# SHA-256 of the 65535 MsScreenDist values[^\n]*\n# ([0-9a-f]{64})$", text, re.M)
	if not sha:
		raise SystemExit("gen_tan: slPerspective.txt gives no SHA-256 of the 65535 distances")
	values = {}
	for number, line in enumerate(text.split("\n"), 1):
		if not line or line.startswith("#"):
			continue
		m = re.fullmatch(r"(\d+):((?: [0-9A-F]{8})+)", line)
		if not m:
			raise SystemExit(f"gen_tan: slPerspective.txt:{number} can't be read: {line[:60]}")
		first = int(m.group(1))
		for k, word in enumerate(m.group(2).split()):
			v = int(word, 16)
			if first + k in values:
				raise SystemExit(f"gen_tan: slPerspective.txt:{number} gives j = {first + k} again")
			values[first + k] = v - (1 << 32) if v & 0x80000000 else v
	want = list(range(RULE_LAST + 1, STEPS + 1))
	if sorted(values) != want:
		raise SystemExit(f"gen_tan: slPerspective.txt gives {len(values)} values, not j = {RULE_LAST + 1} to {STEPS}")
	return [values[j] for j in want], sha.group(1)


def distance(t, half_width):
	"""MsScreenDist for the tangent t (polygon.md): (W << 32) / |T| rounded down, or 7FFFFFFFH."""
	if t == 0:
		return DIST_MAX
	return min((half_width << 32) // abs(t), DIST_MAX)


def sha_of(table):
	h = hashlib.sha256()
	for a in range(1, ANGLES):
		h.update(struct.pack(">I", distance(table[(a + 4) >> 3], WIDTH_HALF)))
	return h.hexdigest()


def write_text(table):
	lines = ["/* -*- mode: c -*- */",
		"/* Written by gen_tan.py from spec/sgl/polygon.md and records/slPerspective.txt (#506): edit the generator, not",
		" * this file. */",
		"",
		"/* T(j), the tangent of the half angle 4j that slPerspective divides by, 16.16, for j from 0 to 8192: the true",
		" * tangent rounded down up to 2048, the record's from 2049. */",
		f"static const FIXED _sgl_tan_table[{STEPS + 1}] = {{"]
	for k in range(0, STEPS + 1, 8):
		lines.append("\t" + ", ".join(f"(FIXED)0x{v & 0xFFFFFFFF:08X}" for v in table[k:k + 8]) + ",")
	lines.append("};")
	return "\n".join(lines) + "\n"


def main():
	parser = argparse.ArgumentParser()
	parser.add_argument("--check", action="store_true")
	args = parser.parse_args()
	upper, want = record()
	table = rule_part() + upper
	got = sha_of(table)
	if got != want:
		print(f"gen_tan: the 65535 distances' SHA-256 is {got}, slPerspective.txt gives {want}", file=sys.stderr)
		return 1
	text = write_text(table)
	old = open(OUT, encoding="utf-8").read() if os.path.exists(OUT) else None
	if args.check:
		if old != text:
			print("gen_tan: tan_table.inc is out of date", file=sys.stderr)
			return 1
		return 0
	with open(OUT, "w", encoding="utf-8", newline="\n") as f:
		f.write(text)
	print(f"tan_table.inc written; SHA-256 {got} as slPerspective.txt's")
	return 0


if __name__ == "__main__":
	sys.exit(main())
