#!/usr/bin/env python3
"""
Name:         shared_janus.py
Description:  The tree's Janus (#622): a test project built with a Janus of its own, as the checks built theirs before,
              and with the reference tree's (buildtree.janus_args, sdk/CMakeLists.txt's SATURN_JANUS_TREE). Every
              A.BIN must be the same byte for byte, and each way's configure and build are timed. The control changes
              a Janus source after the tree's build: the check must build it again or fail, never link the stale one.
Version:      0.2.0
Created:      09-12-2026
Modified:     24-12-2026 (0.2.0: --option, a Janus with other options than the tree's, #675),
              09-12-2026
Author:       Sebastian Toyos

Why it is built this way (issue #622): the reference is the build each check made before, its own Janus from the same
sources, so a program linked against the tree's Janus must be that program, byte for byte, not one that only runs
the same. The times are what chose a Janus built once per tree over a compiler cache: a cache can at best take the
compiler's work out of a project's own Janus build, while the configure of Janus's targets, its archives and its
stage stay; with the tree's Janus the project has none of them, and what it costs instead is the tree's janus_stage
build when nothing changed, timed here too.

The control appends an #error line to CONTROL_SOURCE, a source of libjanus.a, and asks for the tree's Janus again in
a new process, as a check does: its build must fail on that line, and with it the check. The source's bytes are put
back after, and the tree's Janus built again from them. It changes the tree's sources: run it alone, with no other
check on that tree. A control stopped halfway leaves the line in the source: the next run finds CONTROL_MARK there
and stops, saying which file to put back.

--option NAME=VALUE, any number of them, does either with a Janus of other options than the tree's, which the tree
builds once for each set of them (#675): CMAKE_BUILD_TYPE=Debug, or LIBJANUS_DEBUG_RELEASE=0. The tree's time is then
the first build's the first time, and what it costs when nothing changed after that.

    py sdk/tests/shared_janus.py <reference build> [--project NAME] [--option NAME=VALUE]... [--keep <folder>]
        [--control]
"""

import argparse
import hashlib
import os
import shutil
import subprocess
import sys
import tempfile
import time
from pathlib import Path

import buildtree
import sci_project

# The project built both ways: sdk/tests/sci, the SCI test's (#149), a disc and its control.
PROJECT = "sci"

# The source the control breaks, a file of libjanus.a (libjanus/build-files.mk's LIB_SRCS), and the line it appends.
CONTROL_SOURCE = Path("janus") / "libjanus" / "gamemath" / "color" / "color.c"
CONTROL_MARK = "#error shared_janus.py's control (#622): put this file back as git has it"


def abins(folder):
	"""Every A.BIN under folder, by its path below it, with its SHA-256."""
	return {p.relative_to(folder).as_posix(): hashlib.sha256(p.read_bytes()).hexdigest()
		for p in sorted(folder.rglob("A.BIN"))}


def build_once(entries, project, base, shared, options):
	"""Configures and builds the project in base/build, with the tree's Janus or its own; (configure s, build s)."""
	cmake = os.environ.get("CMAKE") or entries.get("CMAKE_COMMAND") or "cmake"
	sdk = Path(entries["CMAKE_HOME_DIRECTORY"])
	start = time.monotonic()
	janus = buildtree.janus_args(entries["CMAKE_CACHEFILE_DIR"], options) if shared else []
	janus_s = time.monotonic() - start
	configure = [cmake, "-S", str(project), "-B", str(base / "build"), "-G", entries["CMAKE_GENERATOR"],
		"--toolchain", entries["CMAKE_TOOLCHAIN_FILE"], f"-DSATURN_SDK={sdk.as_posix()}",
		"-DSATURN_BUILD_SAMPLES=OFF", "-DSATURN_BUILD_TESTS=OFF", *janus]
	for name in ("CMAKE_MAKE_PROGRAM", "CMAKE_BUILD_TYPE", "SATURN_HOST_TOOLS", "SATURN_TOOLCHAIN", "LIBYAUL_IP_DIR"):
		if entries.get(name):
			configure.append(f"-D{name}={entries[name]}")
	configure += options
	times = []
	for cmd in (configure, [cmake, "--build", str(base / "build")]):
		start = time.monotonic()
		r = subprocess.run(cmd, capture_output=True, text=True)
		times.append(time.monotonic() - start)
		if r.returncode:
			raise sci_project.ProjectError(f"FAIL: {' '.join(cmd)}: exit {r.returncode}\n{(r.stdout + r.stderr)[-3000:]}")
	return janus_s, times[0], times[1]


