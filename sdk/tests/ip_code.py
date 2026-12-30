#!/usr/bin/env python3
"""
Name:         ip_code.py
Description:  Builds sdk/tests/ip_code and checks saturn_add_disc's IP_CODE (cheviman/saturn-bios#3): OWN's IP.BIN is
              built with none of libyaul's pieces, by the commands the build ran; SEGA's and the default's are the same
              bytes. With --own-bios, the discs are also started: ours on both, the console's BIOS refusing OWN's.
Version:      0.1.0
Created:      29-12-2026
Modified:     29-12-2026
Author:       Sebastian Toyos

libyaul's pieces are never opened (the clean room): what is read of a SEGA IP.BIN is its header, which is Janus's, and
whether two of them are equal.

    python3 sdk/tests/ip_code.py <repository's build of the sdk> [--keep FOLDER]
        [--own-bios saturn-bios.bin [--emulator PATH] [--bios us|eur|jp|PATH] [--bios-dir DIR]]
    python3 sdk/tests/ip_code.py --discs FOLDER --own-bios saturn-bios.bin [...]
        only starts the discs a run with --keep left (its build folder), where there is a BIOS and no toolchain
"""

import argparse
import os
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

import buildlog
import buildtree
import framecheck
import region

HEADER = 0x100
NAMES = ("default", "sega", "own")


def assembled(log, name):
	"""The command that assembled a disc's ip.sx, from the build's verbose output, or None."""
	for line in log.splitlines():
		# ninja prints a custom command's steps as one line, joined by &&
		for step in line.split("&&"):
			if f"ip_code_{name}.ip/ip.o" in step.replace("\\", "/") and "--fatal-warnings" in step:
				return step.strip()
	return None


def starts(args, discs, base, check):
	"""Each disc on saturn-bios's ROM and on the console's: its program ran, or the BIOS refused it."""
	header = region.read_header(Path(__file__).resolve().parent / "region" / "region_test.h")
	console = framecheck.resolve_run(args)
	args.bios = args.own_bios
	own = framecheck.resolve_run(args)
	for name, bios, run, expected in (("own", "own", own, True), ("sega", "own", own, True),
			("sega", "console", console, True), ("own", "console", console, False)):
		code, _, stderr, record = region.run_case(run, discs / f"ip_code_{name}.cue", base, f"{name}-{bios}",
			header["REGION_RECORD_OFFSET"], 1)
		ran = record is not None and record[0] == header["REGION_RAN"]
		check(record is not None and ran == expected,
			f"{name}'s disc on the {bios} BIOS {'starts' if expected else 'is refused'}"
			+ ("" if record is not None else f" (exit {code}: {stderr[-300:]})"))


