#!/usr/bin/env python3
"""
Name:         janus_test.py
Description:  Tests `janus new` against a template written here, in a fake installed Janus.
Version:      0.3.0
Created:      18-11-2026
Modified:     27-12-2026 (0.3.0: run --mcp names the project folder and --backup-keep, cheviman/saturn-chevoz#357 and #358), 21-12-2026 (0.2.0: new --2d, run --input and @JANUS_CMAKE@, #20), 13-12-2026 (0.1.1: --version names the SDK's version, read from sdk/CMakeLists.txt, #737), 26-11-2026
Author:       Sebastian Toyos

Why a template of its own and not the SDK's: what is checked is the copy, not one template's contents.
Each expected file is written out here by hand, never taken from what janus produced. The fake Janus
sits under a folder with non-ASCII characters, because Windows' narrow file calls turn them into '?'
and the root goes into CMakeUserPresets.json as UTF-8.
"""

import os
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path


EXE = ".exe" if os.name == "nt" else ""
REPO = Path(__file__).resolve().parents[2]


def versions():
	"""(janus's own version, the SDK's) as the sources say them (#737): the tool's is JANUS_TOOL_VERSION in janus.c,
	the SDK's sdk/CMakeLists.txt's project(janus VERSION ...), the line tools/package/package.py names the package by.
	Read from the files, not from janus: what janus prints is what is checked."""
	tool = re.search(r'#define JANUS_TOOL_VERSION "(\d+\.\d+\.\d+)"', (REPO / "tools/janus/janus.c").read_text(encoding="utf-8"))
	sdk = re.search(r"project\(janus VERSION (\d+\.\d+\.\d+)", (REPO / "sdk/CMakeLists.txt").read_text(encoding="utf-8"))
	return tool.group(1), sdk.group(1)

# The template. Its files cover what janus must handle: a .in file with every token and a lone '@'
# (copied as is); bytes that must not change (CRLF, a stray CR, a non-UTF-8 byte); a dotfile; a .in
# file two folders down; and a short file whose tokens expand to many times its size (an output sized
# from the input's length overflows on it).
TEMPLATE = {
	"CMakeLists.txt.in": b"project(@JANUS_PROJECT@)\ntitle \"@JANUS_TITLE@\"\nroot @JANUS_ROOT@/share\nmail a@b.c @ @JANUS_\n",
	"main.c": b"int main(void)\r\n{\n\treturn 0;\r}\n\xff\n",
	".gitignore": b"build/\nCMakeUserPresets.json\n",
	"sub/dir/name.txt.in": b"@JANUS_PROJECT@@JANUS_PROJECT@",
	"roots.txt.in": b"@JANUS_ROOT@" * 64,
	"cmake.txt.in": b"@JANUS_CMAKE@",
}
# What --2d puts over it (#20): two files in the place of the template's, one of them rendered, and one more.
TEMPLATE_2D = {
	"CMakeLists.txt.in": b"two(@JANUS_PROJECT@)\n",
	"sub/dir/name.txt": b"copied\r\n",
	"player.png": b"\x89PNG\r\n\x1a\n\x00",
}


def run(janus, *args):
	"""janus with these arguments. A run that hangs is a failure of its own, not a stuck test."""
	try:
		return subprocess.run([str(janus), *args], capture_output=True, timeout=20)
	except subprocess.TimeoutExpired:
		return subprocess.CompletedProcess(args, -1, b"", b"timed out after 20 s")


def make_root(base, template=TEMPLATE, name="jañus root"):
	"""A fake installed Janus: <root>/bin/janus and <root>/share/janus/template."""
	root = base / name
	(root / "bin").mkdir(parents=True)
	shutil.copy2(sys.argv[1], root / "bin" / ("janus" + EXE))
	for name, data in template.items():
		path = root / "share" / "janus" / "template" / name
		path.parent.mkdir(parents=True, exist_ok=True)
		path.write_bytes(data)
	return root


def tree(folder):
	"""Every file under folder, as {relative path with '/': bytes}."""
	return {p.relative_to(folder).as_posix(): p.read_bytes() for p in folder.rglob("*") if p.is_file()}


