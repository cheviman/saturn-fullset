#!/usr/bin/env python3
"""
Name:         fix16_vec_length.py
Description:  gamemath's vector lengths (#1270): fix16_vec2_length, fix16_vec3_length and fix16_vec4_length against the
              exact integer root of the 64-bit sum of the squares, on the PC (the library's own files) and on the
              native emulator (the SH-2's code), with their cycles against the lengths as before #1270.
Version:      0.1.0
Created:      01-01-2027
Modified:     01-01-2027
Author:       Sebastian Toyos

The reference is external: the largest r with r * r <= the sum of the squares, in integers (pc.c's __int128, Python's
math.isqrt). The figures the headers give are the ones this prints.

On the PC (fix16_vec_length/pc.c, the library's files built by the host's compiler):
- the root, __fix16_sqrt_wide, for every V there is (2^31 + 2^30 of them), with its low word at both ends and at one
  value, and around a million squares and every width from 33 to 62 bits;
- each length, over --vectors vectors per size (2, 3, 4) and range of length (under 1.0, to 32.0, to 181.0, to 1000.0,
  to 32767.0, past fix16): the largest error of the length before #1270 (before.h) and of the library's; the library
  must give the exact floor for every vector with a component of 32.0 or more, and the same bits as before for the rest;
- three controls, each of which must fail: the root without its last correction, the root with its distance shifted by
  one bit more, and the length as before #1270 in the library's place.

On the emulator (fix16_vec_length/main.c): the SH-2's lengths of 864 vectors against the same references, and the
cycles of each size and range, before against after. Past 32.0 the library's must take fewer cycles in every pair, and
under it no more than CYCLES_SLACK more (the same path: what is left is where the code landed).

    py sdk/tests/fix16_vec_length.py reference [--keep FOLDER] [--cc gcc] [--threads N] [--vectors N] [emulator options]
"""

import argparse
import math
import os
import shutil
import subprocess
import sys
import tempfile
import time
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

import framecheck
import sci_project

TESTS = Path(__file__).resolve().parent
SDK = TESTS.parent
FIX16 = SDK / "janus" / "libjanus" / "gamemath" / "fix16"
PROJECT = TESTS / "fix16_vec_length"

# The library's files the PC's program builds, copied so that a control changes one.
SOURCES = ("fix16_vec2.c", "fix16_vec3.c", "fix16_vec4.c", "fix16_sqrt.c", "fix16_vec_newton.c", "fix16_str.c")
HEADERS = ("fix16_vec-internal.h", "fix16_sqrt-internal.h", "fix16_sqrt.inc", "fix16_vec_newton.inc")

RANGES = ("under 1.0", "1.0 to 32.0", "32.0 to 181.0", "181.0 to 1000.0", "1000.0 to 32767.0", "past fix16")
SIZES = (2, 3, 4)
# The two ranges whose components are all under 32.0, where nothing may change.
SHORT_RANGES = 2

# The V of the root's exhaustive check, in pieces for the threads.
V_FIRST = 1 << 30
V_LAST = 1 << 32
PIECES = 192

# What the library's length may be off past 32.0 and under it, in steps: the floor, and the floor of the scaled path.
ERROR_LIMIT_LONG = 1.0
ERROR_LIMIT_SHORT = 1.05

# (what is broken, the file, its text, the text that breaks it); "before" is the library's place taken by before.h's.
CONTROLS = (
	("the root's last correction", "fix16_sqrt-internal.h",
		"return result + (((next != 0) && (((uint64_t)next * (uint64_t)next) <= m)) ? 1U : 0U);",
		"return result + ((next + (uint32_t)m) & 0U);"),
	("the distance's shift", "fix16_sqrt-internal.h",
		">> FIX16_SQRT_WIDE_REST_SHIFT);", ">> (FIX16_SQRT_WIDE_REST_SHIFT + 1));"),
	("the length before #1270 in the library's place", None, None, None),
)

# The emulator's disc.
FRAMES = 2600
LAST_LINE = "done"
RECORD_MAGIC = 0x31323730
VEC_COUNT = 48
VECTOR_WORDS = 6
FIX16_MAX = 0x7FFFFFFF
LIMIT_32 = 32 << 16
FRT_DIVISORS = {0: 8, 1: 32, 2: 128}
FRC_WRAP_TICKS = 0x10000
CYCLES_SLACK = 4.0


