#!/usr/bin/env python3
#	Name:         gen_tan.py
#	Description:  Writes tan_table.inc, the tangent slPerspective divides by (#506), from spec/sgl/polygon.md's rule
#	              and spec/sgl/records/slPerspective.txt, and checks the 65535 distances it gives against the SHA-256
#	              the record gives before it writes anything
#	Version:      0.2.0
#	Created:      07-12-2026
#	Modified:     08-12-2026 (0.2.0: gamemath's tangent with SGL's exceptions over it, #576)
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
#
#	The tangent itself is gamemath's (#576): slPerspective calls math3d_view_distance_fov_calc with a step of 8
#	angles, whose half's tangent is fix16_tan_trunc, the true tangent truncated toward zero, read here from
#	gamemath's fix16_tan_trunc.inc. What this script writes is SGL's exceptions over it, found by comparing the table
#	above with gamemath's, never typed: SGL's T(j) wherever it differs. It checks that gamemath's tangents with the
#	exceptions give the record's SHA-256 too before writing anything.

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
# gamemath's tangent, its first quarter (gen_trig_trunc.py, #576), and its value at the pole.
GAMEMATH_TAN = os.path.join(HERE, "..", "libjanus", "gamemath", "fix16", "fix16_tan_trunc.inc")
GAMEMATH_POLE = 0x7FFFFFFF
_GAMEMATH_QUARTER = None
# T(j) is the tangent of the half angle 4j (polygon.md).
HALF_ANGLE = 4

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


def gamemath_tan(angle):
	"""gamemath's fix16_tan_trunc at the angle, from its fix16_tan_trunc.inc (gen_trig_trunc.py), rebuilt as
	fix16_tan_trunc.c does: its pole, a quarter turn, is FIX16_TAN_TRUNC_POLE."""
	global _GAMEMATH_QUARTER
	if _GAMEMATH_QUARTER is None:
		with open(GAMEMATH_TAN, encoding="utf-8") as f:
			text = f.read()
		_GAMEMATH_QUARTER = [int(v, 16) for v in re.findall(r"0x([0-9A-F]{8})\b", text.split("{", 1)[1])]
		if len(_GAMEMATH_QUARTER) != ANGLES // 4:
			raise SystemExit(f"gen_tan: {len(_GAMEMATH_QUARTER)} values in fix16_tan_trunc.inc, not {ANGLES // 4}")
	h = angle % (ANGLES // 2)
	if h < ANGLES // 4:
		return _GAMEMATH_QUARTER[h]
	if h == ANGLES // 4:
		return GAMEMATH_POLE
	return -_GAMEMATH_QUARTER[ANGLES // 2 - h]


def ours():
	"""T(j) as gamemath gives it: math3d_view_distance_fov_calc with a step of 8 angles takes fix16_tan_trunc of the
	half of the angle 8j, 4j."""
	return [gamemath_tan(HALF_ANGLE * j) for j in range(STEPS + 1)]


def exceptions(table, mine):
	"""SGL's T(j) where it differs from gamemath's, from the first such j to the last, 0 where it doesn't."""
	differ = [j for j in range(STEPS + 1) if table[j] != mine[j]]
	first, last = differ[0], differ[-1]
	if any(table[j] == 0 for j in differ):
		raise SystemExit("gen_tan: an exception of SGL's is 0, which marks gamemath's value")
	return first, [table[j] if table[j] != mine[j] else 0 for j in range(first, last + 1)], len(differ)


def rebuilt(mine, first, values):
	"""T(j) as perspective.c gives it: SGL's exception where there is one, gamemath's elsewhere."""
	result = list(mine)
	for k, v in enumerate(values):
		if v != 0:
			result[first + k] = v
	return result


def write_text(first, values, count):
	lines = ["/* -*- mode: c -*- */",
		"/* Written by gen_tan.py from spec/sgl/polygon.md and records/slPerspective.txt (#506, #576): edit the",
		" * generator, not this file. */",
		"",
		"/* SGL exception: SGL's tangent T(j) of the half angle 4j where it isn't gamemath's fix16_tan_trunc, the true",
		f" * tangent truncated toward zero: {count} of the {STEPS + 1} T(j), all above j = {RULE_LAST} (45 degrees), "
		"where the record's",
		" * values are wrong. One value for each j from the first that differs to the last; 0 where gamemath's is",
		" * SGL's (no exception is 0). */",
		"",
		f"#define SGL_TAN_EXCEPTION_FIRST\t{first}",
		f"#define SGL_TAN_EXCEPTION_COUNT\t{len(values)}",
		"",
		"static const FIXED _sgl_tan_exception[SGL_TAN_EXCEPTION_COUNT] = {"]
	for k in range(0, len(values), 8):
		lines.append("\t" + ", ".join(f"(FIXED)0x{v & 0xFFFFFFFF:08X}" for v in values[k:k + 8]) + ",")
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
	mine = ours()
	first, values, count = exceptions(table, mine)
	if sha_of(rebuilt(mine, first, values)) != want:
		print("gen_tan: gamemath's tangents with SGL's exceptions don't give the record's distances", file=sys.stderr)
		return 1
	text = write_text(first, values, count)
	old = open(OUT, encoding="utf-8").read() if os.path.exists(OUT) else None
	if args.check:
		if old != text:
			print("gen_tan: tan_table.inc is out of date", file=sys.stderr)
			return 1
		return 0
	with open(OUT, "w", encoding="utf-8", newline="\n") as f:
		f.write(text)
	print(f"tan_table.inc written: {count} exceptions; gamemath's tangents with them give the record's SHA-256 {got}")
	return 0


if __name__ == "__main__":
	sys.exit(main())
