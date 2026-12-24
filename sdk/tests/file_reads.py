#!/usr/bin/env python3
"""
Name:         file_reads.py
Description:  The file reads test (#911) on the native emulator: writes PATTERN.BIN and the control's copy, builds
              sdk/tests/file_reads's two discs, runs them with the 4 MB RAM cartridge and checks every read's line,
              the Plays each read sent and the control's failures.
Version:      0.2.0
Created:      21-12-2026
Modified:     24-12-2026 (0.2.0: a file read in order is one Play, whatever the pieces, #1023)
Author:       Sebastian Toyos

Why it is built this way (issue #911): the judge of the bytes is main.c's own check against the pattern; the judge of
the commands is a model, from their sources, of the two layers a read goes through: picolibc 1.8.12's stdio buffer
(with or without fast-bufio, #917) over libc/sys/file.c's read() before and after #911, so the same discs built on the
SDK before it (--control) must show one Play for each sector the buffer doesn't hold. The model gives the Plays the
native measured in all four (picolibc as built and with fast-bufio's fread linked in, read() before and after). The
control disc proves a wrong byte is seen by exactly the reads that cover it. The first drafts of this script and of
its model were the local worker's, reviewed.
"""

import argparse
import os
import re
import shutil
import statistics
import subprocess
import sys
import tempfile
from pathlib import Path

import buildlog
import buildtree
import framecheck
import sci_project
from sci_out import parse_sci_out, read_cache
from sh2_cache import read_header


# The longest run: the whole file in 1,385 Plays on the console's drive, 184.7 s on the native (about 11,100 fields)
# after the boot's 855; a run stops at the summary line before this.
FRAMES = 20000

# The 4 MB RAM cartridge the whole file is read into, as the port's.
CART = "ram-4m"

CHECKS = [
	("FR_CHECK_ONE", "one byte"),
	("FR_CHECK_PART", "part of a sector"),
	("FR_CHECK_ACROSS", "across a sector's end"),
	("FR_CHECK_WHOLE", "whole sectors"),
	("FR_CHECK_RECORD", "a record"),
	("FR_CHECK_ODD", "into an odd address"),
	("FR_CHECK_ODD_WHOLE", "whole sectors into an odd address"),
	("FR_CHECK_TURNS", "reads in turns"),
	("FR_CHECK_END", "the file's end"),
	("FR_CHECK_HOOK", "with a read hook"),
	("FR_CHECK_BUFFERED", "within the buffer's sector"),
	("FR_CHECK_ALL", "the whole file"),
	("FR_CHECK_PLACES", "places"),
]

CHECK_RE = re.compile(r"^(ok|FAIL) (\d+) (.+?)(?:: (.*))?$")
TIME_ALL_RE = re.compile(r"^time all (\d+) us$")
TIME_PLACE_RE = re.compile(r"^time place (\d+) at (\d+): (\d+) us$")
HOOK_RE = re.compile(r"^hook calls (\d+)$")
SUMMARY_RE = re.compile(r"^file_reads: (\d+) of (\d+)$")