def control(entries, options):
	"""The control: a Janus source changed after the tree's build. Returns 0 when the check failed as it must."""
	source = Path(entries["CMAKE_HOME_DIRECTORY"]) / CONTROL_SOURCE
	original = source.read_bytes()
	tree = Path(entries["CMAKE_CACHEFILE_DIR"])
	child = [sys.executable, "-c", "import sys, buildtree\n"
		"try:\n\tprint(buildtree.janus_args(sys.argv[1], sys.argv[2:]))\nexcept buildtree.JanusError as e:\n"
		"\tprint('JanusError: ' + str(e).splitlines()[0]); sys.exit(3)\n", str(tree), *options]
	here = str(Path(__file__).resolve().parent)
	# The check is a new process, as a check is, calling janus_args as the moved checks do. This process holds no
	# lock meanwhile: the child must take the tree's lock itself.
	try:
		source.write_bytes(original + b"\n" + CONTROL_MARK.encode() + b"\n")
		r = subprocess.run(child, capture_output=True, text=True, cwd=here)
		print(f"control: the tree's Janus with {CONTROL_SOURCE.as_posix()} broken: exit {r.returncode}, "
			f"{(r.stdout + r.stderr).strip().splitlines()[-1] if (r.stdout + r.stderr).strip() else 'nothing printed'}")
		caught = r.returncode == 3 and "JanusError" in r.stdout
	finally:
		source.write_bytes(original)
	# The tree's Janus from the sources as they are again, in a new process too (this one's janus_args remembers).
	r = subprocess.run(child, capture_output=True, text=True, cwd=here)
	if r.returncode:
		print(f"FAIL: the tree's Janus doesn't build again after the control: {(r.stdout + r.stderr)[-2000:]}")
		return 1
	print(f"control: the tree's Janus builds again with {CONTROL_SOURCE.as_posix()} put back as it was")
	print("control: " +("the check failed on the changed source, as it must" if caught else
		"FAIL: the check took the tree's Janus with a source changed after its build"))
	return 0 if caught else 1


def main():
	parser = argparse.ArgumentParser(description="The tree's Janus (#622).")
	parser.add_argument("reference", help="the reference build of the sdk (its CMakeCache.txt)")
	parser.add_argument("--project", default=PROJECT, help=f"the sdk/tests project to build (default {PROJECT})")
	parser.add_argument("--option", metavar="NAME=VALUE", action="append", default=[], help="a configure option of the "
		"project that changes Janus, for both ways (#675)")
	parser.add_argument("--keep", metavar="FOLDER", help="build in this folder and keep it")
	parser.add_argument("--control", action="store_true", help="change a Janus source after the tree's build")
	args = parser.parse_args()
	try:
		_sdk, entries = sci_project.sdk_folder(args.reference)
	except sci_project.ProjectError as e:
		print(e)
		return 1
	source = Path(entries["CMAKE_HOME_DIRECTORY"]) / CONTROL_SOURCE
	if CONTROL_MARK.encode() in source.read_bytes():
		print(f"FAIL: {source} still holds a stopped control's line: put it back (git checkout -- {source})")
		return 1
	if os.environ.get(buildtree.JANUS_ENV, "").lower() == buildtree.JANUS_OFF:
		print(f"shared_janus.py: {buildtree.JANUS_ENV}={buildtree.JANUS_OFF} gives every check its own Janus: unset it")
		return 2
	options = [f"-D{option}" for option in args.option]
	if args.control:
		return control(entries, options)

	project = Path(entries["CMAKE_HOME_DIRECTORY"]) / "tests" / args.project
	keep = Path(args.keep).resolve() if args.keep else None
	base = keep if keep else Path(tempfile.mkdtemp(prefix="janus-shared-"))
	base.mkdir(parents=True, exist_ok=True)
	try:
		got = {}
		for way, shared in (("own", False), ("tree", True)):
			folder = base / way
			shutil.rmtree(folder, ignore_errors=True)
			janus_s, configure_s, build_s = build_once(entries, project, folder, shared, options)
			got[way] = abins(folder / "build")
			print(f"time: {way} Janus: the tree's janus_stage {janus_s:.1f} s, configure {configure_s:.1f} s, "
				f"build {build_s:.1f} s")
		for name, digest in got["own"].items():
			print(f"{name}: {digest}")
		same = got["own"] == got["tree"] and len(got["own"]) > 0
		if not same:
			for name in sorted(set(got["own"]) | set(got["tree"])):
				if got["own"].get(name) != got["tree"].get(name):
					print(f"FAIL: {name}: its own Janus {got['own'].get(name)}, the tree's {got['tree'].get(name)}")
			if not got["own"]:
				print("FAIL: no A.BIN built")
			return 1
		print(f"shared_janus.py: {len(got['own'])} A.BIN the same with the tree's Janus")
		return 0
	except sci_project.ProjectError as e:
		print(e)
		return 1
	finally:
		if not keep:
			shutil.rmtree(base, ignore_errors=True)


if __name__ == "__main__":
	sys.exit(main())
