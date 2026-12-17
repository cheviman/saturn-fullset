"""
Name:         meter_limits.py
Description:  The performance meter's limits (#29) on the native emulator: builds sdk/tests/meter_limits from a
              reference build of the sdk and runs its discs, reading the lines each writes to Mednafen's debug port.
              The fields disc: a frame of 999 fields shows " 999", and one of more shows ">999" and leaves "us"
              before it as it was. The mic3d disc: a frame with mic3d_init() in its middle gives the figures of one
              without it (#415 kept it so in libmic3d built with MIC3D_PERF=1, a build gone since #430). Its
              control, which calls cpu_perf_init() after mic3d_init(), must not.
              Control of the fields: --sdk a tree whose libmeter writes the count as it is; it must fail.
Version:      0.2.3
Created:      03-12-2026
Modified:     16-12-2026 (0.2.3: frames counted from power on with the console drive's boot, #832),
              09-12-2026 (0.2.2: the tree's Janus, buildtree.janus_args, #622)
              05-12-2026 (#29: the make build's discs)
Author:       Sebastian Toyos

    py sdk/tests/meter_limits.py reference [--sdk FOLDER] [--keep FOLDER] [--make FOLDER] [emulator options]

--make also runs the make build's two discs (meter_limits/make/Makefile, its header says how to build them).

THE REFERENCE is external: the fields are counted by the program's waits for VBLANK-IN and by the meter's own count of
the VBLANK-INs, the row's layout is perf_meter.h's (two columns of "us" at 21, three of fields at 24), and a frame
with mic3d_init() in it is compared with one of the same fields without it.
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
from sci_out import read_cache

# SDK discs reach their program near frame 855 with the US BIOS. The fields disc waits 2004 fields and some; the
# mic3d ones some 30.
FRAMES = {"meter_limits_fields": 3080, "meter_limits_mic3d": 1380, "meter_limits_mic3d_control": 1380}

# #29: the make build's discs (meter_limits/make/Makefile), and what a disc folder holds beside IP.BIN and the
# program, as build.post.iso-cue.mk writes them: the native boots none without them.
MAKE_DISCS = ("meter_limits_fields", "meter_limits_mic3d")
DISC_TEXTS = ("ABS.TXT", "BIB.TXT", "CPY.TXT")

# fields.c's frames.
FIELDS_MOST = 999
# perf_meter.h's row: PERF_METER_COLUMNS, "us" at column 21, the fields' '>' at 23 and their three digits at 24.
COLUMNS = 34
UNIT_AT = 21
MARK_AT = 23
FIELDS_END = 27
# mic3d.c's FRAME_FIELDS, perf_meter.h's PERF_METER_EXACT, and how far apart two frames of the same fields may be: a
# wrap of FRC is 19,500 us, and the polling of the wait is far less.
FRAME_FIELDS = 12
MARK_EXACT = 2
TOLERANCE_US = 1000

FIELDS_LINE = re.compile(r"^meter_limits fields (\d+) row \[(.*)\]\s*$", re.M)
FRAME_LINE = re.compile(r"^meter_limits (without|with) fields (\d+) mark (\d+) us (\d+)\s*$", re.M)


def check_fields(text):
	rows = FIELDS_LINE.findall(text)
	if len(rows) != 2:
		return [f"{len(rows)} rows, not 2"]
	faults = []
	for count, row in ((int(c), r) for c, r in rows):
		print(f"     a frame of {count} fields: [{row}]")
		if len(row) != COLUMNS:
			faults.append(f"the row is {len(row)} characters, not {COLUMNS}")
			continue
		want = f">{FIELDS_MOST}" if count > FIELDS_MOST else f" {count:>3}"
		if row[UNIT_AT:UNIT_AT + 2] != "us" or row[MARK_AT:FIELDS_END] != want:
			faults.append(f"{count} fields: columns {UNIT_AT}-{FIELDS_END - 1} are "
				f"{row[UNIT_AT:FIELDS_END]!r}, not {'us' + want!r}")
	if int(rows[0][0]) != FIELDS_MOST or int(rows[1][0]) <= FIELDS_MOST:
		faults.append(f"the frames are of {rows[0][0]} and {rows[1][0]} fields, not {FIELDS_MOST} and more")
	return faults


def check_mic3d(text):
	frames = {name: (int(f), int(m), int(us)) for name, f, m, us in FRAME_LINE.findall(text)}
	if set(frames) != {"without", "with"}:
		return [f"the lines of the frames: {sorted(frames)}"]
	faults = []
	for name, (fields, mark, us) in frames.items():
		print(f"     {name} mic3d_init: {fields} fields, mark {mark}, {us} us")
		if fields != FRAME_FIELDS:
			faults.append(f"{name}: {fields} fields, not {FRAME_FIELDS}")
		if mark != MARK_EXACT:
			faults.append(f"{name}: the total isn't known (mark {mark})")
	apart = frames["with"][2] - frames["without"][2]
	if abs(apart) > TOLERANCE_US:
		faults.append(f"the frame with mic3d_init() is {apart} us from the one without, over {TOLERANCE_US}")
	return faults


def run_disc(run, base, name, disc, image, frames):
	"""Runs one disc (image: its .cue, or a disc folder) and checks its lines as `disc`'s. Returns 1 if it failed."""
	text = base / f"{name}.txt"
	png = base / f"{name}.png"
	code, _, stderr = framecheck.run_emulator(run, image, frames, png, extra_args=["--mednafen-debug", str(text)])
	if code != 0:
		print(f"FAIL {name}: the emulator ended with {code}: {stderr.strip()[-400:]}")
		return 1
	lines = text.read_bytes().decode("latin-1")
	if "meter_limits done" not in lines:
		print(f"FAIL {name}: the program didn't end in {frames} frames: {lines[-400:]!r}")
		return 1
	faults = check_fields(lines) if disc.endswith("fields") else check_mic3d(lines)
	if disc.endswith("control"):
		if faults:
			print(f"ok   {name}: the control fails, as it must: {faults[-1]}")
			return 0
		print(f"FAIL {name}: the control passes, so the test can't tell a count put back to 0")
		return 1
	for f in faults:
		print(f"FAIL {name}: {f}")
	if faults:
		return 1
	print(f"ok   {name}")
	return 0