def built(cache, base, check):
	"""Builds the project as the sdk's build of `cache` was and checks its IP.BINs: its build folder, or None."""
	entries = region.read_cache(cache)
	cmake = os.environ.get("CMAKE") or entries.get("CMAKE_COMMAND") or "cmake"
	sdk = Path(entries["CMAKE_HOME_DIRECTORY"])
	out = base / "build"
	configure = [cmake, "-S", str(sdk / "tests" / "ip_code"), "-B", str(out), "-G", entries["CMAKE_GENERATOR"],
		"--toolchain", entries["CMAKE_TOOLCHAIN_FILE"], f"-DSATURN_SDK={sdk.as_posix()}",
		"-DSATURN_BUILD_SAMPLES=OFF", "-DSATURN_BUILD_TESTS=OFF"]
	for name in ("CMAKE_MAKE_PROGRAM", "CMAKE_BUILD_TYPE", "SATURN_HOST_TOOLS", "SATURN_TOOLCHAIN", "LIBYAUL_IP_DIR"):
		if entries.get(name):
			configure.append(f"-D{name}={entries[name]}")
	configure += buildtree.janus_args(entries["CMAKE_CACHEFILE_DIR"], configure)
	# From nothing, so the log has every command
	for cmd in (configure, [cmake, "--build", str(out), "--clean-first", "--verbose"]):
		r = subprocess.run(cmd, capture_output=True, text=True, errors="replace")
		if r.returncode:
			print(buildlog.command_failure(cmd, r))
			return None
	log = r.stdout

	blobs = entries["LIBYAUL_IP_DIR"].replace("\\", "/")
	for name in NAMES:
		command = assembled(log, name)
		check(command is not None, f"{name}: the command that assembled its ip.sx is in the build's output")
		text = (out / f"ip_code_{name}.ip" / "ip.sx").read_text(encoding="utf-8")
		takes = blobs in (command or "").replace("\\", "/") or "blobs" in (command or "") or ".incbin" in text
		if name == "own":
			check(not takes, "own: its assembler is told of no file of libyaul's")
		else:
			check(takes, f"control: {name}'s is")
	ips = {name: (out / f"ip_code_{name}.ip" / "IP.BIN").read_bytes() for name in NAMES}
	check(ips["default"] == ips["sega"], "with no IP_CODE the IP.BIN is SEGA's, byte for byte")
	check(ips["own"] != ips["sega"], "control: OWN's is another")
	check(len(ips["own"]) == len(ips["sega"]) and ips["own"][:HEADER] == ips["sega"][:HEADER],
		"OWN's header and size are SEGA's")
	check(not any(ips["own"][HEADER:0xE00]), "OWN's security code's place is empty")

	r = subprocess.run([cmake, *(f"-D{name}=0" for name in ("IP_SX_IN", "IP_SX_OUT", "FIRST_READ_BINARY", "IP_PRODUCT_ID",
		"IP_VERSION", "IP_RELEASE_DATE", "IP_AREAS", "IP_PERIPHERALS", "IP_MASTER_STACK_ADDR", "IP_SLAVE_STACK_ADDR",
		"IP_1ST_READ_ADDR", "IP_1ST_READ_SIZE")), "-DIP_CODE=NONE", "-P", str(sdk / "cmake" / "saturn_make_ip.cmake")],
		capture_output=True, text=True, errors="replace")
	check(r.returncode != 0 and "IP_CODE takes SEGA or OWN" in r.stderr, "another IP_CODE stops the build")
	return out


def main():
	parser = argparse.ArgumentParser(description="saturn_add_disc's IP_CODE (cheviman/saturn-bios#3)")
	parser.add_argument("build", nargs="?", help="the repository's build of the sdk (its CMakeCache.txt)")
	parser.add_argument("--keep", metavar="FOLDER", help="build and run in this folder and keep it")
	parser.add_argument("--own-bios", metavar="FILE", help="saturn-bios's ROM: the discs are started on it and on --bios")
	parser.add_argument("--discs", metavar="FOLDER", help="build nothing: start these discs, with --own-bios")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()
	if bool(args.build) == bool(args.discs) or (args.discs and not args.own_bios):
		parser.error("give the sdk's build, or --discs with --own-bios")

	base = Path(args.keep).resolve() if args.keep else Path(tempfile.mkdtemp(prefix="janus-ip-code-"))
	base.mkdir(parents=True, exist_ok=True)
	failed = []

	def check(ok, what):
		print(("ok   " if ok else "FAIL ") + what)
		if not ok:
			failed.append(what)

	try:
		out = Path(args.discs).resolve() if args.discs else built(Path(args.build).resolve() / "CMakeCache.txt", base, check)
		if out is None:
			return 1
		if args.own_bios:
			starts(args, out, base, check)
		else:
			print("not run: the discs' start (no --own-bios)")
	finally:
		if not args.keep:
			shutil.rmtree(base, ignore_errors=True)
	print("PASS" if not failed else f"FAILED {len(failed)}")
	return 1 if failed else 0


if __name__ == "__main__":
	sys.exit(main())
