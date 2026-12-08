#!/usr/bin/env python3
"""
Name:         sgl_names.py
Description:  No library but libsgl includes the SGL face's headers or defines or calls its names (#484): the
              build's check (sdk/cmake/sgl_names_check.cmake) passes on every library a build archived, and fails
              on each of its controls.
Version:      0.1.0
Created:      08-12-2026
Modified:     08-12-2026
Author:       Sebastian Toyos

    py sdk/tests/sgl_names.py <repository's build of the sdk>

The build runs the check after archiving each library and stops at the first that fails; this runs it again on
every archive the build left in janus/lib, with that library's own source folder, so each one has its own line,
and then on five controls, each of which must fail for its own reason (the message names it):

  libsgl          libsgl.a and libsgl's folder checked as if they were another library's: it defines SGL's
                  functions and includes its headers.
  call            an archive whose only SGL name is a call (an undefined symbol), compiled with the build's gcc.
  define          an archive that defines one SGL variable and nothing else of SGL's.
  include         a clean archive (libtga.a) with a source folder holding one #include <sgl/sgl.h>.
  empty names     a clean archive against a names file without names: a list read wrong would pass everything.

The archiver (and the gcc beside it), nm and the cmake to run come from the reference's CMakeCache.txt (CMAKE in the
environment overrides the cmake), as program_flags.py takes them.
"""

import os
import subprocess
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
SDK = HERE.parent
CHECK = SDK / "cmake" / "sgl_names_check.cmake"
NAMES = SDK / "janus" / "libsgl" / "sgl_names.txt"
JANUS = SDK / "janus"

# The libraries a build archives that have no folder of their own under sdk/janus by that name.
SOURCE_FOLDERS = {"janus": JANUS / "libjanus"}

# What each control's failure must name, so a control that fails for another reason doesn't count.
CONTROL_CALL_SYMBOL = "slSynch"
CONTROL_DEFINE_SYMBOL = "SynchConst"
CONTROL_INCLUDE = "sgl/sgl.h"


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


def run_check(cmake, nm, library, archive, sources, names=NAMES):
	"""The check's exit code and its output, as the build runs it."""
	cmd = [cmake, f"-DLIBRARY={library}", f"-DARCHIVE={archive}", f"-DNM={nm}", f"-DNAMES={names}",
		f"-DSOURCES={';'.join(str(s) for s in sources)}", "-P", str(CHECK)]
	proc = subprocess.run(cmd, capture_output=True, text=True)
	return proc.returncode, (proc.stdout + proc.stderr)


def compiler_of(cache):
	"""The build's gcc: the cache holds its gcc-ar (CMAKE_AR) beside it, not the compiler's own path."""
	ar = Path(cache["CMAKE_AR"])
	return str(ar.with_name(ar.name.replace("-gcc-ar", "-gcc")))


def archive_from(cache, work, name, source):
	"""An archive of one C file, compiled and archived with the reference's gcc and ar."""
	c_file = work / f"{name}.c"
	c_file.write_text(source, encoding="utf-8")
	obj = work / f"{name}.o"
	lib = work / f"lib{name}.a"
	subprocess.run([compiler_of(cache), "-c", "-O2", str(c_file), "-o", str(obj)], check=True)
	subprocess.run([cache["CMAKE_AR"], "rcs", str(lib), str(obj)], check=True)
	return lib


def main():
	if len(sys.argv) != 2:
		print(__doc__)
		return 2
	build = Path(sys.argv[1]).resolve()
	cache = read_cache(build / "CMakeCache.txt")
	cmake = os.environ.get("CMAKE", cache["CMAKE_COMMAND"])
	nm = cache["CMAKE_NM"]
	libdir = build / "janus" / "lib"
	failures = 0

	archives = sorted(p for p in libdir.glob("lib*.a") if p.name != "libsgl.a")
	if not archives:
		print(f"FAIL no library archived in {libdir}")
		return 1
	for archive in archives:
		stem = archive.stem[len("lib"):]
		source = SOURCE_FOLDERS.get(stem, JANUS / f"lib{stem}")
		code, out = run_check(cmake, nm, f"lib{stem}", archive, [source])
		ok = (code == 0)
		failures += not ok
		print(("ok   " if ok else "FAIL ") + f"lib{stem}: no SGL name" + ("" if ok else ":\n" + out))

	def control(label, must_name, archive, sources, names=NAMES):
		nonlocal failures
		code, out = run_check(cmake, nm, f"control {label}", archive, sources, names)
		ok = (code != 0) and (must_name in out)
		failures += not ok
		print(("ok   " if ok else "FAIL ") + f"control {label}: fails naming {must_name}"
			+ ("" if ok else f" (exit {code}):\n" + out))

	clean = libdir / "libtga.a"
	with tempfile.TemporaryDirectory() as tmp:
		work = Path(tmp)
		empty_sources = work / "src"
		empty_sources.mkdir()
		(empty_sources / "clean.c").write_text("int clean(void) { return 0; }\n", encoding="utf-8")

		control("libsgl", "symbol slInitSystem", libdir / "libsgl.a", [JANUS / "libsgl"])
		call = archive_from(cache, work, "call",
			f"extern void {CONTROL_CALL_SYMBOL}(void);\nvoid frame(void) {{ {CONTROL_CALL_SYMBOL}(); }}\n")
		control("call", f"symbol {CONTROL_CALL_SYMBOL}", call, [empty_sources])
		define = archive_from(cache, work, "define", f"unsigned char {CONTROL_DEFINE_SYMBOL} = 1;\n")
		control("define", f"symbol {CONTROL_DEFINE_SYMBOL}", define, [empty_sources])
		include_sources = work / "include_src"
		include_sources.mkdir()
		(include_sources / "uses.c").write_text(f"#include <{CONTROL_INCLUDE}>\n", encoding="utf-8")
		control("include", f"#include <{CONTROL_INCLUDE}>", clean, [include_sources])
		no_names = work / "no_names.txt"
		no_names.write_text("# nothing\n", encoding="utf-8")
		control("empty names", "has no names", clean, [empty_sources], no_names)

	print("PASS" if failures == 0 else f"FAIL {failures}")
	return 0 if failures == 0 else 1


if __name__ == "__main__":
	sys.exit(main())
