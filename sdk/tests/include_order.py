#!/usr/bin/env python3
"""
Name:         include_order.py
Description:  A program's own headers come before those of the libraries it links (#669): builds
              sdk/tests/include_order from a reference build of the sdk. Two programs with their own types.h,
              config.h and text.h, one linking mic3d, layer2d and sgl and one sgl alone, must compile with their
              own; a third, with none, must still find liblayer2d's by <text.h>. The commands say the rest: no
              library's folder is an -I, and the program on libsgl alone gets no folder of the two libraries
              saturn.cmake links behind it.
              Control: the same with the libraries' folders put first (INCLUDE_ORDER_CONTROL), as before #669,
              whose build must fail naming the header.
Version:      0.1.0
Created:      21-12-2026
Modified:     21-12-2026
Author:       Sebastian Toyos

    py sdk/tests/include_order.py reference [--sdk FOLDER] [--keep FOLDER]

--sdk builds with another tree's sdk: one before #669 must fail. No emulator: nothing here runs on the Saturn.
"""

import argparse
import json
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

import buildlog
import buildtree
from sci_out import read_cache

# The first header main.c includes, and what it says when the header isn't its own.
CONTROL_SAYS = "types.h is a library's, not the program's own"
PROGRAMS = ("own", "sgl_own", "library")
# The two libraries saturn.cmake links behind libsgl (#577, #586), whose headers a libsgl program never includes.
BEHIND_SGL = ("layer2d", "mic3d")


def commands(build):
	"""Each program's compile command, from CMake's compile_commands.json."""
	found = {}
	for entry in json.loads((build / "compile_commands.json").read_text(encoding="utf-8")):
		m = re.search(r"CMakeFiles[/\\](\w+)\.dir[/\\]", entry.get("output", "") or entry["command"])
		if m and m.group(1) in PROGRAMS:
			found[m.group(1)] = entry["command"].replace("\\", "/")
	return found


def main():
	parser = argparse.ArgumentParser(description="A program's own headers before its libraries' (#669).")
	parser.add_argument("reference", help="the reference build of the sdk (its CMakeCache.txt)")
	parser.add_argument("--sdk", metavar="FOLDER", help="build with this sdk/ and not the reference's")
	parser.add_argument("--keep", metavar="FOLDER", help="build in this folder and keep it")
	args = parser.parse_args()

	reference = Path(args.reference).resolve()
	if not (reference / "CMakeCache.txt").is_file():
		print(f"not found: {reference / 'CMakeCache.txt'}")
		return 2
	entries = read_cache(reference / "CMakeCache.txt")
	sdk = Path(args.sdk).resolve() if args.sdk else Path(entries["CMAKE_HOME_DIRECTORY"])
	project = Path(__file__).resolve().parent / "include_order"
	cmake = entries.get("CMAKE_COMMAND") or "cmake"

	failed = 0

	def check(good, what, detail=""):
		nonlocal failed
		print(f"{'ok  ' if good else 'FAIL'} {what}")
		if not good:
			failed += 1
			if detail:
				print(detail)

	keep = Path(args.keep).resolve() if args.keep else None
	base = keep if keep else Path(tempfile.mkdtemp(prefix="janus-include-order-"))
	base.mkdir(parents=True, exist_ok=True)
	try:
		for name, control in (("build", False), ("control", True)):
			build = base / name
			configure = [cmake, "-S", str(project), "-B", str(build), "-G", entries["CMAKE_GENERATOR"],
				"--toolchain", entries["CMAKE_TOOLCHAIN_FILE"], f"-DSATURN_SDK={sdk.as_posix()}",
				"-DSATURN_BUILD_SAMPLES=OFF", "-DSATURN_BUILD_TESTS=OFF", "-DCMAKE_EXPORT_COMPILE_COMMANDS=ON",
				f"-DINCLUDE_ORDER_CONTROL={'ON' if control else 'OFF'}"]
			for key in ("CMAKE_MAKE_PROGRAM", "CMAKE_BUILD_TYPE", "SATURN_HOST_TOOLS", "SATURN_TOOLCHAIN",
					"LIBYAUL_IP_DIR"):
				if entries.get(key):
					configure.append(f"-D{key}={entries[key]}")
			if not args.sdk:
				# The reference tree's Janus, built once per tree (#622).
				configure += buildtree.janus_args(entries["CMAKE_CACHEFILE_DIR"], configure)
			r = subprocess.run(configure, capture_output=True, text=True)
			if r.returncode:
				print(buildlog.command_failure(configure, r))
				return 1

			if control:
				r = subprocess.run([cmake, "--build", str(build), "--target", "own"], capture_output=True, text=True)
				check(r.returncode != 0 and CONTROL_SAYS in r.stdout + r.stderr,
					"control: with the libraries' folders first, own fails and names types.h", (r.stdout + r.stderr)[-2000:])
				continue

			for program in PROGRAMS:
				cmd = [cmake, "--build", str(build), "--target", program]
				r = subprocess.run(cmd, capture_output=True, text=True)
				check(r.returncode == 0, f"{program} builds", "" if r.returncode == 0 else
					buildlog.command_failure(cmd, r))
			lines = commands(build)
			for program in PROGRAMS:
				line = lines.get(program, "")
				check(bool(line) and not re.search(r"-I\S*/include/\w+(?=[\s\"])(?<!/include/janus)", line),
					f"{program}: no library's folder is an -I", line)
			named = [lib for lib in BEHIND_SGL if f"/include/{lib}" in lines.get("sgl_own", "")]
			check(not named, "sgl_own: no folder of the libraries linked behind libsgl", f"  {named}")
			check("/include/layer2d" in lines.get("library", ""), "library: the folder of the library it names")
	finally:
		if not keep:
			shutil.rmtree(base, ignore_errors=True)

	print("PASS" if failed == 0 else f"{failed} failed")
	return 1 if failed else 0


if __name__ == "__main__":
	sys.exit(main())
