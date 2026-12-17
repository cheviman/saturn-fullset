#!/usr/bin/env python3
"""
Name:         vdp1_callback.py
Description:  The test of the VDP1 render callback's count (#79, #437): builds sdk/tests/vdp1_callback's discs against
              a reference build of the SDK, runs them on the native emulator and checks that every interval mode calls
              the callback once for each synced list, finishes every sync and, with a callback longer than the V
              blank, reads the pad, its release included.
Version:      0.3.2
Created:      03-12-2026
Modified:     16-12-2026 (0.3.2: frames counted from power on with the console drive's boot, #832),
              09-12-2026 (0.3.1: the tree's Janus, buildtree.janus_args, #622)
Author:       Sebastian Toyos

Three sets of discs (--set, all by default, base with --control):
    base    one per mode (0, -1, -2, -3, 1, 2), a callback that only counts (#79). Janus before #79 lost
            VDP1_FLAG_LIST_COMMITTED when the fixed and variable modes' VBLANK-IN handlers wrote their copy of the
            flags back, and called the callback again at every VBLANK-IN before the frame buffer change.
    long    the same modes with a callback of 190 lines, longer than the V blank, and the pad's Down held from
            before the first list and read at every one, then released after the counted lists, while the disc
            syncs more until it reads the release (#437). Before #437, 0 never finished its first list (the
            VBLANK-OUT handler waited for a line 0 the next VBLANK-IN's callback covered) and -1 never read the
            release (that wait held the SMPC's interrupt past the INTBACK's time, and no INTBACK went out again:
            Down stayed as the last collection left it, so held is not the check).
    vblank  the automatic mode with every list synced inside the V blank (#437): before #437 the VBLANK-OUT ended
            such a list without its callback.
Every list must finish, with one callback, and in the long set every list must read Down and the disc must read
its release.

--control takes as reference a build of the SDK before #79, with the base set only: for -2, -3, 1 and 2 the
callbacks must outnumber the lists finished (on the native emulator -2 can also leave a list unfinished for ever),
and for 0 and -1, whose handlers call it once by their own flow, they must still be one a list: the control's own
control. #437's control is no flag: the long and vblank sets run against a build of the SDK before #437 must fail.
The count is the library's own logic, so it holds on the native emulator although the screen with a cap does not
(sdk/samples/blend/main.c).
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


# The modes CMakeLists.txt builds a disc for, each tag with its interval
MODES = (("auto", 0), ("m1", -1), ("m2", -2), ("m3", -3), ("f1", 1), ("f2", 2))
# Each set's discs: (disc tag, interval)
SETS = {
	"base": MODES,
	"long": tuple(("long_" + tag, interval) for tag, interval in MODES),
	"vblank": (("vblank_auto", 0),),
}
# The modes whose VBLANK-IN handlers lost the flag before #79
FAULTY = (-2, -3, 1, 2)
# The lists each disc syncs (main.c's PASSES)
PASSES = 20
# The frames each disc runs: SDK discs start near frame 855, the slowest mode needs ~70 more, ~100 with a long callback
FRAMES = 1380
# The long set's input: Down held from this frame, before the discs wait for it (main.c's PAD_WAIT_FIELDS), to
# DOWN_UNTIL, after the counted lists end in every mode (the slowest takes ~100 frames, FRAMES says, from a start
# near DOWN_FROM), with the release lists (main.c's RELEASE_LISTS, at least a field each) still to come before FRAMES
DOWN_FROM = 880
DOWN_UNTIL = 1080
# The pad's first byte with Down pressed, its bit 5 at 0 (the SMPC reports a pressed button as 0, ST-169 section
# 3.3, as smpc_peripherals.c reads it; blend_sample.py's value)
PAD1A_DOWN = 223
# Nothing pressed
PAD_NONE = 255

LINE = re.compile(r"^interval (-?\d+) passes (\d+) callbacks (\d+)(?: pad (\d+) release (\d+))?$")


def parse_log(data: bytes) -> dict:
	"""Parse the log lines 'interval N passes P callbacks C [pad R release L]' and 'done'. Returns a dict of
	interval -> (P, C, R, L), R and L None where the line has no pad."""
	text = data.decode("ascii", errors="replace")
	result = {}
	done = False
	for line in text.splitlines():
		if line == "done":
			done = True
			continue
		m = LINE.match(line)
		if m:
			pad = int(m.group(4)) if m.group(4) is not None else None
			release = int(m.group(5)) if m.group(5) is not None else None
			result[int(m.group(1))] = (int(m.group(2)), int(m.group(3)), pad, release)
	if not done:
		raise ValueError("log does not contain 'done'")
	return result


def write_input(path):
	"""Down held from DOWN_FROM to DOWN_UNTIL, as blend_sample.py writes its steps."""
	path.write_text(json.dumps([{"frame": DOWN_FROM, "set": {"peripheral1": "pad", "pad1a": PAD1A_DOWN,
		"pad1b": PAD_NONE}}, {"frame": DOWN_UNTIL, "set": {"peripheral1": "pad", "pad1a": PAD_NONE,
		"pad1b": PAD_NONE}}]))


def count(run, base, tag, pad):
	"""Runs one disc and returns the interval's (passes, callbacks, pad, release), or a message."""
	folder = base / ("run-" + tag)
	folder.mkdir(parents=True, exist_ok=True)
	log = folder / "debug.log"
	log.unlink(missing_ok=True)
	input_path = None
	if pad:
		input_path = folder / "input.json"
		write_input(input_path)

	code, lines, _ = framecheck.run_emulator(run, base / "build" / f"vdp1_callback_{tag}.cue", FRAMES,
		folder / "frame.png", input_path, extra_args=["--mednafen-debug", str(log)])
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


