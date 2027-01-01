#!/usr/bin/env python3
"""
Name:         update_test.py
Description:  janus's updater (#43) on releases made here: small packages with the real janus and launcher in them,
              served from 127.0.0.1 or given as files. Nothing is downloaded from outside and no installed Janus is
              touched.
Version:      0.1.3
Created:      24-12-2026
Modified:     01-01-2027 (0.1.3: migrate's list over a folder of many files, whose order is their names', #1271),
              31-12-2026 (0.1.2: the control of a '..' by CMake's version: 4.3 and later refuse it themselves)
Author:       Sebastian Toyos

    py tools/tests/update/update_test.py <janus> <launcher> [--cmake <cmake>] [--only <words>]

- An update, a rollback, janus use and several versions side by side, in a folder whose name has a blank and letters
  outside ASCII, then moved.
- The update cut at each of its steps (JANUS_UPDATE_CUT) and killed in the middle of a download: the version that was
  current works and is byte for byte what it was, and the same command then finishes. The control of that check: a
  current.txt that names a half unpacked version must fail it.
- A package that isn't its release's, and archives whose entries leave the folder: refused before anything is
  unpacked, and nothing else on the disk changes. The control: cmake -E tar alone does write those outside, up to
  CMake 4.2; later ones refuse them too.
- A project keeps its version, and janus migrate moves it: the renames written, the rest listed.

The packages hold files of every length around a SHA-256 block's end, whose sums Python's hashlib gives.
"""

import argparse
import functools
import http.server
import io
import json
import os
import shutil
import stat
import subprocess
import sys
import tarfile
import tempfile
import threading
import time
import zipfile
from pathlib import Path

REPO = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(REPO / "tools/package"))
import package  # noqa: E402  (its archives and its sums are the releases' own)
import release_info  # noqa: E402

EXE = ".exe" if os.name == "nt" else ""
# A zip entry's "version made by", its upper byte (PKWARE's APPNOTE.TXT, 4.4.2).
ZIP_DOS, ZIP_UNIX = 0, 3
PLAT = package.host_platform_name()
CUT_CODE = 99		# update.c's step()
RUN_TIMEOUT = 120
OLD, NEW = "0.2.0", "0.3.0"

CHANGELOG = """# Changelog

## Unreleased

### Changed

- Not of any release: `kept_function()`.

## 0.3.0 (24-12-2026)

### Added

- **`new_function()`**, in passing: `old_function()`.

### Changed

- **`old_function()` has another name.** Renamed: `old_function`
  to `new_function`.
- **`kept_function()` counts from 1.**
- **`box_t.lid` is gone**, and with it `LID_SIZE`. The word `counter` is no name of Janus's.

### Fixed

- `kept_function()` with 0.

## 0.2.0 (20-12-2026)

First. \x1b[2J
"""
HEADERS = {
	"0.1.0": "int old_function(int a);\n",
	OLD: "#define LID_SIZE 4\nint old_function(int a);\nint kept_function(int a);\ntypedef struct { int lid; int body; } box_t;\n",
	NEW: "int new_function(int a);\nint kept_function(int a);\ntypedef struct { int body; } box_t;\n",
}
MAIN_C = """#include <api.h>

/* old_function stays in a comment */
static const char *text = "old_function LID_SIZE";

int main(void)
{
	box_t box = { .lid = LID_SIZE };
	int counter = old_function(1) + old_function(2), lid = 0;
	return kept_function(counter) + box.lid + lid + text[0];
}
"""
MAIN_C_NEW = MAIN_C.replace("= old_function(1) + old_function(2)", "= new_function(1) + new_function(2)")
# FIPS 180-4's padding goes from one block to two at 56 bytes; update.c reads 262144 at a time.
LENGTHS = (0, 1, 55, 56, 57, 63, 64, 65, 119, 120, 128, 262143, 262144, 262145)

failures = []


def check(ok, what):
	if not ok:
		failures.append(what)
		print("FAIL:", what, flush=True)
	return ok


# ---- packages ----

def stage_files(version, plat=PLAT):
	"""{path: (bytes, executable)} of a small package."""
	files = {
		f"bin/janus{EXE}": (JANUS, True),
		f"bin/satdisc{EXE}": (JANUS, True),
		"share/janus/cmake/janus_download.cmake": ((REPO / "tools/janus/janus_download.cmake").read_bytes(), False),
		"share/janus/CHANGELOG.md": (CHANGELOG.encode(), False),
		"share/janus/template/CMakeLists.txt.in": (b"project(@JANUS_PROJECT@)\n", False),
		"share/janus/template/main.c": (MAIN_C.encode(), False),
		"share/janus/template/.claude/skills/janus/SKILL.md": (f"the skill of {version}\n".encode(), False),
		"share/janus/template/.claude/skills/janus/reference/mine.md": (f"reference of {version}\n".encode(), False),
		"share/janus/[Content_Types].xml": (b"<x/>", False),
		"share/cmake-4.2/Help/generator/MSYS Makefiles.rst": (b"a name with a blank, as CMake's", False),
		"sh2eb-elf/include/janus/api.h": (HEADERS[version].encode(), False),
		"share/" + "/".join(["a-long-folder-name-to-pass-windows-260-characters"] * 4) + "/deep.txt": (b"deep", False),
	}
	if version != "0.1.0":
		files[f"share/janus/launcher{EXE}"] = (LAUNCHER, True)
		files["share/janus/template/janus-version.txt.in"] = ((REPO / "sdk/template/janus-version.txt.in").read_bytes(), False)
	if version == NEW:
		files["bin/ninja" + EXE] = (JANUS, True)
		files["share/janus/template/.claude/skills/janus/reference/new.md"] = (b"new\n", False)
	for name in ("CMakeUserPresets.json.in", ".vscode/settings.json.in", ".mcp.json.in"):
		files["share/janus/template/" + name] = ((REPO / "sdk/template" / name).read_bytes(), False)
	for n in LENGTHS:
		files[f"share/lengths/{n}"] = (bytes((i * 7 + n) & 0xFF for i in range(n)), False)
	return files


