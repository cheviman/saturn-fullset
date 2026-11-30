#!/usr/bin/env python3
"""
Name:         subdir_project.py
Description:  A project outside sdk/ that adds sdk/ with add_subdirectory and calls saturn_add_disc from a
              folder of its own builds, and its A.BIN is byte for byte the hello sample's built in the repository.
Version:      0.1.3
Created:      20-11-2026
Modified:     29-11-2026
Author:       Sebastian Toyos

Why the reference is the repository's hello: the project's program is hello's main.c, so the two builds differ
only in which folder calls saturn_add_disc. Any byte that changes is something saturn_add_disc takes from the
folder that included saturn.cmake instead of from its own. Before #99 that lost the folder of saturn.cmake
itself, the IP.BIN's ip.sx and blobs, and the assembler, and ninja stopped before building anything:
'/saturn_make_ip.cmake', needed by 'game.ip/IP.BIN', missing and no known rule to make it.

    py sdk/tests/subdir_project.py <repository's build of the sdk> [--keep <folder>]

The sdk, the toolchain and the other settings come from the reference's CMakeCache.txt, so the project is built
as the reference was. The cmake to run is the one that configured the reference (its CMAKE_COMMAND): the first
cmake on PATH may be another one, such as an MSYS2 cmake that can't read Windows paths. CMAKE in the
environment overrides it.
"""

import os
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

import buildlog


def read_cache(cache):
	"""The entries of a CMakeCache.txt as a dict, skipping comment lines."""
	entries = {}
	for line in cache.read_text(encoding="utf-8", errors="replace").splitlines():
		if line.startswith("#") or line.startswith("//"):
			continue
		if "=" not in line or ":" not in line.split("=", 1)[0]:
			continue
		name, value = line.split("=", 1)
		entries[name.split(":", 1)[0]] = value
	return entries


def main():
	args = sys.argv[1:]
	keep = None
	if "--keep" in args:
		i = args.index("--keep")
		if i + 1 >= len(args):
			print("--keep needs a folder")
			return 2
		keep = Path(args[i + 1]).resolve()
		del args[i:i + 2]
	if len(args) != 1:
		print(f"usage: {sys.argv[0]} <repository's build of the sdk> [--keep <folder>]")
		return 2

	build = Path(args[0]).resolve()
	cache = build / "CMakeCache.txt"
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
	reference = build / "samples" / "hello" / "hello.cd" / "A.BIN"
	hello_main = sdk / "samples" / "hello" / "main.c"
	for path in (reference, hello_main):
		if not path.is_file():
			print(f"not found: {path}")
			return 1

	cmake = os.environ.get("CMAKE") or entries.get("CMAKE_COMMAND") or "cmake"

	base = keep if keep else Path(tempfile.mkdtemp(prefix="janus-subdir-"))
	base.mkdir(parents=True, exist_ok=True)
	game = base / "game"
	if game.exists():
		print(f"{game} already exists")
		return 1
	try:
		game.mkdir(parents=True)
		shutil.copyfile(hello_main, game / "main.c")
		(game / "CMakeLists.txt").write_text(
			"cmake_minimum_required(VERSION 3.21)\n"
			"project(game LANGUAGES C CXX ASM)\n"
			f'add_subdirectory("{sdk.as_posix()}" sdk)\n'
			"saturn_add_disc(game\n"
			"\tSOURCES main.c\n"
			'\tIP_TITLE "SATURN-FULLSET HELLO"\n'
			")\n",
			encoding="utf-8")

		configure = [cmake, "-S", str(game), "-B", str(game / "build"),
			"-G", entries["CMAKE_GENERATOR"],
			"--toolchain", entries["CMAKE_TOOLCHAIN_FILE"],
			"-DSATURN_BUILD_SAMPLES=OFF", "-DSATURN_BUILD_TESTS=OFF"]
		# LIBYAUL_IP_DIR: a git worktree has no libyaul submodule, so its reference is configured with the main checkout's
		# IP blobs, and the project's sdk must look there too (#225).
		# LIBJANUS_DEBUG_RELEASE changes libjanus.a and so hello's A.BIN (#103): the project's sdk is built
		# with the reference's, not with the option's default.
		for name in ("CMAKE_MAKE_PROGRAM", "CMAKE_BUILD_TYPE", "SATURN_HOST_TOOLS", "SATURN_TOOLCHAIN",
				"LIBJANUS_DEBUG_RELEASE", "LIBYAUL_IP_DIR"):
			if entries.get(name):
				configure.append(f"-D{name}={entries[name]}")

		for cmd in (configure, [cmake, "--build", str(game / "build")]):
			r = subprocess.run(cmd, capture_output=True, text=True)
			if r.returncode:
				print(buildlog.command_failure(cmd, r))
				return 1

		out = game / "build"
		for name in ("game.iso", "game.cue", "game.cd/A.BIN", "game.ip/IP.BIN"):
			if not (out / name).is_file():
				print(f"FAIL: {name} was not built")
				return 1
		got = (out / "game.cd" / "A.BIN").read_bytes()
		want = reference.read_bytes()
		if got != want:
			first = next((i for i, (a, b) in enumerate(zip(got, want)) if a != b), min(len(got), len(want)))
			print(f"FAIL: A.BIN differs from {reference}: {len(got)} bytes against {len(want)}, first difference at 0x{first:X}")
			return 1
		print(f"subdir_project: A.BIN identical to the repository's hello ({len(got)} bytes)")
		if keep:
			print(f"the disc: {out / 'game.cue'}")
		return 0
	finally:
		if not keep:
			shutil.rmtree(base, ignore_errors=True)


if __name__ == "__main__":
	sys.exit(main())
