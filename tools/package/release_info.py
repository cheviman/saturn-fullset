#!/usr/bin/env python3
"""
Name:         release_info.py
Description:  What janus update reads of a release (#43): janus-release.json, with the release's version and each package's
              name, size and SHA-256, and the changelog beside it. package.yml's release job runs it on the files it is
              about to publish.
Version:      0.1.0
Created:      24-12-2026
Modified:     24-12-2026
Author:       Sebastian Toyos

    py tools/package/release_info.py <folder with the packages> [--tag v<version>] [--changelog <CHANGELOG.md>]

Writes janus-release.json and CHANGELOG.md in that folder. It refuses packages of different versions or commits, one
whose name isn't janus-<version>-<platform>.<ext>, a tag that isn't their version, and a changelog with no heading for
the version, since janus update would then have nothing to say of it.
"""

import argparse
import json
import re
import shutil
import sys
from pathlib import Path

import check_sources
import package

REPO = Path(__file__).resolve().parents[2]
# tools/janus/update.c's RELEASE_INFO and CHANGELOG.
INFO_NAME = "janus-release.json"
CHANGELOG_NAME = "CHANGELOG.md"


def entry(path):
	return {"file": path.name, "size": path.stat().st_size, "sha256": package.sha256(path)}


def release_info(folder, changelog, tag=None):
	"""The dictionary janus-release.json holds; SystemExit with the reason when the folder isn't one release's."""
	packages, versions, commits = [], set(), set()
	for path in sorted(folder.glob("janus-*")):
		if not path.name.endswith((".zip", ".tar.xz")):
			continue
		manifest = check_sources.read_manifest(path)
		plat, version = manifest["platform"], manifest["version"]
		want = f"janus-{version}-{plat}.{package.PLATFORMS[plat]['archive']}"
		if path.name != want:
			raise SystemExit(f"release_info: {path.name} holds {want}")
		versions.add(version)
		commits.add(manifest["commit"])
		packages.append({"platform": plat, **entry(path)})
	if not packages:
		raise SystemExit(f"release_info: no package in {folder}")
	if len(versions) != 1 or len(commits) != 1:
		raise SystemExit(f"release_info: packages of versions {sorted(versions)} and commits {sorted(commits)}")
	version = versions.pop()
	if tag is not None and tag != f"v{version}":
		raise SystemExit(f"release_info: the tag is {tag} and the packages are {version}'s")
	if not re.search(rf"^## {re.escape(version)}\b", changelog.read_text(encoding="utf-8"), re.M):
		raise SystemExit(f"release_info: {changelog} has no '## {version}' heading")
	return {"version": version, "commit": commits.pop(), "packages": packages}


def main(argv):
	ap = argparse.ArgumentParser(description="janus-release.json for a release's folder (#43).")
	ap.add_argument("folder", type=Path)
	ap.add_argument("--tag", default=None)
	ap.add_argument("--changelog", type=Path, default=REPO / CHANGELOG_NAME)
	args = ap.parse_args(argv)
	info = release_info(args.folder, args.changelog, args.tag)
	published = args.folder / CHANGELOG_NAME
	if published.resolve() != args.changelog.resolve():
		shutil.copyfile(args.changelog, published)
	info["changelog"] = entry(published)
	(args.folder / INFO_NAME).write_text(json.dumps(info, indent="\t") + "\n", encoding="utf-8", newline="\n")
	print(f"release_info: Janus {info['version']}, {len(info['packages'])} packages: "
		+ ", ".join(p["platform"] for p in info["packages"]))
	return 0


if __name__ == "__main__":
	sys.exit(main(sys.argv[1:]))
