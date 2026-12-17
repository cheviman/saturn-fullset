"""
Name:         jobs_perf.py
Description:  cpu_jobs_perf_set(true) not resetting the master's FRC wrap count (#390): builds
              sdk/tests/jobs_perf from a reference build of the sdk (Release, LTO, as the SDK builds a
              program), runs its disc and its control with --sci-out, and checks that the perf counters
              are enabled only when asked, that an interval spanning the call keeps its ticks, and that
              the control (old code) loses wraps.
Version:      0.2.1
Created:      02-12-2026
Modified:     16-12-2026 (0.2.1: frames counted from power on with the console drive's boot, #832),
              09-12-2026 (0.2.0: the runs stop on the program's last line, --sci-until, #621; the tree's Janus, #622)
Author:       Sebastian Toyos

The disc's interval A has no call in it; interval B has cpu_jobs_perf_set(true) in its middle. Since
#390, that call does not reset the FRC wrap count, so B's ticks equal A's within the polling
tolerance. The control defines JOBS_PERF_CONTROL, so TEST_CALL is cpu_perf_init, which does reset
the count: B is A minus the wraps counted until the call.

    py sdk/tests/jobs_perf.py <reference build of the sdk> [--emulator ...]
"""

import argparse
import os
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

import buildlog
import buildtree
import framecheck
import sci_project
from sci_out import parse_sci_out, read_cache

# SDK discs reach their program near frame 855 with the US BIOS; the two intervals take well under a
# second, and the waits are short.
FRAMES = 1680
# The program's last line on the SCI, its main's printf("done\n") before it loops: the runs stop at the end of
# the frame it went out in, FRAMES only the cap (#621).
LAST_LINE = "done"

# A wrap is 65,536 ticks (cpu/perf.h).
WRAP = 65536

# Two intervals of the same fields, started and stopped on a VBLANK-IN wait, differ by the polling
# of the wait, far less than a wrap.
TOLERANCE = 2000

DISC = "jobs_perf"
CONTROL = "jobs_perf_control"


def run_disc(run, out, base, disc):
	"""The master's text of one disc, or None and a reason."""
	cue = out / f"{disc}.cue"
	if not cue.is_file():
		return None, f"{cue} not found"
	out_file = base / f"{disc}-sci-out.txt"
	cmd = [str(run.path), str(cue), str(FRAMES), run.bios, "--sci-out", str(out_file),
		*sci_project.until_args(run, LAST_LINE)]
	r = subprocess.run(cmd, capture_output=True, text=True)
	if r.returncode != 0:
		return None, f"exit {r.returncode}\n{r.stderr[-2000:]}"
	try:
		sci = parse_sci_out(out_file)
	except (ValueError, OSError) as e:
		return None, str(e)
	text = bytes(b for (_frame, cpu, _cycle, b) in sci if cpu == "master").decode("ascii", errors="replace")
	if LAST_LINE not in text.splitlines():
		return None, f"the program did not reach its end\n{text[-200:]}"
	return text, None


def parse_enabled(text):
	for line in text.splitlines():
		m = re.match(r"enabled (\d)(\d)(\d)", line)
		if m:
			return m.group(1) + m.group(2) + m.group(3)
	return None


def parse_intervals(text):
	for line in text.splitlines():
		m = re.match(r"intervals (\d+) (\d+)", line)
		if m:
			return int(m.group(1)), int(m.group(2))
	return None