def check(run, base, sets, control):
	"""Counts every disc's callbacks. Returns a list of messages; empty means right."""
	failures = []

	for name in sets:
		for tag, interval in SETS[name]:
			long_set = name == "long"
			result = count(run, base, tag, long_set)
			label = f"{name} interval {interval}"
			if isinstance(result, str):
				failures.append(f"{label}: {result}")
				continue
			got, (passes, callbacks, pad, release) = result
			said = f"{label}: {callbacks} callbacks for {passes} of {PASSES} lists"
			if long_set:
				said += f", Down read in {pad}, " + (f"its release at list {release} after them" if release
					else "its release never read")
			if got != interval:
				failures.append(f"{label}: the disc counted {got}")
			elif long_set and pad is None:
				failures.append(f"{label}: the disc wrote no pad count")
			elif control and interval in FAULTY:
				if callbacks > passes:
					print(f"control: {said}, as with the SDK before #79")
				else:
					failures.append(f"(control) {said}, expected more callbacks than lists finished")
			elif (passes == PASSES) and (callbacks == passes) and (not long_set or (pad == passes and release)):
				print(f"{'control' if control else 'PASS'}: {said}")
			else:
				failures.append(said)

	return failures


def command(cmd):
	r = subprocess.run([str(c) for c in cmd], capture_output=True, text=True)
	if r.returncode:
		raise RuntimeError(buildlog.command_failure(cmd, r))


def main():
	parser = argparse.ArgumentParser(description="The test of the VDP1 render callback's count (#79, #437).")
	parser.add_argument("reference", help="the repository's build of the sdk (its CMakeCache.txt)")
	parser.add_argument("--set", choices=sorted(SETS) + ["all"],
		help="the discs to run (default: all, base with --control)")
	parser.add_argument("--control", action="store_true", help="the reference is the SDK before #79 (--set base)")
	parser.add_argument("--keep", metavar="FOLDER", help="build and run in this folder and keep it")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()

	if args.set is None:
		args.set = "base" if args.control else "all"
	sets = list(SETS) if args.set == "all" else [args.set]
	if args.control and sets != ["base"]:
		print("vdp1_callback: --control is #79's, for --set base")
		return 2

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
		# The reference tree's Janus, built once per tree, unless these options change it (#622).
		configure += buildtree.janus_args(entries["CMAKE_CACHEFILE_DIR"], configure)
		command(configure)
		command([cmake, "--build", base / "build"])

		fails = check(run, base, sets, args.control)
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
