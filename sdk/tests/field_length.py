#!/usr/bin/env python3
"""
Name:         field_length.py
Description:  Builds sdk/tests/field_length and runs its two discs (320 and 352 mode) on the native emulator (issue
              #197): each sums the FRT at phi/32 over 600 VBLANK-INs and prints the cycles a field takes, and this
              script checks the ticks against the console's.
Version:      0.3.0
Created:      27-11-2026
Modified:     21-12-2026 (0.3.0: a disc's run stops on its line, --sci-until-prefix, cheviman/saturn-chevoz#257),
              16-12-2026 (0.2.3: frames counted from power on with the console drive's boot, #832),
              09-12-2026 (0.2.2: the tree's Janus, buildtree.janus_args, #622)
Author:       Sebastian Toyos

Why it is built this way (issue #197): the reference is external. The ticks are the console's field, measured on a US
Model 2 (MK-80000A) with SAROO firmware 0.9 and the console's BIOS, 26-11-2026 (#197) and 28-11-2026 (#241, the
interrupt sums checked), so a disc's ticks are checked against
the console, not against what an emulator once measured; within 1 tick. The discs print through the master's SCI, so
they are run with --sci-out, the native emulator's (#149); NTSC only, the console measured being a US one.

The ticks checked are the disc's interrupt sum (#241): the FRT read first thing in VBLANK-IN's interrupt, the master
asleep, so the first and the last read have the same delay after their VBLANK-IN and the sum is the field's. The
polled sum (#197's way, TVSTAT polled) is printed and not checked: its delay moves with where the code sits, two
ticks on the native with nothing measured changed. --pad N builds the discs with N NOPs of code the measurement
doesn't run (main.c's FIELD_LENGTH_PAD), which moves the code after it: the interrupt sum must not move with it.

--control swapped: each disc is compared against the other mode's console ticks; both must fail that comparison, and
the control then passes. The native before #197 (447,523 cycles a field in both modes) fails the plain run.

The test runs as the frame checks run (framecheck.py): the emulator and the BIOS come from sdk/tests/emulator.ini,
and --emulator, --config, --bios and --bios-dir override it.

    py sdk/tests/field_length.py <repository's build of the sdk> [--emulator native|htmlsaturn|PATH] [--config INI]
        [--bios us|eur|jp|PATH] [--bios-dir DIR] [--keep <folder>] [--control swapped] [--pad N]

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
import threading
from pathlib import Path

import buildlog
import buildtree
import framecheck
import sci_project
from sci_out import parse_sci_out, read_cache


# Frames the emulator runs: an SDK disc reaches its program near frame 855, then twice 10 settle fields and 600
# measured ones (polled, then in the interrupt).
FRAMES = 2280

# The start of the one line the program prints, after its measurement (main.c): the rest is what it measured. A run
# stops at the end of the frame the line came in (frames 2078 and 2083, 21-12-2026), FRAMES only the cap
# (cheviman/saturn-chevoz#257).
LINE_START = "field_length: rate "

# The window for the ticks: the sum is a count of whole ticks between two reads, so where the first read falls in
# its tick can make it one more or one less than the field's cycles give. The console's own interrupt sum moved by
# one in one of its four runs (8,422,575 and 8,422,576, 28-11-2026, #241): the window holds it.
TICKS_WINDOW = 1

# What the program measures (sdk/tests/field_length/main.c): FIELDS fields, the FRT at phi/32, and the rate the
# console's region gives, 60 Hz for the US BIOS.
FIELDS = 600
FRT_CYCLES_PER_TICK = 32
RATE_NTSC = 60

# The console's ticks over 600 fields, US Model 2 (MK-80000A), SAROO firmware 0.9, the console's BIOS: disc 0.3.0's
# interrupt sums with pad 0, 28-11-2026 (#241), 449,204.00 and 478,660.00 cycles a field, 600 x 263 x 1708 / 32 and
# 600 x 263 x 1820 / 32. With pad 5 the console read 8,422,576 and 8,974,875. #197's polled sums (0.2.0, 26-11-2026)
# were 8,422,575 and 8,974,874.
CONSOLE_TICKS = {
	320: 8422575,
	352: 8974875,
}


def parse_field_line(text):
	"""The field_length line's fields as a dict, or None when no line matches."""
	for line in text.splitlines():
		match = re.match(re.escape(LINE_START) + r'(\d+) mode (\d+) fields (\d+) ticks (\d+) cycles_x100 (\d+) polled (\d+)',
			line)
		if match:
			return {
				"rate": int(match.group(1)),
				"mode": int(match.group(2)),
				"fields": int(match.group(3)),
				"ticks": int(match.group(4)),
				"cycles_x100": int(match.group(5)),
				"polled": int(match.group(6)),
			}
	return None


