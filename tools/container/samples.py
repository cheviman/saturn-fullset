#!/usr/bin/env python3
"""
Name:         samples.py
Description:  Every sample of sdk/samples built from the SDK's package, in the build container and natively, and the
              two compared byte for byte (#30).
Version:      0.1.0
Created:      21-12-2026
Modified:     21-12-2026
Author:       Sebastian Toyos

    python3 tools/container/samples.py native <package archive or its unpacked folder> --out DIR --hashes FILE
    python3 tools/container/samples.py container <image> --out DIR --hashes FILE [--engine docker]
    python3 tools/container/samples.py compare FILE FILE...

native builds with this machine's CMake and Ninja and the package's own toolchain, on Windows, Linux or macOS.
container builds with nothing but the image: the checkout read-only, no network, and the build folder written as this
user; then a new project, made by janus new and built with its preset. Both build samples/CMakeLists.txt's project.

The hashes are of what goes on a disc: every file of each <name>.cd folder (A.BIN, IP.BIN and the assets), the .iso
and the .cue. The .iso carries dates, so both builds set the same SOURCE_DATE_EPOCH (#336). compare fails on a file
that differs or that one list lacks, and first runs its own control: the first list with one hash changed, and with one
file missing, must each fail.
"""

import argparse
import hashlib
import importlib.util
import os
import subprocess
import sys
import time
from pathlib import Path

HERE = Path(__file__).resolve().parent
REPO = HERE.parents[1]
DATE = "1735689600"	# 01-01-2025, any fixed date: the .iso's


def call(argv, **kwargs):
	argv = [str(a) for a in argv]
	print("+ " + " ".join(argv), flush=True)
	done = subprocess.run(argv, capture_output=True, text=True, encoding="utf-8", errors="replace", **kwargs)
	if done.returncode != 0:
		raise SystemExit(f"samples.py: that ended with {done.returncode}\n{done.stdout[-6000:]}{done.stderr[-6000:]}")
	return done.stdout


def empty(folder):
	folder = folder.resolve()
	if folder.exists() and any(folder.iterdir()):
		raise SystemExit(f"samples.py: {folder} is not empty: a build starts from nothing")
	folder.mkdir(parents=True, exist_ok=True)
	return folder


def write_hashes(build, out):
	"""One line a file, sha256 and path, sorted: the <name>.cd folders' files, the .iso and the .cue."""
	files = [p for p in build.rglob("*") if p.is_file() and (p.suffix in (".iso", ".cue")
		or any(part.endswith(".cd") for part in p.relative_to(build).parts[:-1]))]
	lines = sorted((p.relative_to(build).as_posix(), hashlib.sha256(p.read_bytes()).hexdigest()) for p in files)
	samples = {p.parent.name for p in (REPO / "sdk/samples").glob("*/CMakeLists.txt")}
	built = {name.split("/")[0] for name, _ in lines if name.endswith("/A.BIN")}
	if samples - built:
		raise SystemExit(f"samples.py: no disc of {', '.join(sorted(samples - built))}")
	out.parent.mkdir(parents=True, exist_ok=True)
	out.write_text("".join(f"{digest}  {name}\n" for name, digest in lines), encoding="utf-8", newline="\n")
	discs = sum(name.endswith("/A.BIN") for name, _ in lines)
	print(f"samples.py: {len(samples)} samples, {discs} discs, {len(lines)} files hashed into {out}")


def package_folder(package, base):
	"""The package's folder: as given, or the archive unpacked as its own check does (clean_check.py)."""
	if package.is_dir():
		return package.resolve()
	sys.path.insert(0, str(REPO / "tools/package"))
	spec = importlib.util.spec_from_file_location("clean_check", REPO / "tools/package/clean_check.py")
	module = importlib.util.module_from_spec(spec)
	spec.loader.exec_module(module)
	return module.unpack(package.resolve(), base / "package")


def native(args):
	out = empty(args.out)
	janus = package_folder(args.package, out)
	env = {k: v for k, v in os.environ.items() if not k.startswith(("SATURN_", "JANUS_", "CMAKE_"))}
	env["SOURCE_DATE_EPOCH"] = DATE
	start = time.monotonic()
	call(["cmake", "-S", HERE / "samples", "-B", out / "build", "-G", "Ninja", "-DCMAKE_BUILD_TYPE=Release",
		"--toolchain", janus / "share/janus/cmake/sh2eb-elf.cmake"], env=env)
	call(["cmake", "--build", out / "build"], env=env)
	print(f"samples.py: built natively in {time.monotonic() - start:.0f} s")
	write_hashes(out / "build", args.hashes)


def container(args):
	out = empty(args.out)
	run = [args.engine, "run", "--rm", "--network", "none", "-v", f"{REPO.as_posix()}:/src:ro",
		"-v", f"{out.as_posix()}:/work", "-e", f"SOURCE_DATE_EPOCH={DATE}"]
	if hasattr(os, "getuid"):
		run += ["--user", f"{os.getuid()}:{os.getgid()}"]
	run.append(args.image)
	start = time.monotonic()
	call([*run, "cmake", "-S", "/src/tools/container/samples", "-B", "/work/build"])
	call([*run, "cmake", "--build", "/work/build"])
	print(f"samples.py: built in {args.image} in {time.monotonic() - start:.0f} s")
	call([*run, "sh", "-ec", "janus new game && cd game && cmake --preset saturn && cmake --build --preset saturn"])
	if not (out / "game/build/saturn/game.cue").is_file():
		raise SystemExit("samples.py: janus new's project left no game.cue")
	print("samples.py: janus new's project builds in the container")
	write_hashes(out / "build", args.hashes)


def read_hashes(file):
	return dict(reversed(line.split("  ", 1)) for line in file.read_text(encoding="utf-8").splitlines())


def differences(a, b):
	return [f"{name}: {a.get(name, 'missing')[:16]} and {b.get(name, 'missing')[:16]}"
		for name in sorted(a.keys() | b.keys()) if a.get(name) != b.get(name)]


def compare(args):
	lists = [read_hashes(f) for f in args.files]
	first = next(iter(lists[0]))
	changed = {**lists[0], first: "0" * 64}
	missing = {n: h for n, h in lists[0].items() if n != first}
	if len(lists) < 2 or not differences(lists[0], changed) or not differences(lists[0], missing):
		raise SystemExit("samples.py: compare needs two lists, and its control to fail")
	failed = 0
	for file, hashes in zip(args.files[1:], lists[1:]):
		different = differences(lists[0], hashes)
		failed += bool(different)
		print(f"{'FAIL' if different else 'ok  '} {args.files[0].name} and {file.name}: "
			f"{len(different)} of {len(lists[0].keys() | hashes.keys())} files differ")
		for line in different[:40]:
			print(f"     {line}")
	return 1 if failed else 0


def main():
	parser = argparse.ArgumentParser(description="The samples built in the container and natively, compared (#30)")
	commands = parser.add_subparsers(dest="command", required=True)
	for name, function, what in (("native", native, "package"), ("container", container, "image")):
		p = commands.add_parser(name)
		p.add_argument(what, type=Path if what == "package" else str)
		p.add_argument("--out", type=Path, required=True, help="a new folder: the build goes there")
		p.add_argument("--hashes", type=Path, required=True, help="the list to write")
		p.set_defaults(function=function)
		if name == "container":
			p.add_argument("--engine", default="docker", help="docker (default) or podman")
	p = commands.add_parser("compare")
	p.add_argument("files", type=Path, nargs="+")
	p.set_defaults(function=compare)
	args = parser.parse_args()
	return args.function(args)


if __name__ == "__main__":
	sys.exit(main())
