#!/usr/bin/env python3
"""
Name:         sgl_trig_count.py
Description:  How many of SGL's sine, cosine and tangent entries gamemath's 16-bit rule gives (#576): math.md's
              table of 32768 steps against fix16_sincos_trunc_step with a step of 2 angles, and
              records/slPerspective.txt's T(j) against fix16_tan_trunc at the angle 4j; prints the counts and the
              entries that differ
Version:      0.1.0
Created:      08-12-2026
Modified:     08-12-2026
Author:       Sebastian Toyos

SGL's values are read the way libsgl's generators read them (libsgl/gen_sine.py from spec/sgl/math.md,
libsgl/gen_tan.py from spec/sgl/records/slPerspective.txt, each checked there against the SHA-256 its source
gives); gamemath's from its own tables, fix16_sin_trunc.inc and fix16_tan_trunc.inc (gen_trig_trunc.py), rebuilt
as fix16_trig_trunc.c and fix16_tan_trunc.c rebuild them. Nothing here decides anything: the entries that differ
are what #576 hands to Sebas (sdk/janus/libsgl keeps its tables until then).

    py sdk/tests/sgl_trig_count.py [--list]
"""

import argparse
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.normpath(os.path.join(HERE, "..", ".."))
LIBSGL = os.path.join(ROOT, "sdk", "janus", "libsgl")
FIX16 = os.path.join(ROOT, "sdk", "janus", "libjanus", "gamemath", "fix16")

TURN = 65536
QUARTER = TURN // 4
HALF = TURN // 2
ONE = 0x10000
POLE = 0x7FFFFFFF
SGL_STEPS = 32768		# math.md: the angle's lowest bit unused
SGL_STEP_SHIFT = 1
SGL_TAN_STEPS = 8192		# polygon.md: T(j) is the tangent of the angle 4j, j from 0 to 8192
SGL_TAN_ANGLE = 4


def inc_values(name, digits):
	with open(os.path.join(FIX16, name), encoding="utf-8") as f:
		text = f.read()
	return [int(v, 16) for v in re.findall(r"0x([0-9A-F]{%d})\b" % digits, text.split("{", 1)[1])]


def gamemath_sin(quarter, a):
	a %= TURN
	q, part = a % QUARTER, a // QUARTER
	if part % 2 == 0:
		v = quarter[q]
	else:
		v = ONE if q == 0 else quarter[QUARTER - q]
	return -v if part >= 2 else v


def gamemath_tan(quarter, a):
	h = a % HALF
	if h < QUARTER:
		v = quarter[h]
	elif h == QUARTER:
		return POLE
	else:
		v = -quarter[HALF - h]
	return v - (1 << 32) if v & 0x80000000 else v


def main():
	parser = argparse.ArgumentParser()
	parser.add_argument("--list", action="store_true", help="print every entry that differs")
	args = parser.parse_args()

	sys.path.insert(0, LIBSGL)
	import gen_sine
	import gen_tan

	section = gen_sine.spec_text()
	digits = gen_sine.digits(section)
	sine, cosine = gen_sine.table(digits)
	if gen_sine.sha_of(sine, cosine) != gen_sine.spec_sha(section):
		print("FAIL math.md's table doesn't give its SHA-256")
		return 1
	upper, sha = gen_tan.record()
	tangent = gen_tan.rule_part() + upper
	if gen_tan.sha_of(tangent) != sha:
		print("FAIL slPerspective.txt's table doesn't give its SHA-256")
		return 1

	sin_q = inc_values("fix16_sin_trunc.inc", 4)
	tan_q = inc_values("fix16_tan_trunc.inc", 8)

	sine_diff = [i for i in range(SGL_STEPS) if sine[i] != gamemath_sin(sin_q, i << SGL_STEP_SHIFT)]
	cosine_diff = [i for i in range(SGL_STEPS) if cosine[i] != gamemath_sin(sin_q, (i << SGL_STEP_SHIFT) + QUARTER)]
	tan_diff = [j for j in range(SGL_TAN_STEPS + 1) if tangent[j] != gamemath_tan(tan_q, SGL_TAN_ANGLE * j)]

	print(f"sine: gamemath gives {SGL_STEPS - len(sine_diff)} of SGL's {SGL_STEPS} steps, {len(sine_diff)} differ")
	print(f"cosine: gamemath gives {SGL_STEPS - len(cosine_diff)} of SGL's {SGL_STEPS} steps, {len(cosine_diff)} differ, "
		f"{sum(1 for i in cosine_diff if i >= SGL_STEPS - SGL_STEPS // 8)} of them in the last eighth")
	print(f"tangent: gamemath gives {SGL_TAN_STEPS + 1 - len(tan_diff)} of SGL's {SGL_TAN_STEPS + 1} T(j), "
		f"{len(tan_diff)} differ, from j = {min(tan_diff)} to {max(tan_diff)}")
	if args.list:
		for i in sine_diff:
			print(f"sine {i:04X} (angle {i << 1:04X}): SGL {sine[i] & 0xFFFFFFFF:08X}, "
				f"gamemath {gamemath_sin(sin_q, i << 1) & 0xFFFFFFFF:08X}")
		for i in cosine_diff:
			print(f"cosine {i:04X} (angle {i << 1:04X}): SGL {cosine[i] & 0xFFFFFFFF:08X}, "
				f"gamemath {gamemath_sin(sin_q, (i << 1) + QUARTER) & 0xFFFFFFFF:08X}")
		for j in tan_diff:
			print(f"tangent {j} (angle {SGL_TAN_ANGLE * j:04X}): SGL {tangent[j] & 0xFFFFFFFF:08X}, "
				f"gamemath {gamemath_tan(tan_q, SGL_TAN_ANGLE * j) & 0xFFFFFFFF:08X}")
	return 0


if __name__ == "__main__":
	sys.exit(main())