def run_disc(run, cue, base, name):
	"""Runs the disc with --sci-out, returns (code, text, stderr_tail) or (code, None, stderr_tail) on failure."""
	out_dir = base / f"run-{name}"
	out_dir.mkdir(parents=True, exist_ok=True)
	sci_out_file = out_dir / "sci-out.txt"

	cmd = [str(run.path), str(cue), str(FRAMES), run.bios, "--sci-out", str(sci_out_file),
		*sci_project.until_args(run, sci_project.Prefix(LINE_START))]

	stderr_tail = bytearray()

	def drain_stderr(proc):
		for chunk in iter(lambda: proc.stderr.read(65536), b""):
			stderr_tail.extend(chunk)
			del stderr_tail[:-4096]

	proc = subprocess.Popen(cmd, stdout=subprocess.DEVNULL, stderr=subprocess.PIPE)
	t = threading.Thread(target=drain_stderr, args=(proc,))
	t.start()
	try:
		proc.wait(timeout=600)
	except subprocess.TimeoutExpired:
		proc.kill()
		proc.wait()
		t.join()
		return proc.returncode, None, bytes(stderr_tail).decode('latin-1')
	t.join()

	if proc.returncode not in (0, 1):
		return proc.returncode, None, bytes(stderr_tail).decode('latin-1')

	if not sci_out_file.is_file():
		return proc.returncode, None, bytes(stderr_tail).decode('latin-1')

	try:
		lines = parse_sci_out(sci_out_file)
	except ValueError:
		return proc.returncode, None, bytes(stderr_tail).decode('latin-1')

	master_bytes = bytes(b for (f, c_cpu, c, b) in lines if c_cpu == "master")
	text = master_bytes.decode("latin-1")

	return proc.returncode, text, bytes(stderr_tail).decode('latin-1')


def main():
	parser = argparse.ArgumentParser(description="The field's length test (issue #197): ticks against the console's.")
	parser.add_argument("build", help="the repository's build of the sdk (its CMakeCache.txt)")
	parser.add_argument("--keep", metavar="FOLDER", help="build and run in this folder and keep it")
	parser.add_argument("--control", choices=["swapped"],
		help="swapped: each disc is compared against the other mode's console ticks; both must FAIL")
	parser.add_argument("--pad", type=int, metavar="N",
		help="build the discs with N NOPs of code the measurement doesn't run (#241)")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()
	keep = Path(args.keep).resolve() if args.keep else None
	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(f"field_length: {e}")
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
	project = sdk / "tests" / "field_length"
	if not (project / "CMakeLists.txt").is_file():
		print(f"not found: {project / 'CMakeLists.txt'}")
		return 1

	cmake = os.environ.get("CMAKE") or entries.get("CMAKE_COMMAND") or "cmake"

	base = keep if keep else Path(tempfile.mkdtemp(prefix="janus-field-"))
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
		# Always given, so a kept folder configured with a pad doesn't keep it (0: no pad).
		configure.append(f"-DFIELD_LENGTH_PAD={args.pad or 0}")
		for cmd in (configure, [cmake, "--build", str(base / "build")]):
			r = subprocess.run(cmd, capture_output=True, text=True)
			if r.returncode:
				print(buildlog.command_failure(cmd, r))
				return 1

		cue_320 = base / "build" / "field_length.cue"
		cue_352 = base / "build" / "field_length_352.cue"
		if not cue_320.is_file() or not cue_352.is_file():
			print(f"FAIL: discs not built: {cue_320}, {cue_352}")
			return 1

		failed = False
		# The discs that ran and read other ticks than the ones compared: what the control must see on both.
		ticks_failed = 0

		# Run and check each disc.
		discs = [
			("field_length", cue_320, 320),
			("field_length_352", cue_352, 352),
		]

		for name, cue, mode in discs:
			# The control compares against the other mode's console ticks.
			if args.control:
				other_mode = 352 if mode == 320 else 320
				expected_ticks = CONSOLE_TICKS[other_mode]
			else:
				expected_ticks = CONSOLE_TICKS[mode]

			code, text, stderr = run_disc(run, cue, base, name)

			if code not in (0, 1):
				print(f"FAIL: {name}: {run.kind} on {cue.name}, {FRAMES} frames (exit {code})\n"
					+ f"{stderr[-2000:]}")
				failed = True
				continue

			parsed = parse_field_line(text) if text is not None else None
			if parsed is None:
				print(f"FAIL: {name}: no field_length line in the master's SCI output\n{stderr[-2000:]}")
				failed = True
				continue

			rate = parsed["rate"]
			fields = parsed["fields"]
			ticks = parsed["ticks"]
			cycles_x100 = parsed["cycles_x100"]
			cycles = cycles_x100 / 100.0
			polled = parsed["polled"]

			if rate != RATE_NTSC or parsed["mode"] != mode or fields != FIELDS:
				print(f"FAIL: {name}: rate {rate} mode {parsed['mode']} fields {fields}, "
					f"expected rate {RATE_NTSC} mode {mode} fields {FIELDS}")
				failed = True
				continue

			console_cycles = expected_ticks * FRT_CYCLES_PER_TICK / FIELDS
			if abs(ticks - expected_ticks) <= TICKS_WINDOW:
				print(f"ok: {name}: native ticks {ticks} ({cycles:.2f} cycles/field), "
					f"console {expected_ticks} ({console_cycles:.2f} cycles/field), polled {polled}")
			else:
				print(f"FAIL: {name}: native ticks {ticks} ({cycles:.2f} cycles/field), "
					f"console {expected_ticks} ({console_cycles:.2f} cycles/field), "
					f"diff {ticks - expected_ticks}, polled {polled}")
				failed = True
				ticks_failed += 1

		if args.control:
			if ticks_failed == len(discs):
				print("PASS: control caught: every disc failed, as expected against a right emulator")
				return 0
			else:
				print("FAILED: control not caught: some disc passed, as expected against a broken emulator")
				return 1
		else:
			if failed:
				print("FAILED")
				return 1
			print("PASS")
			return 0
	finally:
		if not keep:
			shutil.rmtree(base, ignore_errors=True)


if __name__ == "__main__":
	sys.exit(main())
