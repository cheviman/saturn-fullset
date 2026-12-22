#!/usr/bin/env python3
"""
Name:         uint64_sqrt_all.py
Description:  gamemath's uint64_sqrt on the PC for every 64-bit value (#927): builds the library's uint64.c with the
              host's C compiler, compares it with the integer root at the ends of every stretch of values, in as many
              processes at once as --threads, and checks that four broken copies of it fail.
Version:      0.1.0
Created:      21-12-2026
Modified:     21-12-2026
Author:       Sebastian Toyos

The reference is external: the largest r with r * r <= value, in 64-bit integers (uint64_sqrt_all/main.c).

Why the ends are enough. Take the values of 2^62 or more, which the function doesn't shift. Its guess y and its first
root r0 come from the high word alone. So over the values with one high word and one right root R, what is left of the
value, value - r0 r0, only grows, and so does the second root r1, which adds a rising function of it. The last step
gives r1 + 1 when value - r1 r1 > 2 r1 and r1 when not, which is R when r1 is R - 1 or R and never else. So when both
ends give R, r1 is R - 1 or R at both, and at every value between them: all give R. The program compares both ends of
every such stretch, 5,368,709,119 of them.

A value under 2^62 is shifted left by an even count 2 k first, and floor(sqrt(4^k value)) shifted right by k is
floor(sqrt(value)), exactly. What is left to check there is the shifts: for each width from 1 to 64 bits, 200,000 values
of it, with the square of each one's root and the value before that square.

That the SH-2 gives the same, as GCC builds it, is fix16_mat43_affine.py's, on the emulator, over its cases.

The controls are copies of the file with one thing changed, each run over one high word range in 16 and the widths, and
each must give wrong roots:
- the last step left out;
- Newton's 3 not lowered by its two units;
- the second Newton step left out;
- one bit less moved between the words by the shift of 4.

    py sdk/tests/uint64_sqrt_all.py [--cc gcc] [--threads N]
"""

import argparse
import os
import shutil
import sys
import tempfile
import time
from pathlib import Path

import fix16_sqrt_all

GAMEMATH = fix16_sqrt_all.FIX16.parent

# The high words of the values the function doesn't shift, in pieces small enough for the threads to end together.
HIGH_FIRST = 1 << 30
HIGH_LAST = 1 << 32
PIECE = 1 << 24
STRETCHES = [(first, PIECE) for first in range(HIGH_FIRST, HIGH_LAST, PIECE)]
WIDTHS = [("widths", 200000)]
CONTROL_STEP = 16

# (what is broken, the file, its text, the text that breaks it)
CONTROLS = (
	("the last step", "uint64.c", "if (rest > ((uint64_t)root << 1)) {", "if (rest > UINT64_MAX - 1) {"),
	("Newton's 3", "uint64.c", "(0x30000000U - 2U)", "0x30000000U"),
	("the second Newton step", "uint64.c", "y = _newton_doubled(y, high) << 2;", "y <<= 1;"),
	("the shift of 4", "uint64.c", "(low >> 28)", "(low >> 29)"),
)


def main():
	parser = argparse.ArgumentParser(description="gamemath's uint64_sqrt for all 64-bit values on the PC (#927).")
	parser.add_argument("--cc", default=os.environ.get("CC", "gcc"), help="host C compiler, gcc or clang (default gcc)")
	parser.add_argument("--threads", type=int, default=max(1, min(16, (os.cpu_count() or 2) // 2)))
	args = parser.parse_args()

	cc = shutil.which(args.cc)
	if not cc:
		print(f"uint64_sqrt_all.py: {args.cc} not found: --cc names the host's gcc or clang", file=sys.stderr)
		return 2
	# MinGW's gcc finds its own cc1's libraries only with its folder on PATH.
	os.environ["PATH"] = str(Path(cc).parent) + os.pathsep + os.environ.get("PATH", "")

	failed = 0
	with tempfile.TemporaryDirectory(prefix="janus-uint64_sqrt_all-") as base:

		def build(name, change=None):
			return fix16_sqrt_all.build(cc, Path(base) / name, change, "uint64_sqrt_all", GAMEMATH, ("uint64.c",))

		def report(what, program, pieces, must_fail):
			start = time.time()
			count, wrong, first = fix16_sqrt_all.run(program, args.threads, pieces)
			ok = (count != 0) and ((wrong != 0) == must_fail)
			print(f"{'ok  ' if ok else 'FAIL'} {what}: {count} values, {wrong} wrong"
				f"{f', first {first}' if first else ''}, {time.time() - start:.1f} s", flush=True)
			return not ok

		library = build("library")
		failed += report("each width's shifts", library, WIDTHS, False)
		failed += report("both ends of every stretch from 2^62", library, STRETCHES, False)
		for k, (what, *change) in enumerate(CONTROLS):
			failed += report(f"control, {what} broken", build(f"control{k}", change), STRETCHES[::CONTROL_STEP] + WIDTHS, True)

	print("FAIL" if failed else "ok")
	return 1 if failed else 0


if __name__ == "__main__":
	sys.exit(main())
