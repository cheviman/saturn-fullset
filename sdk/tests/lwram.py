#!/usr/bin/env python3
"""
Name:         lwram.py
Description:  Builds sdk/tests/lwram and runs its discs on the native emulator (#39): the low work RAM allocator
              gives out blocks, and this script checks that the blocks are in the pool, that the patterns hold, and
              that the control on malloc fails exactly the checks that need low work RAM.
Version:      0.2.3
Created:      25-11-2026
Modified:     16-12-2026 (0.2.3: frames counted from power on with the console drive's boot, #832),
              09-12-2026 (0.2.2: the tree's Janus, buildtree.janus_args, #622)
Author:       Sebastian Toyos

Why it is built this way (#39): the reference is external: TLSF's own layout read from tlsf.c and the block sizes
from lwram_test.h, not what a run once gave; the control is the same program on malloc, whose blocks are in high
work RAM, so the six checks that need low work RAM must fail and the rest pass. The below disc (#218) is the test
with its master's stack at the top of low work RAM and a size smaller than it: the same twelve checks, against a
heap that ends at the stack's end, whose fills hold fewer blocks than the whole MB's. The stack disc proves a
program whose stack is all of low work RAM gets no heap and still finishes.

    py sdk/tests/lwram.py <repository's build of the sdk> [--emulator native|htmlsaturn|PATH] [--config INI]
        [--bios us|eur|jp|PATH] [--bios-dir DIR] [--keep <folder>] [--control malloc]

The sdk, the toolchain and the other settings come from the reference's CMakeCache.txt, so the project is built as
the reference was. The cmake to run is the one that configured the reference (its CMAKE_COMMAND): the first cmake
on PATH may be another one, such as an MSYS2 cmake that can't read Windows paths. CMAKE in the environment
overrides it.
"""

import argparse
import os
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

import buildlog
import buildtree
import framecheck


# 512 KB, the size of vdp2-vram.bin in the dump.
VDP2_VRAM_SIZE = 0x80000

# The program has run by then: a disc's program starts near frame 855 and waits LWRAM_WAIT_FRAMES frames.
FRAMES = 1680

# Low work RAM's base and size (map.h's LWRAM and LWRAM_SIZE).
LWRAM_BASE = 0x00200000
LWRAM_SIZE = 0x00100000

# High work RAM's base and size (map.h's HWRAM and HWRAM_SIZE).
HWRAM_BASE = 0x06000000
HWRAM_SIZE = 0x00100000


def read_cache(cache):
	"""The entries of a CMakeCache.txt as a dict, skipping comment lines."""
	entries = {}
	for line in cache.read_text(encoding="utf-8", errors="replace").splitlines():
		if line.startswith("#") or line.startswith("//"):
			continue
		if "=" not in line or ":" not in line.split("=", 1)[0]:
			continue
		name, value = line.split("=", 1)
		entries[name.split(":", 1)[0]] = value
	return entries


def read_header(header):
	"""The LWRAM_ defines of lwram_test.h as a dict, resolving names recursively. Raises ValueError naming what is
	missing."""
	text = header.read_text(encoding="utf-8", errors="replace")
	raw = {}
	for line in text.splitlines():
		# Strip both comment styles so the value is clean.
		line = re.sub(r'//.*', '', line)
		line = re.sub(r'/\*.*?\*/', '', line)
		match = re.match(r'#define\s+(LWRAM_\w+)\s+(.*)', line)
		if match:
			name = match.group(1)
			value = match.group(2).strip()
			# Skip function-like macros: the name is followed by (.
			if value.startswith("("):
				continue
			if value and not value.startswith('"'):
				raw[name] = value

	def resolve(name, depth=0):
		if depth > 32:
			raise ValueError(f"cycle in {name}")
		if name not in raw:
			raise ValueError(f"{name} not in {header}")
		value = raw[name]
		# Strip the UL suffix: after a digit there is no word boundary, so it is matched by what precedes it.
		value = re.sub(r'(?<=[0-9A-Fa-f])UL\b', '', value)
		# Parenthesised expression: resolve names inside, then evaluate.
		if value.startswith("(") and value.endswith(")"):
			inner = value[1:-1]
			def repl(m):
				return str(resolve(m.group(0), depth + 1))
			inner = re.sub(r'LWRAM_\w+', repl, inner)
			return eval(inner, {"__builtins__": {}}, {})
		# Hex.
		if value.startswith("0x") or value.startswith("0X"):
			return int(value, 16)
		# Decimal.
		if re.match(r'^\d+$', value):
			return int(value)
		# A name of another LWRAM_ define.
		if re.match(r'^LWRAM_\w+$', value):
			return resolve(value, depth + 1)
		raise ValueError(f"cannot resolve {name} = {value}")

	entries = {}
	for name in raw:
		entries[name] = resolve(name)
	return entries


