#!/usr/bin/env python3
"""
Name:         lipo_merge_test.py
Description:  lipo_merge.py's check on any platform: two made-up toolchain folders, with a fake lipo standing in for
              Apple's, so what lipo_merge decides for each file is checked where no Mac is (#19, #657).
Version:      0.1.0
Created:      12-12-2026
Modified:     12-12-2026
Author:       Sebastian Toyos

    py tools/package/tests/lipo_merge_test.py [<lipo_merge.py>]

The fake lipo writes FAT_MAGIC and then both inputs, so the test sees that lipo ran on exactly the two thin Mach-O
files and on nothing else. The controls are the cases lipo_merge must refuse: a file only on one side, a file that
differs and is not Mach-O, a file that is already universal, a symlink whose target differs, an out folder that is
not empty. What it cannot check here is Apple's lipo itself: that runs only on the macOS runner (CI).
"""

import importlib.util
import os
import shutil
import struct
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
# <mach-o/loader.h>: MH_MAGIC_64, a thin 64-bit Mach-O in the host's byte order; <mach-o/fat.h>: FAT_MAGIC.
MH_MAGIC_64 = 0xfeedfacf
FAT_MAGIC = 0xcafebabe

FAKE_LIPO = '''import sys
args = sys.argv[1:]
assert args[0] == "-create" and args[3] == "-output", args
with open(args[4], "wb") as out:
	out.write(bytes.fromhex("cafebabe"))
	for name in args[1:3]:
		with open(name, "rb") as f:
			out.write(f.read())
'''


def load(path):
	spec = importlib.util.spec_from_file_location("lipo_merge", path)
	module = importlib.util.module_from_spec(spec)
	spec.loader.exec_module(module)
	return module


def write(root, rel, data, mode=None):
	p = root / rel
	p.parent.mkdir(parents=True, exist_ok=True)
	p.write_bytes(data)
	if mode is not None:
		os.chmod(p, mode)


def macho(tag):
	return struct.pack("<I", MH_MAGIC_64) + tag


def tree(base, name, cc1):
	root = base / name
	write(root, "bin/sh2eb-elf-gcc", macho(b"gcc " + name.encode()), 0o755)
	write(root, f"libexec/gcc/sh2eb-elf/14.3.0/cc1", cc1, 0o755)
	write(root, "sh2eb-elf/lib/libc.a", b"!<arch>\nsame target library")
	write(root, "share/licenses/gcc/COPYING", b"GPL")
	return root


def main():
	module = load(sys.argv[1] if len(sys.argv) > 1 else HERE.parent / "lipo_merge.py")
	failures = []
	base = Path(tempfile.mkdtemp(prefix="lipo-merge-test-"))
	try:
		fake = base / "fake_lipo.py"
		fake.write_text(FAKE_LIPO, encoding="utf-8")
		lipo = [sys.executable, str(fake)]
		arm = tree(base, "arm64", macho(b"cc1 arm64"))
		x86 = tree(base, "x86_64", macho(b"cc1 x86_64"))
		write(arm, "build.log", b"arm64 log")
		write(x86, "build.log", b"x86_64 log")
		can_link = hasattr(os, "symlink")
		if can_link:
			try:
				os.symlink("sh2eb-elf-gcc", arm / "bin/sh2eb-elf-cc")
				os.symlink("sh2eb-elf-gcc", x86 / "bin/sh2eb-elf-cc")
			except OSError:
				can_link = False   # Windows without the symlink privilege: the symlink cases are skipped
		out = base / "out"
		counts, errors = module.merge(arm, x86, out, lipo=lipo, take_first=["build.log"])
		if errors:
			failures.append(f"good trees: errors {errors}")
		want = {"identical": 2, "merged": 2, "taken": 1}
		for key, value in want.items():
			if counts.get(key) != value:
				failures.append(f"good trees: {key} is {counts.get(key)}, not {value}")
		got = (out / "bin/sh2eb-elf-gcc").read_bytes() if (out / "bin/sh2eb-elf-gcc").exists() else b""
		if got != struct.pack(">I", FAT_MAGIC) + macho(b"gcc arm64") + macho(b"gcc x86_64"):
			failures.append("good trees: bin/sh2eb-elf-gcc is not the fake lipo's output of both")
		if (out / "build.log").exists() and (out / "build.log").read_bytes() != b"arm64 log":
			failures.append("good trees: build.log is not arm64's")
		if os.name != "nt" and (out / "bin/sh2eb-elf-gcc").exists() and not os.access(out / "bin/sh2eb-elf-gcc", os.X_OK):
			failures.append("good trees: the merged program lost its execute bit")
		if can_link and os.readlink(out / "bin/sh2eb-elf-cc") != "sh2eb-elf-gcc":
			failures.append("good trees: the symlink was not kept")

		# The controls: each must come back as an error naming the path.
		def control(label, change, needle, take_first=()):
			a = base / f"{label}-arm64"
			b = base / f"{label}-x86_64"
			shutil.copytree(arm, a, symlinks=True)
			shutil.copytree(x86, b, symlinks=True)
			change(a, b)
			_, errs = module.merge(a, b, base / f"{label}-out", lipo=lipo, take_first=take_first)
			if not any(needle in e for e in errs):
				failures.append(f"control {label}: no error naming {needle!r} (errors: {errs})")

		control("only-one", lambda a, b: write(a, "bin/extra", b"x"), "bin/extra", ["build.log"])
		control("differs", lambda a, b: None, "build.log")
		control("fat", lambda a, b: write(a, "bin/sh2eb-elf-gcc", struct.pack(">I", FAT_MAGIC) + b"fat"),
			"bin/sh2eb-elf-gcc", ["build.log"])
		if can_link:
			def relink(a, b):
				os.remove(b / "bin/sh2eb-elf-cc")
				os.symlink("sh2eb-elf-g++", b / "bin/sh2eb-elf-cc")
			control("symlink", relink, "bin/sh2eb-elf-cc", ["build.log"])

		busy = base / "busy"
		busy.mkdir()
		(busy / "x").write_bytes(b"x")
		if module.main([str(arm), str(x86), str(busy), "--take-first", "build.log", "--lipo", sys.executable]) != 2:
			failures.append("control busy: an out folder that is not empty did not exit 2")
	finally:
		shutil.rmtree(base, ignore_errors=True)

	for f in failures:
		print(f"FAIL {f}")
	print(f"lipo_merge_test: {'FAIL' if failures else 'PASS'} ({len(failures)} failures)")
	return 1 if failures else 0


if __name__ == "__main__":
	sys.exit(main())
