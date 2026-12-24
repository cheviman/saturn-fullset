#!/usr/bin/env python3
"""
Name:         asset_disc.py
Description:  A converted asset as a file for the disc (#913): the same sources converted by saturn_add_asset, linked, and
              by saturn_asset_file, on the disc, in every format a file can have, two of them packed. The program reads
              each file from the native's drive and compares every array in it, where the file's header says it is, with
              the linked one, whose bytes are the compiler's.
Version:      0.3.0
Created:      24-12-2026
Modified:     24-12-2026 (0.3.0: a mesh with levels of detail, #1015)
              24-12-2026 (0.2.0: a mesh with lookup tables and a colour bank, #704)
Author:       Sebastian Toyos

The control is the same program changing one byte of each array it has read: every array's comparison must fail and
every file's size must still be right. The bytes of the linked arrays are external to satasset's writer of files: the
SH-2 compiler makes them from the C, libmic3d's bit fields among them.

    py sdk/tests/asset_disc.py <repository's build of the sdk> [--keep <folder>] [--emulator native|PATH]
        [--config INI] [--bios us|eur|jp|PATH] [--bios-dir DIR]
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
from libgimbal import run_disc
from sci_out import read_cache

# The files and how many arrays each has, as main.c's table.
FILES = {"PICTURE.RGB": 1, "CELLS4.PAL": 2, "CELLS8.PAL": 2, "PLANE.TIL": 3, "BIG.TIL": 3, "SHEET.SPR": 2,
	"SPRITE8.SPR": 2, "SPRITE16.SPR": 1, "GLYPHS.FNT": 5, "HOUSE.MSH": 5, "MODEL.MSH": 7, "COLORS.MSH": 7, "LIT.MSH": 7, "LAMPS.MSH": 9,
	"CASK.MSH": 7,
	"TONE16.PCM": 1, 	"TONE8.PCM": 1, "TUNE.SNG": 1}
MESHES = {"MODEL_MESH", "HOUSE_MESH", "CASK_LEVELS"}
# The program starts near frame 855 (#832); the run stops at its last line (#621), this is only the cap.
FRAMES = 3000
LAST_LINE = "asset_disc: end"
LINE = re.compile(r"^asset_disc: (\S+) (PASS|FAIL) (\d+)$", re.M)


def main():
	parser = argparse.ArgumentParser(description="A converted asset as a file for the disc (#913).")
	parser.add_argument("build", help="the repository's build of the sdk (its CMakeCache.txt)")
	parser.add_argument("--keep", metavar="FOLDER", help="build in this folder and keep it")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()
	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(f"asset_disc.py: {e}")
		return 2
	if run.kind != "native":
		print("asset_disc.py: --sci-out is the native emulator's (chevoz_headless, #149)", file=sys.stderr)
		return 2
	entries = read_cache(Path(args.build).resolve() / "CMakeCache.txt")
	sdk = Path(entries["CMAKE_HOME_DIRECTORY"])
	cmake = os.environ.get("CMAKE") or entries.get("CMAKE_COMMAND") or "cmake"

	base = Path(args.keep).resolve() if args.keep else Path(tempfile.mkdtemp(prefix="janus-asset-disc-"))
	base.mkdir(parents=True, exist_ok=True)
	out = base / "build"
	try:
		configure = [cmake, "-S", str(sdk / "tests" / "asset_disc"), "-B", str(out), "-G", entries["CMAKE_GENERATOR"],
			"--toolchain", entries["CMAKE_TOOLCHAIN_FILE"], f"-DSATURN_SDK={sdk.as_posix()}",
			"-DSATURN_BUILD_SAMPLES=OFF", "-DSATURN_BUILD_TESTS=OFF"]
		for name in ("CMAKE_MAKE_PROGRAM", "CMAKE_BUILD_TYPE", "SATURN_HOST_TOOLS", "SATURN_TOOLCHAIN",
				"SATURN_M68K_TOOLCHAIN", "LIBYAUL_IP_DIR"):
			if entries.get(name):
				configure.append(f"-D{name}={entries[name]}")
		configure += buildtree.janus_args(entries["CMAKE_CACHEFILE_DIR"], configure)
		for cmd in (configure, [cmake, "--build", str(out), "--target", "asset_disc_disc", "asset_disc_control_disc"]):
			r = subprocess.run(cmd, capture_output=True, text=True)
			if r.returncode:
				print(buildlog.command_failure(cmd, r))
				return 1

		ok = True
		for name, control in (("asset_disc", False), ("asset_disc_control", True)):
			failed, report, text = run_disc(run, name, out / f"{name}.cue", FRAMES, base, LAST_LINE)
			print(report)
			lines = {m[0]: (m[1], int(m[2])) for m in LINE.findall(text)}
			arrays = {n: v for n, v in lines.items() if n not in FILES and n not in MESHES}
			good = (not failed and LAST_LINE in text and FILES.keys() | MESHES <= lines.keys()
				and len(arrays) == sum(FILES.values()) and all(lines[f][0] == "PASS" and lines[f][1] > 0 for f in FILES))
			want = "FAIL" if control else "PASS"
			wrong = [n for n, (v, _) in arrays.items() if v != want]
			if not control:
				wrong += [n for n in MESHES if lines.get(n, ("",))[0] != "PASS"]
			good = good and not wrong
			ok = ok and good
			print(f"{'PASS' if good else 'FAIL'} {name}: {len(FILES)} files, {len(arrays)} arrays, "
				f"{sum(v for _, v in arrays.values())} bytes" + (", each with a byte changed and each found" if control
				else " the same as the linked ones") + (f"; wrong: {wrong}" if wrong else ""))
		return 0 if ok else 1
	finally:
		if not args.keep:
			shutil.rmtree(base, ignore_errors=True)


if __name__ == "__main__":
	sys.exit(main())
