#!/usr/bin/env python3
"""
Name:         reproducible.py
Description:  Two clean builds of the same tree give byte-identical libraries and start files (#442): libjanus.a,
              libsgl.a, the optional libraries, janus-crt0.o, init.o, and everything else the stage
              holds (the specs, linker scripts and headers).
Version:      0.1.0
Created:      03-12-2026
Modified:     03-12-2026
Author:       Sebastian Toyos

    py sdk/tests/reproducible.py <repository's build of the sdk> [--keep <folder>] [--control seed]

The sdk, the toolchain and the other settings come from the reference's CMakeCache.txt. The sdk is configured
without samples and tests in a folder of the test's own, its janus_stage built, the stage's files hashed, the whole
build folder removed, and the same done again. The same folder both times: the debug information of -g names the
build folder, so builds in two different folders differ for a reason that isn't this one. The cmake to run is the
one that configured the reference (CMAKE_COMMAND); CMAKE in the environment overrides it.

--control seed builds from a copy of the sdk whose libjanus.cmake gives no -frandom-seed: the run must FAIL,
naming the libraries and init.o, whose LTO sections then take a random suffix. janus-crt0.o is assembly, with no
LTO bytecode, and is the same either way (libsgl's sgl-crt0.o, assembly too, is gone since #583).
"""

import hashlib
import os
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

import buildlog


# What the stage must hold for the comparison to mean anything: a build that staged nothing compares equal.
REQUIRED = ("lib/libjanus.a", "lib/libsgl.a", "lib/janus-crt0.o", "lib/init.o")

# sdk/cmake/libjanus.cmake: the line that gives each source its seed, which --control seed takes out of the copy.
CONTROL_LINE = "\t\tset_property(SOURCE \"${_src}\" PROPERTY COMPILE_OPTIONS \"-frandom-seed=${_rel}\")\n"

# The sdk's git submodules, left out of the control's copy at the sdk's top level.
SUBMODULES = ("libyaul", "toolchain")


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


def run(cmd):
	"""Runs cmd and returns True, or False after printing the failure."""
	r = subprocess.run(cmd, capture_output=True, text=True)
	if r.returncode:
		print(buildlog.command_failure(cmd, r))
		return False
	return True


def hashes(stage):
	"""Every file of the stage, by its path inside it."""
	return {p.relative_to(stage).as_posix(): hashlib.sha256(p.read_bytes()).hexdigest()
		for p in sorted(stage.rglob("*")) if p.is_file()}


def main():
	args = sys.argv[1:]
	usage = f"usage: {sys.argv[0]} <repository's build of the sdk> [--keep <folder>] [--control seed]"
	options = {"--keep": None, "--control": None}
	for name in options:
		if name in args:
			i = args.index(name)
			if i + 1 >= len(args):
				print(usage)
				return 2
			options[name] = args[i + 1]
			del args[i:i + 2]
	control = options["--control"]
	if len(args) != 1 or control not in (None, "seed"):
		print(usage)
		return 2

	cache = Path(args[0]).resolve() / "CMakeCache.txt"
	if not cache.is_file():
		print(f"not found: {cache}")
		return 1
	entries = read_cache(cache)
	for name in ("CMAKE_HOME_DIRECTORY", "CMAKE_TOOLCHAIN_FILE", "CMAKE_GENERATOR", "LIBYAUL_IP_DIR"):
		if not entries.get(name):
			print(f"FAIL: {name} not in CMakeCache.txt")
			return 1
	sdk = Path(entries["CMAKE_HOME_DIRECTORY"])
	cmake = os.environ.get("CMAKE") or entries.get("CMAKE_COMMAND") or "cmake"

	keep = options["--keep"]
	base = Path(keep).resolve() if keep else Path(tempfile.mkdtemp(prefix="janus-repro-"))
	base.mkdir(parents=True, exist_ok=True)
	build = base / "build"
	sdk_copy = base / "sdk"
	if build.exists() or sdk_copy.exists():
		print(f"{build} or {sdk_copy} already exists")
		return 1
	try:
		if control == "seed":
			def ignore(directory, names):
				top = Path(directory).resolve() == sdk.resolve()
				return [n for n in names if n == "__pycache__" or (top and n in SUBMODULES)]
			shutil.copytree(sdk, sdk_copy, ignore=ignore)
			file = sdk_copy / "cmake" / "libjanus.cmake"
			text = file.read_bytes().decode("utf-8").replace("\r\n", "\n")
			if text.count(CONTROL_LINE) != 1:
				print(f"FAIL: control: anchor not found (found {text.count(CONTROL_LINE)} times): {CONTROL_LINE!r}")
				return 1
			file.write_bytes(text.replace(CONTROL_LINE, "").encode("utf-8"))
			sdk = sdk_copy
			print("reproducible: control seed: the copy of libjanus.cmake gives no -frandom-seed")

		configure = [cmake, "-S", str(sdk), "-B", str(build), "-G", entries["CMAKE_GENERATOR"],
			"--toolchain", entries["CMAKE_TOOLCHAIN_FILE"],
			"-DSATURN_BUILD_SAMPLES=OFF", "-DSATURN_BUILD_TESTS=OFF"]
		for name in ("CMAKE_MAKE_PROGRAM", "CMAKE_BUILD_TYPE", "SATURN_HOST_TOOLS", "SATURN_TOOLCHAIN",
				"LIBJANUS_DEBUG_RELEASE", "LIBJANUS_LOG_LEVEL", "LIBJANUS_MALLOC_IMPL", "LIBYAUL_IP_DIR"):
			if entries.get(name):
				configure.append(f"-D{name}={entries[name]}")

		builds = []
		for number in (1, 2):
			if not run(configure) or not run([cmake, "--build", str(build), "--target", "janus_stage"]):
				return 1
			got = hashes(build / "janus")
			missing = [n for n in REQUIRED if n not in got]
			if missing:
				print(f"FAIL: build {number} staged no {', '.join(missing)}")
				return 1
			print(f"reproducible: build {number}: {len(got)} files staged")
			builds.append(got)
			# Clean: nothing of one build is left for the next, CMake's cache included.
			shutil.rmtree(build)

		first, second = builds
		differ = sorted(n for n in first.keys() | second.keys() if first.get(n) != second.get(n))
		if differ:
			print(f"FAIL: {len(differ)} file(s) differ between two clean builds: {', '.join(differ)}")
			return 1
		libraries = sum(n.endswith(".a") for n in first)
		objects = sum(n.endswith(".o") for n in first)
		print(f"PASS: two clean builds give the same {len(first)} files: {libraries} libraries, {objects} start objects")
		return 0
	finally:
		if not keep:
			shutil.rmtree(base, ignore_errors=True)


if __name__ == "__main__":
	sys.exit(main())
