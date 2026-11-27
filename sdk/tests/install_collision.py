#!/usr/bin/env python3
"""
Name:         install_collision.py
Description:  An install of Janus into a copy of the toolchain's own folder overwrites none of the toolchain's
              files, and a program built there with the toolchain's -specs=picolibc.specs still starts with
              picolibc's crt0 (#191).
Version:      0.1.0
Created:      27-11-2026
Modified:     27-11-2026
Author:       Sebastian Toyos

Why a copy of the toolchain: sdk/README.md says to install Janus into the toolchain's own folder, where
libyaul installs itself too, and an install there writes beside picolibc's and GCC's files. Until #191 the
stage's start file was sh2eb-elf/lib/crt0.o, picolibc's own name, so the install replaced picolibc's, and a
program linked with -specs=picolibc.specs (one without Janus, or a check of picolibc) started with Janus's,
which jumps to __sys_init. The copy is the folder the README names, with nothing of the machine's toolchain
changed.

    py sdk/tests/install_collision.py <repository's build of the sdk> [--tools <build of tools/>] [--keep <folder>] [--control crt0]

The toolchain is the reference's SATURN_TOOLCHAIN (its CMakeCache.txt). The host tools install into the same
folder, as the README's second cmake --install does: from --tools, or else from the reference's
SATURN_HOST_TOOLS when that folder is a build with an install (cmake_install.cmake). The cmake to run is the
one that configured the reference (its CMAKE_COMMAND); CMAKE in the environment overrides it.

What it checks:
    a. no file the install writes (cmake --install's "Installing:" and "Up-to-date:" lines) has the path of a
       file of the toolchain, compared without case, since Windows and macOS don't tell the case apart; and
       no file of the toolchain has other bytes after the install than before it. A folder both use
       (sh2eb-elf/lib/ldscripts) is no collision.
    b. a C program linked by the copy's gcc with -specs=picolibc.specs and nothing of Janus's starts with
       picolibc's crt0: the start file gcc finds (-print-file-name=crt0.o) is the copy's sh2eb-elf/lib/crt0.o,
       with the bytes of the toolchain's own, and the program's entry address falls in a section the map
       says comes from that file.

--control crt0 copies the installed Janus start file over the copy's sh2eb-elf/lib/crt0.o after the install,
as every install did before #191: the run must FAIL at a. on sh2eb-elf/lib/crt0.o and at b.
"""

import hashlib
import os
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

import buildlog

# Janus's start file in an install, beside picolibc's crt0.o (#191), as janus-main.specs' startfile names it.
JANUS_START = "sh2eb-elf/lib/janus-crt0.o"
# picolibc's start file, as picolibc.specs' startfile names it (crt0%O%s) with no --crt0= option.
PICOLIBC_START = "sh2eb-elf/lib/crt0.o"

PROGRAM = """\
int main(void)
{
\treturn 0;
}
"""

# A line of a GNU ld map that places an input section: its name (or the name alone on the line before, when it
# is too long), its address, its size and the file it comes from.
MAP_INPUT = re.compile(r"^ (\S+)?\s+0x([0-9a-fA-F]+)\s+0x([0-9a-fA-F]+)\s+(\S.*\S|\S)\s*$")
# readelf -h's entry line.
ENTRY = re.compile(r"Entry point address:\s+0x([0-9a-fA-F]+)")
# cmake --install's line for each file it writes.
INSTALLED = re.compile(r"^-- (?:Installing|Up-to-date): (.+?)\s*$")

CONTROLS = ("crt0",)


def read_cache(cache):
	"""The entries of a CMakeCache.txt as a dict, skipping comment lines."""
	entries = {}
	for line in cache.read_text(encoding="utf-8", errors="replace").splitlines():
		if line.startswith("#") or line.startswith("//"):
			continue
		if "=" not in line or ":" not in line.split("=", 1)[0]:
			continue
		name, value = line.split("=", 1)
		entries[name.split(":", 1)[0]] = value
	return entries


