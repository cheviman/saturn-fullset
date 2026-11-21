#!/usr/bin/env python3
"""
Name:         builtin_assets.py
Description:  saturn_add_disc's BUILTIN_ASSETS links a file as libjanus's bin2o links it: the same
              symbols, section, flags, alignment and bytes (#89).
Version:      0.1.0
Created:      21-11-2026
Modified:     21-11-2026
Author:       Sebastian Toyos

Why a reference object: bin2o (sdk/janus/tools/bin2o/bin2o) is a shell script our build can't run on
every platform, so saturn.cmake does its three steps itself. The reference builtin_assets/blob.o beside
this file is bin2o's own output, made once in WSL with binutils 2.44 (the toolchain's version) by
`bin2o assets/blob.bin blob blob.o` from a folder whose assets/blob.bin holds the 13 bytes 01..0d, with
JANUS_INSTALL_ROOT the toolchain's root and JANUS_ARCH_SH_PREFIX sh2eb-elf.

13 bytes because it is not a multiple of .ALIGN 2's 4 bytes, so the size the section is rounded up to
is checked too.

Four views, read with the toolchain's own nm, objdump and readelf, because they are what the link reads
of the object: the symbols (nm), the sections with their sizes, flags and alignment (objdump -h), the
bytes of .rodata (objdump -s) and the ELF header's flags (readelf -h).

The control: a second asset, a second copy of the same bytes under the symbol `other`, must differ from
the reference in the symbols view and in nothing else, so a comparison that sees nothing can't pass. It
is a second file and not the same file twice because bin2o also names the start and end symbols after
the file's path, and two objects built from one path would define those twice and fail to link.

    py sdk/tests/builtin_assets.py <installed Janus> [--keep <folder>]

CMAKE in the environment picks the cmake to run (default: the one on PATH). SATURN_HOST_TOOLS in the
environment, when set, is passed to the configure as -DSATURN_HOST_TOOLS.
"""

import difflib
import os
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

# The reference's input: 13 bytes, not a multiple of .ALIGN 2's 4 bytes (see the header).
BLOB = bytes(range(1, 14))
# bin2o's own output for BLOB under the symbol blob, made once in WSL (see the header).
REFERENCE = Path(__file__).resolve().parent / "builtin_assets" / "blob.o"
# The four views (see the header), in the order they are compared.
VIEWS = ("symbols", "sections", "bytes", "elf flags")

# The program: the difference of the two end symbols links the section's size in, and other[0] the control.
MAIN_C = """\
extern const unsigned char blob[];
extern const unsigned char blob_end[];
extern const unsigned char other[];
int main(void) {
\tvolatile unsigned int n = (unsigned int)(blob_end - blob) + other[0];
\t(void)n;
\tfor (;;) {
\t}
\treturn 0;
}
"""


def tool(prefix, name):
	"""The tool's path: prefix + name, plus .exe when that file exists and the plain one doesn't."""
	plain = prefix + name
	exe = plain + ".exe"
	if not os.path.exists(plain) and os.path.exists(exe):
		return exe
	return plain


def run(argv):
	"""Run argv as a list (never through a shell) and return its stdout as text."""
	result = subprocess.run(argv, capture_output=True, text=True, errors="replace")
	if result.returncode:
		raise RuntimeError(f"{' '.join(argv)} (exit {result.returncode})\n{result.stderr.strip()}")
	return result.stdout


def view(prefix, obj, name):
	"""The lines of one view for one object, as a list of strings."""
	if name == "symbols":
		out = run([tool(prefix, "nm"), obj])
		return sorted(line.rstrip() for line in out.splitlines() if line.strip())

	if name == "sections":
		out = run([tool(prefix, "objdump"), "-h", obj])
		lines = out.splitlines()
		start = None
		for i, line in enumerate(lines):
			if line.rstrip() == "Sections:":
				start = i + 1
				break
		if start is None:
			return []
		return [re.sub(r"\s+", " ", line).strip() for line in lines[start:]]

	if name == "bytes":
		out = run([tool(prefix, "objdump"), "-s", "-j", ".rodata", obj])
		lines = out.splitlines()
		for i, line in enumerate(lines):
			if line.startswith("Contents of section"):
				return lines[i:]
		return []

	if name == "elf flags":
		out = run([tool(prefix, "readelf"), "-h", obj])
		for line in out.splitlines():
			if "Flags:" in line:
				return [line.strip()]
		return []

	raise ValueError(f"unknown view: {name}")


def compare(reference, ours, prefix):
	"""The (view name, diff lines) of the views that differ; empty when all four are the same."""
	differences = []
	for name in VIEWS:
		reference_lines = view(prefix, reference, name)
		our_lines = view(prefix, ours, name)
		if reference_lines == our_lines:
			continue
		diff = list(difflib.unified_diff(reference_lines, our_lines,
			fromfile="bin2o", tofile="ours", lineterm=""))
		differences.append((name, diff))
	return differences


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


def write_project(project, builtin_assets):
	"""Write <project>: assets/blob.bin, assets/other.bin, main.c, and CMakeLists.txt with the assets."""
	(project / "assets").mkdir(parents=True, exist_ok=True)
	(project / "assets" / "blob.bin").write_bytes(BLOB)
	(project / "assets" / "other.bin").write_bytes(BLOB)
	(project / "main.c").write_text(MAIN_C, encoding="utf-8")
	(project / "CMakeLists.txt").write_text(
		"cmake_minimum_required(VERSION 3.21)\n"
		"project(game LANGUAGES C CXX ASM)\n"
		"find_package(Janus 0.1 REQUIRED)\n"
		f"saturn_add_disc(game SOURCES main.c BUILTIN_ASSETS {builtin_assets})\n", encoding="utf-8")


