#!/usr/bin/env python3
"""
Name:         jobs_collect.py
Description:  Builds sdk/tests/jobs_collect and runs its two discs on the emulator (#949): a DSP job's collect that posts a
              job, or asks for one while another waits for the DSP, must still read its own job's result, and every job
              must be done; the control, with cpu_job.c as it was before #949, must fail every case.
Version:      0.1.0
Created:      21-12-2026
Modified:     21-12-2026
Author:       Sebastian Toyos

    py sdk/tests/jobs_collect.py <repository's build of the sdk> [--emulator native|htmlsaturn|PATH] [--config INI]
        [--bios us|eur|jp|PATH] [--bios-dir DIR] [--keep <folder>]

With --keep the discs stay in <folder>/build (jobs_collect.cue), to burn or copy to the SAROO.
"""

import argparse
import os
import re
import shutil
import struct
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

import buildlog
import buildtree
import framecheck
from frt_perf import read_cache

# 512 KB, the size of vdp2-vram.bin in the dump.
VDP2_VRAM_SIZE = 0x80000

# The SDK's discs reach main() near frame 855 with the US BIOS (#832); the cases take a few fields after it.
FRAMES = 1000

# The cases, in main.c's order.
CASES = ("reads, then posts the next", "posts the next, then reads", "asks with the next waiting, then reads")


def define(text, name):
	match = re.search(r"#define\s+%s\s+(0x[0-9A-Fa-f]+|\d+)" % name, text)
	if not match:
		raise ValueError(f"{name} not in jobs_collect.h")
	return int(match.group(1), 0)


def run_disc(run, base, disc, offset, done, words):
	"""The disc's record as a list of a case's words (jobs_collect.h), or the line that says why there is none."""
	cue = base / "build" / f"{disc}.cue"
	if not cue.is_file():
		return f"{cue} was not built"
	out = base / f"run-{disc}"
	out.mkdir(parents=True, exist_ok=True)
	code, lines, stderr = framecheck.run_emulator(run, cue, FRAMES, out / "frame.png", None, out / "dump")
	if code not in (0, 1):
		return f"{run.kind}, {FRAMES} frames (exit {code})\n" + "\n".join(lines) + f"\n{stderr[-2000:]}"
	dump = out / "dump" / "vdp2-vram.bin"
	if not dump.is_file() or dump.stat().st_size != VDP2_VRAM_SIZE:
		return f"no vdp2-vram.bin of {VDP2_VRAM_SIZE} bytes in the dump"
	data = dump.read_bytes()
	marker, count = struct.unpack_from(">2I", data, offset)
	if marker != done or count != len(CASES):
		return f"the program never wrote its record (marker 0x{marker:08X}, {count} cases)"
	return [struct.unpack_from(">%dI" % words, data, offset + 8 + (i * words * 4)) for i in range(count)]


def main():
	parser = argparse.ArgumentParser(description="A DSP job's collect that calls the job system (#949).")
	parser.add_argument("build", help="the repository's build of the sdk (its CMakeCache.txt)")
	parser.add_argument("--keep", metavar="FOLDER", help="build and run in this folder and keep it")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()
	keep = Path(args.keep).resolve() if args.keep else None
	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(f"jobs_collect: {e}")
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
	project = sdk / "tests" / "jobs_collect"
	try:
		text = (project / "jobs_collect.h").read_text(encoding="utf-8")
		record = [define(text, "JOBS_COLLECT_" + name) for name in ("RECORD_OFFSET", "DONE")]
		jobs, param, added = [define(text, "JOBS_COLLECT_" + name) for name in ("JOBS", "PARAM", "ADDED")]
	except (OSError, ValueError) as e:
		print(f"FAIL: {e}")
		return 1

	cmake = os.environ.get("CMAKE") or entries.get("CMAKE_COMMAND") or "cmake"
	base = keep if keep else Path(tempfile.mkdtemp(prefix="janus-collect-"))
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

		discs = ("jobs_collect", "jobs_collect_control")
		with ThreadPoolExecutor(len(discs)) as pool:
			records = list(pool.map(lambda disc: run_disc(run, base, disc, *record, jobs + 3), discs))

		# Each job's own result, every job done, collected and counted once.
		right_words = (*(param + added + n for n in range(jobs)), (1 << jobs) - 1, jobs, jobs)
		failed = False
		for disc, rows in zip(discs, records):
			if isinstance(rows, str):
				print(f"FAIL: {disc}: {rows}")
				failed = True
				continue
			control = disc.endswith("_control")
			for name, words in zip(CASES, rows):
				right = words == right_words
				good = right != control
				results = " ".join(str(w) for w in words[:jobs])
				print(f"{'ok  ' if good else 'FAIL'} {'control, ' if control else ''}{name}: results {results}, "
					f"done {words[jobs]:0{jobs}b}, {words[jobs + 1]} collects, {words[jobs + 2]} DSP jobs counted")
				failed = failed or not good
		print("FAIL" if failed else "PASS")
		return 1 if failed else 0
	except buildtree.JanusError as e:
		print(f"FAIL: {e}")
		return 1
	finally:
		if not keep:
			shutil.rmtree(base, ignore_errors=True)


if __name__ == "__main__":
	sys.exit(main())
