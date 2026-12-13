#!/usr/bin/env python3
"""
Name:         glibc_ceiling.py
Description:  The release's glibc/libstdc++ ceiling (#723): the Linux package must run on glibc 2.35 (Ubuntu
              22.04, the base it is built on), so no host program may ask for a higher glibc or libstdc++ symbol
              version; the script lists the highest of each per program and fails when one is over.
Version:      0.1.0
Created:      13-12-2026
Modified:     13-12-2026
Author:       Sebastian Toyos

    python3 tools/package/glibc_ceiling.py <folder> [--glibc 2.35] [--glibcxx 3.4.30] [--list] [--control]

The folder is the tree package.py archives: every file that is a 64-bit ELF executable or shared object (the
SH-2 and 68000 objects are 32-bit, so they are ignored) is read for its .gnu.version_r entries. A program with
no such section needs no version and is listed as "-".

With --control it also checks itself (#723: a check has a control): it compares again with the glibc ceiling one
step below the highest glibc version found, and that must find a program over; if it finds none the ceiling
proves nothing and the script fails.
"""

import argparse
import os
import re
import struct
import sys
from pathlib import Path

# The System V gABI's ELF header (chapter 4, "ELF Header"): the first four bytes of every ELF file, and the class
# and data encodings of the identification.
EI_MAG0 = 0
EI_CLASS = 4
EI_DATA = 5
ELFMAG = b"\x7fELF"
ELFCLASS64 = 2
ELFDATA2LSB = 1
ELFDATA2MSB = 2

# The same header, 64-bit: the section header table's offset, entry size and entry count.
E_SHOFF = 0x28
E_SHENTSIZE = 0x3A
E_SHNUM = 0x3C

# The gABI's 64-bit section header (chapter 4, "Sections"): its type, offset, size, link and info fields.
SH_TYPE = 4
SH_OFFSET = 0x18
SH_SIZE = 0x20
SH_LINK = 0x28
SH_INFO = 0x2C

# .gnu.version_r's type, the section GNU ld writes for the symbol versions a program needs (the Linux Standard
# Base Core specification, "Symbol Versioning", Version Requirements).
SHT_GNU_VERNEED = 0x6FFFFFFE

# The same specification's Verneed and Vernaux entries: 16 bytes each, the fields as below.
VERNEED_SIZE = 16
VN_VERSION = 0
VN_CNT = 2
VN_FILE = 4
VN_AUX = 8
VN_NEXT = 12
VERNAUX_SIZE = 16
VNA_HASH = 0
VNA_FLAGS = 4
VNA_OTHER = 6
VNA_NAME = 8
VNA_NEXT = 12

# The version names that mean a glibc or a libstdc++ symbol; GLIBC_PRIVATE and the CXXABI_ ones are not versions
# of the library's interface, so they are ignored.
GLIBC_RE = re.compile(r"^GLIBC_([0-9]+(\.[0-9]+)*)$")
GLIBCXX_RE = re.compile(r"^GLIBCXX_([0-9]+(\.[0-9]+)*)$")

# The base the package is built on, Ubuntu 22.04 (Sebas, 13-12-2026): glibc 2.35, and the libstdc++ of its GCC 12
# runtime, whose newest symbol version is GLIBCXX_3.4.30 (both read in WSL's Ubuntu 22.04: ldd --version, and
# strings on /usr/lib/x86_64-linux-gnu/libstdc++.so.6).
GLIBC_CEILING = "2.35"
GLIBCXX_CEILING = "3.4.30"


def version_tuple(text):
	"""The version as a tuple of ints, so that 2.9 compares below 2.10 as it must."""
	return tuple(int(n) for n in text.split("."))


def name_at(table, offset):
	"""The NUL-terminated string at table+offset; "" when it would run past the section."""
	if offset >= len(table):
		return ""
	end = table.find(b"\x00", offset)
	if end < 0:
		return ""
	return table[offset:end].decode("ascii", "replace")


