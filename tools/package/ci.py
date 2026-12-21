#!/usr/bin/env python3
"""
Name:         ci.py
Description:  The small file steps of the package's CI (.github/workflows/package.yml, #657) as Python, so the same
              step runs on the three runners with no shell of its own (CLAUDE.md, THREE PLATFORMS).
Version:      0.3.0
Created:      12-12-2026
Modified:     21-12-2026 (0.3.0: samples, the native half of the build container's check, #30),
              19-12-2026 (0.2.0: clean_check.py given package.py's Janus build, for the demos' A.BIN, #664 #666),
              12-12-2026
Author:       Sebastian Toyos

    py tools/package/ci.py pack <folder> <archive.tar.xz>      a toolchain between jobs, links and modes kept
    py tools/package/ci.py unpack <archive.tar.xz> <folder>    back into <folder> (the archive's top folder inside)
    py tools/package/ci.py manifest <package archive> <out>    the package's MANIFEST.json, for sources.py
    py tools/package/ci.py submodule <path>                    the commit the tree pins <path> at (a cache key)
    py tools/package/ci.py package <platform> <artifacts> <out>  the toolchain jobs' artifacts into package.py's
                                                               arguments, then clean_check.py on the package
    py tools/package/ci.py samples <platform> <out>            every sample built from the package in <out>, their
                                                               hashes into samples-<platform>.txt (#30)
    py tools/package/ci.py sources <artifacts> <out>           sources.py over every package's manifest, then
                                                               check_sources.py on the packages, with its control

GitHub's artifacts are zip files that keep neither a file's mode nor a link, and a toolchain needs both on Linux and
macOS: it travels between jobs as a tar.xz made here.
"""

import glob
import os
import shutil
import subprocess
import sys
import tarfile
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(Path(__file__).resolve().parent))


def pack(folder, archive):
	folder = Path(folder).resolve()
	with tarfile.open(archive, "w:xz", format=tarfile.PAX_FORMAT) as t:
		t.add(folder, folder.name)
	print(f"ci: {archive} {Path(archive).stat().st_size} bytes")


def unpack(archive, folder):
	Path(folder).mkdir(parents=True, exist_ok=True)
	with tarfile.open(archive) as t:
		# "tar": modes and links as they were, nothing outside <folder> (Python 3.12's filters).
		t.extractall(folder, filter="tar")


def manifest(package, out):
	import check_sources
	import json
	Path(out).write_text(json.dumps(check_sources.read_manifest(package), indent="\t") + "\n", encoding="utf-8",
		newline="\n")


def submodule(path):
	print(subprocess.run(["git", "-C", str(REPO), "rev-parse", f"HEAD:{path}"], capture_output=True, text=True,
		check=True).stdout.strip())


def call(*cmd):
	print("$ " + " ".join(str(c) for c in cmd), flush=True)
	r = subprocess.run([sys.executable, "-u", *[str(c) for c in cmd]])
	if r.returncode:
		raise SystemExit(r.returncode)


def one(pattern):
	hits = sorted(glob.glob(pattern))
	if len(hits) != 1:
		raise SystemExit(f"ci: {pattern} matches {hits}, not one file")
	return Path(hits[0])


# Which toolchain artifact each platform's package takes (the jobs' names in .github/workflows/package.yml).
TOOLCHAIN_ARTIFACT = {"linux-x64": "linux-x64", "windows-x64": "windows-x64", "macos-universal": "macos-universal"}


def package(platform, artifacts, out):
	"""The toolchains and tarballs out of the toolchain jobs' tar.xz files, package.py, and the package's check on the
	runner, which has no BIOS: janus new and the build, the manifest, the two demos built from the package against
	the tree's, not janus check (clean_check.py --no-bios)."""
	artifacts = Path(artifacts).resolve()
	work = artifacts / "unpacked"
	name = TOOLCHAIN_ARTIFACT[platform]
	for target in ("sh2eb-elf", "m68k-elf"):
		unpack(one(str(artifacts / f"toolchain-{name}-{target}.tar.xz")), work / "toolchains")
	tarballs = work / "tarballs"
	for t in sorted(artifacts.glob("tarballs-*.tar.xz")):
		unpack(t, work / "t")
	# Each tarballs archive holds one folder (the job's ~/tarballs): the files of all of them side by side.
	tarballs.mkdir(parents=True, exist_ok=True)
	for f in sorted((work / "t").glob("*/*")):
		shutil.copy2(f, tarballs / f.name)
	libc = []
	if platform == "linux-x64":
		for t in sorted(artifacts.glob("libc-source-*.tar.xz")):
			unpack(t, work / "libc")
		libc = [a for f in sorted((work / "libc").glob("*/*")) if f.is_file() for a in ("--libc-source", f)]
	call(REPO / "tools/package/package.py", "--platform", platform, "--toolchain", work / "toolchains/sh2eb-elf",
		"--m68k-toolchain", work / "toolchains/m68k-elf", "--toolchain-sources", tarballs, "--work", work / "build",
		"--out", out, *libc)
	# package.py's own build of this tree's sdk/ (its --work's sdk/): clean_check.py builds the demos there too, and
	# their A.BIN are what the package's must be. ember_tide's sound driver needs the 68k toolchain, which that build
	# never looked for (samples and tests off): the one package.py was given, by the variable saturn_m68k.cmake reads
	# when the cache has none. clean_check.py's clean session drops it, so the package's own build finds its own.
	os.environ["SATURN_M68K_TOOLCHAIN"] = str(work / "toolchains/m68k-elf")
	call(REPO / "tools/package/clean_check.py", one(str(Path(out) / "janus-*")), "--no-bios", "--tree-build",
		work / "build/sdk")


def samples(platform, out):
	call(REPO / "tools/container/samples.py", "native", one(str(Path(out) / "janus-*")), "--out",
		REPO / "build/samples", "--hashes", REPO / f"samples-{platform}.txt")


def sources(artifacts, out):
	artifacts = Path(artifacts).resolve()
	work = artifacts / "unpacked-sources"
	packages = sorted(p for p in artifacts.glob("janus-*") if p.name.endswith((".zip", ".tar.xz")))
	if not packages:
		raise SystemExit("ci: no package among the artifacts")
	manifests = []
	for i, p in enumerate(packages):
		m = work / f"manifest-{i}.json"
		work.mkdir(parents=True, exist_ok=True)
		manifest(p, m)
		manifests += ["--manifest", m]
	tarballs = []
	for t in sorted(artifacts.glob("tarballs-*.tar.xz")) + sorted(artifacts.glob("libc-source-*.tar.xz")):
		unpack(t, work / t.name.replace(".tar.xz", ""))
		tarballs += ["--tarballs", next((work / t.name.replace(".tar.xz", "")).iterdir())]
	call(REPO / "tools/package/sources.py", "--out", out, *manifests, *tarballs)
	call(REPO / "tools/package/check_sources.py", out, *packages, "--control")


def main(argv):
	commands = {"pack": (pack, 2), "unpack": (unpack, 2), "manifest": (manifest, 2), "submodule": (submodule, 1),
		"package": (package, 3), "samples": (samples, 2), "sources": (sources, 2)}
	if not argv or argv[0] not in commands or len(argv) - 1 != commands[argv[0]][1]:
		print(__doc__.split("\n\n")[1])
		return 2
	commands[argv[0]][0](*argv[1:])
	return 0


if __name__ == "__main__":
	sys.exit(main(sys.argv[1:]))
