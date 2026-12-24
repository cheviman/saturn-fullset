#!/usr/bin/env python3
"""
Name:         libgimbal.py
Description:  libGimbal's own unit tests (GimbalTests) on the native emulator (#95), with the host run of the same
              tests as the control: the Saturn discs, one per range of suites, must give the host's cases in the
              same order and with the same status, the control disc must stop inside GblHashTestSuite, and the ram
              disc says what libGimbal's type registry takes against the baseline.
Version:      0.4.2
Created:      05-12-2026
Modified:     24-12-2026 (0.4.2: a run has ten times the console's time before it is given up),
              24-12-2026 (0.4.1: GimbalTests_49_51 has every disc's cap again, #1012),
              24-12-2026 (0.4.0: the fork is the submodule tests/libgimbal/libgimbal unless --libgimbal, #845),
              16-12-2026 (0.3.1: frames counted from power on with the console drive's boot, #832),
              09-12-2026 (0.3.0: the runs stop on the program's last line, --sci-until, #621; the tree's Janus, #622)
Author:       Sebastian Toyos

Why it is built this way (issue #95): the judge is libGimbal's own suite and its own host run, never the emulator.
The host control is the fork's own CMake build with the host's compiler (no generator and no toolchain given) and
threads off, as the Saturn build has none, so both run the same 52 suites. The fork's GimbalTests doesn't fit in
the 1 MB of high work RAM, so its test/CMakeLists.txt makes a disc per range of suites (GimbalTests_<first>_<last>);
the ranges' reports one after the other must be the host's report case for case, in the order the cases ran, and
each disc's own verdict must pass, so a case that only Janus runs, skips or fails, or runs out of order, is seen.
The control disc is the range that holds GblHashTestSuite built with -DLIBGIMBAL_CONTROL=ON (the unaligned loads
the Saturn platform takes away): it must start that suite and not finish it, after the same cases as the host. The
two ram discs are the same program with and without libGimbal's type registry: the ram one must report types > 0
and the baseline types=0; the heap the registry holds and the sections' difference (sh2eb-elf-size -A) are printed.
The first draft of this script was the local worker's, reviewed and changed to the ranges.

The discs are built from sdk/tests/libgimbal (the reference build of the sdk gives the toolchain and the settings,
as cjson.py does). libGimbal is the fork's commit the submodule sdk/tests/libgimbal/libgimbal pins (#845);
--libgimbal takes another checkout, to try a change of the fork before the submodule moves. The emulator is the native
one (chevoz_headless), as --sci-out is its option; htmlsaturn has no such option and stays as it is.

    py sdk/tests/libgimbal.py <reference> [--libgimbal DIR] [--host-exe PATH] [--keep FOLDER] [--jobs N]
        [--emulator native|htmlsaturn|PATH] [--config INI] [--bios us|eur|jp|PATH] [--bios-dir DIR]
"""

import argparse
import os
import re
import shutil
import subprocess
import sys
import tempfile
import threading
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

import buildlog
import buildtree
import framecheck
import sci_project
from sci_out import parse_sci_out, read_cache

# The programs start near frame 855, and the slowest range's last line leaves at frame 3012 with the ODE
# (GimbalTests_0_6, the round's chevoz_headless, 05-12-2026; the report goes out at 9600 bit/s, so the ranges that
# print most take longest): FRAMES gives some 1200 frames more. GblRandomTestSuite's disc draws until two draws repeat
# (lehmerDuplicate: 799,933 generations, some 18,400 frames) and then searches 9999 numbers for duplicates
# (lehmerBenchmark); its last line leaves at frame 19,291 with the ODE, and FRAMES_LONG gives some 2200 more.
# Why a generation takes that long is not measured. The ram discs are done by frame 691 with the ODE.
# GblExceptionTestSuite's benchmark (GimbalTests_49_51) throws 4096 exceptions, and libGimbal's logger asks the time for
# each of its lines, those its filter drops too: 1,609 frames, and the disc's last line at 2955 (24-12-2026). While
# time() waited for a V blank with the display off (#566 to #1012) they were 3,512 and 4897.
FRAMES = 4380
FRAMES_LONG = {"GimbalTests_48_48": 21680}
FRAMES_RAM = 1680
# Each disc's last line, the runs stopping at the end of the frame it went out in, the frames above only caps (#621).
# A range disc and the control end on the scenario's verdict (the fork's gimbal_test_scenario.c, through the logger's
# "* " for its information lines, colours off with no arguments): the control never prints it, as it stops within
# its suite, and runs to its cap as before. The ram discs end on ram.c's LIBGIMBAL_RAM_END.
VERDICT_LINE = "* ********************* [   {}   ] *********************"
PASS_LINE = VERDICT_LINE.format("PASS")
RAM_END_LINE = "LIBGIMBAL_RAM_END"

