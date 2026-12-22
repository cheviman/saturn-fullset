#!/usr/bin/env python3
"""
Name:         fix16_sqrt_all.py
Description:  gamemath's fix16_sqrt on the PC for every one of the 2^32 values it takes (#927): builds the library's
              fix16_sqrt.c with the host's C compiler, compares each root with the integer root, in as many processes at
              once as --threads, and checks that three broken copies of it fail.
Version:      0.1.0
Created:      21-12-2026
Modified:     21-12-2026
Author:       Sebastian Toyos

The reference is external: the largest r with r * r <= value << 16, in 64-bit integers (fix16_sqrt_all/main.c). The
file is the library's own, plain C with no SH-2 instruction, so what is checked is its arithmetic; that the SH-2 gives
the same, as GCC builds it, is fix16_sqrt.py's, on the emulator, over its named values and sweep.

The controls are copies of the file and its header with one thing changed, built and run over the same values, and each
must give wrong roots:
- the floor's last test left out: the root plus one, always;
- the Newton step on the guess left out: the table's guess alone;
- the table read one entry off.

    py sdk/tests/fix16_sqrt_all.py [--cc gcc] [--threads N]
"""

import argparse
import os
import shutil
import subprocess
import sys
import tempfile
import time
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

TESTS = Path(__file__).resolve().parent
FIX16 = TESTS.parent / "janus" / "libjanus" / "gamemath" / "fix16"
FILES = ("fix16_sqrt.c", "fix16_sqrt-internal.h", "fix16_sqrt.inc")
# The stand-ins of Janus's gamemath/fix16.h (the type only) and sys/cdefs.h on the PC, and then gamemath's own headers.
HOSTS = (TESTS / "vdp2" / "host", TESTS / "mm" / "host", FIX16.parent)

VALUES = 1 << 32
# Each process's share: small enough for the threads to end together.
PIECES = 64

# (what is broken, the file, its text, the text that breaks it)
CONTROLS = (
	("the floor's last test", "fix16_sqrt-internal.h",
		"return next - ((n_low - (next * next)) >> FIX16_SQRT_SIGN_SHIFT);", "return next;"),
	("the Newton step on the guess", "fix16_sqrt-internal.h",
		"FIX16_SQRT_THREE - h,", "(h & 0) + 0x20000000UL,"),
	("the table's entry", "fix16_sqrt-internal.h",
		"(v >> FIX16_SQRT_TABLE_SHIFT) - FIX16_SQRT_TABLE_FIRST]",
		"((v >> FIX16_SQRT_TABLE_SHIFT) - FIX16_SQRT_TABLE_FIRST) ^ 1U]"),
)


def build(cc, folder, change=None, test="fix16_sqrt_all", source=FIX16, files=FILES):
	"""The test's program over a copy of the library's files (the first one is compiled), with one text changed for a
	control. uint64_sqrt_all.py builds its own with it."""
	folder.mkdir()
	for name in files:
		shutil.copy(source / name, folder / name)
	if change:
		name, text, broken = change
		code = (folder / name).read_text(encoding="utf-8")
		if code.count(text) != 1:
			raise SystemExit(f"FAIL: {name} has the control's text {code.count(text)} times, not once: {text}")
		(folder / name).write_text(code.replace(text, broken), encoding="utf-8")
	program = folder / (test + (".exe" if os.name == "nt" else ""))
	# glibc's _FORTIFY_SOURCE uses __always_inline, which sdk/tests/mm/host gives Janus's meaning (as sgl_registers.py).
	cmd = [cc, "-std=c11", "-O2", "-U_FORTIFY_SOURCE", "-Wall", "-Wextra", "-Werror", "-o", str(program)]
	for host in HOSTS:
		cmd += ["-I", str(host)]
	cmd += [str(TESTS / test / "main.c"), str(folder / files[0])]
	r = subprocess.run(cmd, capture_output=True, text=True)
	if r.returncode:
		raise SystemExit(f"FAIL: {' '.join(cmd)}\n{(r.stdout + r.stderr)[-3000:]}")
	return program


def run(program, threads, pieces=tuple((k * (VALUES // PIECES), VALUES // PIECES) for k in range(PIECES))):
	"""(values checked, wrong ones, the first wrong one's line or None) over the pieces (first, count), each one a run of
	the program: the 2^32 values if none are given."""

	def piece(words):
		r = subprocess.run([str(program), *map(str, words)], capture_output=True, text=True)
		if r.returncode:
			raise SystemExit(f"FAIL: {program} {words}: exit {r.returncode}\n{r.stderr[-2000:]}")
		lines = r.stdout.splitlines()
		count, wrong = (int(word) for word in lines[0].split())
		return count, wrong, lines[1] if len(lines) > 1 else None

	with ThreadPoolExecutor(threads) as pool:
		results = list(pool.map(piece, pieces))
	return (sum(r[0] for r in results), sum(r[1] for r in results),
		next((r[2] for r in results if r[2]), None))


def main():
	parser = argparse.ArgumentParser(description="gamemath's fix16_sqrt for all 2^32 values on the PC (#927).")
	parser.add_argument("--cc", default=os.environ.get("CC", "gcc"), help="host C compiler, gcc or clang (default gcc)")
	parser.add_argument("--threads", type=int, default=max(1, min(16, (os.cpu_count() or 2) // 2)))
	args = parser.parse_args()

	cc = shutil.which(args.cc)
	if not cc:
		print(f"fix16_sqrt_all.py: {args.cc} not found: --cc names the host's gcc or clang", file=sys.stderr)
		return 2
	# MinGW's gcc finds its own cc1's libraries only with its folder on PATH.
	os.environ["PATH"] = str(Path(cc).parent) + os.pathsep + os.environ.get("PATH", "")

	failed = 0
	with tempfile.TemporaryDirectory(prefix="janus-fix16_sqrt_all-") as base:
		start = time.time()
		count, wrong, first = run(build(cc, Path(base) / "library"), args.threads)
		ok = (count == VALUES) and (wrong == 0)
		failed += not ok
		print(f"{'ok  ' if ok else 'FAIL'} {count} values, {wrong} wrong{f', first {first}' if first else ''}, "
			f"{time.time() - start:.1f} s", flush=True)

		for k, (what, *change) in enumerate(CONTROLS):
			start = time.time()
			count, wrong, first = run(build(cc, Path(base) / f"control{k}", change), args.threads)
			ok = (count == VALUES) and (wrong != 0)
			failed += not ok
			print(f"{'ok  ' if ok else 'FAIL'} control, {what} broken: {wrong} wrong{f', first {first}' if first else ''}, "
				f"{time.time() - start:.1f} s", flush=True)

	print("FAIL" if failed else "ok")
	return 1 if failed else 0


if __name__ == "__main__":
	sys.exit(main())
