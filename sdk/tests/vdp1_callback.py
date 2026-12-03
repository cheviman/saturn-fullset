#!/usr/bin/env python3
"""
Name:         vdp1_callback.py
Description:  The test of the VDP1 render callback's count (#79): builds sdk/tests/vdp1_callback's disc against a
              reference build of the SDK, runs it on the native emulator and checks that every interval mode calls the
              callback once for each synced list.
Version:      0.1.0
Created:      03-12-2026
Modified:     03-12-2026
Author:       Sebastian Toyos

Janus before #79 lost VDP1_FLAG_LIST_COMMITTED when the fixed and variable modes' VBLANK-IN handlers wrote their
copy of the flags back, and called the callback again at every VBLANK-IN before the frame buffer change. Each mode is a disc of its own. --control takes as reference a build of that SDK: for -2, -3, 1 and 2 the
callbacks must outnumber the lists finished (on the native emulator -2 can also leave a list unfinished for
ever), and for 0 and -1, whose handlers call it once by their own flow, they must still be one a list: the
control's own control.
The count is the library's own logic, so it holds on the native emulator although the screen with a cap does not
(sdk/samples/blend/main.c).
"""

import argparse
import os
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

import buildlog
import framecheck
from sci_out import read_cache


# The discs CMakeLists.txt builds and the interval each one sets
MODES = (("auto", 0), ("m1", -1), ("m2", -2), ("m3", -3), ("f1", 1), ("f2", 2))
# The modes whose VBLANK-IN handlers lost the flag before #79
FAULTY = (-2, -3, 1, 2)
# The lists each disc syncs (main.c's PASSES)
PASSES = 20
# The frames each disc runs: the SDK's discs start ~664, and the slowest mode needs ~70 more
FRAMES = 1200


def parse_log(data: bytes) -> dict:
	"""Parse the log lines 'interval N passes P callbacks C' and 'done'. Returns a dict of interval -> (P, C)."""
	text = data.decode("ascii", errors="replace")
	result = {}
	done = False
	for line in text.splitlines():
		if line == "done":
			done = True
			continue
		if line.startswith("interval "):
			parts = line.split()
			if len(parts) == 6 and parts[0] == "interval" and parts[2] == "passes" and parts[4] == "callbacks":
				try:
					n = int(parts[1])
					p = int(parts[3])
					c = int(parts[5])
					result[n] = (p, c)
				except ValueError:
					pass
	if not done:
		raise ValueError("log does not contain 'done'")
	return result


def count(run, base, tag):
	"""Runs one mode's disc and returns the interval's (passes, callbacks), or a message."""
	folder = base / ("run-" + tag)
	folder.mkdir(parents=True, exist_ok=True)
	log = folder / "debug.log"
	log.unlink(missing_ok=True)

	code, lines, _ = framecheck.run_emulator(run, base / "build" / f"vdp1_callback_{tag}.cue", FRAMES,
		folder / "frame.png", extra_args=["--mednafen-debug", str(log)])
	if code != 0:
		return f"emulator exit {code}: {lines[-1] if lines else 'no frame'}"
	if not log.is_file():
		return "no debug log"
	try:
		intervals = parse_log(log.read_bytes())
	except ValueError as e:
		return f"bad log: {e}"
	if len(intervals) != 1:
		return f"{len(intervals)} intervals in the log, expected 1"
	return next(iter(intervals.items()))


def check(run, base, control):
	"""Counts every mode's callbacks. Returns a list of messages; empty means right."""
	failures = []

	for tag, interval in MODES:
		result = count(run, base, tag)
		if isinstance(result, str):
			failures.append(f"interval {interval}: {result}")
			continue
		got, (passes, callbacks) = result
		said = f"interval {interval}: {callbacks} callbacks for {passes} of {PASSES} lists"
		if got != interval:
			failures.append(f"interval {interval}: the disc counted {got}")
		elif control and interval in FAULTY:
			if callbacks > passes:
				print(f"control: {said}, as with the SDK before #79")
			else:
				failures.append(f"(control) {said}, expected more callbacks than lists finished")
		elif (passes == PASSES) and (callbacks == passes):
			print(f"{'control' if control else 'PASS'}: {said}")
		else:
			failures.append(said)

	return failures


def command(cmd):
	r = subprocess.run([str(c) for c in cmd], capture_output=True, text=True)
	if r.returncode:
		raise RuntimeError(buildlog.command_failure(cmd, r))


def main():
	parser = argparse.ArgumentParser(description="The test of the VDP1 render callback's count (#79).")
	parser.add_argument("reference", help="the repository's build of the sdk (its CMakeCache.txt)")
	parser.add_argument("--control", action="store_true", help="the reference is the SDK before #79")
	parser.add_argument("--keep", metavar="FOLDER", help="build and run in this folder and keep it")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()

	run = None
	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(f"vdp1_callback: {e}")
		return 2
	if run.kind != "native":
		print("vdp1_callback: the native emulator is required")
		return 2
	print(f"emulator: {run}")

	cache = Path(args.reference).resolve() / "CMakeCache.txt"
	if not cache.is_file():
		print(f"FAIL: {cache} not found")
		return 1
	entries = read_cache(cache)
	for name in ("CMAKE_HOME_DIRECTORY", "CMAKE_TOOLCHAIN_FILE", "CMAKE_GENERATOR"):
		if not entries.get(name):
			print(f"FAIL: {name} not in CMakeCache.txt")
			return 1
	sdk = Path(entries["CMAKE_HOME_DIRECTORY"])
	project = Path(__file__).resolve().parent / "vdp1_callback"
	cmake = os.environ.get("CMAKE") or entries.get("CMAKE_COMMAND") or "cmake"

	keep = Path(args.keep).resolve() if args.keep else None
	base = keep or Path(tempfile.mkdtemp(prefix="janus-vdp1-callback-"))
	base.mkdir(parents=True, exist_ok=True)
	failures = []

	try:
		configure = [cmake, "-S", project, "-B", base / "build", "-G", entries["CMAKE_GENERATOR"],
			"--toolchain", entries["CMAKE_TOOLCHAIN_FILE"], f"-DSATURN_SDK={sdk.as_posix()}",
			"-DSATURN_BUILD_SAMPLES=OFF", "-DSATURN_BUILD_TESTS=OFF"]
		for name in ("CMAKE_MAKE_PROGRAM", "CMAKE_BUILD_TYPE", "SATURN_HOST_TOOLS", "SATURN_TOOLCHAIN",
				"LIBYAUL_IP_DIR", "SATURN_M68K_TOOLCHAIN"):
			if entries.get(name):
				configure.append(f"-D{name}={entries[name]}")
		command(configure)
		command([cmake, "--build", base / "build"])

		fails = check(run, base, args.control)
		failures.extend(fails)

	except (RuntimeError, OSError, ValueError) as e:
		print(f"FAIL: {e}")
		return 1
	finally:
		if not keep:
			shutil.rmtree(base, ignore_errors=True)

	for f in failures:
		print(f"FAIL: {f}")
	return 1 if failures else 0


if __name__ == "__main__":
	sys.exit(main())
