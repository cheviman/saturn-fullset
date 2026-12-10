#!/usr/bin/env python3
"""
Name:         cxx_link.py
Description:  A C++ program links with sh2eb-elf-gcc, the specs in build.post.bin.mk's order, and no library
              g++ adds; a C program links the same way it always did.
Version:      0.2.3
Created:      20-11-2026
Modified:     09-12-2026 (0.2.3: the tree's Janus, buildtree.janus_args, #622)
Author:       Sebastian Toyos

Why it checks the link line: CMake links a target with the compiler of the language with the highest linker
preference among its sources, so a program with a C++ source was linked with g++, which adds -lstdc++ and -lm,
and the toolchain had neither (#98). It has both since #48, and libstdc++ goes in janus-main-c++.specs' group
with libjanus and picolibc, which it calls and which call it back: one g++ adds after everything is outside it.
libjanus's build.pre.mk and build.post.bin.mk link every program with gcc, and take janus-main-c++.specs for
.cxx, .cpp, .cc and .C sources. The C program is the
control, whose link line was right before the fix, so a failure on the C++ ones is not the test reading the
line wrong.

    py sdk/tests/cxx_link.py <repository's build of the sdk> [--keep <folder>]

The sdk, the toolchain and the other settings come from the reference's CMakeCache.txt, so the project is
configured as the reference was. The cmake to run is the one that configured the reference (its CMAKE_COMMAND):
the first cmake on PATH may be another one, such as an MSYS2 cmake that can't read Windows paths. CMAKE in the
environment overrides it. The link line is read with ninja -t commands, which only Ninja prints without
building.
"""

import os
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

import buildlog
import buildtree

# build.post.bin.mk's SH_SPECS, then SH_CXX_SPECS when the program has C++ sources; janus-stage.specs is the
# repository's, right after janus.specs (sdk/cmake/saturn.cmake says why).
C_SPECS = ["janus.specs", "janus-stage.specs", "janus-main.specs"]
CXX_SPECS = C_SPECS + ["janus-main-c++.specs"]

# new and delete need operator new and delete, the pure virtual function __cxa_pure_virtual, both libjanus's
# (c++-runtime.cxx, #193), and the global object a constructor, which crtend.o's walk of .ctors runs.
CXX_PROGRAM = """\
struct shape {
\tvirtual ~shape() {}
\tvirtual int area() const = 0;
};

struct square : shape {
\tint side;
\texplicit square(int s) : side(s) {}
\tint area() const override { return side * side; }
};

static square global_square(3);

int main(void)
{
\tshape *s = new square(4);
\tint a = s->area() + global_square.area();
\tdelete s;
\treturn a;
}
"""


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


def base_name(path):
	"""The file name of a path written with either separator, as it appears in a command line."""
	return Path(path.replace("\\", "/")).name


