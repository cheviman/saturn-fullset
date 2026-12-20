#!/usr/bin/env python3
"""
Name:         macos_floor.py
Description:  The oldest macOS the package runs on (#19): Monterey, 12.0. Every Mach-O program and library of a
              tree is read for the minimum macOS its linker wrote, and the script fails when one asks for a newer
              one, since dyld then finds symbols missing from the system's libraries.
Version:      0.1.0
Created:      20-12-2026
Modified:     20-12-2026
Author:       Sebastian Toyos

    python3 tools/package/macos_floor.py <folder> [--floor 12.0] [--list] [--control]

Why it exists: the universal package of run 50563765626 passed on CI's macos-15 runner and failed on the Intel Mac
(Monterey 12.7.6). Its cc1 asked for macOS 15.0, the SDK's own version, which is what Apple's linker writes when
nothing says otherwise, and it called std::__1::__libcpp_verbose_abort, which Monterey's /usr/lib/libc++.1.dylib
doesn't have: "dyld: Symbol not found", and sh2eb-elf-gcc stopped on its first file. The host tools and the
emulators of the same package said 12.0 (package.py gives CMake MACOS_DEPLOYMENT_TARGET); the toolchain's 32
programs said 15.0. A newer runner can't see this by running the programs, so the check reads what they ask for.

The file is read in Python, not with otool, so the check and its test run on any platform. The layout is
<mach-o/loader.h> and <mach-o/fat.h> (Apple's, open source with cctools): a thin header, its load commands, and
LC_BUILD_VERSION's minos or the older LC_VERSION_MIN_MACOSX's version, both encoded xxxx.yy.zz in one 32-bit word.
A universal file is read arch by arch. A Mach-O with neither command is listed as "-" and passes: it asks for no
version.

With --control it checks itself (as glibc_ceiling.py): it compares again with the floor one step below the newest
minimum found, and that must find a file over; if it finds none the floor proves nothing and the script fails.
"""

import argparse
import struct
import sys
from pathlib import Path

# The oldest macOS the package runs on: Monterey, the Intel Mac that checks the x86_64 half by hand (#19's decision,
# 09-12-2026). package.py gives it to CMake for the host tools and the emulators; sdk/toolchain/build.py gives it
# to crosstool-ng's build as MACOSX_DEPLOYMENT_TARGET, which Apple's clang and ld read when no flag says otherwise.
MACOS_DEPLOYMENT_TARGET = "12.0"

# <mach-o/loader.h>: the thin headers' magic numbers as the file's first four bytes read little-endian (MH_MAGIC
# and MH_MAGIC_64 in a little-endian file, MH_CIGAM and MH_CIGAM_64 in a big-endian one), and each header's size.
MH_MAGIC = 0xfeedface
MH_MAGIC_64 = 0xfeedfacf
MH_CIGAM = 0xcefaedfe
MH_CIGAM_64 = 0xcffaedfe
MACH_HEADER_SIZE = 28
MACH_HEADER_64_SIZE = 32
# The load commands that carry the minimum macOS, and PLATFORM_MACOS, LC_BUILD_VERSION's platform for macOS.
LC_VERSION_MIN_MACOSX = 0x24
LC_BUILD_VERSION = 0x32
PLATFORM_MACOS = 1
# <mach-o/fat.h>: a universal file's header, always big-endian, with 32-bit or 64-bit arch entries.
FAT_MAGIC = 0xcafebabe
FAT_MAGIC_64 = 0xcafebabf
FAT_ARCH_SIZE = 20
FAT_ARCH_64_SIZE = 32
# A Java class file starts with the same four bytes as FAT_MAGIC; its next word holds its minor and major version,
# and the oldest major is 45, so a universal file's arch count is told from it by being under that.
JAVA_MAJOR_OLDEST = 45
# <mach-o/machine.h>: the CPU types a macOS program is built for, for the listing.
CPU_TYPES = {7: "i386", 0x01000007: "x86_64", 12: "arm", 0x0100000c: "arm64", 0x0200000c: "arm64_32"}


def version_text(word):
	"""xxxx.yy.zz in one word, as macOS writes it ("12.0", "13.3.1")."""
	if word is None:
		return "-"
	major, minor, patch = word >> 16, (word >> 8) & 0xff, word & 0xff
	return f"{major}.{minor}.{patch}" if patch else f"{major}.{minor}"


def version_word(text):
	parts = [int(p) for p in text.split(".")] + [0, 0]
	return (parts[0] << 16) | (parts[1] << 8) | parts[2]


