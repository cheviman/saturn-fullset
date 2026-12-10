#!/usr/bin/env python3
"""
Name:         build_lock.py
Description:  The build tree's lock (#612, buildtree.py): a control that rebuilds a disc with a wrong rule and a test
              that builds and reads the same disc, at once in one tree. With the lock the test reads the right disc,
              whether the two are processes or threads of one process; --control takes the lock away and must show
              the clash: the test reads the control's wrong disc.
Version:      0.1.0
Created:      09-12-2026
Modified:     09-12-2026
Author:       Sebastian Toyos

The tree is a CMake project of its own in a temporary folder, with no compiler (LANGUAGES NONE): its "disc" is a file
a custom command copies from rule.txt, so the test needs only cmake and the generator the reference build was
configured with (its CMakeCache.txt), and its result doesn't depend on how fast a compiler is.

The clash is made certain, not left to the scheduler: the control, holding the lock, builds the wrong disc and says
so with a marker file; the test starts building only after that marker. Without the lock it builds at once (the
disc is up to date with the wrong rule) and reads the wrong disc; with it, it waits until the control has put the
right rule back and built again. The control waits for the test to have read, or WINDOW_SECONDS at most: with the
lock the test can't read before the control lets go, so the control goes on after the window.

    py sdk/tests/build_lock.py <reference build> [--control] [--keep <folder>]
"""

import argparse
import os
import subprocess
import sys
import tempfile
import threading
import time
from pathlib import Path

import buildlog
import buildtree

# The rules the disc is made from: the right one and the control's wrong one.
RIGHT = "rule 1\n"
WRONG = "rule 2\n"

# How long the control holds its wrong disc waiting for the test to read it, and how long the test waits for the
# control's marker: the first must outlast a test's start and its no-op build without the lock (well under a second
# here), the second a configure-free build. Neither is a hardware value.
WINDOW_SECONDS = 5
START_SECONDS = 60

PROJECT = """cmake_minimum_required(VERSION 3.21)
project(build_lock LANGUAGES NONE)
add_custom_command(OUTPUT disc.txt
	COMMAND "${CMAKE_COMMAND}" -E copy "${CMAKE_SOURCE_DIR}/rule.txt" disc.txt
	DEPENDS "${CMAKE_SOURCE_DIR}/rule.txt")
add_custom_target(disc ALL DEPENDS disc.txt)
"""


def read_cache(cache):
	entries = {}
	for line in cache.read_text(encoding="utf-8", errors="replace").splitlines():
		if line.startswith(("#", "//")) or "=" not in line or ":" not in line.split("=", 1)[0]:
			continue
		name, value = line.split("=", 1)
		entries[name.split(":", 1)[0]] = value
	return entries


def write_rule(source, text):
	# A rule written in the same second as the disc built from the last one must still be newer than it: ninja
	# compares times, and some file systems keep them to the second.
	path = source / "rule.txt"
	path.write_text(text, newline="\n")
	now = time.time()
	os.utime(path, (now + 2, now + 2))


def build_disc(cmake, tree):
	r = subprocess.run([cmake, "--build", str(tree)], capture_output=True, text=True)
	if r.returncode:
		raise RuntimeError(buildlog.command_failure([cmake, "--build", str(tree)], r))
	return (tree / "disc.txt").read_text()


def wait_for(path, seconds):
	end = time.monotonic() + seconds
	while not path.exists():
		if time.monotonic() > end:
			return False
		time.sleep(0.05)
	return True


def role_control(cmake, source, tree, marks, enabled):
	"""A control: under the lock, the disc built with the wrong rule, then the right rule back and built again."""
	with buildtree.lock(tree, enabled):
		write_rule(source, WRONG)
		got = build_disc(cmake, tree)
		(marks / "wrong_built").touch()
		wait_for(marks / "test_read", WINDOW_SECONDS)
		write_rule(source, RIGHT)
		build_disc(cmake, tree)
	return got


def role_test(cmake, tree, marks, enabled):
	"""A test: once the control has its wrong disc, it builds the disc and reads it, under the lock."""
	if not wait_for(marks / "wrong_built", START_SECONDS):
		raise RuntimeError("the control never built its wrong disc")
	with buildtree.lock(tree, enabled):
		got = build_disc(cmake, tree)
	(marks / "test_read").touch()
	return got


def configure(cmake, entries, base, name):
	source = base / (name + "-src")
	tree = base / (name + "-build")
	source.mkdir(parents=True)
	(source / "CMakeLists.txt").write_text(PROJECT, newline="\n")
	write_rule(source, RIGHT)
	cmd = [cmake, "-S", str(source), "-B", str(tree), "-G", entries["CMAKE_GENERATOR"]]
	if entries.get("CMAKE_MAKE_PROGRAM"):
		cmd.append("-DCMAKE_MAKE_PROGRAM=" + entries["CMAKE_MAKE_PROGRAM"])
	r = subprocess.run(cmd, capture_output=True, text=True)
	if r.returncode:
		raise RuntimeError(buildlog.command_failure(cmd, r))
	return source, tree


