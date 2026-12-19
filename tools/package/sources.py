#!/usr/bin/env python3
"""
Name:         sources.py
Description:  Collects the GPL sources a release's packages attach, into one folder:
              the repository archive at the commit the packages were built from,
              the submodules that build reads, and every upstream tarball the
              manifests name. Writes SHA256SUMS.
Version:      0.2.0
Created:      12-12-2026
Modified:     18-12-2026 (0.2.0: the emulator is the submodule emu, and libchdr, SDL and imgui are its own submodules,
              pinned by its commit, #656), 13-12-2026 (0.1.1: SDL and imgui, chevoz's window, #739), 12-12-2026
Author:       Sebastian Toyos

Usage: py tools/package/sources.py --out <folder> --manifest <MANIFEST.json>...
       [--tarballs <folder>]... [--extra <file>]...

Every package of the SDK release (#659) attaches the exact source of every GPL
program it ships, and lists it in its MANIFEST.json under "components"[i]["sources"]:
one entry is the archive of this repository at the commit the package was built
from, the rest are upstream tarballs that live in the --tarballs folders or are
handed over with --extra. This script gathers all of them into one folder so the
release can attach that folder, and writes SHA256SUMS so a reader can check what
they got. The repository archive is made from HEAD, so HEAD must be the commit
the manifests name: that is checked before anything is written.
"""

import argparse
import hashlib
import io
import json
import shutil
import subprocess
import sys
import tarfile
from pathlib import Path

# Where the submodules the package's build reads live. libyaul: the IP.BIN files
# the packages ship; emu: the emulator, saturn-chevoz (#656); libchdr: the
# headless's CHD reader; SDL and imgui: chevoz's window (#739), part of the GPL
# program's whole source; crosstool-ng: the one that built the toolchains. A path
# inside another submodule of this list (emu/third_party/...) is that one's own
# submodule, pinned by its commit and not by the superproject's: it comes after
# it here.
SUBMODULES = (
	"sdk/libyaul",
	"emu",
	"emu/third_party/libchdr",
	"emu/third_party/SDL",
	"emu/third_party/imgui",
	"sdk/toolchain/janus-build-scripts/crosstool-ng",
)

# The repository root: this file is tools/package/sources.py.
REPO = Path(__file__).resolve().parents[2]

# The name of the file with the checksums of the whole folder, as sha256sum
# writes it: two spaces between the hash and the name.
SUMS_NAME = "SHA256SUMS"

# Block size for the streaming sha256 of the copied files: what hashlib and
# sha256sum both use, so the checksums match byte for byte.
HASH_BLOCK = 65536


def sha256_of(path):
	"""The sha256 of a file, read in blocks so a tarball does not have to fit in memory."""
	h = hashlib.sha256()
	with open(path, "rb") as f:
		for block in iter(lambda: f.read(HASH_BLOCK), b""):
			h.update(block)
	return h.hexdigest()


def git(repo, *args):
	"""Runs git in repo and returns its stdout as bytes. Raises RuntimeError on failure.

	core.autocrlf off: git archive converts line ends as a checkout would, and a Windows checkout's core.autocrlf
	would put CRLF in the submodules' files (the tree's own .gitattributes asks LF, theirs don't): the release's
	source is the bytes the commit holds (12-12-2026, crosstool-ng's bootstrap came out with "bash\r")."""
	r = subprocess.run(
		["git", "-c", "core.autocrlf=false", "-C", str(repo)] + list(args),
		capture_output=True,
	)
	if r.returncode != 0:
		err = r.stderr.decode("utf-8", "replace").strip()
		raise RuntimeError("git %s failed: %s" % (" ".join(args), err))
	return r.stdout


def read_manifests(paths):
	"""Returns (commit, sources) from the manifests. sources is the list of (file, sha256) pairs."""
	commit = None
	names = []
	for path in paths:
		with open(path, "r", encoding="utf-8") as f:
			data = json.load(f)
		here = data.get("commit")
		if commit is None:
			commit = here
		elif here != commit:
			raise RuntimeError(
				"the manifests come from different commits: %s and %s" % (commit, here)
			)
		for component in data.get("components", []):
			for source in component.get("sources", []):
				names.append((source.get("file"), source.get("sha256")))
	return commit, names