def main():
	if len(sys.argv) != 2:
		print(f"usage: {sys.argv[0]} <path to janus>")
		return 1

	failures = []

	def check(cond, msg):
		if not cond:
			failures.append(msg)

	with tempfile.TemporaryDirectory() as tmp:
		base = Path(tmp).resolve()
		root = make_root(base)
		janus = root / "bin" / ("janus" + EXE)
		# The root janus writes is the folder above its executable, resolved, with '/'.
		root_text = os.path.realpath(root).replace("\\", "/")
		work = base / "ñandú"
		work.mkdir()

		# 1. A new project: every file, rendered or copied.
		r = run(janus, "new", str(work / "my-game"))
		check(r.returncode == 0, f"new my-game: exit {r.returncode}: {r.stderr!r}")
		expected = {
			"CMakeLists.txt": ("project(my-game)\ntitle \"MY-GAME\"\nroot " + root_text +
				"/share\nmail a@b.c @ @JANUS_\n").encode("utf-8"),
			"main.c": TEMPLATE["main.c"],
			".gitignore": TEMPLATE[".gitignore"],
			"sub/dir/name.txt": b"my-gamemy-game",
			"roots.txt": root_text.encode("utf-8") * 64,
			"cmake.txt": b"cmake",
		}
		got = tree(work / "my-game") if (work / "my-game").is_dir() else {}
		check(sorted(got) == sorted(expected), f"new my-game: files {sorted(got)}, expected {sorted(expected)}")
		for name, data in expected.items():
			have = got.get(name)
			if have != data and have is not None and len(data) > 200:
				first = next((i for i, (a, b) in enumerate(zip(have, data)) if a != b), min(len(have), len(data)))
				check(False, f"new my-game: {name} has {len(have)} bytes, expected {len(data)}; first difference at byte {first}")
			else:
				check(have == data, f"new my-game: {name} is {have!r}, expected {data!r}")

		# The package's cmake beside janus (#20): its full path; without it, above, the one on PATH.
		beside = root / "bin" / ("cmake" + EXE)
		beside.write_bytes(b"")
		r = run(janus, "new", str(work / "with-cmake"))
		beside.unlink()
		have = work / "with-cmake/cmake.txt"
		check(have.is_file() and have.read_bytes() == f"{root_text}/bin/cmake{EXE}".encode("utf-8"),
			f"new with bin/cmake: exit {r.returncode}, {have.read_bytes() if have.is_file() else 'no file'!r}")

		# 1b. --2d: the template with the second one's files over it, before the folder or after it; an install
		# without the second template makes nothing.
		r = run(janus, "new", str(work / "without"), "--2d")
		check(r.returncode != 0 and not (work / "without").exists(), f"new --2d with no template-2d: exit {r.returncode}")
		for name, data in TEMPLATE_2D.items():
			path = root / "share" / "janus" / "template-2d" / name
			path.parent.mkdir(parents=True, exist_ok=True)
			path.write_bytes(data)
		expected_2d = {**expected, "CMakeLists.txt": b"two(my-game)\n", "sub/dir/name.txt": TEMPLATE_2D["sub/dir/name.txt"],
			"player.png": TEMPLATE_2D["player.png"]}
		for folder, order in (("a", lambda p: [p, "--2d"]), ("b", lambda p: ["--2d", p])):
			project = work / folder / "my-game"
			project.parent.mkdir()
			r = run(janus, "new", *order(str(project)))
			got = tree(project) if project.is_dir() else {}
			check(r.returncode == 0 and got == expected_2d, f"new --2d ({folder}): exit {r.returncode}: {r.stderr!r}, files "
				f"{sorted(got)}, differ {sorted(n for n in expected_2d if got.get(n) != expected_2d[n])}")
		r = run(janus, "run", "--window", "--input", "x.json")
		check(r.returncode == 2 and b"--input" in r.stderr, f"run --window --input: exit {r.returncode}: {r.stderr!r}")

		# 2. The title, given.
		r = run(janus, "new", str(work / "Game_2"), "--title", "My Game 2")
		check(r.returncode == 0, f"new Game_2 --title: exit {r.returncode}: {r.stderr!r}")
		cml = work / "Game_2" / "CMakeLists.txt"
		check(cml.is_file() and b"title \"My Game 2\"\n" in cml.read_bytes(), "new Game_2 --title: the title is not in CMakeLists.txt")

		# 3. A trailing separator doesn't change the name.
		r = run(janus, "new", str(work / "trailing") + os.sep)
		cml = work / "trailing" / "CMakeLists.txt"
		check(r.returncode == 0 and cml.is_file() and cml.read_bytes().startswith(b"project(trailing)\n"),
			f"new trailing/: exit {r.returncode}: {r.stderr!r}")

		# 4. An empty folder that exists is fine.
		(work / "empty").mkdir()
		r = run(janus, "new", str(work / "empty"))
		check(r.returncode == 0 and (work / "empty" / "main.c").is_file(), f"new into an empty folder: exit {r.returncode}: {r.stderr!r}")

		# 5. A folder that isn't empty is refused and left as it was.
		before = tree(work / "my-game")
		r = run(janus, "new", str(work / "my-game"))
		check(r.returncode != 0, "new into a folder that isn't empty: exit 0")
		check(tree(work / "my-game") == before, "new into a folder that isn't empty: the folder changed")

		# 6. Names that aren't a CMake target name, and titles the IP.BIN can't hold, are refused before
		# anything is written.
		for name in ("9lives", "my game", "a.b", "-x"):
			r = run(janus, "new", str(work / name))
			check(r.returncode != 0, f"new {name!r}: exit 0")
			check(not (work / name).exists(), f"new {name!r}: the folder was created")
		# One folder per title, so a folder left by one can't be blamed on the next.
		for i, title in enumerate(("say \"hi\"", "back\\slash", "tab\there", "x" * 113)):
			r = run(janus, "new", str(work / f"titled{i}"), "--title", title)
			check(r.returncode != 0, f"new --title {title!r}: exit 0")
			check(not (work / f"titled{i}").exists(), f"new --title {title!r}: the folder was created")
		r = run(janus, "new", str(work / "long"), "--title", "x" * 112)
		check(r.returncode == 0, f"new --title of 112 characters: exit {r.returncode}: {r.stderr!r}")

		# 7. A token janus doesn't know is refused, with nothing written.
		bad = base / "bad"
		bad.mkdir()
		bad_root = make_root(bad, dict(TEMPLATE, **{"x.txt.in": b"@JANUS_NOPE@\n"}))
		r = run(bad_root / "bin" / ("janus" + EXE), "new", str(work / "nope"))
		check(r.returncode != 0, "a template with @JANUS_NOPE@: exit 0")
		check(b"@JANUS_NOPE@" in r.stderr, f"a template with @JANUS_NOPE@: stderr doesn't name it: {r.stderr!r}")
		check(not (work / "nope").exists(), "a template with @JANUS_NOPE@: the folder was created")

		# 8. A janus with no template beside it says so.
		lone = base / "lone" / "bin"
		lone.mkdir(parents=True)
		shutil.copy2(sys.argv[1], lone / ("janus" + EXE))
		r = run(lone / ("janus" + EXE), "new", str(work / "orphan"))
		check(r.returncode != 0, "a janus with no template: exit 0")
		check(not (work / "orphan").exists(), "a janus with no template: the folder was created")

		# 9. janus add: a library goes into saturn_add_disc's LIBRARIES; libraries are the installed
		# sh2eb-elf/lib/lib<name>.a, and libjanus is always linked, so it can't be added.
		lib = root / "sh2eb-elf" / "lib"
		lib.mkdir(parents=True)
		for name in ("janus", "tga", "bcl", "menu"):
			(lib / f"lib{name}.a").write_bytes(b"")
		game = work / "addgame"
		game.mkdir()
		cml = game / "CMakeLists.txt"
		head = b"cmake_minimum_required(VERSION 3.21)\nproject(addgame C)\nfind_package(Janus REQUIRED)\n\n"
		call = b"saturn_add_disc(addgame\n\tSOURCES main.c\n\tIP_TITLE \"ADD GAME\"\n)\n"
		cml.write_bytes(head + call)

		# The first library adds a LIBRARIES line right after the SOURCES line, indented as it is.
		r = run(janus, "add", "tga", str(game))
		check(r.returncode == 0, f"add tga: exit {r.returncode}: {r.stderr!r}")
		want = head + b"saturn_add_disc(addgame\n\tSOURCES main.c\n\tLIBRARIES tga\n\tIP_TITLE \"ADD GAME\"\n)\n"
		check(cml.read_bytes() == want, f"add tga: CMakeLists.txt is {cml.read_bytes()!r}")

		# The next one goes at the end of that line; with no folder given, the project is the current one.
		r = subprocess.run([str(janus), "add", "bcl"], cwd=game, capture_output=True)
		check(r.returncode == 0, f"add bcl (current folder): exit {r.returncode}: {r.stderr!r}")
		want = head + b"saturn_add_disc(addgame\n\tSOURCES main.c\n\tLIBRARIES tga bcl\n\tIP_TITLE \"ADD GAME\"\n)\n"
		check(cml.read_bytes() == want, f"add bcl: CMakeLists.txt is {cml.read_bytes()!r}")

		# A library already there is not added twice, and that is not an error.
		r = run(janus, "add", "tga", str(game))
		check(r.returncode == 0 and cml.read_bytes() == want, f"add tga again: exit {r.returncode}, file {cml.read_bytes()!r}")

		# Refused, with the file left as it was: a library Janus doesn't have, libjanus itself, a name
		# that isn't one.
		for name in ("nope", "janus", "../tga", "TGA"):
			r = run(janus, "add", name, str(game))
			check(r.returncode != 0, f"add {name!r}: exit 0")
			check(cml.read_bytes() == want, f"add {name!r}: CMakeLists.txt changed")

		# LIBRARIES' words may go on to the next lines: a library listed there is already there.
		cml.write_bytes(head + b"saturn_add_disc(addgame\n\tSOURCES main.c\n\tLIBRARIES tga\n\t\tmenu\n)\n")
		r = run(janus, "add", "menu", str(game))
		check(r.returncode == 0, f"add menu (listed on the next line): exit {r.returncode}: {r.stderr!r}")
		check(cml.read_bytes() == head + b"saturn_add_disc(addgame\n\tSOURCES main.c\n\tLIBRARIES tga\n\t\tmenu\n)\n",
			f"add menu (listed on the next line): CMakeLists.txt is {cml.read_bytes()!r}")

		# CRLF stays CRLF, and the new line takes it too.
		crlf = (head + call).replace(b"\n", b"\r\n")
		cml.write_bytes(crlf)
		r = run(janus, "add", "menu", str(game))
		want = (head + b"saturn_add_disc(addgame\n\tSOURCES main.c\n\tLIBRARIES menu\n\tIP_TITLE \"ADD GAME\"\n)\n").replace(b"\n", b"\r\n")
		check(r.returncode == 0 and cml.read_bytes() == want, f"add menu (CRLF): exit {r.returncode}, file {cml.read_bytes()!r}")

		# SOURCES' words may go on to the next lines: LIBRARIES goes after the last of them, not inside
		# the list (where it would turn the rest of the sources into libraries).
		cml.write_bytes(head + b"saturn_add_disc(addgame\n\tSOURCES main.c\n\t\tother.c\n\tIP_TITLE \"ADD GAME\"\n)\n")
		r = run(janus, "add", "tga", str(game))
		want = head + b"saturn_add_disc(addgame\n\tSOURCES main.c\n\t\tother.c\n\tLIBRARIES tga\n\tIP_TITLE \"ADD GAME\"\n)\n"
		check(r.returncode == 0 and cml.read_bytes() == want, f"add tga (SOURCES on two lines): exit {r.returncode}, file {cml.read_bytes()!r}")

		# A call on one line: LIBRARIES goes in before the closing parenthesis.
		cml.write_bytes(head + b"saturn_add_disc(addgame SOURCES main.c)\n")
		r = run(janus, "add", "tga", str(game))
		want = head + b"saturn_add_disc(addgame SOURCES main.c LIBRARIES tga)\n"
		check(r.returncode == 0 and cml.read_bytes() == want, f"add tga (one line): exit {r.returncode}, file {cml.read_bytes()!r}")

		# A LIBRARIES inside a quoted string or a comment is not the keyword.
		text = head + b"saturn_add_disc(addgame\n\t# LIBRARIES go here\n\tSOURCES main.c\n\tIP_TITLE \"MY LIBRARIES\"\n)\n"
		cml.write_bytes(text)
		r = run(janus, "add", "tga", str(game))
		want = head + b"saturn_add_disc(addgame\n\t# LIBRARIES go here\n\tSOURCES main.c\n\tLIBRARIES tga\n\tIP_TITLE \"MY LIBRARIES\"\n)\n"
		check(r.returncode == 0 and cml.read_bytes() == want, f"add tga (LIBRARIES quoted and in a comment): exit {r.returncode}, file {cml.read_bytes()!r}")

		# Words that aren't library names (a variable, a path) are kept, and don't stop janus.
		cml.write_bytes(head + b"saturn_add_disc(addgame\n\tSOURCES main.c\n\tLIBRARIES ${EXTRA} -x\n)\n")
		r = run(janus, "add", "tga", str(game))
		want = head + b"saturn_add_disc(addgame\n\tSOURCES main.c\n\tLIBRARIES ${EXTRA} -x tga\n)\n"
		check(r.returncode == 0 and cml.read_bytes() == want, f"add tga (LIBRARIES with other words): exit {r.returncode}: {r.stderr!r}, file {cml.read_bytes()!r}")

		# A comment after LIBRARIES' words stays a comment: the library goes after the last word, not at
		# the end of the line. And a long indent is copied whole (the new line's size isn't a guess).
		cml.write_bytes(head + b"saturn_add_disc(addgame\n\tSOURCES main.c\n\tLIBRARIES tga # images\n)\n")
		r = run(janus, "add", "bcl", str(game))
		want = head + b"saturn_add_disc(addgame\n\tSOURCES main.c\n\tLIBRARIES tga bcl # images\n)\n"
		check(r.returncode == 0 and cml.read_bytes() == want, f"add bcl (comment after LIBRARIES): exit {r.returncode}, file {cml.read_bytes()!r}")
		indent = b" " * 3000
		cml.write_bytes(head + b"saturn_add_disc(addgame\n" + indent + b"SOURCES main.c\n)\n")
		r = run(janus, "add", "tga", str(game))
		want = head + b"saturn_add_disc(addgame\n" + indent + b"SOURCES main.c\n" + indent + b"LIBRARIES tga\n)\n"
		check(r.returncode == 0 and cml.read_bytes() == want, f"add tga (3000-space indent): exit {r.returncode}: {r.stderr[-200:]!r}")

		# A comment ends at its own line: a bare # doesn't swallow the line after it.
		cml.write_bytes(head + b"saturn_add_disc(addgame\n\t#\n\tSOURCES main.c\n)\n")
		r = run(janus, "add", "tga", str(game))
		want = head + b"saturn_add_disc(addgame\n\t#\n\tSOURCES main.c\n\tLIBRARIES tga\n)\n"
		check(r.returncode == 0 and cml.read_bytes() == want, f"add tga (a bare # line): exit {r.returncode}: {r.stderr!r}, file {cml.read_bytes()!r}")

		# saturn_add_disc requires SOURCES: with none there is no place to put LIBRARIES, and it is refused.
		text = head + b"saturn_add_disc(addgame\n\tIP_TITLE \"ADD GAME\"\n)\n"
		cml.write_bytes(text)
		r = run(janus, "add", "tga", str(game))
		check(r.returncode != 0 and cml.read_bytes() == text, f"add tga (no SOURCES): exit {r.returncode}, file {cml.read_bytes()!r}")

		# A project with no saturn_add_disc, or no CMakeLists.txt at all, is refused.
		cml.write_bytes(head)
		r = run(janus, "add", "tga", str(game))
		check(r.returncode != 0 and cml.read_bytes() == head, f"add to a file with no saturn_add_disc: exit {r.returncode}")
		cml.unlink()
		r = run(janus, "add", "tga", str(game))
		check(r.returncode != 0 and not cml.exists(), f"add to a folder with no CMakeLists.txt: exit {r.returncode}")
		r = run(janus, "add")
		check(r.returncode != 0, "add with no library: exit 0")

		# 10. A long root (#201): every folder janus lists (the template and its subfolders) is given to the
		# system with a "\*" after it, and a buffer one character short of that overran the heap when its
		# size had no slack, which the root's length decides. So sixteen roots of 200 to 215 characters, one
		# for each place a path can end in a heap block, each must make the project of case 1 whole.
		for length in range(200, 216):
			pad = length - len(str(base / "long")) - len(os.sep)
			lroot = make_root(base / "long", name="r" * pad)
			check(len(str(lroot)) == length, f"long root: {len(str(lroot))} characters, meant {length}")
			ltext = os.path.realpath(lroot).replace("\\", "/")
			project = work / f"long{length}"
			r = run(lroot / "bin" / ("janus" + EXE), "new", str(project))
			got = tree(project) if project.is_dir() else {}
			want = (f"project(long{length})\ntitle \"LONG{length}\"\nroot {ltext}/share\nmail a@b.c @ @JANUS_\n").encode("utf-8")
			check(r.returncode == 0 and got.get("CMakeLists.txt") == want and
				got.get("roots.txt") == ltext.encode("utf-8") * 64 and sorted(got) == sorted(expected),
				f"new with a root of {length} characters: exit {r.returncode:#x}: {r.stderr[-200:]!r}, files {sorted(got)}")
			shutil.rmtree(base / "long")

		# 11. run --window needs only chevoz (#771): an install with chevoz and no headless opens the window; the
		# other runs still need the headless, and the window still needs chevoz. The fake chevoz and headless are
		# copies of janus, which says "unknown command --bios" and exits 2 when given a BIOS and a disc: that line
		# is the proof that the emulator was run.
		emu = base / "emu"
		emu.mkdir()
		(emu / "bios.bin").write_bytes(b"")
		(emu / "game.cue").write_bytes(b"")
		ini = emu / "emulator.ini"
		missing = emu / "none" / ("chevoz_headless" + EXE)
		fake = emu / ("chevoz" + EXE)
		shutil.copy2(sys.argv[1], fake)
		ini.write_bytes(f"[emulator]\nnative = {missing}\nwindow = {fake}\n[bios]\ndefault = bios.bin\n".encode("utf-8"))
		args = ("run", str(emu), "--config", str(ini), "--disc", str(emu / "game.cue"))
		# --backup-keep is the plain run's (cheviman/saturn-chevoz#358): the other runs refuse it, and the help lists it.
		for other in (("--window",), ("--gdb", "0"), ("--mcp",)):
			r = run(janus, *args, *other, "--backup-keep")
			check(r.returncode == 2 and b"--backup-keep is the plain run's" in r.stderr,
				f"run {other[0]} --backup-keep: exit {r.returncode}: {r.stderr!r}")
		r = run(janus, "--help")
		check(r.returncode == 0 and b"--backup-keep: the backup memory images are loaded and never written" in r.stdout,
			f"--help without --backup-keep: exit {r.returncode}: {r.stdout!r}")
		r = run(janus, *args, "--window")
		check(r.returncode == 2 and b"unknown command --bios" in r.stderr and b"in chevoz's window" in r.stdout,
			f"run --window with no headless: exit {r.returncode}: {r.stdout!r} {r.stderr!r}")
		r = run(janus, *args)
		check(r.returncode != 0 and b"no headless at" in r.stderr,
			f"run with no headless: exit {r.returncode}: {r.stderr!r}")
		fake.unlink()
		r = run(janus, *args, "--window")
		check(r.returncode != 0 and b"no chevoz at" in r.stderr,
			f"run --window with no chevoz: exit {r.returncode}: {r.stderr!r}")

		# 11b. Where a program starts in a headless's --trace (#1017): after the IP.BIN's wait under the console's BIOS,
		# and, under a boot ROM that runs no IP.BIN (cheviman/saturn-chevoz#335), in the first frame outside the ROM.
		# The controls: a trace that stays in the ROM, and one that begins outside it, have no start.
		for name, pcs, start in (
				("after the IP.BIN", (0x00000200, 0x00000300, 0x06002004, 0x00000400, 0x06004010), 4),
				("the IP.BIN after RAM code", (0x00000200, 0x06000900, 0x26002004, 0x06004010), 3),
				("no IP.BIN, out of the ROM", (0x00000200, 0x00000300, 0x26004010, 0x06004020), 2),
				("no IP.BIN, to low work RAM", (0x00000200, 0x00200000), 1),
				("RAM code and no IP.BIN", (0x00000200, 0x06000900, 0x00000300, 0x06004010), None),
				("ROM alone", (0x00000200, 0x00000300), None),
				("no frame in the ROM", (0x06004010, 0x06004020), None)):
			trace = work / "trace.txt"
			trace.write_bytes("".join(f"f={f} m=0x{pc:08X} s=0x0\n" for f, pc in enumerate(pcs)).encode())
			r = run(janus, "framecheck", "--program-start", str(trace))
			want = (0, f"program {start}".encode()) if start is not None else (1, b"")
			check((r.returncode, r.stdout.strip()) == want,
				f"program-start, {name}: exit {r.returncode} {r.stdout!r} {r.stderr!r}")

		# 12. The command line itself.
		# --version: the tool's version and the SDK's (#737), as `janus 0.4.0, Janus SDK 0.1.0`.
		tool, sdk = versions()
		want = f"janus {tool}, Janus SDK {sdk}".encode()
		r = run(janus, "--version")
		check(r.returncode == 0 and r.stdout.strip() == want, f"--version: {r.returncode} {r.stdout!r}, not {want!r}")
		r = run(janus)
		check(r.returncode != 0, "no arguments: exit 0")
		r = run(janus, "new")
		check(r.returncode != 0, "new with no folder: exit 0")
		r = run(janus, "frobnicate")
		check(r.returncode != 0, "an unknown command: exit 0")

	for f in failures:
		print("FAIL:", f)
	if failures:
		print(f"{len(failures)} failures")
		return 1
	print("janus_test: all checks pass")
	return 0


if __name__ == "__main__":
	sys.exit(main())