def elf_versions(path):
	"""(glibc, libstdc++) as tuples of ints, or None when the file is not a 64-bit ELF."""
	try:
		data = Path(path).read_bytes()
	except OSError:
		# A file that cannot be read is not a program of the package; the rest of the folder still counts.
		return None
	if len(data) < 64 or data[EI_MAG0:EI_MAG0 + 4] != ELFMAG:
		return None
	if data[EI_CLASS] != ELFCLASS64:
		# The SH-2 and 68000 objects are 32-bit: their versions are not the host's.
		return None
	order = "<" if data[EI_DATA] == ELFDATA2LSB else ">" if data[EI_DATA] == ELFDATA2MSB else None
	if order is None:
		return None
	e_shoff = struct.unpack_from(order + "Q", data, E_SHOFF)[0]
	e_shentsize = struct.unpack_from(order + "H", data, E_SHENTSIZE)[0]
	e_shnum = struct.unpack_from(order + "H", data, E_SHNUM)[0]
	glibc = None
	glibcxx = None
	for i in range(e_shnum):
		base = e_shoff + i * e_shentsize
		if base + e_shentsize > len(data):
			break
		sh_type = struct.unpack_from(order + "I", data, base + SH_TYPE)[0]
		if sh_type != SHT_GNU_VERNEED:
			continue
		sh_offset = struct.unpack_from(order + "Q", data, base + SH_OFFSET)[0]
		sh_link = struct.unpack_from(order + "I", data, base + SH_LINK)[0]
		sh_info = struct.unpack_from(order + "I", data, base + SH_INFO)[0]
		# The names live in the section sh_link points at, a SHT_STRTAB; its offset and size are the same fields.
		if sh_link >= e_shnum or e_shoff + sh_link * e_shentsize + SH_SIZE + 8 > len(data):
			return (glibc, glibcxx)
		strtab_off = struct.unpack_from(order + "Q", data, e_shoff + sh_link * e_shentsize + SH_OFFSET)[0]
		strtab_end = strtab_off + struct.unpack_from(order + "Q", data, e_shoff + sh_link * e_shentsize + SH_SIZE)[0]
		table = data[strtab_off:min(strtab_end, len(data))]
		pos = sh_offset
		for _ in range(sh_info):
			if pos + VERNEED_SIZE > len(data):
				break
			vn_cnt = struct.unpack_from(order + "H", data, pos + VN_CNT)[0]
			vn_aux = struct.unpack_from(order + "I", data, pos + VN_AUX)[0]
			vn_next = struct.unpack_from(order + "I", data, pos + VN_NEXT)[0]
			apos = pos + vn_aux
			for _ in range(vn_cnt):
				if apos + VERNAUX_SIZE > len(data):
					break
				vna_name = struct.unpack_from(order + "I", data, apos + VNA_NAME)[0]
				vna_next = struct.unpack_from(order + "I", data, apos + VNA_NEXT)[0]
				name = name_at(table, vna_name)
				m = GLIBC_RE.match(name)
				if m:
					t = version_tuple(m.group(1))
					if glibc is None or t > glibc:
						glibc = t
				else:
					m = GLIBCXX_RE.match(name)
					if m:
						t = version_tuple(m.group(1))
						if glibcxx is None or t > glibcxx:
							glibcxx = t
				if vna_next == 0:
					break
				apos += vna_next
			if vn_next == 0:
				break
			pos += vn_next
		# A program needs at most one Verneed section; the rest of the table is of no interest.
		break
	return (glibc, glibcxx)


def scan(folder):
	"""Sorted (relative path, glibc, libstdc++) for every 64-bit ELF of the folder, links not followed."""
	root = Path(folder)
	results = []
	for dirpath, dirnames, filenames in os.walk(root, followlinks=False):
		dirnames.sort()
		for name in sorted(filenames):
			path = Path(dirpath) / name
			if path.is_symlink():
				continue
			versions = elf_versions(path)
			if versions is None:
				continue
			results.append((path.relative_to(root).as_posix(), versions[0], versions[1]))
	results.sort(key=lambda r: r[0])
	return results


