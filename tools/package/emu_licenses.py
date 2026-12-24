#!/usr/bin/env python3
"""
Name:         emu_licenses.py
Description:  The licence files of the third-party code the emulator's two programs link (#873), as their build says
              it: CMake's file API lists every source file each target compiles, and the licence files of a
              third-party folder and of the folders between it and a source apply to that source. A dependency a
              third party vendors under deps/<name> is a third party of its own (#877). package.py refuses a
              package whose tree lacks one of them, naming it.
Version:      0.2.2
Created:      17-12-2026
Modified:     24-12-2026 (0.2.2: what a program embeds, #878), 18-12-2026 (0.2.1: the emulator is the submodule emu (#656): its sources are taken from the
              superproject's top, so the licence files keep their emu/... paths), 18-12-2026 (0.2.0: deps/<name> folders are third parties of their own; licence files a vendored copy
              lacks, kept in a third_party/licenses folder, #877), 17-12-2026
Author:       Sebastian Toyos

    py tools/package/emu_licenses.py <emu build> [--tree <folder>] [--cmake <cmake>]

Prints the licence files chevoz_headless and chevoz link, one a line, and exits 1 naming any that <tree> (default:
this tree) lacks. The build is configured again first, so its file API reply is the build as it stands.

Which files are licence files is package.py's LICENSE_NAMES. Which ones exist is what git tracks in the build's own
tree, submodules included, so a file taken away from the tree is still asked for. A tree that git can't list (an
unpacked archive) is walked instead, and then a file taken away from it is not noticed: said in the output.

A dependency vendored under a deps folder inside a third party (libchdr's deps/zstd-1.5.7) needs a licence file in
its own folder: the third party's licence is its own code's, not its dependency's. A submodule's copy that lacks the
file (zstd and miniz in libchdr) has it kept in the third_party/licenses folder beside it, at the path the code has
below third_party: emu/third_party/licenses/libchdr/deps/zstd-1.5.7/LICENSE is the licence file of
emu/third_party/libchdr/deps/zstd-1.5.7.

What a program embeds through a source the build generates is seen when the build names it among the target's sources,
which it does for the file API alone: nothing compiles a font. chevoz's CMakeLists.txt names its fonts so (#878), and
their licences (emu/third_party/fonts) are asked for as any other's. An embedded file it doesn't name is not seen.
"""

import argparse
import fnmatch
import json
import os
import subprocess
import sys
from pathlib import Path

# The programs the package ships (package.py's HEADLESS_NAME and WINDOW_NAME): what they link is what must be credited.
TARGETS = ("chevoz_headless", "chevoz")
# CMake's file API (cmake-file-api(7)): a shared stateless query for the code model, version 2, read back from the
# reply folder's newest index file after a configure.
QUERY = Path(".cmake/api/v1/query/codemodel-v2")
REPLY = Path(".cmake/api/v1/reply")
# The folder name every third-party copy in this tree lives under (emu/third_party, tools/third_party): the folder
# right below it is one third party's root.
THIRD_PARTY = "third_party"
# The folder in which a third party vendors its own dependencies, one folder each (libchdr's deps/zstd-1.5.7,
# deps/miniz-3.1.1, deps/lzma-25.01): each one is a third party with its own licence (#877).
DEPS = "deps"
# The folder right below a third_party folder that holds the licence files of vendored code whose copy lacks them,
# at the path the code has below third_party (#877): a submodule is upstream's tree and isn't edited here.
OVERLAY = "licenses"
# The configuration read from a multi-config build (Visual Studio): the one package.py builds.
CONFIG = "Release"


def ask(build):
	"""Places the code model query in a build folder; the next configure answers it."""
	query = Path(build) / QUERY
	query.parent.mkdir(parents=True, exist_ok=True)
	query.touch()


def refresh(build, cmake):
	"""Configures an existing build again with the query in place, so the reply describes it as it is now."""
	ask(build)
	r = subprocess.run([cmake, str(build)], capture_output=True, text=True)
	if r.returncode:
		raise SystemExit(f"emu_licenses: configuring {build} again failed:\n{r.stdout[-2000:]}{r.stderr[-2000:]}")


def _read(path):
	return json.loads(Path(path).read_text(encoding="utf-8"))


def linked_sources(build, targets=TARGETS):
	"""Every source file the targets have, theirs and their dependencies', as absolute paths, the files they embed and
	don't compile among them (#878); the build's source folder. What the build folder holds is left out: generated sources, and files the configure writes there that the
	file API doesn't mark as generated (SDL3's precompiled header sources and SDL_revision.h, measured 17-12-2026)."""
	reply = Path(build) / REPLY
	indexes = sorted(reply.glob("index-*.json"))
	if not indexes:
		raise SystemExit(f"emu_licenses: {build} has no file API reply (configure it with {QUERY} in place)")
	index = _read(indexes[-1])
	entry = index.get("reply", {}).get("codemodel-v2")
	if not entry or "jsonFile" not in entry:
		raise SystemExit(f"emu_licenses: {build}'s reply has no code model")
	model = _read(reply / entry["jsonFile"])
	source_dir = Path(model["paths"]["source"])
	build_dir = Path(os.path.normpath(model["paths"]["build"]))
	configs = model["configurations"]
	config = next((c for c in configs if c["name"] == CONFIG), configs[0])
	by_id = {t["id"]: t for t in config["targets"]}
	by_name = {t["name"]: t for t in config["targets"]}
	missing = [t for t in targets if t not in by_name]
	if missing:
		raise SystemExit(f"emu_licenses: {build} has no target {', '.join(missing)} (chevoz needs -DCHEVOZ_WINDOW=ON)")
	seen, todo, files = set(), [by_name[t]["id"] for t in targets], set()
	while todo:
		tid = todo.pop()
		if tid in seen:
			continue
		seen.add(tid)
		target = _read(reply / by_id[tid]["jsonFile"])
		for s in target.get("sources", []):
			if s.get("isGenerated"):
				continue
			p = Path(s["path"])
			p = Path(os.path.normpath(p if p.is_absolute() else source_dir / p))
			if not p.is_relative_to(build_dir):
				files.add(p)
		todo += [d["id"] for d in target.get("dependencies", [])]
	return sorted(files), source_dir


