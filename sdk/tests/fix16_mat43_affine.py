#!/usr/bin/env python3
"""
Name:         fix16_mat43_affine.py
Description:  gamemath's fix16_mat43_affine.h, the stack's start at a level, uint64_sqrt and fix16_div (#585) on the
              native emulator: works out every case's words in Python's exact integers under the headers' rounding,
              and under each control's, writes them into a header, builds sdk/tests/fix16_mat43_affine from a
              reference build of the sdk with it, runs the disc with --sci-out, and checks what the disc compared:
              gamemath's words those of the rule, and each control missing exactly the cases it was predicted to.
Version:      0.2.0
Created:      09-12-2026
Modified:     31-12-2026 (0.2.0: fix16_mat43_elimination_invert and its record of steps, #1254),
              16-12-2026 (0.1.2: frames counted from power on with the console drive's boot, #832),
              10-12-2026 (0.1.1: the quotient's overflow is the division unit's as the console runs it, #519's
              ones'-complement test: two negatives whose quotient is exactly 2^31 don't overflow and wrap; the join of
              round s484c, on the native with #519)
Author:       Sebastian Toyos

Why on the emulator and not on the PC: the lone products are fix16_mul (dmuls.l and xtrct), the quotients the
division unit's and the sums GCC's code for the SH-2, and a PC build would replace exactly those. The reference is
external: each word below is worked out from the header's sentences in Python's integers (a sum exact and floored by
2^16, kept modulo 2^32; a lone product floored; a quotient truncated toward zero, with the division unit's overflow as
the console runs it, SH7604 Hardware Manual 10.3.1 p.292 and #519; a root floored; a negated word modulo 2^32), never
from what the disc gives.

Each run has its rule's results and a control per rounding the header states, each a set of results the disc compares
gamemath's words with. A control is the same function with one sentence of the header changed: a sum rounded to the
nearest step or truncated, the other sum rule, the axis products not rounded first, the quotient floored or wrapped
instead of overflowing, the root rounded to the nearest or up, a negation that saturates, the other layout, a start
that pushes one level less or none. Python counts the cases where each control's words differ from the rule's; the
disc must print exactly that count for it (above 0, or the test could not tell the two apart), 0 for the rule, and
the FNV-1a sum of the rule's words: a disc that compared nothing, or the wrong words, can't print them.

A divisor of 0 isn't among fix16_div's cases: the manual says it overflows but not to which side (#519's probe).

The random cases come from a fixed seed, so every run builds the same disc.

    py sdk/tests/fix16_mat43_affine.py [reference] [--discs DIR] [--keep FOLDER] [emulator options]
"""

import argparse
import math
import os
import random
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

import buildlog
import framecheck
from sci_out import parse_sci_out, read_cache

# SDK discs reach their program near frame 855 with the US BIOS; the program's lines follow within a few frames.
FRAMES = 1980

SEED = 585

WORD = 1 << 32
ONE = 1 << 16
HALF = 1 << 15
MIN = -(1 << 31)
MAX = (1 << 31) - 1
UINT64 = 1 << 64

# main.c's sizes: a case's matrix and argument words, and the words a case gives.
MATRIX_WORDS = 12
ARG_WORDS = 8
OUT_WORDS = 13
# main.c's TEST_STACK_LEVELS: the deepest stack a start case may ask for.
STACK_LEVELS = 24
# fix16_mat43_affine.h: a root of 2^31 or more can't be the division unit's divisor.
DIVISOR_LIMIT = 1 << 31

RANDOM_CASES = 24
SMALL_CASES = 16
TINY_CASES = 8
# How many raw steps apart a look-at's tiny cases put their two points.
TINY_STEPS = 8


def wrap(v):
	"""v modulo 2^32, as a signed 32-bit word."""
	return ((v - MIN) % WORD) + MIN


def floor16(v):
	"""An exact sum floored by 2^16, its low 32 bits (fix16_mat43_affine.h's sum)."""
	return wrap(v >> 16)


def nearest16(v):
	return wrap((v + HALF) >> 16)


def trunc16(v):
	return wrap(-((-v) >> 16) if v < 0 else v >> 16)


def mul(a, b):
	"""fix16_mul: the product's bits 16 to 47, floored."""
	return floor16(a * b)


def neg(a):
	"""A word negated modulo 2^32: -32768.0 stays itself."""
	return wrap(-a)


def neg_saturate(a):
	return MAX if a == MIN else -a


def clamp(v):
	return MAX if v > MAX else MIN if v < MIN else v


def trunc_div(n, d):
	q = abs(n) // abs(d)
	return q if (n >= 0) == (d > 0) else -q