def thin_minimum(data, base):
	"""The CPU type and minimum macOS (a word, or None) of the thin Mach-O at data[base:]; None if it isn't one."""
	if len(data) < base + 4:
		return None
	magic = struct.unpack_from("<I", data, base)[0]
	if magic in (MH_MAGIC, MH_MAGIC_64):
		order = "<"
	elif magic in (MH_CIGAM, MH_CIGAM_64):
		order = ">"
	else:
		return None
	header = MACH_HEADER_64_SIZE if magic in (MH_MAGIC_64, MH_CIGAM_64) else MACH_HEADER_SIZE
	if len(data) < base + header:
		return None
	cputype, _, _, ncmds, sizeofcmds = struct.unpack_from(order + "iIIII", data, base + 4)
	offset, end = base + header, base + header + sizeofcmds
	minimum = None
	for _ in range(ncmds):
		if offset + 8 > min(end, len(data)):
			break
		cmd, cmdsize = struct.unpack_from(order + "II", data, offset)
		if cmd == LC_BUILD_VERSION and offset + 16 <= len(data):
			platform, minos = struct.unpack_from(order + "II", data, offset + 8)
			if platform == PLATFORM_MACOS:
				minimum = minos
		elif cmd == LC_VERSION_MIN_MACOSX and offset + 12 <= len(data):
			minimum = struct.unpack_from(order + "I", data, offset + 8)[0]
		if cmdsize < 8:
			break
		offset += cmdsize
	return CPU_TYPES.get(cputype & 0xffffffff, hex(cputype & 0xffffffff)), minimum


def minimums(data):
	"""[(arch, minimum word or None)] of a thin or universal Mach-O, or None when the bytes are neither."""
	if len(data) >= 8:
		magic, count = struct.unpack_from(">II", data, 0)
		if magic in (FAT_MAGIC, FAT_MAGIC_64) and count < JAVA_MAJOR_OLDEST:
			entry, size = (FAT_ARCH_64_SIZE, ">iiQQ") if magic == FAT_MAGIC_64 else (FAT_ARCH_SIZE, ">iiII")
			found = []
			for i in range(count):
				at = 8 + i * entry
				if at + entry > len(data):
					return None
				offset = struct.unpack_from(size, data, at)[2]
				thin = thin_minimum(data, offset)
				if thin is None:
					return None
				found.append(thin)
			return found
	thin = thin_minimum(data, 0)
	return [thin] if thin else None


def scan(tree):
	"""Every Mach-O file of the tree (links not followed), in path order: [(relative path, [(arch, minimum)])]."""
	tree = Path(tree)
	results = []
	for path in sorted(p for p in tree.rglob("*") if p.is_file() and not p.is_symlink()):
		with open(path, "rb") as f:
			head = f.read(8)
			if len(head) < 4:
				continue
			first = struct.unpack_from("<I", head, 0)[0]
			if first not in (MH_MAGIC, MH_MAGIC_64, MH_CIGAM, MH_CIGAM_64) and head[:4] not in (
					b"\xca\xfe\xba\xbe", b"\xca\xfe\xba\xbf"):
				continue
			found = minimums(head + f.read())
		if found:
			results.append((path.relative_to(tree).as_posix(), found))
	return results


def over(results, floor):
	"""The messages for every arch of every file that asks for a macOS newer than floor (a "12.0" string)."""
	limit = version_word(floor)
	return [f"{path} ({arch}): macOS {version_text(minimum)}, over {floor}"
		for path, found in results for arch, minimum in found if minimum is not None and minimum > limit]


def newest(results):
	words = [m for _, found in results for _, m in found if m is not None]
	return max(words) if words else None


def step_below(word):
	"""The floor one step below a minimum: 12.0 for 12.1, 11.0 for 12.0 (the control's floor)."""
	major, minor = word >> 16, (word >> 8) & 0xff
	return f"{major}.{minor - 1}" if minor else f"{major - 1}.0"


def main():
	ap = argparse.ArgumentParser(description="every Mach-O of a folder against the oldest macOS the package runs on")
	ap.add_argument("folder", type=Path)
	ap.add_argument("--floor", default=MACOS_DEPLOYMENT_TARGET)
	ap.add_argument("--list", action="store_true", help="every Mach-O file with its archs and minimum")
	ap.add_argument("--control", action="store_true", help="the floor one step below the newest must find one over")
	args = ap.parse_args()
	results = scan(args.folder)
	if args.list:
		for path, found in results:
			print(path, " ".join(f"{arch}={version_text(m)}" for arch, m in found))
	bad = over(results, args.floor)
	for line in bad:
		print("over:", line)
	top = newest(results)
	print(f"macos_floor: {len(results)} Mach-O files, newest minimum macOS {version_text(top)}, floor {args.floor}, "
		f"{len(bad)} over")
	failed = bool(bad) or not results
	if not results:
		print("macos_floor: no Mach-O file in the folder: nothing was checked")
	if args.control and top is not None:
		below = step_below(top)
		caught = over(results, below)
		print(f"macos_floor: control, floor {below}: {len(caught)} over ({'fails as it must' if caught else 'FAIL'})")
		failed = failed or not caught
	print(f"macos_floor: {'FAIL' if failed else 'PASS'}")
	return 1 if failed else 0


if __name__ == "__main__":
	sys.exit(main())
