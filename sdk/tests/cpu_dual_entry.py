"""
Name:         cpu_dual_entry.py
Description:  The slave's entry set just before each notification (#391), on the native emulator: builds
              sdk/tests/cpu_dual_entry from a reference build of the sdk (Release, LTO, as the SDK builds a
              program), runs its disc and its control with --sci-out, and checks that the disc's four rounds each
              ran their own entry ("rounds ABAB") and that the control's did not.
Version:      0.2.1
Created:      01-12-2026
Modified:     16-12-2026 (0.2.1: frames counted from power on with the console drive's boot, #832),
              09-12-2026 (0.2.0: the runs stop on the program's last line, --sci-until, #621; the tree's Janus, #622)
Author:       Sebastian Toyos

The reference is external: the entries main.c sets, A, B, A, B, which the slave must run in that order. The
control links cpu_dual.c as it was before #391, whose entry isn't volatile; GCC moved its write past the
notification in perf_meter's test (times.c, 30-11-2026), so a round of the control either runs the entry the
slave had or none ('-'). If the control prints "rounds ABAB" too, the test can't tell the two apart, and fails.

    py sdk/tests/cpu_dual_entry.py reference [--keep FOLDER] [emulator options]
"""

import argparse
import os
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

# SDK discs reach their program around frame 855; the four rounds take well under a second, and a
# round of the control that waits in vain gives up after TEST_WAIT_POLLS (main.c), over a second each.
FRAMES = 1680
# The program's last line on the SCI, its main's printf("done\n") before it loops: the runs stop at the end of
# the frame it went out in, FRAMES only the cap (#621).
LAST_LINE = "done"

# main.c's entries, in the order its rounds set them.
EXPECTED = "rounds ABAB"

DISC = "cpu_dual_entry"
CONTROL = "cpu_dual_entry_control"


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


def rounds_line(text):
	for line in text.splitlines():
		if line.startswith("rounds "):
			return line
	return None


def main():
	parser = argparse.ArgumentParser(description="The slave's entry set just before each notification (#391).")
	parser.add_argument("reference", help="the reference build of the sdk (its CMakeCache.txt)")
	parser.add_argument("--keep", metavar="FOLDER", help="run in this folder and keep it")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()

	keep = Path(args.keep).resolve() if args.keep else None
	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(f"cpu_dual_entry.py: {e}")
		return 2
	print(f"emulator: {run}")

	if run.kind != "native":
		print("cpu_dual_entry.py: --sci-out is the native emulator's (chevoz_headless, #149); htmlsaturn stays as "
			"it is", file=sys.stderr)
		return 2

	base = keep if keep else Path(tempfile.mkdtemp(prefix="janus-cpu_dual_entry-"))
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
		project = Path(__file__).resolve().parent / "cpu_dual_entry"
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
		text, reason = run_disc(run, out, base, DISC)
		if text is None:
			print(f"FAIL {DISC}: {reason}")
			failed += 1
		elif rounds_line(text) != EXPECTED:
			print(f"FAIL {DISC}: {rounds_line(text)!r}, not {EXPECTED!r}")
			failed += 1
		else:
			print(f"ok   {DISC}: {EXPECTED!r}, each round ran the entry set just before its notification")

		# The control may hang in a round, give up on it or run another entry: any of them but EXPECTED is the old
		# code's failure. One that doesn't reach its end at all is one too.
		text, reason = run_disc(run, out, base, CONTROL)
		if text is None:
			print(f"ok   control {CONTROL}: {(reason.splitlines() or ['no text'])[0]} (as it must)")
		elif rounds_line(text) == EXPECTED:
			print(f"FAIL control {CONTROL}: {EXPECTED!r} too: the test can't tell the old cpu_dual.c from the new one")
			failed += 1
		else:
			print(f"ok   control {CONTROL}: {rounds_line(text)!r}, not {EXPECTED!r} (as it must)")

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