def third_party_root(path):
	"""The third party's own folder a source is in: the folder below a third_party folder or, for a dependency that
	third party vendors, the folder below its deps folder (#877); None for a source in no third party. A file right
	in a deps folder is no dependency's: it stays its third party's."""
	parts = path.parts
	for i in range(len(parts) - 2, -1, -1):
		if parts[i] == THIRD_PARTY:
			return Path(*parts[:i + 2])
		if parts[i] == DEPS and i < len(parts) - 2 and THIRD_PARTY in parts[:i]:
			return Path(*parts[:i + 2])
	return None


def overlaid(folder):
	"""The folder a folder of the licence overlay speaks for, as posix paths relative to the tree:
	<x>/third_party/licenses/<p> is <x>/third_party/<p>; None for a folder outside an overlay (#877)."""
	parts = folder.split("/")
	for i in range(len(parts) - 2):
		if parts[i] == THIRD_PARTY and parts[i + 1] == OVERLAY:
			return "/".join(parts[:i + 1] + parts[i + 2:])
	return None


def tracked_files(top):
	"""The files git tracks in a tree, submodules included, relative to its top; None when git can't list it."""
	r = subprocess.run(["git", "-C", str(top), "ls-files", "--recurse-submodules"], capture_output=True, text=True)
	if r.returncode:
		return None
	return set(line for line in r.stdout.splitlines() if line)


def required(build, patterns, targets=TARGETS):
	"""The licence files the targets link, relative to the top of the tree they were built from; the
	third-party roots that hold linked code and no licence file; and how the licence files were known."""
	sources, source_dir = linked_sources(build, targets)
	# The emulator is the submodule emu (#656): the top is the superproject's, whose files the package gathers, so the
	# licence files keep their emu/... paths. Outside a superproject, the build's own tree.
	r = subprocess.run(["git", "-C", str(source_dir), "rev-parse", "--show-superproject-working-tree"],
		capture_output=True, text=True)
	if r.returncode != 0 or not r.stdout.strip():
		r = subprocess.run(["git", "-C", str(source_dir), "rev-parse", "--show-toplevel"], capture_output=True, text=True)
	top = Path(r.stdout.strip()) if r.returncode == 0 else source_dir.parent
	known = tracked_files(top)
	how = "git ls-files --recurse-submodules"
	if known is None:
		how = "the tree's folders (not a git tree: a file taken away is not noticed)"
		known = set()
		for folder, dirs, names in os.walk(top):
			for n in names:
				known.add((Path(folder) / n).relative_to(top).as_posix())
	need, unlicensed = licence_files(sources, top, known, patterns)
	return need, unlicensed, how


def licence_files(sources, top, known, patterns):
	"""The licence files a set of sources needs, relative to the top of their tree, and the third-party roots that
	hold some of the sources and no licence file. known: every file of the tree, posix paths relative to top."""
	licences = {}
	for rel in sorted(known):
		folder, _, name = rel.rpartition("/")
		if any(fnmatch.fnmatch(name, p) for p in patterns):
			licences.setdefault(folder, []).append(rel)
			speaks_for = overlaid(folder)
			if speaks_for is not None:
				licences.setdefault(speaks_for, []).append(rel)
	need, unlicensed = set(), set()
	for src in sources:
		root = third_party_root(src)
		if root is None:
			continue
		try:
			rel_root = root.relative_to(top).as_posix()
			rel_dir = src.parent.relative_to(top).as_posix()
		except ValueError:
			raise SystemExit(f"emu_licenses: {src} is outside the tree {top}")
		chain = [rel_root]
		rest = rel_dir[len(rel_root):].strip("/")
		for part in (rest.split("/") if rest else []):
			chain.append(chain[-1] + "/" + part)
		found = [f for folder in chain for f in licences.get(folder, [])]
		if not found:
			unlicensed.add(rel_root)
		need.update(found)
	return sorted(need), sorted(unlicensed)


def missing(need, tree):
	"""The licence files a tree lacks."""
	return [rel for rel in need if not (Path(tree) / rel).is_file()]


def main(argv):
	ap = argparse.ArgumentParser(description="The licence files of the code the emulator links (#873).")
	ap.add_argument("build", type=Path, help="a build of emu/ with CHEVOZ_WINDOW=ON")
	ap.add_argument("--tree", type=Path, default=Path(__file__).resolve().parents[2])
	ap.add_argument("--cmake", default=os.environ.get("CMAKE", "cmake"))
	args = ap.parse_args(argv)
	sys.path.insert(0, str(Path(__file__).resolve().parent))
	from package import LICENSE_NAMES
	refresh(args.build, args.cmake)
	need, unlicensed, how = required(args.build, LICENSE_NAMES)
	for rel in need:
		print(rel)
	print(f"emu_licenses: {len(need)} licence files, known by {how}")
	bad = [f"no licence file for the linked code under {r}" for r in unlicensed]
	bad += [f"missing: {rel}" for rel in missing(need, args.tree)]
	for line in bad:
		print("emu_licenses: " + line)
	return 1 if bad else 0


if __name__ == "__main__":
	sys.exit(main(sys.argv[1:]))
