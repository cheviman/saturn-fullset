#!/usr/bin/env python3
"""
Name:         release.py
Description:  janus release (#440) on a project made by an installed Janus's janus new: the fresh project becomes a
              release whose image runs to the project's expected frame; a project whose frame changed doesn't, and
              leaves the earlier release as it was. With --boot, what the console's BIOS does with a disc that breaks
              each requirement that is the BIOS's own.
Version:      0.1.0
Created:      26-12-2026
Modified:     26-12-2026
Author:       Sebastian Toyos

    py sdk/tests/release.py <installed Janus> <emulator.ini> [--boot] [--keep <folder>]

The emulator.ini is janus check's: [emulator] native and [bios]. CMAKE in the environment picks the cmake to run
(default: the one on PATH).

What janus release says of a broken disc is tools/tests/release_test.py's, which needs no Saturn toolchain and no BIOS.
This one is about the console's side: --boot patches the release's image one field at a time and runs it. A disc the
BIOS starts shows the project's frame, dot for dot; one it refuses doesn't. Each field janus release leaves out because
the BIOS doesn't look at it (REFUSED False) is there too: they are the control of the others, and the day one of them
stops booting, it is a requirement. About a minute a disc.
"""

import hashlib
import json
import os
import re
import shutil
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

import buildlog
import framecheck

OLD_LINE = '"Hello, world!"'
NEW_LINE = '"Hello, Saturn!"'
NOTE = "janus-release.txt"

SECTOR = 2048
# The IP.BIN's fields, as sdk/janus/libjanus/ip/ip.sx lays them out.
AREAS, IP_SIZE, STACK_MASTER, STACK_SLAVE, LOAD_ADDRESS, LOAD_SIZE = 0x40, 0xE0, 0xE4, 0xEC, 0xF0, 0xF4
SECURITY, SECURITY_END, AREA_CODES, AREA_CODE_SIZE = 0x100, 0xE00, 0xE00, 0x20
# ISO 9660's: the volume descriptor's sector, the root's record in it, and a record's fields.
VOLUME, ROOT_RECORD, RECORD_EXTENT, RECORD_SIZE, RECORD_NAME = 16, 156, 6, 14, 33


def run(cmd, cwd):
	return subprocess.run([str(c) for c in cmd], cwd=cwd, capture_output=True, text=True)


def sha256(path):
	return hashlib.sha256(path.read_bytes()).hexdigest()


def tree(folder):
	"""Every file of a folder and its sum, to say whether anything in it changed."""
	return {p.relative_to(folder).as_posix(): sha256(p) for p in sorted(folder.rglob("*")) if p.is_file()}


def note_errors(release):
	"""What the note says of the files against the files."""
	said = dict(reversed(m.groups()) for m in re.finditer(r"^([0-9a-f]{64})  (\S.*)$", (release / NOTE).read_text(encoding="utf-8"),
		re.M))
	there = {name: total for name, total in tree(release).items() if name != NOTE}
	return [] if said == there else [f"{NOTE} names {sorted(said)}, the folder has {sorted(there)}, or a sum differs"]


def patches(iso):
	"""[(what, whether the BIOS refuses it, [(offset, bytes)])]"""
	word = lambda at, value: (at, struct.pack(">I", value))
	flipped = lambda at: (at, bytes([iso[at] ^ 1]))
	field = iso[AREAS:AREAS + 10]
	root = struct.unpack_from(">I", iso, VOLUME * SECTOR + ROOT_RECORD + RECORD_EXTENT)[0] * SECTOR
	# "." and ".." come before the root's first two files.
	records = [root]
	for _ in range(3):
		records.append(records[-1] + iso[records[-1]])
	first, second = records[2:4]
	where = slice(2, RECORD_SIZE + 4)	# both halves of the place and of the size
	return [
		("hardware-id: its first character", True, [(0, b"X")]),
		("security: one bit", True, [flipped(SECURITY)]),
		("security: its last byte, one bit", True, [flipped(SECURITY_END - 1)]),
		("area: no symbol", True, [(AREAS, b" " * len(field))]),
		("area: every code, one bit", True, [flipped(AREA_CODES + i * AREA_CODE_SIZE) for i in range(8)]),
		("ip-size: 10000H", True, [word(IP_SIZE, 0x10000)]),
		("load-address: 0", True, [word(LOAD_ADDRESS, 0)]),
		("load-address: 06003000H", True, [word(LOAD_ADDRESS, 0x06003000)]),
		("first-file: the second file's place in the first entry", True,
			[(first + where.start, iso[second:second + where.stop][where]), (second + where.start, iso[first:first + where.stop][where])]),
		("not asked: the program's name", False, [(first + RECORD_NAME, b"Q")]),
		("not asked: the size to read, 2048 bytes", False, [word(LOAD_SIZE, 2048)]),
		("not asked: both stacks at 0", False, [word(STACK_MASTER, 0), word(STACK_SLAVE, 0)]),
		("not asked: an IP.BIN of 0 bytes", False, [word(IP_SIZE, 0)]),
		("not asked: the maker", False, [(0x10, b"XXXX XX XXXXXX-X")]),
		("not asked: the product, the version, the date and the device", False, [(0x20, b"?" * 0x20)]),
		("not asked: the peripherals and the title", False, [(0x50, b" " * 0x80)]),
	]


