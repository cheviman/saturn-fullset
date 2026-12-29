#!/usr/bin/env python3
"""
Name:         vblank_exlten.py
Description:  The test of the V blank told by the V counter with a Stunner's latch on (#1199): builds
              sdk/tests/vblank_exlten against a reference build of the SDK, runs it on the native emulator and reads its
              debug port.
Version:      0.1.0
Created:      29-12-2026
Modified:     29-12-2026
Author:       Sebastian Toyos

With the display off and EXTEN's EXLTEN at 0 and at 1:
- three fields pass in three fields' time, and EXLTEN is left as it was;
- a blocking read at the lead-out gives up after its 900 fields;
- with EXLTEN at 1, a shot not yet taken is given by vdp2_tvmd_external_latch_get() after a wait, with its counters,
  once.

    py sdk/tests/vblank_exlten.py <reference> [--sdk DIR] [--keep FOLDER] [emulator options]

--sdk takes another tree's sdk/ in place of the reference's: with one before #1199, the shot must be lost.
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
PROJECT = HERE / "vblank_exlten"

# The SDK's discs reach main near frame 855 (#832); each of the two reads waits its 900 fields.
FRAMES = 3000
# main.c's WAIT_FIELDS, and a field in FRT ticks (263 lines of 1708 cycles, 8 a tick)
WAIT_FIELDS = 3
FIELD_TICKS = 56150
# The blocking reads' bound (cd-block_init.c)
READ_FIELDS = 900


def read_lines(text):
	"""(kind, exlten) -> its numbers."""
	lines = {}
	for line in text.splitlines():
		words = line.split()
		if words and words[0] in ("wait", "read", "shot"):
			key = (words[0], int(words[1]) if words[0] != "shot" else 1)
			lines[key] = {k: int(v) for k, _, v in (w.partition("=") for w in words if "=" in w)}
	return lines


def judge(text):
	"""The problems, empty when right."""
	lines = read_lines(text)
	problems = []
	if "done" not in text.split():
		problems.append("the disc never finished (no 'done')")
	for key in (("wait", 0), ("wait", 1), ("read", 0), ("read", 1), ("shot", 1)):
		if key not in lines:
			problems.append(f"{key[0]} {key[1]}: missing")
	if problems:
		return problems
	for exlten in (0, 1):
		wait = lines["wait", exlten]
		if not wait["seen"] or abs(wait["ticks"] - WAIT_FIELDS * FIELD_TICKS) > FIELD_TICKS // 10:
			problems.append(f"wait {exlten}: {wait['ticks']} ticks for {WAIT_FIELDS} fields, seen={wait['seen']}")
		if wait["exlten"] != exlten:
			problems.append(f"wait {exlten}: EXLTEN was left at {wait['exlten']}")
		read = lines["read", exlten]
		if read["result"] >= 0 or abs(read["fields"] - READ_FIELDS) > READ_FIELDS // 20:
			problems.append(f"read {exlten}: result {read['result']} after {read['fields']} fields")
	shot = lines["shot", 1]
	if not shot["latched"] or not shot["same"] or shot["again"]:
		problems.append(f"shot: latched={shot['latched']} same={shot['same']} again={shot['again']}: "
			"a shot not yet taken didn't last the wait")
	return problems


def main():
	parser = argparse.ArgumentParser(description="The test of the V blank with a Stunner's latch on (#1199).")
	parser.add_argument("reference", help="the repository's build of the sdk (its CMakeCache.txt)")
	parser.add_argument("--sdk", metavar="DIR", help="another tree's sdk/ to build the disc on")
	parser.add_argument("--keep", metavar="FOLDER", help="build and run in this folder and keep it")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()

	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(f"vblank_exlten: {e}")
		return 2
	if run.kind != "native":
		print("vblank_exlten: the native emulator is required (--mednafen-debug)")
		return 2
	print(f"emulator: {run}")

	cache = Path(args.reference).resolve() / "CMakeCache.txt"
	if not cache.is_file():
		print(f"FAIL: {cache} not found")
		return 1
	entries = read_cache(cache)
	sdk = Path(args.sdk or entries["CMAKE_HOME_DIRECTORY"]).resolve()
	cmake = os.environ.get("CMAKE") or entries.get("CMAKE_COMMAND") or "cmake"
	keep = Path(args.keep).resolve() if args.keep else None
	base = keep or Path(tempfile.mkdtemp(prefix="janus-vblank-exlten-"))
	base.mkdir(parents=True, exist_ok=True)

	try:
		configure = [cmake, "-S", PROJECT, "-B", base / "build", "-G", entries["CMAKE_GENERATOR"],
			"--toolchain", entries["CMAKE_TOOLCHAIN_FILE"], f"-DSATURN_SDK={sdk.as_posix()}",
			"-DSATURN_BUILD_SAMPLES=OFF", "-DSATURN_BUILD_TESTS=OFF"]
		for name in ("CMAKE_MAKE_PROGRAM", "CMAKE_BUILD_TYPE", "SATURN_HOST_TOOLS", "SATURN_TOOLCHAIN",
				"LIBYAUL_IP_DIR", "SATURN_M68K_TOOLCHAIN"):
			if entries.get(name):
				configure.append(f"-D{name}={entries[name]}")
		if not args.sdk:
			# The reference tree's Janus, built once per tree (#622)
			configure += buildtree.janus_args(entries["CMAKE_CACHEFILE_DIR"], configure)
		for cmd in (configure, [cmake, "--build", base / "build", "--target", "vblank_exlten_disc"]):
			r = subprocess.run([str(c) for c in cmd], capture_output=True, text=True)
			if r.returncode:
				print(f"FAIL: {buildlog.command_failure([str(c) for c in cmd], r)}")
				return 1

		log = base / "debug.log"
		log.unlink(missing_ok=True)
		code, lines, _ = framecheck.run_emulator(run, base / "build" / "vblank_exlten.cue", FRAMES, base / "frame.png",
			extra_args=["--mednafen-debug", str(log)])
		if code != 0:
			print(f"FAIL: emulator exit {code}: {lines[-1] if lines else 'no output'}")
			return 1
		text = log.read_bytes().decode("ascii", errors="replace") if log.is_file() else ""
	except (RuntimeError, OSError, ValueError, buildtree.JanusError) as e:
		print(f"FAIL: {e}")
		return 1
	finally:
		if not keep:
			shutil.rmtree(base, ignore_errors=True)

	for line in text.splitlines():
		print(line)
	problems = judge(text)
	for p in problems:
		print(f"FAIL: {p}")
	print("ok" if not problems else f"FAIL {len(problems)}")
	return 1 if problems else 0


if __name__ == "__main__":
	sys.exit(main())