def main():
	args = sys.argv[1:]
	keep = None
	if "--keep" in args:
		i = args.index("--keep")
		if i + 1 >= len(args):
			print("--keep needs a folder")
			return 2
		keep = Path(args[i + 1]).resolve()
		del args[i:i + 2]
	if len(args) != 1:
		print(f"usage: {sys.argv[0]} <installed Janus> [--keep <folder>]")
		return 2

	prefix = Path(args[0]).resolve()
	toolchain = prefix / "share" / "janus" / "cmake" / "sh2eb-elf.cmake"
	cmake = os.environ.get("CMAKE", "cmake")
	host_tools = os.environ.get("SATURN_HOST_TOOLS")
	for path in (toolchain, REFERENCE):
		if not path.is_file():
			print(f"not found: {path}")
			return 1

	base = keep if keep else Path(tempfile.mkdtemp(prefix="janus-builtin-"))
	base.mkdir(parents=True, exist_ok=True)
	game = base / "game"
	if game.exists():
		print(f"{game} already exists")
		return 1
	try:
		# The project: blob under `blob` and the same bytes, from a second path, under the control `other`.
		write_project(game, "assets/blob.bin blob assets/other.bin other")
		configure = [cmake, "-S", str(game), "-B", str(game / "build"), "-G", "Ninja",
			"-DCMAKE_BUILD_TYPE=Release", "--toolchain", str(toolchain)]
		if host_tools:
			configure.append(f"-DSATURN_HOST_TOOLS={host_tools}")
		for cmd in (configure, [cmake, "--build", str(game / "build")]):
			r = subprocess.run(cmd, capture_output=True, text=True)
			if r.returncode:
				print(f"FAIL: {' '.join(cmd)} (exit {r.returncode})\n{r.stdout[-4000:]}\n{r.stderr[-4000:]}")
				return 1

		cache_path = game / "build" / "CMakeCache.txt"
		cache = read_cache(cache_path)
		if "SATURN_TOOLCHAIN" not in cache:
			print(f"FAIL: {cache_path} has no SATURN_TOOLCHAIN")
			return 1
		tools = cache["SATURN_TOOLCHAIN"] + "/bin/sh2eb-elf-"

		blob_o = game / "build" / "game.builtin" / "blob.o"
		other_o = game / "build" / "game.builtin" / "other.o"
		elf = game / "build" / "game.elf"
		iso = game / "build" / "game.iso"
		failed = False

		# 1. blob.o must be bin2o's blob.o in all four views.
		try:
			blob_diff = compare(REFERENCE, str(blob_o), tools)
		except RuntimeError as error:
			blob_diff = None
			failed = True
			print(f"FAIL: {error}")
		if blob_diff:
			failed = True
			print(f"FAIL: blob.o differs from bin2o's reference {REFERENCE}")
			for name, diff in blob_diff:
				print(f"DIFFERS: {name}")
				for line in diff:
					print(f"  {line}")

		# 2. The control: the same bytes under `other` differ in the symbols view only.
		try:
			other_diff = compare(REFERENCE, str(other_o), tools)
		except RuntimeError as error:
			other_diff = None
			failed = True
			print(f"FAIL: {error}")
		if other_diff is not None:
			names = [name for name, _ in other_diff]
			if names != ["symbols"]:
				failed = True
				print(f"FAIL: the control other.o differs in {names}, not in the symbols view alone")

		# 3. The program links the three symbols.
		try:
			nm_lines = [line.strip() for line in run([tool(tools, "nm"), str(elf)]).splitlines()]
		except RuntimeError as error:
			nm_lines = []
			failed = True
			print(f"FAIL: {error}")
		for name in ("_blob", "_blob_end", "_other"):
			if not any(line.endswith(" " + name) for line in nm_lines):
				failed = True
				print(f'FAIL: game.elf has no nm line ending " {name}"')

		# 4. The disc was built.
		if not iso.is_file():
			failed = True
			print(f"FAIL: {iso} was not built")

		# 5. BUILTIN_ASSETS takes pairs: a lone file must fail the configure, with that message.
		odd = base / "odd"
		write_project(odd, "assets/blob.bin")
		cmd = [cmake, "-S", str(odd), "-B", str(odd / "build"), "-G", "Ninja",
			"-DCMAKE_BUILD_TYPE=Release", "--toolchain", str(toolchain)]
		if host_tools:
			cmd.append(f"-DSATURN_HOST_TOOLS={host_tools}")
		r = subprocess.run(cmd, capture_output=True, text=True)
		output = r.stdout + r.stderr
		if r.returncode == 0:
			failed = True
			print("FAIL: BUILTIN_ASSETS assets/blob.bin (no symbol) configured instead of failing")
		elif "BUILTIN_ASSETS takes pairs" not in output:
			failed = True
			print(f"FAIL: the odd project failed without 'BUILTIN_ASSETS takes pairs'\n{output[-4000:]}")

		if failed:
			return 1

		print("builtin_assets: blob.o has bin2o's symbols, section, flags, alignment and bytes; "
			"the control other.o differs in its symbols only; game.elf links them")
		# Information only: what the four views don't cover (the order of the symbol and string tables) the
		# link doesn't read, so a difference there wouldn't change the program.
		identical = blob_o.read_bytes() == REFERENCE.read_bytes()
		print("byte-identical to bin2o's: yes" if identical else "byte-identical to bin2o's: no")
		return 0
	finally:
		if not keep:
			shutil.rmtree(base, ignore_errors=True)


if __name__ == "__main__":
	sys.exit(main())