def read_tlsf(path):
	"""TLSF's constants from tlsf.c, for the 32-bit CPU: SL_INDEX_COUNT_LOG2, ALIGN_SIZE_LOG2 and FL_INDEX_MAX from
	the #else branches. Raises ValueError naming what is missing."""
	text = path.read_text(encoding="utf-8", errors="replace")
	# SL_INDEX_COUNT_LOG2 has one value.
	match = re.search(r'SL_INDEX_COUNT_LOG2\s*=\s*(\d+)', text)
	if not match:
		raise ValueError(f"SL_INDEX_COUNT_LOG2 not in {path}")
	sl_index_count_log2 = int(match.group(1))
	# ALIGN_SIZE_LOG2 and FL_INDEX_MAX: the second occurrence is the 32-bit one (the first is the 64-bit one).
	align_matches = re.findall(r'ALIGN_SIZE_LOG2\s*=\s*(\d+)', text)
	if len(align_matches) < 2:
		raise ValueError(f"ALIGN_SIZE_LOG2 not in {path}")
	align_size_log2 = int(align_matches[1])
	fl_matches = re.findall(r'FL_INDEX_MAX\s*=\s*(\d+)', text)
	if len(fl_matches) < 2:
		raise ValueError(f"FL_INDEX_MAX not in {path}")
	fl_index_max = int(fl_matches[1])
	return sl_index_count_log2, align_size_log2, fl_index_max


def run_case(run, cue, base, name, extra_args, offset, record_words):
	"""Runs the disc once: (code, stdout lines, stderr, the record, or None when the dump has no VDP2 VRAM)."""
	out = base / f"run-{name}"
	out.mkdir(parents=True, exist_ok=True)
	code, lines, stderr = framecheck.run_emulator(run, cue, FRAMES, out / "frame.png", None, out / "dump",
		extra_args=extra_args)
	dump_path = out / "dump" / "vdp2-vram.bin"
	if not dump_path.is_file():
		return code, lines, stderr, None
	dump = dump_path.read_bytes()
	if len(dump) != VDP2_VRAM_SIZE:
		return code, lines, stderr, None
	record = dump[offset:offset + record_words * 4]
	if len(record) != record_words * 4:
		return code, lines, stderr, None
	words = []
	for i in range(record_words):
		words.append(int.from_bytes(record[i * 4:(i + 1) * 4], "big"))
	return code, lines, stderr, words


