#!/usr/bin/env python3
"""
Name:         cjson.py
Description:  The C library test (#48, step 5) on the native emulator: runs cJSON's own Unity suite, one disc per
              test program, with --sci-out, and checks each Unity report: every test passes but the one
              docs/decisions.md expects to fail, and the control fails as the same control fails on the host.
              parse_examples and json_patch_tests read their inputs from the disc with fopen, and a second control
              changes one of them there (#195).
Version:      0.4.0
Created:      24-11-2026
Modified:     21-12-2026 (0.4.0: the runs stop on Unity's summary and its verdict in a row, json_patch_tests' too,
              cheviman/saturn-chevoz#257),
              16-12-2026 (0.3.1: frames counted from power on with the console drive's boot, #832),
              09-12-2026 (0.3.0: the runs stop on the program's last line, --sci-until, #621; the tree's Janus, #622)
Author:       Sebastian Toyos

Why it is built this way (issue #48, step 5): the judge is cJSON's suite itself, never the emulator. The expected
report is built from each test's source: Unity prints a passing test as the line of its RUN_TEST, so the RUN_TEST
lines give every test, in order, with its line. What isn't a PASS comes from the Linux host, where cJSON's own
CMake build passes every test: the one TEST_IGNORE line, and the control's failures. The one test that fails on
Janus, print_number's %1.17g, is picolibc's design (docs/decisions.md) and is expected as it prints. The control
wraps strtod to give back one more than it read, so parse_number's value checks must fail as they do on the host.
Some tests print lines of their own between Unity's, which Unity doesn't judge, so only Unity's lines are compared.
The first draft of this script was the local worker's, reviewed.

The discs are either built from sdk/tests/cjson (the reference build of the sdk gives the toolchain and the
settings, as stdio.py does) or taken from --discs. The emulator is the native one (chevoz_headless),
as --sci-out is its option; htmlsaturn has no such option and stays as it is.

    py sdk/tests/cjson.py [reference] [--discs DIR] [--emulator native|htmlsaturn|PATH]
        [--config INI] [--bios us|eur|jp|PATH] [--bios-dir DIR] [--keep <folder>] [--jobs N]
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

# The programs start near frame 855; parse_hex4 runs through all 65,536 values before it prints, so its first line
# leaves at frame 1445 and its last at 1464 (the others are done by frame 961) (ODE). json_patch_tests prints
# about 12 KB of its own lines besides Unity's, at 9600 bit/s about 12 s, 750 frames (#195): FRAMES_LONG for it.
# With the bus's waits the SH-2 runs at the console's speed (#117), and parse_hex4's lines leave at frames 1870 to 1893
# (the rest by 1043, json_patch_tests by 1530) (ODE): FRAMES_LONG for it too, with the same margin of some 500 frames.
FRAMES = 1980
FRAMES_LONG = {"cjson_json_patch_tests": 3180, "cjson_parse_hex4": 2580}
# A disc's run stops at the end of the frame of its last line, Unity's verdict (OK, or FAIL where failures are
# expected), the frames above only caps (#621): every test returns UNITY_END(), and nothing comes after it. The wait
# is Unity's summary line and then the verdict, in a row (cheviman/saturn-chevoz#257): json_patch_tests prints OK for each
# of its cases too (json_patch_tests.c), and the verdict alone would stop it at its first.

TESTS_DIR = Path(__file__).resolve().parent / "cjson" / "cJSON" / "tests"

DISCS = [
	("cjson_parse_examples", "parse_examples"),
	("cjson_parse_number", "parse_number"),
	("cjson_parse_hex4", "parse_hex4"),
	("cjson_parse_string", "parse_string"),
	("cjson_parse_array", "parse_array"),
	("cjson_parse_object", "parse_object"),
	("cjson_parse_value", "parse_value"),
	("cjson_print_string", "print_string"),
	("cjson_print_number", "print_number"),
	("cjson_print_array", "print_array"),
	("cjson_print_object", "print_object"),
	("cjson_print_value", "print_value"),
	("cjson_misc_tests", "misc_tests"),
	("cjson_parse_with_opts", "parse_with_opts"),
	("cjson_compare_tests", "compare_tests"),
	("cjson_cjson_add", "cjson_add"),
	("cjson_readme_examples", "readme_examples"),
	("cjson_minify_tests", "minify_tests"),
	("cjson_json_patch_tests", "json_patch_tests"),
	("cjson_old_utils_tests", "old_utils_tests"),
	("cjson_misc_utils_tests", "misc_utils_tests"),
	("cjson_control", "parse_number"),
	("cjson_files_control", "parse_examples"),
]

CONTROL_DISC = "cjson_control"
# The files' control (#195): parse_examples with inputs/test9.expected's byte 6 made '2' (CMakeLists.txt); the line is
# what cJSON's own build of parse_examples printed on the Linux host with that same file (26-11-2026).
FILES_CONTROL_DISC = "cjson_files_control"
FILES_CONTROL = {
	"file_test9_should_be_parsed_and_printed": "parse_examples.c:84:file_test9_should_be_parsed_and_printed:FAIL: Expected '[[0, -2, 0], [1, 0, 0], [0, 0, 1]]' Was '[[0, -1, 0], [1, 0, 0], [0, 0, 1]]'",
}

# The line cJSON's TEST_IGNORE prints on the host: Unity gives the line of the TEST_IGNORE, not of the RUN_TEST.
IGNORED = {"print_number_should_print_non_number": "print_number.c:105:print_number_should_print_non_number:IGNORE"}
# The test that fails on Janus, by decision (docs/decisions.md, #48 step 5): it expects glibc's exact digits for
# %1.17g of pi, and picolibc prints the shortest digits that read back as the same double.
KNOWN = {
	"print_number": {"print_number_should_print_positive_reals": "print_number.c:62:print_number_should_print_positive_reals:FAIL: Expected '3.1415926535897931' Was '3.141592653589793'. Printed number is not as expected."},
}
# CONTROL is what the same control (control_strtod.c, --wrap=strtod) printed on the Linux host with cJSON's own flags.
CONTROL = {
	"parse_number_should_parse_zero": "parse_number.c:55:parse_number_should_parse_zero:FAIL: Expected 0 Was 1",
	"parse_number_should_parse_negative_integers": "parse_number.c:55:parse_number_should_parse_negative_integers:FAIL: Expected -1 Was 0",
	"parse_number_should_parse_positive_integers": "parse_number.c:55:parse_number_should_parse_positive_integers:FAIL: Expected 1 Was 2",
	"parse_number_should_parse_positive_reals": "parse_number.c:55:parse_number_should_parse_positive_reals:FAIL: Expected 0 Was 1",
	"parse_number_should_parse_negative_reals": "parse_number.c:56:parse_number_should_parse_negative_reals:FAIL: Expected -0.001 Was 0.999",
}
# Each control disc's failures.
CONTROLS = {CONTROL_DISC: CONTROL, FILES_CONTROL_DISC: FILES_CONTROL}


def expected_text(test, failures):
	"""The expected Unity report for a test: the RUN_TEST lines in order, with the failures and ignored lines, and the
	summary. Returns (text, total)."""
	src = TESTS_DIR / f"{test}.c"
	if not src.is_file():
		raise ValueError(f"{src} not found")

	lines = src.read_text(encoding="utf-8").splitlines()
	out = []
	total = 0
	nfail = 0
	nignored = 0

	for n, line in enumerate(lines, 1):
		m = re.match(r"^\s*RUN_TEST\((\w+)\);", line)
		if not m:
			continue
		name = m.group(1)
		total += 1
		if name in IGNORED:
			out.append(IGNORED[name])
			nignored += 1
		elif name in failures:
			out.append(failures[name])
			nfail += 1
		else:
			out.append(f"{test}.c:{n}:{name}:PASS")

	out.append("")
	out.append("-----------------------")
	out.append(f"{total} Tests {nfail} Failures {nignored} Ignored ")
	out.append("OK" if nfail == 0 else "FAIL")

	text = "\n".join(out) + "\n"
	return text, total


def normalize(text):
	"""Unity prints each test line with the path the compiler was given for the test's source, so each line has
	everything up to its last slash or backslash before name.c:N: taken off."""
	lines = text.split("\n")
	return "\n".join(re.sub(r"^.*[/\\](?=\w+\.c:\d+:)", "", line) for line in lines)


def unity_lines(text):
	"""Reduce the normalized master text to Unity's own lines: the lines matching ^\\w+\\.c:\\d+:\\w+:(PASS|FAIL|IGNORE),
	in order, and then, from the last line that is exactly "-----------------------", that line, the line before it
	(the empty one) and every line after it to the end. If there is no such line, only the matching lines."""
	lines = text.split("\n")
	unity = [l for l in lines if re.match(r"^\w+\.c:\d+:\w+:(PASS|FAIL|IGNORE)", l)]

	last_sep_idx = None
	for i in range(len(lines) - 1, -1, -1):
		if lines[i] == "-----------------------":
			last_sep_idx = i
			break

	if last_sep_idx is not None:
		# Unity's summary: the empty line, the separator, the counts and OK or FAIL, and the text's last "\n".
		unity.extend(lines[max(last_sep_idx - 1, 0):])
	return "\n".join(unity)


def run_disc(run, disc, cue, base):
	"""Run a disc with --sci-out and compare the master's text with the expected one. Returns (failed, report)."""
	out_file = base / f"{disc}-sci-out.txt"
	cmd = [str(run.path), str(cue), str(FRAMES_LONG.get(disc, FRAMES)), run.bios, "--sci-out", str(out_file)]
	try:
		test = dict(DISCS).get(disc)
		summary, verdict = [line for line in expected_text(test, CONTROLS.get(disc, KNOWN.get(test, {})))[0].split("\n") if line][-2:]
		cmd += sci_project.until_args(run, (summary, verdict))
	except ValueError:
		pass  # no test source: the run goes to its frames, and the check below says why it fails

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
		proc.wait(timeout=600)
	except subprocess.TimeoutExpired:
		proc.kill()
		proc.wait()
		t.join()
		return True, f"FAIL {disc}: timeout"
	t.join()

	if proc.returncode != 0:
		return True, f"FAIL {disc}: exit {proc.returncode}\n{bytes(stderr_tail).decode('latin-1')[-2000:]}"

	if not out_file.is_file():
		return True, f"FAIL {disc}: {out_file} was not written"

	try:
		lines = parse_sci_out(out_file)
	except ValueError as e:
		return True, f"FAIL {disc}: {e}"

	slave_lines = [(f, c, b) for (f, c_cpu, c, b) in lines if c_cpu == "slave"]
	if slave_lines:
		return True, f"FAIL {disc}: the slave wrote {len(slave_lines)} bytes"

	master_lines = [(f, c, b) for (f, c_cpu, c, b) in lines if c_cpu == "master"]
	if not master_lines:
		return True, f"FAIL {disc}: no master lines"

	got = bytes(b for (_, _, b) in master_lines).decode("latin-1")
	got = normalize(got)
	got_unity = unity_lines(got)

	test = dict(DISCS).get(disc)
	failures = CONTROLS.get(disc, KNOWN.get(test, {}))
	# expected_text() is Unity's lines alone, so unity_lines() gives it back as it is.
	exp_unity, _ = expected_text(test, failures)

	if got_unity != exp_unity:
		report = [f"FAIL {disc}"]
		exp_lines = exp_unity.split("\n")
		got_lines = got_unity.split("\n")
		for n in range(max(len(exp_lines), len(got_lines))):
			e = exp_lines[n] if n < len(exp_lines) else None
			g = got_lines[n] if n < len(got_lines) else None
			if e != g:
				report.append(f"  line {n + 1}: expected {e!r}, got {g!r}")
		return True, "\n".join(report)

	summary = [l for l in exp_unity.split("\n") if " Tests " in l][0].strip()
	k = len(got.split("\n")) - len(got_unity.split("\n"))
	if k > 0:
		return False, f"ok {disc}: {summary} ({k} lines printed by the tests)"
	else:
		return False, f"ok {disc}: {summary}"