# A suite whose INIT skips it on the Saturn runs none of its cases, which the host does run: each such suite, with
# why. Any other suite skipped whole is a failure. None is expected: GblBitViewTestSuite skipped itself on a
# big-endian CPU until #503 ("Unimplemented for big endian!" in its GBL_TEST_INIT), but GblBitView only reads and
# writes bytes, so the CPU's byte order doesn't change it, and the fork runs the suite there.
SUITE_SKIPS = {}

# The suite the control stops in, and the line libgimbal_ram prints about its heap.
CONTROL_SUITE = "GblHashTestSuite"
# The fork, as this repository pins it (#845), and what puts it there: its own three submodules come with it. sh4zam.py
# takes it from here too.
LIBGIMBAL_DIR = Path(__file__).resolve().parent / "libgimbal" / "libgimbal"
LIBGIMBAL_HELP = ("the libGimbal fork's checkout with its submodules (default: the submodule sdk/tests/libgimbal/libgimbal, "
	"#845)")
SUBMODULE_COMMAND = "git submodule update --init --recursive sdk/tests/libgimbal/libgimbal"
CONTROL_TYPE = "GBL_HASH_TEST_SUITE_TYPE"
RAM_LINE = re.compile(
	r"LIBGIMBAL_RAM types=(\d+) heap_before_blocks=(\d+) heap_before_bytes=(\d+) heap_after_blocks=(\d+) heap_after_bytes=(\d+)")
RANGE_CUE = re.compile(r"^GimbalTests_(\d+)_(\d+)\.cue$")


def parse_report(text):
	"""Reduce a GimbalTests report to what the script judges: the cases in the order they ran, the suites started and
	finished, the suites skipped whole, and the final verdict. ANSI escapes are stripped first, as the host writes them when its output is a
	tty. Returns a dict with cases (list of (suite, case, status)), started, finished (lists of suite names) and
	verdict ("PASS", "FAIL" or None)."""
	clean = re.sub(r"\x1b\[[0-9;]*m", "", text)
	cases = []
	skipped = []
	started = []
	finished = []
	verdict = None

	for line in clean.splitlines():
		m = re.match(r"^\* \[\s*(PASS|FAIL|SKIP)\s*\]: (\w+)::(\w+)", line)
		if m:
			cases.append((m.group(2), m.group(3), m.group(1)))
			continue
		# A suite skipped whole by its INIT: "* [      SKIP ]: Suite", no case.
		m = re.match(r"^\* \[\s*SKIP\s*\]: (\w+)\s*$", line)
		if m:
			skipped.append(m.group(1))
			continue
		m = re.search(r"Starting TestSuite \[(\w+)\]", line)
		if m:
			started.append(m.group(1))
			continue
		m = re.search(r"Finished TestSuite \[(\w+)\]", line)
		if m:
			finished.append(m.group(1))
			continue
		# The scenario's verdict, "* *** [   PASS   ] ***", printed once at the end of the run.
		m = re.match(r"^\* \*+ \[\s+(PASS|FAIL)\s+\] \*+\s*$", line)
		if m:
			verdict = m.group(1)

	return {"cases": cases, "skipped": skipped, "started": started, "finished": finished, "verdict": verdict}


def size_sections(size, path):
	"""The sections of an .elf as sh2eb-elf-size -A gives them: {name: size}, or None when the file or the run is
	not there. The header line and the Total line are not sections."""
	if not path.is_file():
		return None
	r = subprocess.run([str(size), "-A", str(path)], capture_output=True, text=True)
	if r.returncode:
		return None
	out = {}
	for line in r.stdout.splitlines():
		f = line.split()
		if len(f) < 2 or f[0] in ("section", "Total") or not f[1].isdigit():
			continue
		out[f[0]] = int(f[1])
	return out