def div(a, b, quotient="trunc", overflow="unit"):
	"""fix16_div: (a << 16) / b, truncated toward zero, by the division unit as the console runs it (fix16.h, #519):
	it overflows when the dividend's magnitude in ones' complement (the dividend, or ~dividend when negative) is at or
	past 2^31 times the divisor's, to H'7FFFFFFF when their signs agree and H'80000000 when not; otherwise the
	quotient is kept in 32 bits, so two negatives whose quotient is exactly 2^31 give H'80000000."""
	n = a * ONE
	q = trunc_div(n, b) if quotient == "trunc" else n // b
	if overflow == "wrap":
		return wrap(q)
	magnitude = n if n >= 0 else -n - 1
	if magnitude >= (1 << 31) * abs(b):
		return MAX if (n >= 0) == (b > 0) else MIN
	return wrap(q)


def isqrt_nearest(v):
	r = math.isqrt(v)
	return r + 1 if v - r * r > r else r


def isqrt_ceil(v):
	r = math.isqrt(v)
	return r if r * r == v else r + 1


def mat_mul(m0, m1):
	"""fix16_mat43_inplace_mul (#569): each sum exact and floored, the translation m0's rows by m1's plus m0's."""
	out = []
	for i in range(3):
		for j in range(3):
			out.append(floor16(sum(m0[3 * i + k] * m1[3 * k + j] for k in range(3))))
	for i in range(3):
		out.append(wrap(floor16(sum(m0[3 * i + k] * m1[9 + k] for k in range(3))) + m0[9 + i]))
	return out


def translate(m, v):
	"""fix16_mat43_inplace_translate (#569)."""
	return m[0:9] + [wrap(floor16(sum(m[3 * i + k] * v[k] for k in range(3))) + m[9 + i]) for i in range(3)]


