#!/usr/bin/env python3
"""
Name:         vdp1_time.py
Description:  The test of the VDP1's time (#1178): builds sdk/tests/vdp1_time, runs the disc with the performance meter
              and the one with libjanus alone on the native emulator, and checks what nm shows in each program.
Version:      0.1.0
Created:      29-12-2026
Modified:     29-12-2026
Author:       Sebastian Toyos

What it checks:
- every drawing of the steps that end is measured (exact, or at most), and the one with no end is at least;
- the meter's figure is vdp1_sync_time_get's;
- a list twice as long takes about twice as long, in every interval and change option: the control, which a figure
  that doesn't follow the list fails;
- the two programs, with the meter and without, give the same figures;
- nm: a program that asks for no figure has none of it, the meter with PERF_METER_OUTPUT_PROGRAM links no dbgio, and
  with dbgio's text it does.

The emulator's own cycles are the reference in sdk/tests/perf_meter.py, whose figure is this one.

    python3 sdk/tests/vdp1_time.py <repository's build of the sdk> [--keep FOLDER] [--emulator native|PATH]
        [--config INI] [--bios us|eur|jp|PATH]
"""

import argparse
import os
import shutil
import statistics
import subprocess
import sys
import tempfile
from pathlib import Path

import buildlog
import buildtree
import framecheck
from frt_perf import read_cache

PROJECT = "vdp1_time"
# main.c's record, in VDP2 VRAM.
RECORD_OFFSET = 0x50000
DONE = 0x1178D07E
WORDS = 7
# main.c's steps: (interval, change, polygons, endless), TEST_FRAMES each.
STEPS = [(interval, change, polygons, False) for interval, change in
	((-1, "drawn"), (1, "drawn"), (0, "drawn"), (-1, "commit"), (-1, "together")) for polygons in (12, 24)]
STEPS.append((1, "drawn", 1, True))
STEP_FRAMES = 8
# The first frames of a step still hold the step before.
SKIP = 3
# Frames run: the boot's and the steps'.
FRAMES = 1400
# vdp1_sync_time_mark_t.
UNKNOWN, NONE, EXACT, AT_MOST, AT_LEAST = range(5)
MARKS = ["unknown", "none", "exact", "at most", "at least"]
# A list twice as long: its time over the short one's.
RATIO = (1.6, 2.4)
# Symbols as nm gives them, a C name with one more underscore. LTO inlines vdp1_sync_time_init and dbgio_init into
# their only callers, so neither is looked for where it has to be there.
ABSENT = ("_vdp1_sync_time_init", "_vdp1_sync_time_get", "___vdp1_sync_plot_hook_set", "___vdp1_sync_list_started",
	"___vdp1_sprite_end_calls", "__plot", "__sprite_end")
PRESENT = "_vdp1_sync_time_get"
DBGIO = ("_dbgio_dev_init", "_dbgio_display_set", "__vt_parse_state_table", "__page_memory")


def build(args, base):
	cache = Path(args.build).resolve() / "CMakeCache.txt"
	entries = read_cache(cache)
	sdk = Path(entries["CMAKE_HOME_DIRECTORY"])
	cmake = os.environ.get("CMAKE") or entries.get("CMAKE_COMMAND") or "cmake"
	out = base / "build"
	configure = [cmake, "-S", str(sdk / "tests" / PROJECT), "-B", str(out), "-G", entries["CMAKE_GENERATOR"],
		"--toolchain", entries["CMAKE_TOOLCHAIN_FILE"], f"-DSATURN_SDK={sdk.as_posix()}",
		"-DSATURN_BUILD_SAMPLES=OFF", "-DSATURN_BUILD_TESTS=OFF"]
	for name in ("CMAKE_MAKE_PROGRAM", "CMAKE_BUILD_TYPE", "SATURN_HOST_TOOLS", "SATURN_TOOLCHAIN", "LIBYAUL_IP_DIR"):
		if entries.get(name):
			configure.append(f"-D{name}={entries[name]}")
	configure += buildtree.janus_args(entries["CMAKE_CACHEFILE_DIR"], configure)
	for cmd in (configure, [cmake, "--build", str(out), "-j", "2"]):
		r = subprocess.run(cmd, capture_output=True, text=True)
		if r.returncode:
			print(buildlog.command_failure(cmd, r))
			return None, None
	cached = read_cache(out / "CMakeCache.txt")
	return out, cached["CMAKE_NM"]


def symbols(nm, elf):
	lines = subprocess.run([nm, str(elf)], capture_output=True, text=True, check=True).stdout.splitlines()
	# Without the suffixes LTO gives a static's name.
	return {line.split()[-1].split(".")[0] for line in lines if line.split()}


def check(fails, good, text):
	print(("ok   " if good else "FAIL ") + text)
	if not good:
		fails.append(text)