def build_pc(cc, folder, change=None):
	folder.mkdir()
	for name in SOURCES + HEADERS:
		shutil.copy(FIX16 / name, folder / name)
	if change and change[0]:
		name, text, broken = change
		code = (folder / name).read_text(encoding="utf-8")
		if code.count(text) != 1:
			raise SystemExit(f"FAIL: {name} has the control's text {code.count(text)} times, not once: {text}")
		(folder / name).write_text(code.replace(text, broken), encoding="utf-8")
	program = folder / ("pc.exe" if os.name == "nt" else "pc")
	# glibc's _FORTIFY_SOURCE uses __always_inline, which the PC's sys/cdefs.h replaces (saturn_host.cmake).
	cmd = [cc, "-std=gnu11", "-O2", "-U_FORTIFY_SOURCE", "-Wall", "-Wextra", "-Werror", "-o", str(program),
		"-I", str(SDK / "host" / "include")]
	if os.name == "nt":
		cmd += ["-I", str(SDK / "host" / "include-windows")]
	cmd += ["-I", str(folder), "-I", str(PROJECT), "-idirafter", str(FIX16.parent), str(PROJECT / "pc.c"),
		*(str(folder / name) for name in SOURCES), str(SDK / "host" / "gamemath_host.c"), "-lm"]
	r = subprocess.run(cmd, capture_output=True, text=True)
	if r.returncode:
		raise SystemExit(f"FAIL: {' '.join(cmd)}\n{(r.stdout + r.stderr)[-3000:]}")
	return program


def call(program, words):
	r = subprocess.run([str(program), *map(str, words)], capture_output=True, text=True)
	if r.returncode:
		raise SystemExit(f"FAIL: {program} {words}: exit {r.returncode}\n{r.stderr[-2000:]}")
	return r.stdout.splitlines()


def roots(program, threads):
	"""(values, wrong, the first wrong one's line or None) of every V and the edges."""
	step = (V_LAST - V_FIRST) // PIECES
	words = [("root", V_FIRST + k * step, step) for k in range(PIECES)]
	words += [("edges", seed, 200000) for seed in range(threads)]
	with ThreadPoolExecutor(threads) as pool:
		results = list(pool.map(lambda w: call(program, w), words))
	values = sum(int(r[0].split()[0]) for r in results)
	wrong = sum(int(r[0].split()[1]) for r in results)
	return values, wrong, next((r[1] for r in results if len(r) > 1), None)


