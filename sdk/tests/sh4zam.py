#!/usr/bin/env python3
"""
Name:         sh4zam.py
Description:  sh4zam's own unit tests (Sh4zamTests) on the native emulator (#96), on its Saturn target's float API,
              with the host run of the same tests as the control: each suite's disc must give the host's cases for
              that suite, in the same order and with the same status, and the control disc, whose float products are
              one unit in the last place off, must fail the scalar suite.
Version:      0.5.0
Created:      05-12-2026
Modified:     24-12-2026 (0.5.0: libGimbal is the submodule of tests/libgimbal unless --libgimbal, #845),
              16-12-2026 (0.4.2: frames counted from power on with the console drive's boot, #832),
              16-12-2026 (0.4.1: MacPorts' clang 20 with its own libc++ for the host control, #96),
              09-12-2026 (0.4.0: the runs stop on the program's last line, --sci-until, #621; the tree's Janus, #622)
Author:       Sebastian Toyos

Why it is built this way (issue #96): the judge is sh4zam's own suite, with cglm on float as its reference, and its
host run, never the emulator. sdk/tests/sh4zam builds both: without the toolchain it is the host's Sh4zamTests, with
it a disc per suite (the fork's test/CMakeLists.txt), the libGimbal fork of #95 as the framework in both. The
benchmarks are off in both (they need a clock the Saturn doesn't have yet). All eight suites run; a suite that
can't, for an SDK gap, goes in NOT_RUN with why, its host cases listed and not compared. The control is the scalar suite's disc linked with
control_mulsf3.c: nm must show its __mulsf3 is not libgcc's, and the disc must fail, its first failure in the scalar
suite after the same cases as the check's disc. libgimbal.py's report reader and disc runner are reused.

The host control is C++23 and includes <print>, so it needs a host compiler whose library has it; the script tries
CMake's default, then g++-14, g++-15, clang++ with libc++ and MacPorts' clang 20, and fails in one line when none has it:
- Windows: MSVC, Visual Studio 2022 17.7 or later (MSVC STL 19.37); measured with the round's MSVC.
- Linux: GCC 14 or later (libstdc++ 14), e.g. `apt install g++-14` on Ubuntu 24.04, whose g++ 13 lacks it; or clang
  with libc++ 18 or later.
- macOS: Apple clang 14 (the Command Line Tools of macOS 12) has no <print>. MacPorts' clang 20
  (`sudo port install clang-20`) has it in its own libc++, which the script links in. Measured on macOS 12.7.6,
  16-12-2026. //? Xcode 16's clang: cppreference lists Apple Clang 15.0.0 and 16.0.0 for <print> with notes that were
  not read; not measured.

    py sdk/tests/sh4zam.py <reference> --sh4zam DIR [--libgimbal DIR] --cglm DIR [--host-exe PATH] [--keep FOLDER]
        [--jobs N] [--emulator native|htmlsaturn|PATH] [--config INI] [--bios us|eur|jp|PATH] [--bios-dir DIR]
"""

import argparse
import os
import re
import shutil
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

import buildtree
import framecheck
from libgimbal import LIBGIMBAL_DIR, LIBGIMBAL_HELP, PASS_LINE, VERDICT_LINE, build, parse_report, run_disc
from sci_out import read_cache

# The discs start near frame 855 and the slowest's last line leaves at frame 4144 with the ODE (the memory suite, whose
# memcpy_alignment_sweep_full alone takes 1,224 frames; r11-base's chevoz_headless, 08-12-2026): FRAMES gives some
# 1300 frames more, as it did over the complex suite's 2861 with the ODE before the memory suite ran (#532).
FRAMES = 5680
# The runs stop at the end of the frame of the scenario's verdict, FRAMES only the cap (#621): PASS for the suites,
# FAIL for the control, which must fail.
FAIL_LINE = VERDICT_LINE.format("FAIL")

# The suites whose discs don't run, by their place in the scenario, with why (issues proposed in #96's report).
# The XMTRX suite (4) runs since #502, its xmtrx functions and tables in low work RAM, and the memory suite (6) since
# #532, its memcpy buffers in low work RAM's zeroed part (sh4zam/CMakeLists.txt).
NOT_RUN = {}