def run_make(run, base, folder):
	"""#29: the make build's discs. meter_limits/make/Makefile built each into folder/<disc>, by hand, on Janus
	installed by make: the make build needs make and a POSIX shell, which this test doesn't. Each goes on a disc
	folder as the iso step would put it (build.post.iso-cue.mk) and is checked as the CMake disc of its name."""
	failed = 0
	for disc in MAKE_DISCS:
		built = folder / disc
		program, ip = built / f"{disc}.bin", built / "IP.BIN"
		if not (program.is_file() and ip.is_file()):
			print(f"FAIL make {disc}: no {program} or {ip}: build meter_limits/make/Makefile with "
				f"PROGRAM={disc} SH_BUILD_DIR={built} first")
			failed += 1
			continue
		image = base / f"disc-make-{disc}"
		shutil.rmtree(image, ignore_errors=True)
		image.mkdir(parents=True)
		shutil.copyfile(ip, image / "IP.BIN")
		shutil.copyfile(program, image / "A.BIN")
		for name in DISC_TEXTS:
			(image / name).write_text("empty\n")
		failed += run_disc(run, base, f"make-{disc}", disc, image, FRAMES[disc])
	return failed


def main():
	parser = argparse.ArgumentParser(description="The performance meter's limits (#29) on the native emulator.")
	parser.add_argument("reference", help="the reference build of the sdk (its CMakeCache.txt)")
	parser.add_argument("--sdk", metavar="FOLDER", help="the sdk to test in place of the reference's (the control)")
	parser.add_argument("--keep", metavar="FOLDER", help="build in this folder and keep it")
	parser.add_argument("--make", metavar="FOLDER", help="also run the make build's discs, built by "
		"meter_limits/make/Makefile into FOLDER/meter_limits_fields and FOLDER/meter_limits_mic3d")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()

	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(f"meter_limits.py: {e}")
		return 2
	if run.kind != "native":
		print("meter_limits.py: --mednafen-debug is the native emulator's (chevoz_headless)")
		return 2
	print(f"emulator: {run}")

	cache = Path(args.reference).resolve() / "CMakeCache.txt"
	if not cache.is_file():
		print(f"not found: {cache}")
		return 1
	entries = read_cache(cache)
	for name in ("CMAKE_HOME_DIRECTORY", "CMAKE_TOOLCHAIN_FILE", "CMAKE_GENERATOR"):
		if not entries.get(name):
			print(f"FAIL: {name} not in CMakeCache.txt")
			return 1
	sdk = Path(args.sdk).resolve() if args.sdk else Path(entries["CMAKE_HOME_DIRECTORY"])
	cmake = os.environ.get("CMAKE") or entries.get("CMAKE_COMMAND") or "cmake"
	print(f"sdk: {sdk}")

	keep = Path(args.keep).resolve() if args.keep else None
	base = keep if keep else Path(tempfile.mkdtemp(prefix="janus-meter_limits-"))
	base.mkdir(parents=True, exist_ok=True)
	try:
		out = base / "build"
		configure = [cmake, "-S", str(Path(__file__).resolve().parent / "meter_limits"), "-B", str(out),
			"-G", entries["CMAKE_GENERATOR"],
			"--toolchain", entries["CMAKE_TOOLCHAIN_FILE"],
			f"-DSATURN_SDK={sdk.as_posix()}",
			"-DSATURN_BUILD_SAMPLES=OFF",
			"-DSATURN_BUILD_TESTS=OFF"]
		for name in ("CMAKE_MAKE_PROGRAM", "CMAKE_BUILD_TYPE", "SATURN_HOST_TOOLS", "SATURN_TOOLCHAIN",
				"LIBYAUL_IP_DIR"):
			if entries.get(name):
				configure.append(f"-D{name}={entries[name]}")
		# The reference tree's Janus, built once per tree, unless these options change it (#622).
		configure += buildtree.janus_args(entries["CMAKE_CACHEFILE_DIR"], configure)
		r = subprocess.run(configure, capture_output=True, text=True)
		if r.returncode:
			print(buildlog.command_failure(configure, r))
			return 1
		build = [cmake, "--build", str(out), "--target"] + [f"{d}_disc" for d in FRAMES]
		r = subprocess.run(build, capture_output=True, text=True)
		if r.returncode:
			print(buildlog.command_failure(build, r))
			return 1

		failed = 0
		for disc, frames in FRAMES.items():
			failed += run_disc(run, base, disc, disc, out / f"{disc}.cue", frames)
		if args.make:
			failed += run_make(run, base, Path(args.make).resolve())
	finally:
		if not keep:
			shutil.rmtree(base, ignore_errors=True)

	print(f"{'PASS' if not failed else 'FAIL'}: meter_limits, {failed} discs failed")
	return 1 if failed else 0


if __name__ == "__main__":
	sys.exit(main())
