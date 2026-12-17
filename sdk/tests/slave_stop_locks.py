#!/usr/bin/env python3
"""
Name:         slave_stop_locks.py
Description:  The test of #793: builds sdk/tests/slave_stop_locks's discs against a reference build of the SDK, runs
              them on the native emulator and reads their debug log.
Version:      0.1.1
Created:      15-12-2026
Modified:     16-12-2026 (0.1.1: frames counted from power on with the console drive's boot, #832),
              15-12-2026
Author:       Sebastian Toyos

The discs:
    callback and atomic. In each the slave takes one of the locks both CPUs take and holds it long (the callback disc:
    callback_list_shared_callback_add scanning a list whose only free slot is the last; the atomic disc: the generic
    __atomic_store copying 64 KB a byte at a time), the master stops it inside the hold and then takes the lock. Three
    stops, in this order: sshoff (cpu_dual_comm_mode_set, SSHOFF and SSHON) and clock (a clock change to the 352 family)
    are Janus's paths, which must give the lock back: the take returns. control is SSHOFF alone, the stop as every path
    was before #793: its take must wait for good, so the disc never prints "taken control" nor "done". Each stop must
    land inside the hold ("inside=1"), or the case proves nothing.

    py sdk/tests/slave_stop_locks.py <reference> [--keep FOLDER] [emulator options]
"""

import argparse
import os
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

import buildlog
import buildtree
import framecheck
from sci_out import read_cache

HERE = Path(__file__).resolve().parent
PROJECT = HERE / "slave_stop_locks"

# The frames each disc runs: the SDK's discs reach main near frame 855 (sgl_system.py); the cases take a few frames
# more, and the control's take, which waits for good, holds the disc until the last frame
FRAMES = 1380
# The discs to run
DISCS = ("callback", "atomic")
# The stops, in the order the discs make them; the last is the control
STOPS = ("sshoff", "clock", "control")
LIBRARY_STOPS = STOPS[:-1]
CONTROL = STOPS[-1]


def read_log(path):
	"""The debug log's lines."""
	return path.read_bytes().decode("ascii", errors="replace").splitlines()


def parse_fields(words):
	"""key=value words as a dict, the values that are numbers as ints."""
	fields = {}
	for word in words:
		key, _, value = word.partition("=")
		fields[key] = int(value) if value.lstrip("-").isdigit() else value
	return fields


def parse_lines(lines, kind):
	"""The lines that start with kind ("stop" or "taken"): name -> their key=value fields."""
	found = {}
	for line in lines:
		parts = line.split()
		if len(parts) >= 2 and parts[0] == kind:
			found[parts[1]] = parse_fields(parts[2:])
	return found


def judge(lines):
	"""Problems with a disc's results, empty when right."""
	problems = []
	stops = parse_lines(lines, "stop")
	takens = parse_lines(lines, "taken")
	for name in STOPS:
		if name not in stops:
			problems.append(f"{name}: no stop line")
			continue
		if stops[name].get("inside") != 1:
			problems.append(f"{name}: the stop came outside the slave's hold (inside={stops[name].get('inside')}), "
				"so the case proves nothing")
	for name in LIBRARY_STOPS:
		if name in stops and name not in takens:
			problems.append(f"{name}: the master's take never returned: the stop left the lock taken")
	if CONTROL in takens:
		problems.append(f"{CONTROL}: the take returned after SSHOFF alone, so the disc can't see a lock left taken")
	if "done" in lines:
		problems.append("done printed: the control's take returned")
	return problems


def check_disc(run, base, disc):
	"""Runs a disc. Returns (problems, lines)."""
	folder = base / ("run-" + disc)
	folder.mkdir(parents=True, exist_ok=True)
	log = folder / "debug.log"
	log.unlink(missing_ok=True)
	code, lines, _ = framecheck.run_emulator(run, base / "build" / f"slave_stop_locks_{disc}.cue", FRAMES,
		folder / "frame.png", extra_args=["--mednafen-debug", str(log)])
	if code != 0:
		return [f"emulator exit {code}: {lines[-1] if lines else 'no frame'}"], lines
	if not log.is_file():
		return ["no debug log"], lines
	text = read_log(log)
	return judge(text), text


def main():
	parser = argparse.ArgumentParser(description="The test of #793: the slave stopped while it holds a lock.")
	parser.add_argument("reference", help="the repository's build of the sdk (its CMakeCache.txt)")
	parser.add_argument("--keep", metavar="FOLDER", help="build and run in this folder and keep it")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()

	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(f"slave_stop_locks: {e}")
		return 2
	if run.kind != "native":
		print("slave_stop_locks: the native emulator is required (--mednafen-debug)")
		return 2
	print(f"emulator: {run}")

	cache = Path(args.reference).resolve() / "CMakeCache.txt"
	if not cache.is_file():
		print(f"FAIL: {cache} not found")
		return 1
	entries = read_cache(cache)
	sdk = Path(entries["CMAKE_HOME_DIRECTORY"]).resolve()
	cmake = os.environ.get("CMAKE") or entries.get("CMAKE_COMMAND") or "cmake"
	keep = Path(args.keep).resolve() if args.keep else None
	base = keep or Path(tempfile.mkdtemp(prefix="janus-slave-stop-"))
	base.mkdir(parents=True, exist_ok=True)
	failures = []

	try:
		configure = [cmake, "-S", PROJECT, "-B", base / "build", "-G", entries["CMAKE_GENERATOR"],
			"--toolchain", entries["CMAKE_TOOLCHAIN_FILE"], f"-DSATURN_SDK={sdk.as_posix()}",
			"-DSATURN_BUILD_SAMPLES=OFF", "-DSATURN_BUILD_TESTS=OFF"]
		for name in ("CMAKE_MAKE_PROGRAM", "CMAKE_BUILD_TYPE", "SATURN_HOST_TOOLS", "SATURN_TOOLCHAIN",
				"LIBYAUL_IP_DIR", "SATURN_M68K_TOOLCHAIN"):
			if entries.get(name):
				configure.append(f"-D{name}={entries[name]}")
		# The reference tree's Janus, built once per tree, unless these options change it (#622).
		configure += buildtree.janus_args(entries["CMAKE_CACHEFILE_DIR"], configure)
		for cmd in (configure, [cmake, "--build", base / "build"]):
			r = subprocess.run([str(c) for c in cmd], capture_output=True, text=True)
			if r.returncode:
				print(f"FAIL: {buildlog.command_failure([str(c) for c in cmd], r)}")
				return 1

		for disc in DISCS:
			problems, lines = check_disc(run, base, disc)
			for line in lines:
				if line.startswith(("stop ", "taken ")):
					print(f"{disc}: {line}")
			failures.extend(f"{disc}: {p}" for p in problems)
	except (RuntimeError, OSError, ValueError, buildtree.JanusError) as e:
		print(f"FAIL: {e}")
		return 1
	finally:
		if not keep:
			shutil.rmtree(base, ignore_errors=True)

	for f in failures:
		print(f"FAIL: {f}")
	print("ok" if not failures else f"FAIL {len(failures)}")
	return 1 if failures else 0


if __name__ == "__main__":
	sys.exit(main())