def main():
	parser = argparse.ArgumentParser(description="The C library test (#48, step 5) on the native emulator.")
	parser.add_argument("reference", nargs="?", help="the reference build of the sdk (its CMakeCache.txt)")
	parser.add_argument("--discs", metavar="DIR", help="take the cue files from DIR and build nothing")
	parser.add_argument("--keep", metavar="FOLDER", help="run in this folder and keep it")
	parser.add_argument("--jobs", type=int, default=4, help="the number of discs to run in parallel")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()

	if not args.reference and not args.discs:
		parser.print_usage(sys.stderr)
		print("cjson.py: error: one of reference or --discs is required", file=sys.stderr)
		return 2

	keep = Path(args.keep).resolve() if args.keep else None
	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(f"cjson.py: {e}")
		return 2
	print(f"emulator: {run}")

	if run.kind != "native":
		print("cjson.py: --sci-out is the native emulator's (chevoz_headless, #149); htmlsaturn stays as it is", file=sys.stderr)
		return 2

	base = keep if keep else Path(tempfile.mkdtemp(prefix="janus-cjson-"))
	base.mkdir(parents=True, exist_ok=True)
	try:
		discs = {}
		if args.discs:
			dirs = Path(args.discs).resolve()
			for disc, _ in DISCS:
				p = dirs / f"{disc}.cue"
				if not p.is_file():
					print(f"FAIL: {p} not found")
					return 1
				discs[disc] = p
		else:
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
			project = Path(__file__).resolve().parent / "cjson"

			cmake = os.environ.get("CMAKE") or entries.get("CMAKE_COMMAND") or "cmake"

			configure = [cmake, "-S", str(project), "-B", str(base / "build"),
				"-G", entries["CMAKE_GENERATOR"],
				"--toolchain", entries["CMAKE_TOOLCHAIN_FILE"],
				f"-DSATURN_SDK={sdk.as_posix()}",
				"-DSATURN_BUILD_SAMPLES=OFF", "-DSATURN_BUILD_TESTS=OFF"]
			for name in ("CMAKE_MAKE_PROGRAM", "CMAKE_BUILD_TYPE", "SATURN_HOST_TOOLS", "SATURN_TOOLCHAIN", "LIBYAUL_IP_DIR"):
				if entries.get(name):
					configure.append(f"-D{name}={entries[name]}")
			# The reference tree's Janus, built once per tree, unless these options change it (#622).
			configure += buildtree.janus_args(entries["CMAKE_CACHEFILE_DIR"], configure)

			for cmd in (configure, [cmake, "--build", str(base / "build")]):
				r = subprocess.run(cmd, capture_output=True, text=True)
				if r.returncode:
					print(buildlog.command_failure(cmd, r))
					return 1

			for disc, _ in DISCS:
				p = base / "build" / f"{disc}.cue"
				if not p.is_file():
					print(f"FAIL: {p} was not built")
					return 1
				discs[disc] = p

		results = {}
		with ThreadPoolExecutor(max_workers=args.jobs) as pool:
			futures = {pool.submit(run_disc, run, disc, cue, base): disc for disc, cue in discs.items()}
			for fut in futures:
				disc = futures[fut]
				results[disc] = fut.result()

		failed = False
		n_programs = 0
		n_tests = 0
		for disc, _ in DISCS:
			f, report = results[disc]
			print(report)
			if f:
				failed = True
			elif disc not in CONTROLS:
				test = dict(DISCS)[disc]
				_, t = expected_text(test, KNOWN.get(test, {}))
				n_programs += 1
				n_tests += t

		if failed:
			return 1
		print(f"cjson: cJSON v1.7.19's Unity suite runs on Janus as expected, {n_programs} programs, {n_tests} tests, and the two controls fail as on the host")
		return 0
	finally:
		if not keep:
			shutil.rmtree(base, ignore_errors=True)


if __name__ == "__main__":
	sys.exit(main())
