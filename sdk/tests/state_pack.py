#!/usr/bin/env python3
"""
Name:         state_pack.py
Description:  The console's side of sdk/tests/state_pack (#1259) on the native emulator: builds its disc, runs it, holds the
              bytes that libbcl's packers gave there, on the master SH-2 and on the slave, to the ones the PC's
              state_pack_test gives, has the PC unpack the console's, and judges the times.
Version:      0.1.0
Created:      30-12-2026
Author:       Sebastian Toyos

    py sdk/tests/state_pack.py <repository's build of the sdk> [--test <state_pack_test>] [--keep <folder>] [--control]
        [--emulator native|PATH] [--config INI] [--bios us|eur|jp|PATH] [--bios-dir DIR]
    py sdk/tests/state_pack.py --install <an installed Janus> ...

state_pack_test is the PC's program, built here with the PC's compiler unless --test gives it. With --install there is no
build of the SDK: the disc is an installed Janus's, with this tree's packers compiled in the program.

The reference is the PC's program, whose test holds it to LZ4's own decoder and to the state itself. The control, --control,
changes one byte of each block of the console's before they are compared: all three must differ, and the PC must refuse
them or unpack another state.
"""

import argparse
import os
import subprocess
import sys
from pathlib import Path

import framecheck
import sci_project

PROJECT = "state_pack"
LAST_LINE = "state_pack: done"
# The frames' cap: the run stops on the program's last line (#621).
FRAMES = 6000
# main.c's places in VDP1 VRAM, and the file state_pack_test --write gives for each.
BLOCKS = {"whole": (0x10000, "whole.bin"), "map": (0x20000, "map.bin"), "lz4": (0x30000, "map.lz4")}
# The FRT counts every 8 cycles (cpu_frt_init(CPU_FRT_CLOCK_DIV_8), main.c), of 26.8465 MHz: NTSC at 320 dots.
TICK_CYCLES = 8
CLOCK = 26846500
# #1259: 128 KB of grids in under 5 s, each way.
SECONDS_MOST = 5.0
MAP_BYTES = 128 * 1024


def install_build(install, base):
	"""Configures and builds the disc with an installed Janus. Raises ProjectError."""
	project = Path(__file__).resolve().parent / PROJECT
	cmake = os.environ.get("CMAKE") or "cmake"
	toolchain = Path(install).resolve() / "share" / "janus" / "cmake" / "sh2eb-elf.cmake"
	for cmd in ([cmake, "-S", str(project), "-B", str(base / "build"), "-G", "Ninja", "--toolchain", str(toolchain),
			"-DCMAKE_BUILD_TYPE=Release", "-DSTATE_PACK_INSTALL=ON"],
			[cmake, "--build", str(base / "build"), "--target", f"{PROJECT}_disc"]):
		r = subprocess.run(cmd, capture_output=True, text=True)
		if r.returncode:
			raise sci_project.ProjectError(f"FAIL: {' '.join(cmd)}\n{r.stdout[-4096:]}{r.stderr[-4096:]}")


def test_build(cmake, base):
	"""Builds the PC's state_pack_test in base and returns its path. Raises ProjectError."""
	binary = base / "pc-build"
	project = Path(__file__).resolve().parent / PROJECT
	for cmd in ([cmake, "-S", str(project), "-B", str(binary), "-DCMAKE_BUILD_TYPE=Release"],
			[cmake, "--build", str(binary), "--config", "Release"]):
		r = subprocess.run(cmd, capture_output=True, text=True, errors="replace")
		if r.returncode:
			raise sci_project.ProjectError(f"FAIL: {' '.join(cmd)}\n{r.stdout[-4096:]}{r.stderr[-4096:]}")
	name = "state_pack_test.exe" if os.name == "nt" else "state_pack_test"
	# A generator of several configurations has a folder for each.
	for path in (binary / "Release" / name, binary / name):
		if path.is_file():
			return path
	raise sci_project.ProjectError(f"FAIL: {name} was not built in {binary}")


