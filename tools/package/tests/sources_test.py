#!/usr/bin/env python3
"""
Name:         sources_test.py
Description:  sources.py's check (#659): from a manifest that names the tree's archive and one tarball, it writes the
              archive with the tree and the three submodules the package's build reads, copies the tarball, and writes
              SHA256SUMS; the controls are a tarball whose hash is not the manifest's and one that is nowhere.
Version:      0.2.0
Created:      12-12-2026
Modified:     18-12-2026 (0.2.0: emu is a submodule with its own, #656), 12-12-2026
Author:       Sebastian Toyos

    py tools/package/tests/sources_test.py [<sources.py>]

Runs on the tree as it is checked out: HEAD is the commit the made-up manifest names, and the submodules sdk/libyaul,
emu (with its own emu/third_party/libchdr, SDL and imgui) and sdk/toolchain/janus-build-scripts/crosstool-ng must be
checked out.
"""

import hashlib
import json
import shutil
import subprocess
import sys
import tarfile
import tempfile
from pathlib import Path

REPO = Path(__file__).resolve().parents[3]
# One file of each part the archive must hold: the tree, and each submodule's (a file every checkout of it has).
MUST_HOLD = ("sdk/CMakeLists.txt", "sdk/libyaul/README.md", "emu/CMakeLists.txt",
	"emu/third_party/libchdr/CMakeLists.txt",
	"sdk/toolchain/janus-build-scripts/crosstool-ng/ct-ng.in")


def run(script, out, manifest, tarballs):
	return subprocess.run([sys.executable, str(script), "--out", str(out), "--manifest", str(manifest),
		"--tarballs", str(tarballs)], capture_output=True, text=True)


def main():
	script = Path(sys.argv[1]).resolve() if len(sys.argv) > 1 else REPO / "tools/package/sources.py"
	commit = subprocess.run(["git", "-C", str(REPO), "rev-parse", "HEAD"], capture_output=True, text=True,
		check=True).stdout.strip()
	short = commit[:12]
	failures = []
	base = Path(tempfile.mkdtemp(prefix="sources-test-"))
	try:
		tarballs = base / "src"
		tarballs.mkdir()
		fake = b"gmp's tarball, made up"
		(tarballs / "gmp-6.2.1.tar.xz").write_bytes(fake)
		good = hashlib.sha256(fake).hexdigest()
		archive = f"saturn-fullset-{short}.tar.xz"

		def manifest(name, sha):
			m = {"commit": commit, "components": [
				{"name": "toolchain-sh2eb-elf", "sources": [{"file": name, "sha256": sha}, {"file": archive}]},
				{"name": "janus", "sources": [{"file": archive}]}]}
			path = base / f"manifest-{name}-{sha[:4]}.json"
			path.write_text(json.dumps(m), encoding="utf-8")
			return path

		out = base / "out"
		r = run(script, out, manifest("gmp-6.2.1.tar.xz", good), tarballs)
		if r.returncode != 0:
			failures.append(f"good: exit {r.returncode}\n{r.stdout}{r.stderr}")
		else:
			with tarfile.open(out / archive, "r:xz") as t:
				names = set(t.getnames())
			for rel in MUST_HOLD:
				if f"saturn-fullset-{short}/{rel}" not in names:
					failures.append(f"good: the archive has no saturn-fullset-{short}/{rel}")
			if any(not n.startswith(f"saturn-fullset-{short}") for n in names):
				failures.append("good: an entry is outside the archive's folder")
			sums = (out / "SHA256SUMS").read_text(encoding="utf-8").splitlines()
			want = sorted(p.name for p in out.iterdir() if p.name != "SHA256SUMS")
			if [line.split("  ", 1)[1] for line in sums] != want:
				failures.append(f"good: SHA256SUMS lists {sums}, the folder has {want}")
			for line in sums:
				h, n = line.split("  ", 1)
				if hashlib.sha256((out / n).read_bytes()).hexdigest() != h:
					failures.append(f"good: SHA256SUMS's hash of {n} is wrong")
			if (out / "gmp-6.2.1.tar.xz").read_bytes() != fake:
				failures.append("good: the tarball was not copied as it is")

		# The controls: each must exit 1 and name the file.
		for label, name, sha in (("wrong hash", "gmp-6.2.1.tar.xz", "0" * 64),
				("nowhere", "mpfr-4.2.1.tar.xz", good)):
			r = run(script, base / f"out-{label}", manifest(name, sha), tarballs)
			if r.returncode != 1 or name not in r.stdout + r.stderr:
				failures.append(f"control {label}: exit {r.returncode}, {name} not named\n{r.stdout}{r.stderr}")
	finally:
		shutil.rmtree(base, ignore_errors=True)
	for f in failures:
		print(f"FAIL {f}")
	print(f"sources_test: {'FAIL' if failures else 'PASS'} ({len(failures)} failures)")
	return 1 if failures else 0


if __name__ == "__main__":
	sys.exit(main())