def pair_processes(args, cmake, source, tree, marks, enabled):
	"""The control and the test as two processes of this script, started at once."""
	common = [sys.executable, os.path.abspath(__file__), "--cmake", cmake, "--source", str(source),
		"--tree", str(tree), "--marks", str(marks)] + ([] if enabled else ["--no-lock"])
	procs = [subprocess.Popen(common + ["--role", role], stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True)
		for role in ("control", "test")]
	outs = [p.communicate() for p in procs]
	for p, (out, err) in zip(procs, outs):
		if p.returncode:
			raise RuntimeError("a role exited %d: %s%s" % (p.returncode, out, err))
	return outs[0][0], outs[1][0]


def pair_threads(args, cmake, source, tree, marks, enabled):
	"""The control and the test as two threads of this process, started at once."""
	got = {}
	errors = []

	def run(name, work):
		try:
			got[name] = work()
		except Exception as e:
			errors.append(e)

	threads = [threading.Thread(target=run, args=("control", lambda: role_control(cmake, source, tree, marks, enabled))),
		threading.Thread(target=run, args=("test", lambda: role_test(cmake, tree, marks, enabled)))]
	for t in threads:
		t.start()
	for t in threads:
		t.join()
	if errors:
		raise errors[0]
	return got["control"], got["test"]


def main():
	parser = argparse.ArgumentParser(description="The build tree's lock (#612).")
	parser.add_argument("reference", nargs="?", help="the reference build of the sdk (its cmake and generator)")
	parser.add_argument("--control", action="store_true", help="without the lock: the clash must show")
	parser.add_argument("--keep", metavar="FOLDER", help="work in this folder and keep it")
	# A role's own arguments, when this script runs as the control or the test of a pair.
	parser.add_argument("--role", choices=("control", "test"), help=argparse.SUPPRESS)
	parser.add_argument("--cmake", help=argparse.SUPPRESS)
	parser.add_argument("--source", help=argparse.SUPPRESS)
	parser.add_argument("--tree", help=argparse.SUPPRESS)
	parser.add_argument("--marks", help=argparse.SUPPRESS)
	parser.add_argument("--no-lock", action="store_true", help=argparse.SUPPRESS)
	args = parser.parse_args()

	if args.role:
		tree, marks = Path(args.tree), Path(args.marks)
		if args.role == "control":
			print(role_control(args.cmake, Path(args.source), tree, marks, not args.no_lock), end="")
		else:
			print(role_test(args.cmake, tree, marks, not args.no_lock), end="")
		return 0

	if not args.reference:
		parser.error("the reference build is required")
	cache = Path(args.reference).resolve() / "CMakeCache.txt"
	if not cache.is_file():
		print(f"not found: {cache}")
		return 1
	entries = read_cache(cache)
	cmake = os.environ.get("CMAKE") or entries.get("CMAKE_COMMAND") or "cmake"
	enabled = not args.control

	keep = Path(args.keep).resolve() if args.keep else None
	base = keep if keep else Path(tempfile.mkdtemp(prefix="janus-build_lock-"))
	base.mkdir(parents=True, exist_ok=True)
	failed = clashes = 0
	try:
		for name, pair in (("processes", pair_processes), ("threads", pair_threads)):
			source, tree = configure(cmake, entries, base, name)
			alone = build_disc(cmake, tree)
			marks = base / (name + "-marks")
			marks.mkdir()
			control_read, test_read = pair(args, cmake, source, tree, marks, enabled)
			after = build_disc(cmake, tree)
			lock_file = tree / buildtree.LOCK_NAME
			if control_read != WRONG or alone != RIGHT or after != RIGHT:
				print(f"FAIL {name}: the control built {control_read!r}, alone the disc is {alone!r} and after the "
					f"pair {after!r}: the pair didn't run as it must ({WRONG!r}, {RIGHT!r}, {RIGHT!r})")
				failed += 1
			elif enabled and test_read == RIGHT and lock_file.is_file():
				print(f"ok   {name}: the test read the disc it reads alone ({RIGHT.strip()}), the control's wrong one "
					f"({WRONG.strip()}) never reached it; the lock file is the tree's own ({lock_file.name})")
			elif enabled:
				print(f"FAIL {name}: with the lock the test read {test_read!r}, not {RIGHT!r}"
					+ ("" if lock_file.is_file() else f", and {lock_file} was never made"))
				failed += 1
			elif test_read == WRONG:
				print(f"ok   {name}, the control: without the lock the test read the control's wrong disc "
					f"({WRONG.strip()}), not the one it reads alone ({RIGHT.strip()}): the clash the lock prevents")
				clashes += 1
			else:
				print(f"FAIL {name}, the control: without the lock the test read {test_read!r}: the clash didn't show")
				failed += 1
	except RuntimeError as e:
		print(f"FAIL: {e}")
		return 1
	finally:
		if not keep:
			import shutil
			shutil.rmtree(base, ignore_errors=True)
	if failed:
		return 1
	if args.control:
		print("build_lock: the control caught the clash, in processes and in threads")
	else:
		print("build_lock: one build at a time in a tree: the test read what it reads alone, in processes and in threads")
	return 0


if __name__ == "__main__":
	sys.exit(main())