def boot(janus, ini, project, release, expected):
	"""The release's image with each patch, run to the project's frame. How many the BIOS did something else with."""
	name = project.name
	iso = (release / "disc" / f"{name}.iso").read_bytes()
	folder = project / "build" / "boot"
	folder.mkdir(parents=True, exist_ok=True)
	shutil.copyfile(release / "disc" / f"{name}.cue", folder / f"{name}.cue")
	frame = folder / "frame.png"
	count = json.loads((project / "check" / "expected.json").read_text(encoding="utf-8"))["frames"]
	wrong = 0
	for what, refused, changes in [("the release's own", False, [])] + patches(iso):
		image = bytearray(iso)
		for at, data in changes:
			image[at:at + len(data)] = data
		(folder / f"{name}.iso").write_bytes(image)
		frame.unlink(missing_ok=True)
		r = run([janus, "run", "--config", ini, "--disc", folder / f"{name}.cue", "--frames", count, "--png", frame], project)
		if not frame.is_file():
			print("FAIL: " + buildlog.command_failure([janus, "run"], r))
			return wrong + 1
		starts = framecheck.read_rgba(frame) == expected
		ok = starts != refused
		wrong += not ok
		print(f"{'ok  ' if ok else 'FAIL'} {what}: the BIOS {'starts' if starts else 'does not start'} the program", flush=True)
	return wrong


def main():
	args = sys.argv[1:]
	keep, with_boot = None, "--boot" in args
	args = [a for a in args if a != "--boot"]
	if "--keep" in args:
		i = args.index("--keep")
		if i + 1 >= len(args):
			print("--keep needs a folder")
			return 2
		keep = Path(args[i + 1]).resolve()
		del args[i:i + 2]
	if len(args) != 2:
		print(f"usage: {sys.argv[0]} <installed Janus> <emulator.ini> [--boot] [--keep <folder>]")
		return 2
	prefix, ini = Path(args[0]).resolve(), Path(args[1]).resolve()
	janus = prefix / "bin" / ("janus.exe" if os.name == "nt" else "janus")
	for path in (janus, ini):
		if not path.is_file():
			print(f"not found: {path}")
			return 1
	cmake = os.environ.get("CMAKE")
	if cmake:
		# janus release takes the cmake beside it, the project's or PATH's.
		os.environ["PATH"] = str(Path(cmake).parent) + os.pathsep + os.environ["PATH"]

	base = keep if keep else Path(tempfile.mkdtemp(prefix="janus-release-"))
	base.mkdir(parents=True, exist_ok=True)
	project = base / "newgame"
	if project.exists():
		print(f"{project} already exists")
		return 1
	command = [janus, "release", "--config", ini]
	try:
		r = run([janus, "new", project], base)
		if r.returncode:
			print(buildlog.command_failure([janus, "new"], r))
			return 1

		# From nothing: configured, built, checked, run and written by the one command.
		r = run(command, project)
		release = project / "release" / project.name
		card = release / "saroo" / "ISO" / project.name
		if r.returncode != 0 or not (release / NOTE).is_file():
			print("FAIL: a fresh project doesn't become a release\n" + buildlog.command_failure(command, r))
			return 1
		kept = len(re.findall(r"^ok    ", r.stdout, re.M))
		asked = len(re.findall(r"^\S+: ", run([janus, "release", "--list"], base).stdout, re.M))
		built = project / "build" / "saturn"
		names = [f"{project.name}.cue", f"{project.name}.iso"]
		errors = note_errors(release)
		for folder in (release / "disc", card):
			errors += [f"{folder / n} isn't the build's" for n in names if not (folder / n).is_file()
				or sha256(folder / n) != sha256(built / n)]
		if kept != asked or not asked:
			errors.append(f"{kept} requirements kept of {asked}")
		if errors:
			print("FAIL: " + "; ".join(errors))
			return 1
		print(f"release: a fresh project becomes a release: {kept} requirements, its frame, the image and the SAROO folder, "
			f"the note's sums right")

		# The image that came out, not the build's, runs to the project's expected frame.
		expected = framecheck.read_rgba(project / "check" / "expected.png")
		shown = project / "build" / "check" / "frame.png"
		if framecheck.read_rgba(shown)[:2] != expected[:2]:
			print("FAIL: the frame isn't the expected frame's size")
			return 1
		if with_boot:
			wrong = boot(janus, ini, project, release, framecheck.read_rgba(shown))
			if wrong:
				print(f"FAIL: {wrong} discs did something else")
				return 1

		# The control: another text on the screen is no release, and the earlier one stays as it was.
		before = tree(release)
		main_c = project / "main.c"
		text = main_c.read_text(encoding="utf-8")
		if text.count(OLD_LINE) != 1:
			print(f"FAIL: main.c has no single {OLD_LINE}: the template's program changed, change this test with it")
			return 1
		main_c.write_text(text.replace(OLD_LINE, NEW_LINE), encoding="utf-8", newline="\n")
		r = run(command, project)
		if r.returncode != 1 or "pixels differ" not in r.stdout:
			print("FAIL: the control, a changed frame, becomes a release\n" + buildlog.command_failure(command, r))
			return 1
		if tree(release) != before:
			print("FAIL: the release that wasn't made changed the earlier one")
			return 1
		print("release: control, a changed line of text: no release, and the earlier one is as it was")

		# A program that doesn't build is no release either.
		main_c.write_text(text + "\n#error the control\n", encoding="utf-8", newline="\n")
		r = run(command, project)
		if r.returncode != 1 or "doesn't build" not in r.stdout or tree(release) != before:
			print("FAIL: the control, a program that doesn't build\n" + buildlog.command_failure(command, r))
			return 1
		print("release: control, a program that doesn't build: no release")
		return 0
	finally:
		if not keep:
			shutil.rmtree(base, ignore_errors=True)


if __name__ == "__main__":
	sys.exit(main())
