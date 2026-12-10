#!/usr/bin/env python3
"""
Name:         po_build.py
Description:  The build-level control of #38's strings: a PO string with a character the font's characters file
              lacks must fail the build naming it, and with that string fixed the build passes. It builds the
              text test's project (main.c, font.png, font.txt, en.po and es.po) as a standalone disc, checks that
              it builds, then changes es.po's "Prueba de texto" to "Prueba de texto ç" (U+00E7, not in font.txt),
              checks that the build fails naming the code point and the file, and checks that the build passes
              again with the string fixed.
Version:      0.1.2
Created:      25-11-2026
Modified:     09-12-2026 (0.1.2: the tree's Janus, buildtree.janus_args, #622)
Author:       Sebastian Toyos

Why it is built this way: the strings are built into the disc by satasset at build time, so a string with a
character the font lacks is a build error, not a runtime one. The control builds the same project three times:
once as the fixture is (it must pass), once with a bad character in es.po (it must fail, and the build output
must name the code point and the file, so a developer who sees the error knows what to fix), and once with the
string fixed (it must pass again, so the failure was the string and not the project). The project is a copy of
the text test's sources in a temp folder, as smem_intback.py builds the smem test's project.

    py sdk/tests/text/po_build.py <repository's build of the sdk> [--keep <folder>]

The sdk, the toolchain and the other settings come from the reference's CMakeCache.txt, so the project is built
as the reference was. The cmake to run is the one that configured the reference (its CMAKE_COMMAND): the first
cmake on PATH may be another one, such as an MSYS2 cmake that can't read Windows paths. CMAKE in the environment
overrides it.
"""

import argparse
import os
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

# buildlog.py is in sdk/tests, this script's parent folder.
sys.path.insert(0, str(Path(__file__).resolve().parent.parent))
import buildlog  # noqa: E402
import buildtree  # noqa: E402


