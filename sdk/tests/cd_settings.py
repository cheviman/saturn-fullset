#!/usr/bin/env python3
"""
Name:         cd_settings.py
Description:  Builds sdk/tests/cd_settings and runs its disc on the native emulator with each of its drives given: every
              command libjanus sends to set the CD block's selectors, and each whose flag comes after its answer, sent
              back to back, must return 0 and the read after them must give the disc's first sector
              (cheviman/saturn-fullset#1107). On the version before, with the console's drive, the settings after a
              Reset Selector of everything are answered WAIT and come back as errors.
Version:      0.1.0
Created:      27-12-2026
Modified:     27-12-2026
Author:       Sebastian Toyos

    py sdk/tests/cd_settings.py <the sdk's build folder> [--keep FOLDER] [--drive console|ode|saroo] [emulator options]

Without --drive it runs with the console's drive and with the SAROO's.
"""

import argparse
import os
import pathlib
import subprocess
import sys
import tempfile

import buildtree
import framecheck
import frt_perf
import sci_project

FRAMES = 1500
# Every line a round prints.
COMMANDS = ("reset_all", "sector_length", "reset", "reset_all_range", "range", "reset_all_subheader", "subheader",
	"reset_all_mode", "mode", "reset_all_filter", "filter_connection", "reset_all_connection", "connection", "toc", "end",
	"subcode", "subcode_end", "sector_read", "sector_is_ip")
ROUNDS = 4


def build(build_dir, folder):
	entries = frt_perf.read_cache(build_dir / "CMakeCache.txt")
	sdk = pathlib.Path(entries["CMAKE_HOME_DIRECTORY"])
	cmake = os.environ.get("CMAKE") or entries.get("CMAKE_COMMAND") or "cmake"
	configure = [cmake, "-S", str(sdk / "tests" / "cd_settings"), "-B", str(folder), "-G", entries["CMAKE_GENERATOR"],
		"--toolchain", entries["CMAKE_TOOLCHAIN_FILE"], f"-DSATURN_SDK={sdk.as_posix()}",
		"-DSATURN_BUILD_SAMPLES=OFF", "-DSATURN_BUILD_TESTS=OFF"]
	for name in ("CMAKE_MAKE_PROGRAM", "CMAKE_BUILD_TYPE", "SATURN_HOST_TOOLS", "SATURN_TOOLCHAIN", "LIBYAUL_IP_DIR"):
		if entries.get(name):
			configure.append(f"-D{name}={entries[name]}")
	configure += buildtree.janus_args(entries["CMAKE_CACHEFILE_DIR"], configure)
	for cmd in (configure, [cmake, "--build", str(folder)]):
		r = subprocess.run(cmd, capture_output=True, text=True)
		if r.returncode:
			sys.exit(f"FAIL: {' '.join(cmd)}\n{(r.stdout + r.stderr)[-4000:]}")
	return folder / "cd_settings.cue"


def judge(lines):
	"""The faults of one run's SCI lines."""
	values = {}
	for line in lines:
		words = line.split()
		if len(words) == 4 and words[0] == "cd_settings":
			values[(int(words[1]), words[2])] = int(words[3])
	faults = []
	if values.get((0, "init")) != 0:
		faults.append(f"init returned {values.get((0, 'init'))}")
	for n in range(1, ROUNDS + 1):
		for name in COMMANDS:
			got = values.get((n, name))
			if got != 0:
				faults.append(f"round {n}: {name} " + ("never came" if got is None else f"returned {got}"))
	if "cd_settings done" not in lines:
		faults.append("never done")
	return faults


def main():
	parser = argparse.ArgumentParser(description="The CD block's settings, sent back to back.")
	parser.add_argument("build", type=pathlib.Path)
	parser.add_argument("--keep", type=pathlib.Path, help="build and run in this folder and keep it")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()
	run = framecheck.resolve_run(args)
	print(f"emulator: {run.path}")
	with tempfile.TemporaryDirectory() as tmp:
		base = args.keep or pathlib.Path(tmp)
		base.mkdir(parents=True, exist_ok=True)
		cue = build(args.build, base / "build")
		failed = 0
		for drive in ([args.drive] if args.drive else ["console", "saroo"]):
			out = base / f"sci-{drive}.txt"
			r = subprocess.run([str(run.path), str(cue), str(FRAMES), run.bios, "--drive", drive, "--sci-out", str(out),
				"--sci-until", "cd_settings done"], capture_output=True, text=True)
			if r.returncode != 0 or not out.is_file():
				sys.exit(f"FAIL: {drive}: the emulator exited {r.returncode}\n{r.stderr[-2000:]}")
			text = bytes(b for (_, cpu, _, b) in sci_project.parse_sci_out(out) if cpu == "master")
			faults = judge(text.decode("ascii", errors="replace").split("\n"))
			failed += bool(faults)
			for fault in faults[:12]:
				print(f"FAIL: {drive}: {fault}")
			print(f"{drive}: " + (f"{len(faults)} faults" if faults else
				f"{ROUNDS} rounds of {len(COMMANDS)} commands, all done"))
	print("cd_settings: " + ("FAIL" if failed else "every command done"))
	return 1 if failed else 0


if __name__ == "__main__":
	sys.exit(main())