def archive_members(commit, short):
	"""Yields (member, stream) for every file of the superproject and of the submodules."""
	# The archive is made from HEAD, so HEAD must be the commit the packages were
	# built from: the sources attached must be the sources that were built.
	head = git(REPO, "rev-parse", "HEAD").decode().strip()
	if head != commit:
		raise RuntimeError("the tree is at %s, the manifests at %s" % (head, commit))

	prefix = "saturn-fullset-%s/" % short
	# The superproject itself, as a tar stream with the prefix the packages expect.
	streams = [git(REPO, "archive", "--format=tar", "--prefix=" + prefix, commit)]

	pins = {}
	for path in SUBMODULES:
		# The repository that pins it: the superproject at commit, or the submodule of this list it lies in, at the
		# commit that one is pinned to (emu/third_party/SDL is pinned by emu's tree, not by the superproject's).
		owner, at, rel = REPO, commit, path
		parents = [p for p in pins if path.startswith(p + "/")]
		if parents:
			parent = max(parents, key=len)
			owner, at, rel = REPO / parent, pins[parent], path[len(parent) + 1:]
		# The commit it pins: the third field of "<mode> commit <hash>\t<path>".
		line = git(owner, "ls-tree", at, rel).decode().strip()
		fields = line.split()
		if len(fields) < 3 or fields[1] != "commit":
			raise RuntimeError("%s: ls-tree gives no commit: %s" % (path, line))
		pinned = fields[2]
		pins[path] = pinned
		sub = REPO / path
		here = git(sub, "rev-parse", "HEAD").decode().strip()
		if here != pinned:
			raise RuntimeError(
				"%s is at %s, %s pins %s: git submodule update --init --recursive %s"
				% (path, here, at, pinned, path.split("/third_party/")[0] if parents else path)
			)
		streams.append(
			git(sub, "archive", "--format=tar", "--prefix=%s%s/" % (prefix, path), pinned)
		)

	for data in streams:
		# getmembers() gives the regular files and the directories; pax global headers
		# are not members, tarfile exposes them through pax_headers, so there is
		# nothing of type "g" to skip.
		with tarfile.open(fileobj=io.BytesIO(data), mode="r:") as inner:
			for member in inner.getmembers():
				if member.isfile():
					yield member, inner.extractfile(member)
				else:
					yield member, None


def write_repo_archive(out, commit, short):
	"""Writes <out>/saturn-fullset-<short>.tar.xz. Returns (count, size)."""
	path = out / ("saturn-fullset-%s.tar.xz" % short)
	count = 0
	with tarfile.open(path, "w:xz", format=tarfile.PAX_FORMAT) as archive:
		for member, stream in archive_members(commit, short):
			archive.addfile(member, stream)
			count += 1
	return count, path.stat().st_size


def find_source(name, tarballs, extra):
	"""Looks for name in the --tarballs folders in order, then among the --extra files."""
	for folder in tarballs:
		candidate = folder / name
		if candidate.is_file():
			return candidate
	for candidate in extra:
		if candidate.name == name:
			return candidate
	return None


def copy_sources(out, names, tarballs, extra):
	"""Copies every named source into out, checking the sha256 the manifest gives. Returns the errors."""
	errors = []
	for name, want in sorted(set(names)):
		found = find_source(name, tarballs, extra)
		if found is None:
			errors.append("%s: not in --tarballs or --extra" % name)
			continue
		target = out / name
		shutil.copy2(found, target)
		got = sha256_of(target)
		if want is not None and got != want:
			errors.append("%s: sha256 %s, the manifest says %s" % (name, got, want))
		print("sources: %s %d bytes" % (name, target.stat().st_size), flush=True)
	return errors


def write_sums(out):
	"""Writes SHA256SUMS for every file of out but itself, sorted by name."""
	lines = []
	for path in sorted(p for p in out.iterdir() if p.is_file() and p.name != SUMS_NAME):
		lines.append("%s  %s\n" % (sha256_of(path), path.name))
	with open(out / SUMS_NAME, "w", encoding="utf-8", newline="\n") as f:
		f.writelines(lines)


def main(argv):
	parser = argparse.ArgumentParser(
		description="Gather the GPL sources a release's packages attach."
	)
	parser.add_argument("--out", required=True, help="the folder to fill")
	parser.add_argument("--manifest", action="append", required=True, help="a MANIFEST.json")
	parser.add_argument("--tarballs", action="append", default=[], help="a folder of upstream tarballs")
	parser.add_argument("--extra", action="append", default=[], help="a source file given directly")
	args = parser.parse_args(argv)

	out = Path(args.out)
	out.mkdir(parents=True, exist_ok=True)

	errors = []
	try:
		commit, names = read_manifests(args.manifest)
	except RuntimeError as e:
		print("sources: ERROR %s" % e, flush=True)
		return 1

	short = commit[:12]
	# The archive of the repository is one of the sources the manifests name, but
	# it is made here and not looked for in --tarballs or --extra.
	archive_name = "saturn-fullset-%s.tar.xz" % short
	other = [(name, sha) for name, sha in names if name != archive_name]

	try:
		count, size = write_repo_archive(out, commit, short)
	except RuntimeError as e:
		print("sources: ERROR %s" % e, flush=True)
		return 1
	print(
		"sources: %s, %d entries, %d bytes" % (archive_name, count, size),
		flush=True,
	)

	tarballs = [Path(p) for p in args.tarballs]
	extra = [Path(p) for p in args.extra]
	errors.extend(copy_sources(out, other, tarballs, extra))

	write_sums(out)

	for e in errors:
		print("sources: ERROR %s" % e, flush=True)
	return 1 if errors else 0


if __name__ == "__main__":
	sys.exit(main(sys.argv[1:]))