def range_cues(build_dir):
	"""The range discs the build wrote, as [(first, last, cue)] in the scenario's order."""
	found = []
	for p in build_dir.rglob("GimbalTests_*.cue"):
		m = RANGE_CUE.match(p.name)
		if m:
			found.append((int(m.group(1)), int(m.group(2)), p))
	return sorted(found)


def control_place(libgimbal):
	"""The place of the control's suite in the fork's scenario (test/source/gimbal_tests.c's GBL_TESTS_ENQUEUE_)."""
	text = (libgimbal / "test" / "source" / "gimbal_tests.c").read_text(encoding="utf-8")
	m = re.search(r"GBL_TESTS_ENQUEUE_\(\s*(\d+),\s*" + CONTROL_TYPE + r"\)", text)
	return int(m.group(1)) if m else None


def run_disc(run, disc, cue, frames, base, until=None):
	"""Run a disc with --sci-out, stopping at the end of the frame until went out in when given (#621). Returns
	(failed, report, text): text is the master's bytes decoded latin-1, and is empty when the disc did not run, so
	that a disc that crashed is not compared as an empty report."""
	out_file = base / f"{disc}-sci-out.txt"
	cmd = [str(run.path), str(cue), str(frames), run.bios, "--sci-out", str(out_file)]
	if until is not None:
		cmd += sci_project.until_args(run, until)

	# A program that crashes into an exception loop makes the emulator log every instruction it can't execute, and on
	# 24-11-2026 such a run filled 11 GB of a script's memory through capture_output (#196): only the last 4096
	# bytes of stderr are kept, read as bytes so that no decoding error stops the reader and blocks the emulator.
	stderr_tail = bytearray()

	def drain_stderr(proc):
		for chunk in iter(lambda: proc.stderr.read(65536), b""):
			stderr_tail.extend(chunk)
			del stderr_tail[:-4096]

	proc = subprocess.Popen(cmd, stdout=subprocess.DEVNULL, stderr=subprocess.PIPE)
	t = threading.Thread(target=drain_stderr, args=(proc,))
	t.start()
	try:
		# Ten times the console's time for the frames: it only has to end a run that hangs, and with the machine full of
		# other checks the longest disc passed three times it on Windows and on Linux (24-12-2026), and ended alone.
		proc.wait(timeout=max(300, frames / 60 * 10))
	except subprocess.TimeoutExpired:
		proc.kill()
		proc.wait()
		t.join()
		return True, f"FAIL {disc}: timeout", ""
	t.join()

	if proc.returncode != 0:
		return True, f"FAIL {disc}: exit {proc.returncode}\n{bytes(stderr_tail).decode('latin-1')[-2000:]}", ""
	if not out_file.is_file():
		return True, f"FAIL {disc}: {out_file} was not written", ""
	try:
		lines = parse_sci_out(out_file)
	except ValueError as e:
		return True, f"FAIL {disc}: {e}", ""

	slave = [l for l in lines if l[1] == "slave"]
	if slave:
		return True, f"FAIL {disc}: the slave wrote {len(slave)} bytes", ""
	if not lines:
		return True, f"FAIL {disc}: no master lines", ""
	text = bytes(l[3] for l in lines).decode("latin-1")
	return False, f"ran {disc}: {len(lines)} bytes, the last at frame {lines[-1][0]}", text


def build(cmake, cmds):
	"""Run each command; on a failure print it as buildlog does and return False."""
	for cmd in cmds:
		r = subprocess.run(cmd, capture_output=True, text=True)
		if r.returncode:
			print(buildlog.command_failure(cmd, r))
			return False
	return True