def check_nm(fails, nm, discs):
	found = {name: symbols(nm, discs / (name + ".elf")) for name in
		("vdp1_time", "vdp1_time_alone", "vdp1_time_none", "vdp1_time_dbgio")}
	for name in ABSENT:
		check(fails, name not in found["vdp1_time_none"], f"nm: a program that asks for no figure has no {name}")
	check(fails, PRESENT in found["vdp1_time_alone"], f"nm: one that asks has {PRESENT}")
	check(fails, "_dbgio_init" not in found["vdp1_time"], "nm: the meter with the program's output has no _dbgio_init")
	for name in DBGIO:
		check(fails, name not in found["vdp1_time"], f"nm: the meter with the program's output has no {name}")

		check(fails, name in found["vdp1_time_dbgio"], f"nm: the meter with dbgio's text has {name}")


def read_frames(vram):
	def word(i):
		at = RECORD_OFFSET + 4 * i
		return int.from_bytes(vram[at:at + 4], "big")

	if word(0) != DONE:
		raise RuntimeError("the program didn't write its record")
	return [[word(2 + WORDS * f + w) for w in range(WORDS)] for f in range(word(1))]


def check_frames(fails, disc, frames, meter):
	"""Each step's figures; returns their medians, one a step."""
	check(fails, len(frames) == len(STEPS) * STEP_FRAMES, f"{disc}: {len(frames)} frames recorded")
	medians = []
	for s, (interval, change, polygons, endless) in enumerate(STEPS):
		step = f"{disc}: interval {interval}, {change}, {polygons} polygons" + (", no end" if endless else "")
		own = frames[s * STEP_FRAMES + SKIP:(s + 1) * STEP_FRAMES]
		marks = [f[1] >> 8 for f in own]
		if endless:
			good = all(m == AT_LEAST for m in marks)
		else:
			good = all(m in (EXACT, AT_MOST) for m in marks)
		ticks = statistics.median(f[0] for f in own)
		medians.append(ticks)
		check(fails, good and ticks > 0 and own[-1][2] > own[0][2],
			f"{step}: {ticks} ticks, {', '.join(sorted({MARKS[m] if m < len(MARKS) else str(m) for m in marks}))}, "
			f"{own[-1][2] - own[0][2]} drawings")
		if meter:
			# A drawing that ended between the reads gives the meter's update either figure.
			apart = [f for f in own if f[3] not in (f[0], f[5]) or (f[2] == f[6] and f[4] != f[1])]
			check(fails, not apart, f"{step}: the meter's figure is vdp1_sync_time_get's" + (
				f", but {len(apart)} frames: {apart[0]}" if apart else ""))
	for s in range(0, len(STEPS) - 1, 2):
		interval, change, _, _ = STEPS[s]
		ratio = medians[s + 1] / medians[s] if medians[s] else 0
		check(fails, RATIO[0] <= ratio <= RATIO[1],
			f"{disc}: interval {interval}, {change}: twice the list takes {ratio:.2f} times as long")
	return medians


def run_disc(run, discs, disc, base):
	out = base / ("run-" + disc)
	out.mkdir(parents=True, exist_ok=True)
	code, lines, stderr = framecheck.run_emulator(run, discs / (disc + ".cue"), FRAMES, out / "frame.png", None,
		out / "dump")
	if code != 0:
		raise RuntimeError(f"the emulator exited {code}: {lines} {stderr[-500:]}")
	return read_frames((out / "dump" / "vdp2-vram.bin").read_bytes())


def main():
	parser = argparse.ArgumentParser(description="The test of the VDP1's time (issue #1178).")
	parser.add_argument("build", help="the repository's build of the sdk (its CMakeCache.txt)")
	parser.add_argument("--keep", metavar="FOLDER", help="build and run in this folder and keep it")
	parser.add_argument("--discs", metavar="FOLDER", help="check discs already built in this folder, with --nm")
	parser.add_argument("--nm", help="the toolchain's nm, with --discs")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()

	run = framecheck.resolve_run(args)
	print(f"emulator: {run}")
	base = Path(args.keep).resolve() if args.keep else Path(tempfile.mkdtemp(prefix="janus-vdp1-time-"))
	base.mkdir(parents=True, exist_ok=True)
	try:
		discs, nm = (Path(args.discs).resolve(), args.nm) if args.discs else build(args, base)
		if discs is None:
			return 1
		fails = []
		check_nm(fails, nm, discs)
		with_meter = check_frames(fails, "vdp1_time", run_disc(run, discs, "vdp1_time", base), True)
		alone = check_frames(fails, "vdp1_time_alone", run_disc(run, discs, "vdp1_time_alone", base), False)
		# The handlers' code differs a little between the two programs; the drawings are the same.
		apart = [(a, b) for a, b in zip(with_meter[:-1], alone[:-1]) if abs(a - b) > max(64, a // 20)]
		check(fails, not apart, f"with the meter and without it, the same figures{': ' + str(apart) if apart else ''}")
		print("vdp1_time: " + (f"{len(fails)} failed" if fails else "passed"))
		return 1 if fails else 0
	finally:
		if not args.keep:
			shutil.rmtree(base, ignore_errors=True)


if __name__ == "__main__":
	sys.exit(main())