def write_stage(folder, version, plat=PLAT, files=None):
	"""The package's folder, with its MANIFEST.json; links on the platforms whose packages have them."""
	files = files if files is not None else stage_files(version, plat)
	root = folder / f"janus-{version}-{plat}"
	for rel, (data, executable) in files.items():
		path = root / rel
		long_path(path.parent).mkdir(parents=True, exist_ok=True)
		long_path(path).write_bytes(data)
		if executable:
			os.chmod(long_path(path), 0o755)
	listed = dict(files)
	if os.name != "nt":
		(root / "bin/linked").symlink_to("satdisc")
		os.link(root / "bin/satdisc", root / "bin/second-name")
		listed["bin/linked"] = listed["bin/second-name"] = files[f"bin/satdisc{EXE}"]
	write_manifest(root, version, plat, listed)
	return root


def write_manifest(root, version, plat, listed):
	manifest = {"package": root.name, "version": version, "platform": plat, "commit": "0" * 40, "files": [
		{"path": rel, "component": "test", "size": len(data), "sha256": package.hashlib.sha256(data).hexdigest(),
			"executable": executable} for rel, (data, executable) in listed.items()]}
	(root / "MANIFEST.json").write_text(json.dumps(manifest), encoding="utf-8")


def long_path(path):
	"""Windows' own form of a path over 260 characters, for the test's own reads and writes."""
	return Path("\\\\?\\" + str(path)) if os.name == "nt" and not str(path).startswith("\\\\") else path


def archive_name(version, plat=PLAT):
	return f"janus-{version}-{plat}.{package.PLATFORMS[plat]['archive']}"


def publish(site, version, stage=None, plat=PLAT, archive=None, changelog=CHANGELOG):
	"""A release's files in <site>/download/v<version>, and in latest/download: the package (or the archive given), and
	what release_info.py writes for it."""
	folder = site / "download" / f"v{version}"
	folder.mkdir(parents=True, exist_ok=True)
	path = folder / archive_name(version, plat)
	if archive is not None:
		path.write_bytes(archive)
	else:
		package.make_archive(long_path(stage), path, package.PLATFORMS[plat]["archive"], 1766534400)
	log = site / "changelog.md"
	log.write_text(changelog, encoding="utf-8", newline="\n")
	if archive is None:
		if release_info.main([str(folder), "--changelog", str(log)]) != 0:
			raise SystemExit("release_info.py failed")
	else:
		write_info(folder, version, plat, path)
	latest = site / "latest" / "download"
	shutil.rmtree(latest, ignore_errors=True)
	shutil.copytree(folder, latest)
	return folder


def write_info(folder, version, plat, path, **changed):
	entry = {"platform": plat, **release_info.entry(path), **changed}
	(folder / "janus-release.json").write_text(json.dumps({"version": version, "packages": [entry]}))


# ---- a server on this computer ----