def main():
	parser = argparse.ArgumentParser(description="libGimbal's unit tests on the native emulator (#95).")
	parser.add_argument("reference", help="the reference build of the sdk (its CMakeCache.txt)")
	parser.add_argument("--libgimbal", metavar="DIR", default=str(LIBGIMBAL_DIR), help=LIBGIMBAL_HELP)
	parser.add_argument("--host-exe", metavar="PATH", help="an already built host GimbalTests; without it the script builds it")
	parser.add_argument("--keep", metavar="FOLDER", help="run in this folder and keep it")
	parser.add_argument("--jobs", type=int, default=4, help="the number of discs to run in parallel")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()

	keep = Path(args.keep).resolve() if args.keep else None
	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(f"libgimbal.py: {e}")
		return 2
	print(f"emulator: {run}")
	if run.kind != "native":
		print("libgimbal.py: --sci-out is the native emulator's (chevoz_headless, #149); htmlsaturn stays as it is", file=sys.stderr)
		return 2

	base = keep if keep else Path(tempfile.mkdtemp(prefix="janus-libgimbal-"))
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
		# The sdk's own build has the sdk as its source; a build of a project that adds the sdk names it SATURN_SDK.
		sdk = Path(entries.get("SATURN_SDK") or entries["CMAKE_HOME_DIRECTORY"])
		libgimbal = Path(args.libgimbal).resolve()
		place = control_place(libgimbal) if libgimbal.is_dir() else None
		if place is None:
			print(f"FAIL: {libgimbal} has no GBL_TESTS_ENQUEUE_ of {CONTROL_TYPE} (" + (f"the submodule isn't there: "
				f"{SUBMODULE_COMMAND}" if libgimbal == LIBGIMBAL_DIR else "not the fork's saturn branch?") + ")")
			return 1
		project = Path(__file__).resolve().parent / "libgimbal"
		cmake = os.environ.get("CMAKE") or entries.get("CMAKE_COMMAND") or "cmake"

		# 1. The host control.
		host_exe = Path(args.host_exe).resolve() if args.host_exe else None
		if host_exe is None:
			host = base / "host"
			if not build(cmake, ([cmake, "-S", str(libgimbal), "-B", str(host), "-DGBL_ENABLE_TESTS=ON",
					"-DTINYCTHREAD_ENABLE_THREADS=OFF", "-DGBL_LZ4_FROM_SOURCE=ON", "-DCMAKE_BUILD_TYPE=Release"],
					[cmake, "--build", str(host), "--config", "Release", "--target", "GimbalTests"])):
				return 1
			host_exe = next((p for p in (host / "test" / "Release" / "GimbalTests.exe", host / "test" / "GimbalTests")
				if p.is_file()), None)
		if host_exe is None or not host_exe.is_file():
			print("FAIL: no host GimbalTests")
			return 1

		# 2. The Saturn discs and the control's, configured as cjson.py configures its project, plus LIBGIMBAL_DIR.
		defines = [f"-DSATURN_SDK={sdk.as_posix()}", f"-DLIBGIMBAL_DIR={libgimbal.as_posix()}",
			"-DSATURN_BUILD_SAMPLES=OFF", "-DSATURN_BUILD_TESTS=OFF"]
		for name in ("CMAKE_MAKE_PROGRAM", "CMAKE_BUILD_TYPE", "SATURN_HOST_TOOLS", "SATURN_TOOLCHAIN", "LIBYAUL_IP_DIR"):
			if entries.get(name):
				defines.append(f"-D{name}={entries[name]}")
		# The reference tree's Janus, built once per tree, unless these options change it (#622).
		defines += buildtree.janus_args(entries["CMAKE_CACHEFILE_DIR"], defines)
		saturn_dir = base / "saturn"
		control_dir = base / "control"
		for build_dir, extra in ((saturn_dir, []), (control_dir, ["-DLIBGIMBAL_CONTROL=ON"])):
			if not build(cmake, ([cmake, "-S", str(project), "-B", str(build_dir), "-G", entries["CMAKE_GENERATOR"],
					"--toolchain", entries["CMAKE_TOOLCHAIN_FILE"]] + defines + extra,)):
				return 1
		if not build(cmake, ([cmake, "--build", str(saturn_dir), "--target", "GimbalTests_discs",
				"libgimbal_ram_disc", "libgimbal_ram_baseline_disc"],)):
			return 1

		ranges = range_cues(saturn_dir)
		if not ranges:
			print(f"FAIL: no GimbalTests_<first>_<last>.cue was built under {saturn_dir}")
			return 1
		# The ranges must be the whole scenario, each once: 0 up to the last, with no gap or overlap.
		expect = 0
		for first, last, _ in ranges:
			if first != expect or last < first:
				print(f"FAIL: the ranges {[(a, b) for a, b, _ in ranges]} don't cover the scenario in order")
				return 1
			expect = last + 1
		control = next(((a, b) for a, b, _ in ranges if a <= place <= b), None)
		if control is None:
			print(f"FAIL: no range holds {CONTROL_SUITE}'s place {place}")
			return 1
		control_target = f"GimbalTests_{control[0]}_{control[1]}"
		if not build(cmake, ([cmake, "--build", str(control_dir), "--target", f"{control_target}_disc"],)):
			return 1
		control_cue = next((p for p in control_dir.rglob(f"{control_target}.cue")), None)
		ram_cue = saturn_dir / "libgimbal_ram.cue"
		baseline_cue = saturn_dir / "libgimbal_ram_baseline.cue"
		for p, name in ((control_cue, f"the control's {control_target}.cue"), (ram_cue, ram_cue), (baseline_cue, baseline_cue)):
			if p is None or not p.is_file():
				print(f"FAIL: {name} was not built")
				return 1

		# 3. The host run, and the discs in parallel: they are independent and the emulator is the bottleneck.
		try:
			host_run = subprocess.run([str(host_exe)], capture_output=True, text=True, timeout=600)
			host_text = (host_run.stdout or "") + (host_run.stderr or "")
		except subprocess.TimeoutExpired:
			host_text = ""

		jobs = [(f"GimbalTests_{a}_{b}", cue, FRAMES_LONG.get(f"GimbalTests_{a}_{b}", FRAMES), PASS_LINE)
			for a, b, cue in ranges]
		jobs += [("control", control_cue, FRAMES, PASS_LINE), ("libgimbal_ram", ram_cue, FRAMES_RAM, RAM_END_LINE),
			("libgimbal_ram_baseline", baseline_cue, FRAMES_RAM, RAM_END_LINE)]
		results = {}
		with ThreadPoolExecutor(max_workers=args.jobs) as pool:
			futures = {pool.submit(run_disc, run, name, cue, frames, base, until): name
				for (name, cue, frames, until) in jobs}
			for fut in futures:
				results[futures[fut]] = fut.result()

		failed = False
		for name, _, _, _ in jobs:
			f, report, _ = results[name]
			print(report)
			failed |= f
		if failed:
			return 1

		# 4a. The host must pass its own suite: the control is only a control if it is green.
		host_rep = parse_report(host_text)
		n_fail = sum(1 for c in host_rep["cases"] if c[2] == "FAIL")
		n_skip = sum(1 for c in host_rep["cases"] if c[2] == "SKIP")
		if host_rep["verdict"] == "PASS" and n_fail == 0 and host_rep["cases"]:
			print(f"PASS host: {len(host_rep['cases'])} cases, {n_skip} SKIP, none FAIL, verdict PASS")
		else:
			failed = True
			print(f"FAIL host: verdict {host_rep['verdict']}, {n_fail} cases FAIL of {len(host_rep['cases'])}")

		# 4b. The ranges one after the other must be the host's run, case for case and in order, and each pass.
		sat_cases = []
		sat_skipped = []
		for a, b, _ in ranges:
			name = f"GimbalTests_{a}_{b}"
			rep = parse_report(results[name][2])
			sat_cases += rep["cases"]
			sat_skipped += rep["skipped"]
			if rep["verdict"] != "PASS" or rep["started"] != rep["finished"]:
				failed = True
				print(f"FAIL {name}: verdict {rep['verdict']}, started {len(rep['started'])} suites, "
					f"finished {len(rep['finished'])} (FRAMES too few, or the program stopped)")
		for suite in sat_skipped:
			if suite in SUITE_SKIPS:
				print(f"skipped whole on the Saturn, as expected: {suite}, {SUITE_SKIPS[suite]}")
			else:
				failed = True
				print(f"FAIL saturn: {suite} skipped whole, which no entry of SUITE_SKIPS expects")
		expected = [c for c in host_rep["cases"] if c[0] not in sat_skipped]
		diffs = [(i + 1, e, g) for i, (e, g) in enumerate(zip(expected, sat_cases)) if e != g]
		if len(expected) != len(sat_cases):
			diffs.append(("count", len(expected), len(sat_cases)))
		if not diffs:
			print(f"PASS saturn: {len(ranges)} discs, {len(sat_cases)} cases as on the host and in its order "
				f"({len(host_rep['cases']) - len(expected)} of the host's in the suites skipped whole)")
		else:
			failed = True
			print(f"FAIL saturn: {len(diffs)} differences against the host")
			for n, e, g in diffs[:20]:
				print(f"  case {n}: host {e}, saturn {g}")

		# 4c. The control must stop inside its suite, after the same cases as the host's range does.
		ctrl_rep = parse_report(results["control"][2])
		range_rep = parse_report(results[control_target][2])
		def until_suite(cases):
			return cases[:next((i for i, c in enumerate(cases) if c[0] == CONTROL_SUITE), len(cases))]
		before = until_suite(range_rep["cases"])
		ctrl_before = until_suite(ctrl_rep["cases"])
		started = CONTROL_SUITE in ctrl_rep["started"]
		finished = CONTROL_SUITE in ctrl_rep["finished"]
		if started and not finished and ctrl_before == before and ctrl_rep["verdict"] is None:
			print(f"PASS control: {control_target} built with LIBGIMBAL_CONTROL started {CONTROL_SUITE} after "
				f"{len(ctrl_before)} cases as the check's, and stopped in it")
		else:
			failed = True
			print(f"FAIL control: started {CONTROL_SUITE}={started}, finished={finished}, verdict {ctrl_rep['verdict']}, "
				f"{len(ctrl_before)} cases before it against {len(before)}")
			print(results["control"][2][-300:])

		# 4d. The ram disc must report types and the baseline none; the heap and the sections are what it takes.
		ram_m = RAM_LINE.search(results["libgimbal_ram"][2])
		base_m = RAM_LINE.search(results["libgimbal_ram_baseline"][2])
		if ram_m is None or int(ram_m.group(1)) <= 0:
			failed = True
			print("FAIL ram: libgimbal_ram printed no LIBGIMBAL_RAM line with types > 0")
		elif base_m is None or int(base_m.group(1)) != 0:
			failed = True
			print(f"FAIL ram: the baseline printed {'no LIBGIMBAL_RAM line' if base_m is None else 'types=' + base_m.group(1)}, expected types=0")
		else:
			blocks = int(ram_m.group(4)) - int(ram_m.group(2))
			nbytes = int(ram_m.group(5)) - int(ram_m.group(3))
			print(f"PASS ram: {ram_m.group(1)} types; the heap after the registry's init minus before: "
				f"{blocks:+d} blocks, {nbytes:+d} bytes")
			# The toolchain's own size: its bin folder (SATURN_TOOLCHAIN, which the toolchain file caches), else PATH.
			toolchain_bin = str(Path(entries["SATURN_TOOLCHAIN"]) / "bin") if entries.get("SATURN_TOOLCHAIN") else None
			size = shutil.which("sh2eb-elf-size", path=toolchain_bin) or shutil.which("sh2eb-elf-size")
			ram_sizes = size_sections(size, ram_cue.with_suffix(".elf")) if size else None
			base_sizes = size_sections(size, baseline_cue.with_suffix(".elf")) if size else None
			if ram_sizes is None or base_sizes is None:
				failed = True
				print("FAIL ram: sh2eb-elf-size -A gave no sections")
			else:
				for n in (".text", ".rodata", ".data", ".bss"):
					r = ram_sizes.get(n, 0)
					b = base_sizes.get(n, 0)
					print(f"  {n}: ram {r}, baseline {b}, libGimbal {r - b:+d}")

		if failed:
			return 1
		print(f"libgimbal: GimbalTests runs on Janus as on the host ({len(sat_cases)} cases, {len(ranges)} discs), "
			f"the control stops in {CONTROL_SUITE}, and the type registry's RAM is measured")
		return 0
	finally:
		if not keep:
			shutil.rmtree(base, ignore_errors=True)


if __name__ == "__main__":
	sys.exit(main())