def driver_name(line):
	"""The file name of the first sh2eb-elf-gcc or sh2eb-elf-g++ on the line, without its .exe, or None."""
	match = re.search(r'[^\s"]*sh2eb-elf-(?:gcc|g\+\+)(?:\.exe)?', line)
	if match is None:
		return None
	name = base_name(match.group(0))
	if name.endswith(".exe"):
		name = name[:-4]
	return name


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
	for name in ("CMAKE_HOME_DIRECTORY", "CMAKE_TOOLCHAIN_FILE", "CMAKE_GENERATOR", "CMAKE_MAKE_PROGRAM"):
		if not entries.get(name):
			print(f"FAIL: {name} not in CMakeCache.txt")
			return 1
	# The real link line is what Ninja prints without building; other generators don't print it the same way.
	if "Ninja" not in entries["CMAKE_GENERATOR"]:
		print(f"FAIL: the reference was configured with {entries['CMAKE_GENERATOR']}; this test reads the link line with ninja -t commands")
		return 1
	sdk = Path(entries["CMAKE_HOME_DIRECTORY"])
	hello_main = sdk / "samples" / "hello" / "main.c"
	if not hello_main.is_file():
		print(f"not found: {hello_main}")
		return 1

	cmake = os.environ.get("CMAKE") or entries.get("CMAKE_COMMAND") or "cmake"
	ninja = entries["CMAKE_MAKE_PROGRAM"]

	base = keep if keep else Path(tempfile.mkdtemp(prefix="janus-cxx-"))
	base.mkdir(parents=True, exist_ok=True)
	game = base / "game"
	if game.exists():
		print(f"{game} already exists")
		return 1
	try:
		game.mkdir(parents=True)
		shutil.copyfile(hello_main, game / "main.c")
		(game / "main.cpp").write_text(CXX_PROGRAM, encoding="utf-8")
		(game / "upper.C").write_text(CXX_PROGRAM, encoding="utf-8")
		(game / "CMakeLists.txt").write_text(
			"cmake_minimum_required(VERSION 3.21)\n"
			"project(game LANGUAGES C CXX ASM)\n"
			f'add_subdirectory("{sdk.as_posix()}" sdk)\n'
			"saturn_add_disc(plain\n"
			"\tSOURCES main.c\n"
			")\n"
			"saturn_add_disc(cxx\n"
			"\tSOURCES main.cpp\n"
			")\n"
			"saturn_add_disc(cxx_upper\n"
			"\tSOURCES upper.C\n"
			")\n",
			encoding="utf-8")

		configure = [cmake, "-S", str(game), "-B", str(game / "build"),
			"-G", entries["CMAKE_GENERATOR"],
			"--toolchain", entries["CMAKE_TOOLCHAIN_FILE"],
			"-DSATURN_BUILD_SAMPLES=OFF", "-DSATURN_BUILD_TESTS=OFF"]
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

		failed = False
		for program in ("plain", "cxx", "cxx_upper"):
			expected_specs = C_SPECS if program == "plain" else CXX_SPECS

			# a. The link line, from the command Ninja would run.
			r = subprocess.run([ninja, "-C", str(game / "build"), "-t", "commands", program],
				capture_output=True, text=True)
			lines = [line for line in r.stdout.splitlines() if line.strip()]
			line = lines[-1] if lines else ""
			if f"{program}.elf" not in line:
				print(f"FAIL: {program}: no link command in ninja -t commands")
				failed = True
			else:
				# b. The driver, the specs and the libraries g++ adds, read with regular expressions: on Windows
				# the line is wrapped in cmd.exe /C "cd . && ... && cd .".
				problems = []
				driver = driver_name(line)
				if driver != "sh2eb-elf-gcc":
					problems.append(f"FAIL: {program}: linked with {driver if driver else '<none>'}, not sh2eb-elf-gcc (build.pre.mk's SH_LD)")

				found_specs = [base_name(s) for s in re.findall(r'-specs=([^\s"]+)', line)]
				if found_specs != expected_specs:
					problems.append(f"FAIL: {program}: the specs are {found_specs}, not {expected_specs}")

				libraries = re.findall(r'(?<!\S)-l(?:stdc\+\+|supc\+\+|m)(?!\S)', line)
				if libraries:
					problems.append(f"FAIL: {program}: the link line asks for {' '.join(libraries)}, outside janus-main-c++.specs' group")

				if problems:
					failed = True
					for problem in problems:
						print(problem)
					print(f"  {line}")

			# c. The build, which only passes when the link really finds everything.
			cmd = [cmake, "--build", str(game / "build"), "--target", program]
			r = subprocess.run(cmd, capture_output=True, text=True)
			if r.returncode:
				# The failed step whole (#204): its FAILED: line names the program, and the linker's output under it
				# says what it could not find.
				print(buildlog.command_failure(cmd, r))
				failed = True

		if failed:
			return 1
		print("cxx_link: plain, cxx and cxx_upper link with sh2eb-elf-gcc, the specs in build.post.bin.mk's order and no -lstdc++ or -lm")
		if keep:
			print(f"the project: {game}")
		return 0
	finally:
		if not keep:
			shutil.rmtree(base, ignore_errors=True)


if __name__ == "__main__":
	sys.exit(main())