class Site(http.server.SimpleHTTPRequestHandler):
	"""The releases, and for a package's archive what the test asks: half of it, or half and then nothing more."""
	mode = "whole"
	stalled = threading.Event()

	def log_message(self, *args):
		pass

	def do_GET(self):
		path = Path(self.translate_path(self.path))
		if self.mode == "whole" or not path.name.startswith("janus-0") or not path.is_file():
			return super().do_GET()
		data = path.read_bytes()
		self.send_response(200)
		self.send_header("Content-Length", str(len(data)))
		self.end_headers()
		self.wfile.write(data[:len(data) // 2])
		self.wfile.flush()
		if self.mode == "stall":
			self.stalled.set()
			time.sleep(30)
		self.close_connection = True


def serve(site):
	server = http.server.ThreadingHTTPServer(("127.0.0.1", 0), lambda *a: Site(*a, directory=str(site)))
	server.daemon_threads = True
	threading.Thread(target=server.serve_forever, daemon=True).start()
	return server, f"http://127.0.0.1:{server.server_address[1]}"


# ---- running janus ----

def environment(**more):
	env = {k: v for k, v in os.environ.items() if not k.startswith(("JANUS_", "SATURN_"))}
	env["PATH"] = str(Path(CMAKE).parent) + os.pathsep + env.get("PATH", "")
	env.update(more)
	return env


def run(program, *args, cwd=None, **env):
	try:
		return subprocess.run([str(program), *[str(a) for a in args]], cwd=cwd, env=environment(**env), capture_output=True,
			text=True, encoding="utf-8", errors="replace", timeout=RUN_TIMEOUT, stdin=subprocess.DEVNULL)
	except subprocess.TimeoutExpired:
		return subprocess.CompletedProcess(args, -1, "", f"timed out after {RUN_TIMEOUT} s")


def said(r):
	return f"exit {r.returncode}: {r.stdout[-600:]!r} {r.stderr[-600:]!r}"


def tree(root):
	"""{path: bytes, or a link's target} of a folder."""
	found = {}
	for folder, dirs, names in os.walk(long_path(root)):
		for n in names + [d for d in dirs if os.path.islink(os.path.join(folder, d))]:
			p = Path(folder) / n
			found[p.relative_to(long_path(root)).as_posix()] = os.readlink(p) if p.is_symlink() else p.read_bytes()
	return found


def folder_of(version, plat=PLAT):
	return f"janus-{version}-{plat}"


def bin_of(home, version):
	return home / folder_of(version) / "bin" / f"janus{EXE}"


def launcher_of(home, name="janus"):
	return home / "janus-current/bin" / (name + EXE)


def current_of(home):
	path = home / "janus-current/current.txt"
	return path.read_text(encoding="utf-8").split("\n") if path.is_file() else None


def new_home(base, name, *stages, use=None):
	"""A folder with those packages unpacked, and the version <use> made current."""
	home = base / name
	home.mkdir()
	for s in stages:
		shutil.copytree(long_path(s), long_path(home / s.name), symlinks=True)
	if use:
		r = run(bin_of(home, use), "use", use)
		if r.returncode:
			raise SystemExit(f"janus use {use}: {said(r)}")
	return home


def works(home, version, reference, work):
	"""What is wrong with a home whose current version must be <version>, or None: the launcher runs it (a new project
	is made from its own folder), and its files are the package's."""
	project = work / "probe"
	shutil.rmtree(project, ignore_errors=True)
	r = run(launcher_of(home), "new", project)
	if r.returncode:
		return f"the launcher's janus new: {said(r)}"
	presets = json.loads((project / "CMakeUserPresets.json").read_text(encoding="utf-8"))
	want = f"{home.as_posix()}/{folder_of(version)}/share/janus/cmake/sh2eb-elf.cmake"
	got = presets["configurePresets"][0]["toolchainFile"]
	if got != want:
		return f"janus new is {got}'s, not {want}'s"
	if tree(home / folder_of(version)) != reference:
		return f"{folder_of(version)} isn't its package's files"
	return None


# ---- the tests ----

def test_update(base, stages, references, url, site):
	home = new_home(base, "Mi jañus 1", stages[OLD])
	old = bin_of(home, OLD)
	ini = home / folder_of(OLD) / "share/janus/emulator.ini"
	ini.write_text("[bios]\ndefault = ../x.bin\n")

	r = run(old, "update", "--check", "--url", url)
	check(r.returncode == 0 and f"Janus {OLD} -> {NEW}" in r.stdout and "has another name" in r.stdout
		and "First." not in r.stdout and "Not of any release" not in r.stdout, f"update --check: {said(r)}")
	check(not (home / folder_of(NEW)).exists() and current_of(home) is None, "update --check changed something")

	r = run(old, "update", "--url", url)
	check(r.returncode == 0 and "Put this folder on your PATH" in r.stdout, f"update: {said(r)}")
	check(current_of(home) == [folder_of(NEW), folder_of(OLD), ""], f"update: current.txt is {current_of(home)}")
	check(not (home / "janus-current/part").exists(), "update left part/")
	new_ini = home / folder_of(NEW) / "share/janus/emulator.ini"
	check(new_ini.is_file() and new_ini.read_bytes() == ini.read_bytes(), "update didn't bring share/janus/emulator.ini")
	new_ini.unlink()
	ini.unlink()
	for version in (NEW, OLD):
		if version == OLD:
			r = run(launcher_of(home), "rollback")
			check(r.returncode == 0 and f"Janus {OLD} is the current version" in r.stdout, f"rollback: {said(r)}")
		problem = works(home, version, references[version], base)
		check(problem is None, f"after the {'update' if version == NEW else 'rollback'}: {problem}")
	# The launcher of a program only the newer version has, and one's exit code and arguments.
	r = run(launcher_of(home, "ninja"), "--version")
	check(r.returncode == 126 and f"{folder_of(OLD)}, has no" in r.stderr, f"ninja, which {OLD} hasn't: {said(r)}")
	r = run(launcher_of(home, "satdisc"), "a b\\", 'c"d', "ñ")
	check(r.returncode == 2 and "unknown command a b\\" in r.stderr, f"the launcher's arguments: {said(r)}")

	r = run(launcher_of(home), "rollback")
	check(r.returncode == 0 and current_of(home)[0] == folder_of(NEW), f"rollback of a rollback: {said(r)}")
	r = run(launcher_of(home), "update", "--url", url)
	check(r.returncode == 0 and "is the current version and the newest release" in r.stdout, f"update when current: {said(r)}")
	r = run(launcher_of(home), "versions")
	lines = r.stdout.splitlines()
	check(r.returncode == 0 and len(lines) == 2 and OLD in lines[0] and "janus rollback" in lines[0]
		and lines[1].startswith(f"* {NEW}") and "current" in lines[1], f"versions: {said(r)}")
	r = run(launcher_of(home), "use", "0.9.9")
	check(r.returncode == 1 and "janus update --version 0.9.9" in r.stderr, f"use of one that isn't there: {said(r)}")
	r = run(launcher_of(home), "update", "--version", OLD, "--url", url)
	check(r.returncode == 0 and current_of(home)[0] == folder_of(OLD), f"update --version {OLD}: {said(r)}")

	# The whole folder moved: it goes on, with nothing to set again but the PATH.
	moved = base / "otro sitio" / "janus"
	moved.parent.mkdir()
	os.rename(home, moved)
	problem = works(moved, OLD, references[OLD], base)
	check(problem is None, f"moved: {problem}")
	r = run(launcher_of(moved), "rollback")
	check(r.returncode == 0 and works(moved, NEW, references[NEW], base) is None, f"moved, then a rollback: {said(r)}")

	# One from before the launchers and the updater, installed beside (0.1.0): it can be gone to and come back from.
	shutil.copytree(long_path(stages["0.1.0"]), long_path(moved / folder_of("0.1.0")), symlinks=True)
	r = run(launcher_of(moved), "use", "0.1.0")
	problem = works(moved, "0.1.0", references["0.1.0"], base)
	check(r.returncode == 0 and problem is None, f"use 0.1.0: {said(r)}, {problem}")
	# An installed version whose files aren't the package's any more isn't made current.
	victim = moved / folder_of(NEW) / "share/lengths/64"
	victim.write_bytes(victim.read_bytes()[:-1] + b"!")
	r = run(bin_of(moved, OLD), "update", "--url", url)
	check(r.returncode == 1 and "isn't the file its MANIFEST.json says" in r.stderr
		and current_of(moved)[0] == folder_of("0.1.0"), f"update onto a damaged version: {said(r)}")
	# One whose folder was deleted isn't gone back to.
	shutil.rmtree(long_path(moved / folder_of(OLD)))
	(moved / "janus-current/current.txt").write_text(f"{folder_of(NEW)}\n{folder_of(OLD)}\n")
	r = run(launcher_of(moved), "rollback")
	check(r.returncode == 1 and "isn't there any more" in r.stderr and current_of(moved)[0] == folder_of(NEW),
		f"rollback to a deleted version: {said(r)}")


def test_cuts(base, stages, references, url, site):
	for first in (True, False):
		cut, before_rename = 0, 0
		while True:
			cut += 1
			home = new_home(base, "corte", stages[OLD], use=None if first else OLD)
			janus = bin_of(home, OLD) if first else launcher_of(home)
			r = run(janus, "update", "--url", url, JANUS_UPDATE_CUT=str(cut))
			ended = r.returncode == 0
			if not check(ended or r.returncode == CUT_CODE, f"cut {cut}: {said(r)}"):
				return
			state = current_of(home)
			version = NEW if state and state[0] == folder_of(NEW) else OLD
			before_rename += version == OLD
			# Before current.txt is there, the version is the one whose own janus the user runs.
			if state:
				problem = works(home, version, references[version], base)
				check(problem is None, f"cut {cut}, on {version}: {problem}")
			check(tree(home / folder_of(OLD)) == references[OLD], f"cut {cut}: {OLD} changed")
			check(run(bin_of(home, OLD), "--version").returncode == 0, f"cut {cut}: {OLD}'s janus doesn't run")
			unpacked = home / "janus-current/part/x" / folder_of(NEW)
			if (unpacked / "share/lengths/64").is_file():
				# As if the cut had been in the middle of the unpacking.
				(unpacked / "share/lengths/64").write_bytes(b"half")
			# The control: a half version made current must fail works().
			if unpacked.is_dir() and state and cut % 2 == 0:
				os.rename(long_path(unpacked), long_path(home / folder_of(NEW)))
				(home / "janus-current/current.txt").write_text(folder_of(NEW) + "\n")
				check(works(home, NEW, references[NEW], base) is not None, f"control, cut {cut}: a half version works")
				shutil.rmtree(long_path(home / folder_of(NEW)))
				(home / "janus-current/current.txt").write_text(folder_of(OLD) + "\n")
			r = run(janus, "update", "--url", url)
			problem = works(home, NEW, references[NEW], base)
			check(r.returncode == 0 and problem is None and not (home / "janus-current/part").exists(),
				f"cut {cut}, then update: {said(r)}, {problem}")
			if version == OLD or ended:
				r = run(launcher_of(home), "rollback")
				problem = works(home, OLD, references[OLD], base)
				check(r.returncode == 0 and problem is None, f"cut {cut}, update and rollback: {said(r)}, {problem}")
			shutil.rmtree(long_path(home))
			if ended:
				break
		print(f"update_test: {'first' if first else 'later'} update cut at {cut - 1} steps, {before_rename} of them before the "
			"new version is current", flush=True)
		check(cut > 20 and 0 < before_rename < cut, f"only {cut} steps, {before_rename} before")


def test_killed(base, stages, references, url, site):
	home = new_home(base, "matado", stages[OLD], use=OLD)
	Site.mode, _ = "stall", Site.stalled.clear()
	# The version's own janus, so that it is what is killed; on POSIX its cmake lives on for a moment, with the lock.
	p = subprocess.Popen([str(bin_of(home, OLD)), "update", "--url", url], env=environment(), stdout=subprocess.PIPE,
		stderr=subprocess.PIPE)
	check(Site.stalled.wait(60), "the download never began")
	r = run(launcher_of(home), "rollback")
	check(r.returncode == 1 and "another janus is changing" in r.stderr, f"a second janus during an update: {said(r)}")
	p.kill()
	p.communicate()
	Site.mode = "whole"
	check(works(home, OLD, references[OLD], base) is None, "killed in the download: the version before doesn't work")
	for _ in range(80):
		r = run(launcher_of(home), "update", "--url", url)
		if "another janus is changing" not in r.stderr:
			break
		time.sleep(1)
	check(r.returncode == 0 and works(home, NEW, references[NEW], base) is None, f"killed, then update: {said(r)}")


def refused(home, r, what, words, references):
	"""An update that must change nothing and say why."""
	left = [p.name for p in home.iterdir() if p.name not in (folder_of(OLD), "janus-current")]
	check(r.returncode == 1 and words in r.stderr and current_of(home) == [folder_of(OLD), ""] and not left
		and not (home / "janus-current/part").exists() and tree(home / folder_of(OLD)) == references[OLD],
		f"{what}: {said(r)}, current {current_of(home)}, left {left}")


def test_wrong(base, stages, references, url, site):
	"""What was downloaded isn't the release's."""
	home = new_home(base, "malo", stages[OLD], use=OLD)
	janus = launcher_of(home)
	latest, folder = site / "latest/download", site / "download" / f"v{NEW}"
	info = json.loads((latest / "janus-release.json").read_text(encoding="utf-8"))
	name = archive_name(NEW)
	whole = (folder / name).read_bytes()

	Site.mode = "half"
	refused(home, run(janus, "update", "--url", url), "half the package", "", references)
	Site.mode = "whole"
	changed = bytearray(whole)
	changed[len(changed) // 2] ^= 1
	(folder / name).write_bytes(changed)
	refused(home, run(janus, "update", "--url", url), "a byte changed", "isn't the package its release names", references)
	(folder / name).write_bytes(whole + b"\0")
	refused(home, run(janus, "update", "--url", url), "a byte more", "isn't the package its release names", references)
	(folder / name).write_bytes(whole)

	def with_info(**more):
		(latest / "janus-release.json").write_text(json.dumps({**info, **more}))
		return run(janus, "update", "--url", url)
	pack = info["packages"][0]
	refused(home, with_info(version="0.3"), "a version that is none", "isn't a release's", references)
	refused(home, with_info(version="../0.3.0"), "a version with a path", "isn't a release's", references)
	refused(home, with_info(packages=[]), "no package", "has no package for", references)
	refused(home, with_info(packages=[{**pack, "file": "../" + name}]), "a file with a path", "has no package for", references)
	refused(home, with_info(packages=[{**pack, "sha256": "0" * 64}]), "another sum", "isn't the package its release", references)
	refused(home, with_info(packages=[{**pack, "sha256": "0" * 65}]), "a long sum", "has no package for", references)
	refused(home, with_info(packages=[{**pack, "size": -1}]), "a negative size", "has no package for", references)
	refused(home, with_info(packages=[{**pack, "size": "big"}]), "a size that is text", "has no package for", references)
	for text in ("", "{", "[" * 5000, '{"version": "0.3.0"}', "x" * (2 << 20)):
		(latest / "janus-release.json").write_text(text)
		refused(home, run(janus, "update", "--url", url), f"janus-release.json {text[:20]!r}", "isn't a release's", references)
	r = with_info(changelog={"file": "CHANGELOG.md", "size": 3, "sha256": "0" * 64})
	check(r.returncode == 0 and "not shown" in r.stderr and "has another name" in r.stdout and "\x1b" not in r.stdout,
		f"another changelog isn't shown, and the package's is: {said(r)}")
	(latest / "janus-release.json").write_text(json.dumps(info))
	run(janus, "rollback")
	for bad in ("http://example.com/x", "http://127.0.0.1@example.com", "http://127.0.0.1:80@example.com/", "ftp://127.0.0.1/",
			"http://localhost.example.com/", "releases", "https://a b/"):
		r = run(janus, "update", "--url", bad)
		check(r.returncode == 1 and "an address must be" in r.stderr, f"--url {bad}: {said(r)}")
	r = run(janus, "update", "--url", url + "/nowhere")
	check(r.returncode == 1 and "cannot download" in r.stderr, f"an address with nothing: {said(r)}")


def cmake_version():
	r = subprocess.run([CMAKE, "--version"], capture_output=True, text=True, check=True)
	return tuple(int(n) for n in r.stdout.split()[2].split("-")[0].split(".")[:2])


def tar_of(entries, added=()):
	out = io.BytesIO()
	with tarfile.open(fileobj=out, mode="w:xz", format=tarfile.PAX_FORMAT) as t:
		for name, data, kind, link in [*entries, *added]:
			info = tarfile.TarInfo(name)
			info.type, info.linkname, info.mode = kind, link, 0o755
			info.size = len(data) if kind == tarfile.REGTYPE else 0
			t.addfile(info, io.BytesIO(data) if kind == tarfile.REGTYPE else None)
	return out.getvalue()


def zip_of(entries, added=(), system=ZIP_UNIX):
	"""system is the added entries' "version made by": an entry's Unix mode, which is what tells a link and a program,
	counts only with ZIP_UNIX. Python writes the one of the system it runs on, so here it is said; the package's own
	are Unix's, so that on Linux its programs run."""
	out = io.BytesIO()
	with zipfile.ZipFile(out, "w", zipfile.ZIP_DEFLATED) as z:
		for i, (name, data, kind, link) in enumerate([*entries, *added]):
			info = zipfile.ZipInfo("x")
			info.filename = name	# not through ZipInfo's own cleaning of it
			info.create_system = system if i >= len(entries) else ZIP_UNIX
			mode = stat.S_IFLNK if kind == tarfile.SYMTYPE else stat.S_IFREG
			info.external_attr = (mode | 0o755) << 16
			z.writestr(info, link if kind == tarfile.SYMTYPE else data)
	return out.getvalue()


def on_disk(base, but):
	"""{path: what it is} of everything in a folder but one of its folders, links not followed."""
	found, folders = {}, [long_path(base)]
	while folders:
		for e in os.scandir(folders.pop()):
			if Path(e.path) == Path(long_path(but)):
				continue
			s = e.stat(follow_symlinks=False)
			found[e.path] = (s.st_mode, s.st_size, s.st_mtime_ns) if not e.is_dir(follow_symlinks=False) else "a folder"
			if e.is_dir(follow_symlinks=False):
				folders.append(e.path)
	return found


def test_archives(base, stages, references, url, site):
	"""Packages with the release's own sum whose entries aren't a package's. As zip, with those entries made on DOS's
	side of the format and on Unix's, and as tar.xz, on any system: which one a computer's packages are is what the installed
	MANIFEST.json says. After each, nothing may have changed on the disk but in janus-current, and what the listing
	shows is refused before anything is unpacked."""
	regular, sym, hard = tarfile.REGTYPE, tarfile.SYMTYPE, tarfile.LNKTYPE
	outside, whole = base / "outside", base
	outside.mkdir()
	for plat, kind in (("windows-x64", "zip"), ("windows-x64", "Unix's zip"), ("linux-x64", "tar.xz")):
		make = {"zip": functools.partial(zip_of, system=ZIP_DOS), "Unix's zip": zip_of, "tar.xz": tar_of}[kind]
		base = whole / kind.replace("'", "").replace(" ", "-").replace(".", "-")	# a folder of its own for each kind
		base.mkdir()
		top = f"janus-{NEW}-{plat}"
		good = [(f"{top}/{rel}", data, regular, "") for rel, (data, _) in stage_files(NEW, plat).items()]
		manifest = write_stage(base / f"stage-{plat}", NEW, plat) / "MANIFEST.json"
		if os.name != "nt":
			write_manifest(manifest.parent, NEW, plat, stage_files(NEW, plat))	# with no links listed
		good.append((f"{top}/MANIFEST.json", manifest.read_bytes(), regular, ""))
		old = write_stage(base / f"stage-{plat}", OLD, plat)
		home = base / f"archivos-{plat}"
		home.mkdir()
		shutil.copytree(long_path(old), long_path(home / old.name), symlinks=True)
		janus = home / old.name / "bin" / f"janus{EXE}"
		before = tree(home / old.name)
		entry = lambda name, kind=regular, link="": (name, b"out", kind, link)
		absolute = (outside / "abs").as_posix()
		# Where each kind's link is refused. DOS's zip lists it as a file, and it is written as one: the manifest's check.
		unnamed, through, twice = "has files its MANIFEST.json doesn't name", "goes through a link or a file", "a name twice"
		is_link = "an entry is a link"
		links = {"zip": unnamed, "Unix's zip": is_link, "tar.xz": "link points outside"}[kind]
		if kind == "Unix's zip":
			through_link = twice_link = is_link
		else:
			through_link, twice_link = through, twice
		# A tar.xz's may point inside: there it isn't the link that is refused, but what goes through it.
		to_folder, to_file = ("bin", "bin/janus") if kind == "tar.xz" else (outside.as_posix(), absolute)
		cases = [
			("..", [entry(f"../../../{plat}-out")], "isn't a path inside"),
			(".. after the top folder", [entry(f"{top}/../../../../{plat}-out")], "isn't a path inside"),
			("an absolute path", [entry(absolute)], "isn't a path inside"),
			("a second top folder", [entry("janus-0.2.0-other/bin/janus")], "outside the package's folder"),
			("a file beside the top folder", [entry(f"{top}x")], "outside the package's folder"),
			("a file named as the top folder", [entry(top)], "outside the package's folder"),
			("a device's stream", [entry(f"{top}/bin/janus:x")], "isn't a path inside"),
			("a blank at a name's end", [entry(f"{top}/a /b")], "isn't a path inside"),
			("a blank at its start", [entry(f"{top}/ a")], "isn't a path inside"),
			("a name with an arrow", [entry(f"{top}/a -> b")], "isn't a path inside"),
			("a name with a link's words", [entry(f"{top}/a link to {top}/bin")], "doesn't name"),
			("a line break", [entry(f"{top}/a\n{top}/b")], ""),
			("a letter outside ASCII", [entry(f"{top}/ñ")], "isn't a path inside"),
			("one file more than the manifest's", [entry(f"{top}/bin/more")], unnamed),
			("a link outside", [entry(f"{top}/l", sym, "../../x")], links),
			("an absolute link", [entry(f"{top}/l", sym, absolute)], links),
			("a file under a file", [entry(f"{top}/bin/janus{EXE}/x")], through),
			("a file under a link", [entry(f"{top}/Dir", sym, to_folder), entry(f"{top}/Dir/x")], through_link),
			("a file under a link in other case", [entry(f"{top}/Dir", sym, to_folder), entry(f"{top}/dir/x")], through_link),
			("a name twice", [entry(f"{top}/bin/janus{EXE}")], twice),
			("a link and a file with its name", [entry(f"{top}/l", sym, to_file), entry(f"{top}/l")], twice_link),
			("a link and a file with its name in other case", [entry(f"{top}/l", sym, to_file), entry(f"{top}/L")], twice_link),
		]
		if plat == "windows-x64":
			cases.append(("a link", [entry(f"{top}/l", sym, "bin/janus")], links))
		else:
			cases += [
				("a second name of a file outside", [entry(f"{top}/l", hard, absolute)], "link points outside"),
				("a second name of a file that isn't there", [entry(f"{top}/l", hard, f"{top}/none")], "link points outside"),
				("a link with a blank", [entry(f"{top}/a b", sym, "bin")], "can't be read"),
				("a link to a name with a blank", [entry(f"{top}/l", sym, "a b")], "link points outside"),
				("a pipe", [entry(f"{top}/p", tarfile.FIFOTYPE)], "neither a file"),
			]
		if os.name == "nt":
			cases.append(("a backslash", [entry(f"{top}/..\\..\\{plat}-out")], "isn't a path inside"))
		for what, more, words in cases:
			publish(site, NEW, plat=plat, archive=make(good, more))
			was = on_disk(whole, home / "janus-current")
			r = run(janus, "update", "--url", url)
			now = on_disk(whole, home / "janus-current")
			check(r.returncode == 1 and words in r.stderr and {p.name for p in home.iterdir()} == {"janus-current", old.name}
				and not (home / "janus-current/current.txt").exists() and tree(home / old.name) == before
				and not list(base.rglob(f"{plat}-out")), f"{kind}, {what}: {said(r)}")
			check(now == was, f"{kind}, {what}: written outside: {sorted(set(now.items()) ^ set(was.items()))[:4]}")
			# "": a name of two lines, which a system may list in another way.
			if words:
				check(("unpacking" in r.stdout) == ("doesn't name" in words), f"{kind}, {what}: unpacked, or not: {said(r)}")
		# A file changed, or missing, inside an archive whose own sum is right.
		for what, entries, words in (("a file changed", [(n, d + b"!", k, l) if n.endswith("api.h") else (n, d, k, l)
				for n, d, k, l in good], "isn't the file its MANIFEST.json says"),
				("a file missing", [e for e in good if not e[0].endswith("api.h")], "is missing"),
				("no manifest", good[:-1], "has no MANIFEST.json"),
				("nothing", [], "")):
			publish(site, NEW, plat=plat, archive=make(entries))
			r = run(janus, "update", "--url", url)
			check(r.returncode == 1 and words in r.stderr and not (home / top).exists(), f"{kind}, {what}: {said(r)}")
		publish(site, NEW, plat=plat, archive=b"not an archive")
		r = run(janus, "update", "--url", url)
		check(r.returncode == 1 and "can't be read" in r.stderr, f"{kind}, no archive: {said(r)}")
		# The same without what was added is taken: what was refused is what the cases added.
		publish(site, NEW, plat=plat, archive=make(good))
		r = run(janus, "update", "--url", url)
		check(r.returncode == 0 and (home / top / "bin").is_dir(), f"{kind}, the good one: {said(r)}")
		# The control: cmake alone writes the first case outside the folder it unpacks in, up to 4.2. From 4.3 it refuses
		# a '..' and an absolute path itself (its release notes), and janus's own check still covers the older ones.
		inner = base / f"control-{plat}/a/b/c"
		inner.mkdir(parents=True)
		bad = base / f"control-{plat}" / ("x.tar.xz" if kind == "tar.xz" else "x.zip")
		bad.write_bytes(make([entry(f"../../{plat}-out")]))
		subprocess.run([CMAKE, "-E", "tar", "xf", str(bad)], cwd=inner, capture_output=True)
		wrote = (base / f"control-{plat}/a/{plat}-out").is_file()
		check(wrote == (cmake_version() < (4, 3)), f"control: cmake -E tar {'wrote' if wrote else 'kept'} the '..' of the "
			f"{kind} {'outside' if wrote else 'inside'}, and its version says otherwise")
		# And, on Linux and macOS, goes through a link its listing tells: what "a file under a link" stops. Windows has
		# links only for who may make them, so nothing is asked of it.
		if os.name != "nt" and kind != "zip":
			bad.write_bytes(make([entry(f"{top}/Dir", sym, outside.as_posix()), entry(f"{top}/Dir/x")]))
			subprocess.run([CMAKE, "-E", "tar", "xf", str(bad)], cwd=inner, capture_output=True)
			check((outside / "x").is_file(), f"control: cmake -E tar didn't go through the {kind}'s link")
			(outside / "x").unlink(missing_ok=True)


def test_offline(base, stages, references, url, site):
	home = new_home(base, "sin red", stages[OLD], use=OLD)
	janus = launcher_of(home)
	folder = base / "bajado ñ"
	folder.mkdir()
	name = archive_name(NEW)
	shutil.copy2(site / "download" / f"v{NEW}" / name, folder)
	given = folder / name
	good = package.sha256(given)
	refused(home, run(janus, "update", "--from", given), "--from with no sum", "to check it by", references)
	refused(home, run(janus, "update", "--from", given, "--sha256", "0" * 64), "--from with another sum",
		"isn't the package its release names", references)
	r = run(janus, "update", "--from", given, "--sha256", "12")
	check(r.returncode == 2, f"--sha256 12: {said(r)}")
	r = run(janus, "update", "--from", name, "--sha256", good.upper(), cwd=folder)
	check(r.returncode == 0 and works(home, NEW, references[NEW], base) is None and "has another name" in r.stdout,
		f"--from with its sum: {said(r)}")
	run(janus, "rollback")
	shutil.rmtree(long_path(home / folder_of(NEW)))
	shutil.copy2(site / "download" / f"v{NEW}" / "janus-release.json", folder)
	r = run(janus, "update", "--from", given, JANUS_UPDATE_URL="http://127.0.0.1:1")
	check(r.returncode == 0 and works(home, NEW, references[NEW], base) is None, f"--from with janus-release.json: {said(r)}")
	other = folder / "janus-0.3.0-other.zip"
	other.write_bytes(b"x")
	r = run(janus, "update", "--from", other)
	check(r.returncode == 1 and "isn't a package for this computer" in r.stderr, f"--from another computer's: {said(r)}")


def test_project(base, stages, references, url, site):
	home = new_home(base, "con proyecto", stages[OLD], stages[NEW], use=OLD)
	janus = launcher_of(home)
	project = base / "mi-juego"
	r = run(janus, "new", project)
	machine = ("CMakeUserPresets.json", ".vscode/settings.json", ".mcp.json")
	old_root, new_root = (f"{home.as_posix()}/{folder_of(v)}" for v in (OLD, NEW))
	check(r.returncode == 0 and (project / "janus-version.txt").read_bytes() == OLD.encode() + b"\n", f"new: {said(r)}")

	def on(folder, version):
		texts = [(folder / f).read_text(encoding="utf-8") for f in machine]
		root, other = (new_root, old_root) if version == NEW else (old_root, new_root)
		return (folder / "janus-version.txt").read_text() == version + "\n" and all(root in t and other not in t for t in texts)
	check(on(project, OLD), "new: the project's files aren't on the version that made it")

	# The current version goes on, and the project stays: its version's janus runs its commands.
	run(janus, "use", NEW)
	(project / "emulator.ini").write_text("[bios]\ndefault = x.bin\n")
	(project / "a.cue").write_text("")
	for args in (("run", project, "--disc", project / "a.cue"), ("run", "--disc", "a.cue")):
		r = run(janus, *args, cwd=project)
		check(r.returncode == 2 and f"no headless at {old_root}/bin/" in r.stderr, f"run in a pinned project: {said(r)}")
	(project / "janus-version.txt").write_text("0.2.7\n")
	r = run(janus, "run", project)
	check(r.returncode == 2 and "janus update --version 0.2.7" in r.stderr, f"pinned to one that isn't there: {said(r)}")
	(project / "janus-version.txt").write_text("../0.2.0\n")
	r = run(janus, "run", project)
	check(r.returncode == 2 and "doesn't hold a version" in r.stderr, f"pinned to a path: {said(r)}")
	(project / "janus-version.txt").write_text(OLD + "\n")

	# migrate, first without writing.
	(project / "src").mkdir()
	(project / "src/deep.cpp").write_text("int f() { return old_function(LID_SIZE); }\r\n", newline="")
	# Enough files that a disk's own order is their names' by no chance (#1271).
	many = [f"src/p{n:02}.c" for n in range(16)]
	for f in reversed(many):
		(project / f).write_text("int p = LID_SIZE;\n")
	(project / "build/old.c").parent.mkdir()
	(project / "build/old.c").write_text("old_function")
	mine = project / ".claude/skills/janus/reference/mine.md"
	mine.write_text("changed by me\n")
	before = tree(project)
	r = run(janus, "migrate", "--dry-run", cwd=project)
	check(r.returncode == 0 and tree(project) == before, f"migrate --dry-run changed files: {said(r)}")
	dry = r.stdout
	r = run(janus, "migrate", project)
	out = r.stdout
	check(r.returncode == 0 and on(project, NEW), f"migrate: {said(r)}")
	check((project / "main.c").read_text() == MAIN_C_NEW, f"migrate: main.c is {(project / 'main.c').read_text()}")
	check((project / "src/deep.cpp").read_bytes() == b"int f() { return new_function(LID_SIZE); }\r\n", "migrate: src/deep.cpp")
	check((project / "build/old.c").read_text() == "old_function", "migrate wrote in build/")
	by_hand, _, to_read = out.partition("Still there, but not as it was")
	for text in (out, dry):
		check("main.c:9: old_function is now new_function" in text and "3 names written anew, 1 changes to make by hand, 1 to read"
			in text, f"migrate's counts: {text}")
	in_order = "LID_SIZE: main.c:8 src/deep.cpp:1 " + " ".join(f"{f}:1" for f in many[:6]) + " and 10 more"
	check(in_order in by_hand and "lid: main.c:8 main.c:10" in by_hand and "counter:" not in out,
		f"migrate's list by hand: {by_hand}")
	check("kept_function: main.c:10" in to_read and "LID_SIZE" not in to_read, f"migrate's list to read: {to_read}")
	skill = project / ".claude/skills/janus"
	check((skill / "SKILL.md").read_text() == f"the skill of {NEW}\n" and (skill / "reference/new.md").is_file()
		and mine.read_text() == "changed by me\n" and "mine.md left as it is" in out, f"migrate's skill: {out}")
	before = tree(project)
	r = run(janus, "migrate", project)
	check(r.returncode == 0 and tree(project) == before, f"migrate again: {said(r)}")

	# Back to the version before, and a project that comes without this computer's files.
	r = run(janus, "pin", OLD, project)
	check(r.returncode == 0 and on(project, OLD), f"pin {OLD}: {said(r)}")
	for f in machine:
		(project / f).unlink()
	r = run(janus, "pin", cwd=project)
	check(r.returncode == 0 and on(project, OLD), f"pin of a clone: {said(r)}")
	r = run(janus, "pin", "0.9.9", project)
	check(r.returncode == 1 and on(project, OLD), f"pin to one that isn't there: {said(r)}")
	# One made before janus-version.txt was: its presets say the version.
	(project / "janus-version.txt").unlink()
	r = run(janus, "migrate", project)
	check(r.returncode == 0 and f"Janus {OLD} -> {NEW}" in r.stdout and on(project, NEW), f"migrate with no version file: {said(r)}")
	r = run(bin_of(home, OLD), "migrate", project)
	check(r.returncode == 1 and "newer than this one" in r.stderr and on(project, NEW), f"migrate backwards: {said(r)}")
	r = run(janus, "migrate", base)
	check(r.returncode == 1 and "no CMakeLists.txt" in r.stderr, f"migrate of no project: {said(r)}")


TESTS = [test_update, test_cuts, test_killed, test_wrong, test_offline, test_project, test_archives]


def main():
	global JANUS, LAUNCHER, CMAKE
	ap = argparse.ArgumentParser()
	ap.add_argument("janus", type=Path)
	ap.add_argument("launcher", type=Path)
	ap.add_argument("--cmake", default=os.environ.get("CMAKE") or shutil.which("cmake"))
	ap.add_argument("--only", default="")
	args = ap.parse_args()
	JANUS, LAUNCHER, CMAKE = args.janus.read_bytes(), args.launcher.read_bytes(), args.cmake
	with tempfile.TemporaryDirectory(prefix="janus-update-", ignore_cleanup_errors=True) as tmp:
		base = Path(tmp).resolve()
		site = base / "site"
		site.mkdir()
		stages = {v: write_stage(base / "stages", v) for v in ("0.1.0", OLD, NEW)}
		references = {v: tree(s) for v, s in stages.items()}
		publish(site, OLD, stages[OLD])
		publish(site, NEW, stages[NEW])
		server, url = serve(site)
		for test in TESTS:
			if args.only not in test.__name__:
				continue
			start = time.monotonic()
			work = base / test.__name__
			work.mkdir()
			test(work, stages, references, url, site)
			print(f"update_test: {test.__name__} {time.monotonic() - start:.1f} s", flush=True)
		server.shutdown()
		for folder, _, names in os.walk(long_path(base)):
			for n in names:
				# git and some of the packages' files are read-only on Windows, which stops the cleaning.
				os.chmod(os.path.join(folder, n), 0o666)
	print(f"update_test: {len(failures)} failures" if failures else "update_test: all checks pass")
	return 1 if failures else 0


if __name__ == "__main__":
	sys.exit(main())
