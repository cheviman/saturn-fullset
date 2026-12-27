#!/usr/bin/env python3
"""
Name:         host_cmake.py
Description:  sh2eb-elf.cmake refuses a CMake made for MSYS or Cygwin with a message that names it, and the native one
              configures as ever (#1098).
Version:      0.1.0
Created:      27-12-2026
Author:       Sebastian Toyos

Git Bash finds devkitPro's or MSYS2's cmake before the native one. It takes the ':' of D:/ for a list's separator and
looks for sh2eb-elf-gcc without .exe, so it said that the toolchain wasn't there. What is checked, with a project of
one line:

- The native CMake configures it. On Linux and macOS this is all there is.
- An MSYS or Cygwin CMake, in a new folder and over one that the native CMake had made, stops with a message that has
  the program's own path, says that the native one is needed and how the folder is used again, and doesn't say "No
  sh2eb-elf-gcc". SATURN_TOOLCHAIN isn't in the cache that it leaves.
- What the message says of the folder is right: without CMakeCache.txt the native CMake configures it again.

    python3 sdk/tests/host_cmake.py [toolchain file]... [--cmake NAME] [--control]

The toolchain file is the repository's sdk/cmake/sh2eb-elf.cmake unless others are given, as an installed Janus's
share/janus/cmake/sh2eb-elf.cmake. --cmake is the native CMake; by default the first on PATH that isn't for MSYS, or
the one in Program Files. The MSYS and Cygwin ones are looked for on PATH and where devkitPro, MSYS2 and Cygwin install
them; HOST_CMAKE_MSYS adds one. With none, that part is said to be skipped.

--control takes the refusal out of a copy of the toolchain file: the check has to fail on it. It is skipped, with exit
code 0, where there is no MSYS or Cygwin CMake.
"""

import os
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
TOOLCHAIN = ROOT / "sdk" / "cmake" / "sh2eb-elf.cmake"
EXE = ".exe" if os.name == "nt" else ""
PLACES = ("C:/devkitPro/msys2/usr/bin/cmake.exe", "C:/msys64/usr/bin/cmake.exe", "C:/cygwin64/bin/cmake.exe")
NATIVE = "C:/Program Files/CMake/bin/cmake.exe"
UNIX_HOSTS = ("MSYS", "CYGWIN")
# The refusal in sh2eb-elf.cmake, for --control.
REFUSAL = re.compile(r"^if\(CMAKE_HOST_SYSTEM_NAME MATCHES.*?^endif\(\)\n", re.M | re.S)
PROJECT = "cmake_minimum_required(VERSION 3.25)\nproject(one C)\n"
HOST = "message(\"host=${CMAKE_HOST_SYSTEM_NAME}\")\nmessage(FATAL_ERROR \"enough\")\n"


def run(cmake, work, build, toolchain):
	"""Configures work's project in build, a folder inside work; the exit code and what it said, with CMake's own line breaks
	undone. The two folders go by their relative paths: an MSYS CMake takes C:/ in -S for a relative one."""
	done = subprocess.run([cmake, "-S", "project", "-B", build.relative_to(work).as_posix(), "-G", "Ninja", "--toolchain", toolchain.as_posix()],
		cwd=work, capture_output=True, text=True, encoding="utf-8", errors="replace")
	return done.returncode, " ".join((done.stdout + done.stderr).split())


def host_of(cmake, work):
	"""What the CMake says its host is, as a toolchain file sees it."""
	(work / "host.cmake").write_text(HOST, encoding="utf-8")
	build = Path(tempfile.mkdtemp(dir=work))
	said = run(cmake, work, build, work / "host.cmake")[1]
	found = re.search(r"host=(\w+)", said)
	if found is None:
		raise SystemExit(f"host_cmake: {cmake} doesn't say what its host is: {said[-400:]}")
	return found.group(1).upper()


