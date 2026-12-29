#!/usr/bin/env python3
"""
Name:         vblank_late.py
Description:  The test of a V-blank-in callback that lasts past the V-blank-out (#1006): builds sdk/tests/vblank_late
              against a reference build of the SDK, runs it on the native emulator and reads its debug port.
Version:      0.3.0
Created:      24-12-2026
Modified:     29-12-2026 (0.3.0: chg_old loses every V-blank-out it is held over, by construction, #1185);
              25-12-2026 (0.2.0: frame_pass, #1045)
Author:       Sebastian Toyos

A V-blank-out that comes while the V-blank-in's handler masks it is not lost: its bit rises in IST with the source masked
in IMS, and the IMS write that unmasks it, the BIOS's trampoline's at the handler's end, passes it (measured on the console
with timer 0, sdk/tests/scu_mask_chg, #780, #822). It is lost when its IST bit is written 0 meanwhile (SCU User's Manual,
Table 3.8, p. 59). So:

- in, after, frame: the callback of vdp_sync_vblank_in_set, vdp_sync_vblank_in_after_set and vdp_frame_after_set held
  until some 8 lines into the display, in 60 fields: as many V-blank-outs as V-blank-ins;
- frame_keep: the same with vdp_frame's after_ist at the system manager's bit and the V-blank-out's: as many;
- frame_pass: after_ist 0080, with after_pass letting the V-blank-out through before it (#1045): as many;
- frame_0080, a control: after_ist 0080 alone: it must lose V-blank-outs;
- chg: scu_ic_status_chg called all along the held callback, on the system manager's bit: as many;
- chg_old, a control: the same with the call as it was before #1006, a read, the change and a write: what rises between
  the two is lost. In each held field one call, at 8 places of the callback in turn, reads before the V-blank-out and
  writes once its bit is up (#1185): it must lose all 60;
- field: the callback held past the next V-blank-out too, printed and not judged: IST has one bit for the two
  V-blank-outs it holds back.

    py sdk/tests/vblank_late.py <reference> [--sdk DIR] [--keep FOLDER] [emulator options]

--sdk takes another tree's sdk/ in place of the reference's: with one before #1006, chg must fail.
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
PROJECT = HERE / "vblank_late"

# The SDK's discs reach main near frame 855 (#832); the eight cases take some 70 fields each, the last one twice that.
FRAMES = 1680
# main.c's HELD_FIELDS
HELD_FIELDS = 60
EQUAL = ("in", "after", "frame", "frame_keep", "frame_pass", "chg")
LOSE = ("frame_0080", "chg_old")
SHOWN = ("field",)


def read_cases(text):
	"""The case lines: name -> its numbers."""
	cases = {}
	for line in text.splitlines():
		words = line.split()
		if len(words) > 2 and words[0] == "case":
			cases[words[1]] = {k: int(v) for k, _, v in (w.partition("=") for w in words[2:])}
	return cases


def judge(text):
	"""The problems, empty when right."""
	problems = []
	cases = read_cases(text)
	if "done" not in text.split():
		problems.append("the disc never finished (no 'done')")
	for name in EQUAL + LOSE + SHOWN:
		if name not in cases:
			problems.append(f"{name}: missing")
			continue
		c = cases[name]
		if c["past"] != HELD_FIELDS:
			problems.append(f"{name}: {c['past']} callbacks ended in the display, not {HELD_FIELDS}: nothing was held")
		if name in EQUAL and c["outs"] != c["ins"]:
			problems.append(f"{name}: {c['ins']} V-blank-ins and {c['outs']} V-blank-outs")
		if name == "chg_old" and (c.get("spans") != HELD_FIELDS or c["ins"] - c["outs"] != HELD_FIELDS):
			problems.append(f"{name}: the control spanned {c.get('spans')} V-blank-outs and lost {c['ins'] - c['outs']}, "
				f"not {HELD_FIELDS}")
		if name in LOSE and c["outs"] >= c["ins"]:
			problems.append(f"{name}: the control lost no V-blank-out, so the disc can't see one lost")
	return problems


def main():
	parser = argparse.ArgumentParser(description="The test of a V-blank-in callback longer than the V blank (#1006).")
	parser.add_argument("reference", help="the repository's build of the sdk (its CMakeCache.txt)")
	parser.add_argument("--sdk", metavar="DIR", help="another tree's sdk/ to build the disc on")
	parser.add_argument("--keep", metavar="FOLDER", help="build and run in this folder and keep it")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()

	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(f"vblank_late: {e}")
		return 2
	if run.kind != "native":
		print("vblank_late: the native emulator is required (--mednafen-debug)")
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
	base = keep or Path(tempfile.mkdtemp(prefix="janus-vblank-late-"))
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
		for cmd in (configure, [cmake, "--build", base / "build", "--target", "vblank_late_disc"]):
			r = subprocess.run([str(c) for c in cmd], capture_output=True, text=True)
			if r.returncode:
				print(f"FAIL: {buildlog.command_failure([str(c) for c in cmd], r)}")
				return 1

		log = base / "debug.log"
		log.unlink(missing_ok=True)
		code, lines, _ = framecheck.run_emulator(run, base / "build" / "vblank_late.cue", FRAMES, base / "frame.png",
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