def over(results, glibc_ceiling, glibcxx_ceiling):
	"""(the programs over the ceilings, one message per program and kind)."""
	gc = version_tuple(glibc_ceiling)
	gxc = version_tuple(glibcxx_ceiling)
	bad = set()
	messages = []
	for rel, glibc, glibcxx in results:
		if glibc is not None and glibc > gc:
			messages.append(f"glibc_ceiling: {rel} needs GLIBC_{'.'.join(map(str, glibc))} "
				f"over the ceiling GLIBC_{'.'.join(map(str, gc))}")
			bad.add(rel)
		if glibcxx is not None and glibcxx > gxc:
			messages.append(f"glibc_ceiling: {rel} needs GLIBCXX_{'.'.join(map(str, glibcxx))} "
				f"over the ceiling GLIBCXX_{'.'.join(map(str, gxc))}")
			bad.add(rel)
	return bad, messages


def highest(results, index):
	"""The highest version of one kind found, or None."""
	best = None
	for r in results:
		v = r[index]
		if v is not None and (best is None or v > best):
			best = v
	return best


def show(v):
	return "-" if v is None else ".".join(map(str, v))


def main(argv):
	ap = argparse.ArgumentParser(
		description="No host program asks for a glibc or libstdc++ version over the ceiling (#723).")
	ap.add_argument("folder", type=Path)
	ap.add_argument("--glibc", default=GLIBC_CEILING, help=f"the glibc ceiling (Ubuntu 22.04: {GLIBC_CEILING})")
	ap.add_argument("--glibcxx", default=GLIBCXX_CEILING,
		help=f"the libstdc++ ceiling (Ubuntu 22.04: {GLIBCXX_CEILING})")
	ap.add_argument("--list", action="store_true", help="one line per program, sorted by path")
	ap.add_argument("--control", action="store_true", help="also check that the comparison can fail")
	args = ap.parse_args(argv)

	folder = args.folder.resolve()
	results = scan(folder)
	if not results:
		print(f"glibc_ceiling: no 64-bit ELF program in {folder}", file=sys.stderr)
		sys.stderr.flush()
		return 2

	if args.list:
		for rel, glibc, glibcxx in results:
			print(f"{rel} {show(glibc)} {show(glibcxx)}")
			sys.stdout.flush()

	bad, messages = over(results, args.glibc, args.glibcxx)
	for m in messages:
		print(m)
	sys.stdout.flush()
	top_glibc = highest(results, 1)
	top_glibcxx = highest(results, 2)
	if messages:
		# How many programs are over, not how many messages: a program can be over both ceilings.
		print(f"glibc_ceiling: FAIL ({len(bad)} of {len(results)} programs over "
			f"GLIBC_{args.glibc} / GLIBCXX_{args.glibcxx})")
		sys.stdout.flush()
		code = 1
	else:
		print(f"glibc_ceiling: PASS ({len(results)} programs, highest GLIBC_{show(top_glibc)}, "
			f"GLIBCXX_{show(top_glibcxx)})")
		sys.stdout.flush()
		code = 0

	if not args.control:
		return code

	# The control: one step below the highest glibc found must put something over, or the ceiling proves nothing.
	if top_glibc is None:
		print("glibc_ceiling: control cannot run, no program asks for a glibc version")
		sys.stdout.flush()
		return 1
	lowered = top_glibc[:-1] + (top_glibc[-1] - 1,)
	if lowered[-1] < 0:
		print("glibc_ceiling: control cannot run, the highest glibc version is 0")
		sys.stdout.flush()
		return 1
	found, _ = over(results, ".".join(map(str, lowered)), args.glibcxx)
	if not found:
		print("glibc_ceiling: control PASSED, so the check can't fail")
		sys.stdout.flush()
		return 1
	print(f"glibc_ceiling: control FAIL as it must (ceiling GLIBC_{show(lowered)}: {len(found)} programs over)")
	sys.stdout.flush()
	return code


if __name__ == "__main__":
	sys.exit(main(sys.argv[1:]))
