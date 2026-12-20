#!/usr/bin/env python3
"""
Name:         macos_floor_test.py
Description:  macos_floor.py's check on any platform: made-up Mach-O files written byte by byte, so what the floor
              reads from each is checked where no Mac is (#19).
Version:      0.1.0
Created:      20-12-2026
Modified:     20-12-2026
Author:       Sebastian Toyos

    py tools/package/tests/macos_floor_test.py [<macos_floor.py>]

The cases: a thin 64-bit program with LC_BUILD_VERSION at 12.0 (passes) and at 15.0 (over, the cc1 of run
50563765626); one with the older LC_VERSION_MIN_MACOSX at 13.0 (over); a universal file of an x86_64 half at 12.0
and an arm64 half at 15.0 (only arm64 over); LC_BUILD_VERSION for iOS (platform 2, no macOS minimum, "-"); a Mach-O
with no version command ("-", passes); a Java class file, which starts with FAT_MAGIC too (not a Mach-O); a text
file (not a Mach-O); a symlink to the 15.0 program (not followed). The control: the same folder with the 15.0
programs removed must pass at 12.0.
"""

import importlib.util
import os
import struct
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent


def load(path):
	spec = importlib.util.spec_from_file_location("macos_floor", path)
	module = importlib.util.module_from_spec(spec)
	spec.loader.exec_module(module)
	return module


X86_64 = 0x01000007
ARM64 = 0x0100000c
MH_MAGIC_64 = 0xfeedfacf
LC_BUILD_VERSION = 0x32
LC_VERSION_MIN_MACOSX = 0x24
LC_UUID = 0x1b
PLATFORM_MACOS = 1
PLATFORM_IOS = 2
FAT_MAGIC = 0xcafebabe
FAT_ARCH_SIZE = 20


def thin(version_cmd=None, cputype=X86_64):
	"""A thin 64-bit Mach-O executable: 32-byte header, then version_cmd's bytes (b"" for none)."""
	if version_cmd is None:
		# No version command: LC_UUID, which carries no macOS minimum, so the file asks for no version.
		cmds = struct.pack("<II", LC_UUID, 24) + bytes(16)
	else:
		cmds = version_cmd
	header = struct.pack("<IiiIIIII", MH_MAGIC_64, cputype, 0, 2, 1, len(cmds), 0, 0)
	return header + cmds


def build_version(platform, text):
	return struct.pack("<IIIIII", LC_BUILD_VERSION, 24, platform, m.version_word(text), m.version_word("15.0"), 0)


def version_min(text):
	return struct.pack("<IIII", LC_VERSION_MIN_MACOSX, 16, m.version_word(text), m.version_word("15.0"))


def universal(parts):
	"""A fat file of (cputype, thin bytes) pairs, each half at a 4096-byte step, as <mach-o/fat.h> lays it out.

	The halves live in the same buffer as the header and the arch entries, so the offsets they name point at their
	bytes: a fat file whose halves were left out reads as no Mach-O at all, which is what the check must not do.
	"""
	blob = bytearray(8192 + 4096)
	blob[0:8] = struct.pack(">II", FAT_MAGIC, len(parts))
	for i, (cputype, data) in enumerate(parts):
		at = 4096 * (i + 1)
		blob[at:at + len(data)] = data
		blob[8 + i * FAT_ARCH_SIZE:8 + (i + 1) * FAT_ARCH_SIZE] = struct.pack(">iiIII", cputype, 0, at, len(data), 12)
	return bytes(blob)


def write(folder, name, data):
	path = folder / name
	path.parent.mkdir(parents=True, exist_ok=True)
	path.write_bytes(data)
	return path


def main():
	global m
	m = load(Path(sys.argv[1]) if len(sys.argv) > 1 else HERE.parent / "macos_floor.py")
	failures = []

	def check(ok, what):
		if not ok:
			failures.append(what)

	with tempfile.TemporaryDirectory() as tmp:
		folder = Path(tmp)
		# The cc1 of run 50563765626: the SDK's version, 15.0, where the package asks for 12.0.
		write(folder, "bin/cc1", thin(build_version(PLATFORM_MACOS, "15.0")))
		write(folder, "bin/ok", thin(build_version(PLATFORM_MACOS, "12.0")))
		write(folder, "bin/old", thin(version_min("13.0")))
		write(folder, "bin/universal", universal([(X86_64, thin(build_version(PLATFORM_MACOS, "12.0"))),
			(ARM64, thin(build_version(PLATFORM_MACOS, "15.0"), ARM64))]))
		write(folder, "bin/ios", thin(build_version(PLATFORM_IOS, "12.0")))
		write(folder, "bin/noversion", thin())
		# A class file starts with the same four bytes as FAT_MAGIC; its major version 0x34 is over 45.
		write(folder, "classes/Tool.class", bytes.fromhex("cafebabe00000034") + bytes(16))
		write(folder, "readme.txt", b"not a Mach-O\n")
		try:
			os.symlink(folder / "bin/cc1", folder / "bin/link")
		except OSError as e:
			print(f"macos_floor_test: symlink skipped ({e})")

		results = m.scan(folder)
		paths = sorted(p for p, _ in results)
		expected = sorted(["bin/cc1", "bin/ios", "bin/noversion", "bin/ok", "bin/old", "bin/universal"])
		check(paths == expected, f"scan's paths {paths} are not the Mach-O files {expected}")

		bad = m.over(results, "12.0")
		by_path = {p: msg for msg in bad for p in [msg.split(" ")[0]]}
		check(sorted(by_path) == sorted(["bin/cc1", "bin/old", "bin/universal"]),
			f"over(..., '12.0') names {sorted(by_path)}, not cc1, old and universal")
		check("bin/universal (arm64)" in " ".join(bad), "the universal file's arm64 half is not over")
		check("bin/universal (x86_64)" not in " ".join(bad), "the universal file's x86_64 half is over")

		minimum = {p: {arch: minimum for arch, minimum in found} for p, found in results}
		v12, v13, v15 = m.version_word("12.0"), m.version_word("13.0"), m.version_word("15.0")
		want = {"bin/cc1": {"x86_64": v15}, "bin/ok": {"x86_64": v12}, "bin/old": {"x86_64": v13},
			"bin/universal": {"x86_64": v12, "arm64": v15}, "bin/ios": {"x86_64": None}, "bin/noversion": {"x86_64": None}}
		for path, archs in want.items():
			check(minimum.get(path) == archs, f"{path} reads as {minimum.get(path)}, not {archs}")
		check(m.version_text(None) == "-", "version_text(None) is not '-'")

		check(m.version_text(m.version_word("13.3.1")) == "13.3.1", "version_text of 13.3.1 is wrong")
		check(m.version_text(m.version_word("12.0")) == "12.0", "version_text of 12.0 is wrong")
		check(m.step_below(m.version_word("15.0")) == "14.0", "step_below(15.0) is not 14.0")
		check(m.step_below(m.version_word("12.1")) == "12.0", "step_below(12.1) is not 12.0")

		# The control: with every program over 12.0 gone, the same folder passes at 12.0.
		for name in ["bin/cc1", "bin/old", "bin/universal"]:
			(folder / name).unlink()
		left = m.scan(folder)
		still = m.over(left, "12.0")
		check(not still, f"the folder without the 15.0 and 13.0 programs is still over: {still}")

	for failure in failures:
		print(f"FAIL: {failure}")
	print(f"macos_floor_test: {'FAIL' if failures else 'PASS'} ({len(failures)} failures)")
	return 1 if failures else 0


if __name__ == "__main__":
	sys.exit(main())
