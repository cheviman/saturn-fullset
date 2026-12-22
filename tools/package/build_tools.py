"""
Name:         build_tools.py
Description:  CMake and Ninja in the SDK's package (#20): each project's own release, downloaded, checked by its
              SHA-256 and put in the package's bin/, so a machine with neither builds a Janus project.
Version:      0.1.0
Created:      21-12-2026
Modified:     21-12-2026
Author:       Sebastian Toyos

package.py calls install(). Both are the binaries their projects publish, not built here: they need nothing
installed (CMake's Linux program asks for GLIBC_2.17 and Ninja's for GLIBC_2.15; the macOS ones are universal, from
macOS 11), and package.py's glibc and macOS checks read them as every other program of the package.

Of CMake's 9100 files the package takes what a project's build runs: bin/cmake, its modules (share/cmake-<x.y>) and
its licences. Left out: ctest, cpack, the GUI and ccmake, the manual and the editors' files (53 MB of documentation
and 64 to 128 MB of programs, unpacked). cmake finds its modules from its own place, so bin/ and share/ go side by
side, as in its archive.

To change a version: the version, the hashes (GitHub's release API gives each asset's "digest") and OPENSSL, which is
the one CMake's Linux program holds (strings bin/cmake).
"""

import hashlib
import re
import stat
import subprocess
import tarfile
import zipfile
from pathlib import Path

FETCH = Path(__file__).resolve().parent / "fetch.cmake"

CMAKE = "4.5.2"
NINJA = "1.13.2"
OPENSSL = "3.6.5"
_CMAKE_URL = f"https://github.com/Kitware/CMake/releases/download/v{CMAKE}/"
_NINJA_URL = f"https://github.com/ninja-build/ninja/releases/download/v{NINJA}/"

# Each platform's two archives with their SHA-256, and the folder inside CMake's that holds bin/, share/ and doc/.
ARCHIVES = {
	"windows-x64": {
		"cmake": (f"cmake-{CMAKE}-windows-x86_64.zip", "146cb18047db605762c0ac1297fc52236d6d03ac0b866a40bbd680534d96d01d"),
		"root": f"cmake-{CMAKE}-windows-x86_64/",
		"ninja": ("ninja-win.zip", "07fc8261b42b20e71d1720b39068c2e14ffcee6396b76fb7a795fb460b78dc65")},
	"linux-x64": {
		"cmake": (f"cmake-{CMAKE}-linux-x86_64.tar.gz", "0a00a79ae6bf9f829d9b88a9b1a770db7a5d6fc188cc18cdec698916ec9c257a"),
		"root": f"cmake-{CMAKE}-linux-x86_64/",
		"ninja": ("ninja-linux.zip", "5749cbc4e668273514150a80e387a957f933c6ed3f5f11e03fb30955e2bbead6")},
	"macos-universal": {
		"cmake": (f"cmake-{CMAKE}-macos-universal.tar.gz", "55d0cc30ab949dfa074a84cce5b90b45554ed035e032cd6470bc8dae09e86778"),
		"root": f"cmake-{CMAKE}-macos-universal/CMake.app/Contents/",
		"ninja": ("ninja-mac.zip", "c99048673aa765960a99cf10c6ddb9f1fad506099ff0a0e137ad8960a88f321b")},
}
# The licence texts the archives don't have: Ninja's zip is its program alone, and CMake's Linux program holds OpenSSL
# (Windows' and macOS' use the system's TLS) with no copy of its licence among doc/cmake's.
NINJA_LICENSE = (f"https://raw.githubusercontent.com/ninja-build/ninja/v{NINJA}/COPYING",
	"eb7e9ab9690124c5c9f42bdc81383d886a3dede26345b6ed15bbad7caf81f7ea")
OPENSSL_LICENSE = (f"https://raw.githubusercontent.com/openssl/openssl/openssl-{OPENSSL}/LICENSE.txt",
	"7d5450cb2d142651b8afa315b5f238efc805dad827d91ba367d8516bc9d49e7a")

# What of CMake's archive goes in, below its root: the program, the modules, and doc/cmake's licence files (its own
# LICENSE.rst and each bundled library's folder), not the HTML manual beside them.
CMAKE_KEEP = re.compile(r"bin/cmake(\.exe)?|share/cmake-\d+\.\d+/.+")
CMAKE_LICENSE = re.compile(r"doc/cmake/(LICENSE\.rst|cm[a-z0-9]+/[^/]+)")


