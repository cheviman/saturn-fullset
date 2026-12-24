#!/usr/bin/env python3
"""
Name:         emu_licenses_test.py
Description:  The test for emu_licenses.py (#873, #877): refreshes a build, checks the licence list it reports
              against what the emulator's CMakeLists.txt links, and runs package.py with every licence file there
              and again with one taken away, to see that it passes the licences and refuses the missing one; checks
              that a dependency vendored under deps/<name> needs a licence file of its own, and that package.py's
              gathering puts the ones the vendored copies lack in share/janus/licenses, and every one of the build's
              list.
Version:      0.4.0
Created:      17-12-2026
Modified:     24-12-2026 (0.4.0: the fonts chevoz embeds, one of their licences taken away as a control, #878),
              21-12-2026 (0.3.0: the gathering holds every licence file of the build's list, #922),
              18-12-2026 (0.2.0: libchdr's deps, each with its own licence file; zstd's taken away as a second
              control; the gathering, with a control, #877), 17-12-2026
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
import package
from package import LICENSE_NAMES

PACKAGE = REPO / "tools/package/package.py"
EXE = ".exe" if os.name == "nt" else ""
# The root licence of each third party the emulator's CMakeLists.txt builds into its programs (SDL3 by
# add_subdirectory, Dear ImGui's core and backends as chevoz_imgui, libchdr by add_subdirectory), and of each
# dependency libchdr builds from its deps folder (emu/CMakeLists.txt turns WITH_SYSTEM_ZLIB and WITH_SYSTEM_ZSTD off,
# so libchdr's CMakeLists.txt adds deps/lzma-25.01, deps/miniz-3.1.1 and deps/zstd-1.5.7; the last two copies carry
# no licence file, kept in emu/third_party/licenses, #877): the reference is the two CMakeLists.txt, not this
# script's output.
LINKED = ("emu/third_party/SDL/LICENSE.txt", "emu/third_party/imgui/LICENSE.txt", "emu/third_party/libchdr/LICENSE.txt",
	"emu/third_party/libchdr/deps/lzma-25.01/LICENSE", "emu/third_party/licenses/libchdr/deps/miniz-3.1.1/LICENSE",
	"emu/third_party/licenses/libchdr/deps/zstd-1.5.7/LICENSE")
# The dependency folders under libchdr's deps that the build compiles a source in (the same reference): each is a
# third party of its own (#877).
DEPS_BUILT = ("emu/third_party/libchdr/deps/lzma-25.01", "emu/third_party/libchdr/deps/miniz-3.1.1",
	"emu/third_party/libchdr/deps/zstd-1.5.7")
# Licence files of code in the same submodules that no target compiles (ImGui's examples' GLFW, SDL's tests): a
# list that held them would not be the build's.
NOT_LINKED = ("emu/third_party/imgui/examples/libs/glfw/COPYING.txt", "emu/third_party/SDL/test/LICENSE.txt")
# The files the controls take away, one a run: a third party's own (#873 names it) and the one kept for zstd, whose
# copy in libchdr's deps has none (#877).
TAKEN = ("emu/third_party/SDL/LICENSE.txt", "emu/third_party/licenses/libchdr/deps/zstd-1.5.7/LICENSE")
# The licences of what chevoz embeds and nothing compiles, its fonts (#878), and the one its control takes away. They are
# the build's to say: saturn-chevoz's CMakeLists.txt names the font files among chevoz's sources.
EMBEDDED = ("emu/third_party/fonts/inter/LICENSE.txt", "emu/third_party/fonts/jetbrains-mono/OFL.txt",
	"emu/third_party/fonts/fontawesome/LICENSE.txt")
EMBEDDED_TAKEN = "emu/third_party/fonts/jetbrains-mono/OFL.txt"
# The suffix one is renamed with while its control runs.
AWAY = ".away-873"
# The words zstd's BSD licence file starts with (its first and third lines), looked for in the gathered copy.
ZSTD_TEXT = ("BSD License", "For Zstandard software")
# The gathered copy of zstd's licence, below the package's share/janus/licenses.
ZSTD_GATHERED = "emu/third_party/licenses/libchdr/deps/zstd-1.5.7/LICENSE"
# The folder package.py's LICENSE_ROOTS gathers it from; the gathering's control leaves it out.
OVERLAY_ROOT = "emu/third_party/licenses"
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


def rule_checks():
	"""The deps rule on a made-up tree (#877), no build needed: a source in libchdr's deps/zstd-1.5.7 is not covered
	by libchdr's own licence, and is by the file the overlay keeps for it. Returns the failures."""
	fails = []
	top = Path(os.path.abspath(os.sep)) / "tree"
	chdr = "emu/third_party/libchdr"
	sources = [top / chdr / "src/libchdr_chd.c", top / chdr / "deps/zstd-1.5.7/zstddeclib.c"]
	known = {f"{chdr}/LICENSE.txt", f"{chdr}/src/libchdr_chd.c", f"{chdr}/deps/zstd-1.5.7/zstddeclib.c"}
	for path, root in ((sources[1], f"{chdr}/deps/zstd-1.5.7"), (top / chdr / "deps/x.c", chdr),
			(top / chdr / "src/libchdr_chd.c", chdr), (top / "emu/src/main.cpp", None)):
		got = emu_licenses.third_party_root(path)
		got = got.relative_to(top).as_posix() if got is not None else None
		if got != root:
			fails.append(f"rules: {path.relative_to(top).as_posix()}'s root is {got}, not {root}")
	# The control: without the overlay's file the dependency has none, and libchdr's licence doesn't stand in.
	need, unlicensed = emu_licenses.licence_files(sources, top, known, LICENSE_NAMES)
	if need != [f"{chdr}/LICENSE.txt"] or unlicensed != [f"{chdr}/deps/zstd-1.5.7"]:
		fails.append(f"rules: without zstd's file, need {need} and unlicensed {unlicensed}")
	overlay = "emu/third_party/licenses/libchdr/deps/zstd-1.5.7/LICENSE"
	need, unlicensed = emu_licenses.licence_files(sources, top, known | {overlay}, LICENSE_NAMES)
	if need != sorted([f"{chdr}/LICENSE.txt", overlay]) or unlicensed:
		fails.append(f"rules: with zstd's file kept in the overlay, need {need} and unlicensed {unlicensed}")
	# A font among the sources needs its own folder's licence, and another font's doesn't stand in (#878).
	fonts = "emu/third_party/fonts"
	sources = [top / fonts / "mono/Mono.ttf", top / fonts / "inter/Inter.ttf"]
	known = {f"{fonts}/mono/Mono.ttf", f"{fonts}/inter/Inter.ttf", f"{fonts}/inter/LICENSE.txt"}
	need, unlicensed = emu_licenses.licence_files(sources, top, known, LICENSE_NAMES)
	if need != [f"{fonts}/inter/LICENSE.txt"] or unlicensed != [fonts]:
		fails.append(f"rules: a font without its licence, need {need} and unlicensed {unlicensed}")
	print(f"emu_licenses_test: the deps rule on a made-up tree: {'PASS' if not fails else 'FAIL'}")
	return fails


def gather_checks(work, need):
	"""package.py's gathering puts every licence file of the build's list (need) in share/janus/licenses, zstd's BSD
	licence among them; its control, with the overlay folder left out of LICENSE_ROOTS, must not hold zstd's. The
	whole list is what package.py asks for after the gathering, a step its runs here never reach (they stop at the
	missing toolchain): a folder LICENSE_ROOTS lacks shows only here (emu/third_party/saturn-fullset, #922). Returns
	the failures."""
	fails = []
	roots = package.LICENSE_ROOTS
	for label, use in (("gathered", roots), ("control, without " + OVERLAY_ROOT, tuple(r for r in roots if r != OVERLAY_ROOT))):
		stage = work / ("stage-" + str(len(use)))
		package.LICENSE_ROOTS = use
		try:
			package.gather_licenses(stage)
		finally:
			package.LICENSE_ROOTS = roots
		copy = stage / "share/janus/licenses" / ZSTD_GATHERED
		text = copy.read_text(encoding="utf-8") if copy.is_file() else ""
		has = all(t in text for t in ZSTD_TEXT)
		print(f"--- {label}: share/janus/licenses/{ZSTD_GATHERED} {'holds zstd BSD licence' if has else 'is not there'}")
		if has != (use is roots):
			fails.append(f"gathering ({label}): zstd's licence {'there' if has else 'not there'}")
		if use is roots:
			left = [rel for rel in need if not (stage / "share/janus/licenses" / rel).is_file()]
			print(f"--- {label}: {len(need) - len(left)} of the build's {len(need)} licence files in share/janus/licenses")
			for rel in left:
				fails.append(f"gathering: {rel} is in the build's list and not gathered (a folder LICENSE_ROOTS lacks)")
	return fails


def main(argv):
	ap = argparse.ArgumentParser(description="The test for emu_licenses.py (#873).")
	ap.add_argument("build", type=Path, help="a build of emu/ with CHEVOZ_WINDOW=ON")
	args = ap.parse_args(argv)
	for rel in TAKEN + (EMBEDDED_TAKEN,):
		away = REPO / (rel + AWAY)
		if away.exists():
			print(f"emu_licenses_test: {away} is left from a run that stopped: rename it back to {Path(rel).name} first")
			return 1
	fails = rule_checks()
	cmake = cmake_of(args.build)
	emu_licenses.refresh(args.build, cmake)
	need, unlicensed, how = emu_licenses.required(args.build, LICENSE_NAMES)
	print(f"emu_licenses_test: {len(need)} licence files ({how})")
	for rel in need:
		print(f"  {rel}")
	for rel in LINKED:
		if rel not in need:
			fails.append(f"{rel} is not in the build's list")
	taken_away = TAKEN
	if any(rel in need for rel in EMBEDDED):
		taken_away += (EMBEDDED_TAKEN,)
		fails += [f"{rel} is not in the build's list" for rel in EMBEDDED if rel not in need]
	else:
		# //? #878's change to saturn-chevoz isn't in the commit emu is at until it is merged there and the submodule moved:
		# then this branch goes.
		print("emu_licenses_test: NOT CHECKED: this emu's build doesn't name chevoz's fonts among its sources (#878)")
	for rel in NOT_LINKED:
		if rel in need:
			fails.append(f"{rel} is in the list, and no target compiles its code")
	if unlicensed:
		fails.append(f"linked code with no licence file: {', '.join(unlicensed)}")
	sources, source_dir = emu_licenses.linked_sources(args.build)
	roots = set(emu_licenses.third_party_root(s) for s in sources) - {None}
	# The build's source folder is the tree's emu/.
	deps = sorted(r.relative_to(source_dir.parent).as_posix() for r in roots if r.parent.name == emu_licenses.DEPS)
	print(f"emu_licenses_test: deps folders the build compiles: {', '.join(deps)}")
	if deps != sorted(DEPS_BUILT):
		fails.append(f"the build's deps folders are {deps}, not {sorted(DEPS_BUILT)}")
	with tempfile.TemporaryDirectory() as tmp:
		work = Path(tmp)
		code, out = run_package(args.build, work, cmake)
		print("--- package.py with every licence file:")
		for line in out.splitlines()[-5:]:
			print(f"  {line}")
		if not (code != 0 and PASSED_LICENCES in out and REFUSED not in out):
			fails.append("package.py did not get past the emulator's licences with all of them there")
		for rel in taken_away:
			taken = REPO / rel
			away = REPO / (rel + AWAY)
			taken.rename(away)
			try:
				code, out = run_package(args.build, work, cmake)
			finally:
				away.rename(taken)
			print(f"--- control, {rel} taken away:")
			for line in out.splitlines()[-5:]:
				print(f"  {line}")
			if not (code != 0 and REFUSED in out and f"{rel} is missing" in out):
				fails.append("control: package.py did not refuse naming " + rel)
		fails += gather_checks(work, need)
	if not fails:
		print("emu_licenses_test: PASS")
		return 0
	for text in fails:
		print(f"emu_licenses_test: FAIL {text}")
	return 1


if __name__ == "__main__":
	sys.exit(main(sys.argv[1:]))