def rounds_read(lines):
	"""{name: (size, seconds to pack, seconds to unpack, same)} of the program's lines."""
	rounds = {}
	for line in lines:
		words = line.split()
		if len(words) == 8 and words[0].rstrip(":") in BLOCKS and words[1] == "size":
			seconds = [int(words[i]) * TICK_CYCLES / CLOCK for i in (4, 6)]
			rounds[words[0].rstrip(":")] = (int(words[2]), seconds[0], seconds[1], words[7] == "same")
	return rounds


def main():
	parser = argparse.ArgumentParser(description="The console's packers (#1259) on the native emulator.")
	parser.add_argument("build", nargs="?", help="the repository's build of the sdk (its CMakeCache.txt)")
	parser.add_argument("--test", metavar="PATH", help="the PC's state_pack_test, already built")
	parser.add_argument("--install", metavar="FOLDER", help="build with an installed Janus, in place of the build")
	parser.add_argument("--keep", metavar="FOLDER", help="build and run in this folder and keep it")
	parser.add_argument("--control", action="store_true", help="change the console's blocks: every one must be found out")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()
	if (args.build is None) == (args.install is None):
		parser.error("a build of the sdk or --install, one of them")
	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(f"state_pack: {e}")
		return 2
	if run.kind != "native":
		print("state_pack: --sci-out is the native emulator's (chevoz_headless, #149)", file=sys.stderr)
		return 2

	base = sci_project.folder(args.keep, "janus-state-pack-")
	try:
		cmake = os.environ.get("CMAKE") or "cmake"
		if args.install:
			install_build(args.install, base)
		else:
			_, entries = sci_project.sdk_folder(args.build)
			cmake = os.environ.get("CMAKE") or entries.get("CMAKE_COMMAND") or "cmake"
			sci_project.build(entries, Path(__file__).resolve().parent / PROJECT, base)
		dump = base / "dump"
		dump.mkdir(exist_ok=True)
		lines = [line.rstrip("\r") for line in sci_project.run_disc(run, base, PROJECT, FRAMES,
			("--dump", str(dump)), LAST_LINE)]
		if LAST_LINE not in lines:
			print(f"FAIL: no '{LAST_LINE}': {lines[-5:]}")
			return 1

		vram = (dump / "vdp1-vram.bin").read_bytes()
		test = str(Path(args.test).resolve() if args.test else test_build(cmake, base))
		pc = base / "pc"
		pc.mkdir(exist_ok=True)
		if subprocess.run([test, "--write", str(pc)]).returncode != 0:
			print("FAIL: state_pack_test --write")
			return 1

		rounds = rounds_read(lines)
		results = [("a changed byte is refused", "damaged: refused" in lines, "")]
		files = []
		for name, (offset, file) in BLOCKS.items():
			size, pack, unpack, same = rounds.get(name, (0, 0.0, 0.0, False))
			block = bytearray(vram[offset:offset + size])
			if args.control and size:
				block[size // 2] ^= 1
			path = base / file
			path.write_bytes(block)
			files.append(str(path))
			results.append((f"{name}: unpacks to the same there", same, f"{size} bytes, packed in {pack:.2f} s, "
				f"unpacked in {unpack:.2f} s"))
			results.append((f"{name}: the PC's bytes", (bytes(block) == (pc / file).read_bytes()) != args.control, ""))
		read = subprocess.run([test, "--read", *files], capture_output=True, text=True)
		found = read.stdout.count("FAIL")
		results.append(("the PC unpacks the console's", found == (len(BLOCKS) if args.control else 0), read.stdout.strip()))
		size, pack, unpack, _ = rounds.get("map", (0, 99.0, 99.0, False))
		results.append((f"{MAP_BYTES // 1024} KB of grids in under {SECONDS_MOST:g} s", max(pack, unpack) < SECONDS_MOST,
			f"{pack:.2f} and {unpack:.2f} s"))

		failed = 0
		for name, passed, detail in results:
			print(f"{'ok  ' if passed else 'FAIL'} {name}{': ' + detail if detail else ''}")
			failed += not passed
		print(f"state_pack: {failed} checks failed" if failed else ("state_pack: control: every change found" if args.control
			else "state_pack: all checks passed"))
		return 1 if failed else 0
	except sci_project.ProjectError as e:
		print(e)
		return 1
	finally:
		sci_project.remove(args.keep, base)


if __name__ == "__main__":
	sys.exit(main())