# The control's suite and the case it must fail first: shz::sqrtf(1.0f) == 1.0f, the first exact product check.
CONTROL_PLACE = 0
CONTROL_SUITE = "shz_scalar_test_suite"
CONTROL_CASE = "sqrtf"


# The host control needs a C++ compiler whose library has C++23's <print> (P2093R14): sh4zam's test/shz_test.hpp
# includes it. The first versions, from cppreference's C++23 support table and libc++'s C++23 status page (read
# 06-12-2026): libstdc++ 14 (GCC 14), libc++ 18 (complete; 17 was partial), MSVC STL 19.37 (Visual Studio 2022
# 17.7). Each candidate is tried in this order with a one-line test compile, through CMake with the generator the host
# build uses, so the probe compiles as the build does: CMake's default first (Windows: MSVC; Linux: $CXX, else c++;
# macOS: Xcode's clang), then the newer GCCs, then clang with libc++. The first that compiles builds the host.
# Each entry: (name, C++ compiler, C compiler of the same toolchain, extra C++ flags, links its own libc++).
# MacPorts' clang 20 comes last. On macOS 12 its libc++ headers mark <print>'s float formatting (to_chars) as
# introduced in macOS 13.3, because they check against the system's libc++. The program links MacPorts' own libc++
# instead (own_libcxx_link), which has to_chars, so that check is turned off (_LIBCPP_DISABLE_AVAILABILITY).
HOST_CXX_CANDIDATES = [
	("g++-14", "g++-14", "gcc-14", "", False),
	("g++-15", "g++-15", "gcc-15", "", False),
	("clang++ with libc++", "clang++", "clang", "-stdlib=libc++", False),
	("MacPorts clang 20 with its own libc++", "clang++-mp-20", "clang-mp-20",
		"-stdlib=libc++ -D_LIBCPP_DISABLE_AVAILABILITY", True),
]
HOST_CXX_NEED = "C++23 <print> (GCC 14+, clang with libc++ 18+, or MSVC 19.37+)"

PROBE_CMAKE = """cmake_minimum_required(VERSION 3.21)
project(print_probe LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
add_executable(print_probe probe.cpp)
"""
PROBE_SOURCE = "#include <print>\nint main() { std::print(\"{}\\n\", 23); }\n"


def own_libcxx_link(cxx):
	"""The linker flags that make a program use the libc++ and libunwind of the compiler's own install, or None.

	MacPorts installs clang 20 in /opt/local/libexec/llvm-20 (lib/clang/20, lib/libc++, lib/libunwind), and
	/opt/local/bin/clang++-mp-20 is a script that runs it. So the folder comes from the compiler: its resource folder
	(-print-resource-dir) is lib/clang/<version>. The rpaths let the program run from the build folder."""
	r = subprocess.run([cxx, "-print-resource-dir"], capture_output=True, text=True)
	if r.returncode != 0 or not r.stdout.strip():
		return None
	lib = Path(r.stdout.strip()).parent.parent
	if not (lib / "libc++").is_dir() or not (lib / "libunwind").is_dir():
		return None
	return f"-L{lib / 'libc++'} -Wl,-rpath,{lib / 'libc++'} -Wl,-rpath,{lib / 'libunwind'}"


def host_cxx(cmake, base):
	"""The CMake defines of the first host C++ compiler that has <print> ([] for CMake's default), or None."""
	candidates = [("default", [])]
	for name, cxx, cc, flags, own_libcxx in HOST_CXX_CANDIDATES:
		if shutil.which(cxx) is None:
			continue
		link = own_libcxx_link(cxx) if own_libcxx else None
		if own_libcxx and link is None:
			continue
		defines = [f"-DCMAKE_CXX_COMPILER={cxx}"]
		if shutil.which(cc):
			defines.append(f"-DCMAKE_C_COMPILER={cc}")
		if flags:
			defines.append(f"-DCMAKE_CXX_FLAGS={flags}")
		if link:
			defines.append(f"-DCMAKE_EXE_LINKER_FLAGS={link}")
		candidates.append((name, defines))
	source = base / "print-probe"
	source.mkdir(parents=True, exist_ok=True)
	(source / "CMakeLists.txt").write_text(PROBE_CMAKE, encoding="utf-8")
	(source / "probe.cpp").write_text(PROBE_SOURCE, encoding="utf-8")
	tried = []
	for n, (name, defines) in enumerate(candidates):
		probe = base / f"print-probe-{n}"
		ok = all(subprocess.run(cmd, capture_output=True, text=True).returncode == 0 for cmd in (
			[cmake, "-S", str(source), "-B", str(probe), "-DCMAKE_BUILD_TYPE=Release"] + defines,
			[cmake, "--build", str(probe), "--config", "Release"]))
		shutil.rmtree(probe, ignore_errors=True)
		if ok:
			print(f"host C++: {name} has <print>" + (f" ({' '.join(defines)})" if defines else ""))
			return defines
		tried.append(name)
	print(f"FAIL: no host C++ compiler has {HOST_CXX_NEED}; tried: {', '.join(tried)}")
	return None


