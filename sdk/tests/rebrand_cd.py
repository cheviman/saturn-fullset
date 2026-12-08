#!/usr/bin/env python3
"""
Name:         rebrand_cd.py
Description:  rebrand.py's rule for a program's CD files (#495): the files in the cd/ folder beside a program's
              Makefile keep their names and bytes, and so do the string literals of the program that name them,
              so every name still fits ISO 9660 level 1 and the program asks the disc for the names it holds.
Version:      0.1.0
Created:      08-12-2026
Modified:     08-12-2026
Author:       Sebastian Toyos

The reference is ISO 9660's level 1 (ECMA-119, 10.1: a file identifier of at most eight characters, an extension
of at most three) and the case that broke: libyaul-examples' scsp-adpcm has cd/yaul_p1.adp to yaul_p22.adp and asks
for "YAUL_P1.ADP" and sprintf("YAUL_P%i.ADP"); renamed to janus_p10.adp, nine characters, the disc builder cut it
to JANUS_P1.ADP, which janus_p1.adp is too. The test makes a small committed tree with that program and a library
folder also named cd (libyaul's kernel/fs/cd, which has no Makefile beside it and is renamed as everything else),
runs rebrand.py on it and checks what came out.

The control is rebrand.py before #495 (`git show bb545e51:sdk/rebrand.py > old.py`): it must fail.

    py sdk/tests/rebrand_cd.py [--rebrand <rebrand.py>]
"""

import argparse
import os
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

# ISO 9660 level 1 (ECMA-119, 10.1): a file identifier of up to eight characters and an extension of up to three.
ISO1_NAME_MAX = 8
ISO1_EXT_MAX = 3

# scsp-adpcm's names: the ones that collided were yaul_p1 to yaul_p9 against yaul_p10 to yaul_p19.
CD_PARTS = 22
CD_TEXT = "a CD file that says yaul, as the program reads it\n"

TREE = {
	"prog/Makefile": "SH_PROGRAM:= yaul-prog\ninclude $(YAUL_INSTALL_ROOT)/share/build.post.iso-cue.mk\n",
	"prog/main.c": "\n".join([
		"#include <yaul.h>",
		"static const char *_first = \"YAUL_P1.ADP\";",
		"static void _next(char *buf, int n) { sprintf(buf, \"YAUL_P%i.ADP\", n); }",
		"static const char *_other = \"yaul_banner.txt\";",
		"static const char *_text = \"cd/YAUL.TXT\";",
		"",
	]),
	"prog/cd/YAUL.TXT": CD_TEXT,
	"lib/kernel/fs/cd/cdfs.c": "#include <yaul.h>\n/* yaul's CD file system */\n",
	"lib/kernel/fs/cd/yaul_cd.h": "/* yaul */\n",
}
for n in range(1, CD_PARTS + 1):
	TREE[f"prog/cd/yaul_p{n}.adp"] = f"part {n}\x00".encode("ascii")


def git(repo, *args):
	subprocess.run(["git", "-C", str(repo), "-c", "core.autocrlf=false", *args], check=True,
		stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)


def iso1_name(name):
	"""The name a level 1 disc gives a file, and whether it fits without being cut."""
	stem, _, ext = name.upper().rpartition(".")
	if not stem:
		stem, ext = ext, ""
	fits = len(stem) <= ISO1_NAME_MAX and len(ext) <= ISO1_EXT_MAX
	return f"{stem[:ISO1_NAME_MAX]}.{ext[:ISO1_EXT_MAX]}", fits


def check(out):
	"""(what, problem or None) for each check."""
	results = []
	cd = out / "prog" / "cd"
	names = sorted(p.name for p in cd.iterdir()) if cd.is_dir() else []

	expected = sorted([f"yaul_p{n}.adp" for n in range(1, CD_PARTS + 1)] + ["YAUL.TXT"])
	results.append(("the CD files keep their names",
		None if names == expected else f"cd/ holds {names[:4]}... ({len(names)} files)"))

	seen = {}
	problem = None
	for name in names:
		iso, fits = iso1_name(name)
		if not fits:
			problem = f"{name} doesn't fit level 1's 8.3, it becomes {iso}"
			break
		if iso in seen:
			problem = f"{seen[iso]} and {name} are both {iso}"
			break
		seen[iso] = name
	results.append(("every CD file has its own level 1 name", problem))

	text = (cd / "YAUL.TXT").read_text(encoding="utf-8") if (cd / "YAUL.TXT").is_file() else None
	results.append(("a CD file's bytes are as they were", None if text == CD_TEXT else f"YAUL.TXT holds {text!r}"))

	main = (out / "prog" / "main.c").read_text(encoding="utf-8") if (out / "prog" / "main.c").is_file() else ""
	for literal in ("\"YAUL_P1.ADP\"", "\"YAUL_P%i.ADP\"", "\"cd/YAUL.TXT\""):
		results.append((f"{literal} names its CD file as the disc has it",
			None if literal in main else f"main.c has no {literal}"))
	for wanted in ("#include <janus.h>", "\"janus_banner.txt\""):
		results.append((f"the rest is renamed: {wanted}", None if wanted in main else f"main.c has no {wanted}"))

	lib = out / "lib" / "kernel" / "fs" / "cd"
	results.append(("a cd folder with no Makefile beside it is renamed as the rest",
		None if (lib / "janus_cd.h").is_file() and "janus's" in (lib / "cdfs.c").read_text(encoding="utf-8")
		else f"lib/kernel/fs/cd holds {sorted(p.name for p in lib.iterdir()) if lib.is_dir() else 'nothing'}"))
	return results


def main():
	parser = argparse.ArgumentParser(description="rebrand.py's rule for a program's CD files (#495).")
	parser.add_argument("--rebrand", default=str(Path(__file__).resolve().parents[1] / "rebrand.py"),
		help="the rebrand.py to check (the control: the one before #495)")
	args = parser.parse_args()

	base = Path(tempfile.mkdtemp(prefix="janus-rebrand_cd-"))
	try:
		repo = base / "repo"
		repo.mkdir()
		for rel, content in TREE.items():
			path = repo / rel
			path.parent.mkdir(parents=True, exist_ok=True)
			if isinstance(content, bytes):
				path.write_bytes(content)
			else:
				path.write_bytes(content.encode("utf-8"))
		git(repo, "init", "-q")
		git(repo, "add", "-A")
		git(repo, "-c", "user.name=test", "-c", "user.email=test@test", "commit", "-q", "-m", "tree")

		out = base / "out"
		r = subprocess.run([sys.executable, "-I", args.rebrand, str(repo), str(out)], capture_output=True, text=True)
		if r.returncode:
			print(f"FAIL rebrand.py exit {r.returncode}\n{r.stdout}{r.stderr}")
			return 1

		failed = 0
		for what, problem in check(out):
			if problem:
				failed += 1
				print(f"FAIL {what}: {problem}")
			else:
				print(f"ok   {what}")
		if failed:
			print(f"FAIL {failed} checks")
			return 1
		print("ok")
		return 0
	finally:
		shutil.rmtree(base, ignore_errors=True)


if __name__ == "__main__":
	sys.exit(main())
