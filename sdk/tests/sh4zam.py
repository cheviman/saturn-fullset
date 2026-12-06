#!/usr/bin/env python3
"""
Name:         sh4zam.py
Description:  sh4zam's own unit tests (Sh4zamTests) on the native emulator (#96), on its Saturn target's float API,
              with the host run of the same tests as the control: each suite's disc must give the host's cases for
              that suite, in the same order and with the same status, and the control disc, whose float products are
              one unit in the last place off, must fail the scalar suite.
Version:      0.1.0
Created:      05-12-2026
Modified:     05-12-2026
Author:       Sebastian Toyos

Why it is built this way (issue #96): the judge is sh4zam's own suite, with cglm on float as its reference, and its
host run, never the emulator. sdk/tests/sh4zam builds both: without the toolchain it is the host's Sh4zamTests, with
it a disc per suite (the fork's test/CMakeLists.txt), the libGimbal fork of #95 as the framework in both. The
benchmarks are off in both (they need a clock the Saturn doesn't have yet). Two suites don't run, each for an SDK
gap named in NOT_RUN; their host cases are listed, not compared. The control is the scalar suite's disc linked with
control_mulsf3.c: nm must show its __mulsf3 is not libgcc's, and the disc must fail, its first failure in the scalar
suite after the same cases as the check's disc. libgimbal.py's report reader and disc runner are reused.

    py sdk/tests/sh4zam.py <reference> --sh4zam DIR --libgimbal DIR --cglm DIR [--host-exe PATH] [--keep FOLDER]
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

import framecheck
from libgimbal import build, parse_report, run_disc
from sci_out import read_cache

# The discs start about frame 691 and the slowest's last line leaves at frame 2861 (the complex suite, the round's
# chevoz_headless, 05-12-2026): FRAMES gives some 1300 frames more.
FRAMES = 4200

# The suites whose discs don't run, by their place in the scenario, with why (issues proposed in #96's report).
NOT_RUN = {
	4: "its disc overflows high work RAM, by 180,112 bytes at -Os (Janus links a program there only)",
	6: "its .bss ends at 06132840H, past high work RAM's end at 06100000H, which janus.x doesn't check: it prints nothing",
}

# The control's suite and the case it must fail first: shz::sqrtf(1.0f) == 1.0f, the first exact product check.
CONTROL_PLACE = 0
CONTROL_SUITE = "shz_scalar_test_suite"
CONTROL_CASE = "sqrtf"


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
	parser.add_argument("--libgimbal", metavar="DIR", required=True, help="the libGimbal fork's checkout (#95)")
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
			if not build(cmake, ([cmake, "-S", str(project), "-B", str(host), "-DCMAKE_BUILD_TYPE=Release"] + dir_defines,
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
		jobs = [(f"Sh4zamTests_{n}", cues[n]) for n in places] + [("control", control_cue)]
		results = {}
		with ThreadPoolExecutor(max_workers=args.jobs) as pool:
			futures = {pool.submit(run_disc, run, name, cue, FRAMES, base): name for name, cue in jobs}
			for fut in futures:
				results[futures[fut]] = fut.result()
		failed = False
		for name, _ in jobs:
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