def scenario_suites(sh4zam):
	"""The suites in the fork's scenario order: {place: suite name}, from shz_test_scenario.c's SHZ_TESTS_ENQUEUE_."""
	text = (sh4zam / "test" / "shz_test_scenario.c").read_text(encoding="utf-8")
	return {int(m.group(1)): m.group(2).lower()
		for m in re.finditer(r"SHZ_TESTS_ENQUEUE_\(\s*(\d+),\s*(SHZ_\w+_TEST_SUITE)_TYPE\)", text)}


def symbol_size(nm, elf, name):
	"""The size nm -S gives a defined symbol of the .elf, or None."""
	r = subprocess.run([nm, "-S", str(elf)], capture_output=True, text=True)
	for line in r.stdout.splitlines():
		f = line.split()
		if len(f) == 4 and f[3] == name and f[2] in "TtWw":
			return int(f[1], 16)
	return None


def main():
	parser = argparse.ArgumentParser(description="sh4zam's unit tests on the native emulator (#96).")
	parser.add_argument("reference", help="the reference build of the sdk (its CMakeCache.txt)")
	parser.add_argument("--sh4zam", metavar="DIR", required=True, help="the sh4zam fork's checkout (branch saturn)")
	parser.add_argument("--libgimbal", metavar="DIR", default=str(LIBGIMBAL_DIR), help=LIBGIMBAL_HELP)
	parser.add_argument("--cglm", metavar="DIR", required=True, help="cglm's checkout at sh4zam's pinned commit")
	parser.add_argument("--host-exe", metavar="PATH", help="an already built host Sh4zamTests; without it the script builds it")
	parser.add_argument("--keep", metavar="FOLDER", help="run in this folder and keep it")
	parser.add_argument("--jobs", type=int, default=4, help="the number of discs to run in parallel")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()

	keep = Path(args.keep).resolve() if args.keep else None
	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(f"sh4zam.py: {e}")
		return 2
	print(f"emulator: {run}")
	if run.kind != "native":
		print("sh4zam.py: --sci-out is the native emulator's (chevoz_headless, #149); htmlsaturn stays as it is", file=sys.stderr)
		return 2

	base = keep if keep else Path(tempfile.mkdtemp(prefix="janus-sh4zam-"))
	base.mkdir(parents=True, exist_ok=True)
	try:
		cache = Path(args.reference).resolve() / "CMakeCache.txt"
		if not cache.is_file():
			print(f"not found: {cache}")
			return 1
		entries = read_cache(cache)
		for name in ("CMAKE_HOME_DIRECTORY", "CMAKE_TOOLCHAIN_FILE", "CMAKE_GENERATOR"):
			if not entries.get(name):
				print(f"FAIL: {name} not in CMakeCache.txt")
				return 1
		sdk = Path(entries.get("SATURN_SDK") or entries["CMAKE_HOME_DIRECTORY"])
		dirs = {name: Path(value).resolve() for name, value in
			(("SH4ZAM_DIR", args.sh4zam), ("LIBGIMBAL_DIR", args.libgimbal), ("CGLM_DIR", args.cglm))}
		suites = scenario_suites(dirs["SH4ZAM_DIR"]) if dirs["SH4ZAM_DIR"].is_dir() else {}
		if CONTROL_PLACE not in suites or suites[CONTROL_PLACE] != CONTROL_SUITE:
			print(f"FAIL: {dirs['SH4ZAM_DIR']} has no SHZ_TESTS_ENQUEUE_ with {CONTROL_SUITE} at {CONTROL_PLACE} (not the fork's saturn branch?)")
			return 1
		project = Path(__file__).resolve().parent / "sh4zam"
		cmake = os.environ.get("CMAKE") or entries.get("CMAKE_COMMAND") or "cmake"
		dir_defines = [f"-D{name}={path.as_posix()}" for name, path in dirs.items()]

		# 1. The host control: the same project without the toolchain.
		host_exe = Path(args.host_exe).resolve() if args.host_exe else None
		if host_exe is None:
			host = base / "host"
			cxx_defines = host_cxx(cmake, base)
			if cxx_defines is None:
				return 1
			if not build(cmake, ([cmake, "-S", str(project), "-B", str(host), "-DCMAKE_BUILD_TYPE=Release"] + dir_defines + cxx_defines,
					[cmake, "--build", str(host), "--config", "Release", "--target", "Sh4zamTests"])):
				return 1
			test_dir = host / "sh4zam" / "test"
			host_exe = next((p for p in (test_dir / "Release" / "Sh4zamTests.exe", test_dir / "Sh4zamTests") if p.is_file()), None)
		if host_exe is None or not host_exe.is_file():
			print("FAIL: no host Sh4zamTests")
			return 1

		# 2. The discs and the control's, configured as libgimbal.py configures its project.
		defines = [f"-DSATURN_SDK={sdk.as_posix()}", "-DSATURN_BUILD_SAMPLES=OFF", "-DSATURN_BUILD_TESTS=OFF"] + dir_defines
		for name in ("CMAKE_MAKE_PROGRAM", "CMAKE_BUILD_TYPE", "SATURN_HOST_TOOLS", "SATURN_TOOLCHAIN", "LIBYAUL_IP_DIR"):
			if entries.get(name):
				defines.append(f"-D{name}={entries[name]}")
		# The reference tree's Janus, built once per tree, unless these options change it (#622).
		defines += buildtree.janus_args(entries["CMAKE_CACHEFILE_DIR"], defines)
		saturn_dir = base / "saturn"
		control_dir = base / "control"
		places = [n for n in sorted(suites) if n not in NOT_RUN]
		for build_dir, extra, targets in ((saturn_dir, [], [f"Sh4zamTests_{n}_disc" for n in places]),
				(control_dir, ["-DSH4ZAM_CONTROL=ON"], [f"Sh4zamTests_{CONTROL_PLACE}_disc"])):
			if not build(cmake, ([cmake, "-S", str(project), "-B", str(build_dir), "-G", entries["CMAKE_GENERATOR"],
					"--toolchain", entries["CMAKE_TOOLCHAIN_FILE"]] + defines + extra,
					[cmake, "--build", str(build_dir), "--target"] + targets)):
				return 1
		cues = {n: saturn_dir / "sh4zam" / "test" / f"Sh4zamTests_{n}.cue" for n in places}
		control_cue = control_dir / "sh4zam" / "test" / f"Sh4zamTests_{CONTROL_PLACE}.cue"
		for p in list(cues.values()) + [control_cue]:
			if not p.is_file():
				print(f"FAIL: {p} was not built")
				return 1

		# The control must change something: its __mulsf3 is control_mulsf3.c's, not libgcc's.
		nm = None
		if entries.get("SATURN_TOOLCHAIN"):
			nm = shutil.which("sh2eb-elf-nm", path=str(Path(entries["SATURN_TOOLCHAIN"]) / "bin"))
		nm = nm or shutil.which("sh2eb-elf-nm")
		check_size = symbol_size(nm, cues[CONTROL_PLACE].with_suffix(".elf"), "___mulsf3") if nm else None
		control_size = symbol_size(nm, control_cue.with_suffix(".elf"), "___mulsf3") if nm else None
		if check_size is None or control_size is None or check_size == control_size:
			print(f"FAIL control: __mulsf3 is {check_size} bytes in the check and {control_size} in the control (nm)")
			return 1
		print(f"control: __mulsf3 is {control_size:#x} bytes (control_mulsf3.c), libgcc's {check_size:#x} in the check")

		# 3. The host run, and the discs in parallel.
		try:
			host_run = subprocess.run([str(host_exe)], capture_output=True, text=True, timeout=600)
			host_text = (host_run.stdout or "") + (host_run.stderr or "")
		except subprocess.TimeoutExpired:
			host_text = ""
		jobs = [(f"Sh4zamTests_{n}", cues[n], PASS_LINE) for n in places] + [("control", control_cue, FAIL_LINE)]
		results = {}
		with ThreadPoolExecutor(max_workers=args.jobs) as pool:
			futures = {pool.submit(run_disc, run, name, cue, FRAMES, base, until): name for name, cue, until in jobs}
			for fut in futures:
				results[futures[fut]] = fut.result()
		failed = False
		for name, _, _ in jobs:
			f, report, _ = results[name]
			print(report)
			failed |= f
		if failed:
			return 1

		# 4a. The host must pass.
		host_rep = parse_report(host_text)
		n_fail = sum(1 for c in host_rep["cases"] if c[2] == "FAIL")
		n_skip = sum(1 for c in host_rep["cases"] if c[2] == "SKIP")
		if host_rep["verdict"] == "PASS" and n_fail == 0 and host_rep["cases"]:
			print(f"PASS host: {len(host_rep['cases'])} cases, {n_skip} SKIP, none FAIL, verdict PASS")
		else:
			failed = True
			print(f"FAIL host: verdict {host_rep['verdict']}, {n_fail} cases FAIL of {len(host_rep['cases'])}")

		# 4b. Each disc must give the host's cases of its suite, in order and with the same status, and pass.
		n_cases = 0
		for n in places:
			name = f"Sh4zamTests_{n}"
			rep = parse_report(results[name][2])
			expected = [c for c in host_rep["cases"] if c[0] == suites[n]]
			if rep["cases"] == expected and expected and rep["verdict"] == "PASS":
				n_cases += len(expected)
				print(f"PASS {name}: {suites[n]}, {len(expected)} cases as on the host")
			else:
				failed = True
				diffs = [(i + 1, e, g) for i, (e, g) in enumerate(zip(expected, rep["cases"])) if e != g]
				print(f"FAIL {name}: {suites[n]}, verdict {rep['verdict']}, {len(rep['cases'])} cases against the "
					f"host's {len(expected)}; first differences {diffs[:5]}")
		for n, why in sorted(NOT_RUN.items()):
			not_compared = sum(1 for c in host_rep["cases"] if c[0] == suites.get(n))
			print(f"not run: {suites.get(n)} ({not_compared} host cases not compared): {why}")

		# 4c. The control must fail its suite, first at CONTROL_CASE, after the same cases as the check's disc.
		ctrl_rep = parse_report(results["control"][2])
		check_rep = parse_report(results[f"Sh4zamTests_{CONTROL_PLACE}"][2])
		first_fail = next((i for i, c in enumerate(ctrl_rep["cases"]) if c[2] == "FAIL"), None)
		if (first_fail is not None and ctrl_rep["cases"][first_fail][:2] == (CONTROL_SUITE, CONTROL_CASE)
				and ctrl_rep["cases"][:first_fail] == check_rep["cases"][:first_fail] and ctrl_rep["verdict"] == "FAIL"):
			print(f"PASS control: float products one unit off fail {CONTROL_SUITE}::{CONTROL_CASE} after {first_fail} "
				f"cases as the check's, verdict FAIL")
		else:
			failed = True
			print(f"FAIL control: first failure {ctrl_rep['cases'][first_fail] if first_fail is not None else None}, "
				f"verdict {ctrl_rep['verdict']}")
			print(results["control"][2][-300:])

		if failed:
			return 1
		print(f"sh4zam: the float API's tests run on Janus as on the host ({n_cases} cases, {len(places)} discs), "
			f"{len(NOT_RUN)} suites not run for SDK gaps, and the control fails")
		return 0
	finally:
		if not keep:
			shutil.rmtree(base, ignore_errors=True)


if __name__ == "__main__":
	sys.exit(main())