def main():
	parser = argparse.ArgumentParser(description="cpu_jobs_perf_set(true) not resetting the master's FRC wrap count (#390).")
	parser.add_argument("reference", help="the reference build of the sdk (its CMakeCache.txt)")
	parser.add_argument("--keep", metavar="FOLDER", help="run in this folder and keep it")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()

	keep = Path(args.keep).resolve() if args.keep else None
	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(f"jobs_perf.py: {e}")
		return 2
	print(f"emulator: {run}")

	if run.kind != "native":
		print("jobs_perf.py: --sci-out is the native emulator's (chevoz_headless, #149); htmlsaturn stays as "
			"it is", file=sys.stderr)
		return 2

	base = keep if keep else Path(tempfile.mkdtemp(prefix="janus-jobs_perf-"))
	base.mkdir(parents=True, exist_ok=True)
	try:
		build = Path(args.reference).resolve()
		cache = build / "CMakeCache.txt"
		if not cache.is_file():
			print(f"not found: {cache}")
			return 1
		entries = read_cache(cache)

		for name in ("CMAKE_HOME_DIRECTORY", "CMAKE_TOOLCHAIN_FILE", "CMAKE_GENERATOR"):
			if not entries.get(name):
				print(f"FAIL: {name} not in CMakeCache.txt")
				return 1
		sdk = Path(entries["CMAKE_HOME_DIRECTORY"])
		project = Path(__file__).resolve().parent / "jobs_perf"
		print(f"sdk: {sdk}")

		cmake = os.environ.get("CMAKE") or entries.get("CMAKE_COMMAND") or "cmake"
		out = base / "build"

		# The project builds only its discs: not the sdk's samples nor its tests.
		configure = [cmake, "-S", str(project), "-B", str(out),
			"-G", entries["CMAKE_GENERATOR"],
			"--toolchain", entries["CMAKE_TOOLCHAIN_FILE"],
			f"-DSATURN_SDK={sdk.as_posix()}",
			"-DSATURN_BUILD_SAMPLES=OFF",
			"-DSATURN_BUILD_TESTS=OFF"]
		for name in ("CMAKE_MAKE_PROGRAM", "CMAKE_BUILD_TYPE", "SATURN_HOST_TOOLS", "SATURN_TOOLCHAIN", "LIBYAUL_IP_DIR"):
			if entries.get(name):
				configure.append(f"-D{name}={entries[name]}")
		# The reference tree's Janus, built once per tree, unless these options change it (#622).
		configure += buildtree.janus_args(entries["CMAKE_CACHEFILE_DIR"], configure)

		r = subprocess.run(configure, capture_output=True, text=True)
		if r.returncode:
			print(buildlog.command_failure(configure, r))
			return 1

		for disc in (DISC, CONTROL):
			cmd = [cmake, "--build", str(out), "--target", f"{disc}_disc"]
			r = subprocess.run(cmd, capture_output=True, text=True)
			if r.returncode:
				print(buildlog.command_failure(cmd, r))
				return 1

		failed = 0

		# Disc
		text, reason = run_disc(run, out, base, DISC)
		if text is None:
			print(f"FAIL {DISC}: {reason}")
			failed += 1
		else:
			enabled = parse_enabled(text)
			intervals = parse_intervals(text)
			if enabled is None:
				print(f"FAIL {DISC}: no enabled line\n{text.splitlines()[0] if text.splitlines() else ''}")
				failed += 1
			elif enabled != "010":
				print(f"FAIL {DISC}: enabled {enabled!r}, not '010' (cpu_jobs_perf_enabled: off after cpu_jobs_init, "
					"on after cpu_jobs_perf_set(true), off after (false))")
				failed += 1
			else:
				print(f"ok   {DISC}: enabled {enabled!r}, cpu_jobs_perf_enabled: off after cpu_jobs_init, on after "
					"cpu_jobs_perf_set(true), off after (false)")

			if intervals is None:
				print(f"FAIL {DISC}: no intervals line\n{text.splitlines()[0] if text.splitlines() else ''}")
				failed += 1
			else:
				a, b = intervals
				if a > 4 * WRAP:
					print(f"ok   {DISC}: interval A is over 4 wraps ({a} ticks)")
				else:
					print(f"FAIL {DISC}: interval A is not over 4 wraps ({a} ticks)")
					failed += 1

				if abs(b - a) <= TOLERANCE:
					print(f"ok   {DISC}: interval across cpu_jobs_perf_set(true): B {b} ticks, the same as A ({a}) to "
						f"+-{TOLERANCE}")
				else:
					print(f"FAIL {DISC}: interval across cpu_jobs_perf_set(true): B {b}, A {a}, difference {abs(b - a)} "
						f"over {TOLERANCE}")
					failed += 1

		# Control
		text, reason = run_disc(run, out, base, CONTROL)
		if text is None:
			print(f"FAIL {CONTROL}: {reason}")
			failed += 1
		else:
			intervals = parse_intervals(text)
			if intervals is None:
				print(f"FAIL {CONTROL}: no intervals line\n{text.splitlines()[0] if text.splitlines() else ''}")
				failed += 1
			else:
				a, b = intervals
				d = (a - b) % 2 ** 32
				if abs(b - a) <= TOLERANCE:
					print(f"FAIL {CONTROL}: the test can't tell cpu_perf_init from cpu_jobs_perf_set (A {a}, B {b})")
					failed += 1
				elif d >= WRAP // 2 and d <= 2 ** 32 - WRAP // 2:
					wraps = round(d / WRAP)
					print(f"ok   {CONTROL}: B {b} is A {a} minus about {wraps} wraps (as it must)")
				else:
					print(f"FAIL {CONTROL}: d={d} is not at least {WRAP // 2} away from 0 and 2 ** 32")
					failed += 1

		if failed:
			print(f"FAIL {failed} checks")
			return 1
		print("ok")
		return 0
	finally:
		if not keep:
			shutil.rmtree(base, ignore_errors=True)


if __name__ == "__main__":
	sys.exit(main())
