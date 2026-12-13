#!/usr/bin/env python3
"""
Name:         check_sources.py
Description:  The release's GPL check (#659): every component of every package that carries a copyleft license has
              its source among the release's files, with the hash the package was made with; and the control, the
              same manifest with one component's source taken away, fails.
Version:      0.1.0
Created:      12-12-2026
Modified:     13-12-2026 (a Linux package over the glibc ceiling is refused, #723)
Author:       Sebastian Toyos

    py tools/package/check_sources.py <sources folder> <package or MANIFEST.json>... [--control]

A package is the archive package.py writes (.zip or .tar.xz), whose MANIFEST.json is read from inside it, or that
MANIFEST.json itself. The sources folder is sources.py's: the tree's archive, the upstream tarballs, SHA256SUMS.

What fails it, for each package:
- a component marked copyleft whose "sources" list is empty, or names a file the folder doesn't have, or one whose
  SHA-256 is not the one the manifest (or, where the manifest gives none, SHA256SUMS) says;
- a file of the package whose component the manifest doesn't list;
- a package made from a tree with changes not committed ("dirty"), or from a toolchain that was not built from its
  commit's configuration ("recipe_matches": false): the sources would not be the ones that made it;
- a Linux package with a program over the glibc ceiling ("glibc": {"within": false}, #723): it doesn't run on the
  oldest distribution the release says it runs on.

With --control it also checks itself: after the packages pass, it runs again on the first package with its first
copyleft component's sources emptied, and again with that component's first source file missing from the folder;
both must fail. The exit is 0 only when the packages pass and both controls fail.
"""

import argparse
import hashlib
import json
import sys
import tarfile
import zipfile
from pathlib import Path

SUMS = "SHA256SUMS"


def sha256(path):
	h = hashlib.sha256()
	with open(path, "rb") as f:
		for block in iter(lambda: f.read(1 << 20), b""):
			h.update(block)
	return h.hexdigest()


def read_manifest(path):
	"""A MANIFEST.json, or the one at the top folder of a package archive."""
	path = Path(path)
	name = path.name
	if name.endswith(".zip"):
		with zipfile.ZipFile(path) as z:
			hits = [n for n in z.namelist() if n.count("/") == 1 and n.endswith("/MANIFEST.json")]
			if len(hits) != 1:
				raise SystemExit(f"check_sources: {path} has no <folder>/MANIFEST.json")
			return json.loads(z.read(hits[0]).decode("utf-8"))
	if name.endswith((".tar.xz", ".tar.gz", ".tar")):
		with tarfile.open(path) as t:
			for member in t:
				if member.isfile() and member.name.count("/") == 1 and member.name.endswith("/MANIFEST.json"):
					return json.loads(t.extractfile(member).read().decode("utf-8"))
		raise SystemExit(f"check_sources: {path} has no <folder>/MANIFEST.json")
	return json.loads(path.read_text(encoding="utf-8"))


def read_sums(folder):
	sums = {}
	path = folder / SUMS
	if path.is_file():
		for line in path.read_text(encoding="utf-8").splitlines():
			if line.strip():
				digest, name = line.split("  ", 1)
				sums[name] = digest
	return sums


def check(manifest, folder, sums, hidden=frozenset(), hashes=None):
	"""The errors of one package's manifest against the sources folder; [] when it passes. <hidden> are file names
	treated as missing (the control). <hashes> caches each file's SHA-256 across packages."""
	hashes = {} if hashes is None else hashes
	label = manifest.get("package", "?")
	errors = []
	if manifest.get("dirty"):
		errors.append(f"{label}: made from a tree with changes not committed")
	if manifest.get("recipe_matches") is False:
		errors.append(f"{label}: a toolchain was not built from its commit's configuration")
	if (manifest.get("glibc") or {}).get("within") is False:
		errors.append(f"{label}: a program asks for a glibc over the ceiling ({manifest['glibc'].get('highest')} over "
			f"{manifest['glibc'].get('ceiling')}, #723)")
	names = set()
	for c in manifest.get("components", []):
		names.add(c["name"])
		if not c.get("copyleft"):
			continue
		sources = c.get("sources") or []
		if not sources:
			errors.append(f"{label}: {c['name']} ({c.get('license')}) has no source")
		for s in sources:
			name = s["file"]
			path = folder / name
			if name in hidden or not path.is_file():
				errors.append(f"{label}: {c['name']}: {name} is not among the sources")
				continue
			want = s.get("sha256") or sums.get(name)
			if not want:
				errors.append(f"{label}: {c['name']}: {name} has no hash in the manifest or in {SUMS}")
				continue
			if name not in hashes:
				hashes[name] = sha256(path)
			if hashes[name] != want:
				errors.append(f"{label}: {c['name']}: {name} is not the file the package was made with "
					f"(sha256 {hashes[name]}, want {want})")
	for f in manifest.get("files", []):
		if f.get("component") not in names:
			errors.append(f"{label}: {f.get('path')} belongs to {f.get('component')!r}, which the manifest doesn't list")
	return errors


def main(argv):
	ap = argparse.ArgumentParser(description="Every copyleft component of the packages has its source (#659).")
	ap.add_argument("sources", type=Path)
	ap.add_argument("packages", nargs="+", type=Path)
	ap.add_argument("--control", action="store_true")
	args = ap.parse_args(argv)

	folder = args.sources.resolve()
	sums = read_sums(folder)
	hashes = {}
	manifests = [(p, read_manifest(p)) for p in args.packages]
	failed = False
	for path, m in manifests:
		errors = check(m, folder, sums, hashes=hashes)
		copyleft = [c["name"] for c in m.get("components", []) if c.get("copyleft")]
		if errors:
			failed = True
			for e in errors:
				print(f"FAIL {e}")
		else:
			print(f"check_sources: {m.get('package')}: PASS, {len(copyleft)} copyleft components with their sources "
				f"({', '.join(copyleft)})")
	if failed or not args.control:
		return 1 if failed else 0

	# The controls, on the first package: they must fail.
	path, m = manifests[0]
	target = next((c for c in m["components"] if c.get("copyleft") and c.get("sources")), None)
	if not target:
		print("FAIL control: the first package has no copyleft component with sources to take away")
		return 1
	emptied = json.loads(json.dumps(m))
	for c in emptied["components"]:
		if c["name"] == target["name"]:
			c["sources"] = []
	first = target["sources"][0]["file"]
	ok = True
	for label, manifest, hidden in ((f"{target['name']}'s sources emptied", emptied, frozenset()),
			(f"{first} missing from the folder", m, frozenset([first]))):
		errors = check(manifest, folder, sums, hidden=hidden, hashes=hashes)
		if errors:
			print(f"check_sources: control ({label}): fails as it must: {errors[0]}")
		else:
			print(f"FAIL control ({label}): it passes")
			ok = False
	return 0 if ok else 1


if __name__ == "__main__":
	sys.exit(main(sys.argv[1:]))
