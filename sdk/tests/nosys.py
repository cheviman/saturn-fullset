"""
Name:         nosys.py
Description:  A program outside Janus that calls abort(), linked with -specs=nosys.specs as SaturnRingLib links,
              links with the toolchain and runs in the emulator to a known stop (nosys.specs' _exit: interrupt
              mask 15 and a loop); the control, the same link without the specs file, fails to link on __exit.
              No cmake project is built: the toolchain is called directly.
Version:      0.1.2
Created:      03-12-2026
Modified:     16-12-2026 (0.1.2: frames counted from power on with the console drive's boot, #832),
              09-12-2026 (0.1.1: hello's build in the reference tree under its lock, buildtree.py, #612)
Author:       Sebastian Toyos

    py sdk/tests/nosys.py <reference build of the sdk> [--emulator ...]
"""

import argparse
import os
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

import buildlog
import buildtree
import framecheck
from sci_out import read_cache

FRAMES = 1680


def main():
	parser = argparse.ArgumentParser(description="A program outside Janus that calls abort(), linked with -specs=nosys.specs.")
	parser.add_argument("reference", help="the reference build of the sdk (its CMakeCache.txt)")
	parser.add_argument("--keep", metavar="FOLDER", help="run in this folder and keep it")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()

	keep = Path(args.keep).resolve() if args.keep else None
	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(f"nosys.py: {e}")
		return 2
	print(f"emulator: {run}")

	if run.kind != "native":
		print("nosys.py: --mednafen-debug and the end's registers are the native emulator's (chevoz_headless); "
			"htmlsaturn stays as it is", file=sys.stderr)
		return 2

	base = keep if keep else Path(tempfile.mkdtemp(prefix="janus-nosys-"))
	base.mkdir(parents=True, exist_ok=True)
	try:
		build = Path(args.reference).resolve()
		cache = build / "CMakeCache.txt"
		if not cache.is_file():
			print(f"not found: {cache}")
			return 1
		entries = read_cache(cache)

		# The toolchain the reference build was configured with: its bin/ folder, as sdk/cmake/sh2eb-elf.cmake names it.
		toolchain = entries.get("SATURN_TOOLCHAIN")
		if not toolchain:
			print("FAIL: SATURN_TOOLCHAIN not in CMakeCache.txt")
			return 1
		exe = ".exe" if os.name == "nt" else ""
		bin_dir = Path(toolchain) / "bin"
		gcc = bin_dir / f"sh2eb-elf-gcc{exe}"
		objcopy_path = bin_dir / f"sh2eb-elf-objcopy{exe}"
		nm_path = bin_dir / f"sh2eb-elf-nm{exe}"

		sources_dir = Path(__file__).resolve().parent / "nosys"
		start_sx = sources_dir / "start.sx"
		main_c = sources_dir / "main.c"

		if not start_sx.is_file() or not main_c.is_file():
			print(f"FAIL: sources not found in {sources_dir}")
			return 1

		start_obj = base / "start.o"
		main_obj = base / "main.o"

		# Compile start.sx (no -std/-Werror for assembly)
		cmd = [str(gcc), "-m2", "-mb", "-c", str(start_sx), "-o", str(start_obj)]
		r = subprocess.run(cmd, capture_output=True, text=True)
		if r.returncode:
			print(buildlog.command_failure(cmd, r))
			return 1

		# Compile main.c
		cmd = [str(gcc), "-m2", "-mb", "-O2", "-std=c11", "-Wall", "-Wextra", "-Werror", "-c", str(main_c), "-o", str(main_obj)]
		r = subprocess.run(cmd, capture_output=True, text=True)
		if r.returncode:
			print(buildlog.command_failure(cmd, r))
			return 1

		# Link command base
		link_base = [str(gcc), "-m2", "-mb", "-nostartfiles", "-Xlinker", "-e", "-Xlinker", "___Start",
			"-Wl,-Ttext=0x06004000", str(start_obj), str(main_obj)]

		# Control: must fail
		control_elf = base / "control.elf"
		cmd = link_base + ["-o", str(control_elf)]
		r = subprocess.run(cmd, capture_output=True, text=True)
		if r.returncode == 0:
			print("FAIL control: link succeeded, expected failure on __exit")
			return 1
		if "undefined reference to `__exit'" not in r.stderr:
			print(f"FAIL control: link failed but not on __exit\n{r.stderr[-2000:]}")
			return 1
		print("ok   control: link failed on __exit")

		# Test: must succeed
		program_elf = base / "program.elf"
		cmd = link_base + ["-specs=nosys.specs", "-o", str(program_elf)]
		r = subprocess.run(cmd, capture_output=True, text=True)
		if r.returncode:
			print(buildlog.command_failure(cmd, r))
			return 1
		print("ok   test: link succeeded with -specs=nosys.specs")

		# nm -S to find __exit
		cmd = [str(nm_path), "-S", str(program_elf)]
		r = subprocess.run(cmd, capture_output=True, text=True)
		if r.returncode:
			print(buildlog.command_failure(cmd, r))
			return 1

		exit_start = None
		exit_size = None
		symbols = []
		for line in r.stdout.splitlines():
			parts = line.split()
			if len(parts) >= 4 and parts[3] == "__exit":
				try:
					addr = int(parts[0], 16)
					size = int(parts[1], 16) if parts[1] != "-" else None
					if parts[2] == "T":
						exit_start = addr
						exit_size = size
						break
				except ValueError:
					pass
			# Collect all symbols for fallback size calculation
			if len(parts) >= 3:
				try:
					addr = int(parts[0], 16)
					symbols.append((addr, parts[3] if len(parts) >= 4 else parts[2]))
				except ValueError:
					pass

		if exit_start is None:
			print("FAIL nm: __exit not found as T symbol")
			return 1

		if exit_size is None:
			# Find next higher symbol address
			symbols.sort()
			next_addr = None
			for addr, name in symbols:
				if addr > exit_start:
					next_addr = addr
					break
			if next_addr is None:
				print("FAIL nm: could not determine size of __exit")
				return 1
			exit_size = next_addr - exit_start

		print(f"ok   nm: __exit at {hex(exit_start)}, size {exit_size}")

		# The IP.BIN's loader jumps to the first read address: the entry has to be there.
		if not re.search(r"^0*6004000 .*T ___Start$", r.stdout, re.MULTILINE):
			print("FAIL nm: ___Start is not at 0x06004000")
			return 1

		# Prepare disc
		disc = base / "disc"
		disc.mkdir(parents=True, exist_ok=True)

		# The default linker script places .stack, its mark of the stack's top, near 0x40000000: kept in the binary, the
		# gap from the program to it would be written out too (measured: 973 MB).
		cmd = [str(objcopy_path), "-O", "binary", "-R", ".stack", str(program_elf), str(disc / "A.BIN")]
		r = subprocess.run(cmd, capture_output=True, text=True)
		if r.returncode:
			print(buildlog.command_failure(cmd, r))
			return 1

		# Copy IP.BIN, ABS.TXT, BIB.TXT, CPY.TXT from hello.cd
		hello_cd = build / "samples" / "hello" / "hello.cd"
		ip_bin = hello_cd / "IP.BIN"
		# One build at a time in the reference tree, held until hello's files are copied out of it (#612).
		with buildtree.lock(build):
			if not ip_bin.is_file():
				cmake = os.environ.get("CMAKE") or entries.get("CMAKE_COMMAND") or "cmake"
				cmd = [cmake, "--build", str(build), "--target", "hello_disc"]
				r = subprocess.run(cmd, capture_output=True, text=True)
				if r.returncode:
					print(buildlog.command_failure(cmd, r))
					return 1

			for name in ("IP.BIN", "ABS.TXT", "BIB.TXT", "CPY.TXT"):
				src = hello_cd / name
				if src.is_file():
					shutil.copy2(src, disc / name)
				else:
					print(f"FAIL: {src} not found")
					return 1

		# Run emulator
		debug_file = base / "debug.txt"
		cmd = [str(run.path), str(disc), str(FRAMES), run.bios, "--mednafen-debug", str(debug_file)]
		r = subprocess.run(cmd, capture_output=True, text=True)
		if r.returncode != 0:
			print(f"FAIL run: exit {r.returncode}\n{r.stderr[-2000:]}")
			return 1

		failed = 0

		# Check 1: debug file content
		try:
			debug_bytes = debug_file.read_bytes()
			debug_text = debug_bytes.decode("ascii")
		except (OSError, UnicodeDecodeError) as e:
			print(f"FAIL debug file: {e}")
			failed += 1
			debug_text = None

		if debug_text is not None:
			if debug_text == "before abort\n":
				print("ok   debug: 'before abort\\n'")
			else:
				print(f"FAIL debug: expected 'before abort\\n', got {debug_text!r}")
				failed += 1

		# Check 2: stdout has master pc line with imask 15
		pc_hex = None
		imask_val = None
		for line in r.stdout.splitlines():
			m = re.match(r"master pc: (0x)?([0-9a-fA-F]+) sr: (0x)?([0-9a-fA-F]+) imask: (\d+) halted: .*", line)
			if m:
				pc_hex = m.group(2)
				imask_val = int(m.group(5))
				break

		if pc_hex is None:
			print("FAIL stdout: no 'master pc' line found")
			failed += 1
		else:
			if imask_val == 15:
				print(f"ok   stdout: imask {imask_val}")
			else:
				print(f"FAIL stdout: imask {imask_val}, not 15")
				failed += 1

			# Check 3: pc inside __exit
			pc = int(pc_hex, 16)
			if exit_start <= pc < exit_start + exit_size:
				print(f"ok   pc: {hex(pc)} inside __exit ({hex(exit_start)}..{hex(exit_start + exit_size)})")
			else:
				print(f"FAIL pc: {hex(pc)} not inside __exit ({hex(exit_start)}..{hex(exit_start + exit_size)})")
				failed += 1

		if failed:
			print(f"FAIL {failed} checks")
			return 1
		print("ok")
		return 0
	finally:
		if not keep:
			shutil.rmtree(base, ignore_errors=True)


if __name__ == "__main__":
	sys.exit(main())