# The string in es.po that the test changes: "Prueba de texto" becomes "Prueba de texto ç" (U+00E7).
BAD_STRING = "Prueba de texto ç"
GOOD_STRING = "Prueba de texto"
BAD_CHAR = "U+00E7"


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
	parser = argparse.ArgumentParser(description="The PO build control (#38): a string with a character the font "
		"lacks fails the build naming it.")
	parser.add_argument("build", help="the repository's build of the sdk (its CMakeCache.txt)")
	parser.add_argument("--keep", metavar="FOLDER", help="build in this folder and keep it")
	args = parser.parse_args()
	keep = Path(args.keep).resolve() if args.keep else None

	cache = Path(args.build).resolve() / "CMakeCache.txt"
	if not cache.is_file():
		print(f"not found: {cache}")
		return 1
	entries = read_cache(cache)

	for name in ("CMAKE_HOME_DIRECTORY", "CMAKE_TOOLCHAIN_FILE", "CMAKE_GENERATOR"):
		if not entries.get(name):
			print(f"FAIL: {name} not in CMakeCache.txt")
			return 1
	sdk = Path(entries["CMAKE_HOME_DIRECTORY"])
	text = sdk / "tests" / "text"
	if not text.is_dir():
		print(f"not found: {text}")
		return 1

	cmake = os.environ.get("CMAKE") or entries.get("CMAKE_COMMAND") or "cmake"

	base = keep if keep else Path(tempfile.mkdtemp(prefix="janus-po-build-"))
	base.mkdir(parents=True, exist_ok=True)
	try:
		# The project folder: a copy of the text test's sources, as a standalone project.
		project = base / "project"
		project.mkdir(parents=True, exist_ok=True)
		for name in ("main.c", "scene.h", "font.png", "font.txt", "en.po", "es.po"):
			src = text / name
			if not src.is_file():
				print(f"FAIL: {src} not found")
				return 1
			shutil.copy2(src, project / name)

		# The CMakeLists.txt: the same structure as sdk/tests/smem's, with the text test's assets.
		(project / "CMakeLists.txt").write_text(
			"cmake_minimum_required(VERSION 3.21)\n"
			"project(po_build LANGUAGES C CXX ASM)\n"
			"\n"
			"if(NOT SATURN_SDK)\n"
			'\tmessage(FATAL_ERROR "SATURN_SDK is not set: the repository\'s sdk/ folder")\n'
			"endif()\n"
			'add_subdirectory("${SATURN_SDK}" sdk)\n'
			"\n"
			"saturn_add_disc(po_build\n"
			"\tSOURCES main.c\n"
			"\tLIBRARIES layer2d\n"
			'\tIP_TITLE "SATURN-FULLSET PO BUILD"\n'
			")\n"
			"saturn_add_asset(po_build font.png FORMAT font CHARS font.txt GLYPH 8x16 WIDTHS NAME font)\n"
			"saturn_add_asset(po_build en.po FORMAT strings CHARS font.txt LANGUAGES es.po NAME game_text)\n",
			encoding="utf-8")

		configure = [cmake, "-S", str(project), "-B", str(base / "build"),
			"-G", entries["CMAKE_GENERATOR"],
			"--toolchain", entries["CMAKE_TOOLCHAIN_FILE"],
			f"-DSATURN_SDK={sdk.as_posix()}",
			"-DSATURN_BUILD_SAMPLES=OFF", "-DSATURN_BUILD_TESTS=OFF"]
		for name in ("CMAKE_MAKE_PROGRAM", "CMAKE_BUILD_TYPE", "SATURN_HOST_TOOLS", "SATURN_TOOLCHAIN",
				"LIBYAUL_IP_DIR"):
			if entries.get(name):
				configure.append(f"-D{name}={entries[name]}")
		# The reference tree's Janus, built once per tree, unless these options change it (#622).
		configure += buildtree.janus_args(entries["CMAKE_CACHEFILE_DIR"], configure)

		# The control: the fixture builds.
		r = subprocess.run(configure, capture_output=True, text=True)
		if r.returncode:
			print(buildlog.command_failure(configure, r))
			return 1
		build = [cmake, "--build", str(base / "build")]
		r = subprocess.run(build, capture_output=True, text=True)
		if r.returncode:
			print("the fixture build failed:")
			print(buildlog.command_failure(build, r))
			return 1
		print("ok   the strings as they are build")

		# The bad string: es.po's "Prueba de texto" becomes "Prueba de texto ç" (U+00E7, not in font.txt).
		es_po = project / "es.po"
		original = es_po.read_bytes().decode("utf-8")
		if GOOD_STRING not in original:
			print(f"FAIL: {GOOD_STRING!r} not in {es_po}")
			return 1
		es_po.write_text(original.replace(GOOD_STRING, BAD_STRING, 1), encoding="utf-8", newline="")

		r = subprocess.run(build, capture_output=True, text=True)
		if not r.returncode:
			print(f"FAIL: the build with {BAD_CHAR} passed; it must fail")
			return 1
		output = r.stdout + r.stderr
		line = next((l for l in output.splitlines() if BAD_CHAR in l), None)
		if line is None or "es.po:" not in output:
			print(f"FAIL: the build with {BAD_CHAR} failed but its output names neither the code point nor "
				f"es.po:\n{output[-3000:]}")
			return 1
		print(f"ok   a string with {BAD_CHAR} fails the build: {line.strip()}")

		# The fixed string: es.po back as it was, the build passes again.
		es_po.write_text(original, encoding="utf-8", newline="")
		r = subprocess.run(build, capture_output=True, text=True)
		if r.returncode:
			print("the build with the string fixed failed:")
			print(buildlog.command_failure(build, r))
			return 1
		print("ok   with the string fixed the build passes")

		print("po_build: passed")
		return 0
	except Exception as e:
		print(f"FAIL: {e}")
		return 1
	finally:
		if not keep:
			shutil.rmtree(base, ignore_errors=True)


if __name__ == "__main__":
	sys.exit(main())