def digest(path):
	"""The SHA-256 of a file's bytes."""
	h = hashlib.sha256()
	with open(path, "rb") as f:
		for block in iter(lambda: f.read(1 << 20), b""):
			h.update(block)
	return h.hexdigest()


def listing(root):
	"""Every file under root (a link as the file it is, not followed): its path relative to root with / as the
	separator -> its SHA-256, or the link's target for a link."""
	files = {}
	for dirpath, dirnames, filenames in os.walk(root):
		for name in filenames + [d for d in dirnames if os.path.islink(os.path.join(dirpath, d))]:
			path = os.path.join(dirpath, name)
			rel = Path(os.path.relpath(path, root)).as_posix()
			files[rel] = "link:" + os.readlink(path) if os.path.islink(path) else digest(path)
	return files


def same_path(a, b):
	"""Whether two paths name the same file, as the file system compares them."""
	return os.path.normcase(os.path.realpath(a)) == os.path.normcase(os.path.realpath(b))


def run(cmd, failures):
	"""Runs cmd; on a failure appends its message to failures and returns None."""
	r = subprocess.run([str(c) for c in cmd], capture_output=True, text=True)
	if r.returncode:
		failures.append(buildlog.command_failure([str(c) for c in cmd], r))
		return None
	return r


def entry_object(map_text, entry):
	"""The file the map's input section holding the address entry comes from, or None."""
	pending = None
	for line in map_text.splitlines():
		m = MAP_INPUT.match(line)
		if m is None:
			# A long section name stands alone on its line, and its address, size and file follow on the next.
			alone = re.match(r"^ (\S+)\s*$", line)
			pending = alone.group(1) if alone else None
			continue
		size = int(m.group(3), 16)
		address = int(m.group(2), 16)
		if (m.group(1) or pending) and size and address <= entry < address + size:
			return m.group(4)
		pending = None
	return None


