#!/usr/bin/env python3
"""
Name:         program_file.py
Description:  A program's file holds no byte of its .bss (#1112): every <name>.elf with its <name>.bin in a build.
Version:      0.1.0
Created:      28-12-2026
Modified:     28-12-2026
Author:       Sebastian Toyos

Why: the file (A.BIN on a disc) is objcopy -O binary of the ELF, the memory from the code's first address to the last
loaded section's end. janus.x loaded the cache-through partition after .bss, so objcopy filled .bss with zeros, which
the BIOS read from the disc (379,936 of a game's 968,936 bytes). __sys_init clears .bss anyway (kernel/sys/init.c).

The file's first byte is the lowest address of the ELF's code, the cache-through partition's addresses above it and
the sections objcopy leaves out (.lwram*, .overlay*) not counted, as satsym embed takes it. A program with its crash
symbols (CRASH_SYMBOLS, on in Debug) has its table at ___end, after .bss, so its file holds the zeros: it is listed
apart, not judged, told by the table's size in ___crash_symbols (the file's, which satsym embed wrote).

    py sdk/tests/program_file.py <build> [--control]

--control judges each file as the layout before #1112 wrote it, zeros up to .bss's end: it must fail, on every
program whose .bss holds something (exit 1; exit 2 if one passed, so the check doesn't see what it checks).
"""

import argparse
import struct
import sys
from pathlib import Path

EM_SH = 42			# the ELF specification's e_machine of SuperH
SHT_SYMTAB = 2
SHT_NOBITS = 8
SHF_ALLOC = 0x2
SHF_EXECINSTR = 0x4
# What saturn.cmake's objcopy leaves out of a program's binary (#502, #905).
LEFT_OUT = (".lwram", ".overlay")


def read_elf(path):
	"""(sections, symbols) of a big-endian SH ELF32, or None for anything else: {name: (type, flags, addr, size)},
	{name: value}."""
	data = path.read_bytes()
	if len(data) < 52 or data[:6] != b"\x7fELF\x01\x02" or struct.unpack_from(">H", data, 0x12)[0] != EM_SH:
		return None
	shoff = struct.unpack_from(">I", data, 0x20)[0]
	shentsize, shnum, shstrndx = struct.unpack_from(">HHH", data, 0x2E)
	headers = [struct.unpack_from(">10I", data, shoff + i * shentsize) for i in range(shnum)]

	def text(table, at):
		start = headers[table][4] + at
		return data[start:data.index(b"\0", start)].decode("latin-1")

	sections, symbols = {}, {}
	for name, kind, flags, addr, offset, size, link, _, _, entsize in headers:
		sections[text(shstrndx, name)] = (kind, flags, addr, size)
		if kind == SHT_SYMTAB:
			for at in range(offset, offset + size, entsize):
				st_name, value = struct.unpack_from(">II", data, at)
				shndx = struct.unpack_from(">H", data, at + 14)[0]
				if shndx != 0:
					symbols[text(link, st_name)] = value
	return sections, symbols


def judge(sections, symbols, binary):
	"""(bytes of .bss in the file, .bss's size, has the symbols' table), or None for a program with no .bss."""
	if ".bss" not in sections:
		return None
	_, _, bss, bss_size = sections[".bss"]
	code = [addr for name, (_, flags, addr, size) in sections.items()
		if flags & SHF_ALLOC and flags & SHF_EXECINSTR and size and not name.startswith(LEFT_OUT)]
	if not code:
		return None
	origin = min(code)
	held = max(0, min(len(binary), bss - origin + bss_size) - (bss - origin))
	table = False
	if "___crash_symbols" in symbols:
		# symbols_t (kernel/crash/crash.c): the mark, then the table's size.
		at = symbols["___crash_symbols"] - origin + 4
		if 0 <= at and at + 4 <= len(binary):
			table = struct.unpack_from(">I", binary, at)[0] != 0
	return held, bss_size, table


def main():
	parser = argparse.ArgumentParser(description="A program's file holds no byte of its .bss (#1112).")
	parser.add_argument("build", help="a build of the sdk, or of a program: every .elf with its .bin under it")
	parser.add_argument("--control", action="store_true",
		help="judge each file as the layout before #1112 wrote it: it must fail")
	args = parser.parse_args()

	build = Path(args.build).resolve()
	judged, failed, embedded, empty = [], [], [], 0
	for elf in sorted(build.rglob("*.elf")):
		bin_path = elf.with_suffix(".bin")
		if not bin_path.is_file():
			continue
		parsed = read_elf(elf)
		if parsed is None:
			continue
		sections, symbols = parsed
		binary = bin_path.read_bytes()
		if args.control and ".bss" in sections:
			# Zeros up to .bss's end, as objcopy wrote them when a loaded section came after it.
			_, _, bss, bss_size = sections[".bss"]
			code = min(addr for _, (_, flags, addr, size) in sections.items()
				if flags & SHF_EXECINSTR and size)
			binary = binary.ljust(bss - code + bss_size, b"\0")
		verdict = judge(sections, symbols, binary)
		if verdict is None:
			continue
		held, bss_size, table = verdict
		name = elf.relative_to(build).as_posix()
		if table and not args.control:
			embedded.append(name)
		elif bss_size == 0:
			empty += 1
		else:
			judged.append(name)
			if held:
				failed.append(f"{name}: {held} bytes of .bss ({bss_size}) in {bin_path.name} "
					f"({len(binary)} bytes)")

	for line in failed:
		print(f"FAIL {line}")
	for name in embedded:
		print(f"symbols {name}: its crash symbols' table goes after .bss, not judged")
	print(f"program_file: {len(judged)} programs judged, {len(failed)} with .bss in their file, "
		f"{len(embedded)} with crash symbols, {empty} with an empty .bss")
	if not judged:
		print("FAIL: no program to judge")
		return 1
	if args.control:
		if len(failed) != len(judged):
			print(f"FAIL control: {len(judged) - len(failed)} programs passed with .bss in their file")
			return 2
		print("control: every program fails, as it must")
		return 1
	return 1 if failed else 0


if __name__ == "__main__":
	sys.exit(main())
