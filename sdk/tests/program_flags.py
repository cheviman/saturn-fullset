#!/usr/bin/env python3
"""
Name:         program_flags.py
Description:  A program's own -O is the one in effect, with nothing of Janus's after it on its compile line,
              and a program that sets none still gets Janus's Release (or Debug) flags.
Version:      0.1.3
Created:      20-11-2026
Modified:     09-12-2026 (0.1.3: the tree's Janus, buildtree.janus_args, #622)
Author:       Sebastian Toyos

Why it checks the compile line: CMake writes a target's own compile options before those its dependencies'
interfaces give it, so where Janus's flags sit decides whose -O wins; libjanus's build.pre.mk gives a program
no -O, so there the program's own flags are the only ones (#100). It only configures, because
compile_commands.json holds the command line the generator runs, and nothing has to be built to read it.

    py sdk/tests/program_flags.py <repository's build of the sdk> [--keep <folder>]

The sdk, the toolchain and the other settings come from the reference's CMakeCache.txt, so the project is
configured as the reference was. The cmake to run is the one that configured the reference (its CMAKE_COMMAND):
the first cmake on PATH may be another one, such as an MSYS2 cmake that can't read Windows paths. CMAKE in the
environment overrides it.
"""

import json
import os
import shlex
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

import buildlog
import buildtree

# sdk/cmake/janus_flags.cmake, LIBJANUS_FLAGS_DEBUG
JANUS_DEBUG_O = "-Og"
# sdk/cmake/janus_flags.cmake, LIBJANUS_FLAGS_RELEASE
JANUS_RELEASE_O = "-O2"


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


def last_o(tokens):
	"""The last token that starts with -O, or None: the -O in effect is the last one on the line."""
	for token in reversed(tokens):
		if token.startswith("-O"):
			return token
	return None


def after_own_os(tokens):
	"""The tokens between the last -Os and the first -o after it, or None when there is no -o after it."""
	start = None
	for i, token in enumerate(tokens):
		if token == "-Os":
			start = i
	if start is None:
		return []
	for i in range(start + 1, len(tokens)):
		if tokens[i] == "-o":
			return tokens[start + 1:i]
	return None


def only_dependency_options(tokens):
	"""True when the tokens are only CMake's dependency-file options: -MD, and -MT or -MF with its argument."""
	i = 0
	while i < len(tokens):
		if tokens[i] == "-MD":
			i += 1
		elif tokens[i] in ("-MT", "-MF"):
			if i + 1 >= len(tokens):
				return False
			i += 2
		else:
			return False
	return True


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
	hello_main = sdk / "samples" / "hello" / "main.c"
	if not hello_main.is_file():
		print(f"not found: {hello_main}")
		return 1

	cmake = os.environ.get("CMAKE") or entries.get("CMAKE_COMMAND") or "cmake"

	base = keep if keep else Path(tempfile.mkdtemp(prefix="janus-flags-"))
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
			"saturn_add_disc(fast\n"
			"\tSOURCES main.c\n"
			")\n"
			"target_compile_options(fast PRIVATE -Os)\n"
			"saturn_add_disc(plain\n"
			"\tSOURCES main.c\n"
			")\n",
			encoding="utf-8")

		configure = [cmake, "-S", str(game), "-B", str(game / "build"),
			"-G", entries["CMAKE_GENERATOR"],
			"--toolchain", entries["CMAKE_TOOLCHAIN_FILE"],
			"-DSATURN_BUILD_SAMPLES=OFF", "-DSATURN_BUILD_TESTS=OFF",
			"-DCMAKE_EXPORT_COMPILE_COMMANDS=ON"]
		# LIBYAUL_IP_DIR: a git worktree has no libyaul submodule, so its reference is configured with the main checkout's
		# IP blobs, and the project's sdk must look there too (#225).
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

		compile_commands = game / "build" / "compile_commands.json"
		if not compile_commands.is_file():
			print(f"FAIL: not found: {compile_commands}")
			return 1
		commands = json.loads(compile_commands.read_text(encoding="utf-8"))
		main_c = (game / "main.c").resolve()
		janus_o = JANUS_DEBUG_O if entries.get("CMAKE_BUILD_TYPE") == "Debug" else JANUS_RELEASE_O

		failed = False
		for program in ("fast", "plain"):
			command = None
			for entry in commands:
				if Path(entry["file"]).resolve() != main_c:
					continue
				if f"CMakeFiles/{program}.dir/" in entry["command"].replace("\\", "/"):
					command = entry["command"]
					break
			if command is None:
				print(f"FAIL: {program}: no compile command for main.c in compile_commands.json")
				failed = True
				continue

			tokens = shlex.split(command, posix=False)
			problems = []
			if program == "fast":
				effective = last_o(tokens)
				if effective != "-Os":
					problems.append(f"FAIL: fast: the -O in effect is {effective if effective else '<none>'}, not its own -Os")
				# Whatever the -O check gave: Janus's flags must not sit after the program's own -Os.
				rest = after_own_os(tokens)
				if rest is None:
					problems.append("FAIL: fast: no -o after its own -Os")
				elif not only_dependency_options(rest):
					problems.append(f"FAIL: fast: after its own -Os the compile line still has: {' '.join(rest)}")
			else:
				effective = last_o(tokens)
				if effective != janus_o:
					problems.append(f"FAIL: plain: the -O in effect is {effective if effective else '<none>'}, not Janus's {janus_o}")

			if problems:
				failed = True
				for problem in problems:
					print(problem)
				print(f"  {command}")

		if failed:
			return 1
		print(f"program_flags: fast's own -Os is the last -O, with nothing of Janus's after it; plain gets Janus's {janus_o}")
		if keep:
			print(f"the project: {game}")
		return 0
	finally:
		if not keep:
			shutil.rmtree(base, ignore_errors=True)


if __name__ == "__main__":
	sys.exit(main())