def main():
	parser = argparse.ArgumentParser(description="The low work RAM allocator's test (#39): the blocks it gives and "
		"where they are.")
	parser.add_argument("build", help="the repository's build of the sdk (its CMakeCache.txt)")
	parser.add_argument("--keep", metavar="FOLDER", help="build and run in this folder and keep it")
	parser.add_argument("--control", choices=["malloc"],
		help="malloc: the control of #39, the same program on malloc; the six checks that need low work RAM must "
		"FAIL")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()
	keep = Path(args.keep).resolve() if args.keep else None
	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(f"lwram: {e}")
		return 2
	print(f"emulator: {run}")

	cache = Path(args.build).resolve() / "CMakeCache.txt"
	if not cache.is_file():
		print(f"not found: {cache}")
		return 1
	entries = read_cache(cache)

	# The sdk folder comes from the build's own cache, never from this file's location.
	for name in ("CMAKE_HOME_DIRECTORY", "CMAKE_TOOLCHAIN_FILE", "CMAKE_GENERATOR"):
		if not entries.get(name):
			print(f"FAIL: {name} not in CMakeCache.txt")
			return 1
	sdk = Path(entries["CMAKE_HOME_DIRECTORY"])
	project = sdk / "tests" / "lwram"
	header = project / "lwram_test.h"
	if not header.is_file():
		print(f"not found: {header}")
		return 1
	try:
		h = read_header(header)
	except ValueError as e:
		print(f"FAIL: {e}")
		return 1

	# TLSF's layout, read from tlsf.c itself.
	tlsf_path = sdk / "janus" / "libjanus" / "kernel" / "mm" / "tlsf.c"
	if not tlsf_path.is_file():
		print(f"not found: {tlsf_path}")
		return 1
	try:
		sl_index_count_log2, align_size_log2, fl_index_max = read_tlsf(tlsf_path)
	except ValueError as e:
		print(f"FAIL: {e}")
		return 1
	fl_index_shift = sl_index_count_log2 + align_size_log2
	fl_index_count = fl_index_max - fl_index_shift + 1
	sl_index_count = 1 << sl_index_count_log2
	align_size = 1 << align_size_log2
	# On the SH-2 a pointer and a size_t are 4 bytes: block_header_t is 16 bytes, the header overhead of a block
	# is 4.
	tlsf_size = 16 + 4 + 4 * fl_index_count + 4 * fl_index_count * sl_index_count
	fill_size = h["LWRAM_FILL_SIZE"]

	def layout(heap_bytes):
		"""A heap of heap_bytes from LWRAM(0): (heap_bytes, the pool's bytes, how many fill blocks it holds)."""
		# The pool is what follows the control: tlsf_pool_overhead is 2 headers.
		pool_bytes = (heap_bytes - tlsf_size - 8) & ~(align_size - 1)
		# The fill's capacity: TLSF's mapping_search rounds a request up to its class before looking for a block.
		remaining = pool_bytes
		capacity = 0
		while remaining >= fill_size + ((1 << (fill_size.bit_length() - 1 - sl_index_count_log2)) - 1):
			capacity += 1
			remaining -= fill_size + 4
		return heap_bytes, pool_bytes, capacity

	# lwram's heap is the whole MB; lwram_below's ends at its master's stack's end, the stack's top less its size
	# (#218, lwram_test.h's LWRAM_STACK_TOP and LWRAM_BELOW_STACK_SIZE, which CMakeLists.txt gives the disc).
	whole = layout(LWRAM_SIZE)
	below = layout(h["LWRAM_STACK_TOP"] - h["LWRAM_BELOW_STACK_SIZE"] - LWRAM_BASE)
	for label, (heap_bytes, pool_bytes, capacity) in (("whole MB", whole), ("below the stack", below)):
		print(f"tlsf {label}: heap {heap_bytes} bytes, control {tlsf_size}, pool {pool_bytes}, "
			f"{capacity} blocks of 64 KB")

	cmake = os.environ.get("CMAKE") or entries.get("CMAKE_COMMAND") or "cmake"

	base = keep if keep else Path(tempfile.mkdtemp(prefix="janus-lwram-"))
	base.mkdir(parents=True, exist_ok=True)
	try:
		configure = [cmake, "-S", str(project), "-B", str(base / "build"),
			"-G", entries["CMAKE_GENERATOR"],
			"--toolchain", entries["CMAKE_TOOLCHAIN_FILE"],
			f"-DSATURN_SDK={sdk.as_posix()}",
			"-DSATURN_BUILD_SAMPLES=OFF", "-DSATURN_BUILD_TESTS=OFF"]
		for name in ("CMAKE_MAKE_PROGRAM", "CMAKE_BUILD_TYPE", "SATURN_HOST_TOOLS", "SATURN_TOOLCHAIN", "LIBYAUL_IP_DIR"):
			if entries.get(name):
				configure.append(f"-D{name}={entries[name]}")
		# The reference tree's Janus, built once per tree, unless these options change it (#622).
		configure += buildtree.janus_args(entries["CMAKE_CACHEFILE_DIR"], configure)
		for cmd in (configure, [cmake, "--build", str(base / "build")]):
			r = subprocess.run(cmd, capture_output=True, text=True)
			if r.returncode:
				print(buildlog.command_failure(cmd, r))
				return 1

		offset = h["LWRAM_RECORD_OFFSET"]
		record_words = h["LWRAM_RECORD_WORDS"]
		done_marker = h["LWRAM_DONE"]
		w_present = h["LWRAM_W_PRESENT"]
		w_tlsf_size = h["LWRAM_W_TLSF_SIZE"]
		w_block = h["LWRAM_W_BLOCK"]
		w_realloc_old = h["LWRAM_W_REALLOC_OLD"]
		w_realloc_kept = h["LWRAM_W_REALLOC_KEPT"]
		w_bad = h["LWRAM_W_BAD"]
		w_walk_entries = h["LWRAM_W_WALK_ENTRIES"]
		w_walk_used = h["LWRAM_W_WALK_USED"]
		w_walk_used_bytes = h["LWRAM_W_WALK_USED_BYTES"]
		w_walk_free_bytes = h["LWRAM_W_WALK_FREE_BYTES"]
		w_walk_found = h["LWRAM_W_WALK_FOUND"]
		w_fill1_count = h["LWRAM_W_FILL1_COUNT"]
		w_fill1_in = h["LWRAM_W_FILL1_IN"]
		w_fill2_count = h["LWRAM_W_FILL2_COUNT"]
		w_fill2_in = h["LWRAM_W_FILL2_IN"]
		w_fill2_same = h["LWRAM_W_FILL2_SAME"]
		w_malloc = h["LWRAM_W_MALLOC"]
		w_nulls = h["LWRAM_W_NULLS"]
		w_done = h["LWRAM_W_DONE"]

		# The block sizes, in order: 0-8 from lwram_malloc, 9-10 from lwram_memalign, 11 the realloc'd one.
		malloc_blocks = h["LWRAM_MALLOC_BLOCKS"]
		realloc_block = h["LWRAM_REALLOC_BLOCK"]
		blocks = h["LWRAM_BLOCKS"]
		sizes = []
		for i in range(malloc_blocks):
			sizes.append(h[f"LWRAM_SIZE_{i}"])
		sizes.append(h["LWRAM_ALIGNED_SIZE_0"])
		sizes.append(h["LWRAM_ALIGNED_SIZE_1"])
		sizes.append(h["LWRAM_REALLOC_TO"])

		def check_blocks(record, heap):
			"""The twelve checks on a record, against heap, layout()'s answer: a list of (name, passed, detail)."""
			heap_bytes, pool_bytes, fill_capacity = heap
			checks = []
			pool_start = LWRAM_BASE + tlsf_size
			pool_end = LWRAM_BASE + heap_bytes
			hwram_end = HWRAM_BASE + HWRAM_SIZE

			# blocks_in_lwram: blocks 0-8 in the pool.
			ok = True
			detail = []
			for i in range(malloc_blocks):
				addr = record[w_block + i]
				if not (pool_start <= addr and addr + sizes[i] <= pool_end):
					ok = False
					detail.append(f"block {i} at 0x{addr:08X}")
			checks.append(("blocks_in_lwram", ok, "all in the pool" if ok else "not in the pool: " + ", ".join(detail)))

			# aligned_in_lwram: blocks 9 and 10 in the pool.
			ok = True
			detail = []
			for i in (malloc_blocks, malloc_blocks + 1):
				addr = record[w_block + i]
				if not (pool_start <= addr and addr + sizes[i] <= pool_end):
					ok = False
					detail.append(f"block {i} at 0x{addr:08X}")
			checks.append(("aligned_in_lwram", ok, "both in the pool" if ok else "not in the pool: " + ", ".join(detail)))

			# realloc_in_lwram: block 11 and REALLOC_OLD in the pool.
			ok = True
			detail = []
			addr = record[w_block + realloc_block]
			if not (pool_start <= addr and addr + sizes[realloc_block] <= pool_end):
				ok = False
				detail.append(f"block {realloc_block} at 0x{addr:08X}")
			old = record[w_realloc_old]
			if not (pool_start <= old and old + h["LWRAM_REALLOC_FROM"] <= pool_end):
				ok = False
				detail.append(f"realloc old at 0x{old:08X}")
			checks.append(("realloc_in_lwram", ok, "both in the pool" if ok else "not in the pool: " + ", ".join(detail)))

			# walk: TLSF_SIZE equals tlsf_size, WALK_USED is 12, WALK_FOUND is 12, WALK_ENTRIES >= 1, and the
			# bytes add up.
			ok = (record[w_tlsf_size] == tlsf_size
				and record[w_walk_used] == blocks
				and record[w_walk_found] == blocks
				and record[w_walk_entries] >= 1
				and record[w_walk_used_bytes] + record[w_walk_free_bytes] + 4 * (record[w_walk_entries] - 1) == pool_bytes)
			detail = (f"tlsf_size 0x{record[w_tlsf_size]:08X} (want 0x{tlsf_size:08X}), used "
				f"{record[w_walk_used]}, found {record[w_walk_found]}, entries {record[w_walk_entries]}, "
				f"bytes {record[w_walk_used_bytes]} + {record[w_walk_free_bytes]} + 4 * "
				f"{record[w_walk_entries] - 1}")
			checks.append(("walk", ok, detail))

			# fill_first: FILL1_COUNT and FILL1_IN equal the capacity.
			ok = (record[w_fill1_count] == fill_capacity and record[w_fill1_in] == fill_capacity)
			detail = f"count {record[w_fill1_count]}, in {record[w_fill1_in]} (want {fill_capacity})"
			checks.append(("fill_first", ok, detail))

			# fill_second: FILL2_COUNT, FILL2_IN and FILL2_SAME equal the capacity.
			ok = (record[w_fill2_count] == fill_capacity and record[w_fill2_in] == fill_capacity
				and record[w_fill2_same] == fill_capacity)
			detail = (f"count {record[w_fill2_count]}, in {record[w_fill2_in]}, same "
				f"{record[w_fill2_same]} (want {fill_capacity})")
			checks.append(("fill_second", ok, detail))

			# present: PRESENT is 1.
			ok = record[w_present] == 1
			detail = f"present {record[w_present]}"
			checks.append(("present", ok, detail))

			# aligned_apart: every block non-zero and 4-aligned, block 9 a multiple of LWRAM_ALIGN_0, block 10 of
			# LWRAM_ALIGN_1, and no two blocks overlap.
			ok = True
			detail = []
			for i in range(blocks):
				addr = record[w_block + i]
				if addr == 0 or addr % 4 != 0:
					ok = False
					detail.append(f"block {i} at 0x{addr:08X}")
			if record[w_block + malloc_blocks] % h["LWRAM_ALIGN_0"] != 0:
				ok = False
				detail.append(f"block {malloc_blocks} not aligned to {h['LWRAM_ALIGN_0']}")
			if record[w_block + malloc_blocks + 1] % h["LWRAM_ALIGN_1"] != 0:
				ok = False
				detail.append(f"block {malloc_blocks + 1} not aligned to {h['LWRAM_ALIGN_1']}")
			for i in range(blocks):
				for j in range(i + 1, blocks):
					a1 = record[w_block + i]
					b1 = a1 + sizes[i]
					a2 = record[w_block + j]
					b2 = a2 + sizes[j]
					if a1 < b2 and a2 < b1:
						ok = False
						detail.append(f"blocks {i} and {j} overlap")
			checks.append(("aligned_apart", ok, "all apart" if ok else ", ".join(detail)))

			# patterns: the twelve BAD words are 0.
			ok = all(record[w_bad + i] == 0 for i in range(blocks))
			bad = [i for i in range(blocks) if record[w_bad + i] != 0]
			detail = "all 0" if ok else "bad blocks: " + ", ".join(str(i) for i in bad)
			checks.append(("patterns", ok, detail))

			# realloc_keeps: REALLOC_KEPT is 0.
			ok = record[w_realloc_kept] == 0
			detail = f"kept {record[w_realloc_kept]}"
			checks.append(("realloc_keeps", ok, detail))

			# malloc_hwram: MALLOC is in HWRAM.
			addr = record[w_malloc]
			ok = HWRAM_BASE <= addr < hwram_end
			detail = f"malloc at 0x{addr:08X}"
			checks.append(("malloc_hwram", ok, detail))

			# done: DONE equals LWRAM_DONE.
			ok = record[w_done] == done_marker
			detail = f"done 0x{record[w_done]:08X} (want 0x{done_marker:08X})"
			checks.append(("done", ok, detail))

			return checks

		def run_and_check(disc_name, name, heap):
			"""Runs the disc and returns (checks, error) where error is a string or None."""
			cue = base / "build" / f"{disc_name}.cue"
			if not cue.is_file():
				return None, f"{cue} was not built"
			code, lines, stderr, record = run_case(run, cue, base, name, [], offset, record_words)
			if code not in (0, 1):
				return None, (f"{run.kind} on {cue.name}, {FRAMES} frames (exit {code})\n"
					+ "\n".join(lines) + f"\n{stderr[-2000:]}")
			if record is None:
				return None, f"no vdp2-vram.bin of {VDP2_VRAM_SIZE} bytes in the dump"
			return check_blocks(record, heap), None

		if args.control:
			# The control: run lwram_control_malloc only; the six that need low work RAM must fail, the other six
			# must pass.
			lwram_checks, error = run_and_check("lwram_control_malloc", "control", whole)
			if error:
				print(f"FAIL: {error}")
				return 1
			lwram_names = {"blocks_in_lwram", "aligned_in_lwram", "realloc_in_lwram", "walk", "fill_first",
				"fill_second"}
			other_names = {"present", "aligned_apart", "patterns", "realloc_keeps", "malloc_hwram", "done"}
			lwram_failed = 0
			lwram_passed = 0
			other_failed = 0
			other_passed = 0
			for name, passed, detail in lwram_checks:
				if name in lwram_names:
					if passed:
						lwram_passed += 1
					else:
						lwram_failed += 1
				else:
					if passed:
						other_passed += 1
					else:
						other_failed += 1
				status = "PASS" if passed else "FAIL"
				print(f"{status} {name}: {detail}")
			if lwram_failed == 6 and other_passed == 6:
				print("control: the six low work RAM checks failed, the other six passed")
				return 0
			else:
				print(f"control: lwram checks failed {lwram_failed} of 6, other checks passed {other_passed} of 6")
				return 1
		else:
			# Run lwram, lwram_below and lwram_stack; exit 0 when all twenty-seven pass.
			lwram_checks, error = run_and_check("lwram", "main", whole)
			if error:
				print(f"FAIL: {error}")
				return 1
			# lwram_below's twelve, against the heap below its master's stack (#218): its blocks and fills must stay
			# under the stack's end, and a heap over the whole MB fails its fills.
			below_checks, error = run_and_check("lwram_below", "below", below)
			if error:
				print(f"FAIL: {error}")
				return 1
			# The stack disc's checks, on its own record: PRESENT is 0, NULLS is 4, DONE equals LWRAM_DONE. Its program
			# takes none of the twelve blocks, so the block checks don't apply to it.
			stack_record = None
			cue = base / "build" / "lwram_stack.cue"
			if cue.is_file():
				code, lines, stderr, stack_record = run_case(run, cue, base, "stack", [], offset, record_words)

			all_checks = []
			for name, passed, detail in lwram_checks:
				all_checks.append((name, passed, detail))
			for name, passed, detail in below_checks:
				all_checks.append((f"below_{name}", passed, detail))
			if stack_record is not None:
				all_checks.append(("stack_no_heap", stack_record[w_present] == 0,
					f"present {stack_record[w_present]}"))
				all_checks.append(("stack_nulls", stack_record[w_nulls] == 4,
					f"nulls {stack_record[w_nulls]}"))
				all_checks.append(("stack_done", stack_record[w_done] == done_marker,
					f"done 0x{stack_record[w_done]:08X} (want 0x{done_marker:08X})"))
			else:
				all_checks.append(("stack_no_heap", False, "no record"))
				all_checks.append(("stack_nulls", False, "no record"))
				all_checks.append(("stack_done", False, "no record"))

			passed = 0
			for name, p, detail in all_checks:
				status = "PASS" if p else "FAIL"
				print(f"{status} {name}: {detail}")
				if p:
					passed += 1
			print(f"passed: {passed} of 27")
			if passed == 27:
				return 0
			return 1
	finally:
		if not keep:
			shutil.rmtree(base, ignore_errors=True)


if __name__ == "__main__":
	sys.exit(main())