def cmakes(given, work):
	"""The native CMake, and the MSYS and Cygwin ones there are."""
	names = [given] if given else []
	names += [str(Path(folder) / ("cmake" + EXE)) for folder in os.environ.get("PATH", "").split(os.pathsep) if folder]
	if os.name == "nt":
		names += [NATIVE, *PLACES, os.environ.get("HOST_CMAKE_MSYS", "")]
	native, unix, seen = None, [], set()
	for name in names:
		path = shutil.which(name) if name else None
		if path is None or os.path.normcase(os.path.realpath(path)) in seen:
			continue
		seen.add(os.path.normcase(os.path.realpath(path)))
		host = host_of(path, work)
		if host in UNIX_HOSTS:
			unix.append((path, host))
		elif native is None:
			native = path
	return native, unix


def check(toolchain, native, unix, work):
	"""The failures of one toolchain file."""
	bad = []

	def expect(right, what, said=""):
		print("%s %s" % ("ok  " if right else "FAIL", what))
		if not right:
			bad.append(what)
			print("     " + said[-600:])

	folder = Path(tempfile.mkdtemp(dir=work))
	code, said = run(native, work, folder / "made", toolchain)
	expect(code == 0, f"{native} configures", said)
	for cmake, host in unix:
		if code != 0:
			break
		for build, what in ((folder / f"new-{host}", "a new folder"), (folder / "made", "a folder that the native CMake made")):
			stopped, said = run(cmake, work, build, toolchain)
			# The program's path as CMake gives it is MSYS's own (/opt/...): its end is the same.
			expect(stopped != 0 and f"made for {host}" in said and "bin/cmake" in said and "native CMake" in said
				and "CMakeCache.txt" in said and "No sh2eb-elf-gcc" not in said, f"{cmake} ({host}) is refused in {what}", said)
			cache = build / "CMakeCache.txt"
			text = cache.read_text(encoding="utf-8", errors="replace") if cache.exists() else ""
			if build.name != "made":	# there the native CMake had put its own, which is right
				expect("SATURN_TOOLCHAIN:" not in text, f"no SATURN_TOOLCHAIN in the cache it leaves in {what}", text)
			cache.unlink(missing_ok=True)
			again, said = run(native, work, build, toolchain)
			expect(again == 0, f"without CMakeCache.txt the native CMake configures {what} again", said)
	return bad


def main():
	args = sys.argv[1:]
	control = "--control" in args
	if control:
		args.remove("--control")
	given = None
	if "--cmake" in args:
		i = args.index("--cmake")
		if i + 1 >= len(args):
			print("--cmake needs a program")
			return 2
		given = args[i + 1]
		del args[i:i + 2]
	files = [Path(a).resolve() for a in args] or [TOOLCHAIN]
	with tempfile.TemporaryDirectory(prefix="janus-host-cmake-", ignore_cleanup_errors=True) as name:
		work = Path(name).resolve()
		(work / "project").mkdir()
		(work / "project" / "CMakeLists.txt").write_text(PROJECT, encoding="utf-8")
		native, unix = cmakes(given, work)
		if native is None:
			print("host_cmake: no native CMake found: give it with --cmake")
			return 2
		if not unix:
			print("host_cmake: no MSYS or Cygwin CMake here: its refusal is SKIPPED")
		if control:
			if not unix:
				return 0
			text = files[0].read_text(encoding="utf-8")
			cut, count = REFUSAL.subn("", text)
			if count != 1:
				print("host_cmake: the control can't find the refusal in", files[0])
				return 1
			broken = work / "sh2eb-elf.cmake"
			broken.write_text(cut, encoding="utf-8")
			bad = check(broken, native, unix, work)
			good = any("is refused" in what for what in bad)
			print("host_cmake: the control %s" % ("fails, as it must" if good else "PASSED: the check sees nothing"))
			return 0 if good else 1
		bad = []
		for toolchain in files:
			print(toolchain)
			bad += check(toolchain, native, unix, work)
	print("host_cmake: %s" % (f"FAILED, {len(bad)}" if bad else "passed"))
	return 1 if bad else 0


if __name__ == "__main__":
	sys.exit(main())