def transpose_words(words):
	return [words[3 * (k % 3) + (k // 3)] for k in range(9)] + list(words[9:12])


# ---------- The functions, with each control a variant ----------

def model_sqrt(arg, variant):
	v = (arg[0] % WORD) * WORD + (arg[1] % WORD)
	root = {"rule": math.isqrt, "nearest": isqrt_nearest, "ceil": isqrt_ceil}[variant](v)
	return [root % WORD] + [0] * (OUT_WORDS - 1)


def model_div(arg, variant):
	q = {"rule": div(arg[0], arg[1]), "floor": div(arg[0], arg[1], quotient="floor"),
		"wrap": div(arg[0], arg[1], overflow="wrap")}[variant]
	return [q] + [0] * (OUT_WORDS - 1)


def model_layout(words, layout):
	"""load and store give the same words: in the rows' layout the words as they are, in the columns' transposed."""
	return (list(words) if layout == "rows" else transpose_words(words)) + [0]


def model_level(depth, level, variant):
	"""[return, the level left, the pops before one fails, every level up to it the unit matrix]."""
	if variant == "no_refusal":
		top = min(level, max(depth - 1, 0))
		return [1, top, top, 1] + [0] * (OUT_WORDS - 4)
	if level >= depth:
		return [0, 0, 0, 1] + [0] * (OUT_WORDS - 4)
	top = {"rule": level, "one_less": max(level - 1, 0), "init_only": 0}[variant]
	return [1, top, top, 1] + [0] * (OUT_WORDS - 4)


def model_turn(m, arg, rule, variant):
	"""fix16_mat43_inplace_axis_sincos_rotate: m x T, T Rodrigues's with the axis products rounded first."""
	x, y, z, s, c = arg[0:5]
	if variant in ("exact", "products"):
		rule, variant = variant, "rule"
	t = clamp(ONE - c) if variant == "t_saturate" else wrap(ONE - c)

	def sum2(a0, b0, a1, b1, subtract):
		if rule == "products":
			product = (lambda a, b: trunc16(a * b)) if variant == "trunc_products" else mul
			p0, p1 = product(a0, b0), product(a1, b1)
			return wrap(p0 - p1 if subtract else p0 + p1)
		e = a0 * b0 - a1 * b1 if subtract else a0 * b0 + a1 * b1
		return {"nearest": nearest16, "trunc": trunc16}.get(variant, floor16)(e)

	if variant == "axis_exact":
		def diag(p):
			return wrap(c + wrap((p * p * t) >> 32))

		def off(p, q, r, subtract):
			if rule == "products":
				pq = wrap((p * q * t) >> 32)
				return wrap(pq - mul(r, s) if subtract else pq + mul(r, s))
			e = p * q * t - r * s * ONE if subtract else p * q * t + r * s * ONE
			return wrap(e >> 32)
	else:
		def diag(p):
			return wrap(c + mul(mul(p, p), t))

		def off(p, q, r, subtract):
			return sum2(mul(p, q), t, r, s, subtract)

	turn = [diag(x), off(x, y, z, True), off(x, z, y, False),
		off(x, y, z, False), diag(y), off(y, z, x, True),
		off(x, z, y, True), off(y, z, x, False), diag(z),
		0, 0, 0]
	return mat_mul(m, turn) + [0]


def model_invert(m, rule, variant):
	"""fix16_mat43_cofactor_invert over its operand: [the inverse's words, 1], or [m's words, 0] when det is 0."""
	if variant in ("exact", "products"):
		rule, variant = variant, "rule"
	negate = neg_saturate if variant == "neg_saturate" else neg

	def g(i, j):
		return m[3 * i + j]

	def sum_of(pairs):
		if rule == "products":
			return wrap(sum(sign * mul(a, b) for sign, a, b in pairs))
		return floor16(sum(sign * a * b for sign, a, b in pairs))

	def minor(i, j):
		r0, r1 = (1 if i == 0 else 0), (1 if i == 2 else 2)
		c0, c1 = (1 if j == 0 else 0), (1 if j == 2 else 2)
		return sum_of([(1, g(r0, c0), g(r1, c1)), (-1, g(r0, c1), g(r1, c0))])

	cof = [[negate(minor(i, j)) if (i + j) & 1 else minor(i, j) for j in range(3)] for i in range(3)]
	if variant == "det_row":
		det = sum_of([(1, g(0, j), cof[0][j]) for j in range(3)])
	else:
		det = sum_of([(1, g(0, 0), cof[0][0]), (-1, g(1, 0), negate(cof[1][0])), (1, g(2, 0), cof[2][0])])
	if det == 0:
		return list(m) + [0]
	quotient = "floor" if variant == "quot_floor" else "trunc"
	overflow = "wrap" if variant == "quot_wrap" else "unit"
	rot = [div(cof[j][i], det, quotient, overflow) for i in range(3) for j in range(3)]
	t = m[9:12]
	trans = []
	for j in range(3):
		row = rot[3 * j:3 * j + 3]
		exact_sum = sum(row[k] * t[k] for k in range(3))
		if variant == "t_exact" or (rule == "exact" and variant != "t_neg_floor"):
			trans.append(floor16(-exact_sum))
		elif variant == "t_neg_floor":
			trans.append(neg(floor16(exact_sum)))
		else:
			trans.append(wrap(sum(mul(row[k], negate(t[k])) for k in range(3))))
	return rot + trans + [1]


def model_lookat(m, arg, variant):
	"""fix16_mat43_inplace_lookat_sincos: [m x V moved back by from, 1], or [m's words, 0] when it refuses."""
	frm, to, s, c = arg[0:3], arg[3:6], arg[6], arg[7]
	dx, dy, dz = (wrap(to[k] - frm[k]) for k in range(3))
	h2 = dx * dx + dz * dz
	if h2 == 0:
		return list(m) + [0]
	root = isqrt_nearest if variant == "root_nearest" else math.isqrt
	h, l = root(h2), root(h2 + dy * dy)
	if l >= DIVISOR_LIMIT:
		return list(m) + [0]
	quotient = "floor" if variant == "ratio_floor" else "trunc"
	cy, sy, cp, sp = div(dz, h, quotient), div(dx, h, quotient), div(h, l, quotient), div(dy, l, quotient)
	product = (lambda a, b: nearest16(a * b)) if variant == "product_nearest" else mul
	negate = neg_saturate if variant == "neg_saturate" else neg
	xa = [cy, 0, negate(sy)]
	ya = [product(negate(sy), sp), cp, product(negate(cy), sp)]
	if variant == "turn_apart":
		r0 = [wrap(mul(xa[k], c) - mul(ya[k], s)) for k in range(3)]
		r1 = [wrap(mul(xa[k], s) + mul(ya[k], c)) for k in range(3)]
	else:
		r0 = [floor16(xa[k] * c - ya[k] * s) for k in range(3)]
		r1 = [floor16(xa[k] * s + ya[k] * c) for k in range(3)]
	view = r0 + r1 + [product(sy, cp), sp, product(cy, cp)] + [0, 0, 0]
	return translate(mat_mul(m, view), [negate(frm[k]) for k in range(3)]) + [1]


def quotient64(n, d, zero="unit"):
	"""q(n, d), the division unit's quotient of a 64-bit dividend (fix16_mat43_affine.h)."""
	if d == 0:
		return 0 if zero == "zero" else MAX if n >= 0 else MIN
	magnitude = n if n >= 0 else -n - 1
	if magnitude >= (1 << 31) * abs(d):
		return MAX if (n >= 0) == (d > 0) else MIN
	return wrap(trunc_div(n, d))


def model_eliminate(m, variant):
	"""fix16_mat43_elimination_invert over its operand: ([the inverse's words, its return], [the three steps'
	columns, their components, its return])."""
	a = transpose_words(m)
	order = [0, 1, 2]
	ok = 1
	columns, axes = [], []
	zero = "zero" if variant == "zero_quot" else "unit"

	def size(v):
		return 0 if (v == MIN and variant == "min_small") else abs(v)

	for k in range(3):
		if variant == "lowest":
			order[k:] = sorted(order[k:])
		best = k
		for i in range(k + 1, 3):
			greater = size(a[3 * k + order[i]]) > size(a[3 * k + order[best]])
			equal = size(a[3 * k + order[i]]) == size(a[3 * k + order[best]])
			if greater or (variant == "ties_last" and equal):
				best = i
		order[k], order[best] = order[best], order[k]
		c = order[k]
		p = a[3 * k + c]
		ok = ok if p != 0 else 0
		columns += a[3 * k:3 * k + 3]
		axes.append(c)
		n = list(a)
		for j in range(3):
			if j != c:
				n[3 * k + j] = quotient64(a[3 * k + j] * ONE, p, zero)
		n[3 * k + c] = quotient64(1 << 32, p, zero)
		for i in range(4):
			if i == k:
				continue
			taken = a[3 * i + c]
			n[3 * i + c] = neg(quotient64(taken * ONE, p, zero))
			for j in range(3):
				if j == c:
					continue
				if variant == "normalized":
					n[3 * i + j] = wrap(a[3 * i + j] - mul(taken, n[3 * k + j]))
				else:
					n[3 * i + j] = wrap(a[3 * i + j] - quotient64(taken * a[3 * k + j], p, zero))
		a = n
	words = [0] * 12
	for k in range(3):
		for j in range(3):
			words[3 * order[k] + j] = a[3 * k + order[j]]
		words[9 + k] = a[9 + order[k]]
	return transpose_words(words) + [ok], columns + axes + [ok]


# ---------- The cases ----------

UNIT = [ONE, 0, 0, 0, ONE, 0, 0, 0, ONE, 0, 0, 0]


def fix(v):
	return clamp(round(v * ONE))


def sincos(rng):
	a = rng.uniform(-math.pi, math.pi)
	return fix(math.sin(a)), fix(math.cos(a))


def unit_axis(rng):
	while True:
		v = [rng.uniform(-1.0, 1.0) for _ in range(3)]
		n = math.sqrt(sum(x * x for x in v))
		if n > 0.1:
			return [fix(x / n) for x in v]


def rotation(rng):
	"""A turn's words, as Python's floats give them rounded: an input, not a result."""
	axis = [x / ONE for x in unit_axis(rng)]
	a = rng.uniform(-math.pi, math.pi)
	s, c, t = math.sin(a), math.cos(a), 1.0 - math.cos(a)
	x, y, z = axis
	r = [c + x * x * t, x * y * t - z * s, x * z * t + y * s,
		x * y * t + z * s, c + y * y * t, y * z * t - x * s,
		x * z * t - y * s, y * z * t + x * s, c + z * z * t]
	return [fix(v) for v in r]


def full(rng, n):
	return [rng.randrange(MIN, MAX + 1) for _ in range(n)]


def small(rng, n, units=4):
	return [rng.randrange(-units * ONE, units * ONE) for _ in range(n)]


def pad(words, n):
	return (list(words) + [0] * n)[:n]


def cases_sqrt(rng):
	values = [0, 1, 2, 3, 4, 5, 8, 9, 15, 16, 17, 99, 100, 101, (1 << 32) - 1, 1 << 32, (1 << 32) + 1,
		((1 << 32) - 1) ** 2 - 1, ((1 << 32) - 1) ** 2, ((1 << 32) - 1) ** 2 + 1, UINT64 - 1, UINT64 - 2,
		1 << 62, (1 << 62) - 1, 1 << 63, (1 << 63) - 1, (1 << 63) + 1]
	for _ in range(RANDOM_CASES):
		r = rng.randrange(1, 1 << 32)
		values += [r * r - 1, r * r, r * r + r, r * r + r + 1]
	for _ in range(RANDOM_CASES):
		values.append(rng.randrange(0, 1 << rng.randrange(1, 65)))
	return [([0] * MATRIX_WORDS, [v >> 32, v & (WORD - 1)]) for v in values if v < UINT64]


def cases_div(rng):
	pairs = [(ONE, ONE), (-ONE, ONE), (3 * ONE, 2 * ONE), (-1, 3), (1, -3), (-1, -3), (MAX, 1), (MIN, 1),
		(MIN, -1), (MAX, -1), (0x4000 * ONE, HALF), (-0x4000 * ONE, HALF), (MIN, ONE), (MIN, -ONE), (MAX, MAX),
		(MIN, MIN), (MIN, MAX), (1, MAX), (-1, MAX), (1, MIN), (0, 7), (0, -7), (ONE, 3), (-ONE, 3)]
	# Two negatives whose truncated quotient is the maximum with a remainder (10.3.3, p.293's other overflow).
	for d in range(1, ONE):
		lo, hi = MAX * d + 1, (MAX + 1) * d - 1
		a = -(-lo // ONE)
		if a * ONE <= hi and a <= -MIN:
			pairs.append((-a, -d))
			break
	for _ in range(RANDOM_CASES):
		b = 0
		while b == 0:
			b = rng.randrange(MIN, MAX + 1)
		pairs.append((rng.randrange(MIN, MAX + 1), b))
	for _ in range(RANDOM_CASES):
		b = 0
		while b == 0:
			b = rng.randrange(-8 * ONE, 8 * ONE)
		pairs.append((rng.randrange(-8 * ONE, 8 * ONE), b))
	return [([0] * MATRIX_WORDS, [a, b]) for a, b in pairs]


def cases_layout(rng):
	out = [(list(range(1, MATRIX_WORDS + 1)), []), (UNIT, [])]
	for _ in range(8):
		out.append((full(rng, MATRIX_WORDS), []))
	return out


def cases_level(rng):
	pairs = [(STACK_LEVELS, 0), (STACK_LEVELS, 1), (STACK_LEVELS, STACK_LEVELS - 1), (STACK_LEVELS, STACK_LEVELS),
		(STACK_LEVELS, STACK_LEVELS + 6), (1, 0), (1, 1), (0, 0), (0, 3), (2, 1), (8, 3), (8, 8), (16, 5), (3, 2)]
	return [([0] * MATRIX_WORDS, [depth, level]) for depth, level in pairs]


def cases_turn(rng):
	out = []
	for axis, (s, c) in (([ONE, 0, 0], (ONE, 0)), ([0, ONE, 0], (0, ONE)), ([0, 0, ONE], (-ONE, 0)),
		([MIN, MAX, MIN], (MIN, MIN)), ([ONE, ONE, ONE], (MIN + 5, MIN + 5)), ([MAX, MAX, MAX], (MAX, MAX))):
		out.append((UNIT, axis + [s, c]))
	for _ in range(RANDOM_CASES):
		out.append((rotation(rng) + small(rng, 3, 64), unit_axis(rng) + list(sincos(rng))))
	for _ in range(SMALL_CASES):
		out.append((small(rng, MATRIX_WORDS), small(rng, 3, 2) + list(sincos(rng))))
	for _ in range(SMALL_CASES):
		out.append((full(rng, MATRIX_WORDS), full(rng, 5)))
	return [(m, pad(arg, ARG_WORDS)) for m, arg in out]


def cases_invert(rng):
	out = [UNIT, [0] * MATRIX_WORDS,
		# A minor of -32768.0 where the cofactor negates it (M01: g10 g22 - g12 g20).
		[ONE, 0, 0, MIN, ONE, 0, 0, 0, ONE, ONE, -ONE, 3 * ONE],
		# A translation of -32768.0, negated as a word under the products' rule.
		[ONE, 0, 0, 0, ONE, 0, 0, 0, ONE, MIN, 0, 0],
		# A determinant of one step: the quotients overflow.
		[ONE, 0, 0, 0, ONE, 0, 0, 0, 1, 0, 0, 0],
		# Two equal rows: the determinant is 0.
		[ONE, 2 * ONE, 3 * ONE, ONE, 2 * ONE, 3 * ONE, 0, 0, ONE, 5, 6, 7]]
	for _ in range(RANDOM_CASES):
		r = rotation(rng)
		scale = rng.choice((1, 2, 4))
		out.append([wrap(v * scale) for v in r] + small(rng, 3, 256))
	for _ in range(SMALL_CASES):
		out.append(small(rng, 9) + small(rng, 3, 1024))
	for _ in range(SMALL_CASES):
		out.append(full(rng, MATRIX_WORDS))
	return [(m, [0] * ARG_WORDS) for m in out]


def cases_eliminate(rng):
	out = [m for m, _arg in cases_invert(rng)]
	# Equal magnitudes (which of them is the pivot), zero pivots, and -32768.0 as the largest of all.
	out += [[ONE, ONE, ONE, ONE, 2 * ONE, ONE, ONE, ONE, 3 * ONE, ONE, 2 * ONE, 3 * ONE],
		[0, 0, ONE, ONE, ONE, ONE, ONE, -ONE, ONE, ONE, ONE, ONE],
		[MIN, 0, 0, MAX, ONE, 0, MAX, 0, ONE, ONE, ONE, ONE],
		[0, 0, 0, 0, ONE, 0, 0, 0, ONE, ONE, -ONE, ONE]]
	for _ in range(4 * RANDOM_CASES):
		out.append(([rng.randrange(-2, 3) * ONE for _ in range(9)] + small(rng, 3, 64), [0] * ARG_WORDS)[0])
	return [(m, [0] * ARG_WORDS) for m in out]


def cases_lookat(rng):
	out = [
		(UNIT, [0, 0, 0, 0, 0, ONE, 0, ONE]),
		# H = 0: the look straight up has no turn about y, and the function refuses.
		(UNIT, [ONE, 0, ONE, ONE, 5 * ONE, ONE, 0, ONE]),
		# L of 2^31 or more: no divisor.
		(UNIT, [0, 0, 0, MAX, MAX, MAX, 0, ONE]),
		# From -32768.0: its negation stays itself.
		(UNIT, [MIN, 0, 0, MIN + ONE, ONE, 2 * ONE, 0, ONE]),
	]
	for _ in range(RANDOM_CASES):
		frm = [rng.randrange(-(1 << 28), 1 << 28) for _ in range(3)]
		to = [rng.randrange(-(1 << 28), 1 << 28) for _ in range(3)]
		out.append((rotation(rng) + small(rng, 3, 64), frm + to + list(sincos(rng))))
	for _ in range(SMALL_CASES):
		out.append((small(rng, MATRIX_WORDS), small(rng, 6, 16) + list(sincos(rng))))
	for _ in range(SMALL_CASES):
		out.append((full(rng, MATRIX_WORDS), [rng.randrange(-(1 << 29), 1 << 29) for _ in range(6)] + full(rng, 2)))
	# A few steps apart: the roots are small, and how they are rounded shows in every ratio.
	for _ in range(TINY_CASES):
		frm = small(rng, 3, 64)
		to = [v + rng.randrange(-TINY_STEPS, TINY_STEPS + 1) for v in frm]
		out.append((UNIT, frm + to + list(sincos(rng))))
	return out


# The runs, in the order the disc runs them: (name, main.c's function, the cases, the sets and how each gives a
# case's words). The rule is always the first set.
def runs(rng):
	turn_e = ("rule", "products", "nearest", "trunc", "axis_exact", "t_saturate")
	turn_p = ("rule", "exact", "trunc_products", "axis_exact", "t_saturate")
	inv_e = ("rule", "products", "quot_floor", "quot_wrap", "t_neg_floor", "det_row", "neg_saturate")
	inv_p = ("rule", "exact", "quot_floor", "quot_wrap", "t_exact", "det_row", "neg_saturate")
	layout = cases_layout(rng)
	eliminate = cases_eliminate(random.Random(SEED + 1254))
	eliminate_sets = ("rule", "ties_last", "lowest", "min_small", "normalized", "zero_quot")
	return [
		("sqrt", "_run_sqrt", cases_sqrt(rng), {v: (lambda m, a, v=v: model_sqrt(a, v)) for v in
			("rule", "nearest", "ceil")}),
		("div", "_run_div", cases_div(rng), {v: (lambda m, a, v=v: model_div(a, v)) for v in
			("rule", "floor", "wrap")}),
		("load_rows", "_run_load_rows", layout, {"rule": lambda m, a: model_layout(m, "rows"),
			"columns": lambda m, a: model_layout(m, "columns")}),
		("load_columns", "_run_load_columns", layout, {"rule": lambda m, a: model_layout(m, "columns"),
			"rows": lambda m, a: model_layout(m, "rows")}),
		("store_rows", "_run_store_rows", layout, {"rule": lambda m, a: model_layout(m, "rows"),
			"columns": lambda m, a: model_layout(m, "columns")}),
		("store_columns", "_run_store_columns", layout, {"rule": lambda m, a: model_layout(m, "columns"),
			"rows": lambda m, a: model_layout(m, "rows")}),
		("level", "_run_level", cases_level(rng), {v: (lambda m, a, v=v: model_level(a[0], a[1], v)) for v in
			("rule", "one_less", "init_only", "no_refusal")}),
		("turn_exact", "_run_turn_exact", cases_turn(rng), {v: (lambda m, a, v=v: model_turn(m, a, "exact", v))
			for v in turn_e}),
		("turn_products", "_run_turn_products", cases_turn(rng),
			{v: (lambda m, a, v=v: model_turn(m, a, "products", v)) for v in turn_p}),
		("invert_exact", "_run_invert_exact", cases_invert(rng),
			{v: (lambda m, a, v=v: model_invert(m, "exact", v)) for v in inv_e}),
		("invert_products", "_run_invert_products", cases_invert(rng),
			{v: (lambda m, a, v=v: model_invert(m, "products", v)) for v in inv_p}),
		("lookat", "_run_lookat", cases_lookat(rng), {v: (lambda m, a, v=v: model_lookat(m, a, v)) for v in
			("rule", "root_nearest", "ratio_floor", "product_nearest", "turn_apart", "neg_saturate")}),
		("eliminate", "_run_eliminate", eliminate,
			{v: (lambda m, a, v=v: model_eliminate(m, v)[0]) for v in eliminate_sets}),
		("steps", "_run_steps", eliminate,
			{v: (lambda m, a, v=v: model_eliminate(m, v)[1]) for v in ("rule", "ties_last", "lowest")}),
	]


def checksum(words):
	"""main.c's _fnv: FNV-1a over the words' bytes, high byte first."""
	h = 0x811C9DC5
	for w in words:
		w %= WORD
		for shift in (24, 16, 8, 0):
			h ^= (w >> shift) & 0xFF
			h = (h * 0x01000193) % WORD
	return h


def hex_words(words):
	return ", ".join(f"0x{w % WORD:08X}" for w in words)


def write_header(path):
	"""Writes cases.h; returns {run: (cases, checksum of the rule's words, {control: predicted misses})}, and the
	problems of the test itself (a control that differs in no case)."""
	rng = random.Random(SEED)
	lines = ["/* Written by fix16_mat43_affine.py: the cases and every set's results (#585). */", ""]
	expected = {}
	problems = []
	table = []
	set_max = 0
	for name, fn, cases, sets in runs(rng):
		# The words as the disc reads them: a value past 32 bits would make the model's case another than the disc's.
		cases = [([wrap(w) for w in m], [wrap(w) for w in arg]) for m, arg in cases]
		lines.append(f"static const test_case_t _cases_{name}[] = {{")
		for m, arg in cases:
			lines.append(f"\t{{ {{ {hex_words(pad(m, MATRIX_WORDS))} }}, {{ {hex_words(pad(arg, ARG_WORDS))} }} }},")
		lines += ["};", ""]
		results = {}
		for set_name, model in sets.items():
			results[set_name] = [model(m, arg) for m, arg in cases]
			lines.append(f"static const uint32_t _want_{name}_{set_name}[][TEST_OUT_WORDS] = {{")
			for words in results[set_name]:
				lines.append(f"\t{{ {hex_words(words)} }},")
			lines += ["};", ""]
		lines.append(f"static const test_set_t _sets_{name}[] = {{")
		for set_name in sets:
			lines.append(f"\t{{ \"{set_name}\", _want_{name}_{set_name} }},")
		lines += ["};", ""]
		rule = results["rule"]
		predicted = {}
		for set_name in list(sets)[1:]:
			predicted[set_name] = sum(1 for a, b in zip(rule, results[set_name])
				if [w % WORD for w in a] != [w % WORD for w in b])
			if predicted[set_name] == 0:
				problems.append(f"{name}: the control {set_name} differs from the rule in no case")
		expected[name] = (len(cases), checksum(w for words in rule for w in words), predicted)
		table.append(f"\t{{ \"{name}\", _cases_{name}, {len(cases)}, {fn}, _sets_{name}, {len(sets)} }},")
		set_max = max(set_max, len(sets))
	lines.append("static const test_run_t _runs[] = {")
	lines += table
	lines += ["};", "", f"#define TEST_RUN_COUNT\t{len(table)}", f"#define TEST_SET_MAX\t{set_max}", ""]
	Path(path).write_text("\n".join(lines) + "\n", encoding="utf-8", newline="\n")
	return expected, problems


def check(text, expected):
	"""Problems in the disc's lines."""
	problems = []
	seen = {}
	for line in text.splitlines():
		m = re.match(r"^run (\w+) (\d+) ([0-9A-F]{8})((?: \w+=\d+)*)$", line)
		if m:
			sets = dict((k, int(v)) for k, v in (pair.split("=") for pair in m.group(4).split()))
			seen[m.group(1)] = (int(m.group(2)), int(m.group(3), 16), sets)
		elif line.startswith("miss "):
			print(f"     {line}")
	for name, (cases, sum_, predicted) in expected.items():
		if name not in seen:
			problems.append(f"{name}: missing from the disc's lines")
			continue
		count, total, sets = seen[name]
		rule_miss = sets.get("rule")
		controls = ", ".join(f"{k} {sets.get(k)} of {v} predicted" for k, v in predicted.items())
		good = (count == cases and rule_miss == 0 and total == sum_
			and all(sets.get(k) == v for k, v in predicted.items()))
		print(f"{'ok  ' if good else 'FAIL'} {name}: {count} cases, the rule misses {rule_miss}; {controls}; "
			f"sum {total:08X} where the rule's is {sum_:08X}")
		if count != cases:
			problems.append(f"{name}: the disc ran {count} cases, the header has {cases}")
		if rule_miss != 0:
			problems.append(f"{name}: gamemath misses {rule_miss} of {count} under the rule")
		if total != sum_:
			problems.append(f"{name}: the disc's sum of gamemath's words isn't the rule's")
		for k, v in predicted.items():
			if sets.get(k) != v:
				problems.append(f"{name}: the control {k} misses {sets.get(k)}, {v} predicted")
	return problems


def main():
	parser = argparse.ArgumentParser(description="gamemath's affine matrix functions test (#585) on the native emulator.")
	parser.add_argument("reference", nargs="?", help="the reference build of the sdk (its CMakeCache.txt)")
	parser.add_argument("--discs", metavar="DIR", help="take the disc from DIR and build nothing")
	parser.add_argument("--keep", metavar="FOLDER", help="run in this folder and keep it")
	parser.add_argument("--header-only", metavar="FILE", help="write the header to FILE, print the predictions, run nothing")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()

	if args.header_only:
		expected, problems = write_header(Path(args.header_only))
		for name, (cases, sum_, predicted) in expected.items():
			print(f"{name}: {cases} cases, sum {sum_:08X}, controls {predicted}")
		for problem in problems:
			print(f"FAIL {problem}")
		return 1 if problems else 0

	if not args.reference and not args.discs:
		parser.print_usage(sys.stderr)
		print("fix16_mat43_affine.py: error: one of reference or --discs is required", file=sys.stderr)
		return 2

	keep = Path(args.keep).resolve() if args.keep else None
	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(f"fix16_mat43_affine.py: {e}")
		return 2
	print(f"emulator: {run}")
	if run.kind != "native":
		print("fix16_mat43_affine.py: --sci-out is the native emulator's (chevoz_headless, #149)", file=sys.stderr)
		return 2

	base = keep if keep else Path(tempfile.mkdtemp(prefix="janus-fix16_mat43_affine-"))
	base.mkdir(parents=True, exist_ok=True)
	try:
		generated = base / "generated"
		generated.mkdir(parents=True, exist_ok=True)
		# The header is written either way: with --discs it gives the expected counts of the disc built with it.
		expected, problems = write_header(generated / "cases.h")
		if problems:
			for problem in problems:
				print(f"FAIL {problem}")
			return 1
		if args.discs:
			dirs = Path(args.discs).resolve()
		else:
			build = Path(args.reference).resolve()
			cache = build / "CMakeCache.txt"
			if not cache.is_file():
				print(f"not found: {cache}")
				return 1
			entries = read_cache(cache)
			for name in ("CMAKE_HOME_DIRECTORY", "CMAKE_TOOLCHAIN_FILE", "CMAKE_GENERATOR"):
				if not entries.get(name):
					print(f"FAIL: {name} not in CMakeCache.txt")
					return 1
			sdk = Path(entries["CMAKE_HOME_DIRECTORY"])
			project = Path(__file__).resolve().parent / "fix16_mat43_affine"
			print(f"sdk: {sdk}")
			cmake = os.environ.get("CMAKE") or entries.get("CMAKE_COMMAND") or "cmake"
			configure = [cmake, "-S", str(project), "-B", str(base / "build"),
				"-G", entries["CMAKE_GENERATOR"],
				"--toolchain", entries["CMAKE_TOOLCHAIN_FILE"],
				f"-DSATURN_SDK={sdk.as_posix()}",
				f"-DTEST_CASES_DIR={generated.as_posix()}",
				"-DSATURN_BUILD_SAMPLES=OFF",
				"-DSATURN_BUILD_TESTS=OFF"]
			for name in ("CMAKE_MAKE_PROGRAM", "CMAKE_BUILD_TYPE", "SATURN_HOST_TOOLS", "SATURN_TOOLCHAIN", "LIBYAUL_IP_DIR"):
				if entries.get(name):
					configure.append(f"-D{name}={entries[name]}")
			for cmd in (configure, [cmake, "--build", str(base / "build")]):
				r = subprocess.run(cmd, capture_output=True, text=True)
				if r.returncode:
					print(buildlog.command_failure(cmd, r))
					return 1
			dirs = base / "build"

		cue = dirs / "fix16_mat43_affine.cue"
		if not cue.is_file():
			print(f"FAIL: {cue} not found")
			return 1
		out_file = base / "fix16_mat43_affine-sci-out.txt"
		cmd = [str(run.path), str(cue), str(FRAMES), run.bios, "--sci-out", str(out_file)]
		r = subprocess.run(cmd, capture_output=True, text=True)
		if r.returncode != 0:
			print(f"FAIL: exit {r.returncode}\n{r.stderr[-2000:]}")
			return 1
		if not out_file.is_file():
			print(f"FAIL: {out_file} was not written")
			return 1
		try:
			sci = parse_sci_out(out_file)
		except ValueError as e:
			print(f"FAIL: {e}")
			return 1
		text = bytes(byte for (_frame, cpu, _cycle, byte) in sci if cpu == "master").decode("ascii", errors="replace")
		if "done" not in text.splitlines():
			print(f"FAIL the program did not reach its end\n{text[-200:]}")
			return 1

		problems = check(text, expected)
		for problem in problems:
			print(f"FAIL {problem}")
		if problems:
			return 1
		print(f"ok: {sum(e[0] for e in expected.values())} cases under the rule over {len(expected)} runs, every "
			f"control missing its predicted cases")
		return 0
	finally:
		if not keep:
			shutil.rmtree(base, ignore_errors=True)


if __name__ == "__main__":
	sys.exit(main())
