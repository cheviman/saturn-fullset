#!/usr/bin/env python3
"""
Name:         new_project.py
Description:  A project made by an installed Janus's janus new, outside the repository, builds with its
              presets alone, and its A.BIN is byte for byte the hello sample's built in the repository;
              then janus add tga, and it still builds. The project holds the template's agent skill (#52).
Version:      0.2.1
Created:      18-11-2026
Modified:     27-12-2026 (0.2.1: the template links layer2d, #1095), 17-12-2026 (0.2.0: the project's agent skill, #52), 26-11-2026
Author:       Sebastian Toyos

Why the reference is the repository's hello: the template's program is hello's main.c, so the two builds
differ only in where Janus comes from (the repository's stage or an install). Any byte that changes is a
flag, a specs file or a library that the install doesn't carry over. The frame itself is framecheck.py's job:
with --keep the project stays, and its .cue goes to framecheck.py.

    py sdk/tests/new_project.py <installed Janus> <repository's build of hello> [--keep <folder>]

The toolchain is found as a project finds it: beside Janus, or from SATURN_TOOLCHAIN in the environment.
CMAKE in the environment picks the cmake to run (default: the one on PATH).
"""

import os
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

import buildlog
import skill_check


def main():
	args = sys.argv[1:]
	keep = None
	if "--keep" in args:
		i = args.index("--keep")
		if i + 1 >= len(args):
			print("--keep needs a folder")
			return 2
		keep = Path(args[i + 1]).resolve()
		del args[i:i + 2]
	if len(args) != 2:
		print(f"usage: {sys.argv[0]} <installed Janus> <repository's build of hello> [--keep <folder>]")
		return 2

	prefix = Path(args[0]).resolve()
	reference = Path(args[1]).resolve() / "hello.cd" / "A.BIN"
	janus = prefix / "bin" / ("janus.exe" if os.name == "nt" else "janus")
	cmake = os.environ.get("CMAKE", "cmake")
	for path in (janus, reference):
		if not path.is_file():
			print(f"not found: {path}")
			return 1

	base = keep if keep else Path(tempfile.mkdtemp(prefix="janus-new-"))
	base.mkdir(parents=True, exist_ok=True)
	project = base / "newgame"
	if project.exists():
		print(f"{project} already exists")
		return 1
	try:
		for cmd, cwd in (([str(janus), "new", str(project)], base),
				([cmake, "--preset", "saturn"], project),
				([cmake, "--build", "--preset", "saturn"], project)):
			r = subprocess.run(cmd, cwd=cwd, capture_output=True, text=True)
			if r.returncode:
				print(buildlog.command_failure(cmd, r))
				return 1

		out = project / "build" / "saturn"
		for name in ("newgame.iso", "newgame.cue", "newgame.cd/A.BIN", "newgame.ip/IP.BIN"):
			if not (out / name).is_file():
				print(f"FAIL: {name} was not built")
				return 1
		got = (out / "newgame.cd" / "A.BIN").read_bytes()
		want = reference.read_bytes()
		if got != want:
			first = next((i for i, (a, b) in enumerate(zip(got, want)) if a != b), min(len(got), len(want)))
			print(f"FAIL: A.BIN differs from {reference}: {len(got)} bytes against {len(want)}, first difference at 0x{first:X}")
			return 1
		print(f"new_project: A.BIN identical to the repository's hello ({len(got)} bytes)")

		# The agent skill (#52): janus new copies the template's .claude whole, as this repository holds it.
		errors = skill_check.project_errors(project)
		if errors:
			print(f"FAIL: the project's agent skill: {'; '.join(errors[:5])}")
			return 1
		print("new_project: the project holds the template's agent skill, byte for byte")

		# An optional library added by janus add (#71): the project still configures, builds and links it.
		for cmd in ([str(janus), "add", "tga"], [cmake, "--build", "--preset", "saturn"]):
			r = subprocess.run(cmd, cwd=project, capture_output=True, text=True)
			if r.returncode:
				print(buildlog.command_failure(cmd, r))
				return 1
		if "LIBRARIES layer2d tga" not in (project / "CMakeLists.txt").read_text(encoding="utf-8"):
			print("FAIL: janus add tga left no LIBRARIES layer2d tga in CMakeLists.txt")
			return 1
		print("new_project: janus add tga, and the project still builds")
		if keep:
			print(f"the disc: {out / 'newgame.cue'}")
		return 0
	finally:
		if not keep:
			shutil.rmtree(base, ignore_errors=True)


if __name__ == "__main__":
	sys.exit(main())