def sha256(path):
	return hashlib.sha256(path.read_bytes()).hexdigest()


def fetch(cmake, url, digest, out):
	"""The file at <url>, in <out> if it isn't already there with that hash."""
	if not (out.is_file() and sha256(out) == digest):
		out.parent.mkdir(parents=True, exist_ok=True)
		subprocess.run([str(cmake), f"-DURL={url}", f"-DOUT={out.as_posix()}", f"-DSHA256={digest}", "-P", str(FETCH)],
			check=True)
	return out


def members(archive):
	"""(name, bytes, executable) of every plain file of a zip or a tar. A link stops it: neither archive has one in
	what the package takes, and the package can't hold one on Windows."""
	if archive.name.endswith(".zip"):
		with zipfile.ZipFile(archive) as z:
			for info in z.infolist():
				if not info.is_dir():
					yield info.filename, lambda info=info: z.read(info), info.filename.endswith(".exe")
	else:
		with tarfile.open(archive) as t:
			for m in t:
				if m.isfile():
					yield m.name, lambda m=m: t.extractfile(m).read(), bool(m.mode & stat.S_IXUSR)
				elif not m.isdir():
					yield m.name, None, False


def put(stage, rel, data, executable, taken):
	path = stage / rel
	if path.exists():
		raise SystemExit(f"package: {rel} is already in the package")
	path.parent.mkdir(parents=True, exist_ok=True)
	path.write_bytes(data)
	path.chmod(0o755 if executable else 0o644)
	taken.add(rel)


def install(stage, plat, folder, cmake):
	"""CMake and Ninja into <stage>, their archives downloaded into <folder> by <cmake>. Returns the manifest's two
	components and, by component, the files each put there."""
	spec = ARCHIVES[plat]
	files = {"cmake": set(), "ninja": set()}
	name, digest = spec["cmake"]
	for member, read, executable in members(fetch(cmake, _CMAKE_URL + name, digest, folder / name)):
		if not member.startswith(spec["root"]):
			continue
		rel = member[len(spec["root"]):]
		if CMAKE_LICENSE.fullmatch(rel):
			rel = "share/licenses/cmake/" + rel[len("doc/cmake/"):]
		elif not CMAKE_KEEP.fullmatch(rel):
			continue
		if read is None:
			raise SystemExit(f"package: {member} of {name} is a link")
		put(stage, rel, read(), executable, files["cmake"])
	if plat == "linux-x64":
		text = fetch(cmake, *OPENSSL_LICENSE, folder / f"LICENSE-openssl-{OPENSSL}.txt")
		put(stage, "share/licenses/cmake/openssl/LICENSE.txt", text.read_bytes(), False, files["cmake"])
	name, digest = spec["ninja"]
	for member, read, _ in members(fetch(cmake, _NINJA_URL + name, digest, folder / f"{NINJA}-{name}")):
		put(stage, f"bin/{member}", read(), True, files["ninja"])
	text = fetch(cmake, *NINJA_LICENSE, folder / f"COPYING-ninja-{NINJA}")
	put(stage, "share/licenses/ninja/COPYING", text.read_bytes(), False, files["ninja"])

	exe = ".exe" if plat == "windows-x64" else ""
	modules = f"share/cmake-{'.'.join(CMAKE.split('.')[:2])}/Modules/CMakeCInformation.cmake"
	for wanted, component in ((f"bin/cmake{exe}", "cmake"), (modules, "cmake"),
			("share/licenses/cmake/LICENSE.rst", "cmake"), (f"bin/ninja{exe}", "ninja")):
		if wanted not in files[component]:
			raise SystemExit(f"package: {component}'s archive has no {wanted}")
	components = [
		{"name": "cmake", "version": CMAKE, "copyleft": False, "commit": None, "sources": [],
			"license": "BSD-3-Clause, and its libraries' (share/licenses/cmake)",
			"binary": {"url": _CMAKE_URL + spec["cmake"][0], "sha256": spec["cmake"][1]}},
		{"name": "ninja", "version": NINJA, "copyleft": False, "commit": None, "sources": [],
			"license": "Apache-2.0 (share/licenses/ninja)",
			"binary": {"url": _NINJA_URL + spec["ninja"][0], "sha256": spec["ninja"][1]}},
	]
	return components, files
