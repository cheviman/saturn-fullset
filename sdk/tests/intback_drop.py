#!/usr/bin/env python3
"""
Name:         intback_drop.py
Description:  The test of a lost INTBACK answer (#443): builds sdk/tests/intback_drop's discs against a reference
              build of the SDK, runs them on the native emulator and checks that after one INTBACK answer is lost
              (the SMPC's interrupt masked across a VBLANK-IN) the pads are read again: collections complete in
              the fields after it and Down's release is read. Before #443 _intback_pending stayed set for ever and
              no INTBACK went out again.
Version:      0.1.2
Created:      03-12-2026
Modified:     16-12-2026 (0.1.2: frames counted from power on with the console drive's boot, #832),
              09-12-2026 (0.1.1: the tree's Janus, buildtree.janus_args, #622)
Author:       Sebastian Toyos

Two discs: drop masks the SMPC's interrupt across one VBLANK-IN, none doesn't and must pass on any SDK, so that drop
failing on one is the lost answer and nothing else. The control is no flag: run against a build of the SDK before #443,
drop must fail (no collection after the drop, the release never read) and none pass.
"""

import argparse
import json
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
from sci_out import read_cache


# The frames each disc runs: the SDK's discs start near frame 855, then Down, the drop, COUNT_FIELDS and the release
FRAMES = 1280
# The fields each disc counts collections in after the drop (main.c's COUNT_FIELDS)
COUNT_FIELDS = 60
# Down held from this frame, after the SDK's discs start (near frame 855) and before they wait for it (main.c's
# PAD_WAIT_FIELDS), to DOWN_UNTIL: the disc reads Down, drops one answer in the next two fields and counts
# COUNT_FIELDS fields' collections with Down still held, then waits for the release (main.c's RELEASE_FIELDS) inside
# FRAMES
DOWN_FROM = 880
DOWN_UNTIL = 980
# The pad's first byte with Down pressed, its bit 5 at 0 (the SMPC reports a pressed button as 0, ST-169 section
# 3.3, as smpc_peripherals.c reads it; blend_sample.py's value)
PAD1A_DOWN = 223
# Nothing pressed
PAD_NONE = 255
# The discs (CMakeLists.txt's): tag, disc name, the DROP it was built with
DISCS = (("drop", "intback_drop", 1), ("none", "intback_drop_none", 0))

LINE = re.compile(r"^drop (\d) down (\d+) collections (\d+) release (\d+)$")


def parse_log(data: bytes) -> tuple:
	"""Parse the log lines 'drop D down W collections C release R' and 'done'. Returns the tuple (D, W, C, R)."""
	text = data.decode("ascii", errors="replace")
	result = None
	done = False
	for line in text.splitlines():
		if line == "done":
			done = True
			continue
		m = LINE.match(line)
		if m:
			result = (int(m.group(1)), int(m.group(2)), int(m.group(3)), int(m.group(4)))
	if not done:
		raise ValueError("log does not contain 'done'")
	if result is None:
		raise ValueError("log does not contain a result line")
	return result


def write_input(path):
	"""Down held from DOWN_FROM to DOWN_UNTIL, as blend_sample.py writes its steps."""
	path.write_text(json.dumps([{"frame": DOWN_FROM, "set": {"peripheral1": "pad", "pad1a": PAD1A_DOWN,
		"pad1b": PAD_NONE}}, {"frame": DOWN_UNTIL, "set": {"peripheral1": "pad", "pad1a": PAD_NONE,
		"pad1b": PAD_NONE}}]))


def count(run, base, tag, disc):
	"""Runs one disc and returns the (D, W, C, R) tuple, or a message."""
	folder = base / ("run-" + tag)
	folder.mkdir(parents=True, exist_ok=True)
	log = folder / "debug.log"
	log.unlink(missing_ok=True)
	input_path = folder / "input.json"
	write_input(input_path)

	code, lines, _ = framecheck.run_emulator(run, base / "build" / f"{disc}.cue", FRAMES,
		folder / "frame.png", input_path, extra_args=["--mednafen-debug", str(log)])
	if code != 0:
		return f"emulator exit {code}: {lines[-1] if lines else 'no frame'}"
	if not log.is_file():
		return "no debug log"
	try:
		result = parse_log(log.read_bytes())
	except ValueError as e:
		return f"bad log: {e}"
	return result


def check(run, base):
	"""Counts every disc's results. Returns a list of messages; empty means right."""
	failures = []

	for tag, disc, expected_drop in DISCS:
		result = count(run, base, tag, disc)
		if isinstance(result, str):
			failures.append(f"{tag}: {result}")
			continue
		d, w, c, r = result
		if d != expected_drop:
			failures.append(f"{tag}: expected drop {expected_drop}, got {d}")
			continue
		if w != 1:
			failures.append(f"{tag}: Down not read before the drop (w={w})")
			continue
		if c <= 0:
			failures.append(f"{tag}: no collection completed in the {COUNT_FIELDS} fields after the drop")
			if r <= 0:
				failures[-1] += ", the release never read"
			continue
		if r <= 0:
			failures.append(f"{tag}: the release never read after {c} collections")
			continue
		print(f"PASS: {tag}: Down read, {c} of {COUNT_FIELDS} fields completed a collection after it, the release "
			f"read {r} fields after them")

	return failures


def command(cmd):
	r = subprocess.run([str(c) for c in cmd], capture_output=True, text=True)
	if r.returncode:
		raise RuntimeError(buildlog.command_failure(cmd, r))


def main():
	parser = argparse.ArgumentParser(description="The test of a lost INTBACK answer (#443).")
	parser.add_argument("reference", help="the repository's build of the sdk (its CMakeCache.txt)")
	parser.add_argument("--keep", metavar="FOLDER", help="build and run in this folder and keep it")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()

	run = None
	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(f"intback_drop: {e}")
		return 2
	if run.kind != "native":
		print("intback_drop: the native emulator is required")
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
	project = Path(__file__).resolve().parent / "intback_drop"
	cmake = os.environ.get("CMAKE") or entries.get("CMAKE_COMMAND") or "cmake"

	keep = Path(args.keep).resolve() if args.keep else None
	base = keep or Path(tempfile.mkdtemp(prefix="janus-intback-drop-"))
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
		# The reference tree's Janus, built once per tree, unless these options change it (#622).
		configure += buildtree.janus_args(entries["CMAKE_CACHEFILE_DIR"], configure)
		command(configure)
		command([cmake, "--build", base / "build"])

		fails = check(run, base)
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