def main():
	args = sys.argv[1:]
	options = {}
	for flag in ("--tools", "--keep", "--control"):
		if flag in args:
			i = args.index(flag)
			if i + 1 >= len(args):
				print(f"{flag} needs a value")
				return 2
			options[flag] = args[i + 1]
			del args[i:i + 2]
	usage = (f"usage: {sys.argv[0]} <repository's build of the sdk> [--tools <build of tools/>] [--keep <folder>]"
		f" [--control {'|'.join(CONTROLS)}]")
	control = options.get("--control")
	if len(args) != 1 or (control is not None and control not in CONTROLS):
		print(usage)
		return 2

	build = Path(args[0]).resolve()
	cache = build / "CMakeCache.txt"
	if not cache.is_file():
		print(f"not found: {cache}")
		return 1
	entries = read_cache(cache)
	toolchain = entries.get("SATURN_TOOLCHAIN")
	if not toolchain or not Path(toolchain).is_dir():
		print(f"FAIL: SATURN_TOOLCHAIN in {cache} is not a folder: {toolchain!r}")
		return 1
	toolchain = Path(toolchain)
	exe = ".exe" if os.name == "nt" else ""
	cmake = os.environ.get("CMAKE") or entries.get("CMAKE_COMMAND") or "cmake"

	tools = options.get("--tools")
	if tools is None and entries.get("SATURN_HOST_TOOLS"):
		if (Path(entries["SATURN_HOST_TOOLS"]) / "cmake_install.cmake").is_file():
			tools = entries["SATURN_HOST_TOOLS"]
	if tools is not None and not (Path(tools) / "cmake_install.cmake").is_file():
		print(f"not found: {Path(tools) / 'cmake_install.cmake'}")
		return 1

	base = Path(options["--keep"]).resolve() if "--keep" in options else Path(tempfile.mkdtemp(prefix="janus-collide-"))
	base.mkdir(parents=True, exist_ok=True)
	prefix = base / "toolchain"
	if prefix.exists():
		print(f"{prefix} already exists")
		return 1
	try:
		# symlinks=True: a Linux or macOS toolchain's links stay links, as an install would find them.
		shutil.copytree(toolchain, prefix, symlinks=True)
		before = listing(prefix)
		print(f"install_collision: {len(before)} files in a copy of {toolchain}")

		failures = []
		written = []
		installs = [[cmake, "--install", build, "--prefix", prefix]]
		if tools is not None:
			installs.append([cmake, "--install", tools, "--config", "Release", "--prefix", prefix])
		else:
			print("install_collision: no build of tools/ (--tools, or SATURN_HOST_TOOLS with an install): only the sdk installed")
		for cmd in installs:
			r = run(cmd, failures)
			if r is None:
				print("\n".join(failures))
				return 1
			for line in r.stdout.splitlines():
				m = INSTALLED.match(line)
				if m:
					written.append(Path(os.path.relpath(m.group(1), prefix)).as_posix())
		print(f"install_collision: the install wrote {len(written)} files")

		if control == "crt0":
			janus_start = prefix / JANUS_START
			if not janus_start.is_file():
				print(f"FAIL: control: the install has no {JANUS_START}")
				return 1
			shutil.copyfile(janus_start, prefix / PICOLIBC_START)
			print(f"install_collision: control crt0: {JANUS_START} copied over {PICOLIBC_START}")

		# a. The toolchain's files: none written by the install, none changed.
		toolchain_files = {rel.casefold(): rel for rel in before}
		after = listing(prefix)
		collided = sorted({toolchain_files[rel.casefold()] for rel in written if rel.casefold() in toolchain_files})
		changed = sorted(rel for rel, h in before.items() if after.get(rel) != h)
		for rel in collided:
			print(f"FAIL: a. the install writes the toolchain's {rel}")
		for rel in changed:
			if rel not in collided:
				print(f"FAIL: a. the toolchain's {rel} has other bytes after the install")
		if not collided and not changed:
			print(f"a. ok: the install's {len(written)} files overwrite none of the toolchain's {len(before)}")

		# b. A program of picolibc alone starts with picolibc's crt0.
		gcc = prefix / "bin" / f"sh2eb-elf-gcc{exe}"
		readelf = prefix / "bin" / f"sh2eb-elf-readelf{exe}"
		work = base / "picolibc"
		work.mkdir()
		(work / "main.c").write_text(PROGRAM, encoding="utf-8")
		b_failed = False
		r = run([gcc, "-specs=picolibc.specs", "-print-file-name=crt0.o"], failures)
		found = r.stdout.strip() if r else ""
		if not found or not same_path(found, prefix / PICOLIBC_START):
			print(f"FAIL: b. gcc -specs=picolibc.specs finds crt0.o at {found!r}, not {prefix / PICOLIBC_START}")
			b_failed = True
		elif digest(found) != digest(toolchain / PICOLIBC_START):
			print(f"FAIL: b. the crt0.o gcc -specs=picolibc.specs finds is not the toolchain's {PICOLIBC_START}")
			b_failed = True
		elf = work / "main.elf"
		link = [gcc, "-specs=picolibc.specs", "-o", elf, work / "main.c", f"-Wl,-Map={work / 'main.map'}"]
		if run(link, failures) is None:
			print(f"FAIL: b. a program of picolibc alone doesn't link with -specs=picolibc.specs:\n{failures.pop()}")
			b_failed = True
		else:
			r = run([readelf, "-h", elf], failures)
			m = ENTRY.search(r.stdout) if r else None
			start = entry_object((work / "main.map").read_text(encoding="utf-8", errors="replace"),
				int(m.group(1), 16)) if m else None
			if start is None:
				print(f"FAIL: b. no input section of the map holds the program's entry")
				b_failed = True
			elif not same_path(start, prefix / PICOLIBC_START):
				print(f"FAIL: b. the program's entry 0x{int(m.group(1), 16):X} is in {start}, not picolibc's crt0.o")
				b_failed = True
			elif not b_failed:
				print(f"b. ok: the program's entry 0x{int(m.group(1), 16):X} is in picolibc's crt0.o")
		for failure in failures:
			print(failure)
		if collided or changed or b_failed or failures:
			return 1
		print("install_collision: ok")
		return 0
	finally:
		if "--keep" not in options:
			shutil.rmtree(base, ignore_errors=True)


if __name__ == "__main__":
	sys.exit(main())
