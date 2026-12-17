#!/usr/bin/env python3
"""
Name:         emu_licenses_test.py
Description:  The test for emu_licenses.py (#873): refreshes a build, checks the licence list it reports against
              what the emulator's CMakeLists.txt links, and runs package.py with every licence file there and
              again with one taken away, to see that it passes the licences and refuses the missing one.
Version:      0.1.0
Created:      17-12-2026
Modified:     17-12-2026
Author:       Sebastian Toyos

    py tools/package/tests/emu_licenses_test.py <emu build>

<emu build> is a CMake build folder of emu/ configured with -DCHEVOZ_WINDOW=ON, in which chevoz_headless and
chevoz were built. The build is configured again first, so the list tested is the build as it stands.
"""

import argparse
import os
import subprocess
import sys
import tempfile
from pathlib import Path

REPO = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(REPO / "tools/package"))
import emu_licenses
from package import LICENSE_NAMES

PACKAGE = REPO / "tools/package/package.py"
EXE = ".exe" if os.name == "nt" else ""
# The root licence of each third party the emulator's CMakeLists.txt builds into its programs (SDL3 by
# add_subdirectory, Dear ImGui's core and backends as chevoz_imgui, libchdr by add_subdirectory): the reference
# is emu/CMakeLists.txt, not this script's output.
LINKED = ("emu/third_party/SDL/LICENSE.txt", "emu/third_party/imgui/LICENSE.txt", "emu/third_party/libchdr/LICENSE.txt")
# Licence files of code in the same submodules that no target compiles (ImGui's examples' GLFW, SDL's tests): a
# list that held them would not be the build's.
NOT_LINKED = ("emu/third_party/imgui/examples/libs/glfw/COPYING.txt", "emu/third_party/SDL/test/LICENSE.txt")
# The file the control takes away (#873 names it).
TAKEN = "emu/third_party/SDL/LICENSE.txt"
# The suffix it is renamed with while the control runs.
AWAY = ".away-873"
# package.py checks the emulator's licences before the toolchains, so with no toolchain given a run whose licences
# are all there stops at the toolchain, with this text.
PASSED_LICENCES = "no bin/sh2eb-elf-gcc"
# The text of package.py's refusal.
REFUSED = "licences are not all there"


def find_program(build, name):
	"""The first file (sorted) under a build folder named name + EXE; exits naming it when there is none."""
	hits = sorted(p for p in Path(build).rglob(name + EXE) if p.is_file())
	if not hits:
		raise SystemExit(f"emu_licenses_test: {build} has no {name + EXE}")
	return hits[0]


def cmake_of(build):
	"""The cmake that configured the build; on this machine the first cmake on PATH can be MSYS2's, which can't
	read C:/ paths."""
	env = os.environ.get("CMAKE")
	if env:
		return env
	cache = Path(build) / "CMakeCache.txt"
	for line in cache.read_text(encoding="utf-8", errors="replace").splitlines():
		if line.startswith("CMAKE_COMMAND:INTERNAL="):
			return line.split("=", 1)[1]
	raise SystemExit(f"emu_licenses_test: {cache} names no CMAKE_COMMAND")


def run_package(build, work, cmake):
	"""A package.py run over the build's two programs with no toolchain, as (returncode, output)."""
	r = subprocess.run([sys.executable, str(PACKAGE),
		"--toolchain", str(work / "none"),
		"--m68k-toolchain", str(work / "none"),
		"--toolchain-sources", str(work / "none"),
		"--work", str(work / "pkg"),
		"--headless", str(find_program(build, "chevoz_headless")),
		"--window", str(find_program(build, "chevoz")),
		"--cmake", cmake], capture_output=True, text=True)
	return r.returncode, r.stdout + r.stderr


def main(argv):
	ap = argparse.ArgumentParser(description="The test for emu_licenses.py (#873).")
	ap.add_argument("build", type=Path, help="a build of emu/ with CHEVOZ_WINDOW=ON")
	args = ap.parse_args(argv)
	taken = REPO / TAKEN
	away = taken.with_name(taken.name + AWAY)
	if away.exists():
		print(f"emu_licenses_test: {away} is left from a run that stopped: rename it back to {taken.name} first")
		return 1
	fails = []
	cmake = cmake_of(args.build)
	emu_licenses.refresh(args.build, cmake)
	need, unlicensed, how = emu_licenses.required(args.build, LICENSE_NAMES)
	print(f"emu_licenses_test: {len(need)} licence files ({how})")
	for rel in need:
		print(f"  {rel}")
	for rel in LINKED:
		if rel not in need:
			fails.append(f"{rel} is not in the build's list")
	for rel in NOT_LINKED:
		if rel in need:
			fails.append(f"{rel} is in the list, and no target compiles its code")
	if unlicensed:
		fails.append(f"linked code with no licence file: {', '.join(unlicensed)}")
	with tempfile.TemporaryDirectory() as tmp:
		work = Path(tmp)
		code, out = run_package(args.build, work, cmake)
		print("--- package.py with every licence file:")
		for line in out.splitlines()[-5:]:
			print(f"  {line}")
		if not (code != 0 and PASSED_LICENCES in out and REFUSED not in out):
			fails.append("package.py did not get past the emulator's licences with all of them there")
		taken.rename(away)
		try:
			code, out = run_package(args.build, work, cmake)
		finally:
			away.rename(taken)
		print(f"--- control, {TAKEN} taken away:")
		for line in out.splitlines()[-5:]:
			print(f"  {line}")
		if not (code != 0 and REFUSED in out and f"{TAKEN} is missing" in out):
			fails.append("control: package.py did not refuse naming " + TAKEN)
	if not fails:
		print("emu_licenses_test: PASS")
		return 0
	for text in fails:
		print(f"emu_licenses_test: FAIL {text}")
	return 1


if __name__ == "__main__":
	sys.exit(main(sys.argv[1:]))