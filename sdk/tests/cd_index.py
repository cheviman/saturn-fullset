#!/usr/bin/env python3
"""
Name:         cd_index.py
Description:  Builds sdk/tests/cd_index and runs its discs on the native emulator: 17 files of the disc's root, one of them
              with a name only Joliet has, are looked up with a read hook set. With cdfs_index_make()'s index each must
              be the one found on the disc, with no sector read; a file that isn't there, and all of them after
              cd_block_init(), must be looked for on the disc (#1115). The control, with no index, must read.
Version:      0.1.0
Created:      28-12-2026
Modified:     28-12-2026
Author:       Sebastian Toyos

    py sdk/tests/cd_index.py <the sdk's build folder> [--keep FOLDER] [emulator options]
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

FRAMES = 9000
FILES = 17
LONG_NAME = "A\u00f1o \u20ac long name.text"
# What each step gives, and whether it reads the disc.
STEPS = {"init": (0, False), "disc": (0, True), "small": (1, True), "small_find": (0, True), "make": (None, True),
	"index": (0, False), "dots": (1, False), "missing": (1, True), "root": (1, True), "again": (0, False),
	"after_init": (0, True)}


def write_files(folder):
	folder.mkdir(parents=True, exist_ok=True)
	for i in range(FILES):
		name = f"F{i:02}.BIN" if i < FILES - 1 else LONG_NAME
		(folder / name).write_bytes(bytes([i]) * (100 * (i + 1)))


def build(build_dir, folder, files):
	entries = frt_perf.read_cache(build_dir / "CMakeCache.txt")
	sdk = pathlib.Path(entries["CMAKE_HOME_DIRECTORY"])
	cmake = os.environ.get("CMAKE") or entries.get("CMAKE_COMMAND") or "cmake"
	configure = [cmake, "-S", str(sdk / "tests" / "cd_index"), "-B", str(folder), "-G", entries["CMAKE_GENERATOR"],
		"--toolchain", entries["CMAKE_TOOLCHAIN_FILE"], f"-DSATURN_SDK={sdk.as_posix()}", f"-DCD_INDEX_FILES={files.as_posix()}",
		"-DSATURN_BUILD_SAMPLES=OFF", "-DSATURN_BUILD_TESTS=OFF"]
	for name in ("CMAKE_MAKE_PROGRAM", "CMAKE_BUILD_TYPE", "SATURN_HOST_TOOLS", "SATURN_TOOLCHAIN", "LIBYAUL_IP_DIR"):
		if entries.get(name):
			configure.append(f"-D{name}={entries[name]}")
	configure += buildtree.janus_args(entries["CMAKE_CACHEFILE_DIR"], configure)
	for cmd in (configure, [cmake, "--build", str(folder)]):
		r = subprocess.run(cmd, capture_output=True, text=True)
		if r.returncode:
			sys.exit(f"FAIL: {' '.join(cmd)}\n{(r.stdout + r.stderr)[-4000:]}")
	return folder


def judge(lines):
	"""The faults of one run's SCI lines."""
	got = {}
	for line in lines:
		words = line.split()
		if len(words) == 4 and words[0] == "cd_index":
			got[words[1]] = (int(words[2]), int(words[3]))
	faults = []
	for step, (value, reads) in STEPS.items():
		if step not in got:
			faults.append(f"{step} never came")
			continue
		if value is not None and got[step][0] != value:
			faults.append(f"{step} gave {got[step][0]}, not {value}")
		if (got[step][1] != 0) != reads:
			faults.append(f"{step} read {got[step][1]} times")
	# The disc has the program and the build's text files too.
	if got.get("make", (0, 0))[0] < FILES:
		faults.append(f"the index has {got.get('make', (0, 0))[0]} files")
	return faults


def main():
	parser = argparse.ArgumentParser(description="A folder's files found from memory.")
	parser.add_argument("build", type=pathlib.Path)
	parser.add_argument("--keep", type=pathlib.Path, help="build and run in this folder and keep it")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()
	run = framecheck.resolve_run(args)
	print(f"emulator: {run.path}")
	with tempfile.TemporaryDirectory() as tmp:
		base = (args.keep or pathlib.Path(tmp)).resolve()
		write_files(base / "files")
		folder = build(args.build, base / "build", base / "files")
		faults = {}
		for disc in ("cd_index", "cd_index_none"):
			out = base / f"sci-{disc}.txt"
			r = subprocess.run([str(run.path), str(folder / f"{disc}.cue"), str(FRAMES), run.bios, "--sci-out", str(out),
				"--sci-until", "cd_index done"] + (["--drive", args.drive] if args.drive else []), capture_output=True, text=True)
			if r.returncode != 0 or not out.is_file():
				sys.exit(f"FAIL: {disc}: the emulator exited {r.returncode}\n{r.stderr[-2000:]}")
			text = bytes(b for (_, cpu, _, b) in sci_project.parse_sci_out(out) if cpu == "master")
			faults[disc] = judge(text.decode("ascii", errors="replace").split("\n"))
			for fault in faults[disc]:
				print(f"{'FAIL' if disc == 'cd_index' else 'control'}: {fault}")
	ok = not faults["cd_index"] and any(f.startswith("index read") for f in faults["cd_index_none"])
	print("cd_index: " + ("every file found, none read" if ok else "FAIL"))
	return 0 if ok else 1


if __name__ == "__main__":
	sys.exit(main())
