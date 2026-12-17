#!/usr/bin/env python3
"""
Name:         long_names.py
Description:  Full ISO 9660 names on a disc (#248) on the native emulator: builds sdk/tests/long_names's two discs
              (long_names, with ISO9660_FULL_NAMES, and the control long_names_level1, in Level 1), runs each with
              --sci-out and checks the lines the program prints: the primary volume's records of the data folder
              with the file each points at, the names SaturnRingLib's sample opens through GFS found there, and
              fopen of every file by its name in the build's folder. Built here, each disc runs twice: its image,
              and its disc folder (<name>.cd, #70), which the emulator masters in memory, with --full-names for
              long_names; control: long_names's folder without it is refused, as satdisc refuses it in Level 1.
Version:      0.4.1
Created:      29-11-2026
Modified:     16-12-2026 (0.4.1: frames counted from power on with the console drive's boot, #832),
              09-12-2026 (0.4.0: the runs stop on the program's last line, --sci-until, #621; the tree's Janus, #622)
Author:       Sebastian Toyos

Why it is built this way (#248): the names the primary volume must hold are written here from docs/decisions.md's
rule (xorriso 1.5.6's -full-iso9660-filenames, which SaturnRingLib's discs are made with), not taken from satdisc;
the control is the same program on a Level 1 disc, where the long names must be the 8.3 ones and the program
must see the difference.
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
import sci_project
from sci_out import parse_sci_out, read_cache


# The program prints its lines a few hundred frames after the BIOS hands over near frame 855 (file.py's 1980).
FRAMES = 1980
# main.c's last line, before it loops: the SCI runs stop at the end of the frame it went out in, FRAMES only the cap
# (#621). The refusal run has no --sci-out, and so no --sci-until.
LAST_LINE = "long_names: done"

# The data folder's files (long_names/CMakeLists.txt): each holds its own name and a newline.
FILES = ["CLOUDS.bin", "GROUND.bin", "TILE.bin", "testgrass.aseprite", "testgrass2.aseprite",
	"overworld_tileset_grass.aseprite"]

# Their names in the primary volume: full ISO 9660 names (the extension cut first, not below 3, name and extension
# 30 together) and Level 1 (8.3), each by docs/decisions.md's rule. The Level 1 disc has no testgrass2.aseprite.
PRIMARY = {
	"long_names": {"CLOUDS.bin": "CLOUDS.BIN", "GROUND.bin": "GROUND.BIN", "TILE.bin": "TILE.BIN",
		"testgrass.aseprite": "TESTGRASS.ASEPRITE", "testgrass2.aseprite": "TESTGRASS2.ASEPRITE",
		"overworld_tileset_grass.aseprite": "OVERWORLD_TILESET_GRASS.ASEPRIT"},
	"long_names_level1": {"CLOUDS.bin": "CLOUDS.BIN", "GROUND.bin": "GROUND.BIN", "TILE.bin": "TILE.BIN",
		"testgrass.aseprite": "TESTGRAS.ASE", "overworld_tileset_grass.aseprite": "OVERWORL.ASE"},
}

# The discs mastered with full names (saturn_add_disc's ISO9660_FULL_NAMES): their folders run with --full-names.
FULL_NAMES = {"long_names"}
# What the headless says of long_names's folder in Level 1: satdisc's refusal (testgrass.aseprite and
# testgrass2.aseprite are one name there).
LEVEL1_REFUSAL = "are both TESTGRAS.ASE;1 in ISO 9660 Level 1"

# The root line: A.BIN's size (the build's program, compared with the disc folder's A.BIN when this script built it)
# and ABS.TXT's, which saturn_add_disc writes as "empty" and a newline, LF on every system (#314).
ROOT_LINE = re.compile(r"root A\.BIN (\d+) ABS\.TXT (\d+)")
ROOT_TEXT_SIZE = len("empty\n")

# The names the sample's code opens through GFS (src/main.cxx, 796552f), and the file each must be.
GFS_NAMES = {"GROUND.BIN": "GROUND.bin", "CLOUDS.BIN": "CLOUDS.bin"}


def expected_lines(disc):
	"""The lines the program must print on a disc, sorted (the directory's order is not what is checked)."""
	lines = []
	for name, iso in PRIMARY[disc].items():
		lines.append(f"primary {iso} {len(name) + 1}: {name}")
	for iso, name in GFS_NAMES.items():
		lines.append(f"find {iso}: {name}")
	for name in FILES:
		lines.append(f"fopen data/{name}: {name}" if name in PRIMARY[disc] else f"fopen data/{name}: none")
	lines.append(LAST_LINE)
	return sorted(lines)


def main():
	parser = argparse.ArgumentParser(description="Full ISO 9660 names on a disc (#248) on the native emulator.")
	parser.add_argument("reference", nargs="?", help="the reference build of the sdk (its CMakeCache.txt)")
	parser.add_argument("--discs", metavar="DIR", help="take long_names.cue and long_names_level1.cue from DIR and build nothing")
	parser.add_argument("--keep", metavar="FOLDER", help="run in this folder and keep it")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()

	if not args.reference and not args.discs:
		parser.print_usage(sys.stderr)
		print("long_names.py: error: one of reference or --discs is required", file=sys.stderr)
		return 2

	keep = Path(args.keep).resolve() if args.keep else None
	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(f"long_names.py: {e}")
		return 2
	print(f"emulator: {run}")

	if run.kind != "native":
		print("long_names.py: --sci-out is the native emulator's (chevoz_headless, #149)", file=sys.stderr)
		return 2

	base = keep if keep else Path(tempfile.mkdtemp(prefix="janus-long-names-"))
	base.mkdir(parents=True, exist_ok=True)
	try:
		discs = {}
		folders = {}
		if args.discs:
			dirs = Path(args.discs).resolve()
			for disc in PRIMARY:
				p = dirs / f"{disc}.cue"
				if not p.is_file():
					print(f"FAIL: {p} not found")
					return 1
				discs[disc] = p
		else:
			build = Path(args.reference).resolve()
			cache = build / "CMakeCache.txt"
			if not cache.is_file():
				print(f"not found: {cache}")
				return 1
			entries = read_cache(cache)
			for name in ("CMAKE_HOME_DIRECTORY", "CMAKE_TOOLCHAIN_FILE", "CMAKE_GENERATOR"):
				if not entries.get(name):
					print(f"FAIL: {name} not in CMakeCache.txt")
					return 1
			sdk = Path(entries["CMAKE_HOME_DIRECTORY"])
			project = Path(__file__).resolve().parent / "long_names"
			cmake = os.environ.get("CMAKE") or entries.get("CMAKE_COMMAND") or "cmake"
			configure = [cmake, "-S", str(project), "-B", str(base / "build"), "-G", entries["CMAKE_GENERATOR"],
				"--toolchain", entries["CMAKE_TOOLCHAIN_FILE"], f"-DSATURN_SDK={sdk.as_posix()}",
				"-DSATURN_BUILD_SAMPLES=OFF", "-DSATURN_BUILD_TESTS=OFF"]
			for name in ("CMAKE_MAKE_PROGRAM", "CMAKE_BUILD_TYPE", "SATURN_HOST_TOOLS", "SATURN_TOOLCHAIN", "LIBYAUL_IP_DIR"):
				if entries.get(name):
					configure.append(f"-D{name}={entries[name]}")
			# The reference tree's Janus, built once per tree, unless these options change it (#622).
			configure += buildtree.janus_args(entries["CMAKE_CACHEFILE_DIR"], configure)
			# Only its two discs: the sdk's own tests and samples are other checks' to build.
			targets = ["--target"] + [f"{disc}_disc" for disc in PRIMARY]
			for cmd in (configure, [cmake, "--build", str(base / "build")] + targets):
				r = subprocess.run(cmd, capture_output=True, text=True)
				if r.returncode:
					print(buildlog.command_failure(cmd, r))
					return 1
			for disc in PRIMARY:
				p = base / "build" / f"{disc}.cue"
				if not p.is_file():
					print(f"FAIL: {p} was not built")
					return 1
				discs[disc] = p
				folder = base / "build" / f"{disc}.cd"
				if not (folder / "IP.BIN").is_file():
					print(f"FAIL: {folder} is not a disc folder")
					return 1
				folders[disc] = folder

		failed = False
		# Each disc's image, then its folder (#70) as the emulator masters it, in the disc's names.
		runs = [(disc, disc, cue, []) for disc, cue in discs.items()]
		runs += [(f"{disc} folder", disc, folder, ["--full-names"] if disc in FULL_NAMES else [])
			for disc, folder in folders.items()]
		if "long_names" in folders:
			# The control: the full names folder in Level 1 is refused, naming the two files.
			cmd = [str(run.path), str(folders["long_names"]), str(FRAMES), run.bios]
			r = subprocess.run(cmd, capture_output=True, text=True)
			if r.returncode == 0 or LEVEL1_REFUSAL not in r.stdout + r.stderr:
				print(f"FAIL long_names folder without --full-names: exit {r.returncode}, want satdisc's refusal "
					f"({LEVEL1_REFUSAL})\n{(r.stdout + r.stderr)[-2048:]}")
				failed = True
			else:
				print(f"PASS long_names folder without --full-names: refused ({LEVEL1_REFUSAL})")
		for label, disc, cue, extra in runs:
			out_file = base / f"{label.replace(' ', '-')}-sci-out.txt"
			cmd = [str(run.path), str(cue), str(FRAMES), run.bios, "--sci-out", str(out_file),
				*sci_project.until_args(run, LAST_LINE)] + extra
			r = subprocess.run(cmd, capture_output=True, text=True)
			if r.returncode != 0 or not out_file.is_file():
				print(f"FAIL {label}: exit {r.returncode}\n{r.stderr[-4096:]}")
				failed = True
				continue
			try:
				lines = parse_sci_out(out_file)
			except ValueError as e:
				print(f"FAIL {label}: {e}")
				failed = True
				continue
			text = bytes(b for (_, cpu, _, b) in lines if cpu == "master").decode("ascii", errors="replace")
			got = sorted(l for l in text.split("\n") if l and not l.startswith("root "))
			want = expected_lines(disc)
			roots = [ROOT_LINE.fullmatch(l) for l in text.split("\n") if l.startswith("root ")]
			program = (base / "build" / f"{disc}.cd" / "A.BIN") if disc in folders else None
			want_program = program.stat().st_size if program else None
			if len(roots) != 1 or not roots[0] or int(roots[0].group(2)) != ROOT_TEXT_SIZE or (
				want_program is not None and int(roots[0].group(1)) != want_program):
				print(f"FAIL {label}: the root line is {[l for l in text.split(chr(10)) if l.startswith('root ')]}, want "
					f"A.BIN {want_program if want_program is not None else '<any>'} ABS.TXT {ROOT_TEXT_SIZE}")
				failed = True
				continue
			if got != want:
				print(f"FAIL {label}:")
				for l in sorted(set(want) - set(got)):
					print(f"     missing: {l}")
				for l in sorted(set(got) - set(want)):
					print(f"     extra:   {l}")
				failed = True
			else:
				print(f"PASS {label}: {len(got)} lines, {roots[0].group(0)}")

		if failed:
			return 1
		print("long_names: the primary volume holds the full names, each pointing at its file, the names the sample "
			"opens are found there, and fopen finds every file by its build name; the Level 1 control differs as it must")
		return 0
	finally:
		if not keep:
			shutil.rmtree(base, ignore_errors=True)


if __name__ == "__main__":
	sys.exit(main())
