#!/usr/bin/env python3
"""
Name:         janus_test.py
Description:  Tests `janus new` against a template written here, in a fake installed Janus.
Version:      0.1.0
Created:      18-11-2026
Modified:     18-11-2026
Author:       Sebastian Toyos

Why a template of its own and not the SDK's: what is checked is the copy, not one template's contents.
Each expected file is written out here by hand, never taken from what janus produced. The fake Janus
sits under a folder with non-ASCII characters, because Windows' narrow file calls turn them into '?'
and the root goes into CMakeUserPresets.json as UTF-8.
"""

import os
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path


EXE = ".exe" if os.name == "nt" else ""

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
}


def run(janus, *args):
	return subprocess.run([str(janus), *args], capture_output=True)


def make_root(base, template=TEMPLATE):
	"""A fake installed Janus: <root>/bin/janus and <root>/share/janus/template."""
	root = base / "jañus root"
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

		# 9. The command line itself.
		r = run(janus, "--version")
		check(r.returncode == 0 and r.stdout.strip() == b"janus 0.1.0", f"--version: {r.returncode} {r.stdout!r}")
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