def pattern(h):
	"""The file's bytes: for sector k from 0 and word i from 0 to FR_SECTOR_WORDS - 1, the word
	FR_TAG | (k << FR_TAG_SECTOR_SHIFT) | i as 4 bytes big-endian, until FR_FILE_SIZE bytes; cut to that size.
	The words are taken one by one, not a sector at a time, so the file's last word is the one that ends at
	FR_FILE_SIZE - 1 and not the last whole word of a sector."""
	words = h["FR_FILE_SIZE"] // 4
	buf = bytearray()
	for w in range(words):
		word = h["FR_TAG"] | ((w // h["FR_SECTOR_WORDS"]) << h["FR_TAG_SECTOR_SHIFT"]) | (w % h["FR_SECTOR_WORDS"])
		buf.extend(word.to_bytes(4, "big"))
	return bytes(buf)


def places(h):
	"""The FR_PLACES_COUNT places from the LCG: x = x * FR_LCG_A + FR_LCG_C (32 bits) from FR_LCG_SEED,
	each place x % (FR_FILE_SIZE - FR_PLACES_LENGTH)."""
	x = h["FR_LCG_SEED"]
	result = []
	for _ in range(h["FR_PLACES_COUNT"]):
		x = (x * h["FR_LCG_A"] + h["FR_LCG_C"]) & 0xFFFFFFFF
		result.append(x % (h["FR_FILE_SIZE"] - h["FR_PLACES_LENGTH"]))
	return result


def reads(h):
	"""The program's reads in order, as a list of (check_number, at, length, hooked)."""
	r = []
	for name, _ in CHECKS:
		n = h[name]
		if name == "FR_CHECK_ONE":
			r.append((n, h["FR_ONE_AT"], h["FR_ONE_LENGTH"], False))
		elif name == "FR_CHECK_PART":
			r.append((n, h["FR_PART_AT"], h["FR_PART_LENGTH"], False))
		elif name == "FR_CHECK_ACROSS":
			r.append((n, h["FR_ACROSS_AT"], h["FR_ACROSS_LENGTH"], False))
		elif name == "FR_CHECK_WHOLE":
			r.append((n, h["FR_WHOLE_AT"], h["FR_WHOLE_LENGTH"], False))
		elif name == "FR_CHECK_RECORD":
			r.append((n, h["FR_RECORD_AT"], h["FR_RECORD_LENGTH"], False))
		elif name == "FR_CHECK_ODD":
			r.append((n, h["FR_ODD_AT"], h["FR_ODD_LENGTH"], False))
		elif name == "FR_CHECK_ODD_WHOLE":
			r.append((n, h["FR_ODD_WHOLE_AT"], h["FR_ODD_WHOLE_LENGTH"], False))
		elif name == "FR_CHECK_TURNS":
			for i in range(h["FR_TURNS_COUNT"]):
				r.append((n, h["FR_TURNS_AT"] + i * h["FR_TURNS_LENGTH"], h["FR_TURNS_LENGTH"], False))
		elif name == "FR_CHECK_END":
			# One read at FR_FILE_SIZE - FR_END_BEFORE of FR_END_BEFORE; the second read gets none and is left out.
			r.append((n, h["FR_FILE_SIZE"] - h["FR_END_BEFORE"], h["FR_END_BEFORE"], False))
		elif name == "FR_CHECK_HOOK":
			r.append((n, h["FR_HOOK_AT"], h["FR_HOOK_LENGTH"], True))
		elif name == "FR_CHECK_BUFFERED":
			r.append((n, h["FR_BUFFERED_AT"], h["FR_BUFFERED_LENGTH"], False))
			r.append((n, h["FR_BUFFERED_AT"] + h["FR_BUFFERED_STEP"], h["FR_BUFFERED_LENGTH"], False))
		elif name == "FR_CHECK_ALL":
			r.append((n, 0, h["FR_FILE_SIZE"], False))
		elif name == "FR_CHECK_PLACES":
			for at in places(h):
				r.append((n, at, h["FR_PLACES_LENGTH"], False))
	return r


def ops(h):
	"""The program's operations in order, as (mark, hooked, op, value): "seek" with the position,
	"fread" with the byte count. The mark is the check's number, hooked only for FR_CHECK_HOOK."""
	r = []
	for name, _ in CHECKS:
		m = h[name]
		hooked = name == "FR_CHECK_HOOK"
		if name == "FR_CHECK_ONE":
			r.append((m, hooked, "seek", h["FR_ONE_AT"]))
			r.append((m, hooked, "fread", h["FR_ONE_LENGTH"]))
		elif name == "FR_CHECK_PART":
			r.append((m, hooked, "seek", h["FR_PART_AT"]))
			r.append((m, hooked, "fread", h["FR_PART_LENGTH"]))
		elif name == "FR_CHECK_ACROSS":
			r.append((m, hooked, "seek", h["FR_ACROSS_AT"]))
			r.append((m, hooked, "fread", h["FR_ACROSS_LENGTH"]))
		elif name == "FR_CHECK_WHOLE":
			r.append((m, hooked, "seek", h["FR_WHOLE_AT"]))
			r.append((m, hooked, "fread", h["FR_WHOLE_LENGTH"]))
		elif name == "FR_CHECK_RECORD":
			r.append((m, hooked, "seek", h["FR_RECORD_AT"]))
			r.append((m, hooked, "fread", h["FR_RECORD_LENGTH"]))
		elif name == "FR_CHECK_ODD":
			r.append((m, hooked, "seek", h["FR_ODD_AT"]))
			r.append((m, hooked, "fread", h["FR_ODD_LENGTH"]))
		elif name == "FR_CHECK_ODD_WHOLE":
			r.append((m, hooked, "seek", h["FR_ODD_WHOLE_AT"]))
			r.append((m, hooked, "fread", h["FR_ODD_WHOLE_LENGTH"]))
		elif name == "FR_CHECK_TURNS":
			# main.c's _read() seeks before each turn, to where the last one ended.
			for i in range(h["FR_TURNS_COUNT"]):
				r.append((m, hooked, "seek", h["FR_TURNS_AT"] + i * h["FR_TURNS_LENGTH"]))
				r.append((m, hooked, "fread", h["FR_TURNS_LENGTH"]))
		elif name == "FR_CHECK_END":
			r.append((m, hooked, "seek", h["FR_FILE_SIZE"] - h["FR_END_BEFORE"]))
			r.append((m, hooked, "fread", h["FR_END_ASKED"]))
			r.append((m, hooked, "fread", h["FR_END_ASKED"]))
		elif name == "FR_CHECK_HOOK":
			r.append((m, hooked, "seek", h["FR_HOOK_AT"]))
			r.append((m, hooked, "fread", h["FR_HOOK_LENGTH"]))
		elif name == "FR_CHECK_BUFFERED":
			r.append((m, hooked, "seek", h["FR_BUFFERED_AT"]))
			r.append((m, hooked, "fread", h["FR_BUFFERED_LENGTH"]))
			r.append((m, hooked, "seek", h["FR_BUFFERED_AT"] + h["FR_BUFFERED_STEP"]))
			r.append((m, hooked, "fread", h["FR_BUFFERED_LENGTH"]))
		elif name == "FR_CHECK_ALL":
			r.append((m, hooked, "seek", 0))
			r.append((m, hooked, "fread", h["FR_FILE_SIZE"]))
		elif name == "FR_CHECK_PLACES":
			for at in places(h):
				r.append((m, hooked, "seek", at))
				r.append((m, hooked, "fread", h["FR_PLACES_LENGTH"]))
	return r


def plays_model(h, after, fast):
	"""Runs ops(h) through two layers and returns (plays, hook_calls): plays a dict mark -> number of Plays,
	only marks with at least one, hook_calls an int. The lower layer is libc/sys/file.c's read(): after #911 (after)
	one Play for the sectors the file's buffered sector doesn't hold (with a read hook, cd_block_bytes_read()'s calls,
	at most three), before it one Play a sector. Since #1023 a read from the file's start, or from the sector after the
	buffered one, leaves the drive reading on to the file's end, and the read that begins where that one ended sends no
	Play. The upper one is picolibc 1.8.12's stdio buffer (libc/stdio/bufio.c
	and fread.c), 512 bytes (BUFSIZ): an fseek inside the buffer or just past it moves in it, any other reads nothing
	and empties it; without fast-bufio (fast false, picolibc's default) fread takes the buffer's bytes and refills it
	with a 512-byte read() each time; with it, a read of 512 bytes or more goes to read() whole once the buffer's
	bytes are taken."""
	S = h["FR_SECTOR_BYTES"]
	BUF = 512
	plays = {}
	hook_calls = 0
	p = 0
	B = -1
	# The sector the drive's trip gives next (#1023), or None with no trip; it goes to the file's end.
	trip = None
	sectors = (h["FR_FILE_SIZE"] + S - 1) // S

	def read_fd(n, mark, hooked):
		nonlocal p, B, hook_calls, trip
		n = min(n, h["FR_FILE_SIZE"] - p)
		if n <= 0:
			return 0
		first = p // S
		last = (p + n - 1) // S
		if not after:
			for s in range(first, last + 1):
				if s != B:
					plays[mark] = plays.get(mark, 0) + 1
					if hooked:
						hook_calls += 1
					B = s
		else:
			start = p
			if first == B:
				start = min((first + 1) * S, p + n)
			if start < p + n:
				off = start % S
				count = last - start // S + 1
				if hooked:
					calls = 0
					i = 0
					if off != 0:
						calls += 1
						i = 1
					if i + 1 < count:
						calls += 1
						i = count - 1
					if i < count:
						calls += 1
					plays[mark] = plays.get(mark, 0) + calls
					hook_calls += calls
					trip = None
				else:
					begin = start // S
					if begin != trip:
						plays[mark] = plays.get(mark, 0) + 1
						trip = begin if begin == 0 or B == begin - 1 else None
					if trip is not None:
						trip = last + 1 if last + 1 < sectors else None
				B = last
		p += n
		return n

	pos = 0
	length = 0
	off = 0

	def lseek(at):
		nonlocal p
		p = at

	def fill(mark, hooked):
		nonlocal pos, length, off
		off = 0
		got = read_fd(BUF, mark, hooked)
		length = got
		pos += got
		return got

	for mark, hooked, op, value in ops(h):
		if op == "seek":
			buf_pos = pos - length
			if buf_pos <= value <= buf_pos + length:
				off = value - buf_pos
			else:
				lseek(value)
				pos = value
				length = 0
				off = 0
		else:
			n = value
			while n > 0:
				if fast:
					avail = length - off
					if avail > 0:
						t = min(avail, n)
						off += t
						n -= t
					elif n < BUF:
						if fill(mark, hooked) == 0:
							break
					else:
						length = 0
						off = 0
						got = read_fd(n, mark, hooked)
						if got <= 0:
							break
						n -= got
						pos += got
				else:
					if off >= length:
						if fill(mark, hooked) == 0:
							break
					t = min(length - off, n)
					off += t
					n -= t

	return plays, hook_calls


def picolibc_fast_bufio(toolchain):
	"""Whether the toolchain's picolibc was built with fast-bufio: its picolibc.h defines __FAST_BUFIO, which
	picolibc's meson writes as `#undef __FAST_BUFIO` when the option is off (its default). None when the header
	isn't there."""
	header = Path(toolchain) / "sh2eb-elf" / "include" / "picolibc.h"
	if not header.is_file():
		return None
	text = header.read_text(encoding="utf-8", errors="replace")
	return re.search(r"^#define\s+__FAST_BUFIO\b", text, re.MULTILINE) is not None


def covers(h):
	"""The check numbers whose reads cover FR_ALTERED_OFFSET (at <= offset < at + length), as a set."""
	offset = h["FR_ALTERED_OFFSET"]
	result = set()
	for (n, at, length, _) in reads(h):
		if at <= offset < at + length:
			result.add(n)
	return result


def count_commands(h, cmd):
	"""Runs cmd with stdout piped, and for each line starting "ev cmd cr=" takes the first four hex words CR1-CR4;
	a CR1 equal to FR_GET_MODE is a mark: the current mark becomes CR3 >> 8; a CR1 whose high byte (CR1 >> 8) is
	FR_PLAY adds one to the current mark's count. Returns (plays, returncode, stderr_tail)."""
	p = subprocess.Popen(cmd, stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True)
	plays = {}
	current_mark = None
	for line in p.stdout:
		if line.startswith("ev cmd cr="):
			words = line[len("ev cmd cr="):].split()[:4]
			if len(words) < 4:
				continue
			cr1, cr2, cr3, cr4 = (int(w, 16) for w in words)
			if cr1 == h["FR_GET_MODE"]:
				current_mark = cr3 >> 8
			elif current_mark is not None and (cr1 >> 8) == h["FR_PLAY"]:
				plays[current_mark] = plays.get(current_mark, 0) + 1
	stderr = p.stderr.read()
	p.wait()
	return (plays, p.returncode, stderr[-4096:])


def check_lines(h, lines, control, model_plays, model_hook, plays):
	"""Lines are the master's text lines without their newline. Returns a list of failure strings (empty when
	the disc passes) and prints what it measured."""
	failures = []

	# Every CHECKS entry must have exactly one line matching CHECK_RE with its number and text.
	check_lines_found = {}
	for line in lines:
		m = CHECK_RE.match(line)
		if m:
			status, num_str, text, _why = m.group(1), m.group(2), m.group(3), m.group(4)
			num = int(num_str)
			check_lines_found[num] = (status, text)

	covered = covers(h)
	for (name, text) in CHECKS:
		n = h[name]
		if n not in check_lines_found:
			failures.append(f"missing check {n} ({text})")
			continue
		status, got_text = check_lines_found[n]
		if got_text != text:
			failures.append(f"check {n}: text {got_text!r}, want {text!r}")
		want_status = "FAIL" if (control and n in covered) else "ok"
		if status != want_status:
			failures.append(f"check {n}: status {status}, want {want_status}")

	# SUMMARY_RE must match the last line.
	expected_failures = len(covered) if control else 0
	expected_passed = 13 - expected_failures
	summary_match = None
	for line in lines:
		m = SUMMARY_RE.match(line)
		if m:
			summary_match = m
	if summary_match is None:
		failures.append("no summary line found")
	else:
		got_passed = int(summary_match.group(1))
		got_total = int(summary_match.group(2))
		if got_total != 13:
			failures.append(f"summary: total {got_total}, want 13")
		if got_passed != expected_passed:
			failures.append(f"summary: passed {got_passed}, want {expected_passed}")

	# TIME_ALL_RE: one line.
	all_check = h["FR_CHECK_ALL"]
	time_all_found = False
	for line in lines:
		m = TIME_ALL_RE.match(line)
		if m:
			us = int(m.group(1))
			all_plays = plays.get(all_check, 0)
			print(f"  the whole file: {us / 1000:.1f} ms, {all_plays} Plays")
			time_all_found = True
			break
	if not time_all_found:
		failures.append("no time all line found")

	# TIME_PLACE_RE: FR_PLACES_COUNT lines.
	expected_places = places(h)
	place_times = []
	for line in lines:
		m = TIME_PLACE_RE.match(line)
		if m:
			idx = int(m.group(1))
			at = int(m.group(2))
			us = int(m.group(3))
			if idx < len(expected_places) and expected_places[idx] != at:
				failures.append(f"place {idx}: at {at}, want {expected_places[idx]}")
			place_times.append(us)
	if len(place_times) != h["FR_PLACES_COUNT"]:
		failures.append(f"expected {h['FR_PLACES_COUNT']} time place lines, got {len(place_times)}")
	else:
		median_ms = statistics.median(place_times) / 1000
		for i, us in enumerate(place_times):
			print(f"  place {i} at {expected_places[i]}: {us / 1000:.1f} ms")
		print(f"  places median: {median_ms:.1f} ms")

	# HOOK_RE: one line, its count equal to model_hook.
	hook_match = None
	for line in lines:
		m = HOOK_RE.match(line)
		if m:
			hook_match = m
			break
	if hook_match is None:
		failures.append("no hook calls line found")
	else:
		got_hook = int(hook_match.group(1))
		if got_hook != model_hook:
			failures.append(f"hook calls {got_hook}, want {model_hook}")

	# For every check number: plays.get(n, 0) must equal model_plays.get(n, 0).
	for (name, text) in CHECKS:
		n = h[name]
		got = plays.get(n, 0)
		want = model_plays.get(n, 0)
		print(f"  {n:2} {text:<36} Plays {got} (model {want})")
		if got != want:
			failures.append(f"check {n}: Plays {got}, want {want}")

	return failures


def main():
	parser = argparse.ArgumentParser(description="The file reads test (#911) on the native emulator.")
	parser.add_argument("reference", nargs="?", help="the reference build of the sdk (its CMakeCache.txt)")
	parser.add_argument("--discs", metavar="DIR", help="take file_reads.cue and file_reads_control.cue from DIR and build nothing")
	parser.add_argument("--keep", metavar="FOLDER", help="run in this folder and keep it")
	parser.add_argument("--control", action="store_true", help="the reference is the SDK before #911: the Plays are the old read()'s, one per sector the buffer doesn't hold")
	parser.add_argument("--fast-bufio", choices=("yes", "no"), help="whether the discs' fread is picolibc's fast-bufio one (default: what the toolchain's picolibc.h says, the reference's or the --discs build's)")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()

	if not args.reference and not args.discs:
		parser.print_usage(sys.stderr)
		print("file_reads.py: error: one of reference or --discs is required", file=sys.stderr)
		return 2

	keep = Path(args.keep).resolve() if args.keep else None
	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(f"file_reads.py: {e}")
		return 2
	print(f"emulator: {run}")

	if run.kind != "native":
		print("file_reads.py: --sci-out is the native emulator's (chevoz_headless, #149); htmlsaturn stays as it is", file=sys.stderr)
		return 2

	base = keep if keep else Path(tempfile.mkdtemp(prefix="janus-file-reads-"))
	base.mkdir(parents=True, exist_ok=True)
	try:
		# Read the header.
		header_path = Path(__file__).resolve().parent / "file_reads" / "file_reads_test.h"
		h = read_header(header_path, prefix="FR_")

		# Write the pattern files: the pattern, and the control's copy with one byte of it altered.
		data_dir = base / "data"
		control_dir = base / "control"
		data_dir.mkdir(parents=True, exist_ok=True)
		control_dir.mkdir(parents=True, exist_ok=True)

		pat = pattern(h)
		(data_dir / "PATTERN.BIN").write_bytes(pat)

		pat_control = bytearray(pat)
		pat_control[h["FR_ALTERED_OFFSET"]] ^= h["FR_ALTERED_XOR"]
		(control_dir / "PATTERN.BIN").write_bytes(bytes(pat_control))

		discs = {}
		if args.discs:
			dirs = Path(args.discs).resolve()
			for name in ("file_reads.cue", "file_reads_control.cue"):
				p = dirs / name
				if not p.is_file():
					print(f"FAIL: {p} not found")
					return 1
				discs[name] = p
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
			project = Path(__file__).resolve().parent / "file_reads"

			cmake = os.environ.get("CMAKE") or entries.get("CMAKE_COMMAND") or "cmake"

			configure = [cmake, "-S", str(project), "-B", str(base / "build"),
				"-G", entries["CMAKE_GENERATOR"],
				"--toolchain", entries["CMAKE_TOOLCHAIN_FILE"],
				f"-DSATURN_SDK={sdk.as_posix()}",
				"-DSATURN_BUILD_SAMPLES=OFF", "-DSATURN_BUILD_TESTS=OFF",
				f"-DFILE_READS_DATA={data_dir.as_posix()}",
				f"-DFILE_READS_CONTROL={control_dir.as_posix()}"]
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

			for name in ("file_reads.cue", "file_reads_control.cue"):
				p = base / "build" / name
				if not p.is_file():
					print(f"FAIL: {p} was not built")
					return 1
				discs[name] = p

		# The model of the commands: read() after #911 with the reference of the SDK, before it with --control; fread
		# as the toolchain's picolibc has it.
		if args.fast_bufio:
			fast = args.fast_bufio == "yes"
		else:
			cache = (Path(args.discs) if args.discs else Path(args.reference)).resolve() / "CMakeCache.txt"
			toolchain = read_cache(cache).get("SATURN_TOOLCHAIN") if cache.is_file() else None
			fast = picolibc_fast_bufio(toolchain) if toolchain else None
			if fast is None:
				print("FAIL: the toolchain's picolibc.h wasn't found (SATURN_TOOLCHAIN in CMakeCache.txt): give --fast-bufio")
				return 1
		print(f"picolibc fast-bufio: {'yes' if fast else 'no'}")
		model_plays, model_hook = plays_model(h, after=not args.control, fast=fast)

		failed = False
		for name, cue in discs.items():
			control = name == "file_reads_control.cue"
			out_file = base / f"{Path(name).stem}-sci-out.txt"

			expected_failures = len(covers(h)) if control else 0
			expected_passed = 13 - expected_failures
			last = f"file_reads: {expected_passed} of 13"

			cmd = [str(run.path), str(cue), str(FRAMES), run.bios, "--sci-out", str(out_file),
				"--cart", CART, f"--events=0-{FRAMES}", *sci_project.until_args(run, last)]

			plays, returncode, stderr_tail = count_commands(h, cmd)

			if returncode not in (0, 1):
				print(f"FAIL {name}: exit {returncode}\n{stderr_tail}")
				failed = True
				continue

			if not out_file.is_file():
				print(f"FAIL {name}: {out_file} was not written")
				failed = True
				continue

			try:
				lines = parse_sci_out(out_file)
			except ValueError as e:
				print(f"FAIL {name}: {e}")
				failed = True
				continue

			# The master's text is the bytes of the --sci-out lines whose CPU is master, in order.
			master_lines = [(f, c, b) for (f, c_cpu, c, b) in lines if c_cpu == "master"]
			text = bytes(b for (_, _, b) in master_lines)
			text_lines = text.split(b"\n")
			if text_lines and text_lines[-1] == b"":
				text_lines = [l + b"\n" for l in text_lines[:-1]]
			else:
				text_lines = [l + b"\n" for l in text_lines]

			# The checks read the lines without their newlines.
			stripped = [l.rstrip(b"\n").decode() for l in text_lines]

			failures = check_lines(h, stripped, control, model_plays, model_hook, plays)
			if failures:
				for f in failures:
					print(f"FAIL {name}: {f}")
				failed = True
			else:
				print(f"PASS {name}")

		if failed:
			return 1
		after_label = "after" if not args.control else "before"
		print(f"file_reads: every read gave the pattern, with the Plays of read() {after_label} #911{'' if args.control else ' and #1023'}, and the control's wrong byte is seen by the reads that cover it")
		return 0
	finally:
		if not keep:
			shutil.rmtree(base, ignore_errors=True)


if __name__ == "__main__":
	sys.exit(main())