def lengths(program, threads, vectors, version):
	"""{(size, range): (count, before's largest error, the library's, wrong, changed, first wrong one)}."""
	jobs = [(size, k) for size in SIZES for k in range(threads)]
	per_job = max(1, vectors // threads)
	with ThreadPoolExecutor(threads) as pool:
		results = list(pool.map(lambda j: (j[0], call(program, ("length", j[0], 1270 + j[1], per_job, version))), jobs))
	table = {}
	for size, lines in results:
		last = None
		for line in lines:
			fields = line.split()
			if fields[0] == "range":
				key = (size, int(fields[1]))
				count, before, library, wrong, changed, first = table.get(key, (0, 0.0, 0.0, 0, 0, None))
				table[key] = (count + int(fields[2]), max(before, float(fields[3])), max(library, float(fields[4])),
					wrong + int(fields[5]), changed + int(fields[6]), first)
				last = key
			elif fields[0] == "wrong" and last:
				count, before, library, wrong, changed, first = table[last]
				table[last] = (count, before, library, wrong, changed, first or line)
	return table


def pc_checks(args, base):
	cc = shutil.which(args.cc)
	if not cc:
		raise SystemExit(f"fix16_vec_length.py: {args.cc} not found: --cc names the host's gcc or clang")
	# MinGW's gcc finds its own cc1's libraries only with its folder on PATH.
	os.environ["PATH"] = str(Path(cc).parent) + os.pathsep + os.environ.get("PATH", "")
	problems = []

	program = build_pc(cc, base / "library")
	start = time.time()
	values, wrong, first = roots(program, args.threads)
	print(f"root: {values} values, {wrong} wrong{f', first {first}' if first else ''}, {time.time() - start:.1f} s",
		flush=True)
	if wrong or values < 3 * (V_LAST - V_FIRST):
		problems.append(f"root: {wrong} wrong of {values}")

	start = time.time()
	table = lengths(program, args.threads, args.vectors, "library")
	print(f"lengths on the PC, largest error in steps of 1/65536 (before #1270 -> now), {time.time() - start:.1f} s")
	for size in SIZES:
		for r, name in enumerate(RANGES):
			count, before, library, wrong, changed, first = table[(size, r)]
			print(f"  vec{size}, {name:18} {count:8} vectors: {before:10.2f} -> {library:5.2f}; not the floor {wrong}, "
				f"changed under 32.0 {changed}{f'; first {first}' if first else ''}")
			limit = ERROR_LIMIT_SHORT if r < SHORT_RANGES + 1 else ERROR_LIMIT_LONG
			if wrong or changed or library > limit:
				problems.append(f"vec{size}, {name}: error {library}, {wrong} not the floor, {changed} changed")

	for k, (what, *change) in enumerate(CONTROLS):
		program = build_pc(cc, base / f"control{k}", change if change[0] else None)
		if change[0]:
			_, wrong, first = roots(program, args.threads)
		else:
			broken = lengths(program, args.threads, args.vectors, "before")
			wrong = sum(entry[3] for entry in broken.values())
			first = next((entry[5] for entry in broken.values() if entry[5]), None)
		print(f"control, {what}: {wrong} wrong{f', first {first}' if first else ''}", flush=True)
		if not wrong:
			problems.append(f"control, {what}: nothing came out wrong")
	return problems


def signed(word):
	return word - (1 << 32) if word & 0x80000000 else word


def check_record(data):
	"""A list of what is wrong in the record of the SH-2's lengths."""
	words = [int.from_bytes(data[i:i + 4], "big") for i in range(0, len(data) & ~3, 4)]
	total = len(SIZES) * len(RANGES) * VEC_COUNT
	if words[0] != RECORD_MAGIC or words[1] != 2 + total * VECTOR_WORDS:
		return [f"the record is not there or not whole: {words[0]:08X} {words[1]}"]
	problems = []
	worst = {}
	at = 2
	for size in SIZES:
		for r, name in enumerate(RANGES):
			for i in range(VEC_COUNT):
				v = [signed(w) for w in words[at:at + 4]]
				got, before = (signed(w) for w in words[at + 4:at + VECTOR_WORDS])
				at += VECTOR_WORDS
				total_sum = sum(c * c for c in v)
				floor = min(math.isqrt(total_sum), FIX16_MAX)
				long_path = max(abs(c) for c in v) >= LIMIT_32
				if long_path != (r >= SHORT_RANGES):
					problems.append(f"vec{size}, {name}, vector {i}: not on the side of 32.0 the range says: {v}")
				if long_path and got != floor:
					problems.append(f"vec{size}, {name}, vector {i} {v}: {got}, not the floor {floor}")
				if not long_path and got != before:
					problems.append(f"vec{size}, {name}, vector {i} {v}: {got}, not as before {before}")
				worst[(size, r)] = max(worst.get((size, r), 0), abs(before - floor))
	print("on the SH-2, before #1270 against the exact floor, largest difference in steps:")
	for size in SIZES:
		print(f"  vec{size}: " + ", ".join(f"{name} {worst[(size, r)]}" for r, name in enumerate(RANGES)))
	return problems[:20]


def report_cost(cost):
	"""Prints the cost of each size and range, before against after, and returns a list of problems."""
	if cost is None or len(cost) < 2:
		return [f"no cost line: {cost}"]
	try:
		cks = int(cost[0])
		passes = [(f.split(":")[0], int(f.split(":")[1]), int(f.split(":")[2])) for f in cost[1:]]
	except (ValueError, IndexError):
		return [f"the cost line is not numbers: {cost}"]
	if cks not in FRT_DIVISORS or any(t >= FRC_WRAP_TICKS for _, _, t in passes):
		return [f"the FRT's clock or a pass's ticks are out: {cost[:4]}"]
	divisor = FRT_DIVISORS[cks]
	empty = [t * divisor / c for name, c, t in passes if name[2] == "e"]
	if len(empty) != 2:
		return ["the cost line has not its two baseline passes"]
	base = min(empty)
	print(f"cycles a call, before #1270 -> now, without the call through the pointer and its loop ({base:.1f}):")
	problems = []
	for size in SIZES:
		for r, name in enumerate(RANGES):
			order = [(n[2], t * divisor / c - base) for n, c, t in passes if n[0] == str(size) and n[1] == str(r)
				and n[2] != "e"]
			pairs = [dict(order[i:i + 2]) for i in range(0, len(order), 2)]
			if len(pairs) != 4 or any(sorted(p) != ["a", "b"] for p in pairs):
				problems.append(f"vec{size}, {name}: the passes are not four pairs: {order}")
				continue
			differences = [p["a"] - p["b"] for p in pairs]
			print(f"  vec{size}, {name:18} {pairs[-1]['b']:6.1f} -> {pairs[-1]['a']:6.1f}; after minus before in each "
				f"pair: {' '.join(f'{d:+.1f}' for d in differences)}")
			if r >= SHORT_RANGES and any(d >= 0 for d in differences):
				problems.append(f"vec{size}, {name}: not faster in every pair")
			if r < SHORT_RANGES and any(d > CYCLES_SLACK for d in differences):
				problems.append(f"vec{size}, {name}: more than {CYCLES_SLACK} cycles slower")
	return problems


def emulator_checks(args, run, base):
	_, entries = sci_project.sdk_folder(args.reference)
	sci_project.build(entries, PROJECT, base)
	cue = base / "build" / "fix16_vec_length.cue"
	if not cue.is_file():
		raise sci_project.ProjectError(f"FAIL: {cue} was not built")
	sci = base / "fix16_vec_length-sci-out.txt"
	code, lines, stderr = framecheck.run_emulator(run, cue, FRAMES, base / "frame.png", None, base / "dump",
		extra_args=["--sci-out", sci, *sci_project.until_args(run, LAST_LINE)])
	if code != 0:
		return [f"the emulator: exit {code}\n" + "\n".join(lines[-10:]) + f"\n{stderr[-2000:]}"]
	text = bytes(b for (_f, cpu, _c, b) in sci_project.parse_sci_out(sci) if cpu == "master").decode("ascii",
		errors="replace")
	if LAST_LINE not in text.splitlines():
		return [f"the program did not reach its end\n{text[-200:]}"]
	cost = next((line.split(" ")[1:] for line in text.splitlines() if line.startswith("cost ")), None)
	return check_record((base / "dump" / "vdp2-vram.bin").read_bytes()) + report_cost(cost)


def main():
	parser = argparse.ArgumentParser(description="gamemath's vector lengths against the exact integer root (#1270).")
	parser.add_argument("reference", help="the repository's build of the sdk (its CMakeCache.txt)")
	parser.add_argument("--keep", metavar="FOLDER", help="build and run in this folder and keep it")
	parser.add_argument("--cc", default=os.environ.get("CC", "gcc"), help="host C compiler, gcc or clang (default gcc)")
	parser.add_argument("--threads", type=int, default=max(1, min(16, (os.cpu_count() or 2) // 2)))
	parser.add_argument("--vectors", type=int, default=2000000, help="vectors per size and range on the PC")
	parser.add_argument("--no-pc", action="store_true", help="only the emulator's disc")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()
	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(f"fix16_vec_length.py: {e}")
		return 2
	print(f"emulator: {run}")
	if run.kind != "native":
		print("fix16_vec_length.py: --sci-out is the native emulator's (chevoz_headless, #149)", file=sys.stderr)
		return 2

	base = None
	try:
		base = sci_project.folder(args.keep, "janus-fix16_vec_length-")
		problems = []
		if not args.no_pc:
			pc = base / "pc"
			shutil.rmtree(pc, ignore_errors=True)
			pc.mkdir()
			problems += pc_checks(args, pc)
		problems += emulator_checks(args, run, base)
	except (sci_project.ProjectError, OSError, ValueError) as e:
		print(e)
		return 1
	finally:
		if base is not None:
			sci_project.remove(args.keep, base)

	for problem in problems:
		print(f"FAIL {problem}")
	if problems:
		print(f"FAIL {len(problems)} problems")
		return 1
	print("ok")
	return 0


if __name__ == "__main__":
	sys.exit(main())
