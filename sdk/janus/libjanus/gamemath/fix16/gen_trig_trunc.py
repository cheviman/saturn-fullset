#!/usr/bin/env python3
#	Name:         gen_trig_trunc.py
#	Description:  Writes fix16_sin_trunc.inc and fix16_tan_trunc.inc, the tables of gamemath's sine and tangent of a
#	              16-bit angle (#576): the true value at every one of the 65536 angles a turn, 16.16, truncated
#	              toward zero
#	Version:      0.1.0
#	Created:      08-12-2026
#	Modified:     08-12-2026
#	Author:       Sebastian Toyos
#
#	    py sdk/janus/libjanus/gamemath/fix16/gen_trig_trunc.py           writes both tables
#	    py sdk/janus/libjanus/gamemath/fix16/gen_trig_trunc.py --check   fails if either differs from what it would write
#
#	The rule (fix16_trig.h): for the angle a, 0 to 65535, x = 2 pi a / 65536; the sine is trunc(sin(x) * 65536) and the
#	tangent trunc(tan(x) * 65536), truncated toward zero. Truncation toward zero is odd, so the tables need only the
#	first quarter: sin(a) for a from 0 to 16383 (all below 1.0, 16 bits each; a = 16384 is 1.0) and tan(a) for a from
#	0 to 16383 (32 bits each; 16384, a quarter turn, has no tangent). fix16_trig_trunc.c rebuilds the rest by
#	sin(16384 + q) = sin(16384 - q), sin(32768 + a) = -sin(a), tan(32768 - h) = -tan(h) and tan(32768 + a) = tan(a),
#	each exact for the true values and so for their truncations.
#
#	The values are worked out in integers scaled by 2^256, not in double: the step's sine and cosine by their series
#	and every angle by turning the previous one by a step (16384 turns lose far less than 2^-200). A value whose
#	scaled 16.16 lies within 2^-128 of a whole step would need more bits: the script stops there, except where the
#	value is a whole number exactly (sin 0, tan 0, tan 8192 = 1.0: by Niven's theorem the only rational tangents and
#	sines of these angles below a quarter turn).

import argparse
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
SIN_OUT = os.path.join(HERE, "fix16_sin_trunc.inc")
TAN_OUT = os.path.join(HERE, "fix16_tan_trunc.inc")

TURN = 65536
QUARTER = TURN // 4
EIGHTH = TURN // 8
ONE = 0x10000			# 1.0 in 16.16
FIX16_SHIFT = 16
BITS = 256			# the scale of the working integers
SCALE = 1 << BITS
MARGIN = SCALE >> 128		# how near a whole step a value may come before more bits are needed


def arctan_inverse(x):
	"""arctan(1 / x) scaled by SCALE, by its series."""
	total, term, n, sign = 0, SCALE // x, 1, 1
	x2 = x * x
	while term:
		total += sign * (term // n)
		term //= x2
		n += 2
		sign = -sign
	return total


def step_sin_cos():
	"""sin and cos of 2 pi / 65536, scaled by SCALE."""
	pi = 16 * arctan_inverse(5) - 4 * arctan_inverse(239)
	x = 2 * pi // TURN
	s, c, term, n = 0, 0, SCALE, 0
	while term:
		if n % 4 == 0:
			c += term
		elif n % 4 == 1:
			s += term
		elif n % 4 == 2:
			c -= term
		else:
			s -= term
		n += 1
		term = term * x // (SCALE * n)
	return s, c


def truncated(scaled, exact):
	"""trunc of a non-negative value scaled by SCALE, checked to be far enough from a whole step."""
	whole, rest = divmod(scaled, SCALE)
	if exact:
		return whole + (1 if rest > SCALE // 2 else 0)
	if rest < MARGIN or SCALE - rest < MARGIN:
		raise SystemExit("gen_trig_trunc: a value lies within 2^-128 of a whole step: more bits are needed")
	return whole


def tables():
	ss, cs = step_sin_cos()
	s, c = 0, SCALE
	sine, tangent = [], []
	for a in range(QUARTER):
		sine.append(truncated(s << FIX16_SHIFT, a == 0))
		tangent.append(truncated((s << FIX16_SHIFT) * SCALE // c, a in (0, EIGHTH)))
		s, c = (s * cs + c * ss) // SCALE, (c * cs - s * ss) // SCALE
	if sine[-1] >= ONE or tangent[EIGHTH] != ONE:
		raise SystemExit("gen_trig_trunc: the quarter's sines must stay below 1.0 and tan(8192) be 1.0")
	return sine, tangent


def sin_text(sine):
	lines = ["/* -*- mode: c -*- */",
		"/* Written by gen_trig_trunc.py (#576): edit the generator, not this file. */",
		"",
		"/* trunc(sin(2 pi a / 65536) * 65536) for a from 0 to 16383, 16.16, all below 1.0 so 16 bits each. */",
		f"static const uint16_t _fix16_sin_trunc_quarter[{QUARTER}] = {{"]
	for k in range(0, QUARTER, 8):
		lines.append("\t" + ", ".join(f"0x{v:04X}" for v in sine[k:k + 8]) + ",")
	lines.append("};")
	return "\n".join(lines) + "\n"


def tan_text(tangent):
	lines = ["/* -*- mode: c -*- */",
		"/* Written by gen_trig_trunc.py (#576): edit the generator, not this file. */",
		"",
		"/* trunc(tan(2 pi a / 65536) * 65536) for a from 0 to 16383, 16.16. */",
		f"static const uint32_t _fix16_tan_trunc_quarter[{QUARTER}] = {{"]
	for k in range(0, QUARTER, 8):
		lines.append("\t" + ", ".join(f"0x{v:08X}" for v in tangent[k:k + 8]) + ",")
	lines.append("};")
	return "\n".join(lines) + "\n"


def main():
	parser = argparse.ArgumentParser()
	parser.add_argument("--check", action="store_true")
	args = parser.parse_args()
	sine, tangent = tables()
	failed = 0
	for path, text in ((SIN_OUT, sin_text(sine)), (TAN_OUT, tan_text(tangent))):
		old = open(path, encoding="utf-8").read() if os.path.exists(path) else None
		if args.check:
			if old != text:
				print(f"gen_trig_trunc: {os.path.basename(path)} is out of date", file=sys.stderr)
				failed = 1
			continue
		with open(path, "w", encoding="utf-8", newline="\n") as f:
			f.write(text)
		print(f"{os.path.basename(path)} written")
	return failed


if __name__ == "__main__":
	sys.exit(main())
