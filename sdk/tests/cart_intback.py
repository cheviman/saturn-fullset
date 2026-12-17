#!/usr/bin/env python3
"""
Name:         cart_intback.py
Description:  Builds sdk/tests/cartcode and runs its disc on the native emulator with no cartridge, with each
              --cart backup cartridge, and with the slot the disc's own product ID leaves (issue #156, #167): the
              program reads OREG8 through INTBACK and the cartridge's ID register on the A-bus, and this script
              checks OREG8 is the two-bit cartridge code and the ID is the cartridge's own byte.
Version:      0.2.3
Created:      23-11-2026
Modified:     16-12-2026 (0.2.3: frames counted from power on with the console drive's boot, #832),
              09-12-2026 (0.2.2: the tree's Janus, buildtree.janus_args, #622)
Author:       Sebastian Toyos

Why it is built this way (issue #156): OREG8 gives only CTG1 and CTG0, in bits 1-0, with bits 7-2 at 0 (ST-169-R1,
OREG8 20100031H, p. 39); the cartridge's whole ID is the ID register's byte, read on the A-bus. The emulator had put
the whole ID in OREG8 (0x21 with a 4 Mbit backup cartridge). One disc, run with each cartridge the native's --cart
puts in the slot and with none: the program leaves OREG8, OREG31's echo and the ID register's byte in VDP2 VRAM and a
done marker last; the emulator's --dump writes VDP2 VRAM, and the bytes are checked against the ones worked out here,
never against a run's. The marker is checked first: a record without it is a program that never got there.

The test runs as the SMEM test does (smem_intback.py): the emulator and the BIOS come from sdk/tests/emulator.ini, and
--emulator, --config, --bios and --bios-dir override it. htmlsaturn has no --cart (it stays fixed as the reference
since 22-11-2026) and puts in the slot what the disc's serial asks for, which for a Janus disc is now nothing (#167),
but it still has no --cart, so no case runs there.

    py sdk/tests/cart_intback.py <repository's build of the sdk> [--emulator native|htmlsaturn|PATH] [--config INI]
        [--bios us|eur|jp|PATH] [--bios-dir DIR] [--keep <folder>]

The sdk, the toolchain and the other settings come from the reference's CMakeCache.txt, as smem_intback.py takes
them; CMAKE in the environment overrides the cmake that configured it.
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
from smem_intback import read_cache


# 512 KB, the size of vdp2-vram.bin in the dump.
VDP2_VRAM_SIZE = 0x80000

# 8 bytes: the record the program writes in VDP2 VRAM (cartcode_test.h).
RECORD_SIZE = 8

# The program has run by then: Janus discs reach main() near frame 855 with the US BIOS, and its one command takes
# a frame more (it waits for VBLANK-OUT). The SMEM test's count, for the same reason.
FRAMES = 1080

ECHO_INTBACK = 0x10   # OREG31 after INTBACK: its command code (ST-169-R1 Table 2.2)
CTG_BITS = 0x03       # OREG8: CTG1 and CTG0 in bits 1-0, bits 7-2 at 0 (ST-169-R1 p. 39)

#? The code each cartridge gives, and the empty slot's, are in no manual Sebas allows (emu/src/cart/cart.h,
#? CART_CTG_UNMEASURED): 0, what Ymir, Mednafen and Yabause report. A console with each cartridge settles it.
CTG_UNMEASURED = 0x00

#? The 1 MB RAM cart's ID register byte, emu/src/cart/cart.cpp's CART_SPECS (Yabause's and Mednafen's, which agree;
#? cart.h), not a manual Sebas allows.
RAM_1M_ID = 0x5A

# The name of the case whose ID reading the disc-serial case must equal.
SAME_AS_EMPTY_SLOT = "empty-slot"

# Each case: its name, the --cart option (None: pass no --cart argument), the OREG8 the program must read, and the ID
# register's byte (None: not checked, the empty slot's open bus has no source; SAME_AS_EMPTY_SLOT: must equal the
# ID byte the empty-slot case read and must not be RAM_1M_ID). The empty slot is --cart none, not the slot the disc's
# serial leaves: since #167, Janus discs carry IP_PRODUCT_ID (JANUS), an ID no game uses, so the native's table of
# games (CART_GAMES) puts no cartridge in the slot for a Janus disc.
#? The IDs are Yabause's and Mednafen's, which agree (cart.h, #150), not a manual Sebas allows.
CASES = [
	("empty-slot", "none", CTG_UNMEASURED, None),
	("disc-serial", None, CTG_UNMEASURED, SAME_AS_EMPTY_SLOT),
	("backup-4m", "backup-4m", CTG_UNMEASURED, 0x21),
	("backup-8m", "backup-8m", CTG_UNMEASURED, 0x22),
	("backup-16m", "backup-16m", CTG_UNMEASURED, 0x23),
	("backup-32m", "backup-32m", CTG_UNMEASURED, 0x24),
]


def read_header(header):
	"""The record's offset and its done marker, from cartcode_test.h: the one source the program and this script
	share. Raises ValueError naming what is missing."""
	text = header.read_text(encoding="utf-8", errors="replace")

	def define(name):
		match = re.search(r"#define\s+%s\s+(0x[0-9A-Fa-f]+)" % name, text)
		if not match:
			raise ValueError(f"{name} not in {header}")
		return int(match.group(1), 16)

	return define("CARTCODE_TEST_RECORD_OFFSET"), define("CARTCODE_TEST_DONE")


def build_disc(entries, project, build_dir, extra=()):
	"""Configures and builds the test's project as the reference was built; returns None or the FAIL text. extra:
	more configure arguments (save.py's disc without libjanus's asserts, #35)."""
	cmake = os.environ.get("CMAKE") or entries.get("CMAKE_COMMAND") or "cmake"
	sdk = Path(entries["CMAKE_HOME_DIRECTORY"])
	configure = [cmake, "-S", str(project), "-B", str(build_dir),
		"-G", entries["CMAKE_GENERATOR"],
		"--toolchain", entries["CMAKE_TOOLCHAIN_FILE"],
		f"-DSATURN_SDK={sdk.as_posix()}",
		"-DSATURN_BUILD_SAMPLES=OFF", "-DSATURN_BUILD_TESTS=OFF"]
	for name in ("CMAKE_MAKE_PROGRAM", "CMAKE_BUILD_TYPE", "SATURN_HOST_TOOLS", "SATURN_TOOLCHAIN", "LIBYAUL_IP_DIR"):
		if entries.get(name):
			configure.append(f"-D{name}={entries[name]}")
	configure += list(extra)
	# The reference tree's Janus, built once per tree, unless these options change it (#622): after extra, as save.py's
	# disc without libjanus's asserts gives LIBJANUS_DEBUG_RELEASE there, and builds its own.
	configure += buildtree.janus_args(entries["CMAKE_CACHEFILE_DIR"], configure)
	for cmd in (configure, [cmake, "--build", str(build_dir)]):
		r = subprocess.run(cmd, capture_output=True, text=True)
		if r.returncode:
			return buildlog.command_failure(cmd, r)
	return None


def check_record(name, record, expect_ctg, expect_id, done_marker):
	"""The record against what the run was given: (the FAIL lines, the line that shows what was read or None)."""
	oreg8, echo, cart_id = record[0], record[1], record[2]
	done = int.from_bytes(record[4:8], "big")
	if done != done_marker:
		return [f"FAIL: {name}: the program never wrote its record (marker 0x{done:08X})"], None
	fails = []
	if echo != ECHO_INTBACK:
		fails.append(f"FAIL: {name}: OREG31 after INTBACK is 0x{echo:02X}, not 0x{ECHO_INTBACK:02X}")
	if oreg8 & ~CTG_BITS & 0xFF:
		fails.append(f"FAIL: {name}: OREG8 is 0x{oreg8:02X}, bits 7-2 are not 0 (ST-169-R1 p. 39)")
	if oreg8 != expect_ctg:
		fails.append(f"FAIL: {name}: OREG8 is 0x{oreg8:02X}, not the cartridge code 0x{expect_ctg:02X}")
	if expect_id is not None and cart_id != expect_id:
		fails.append(f"FAIL: {name}: the ID register gives 0x{cart_id:02X}, not 0x{expect_id:02X}")
	return fails, f"{name}: OREG8=0x{oreg8:02X} id=0x{cart_id:02X}"


def main():
	parser = argparse.ArgumentParser(description="The cartridge code test (issue #156): OREG8 is CTG1-0 only.")
	parser.add_argument("build", help="the repository's build of the sdk (its CMakeCache.txt)")
	parser.add_argument("--keep", metavar="FOLDER", help="build and run in this folder and keep it")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()
	keep = Path(args.keep).resolve() if args.keep else None
	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(f"cart_intback: {e}")
		return 2
	print(f"emulator: {run}")

	cache = Path(args.build).resolve() / "CMakeCache.txt"
	if not cache.is_file():
		print(f"not found: {cache}")
		return 1
	entries = read_cache(cache)

	# The sdk folder comes from the build's own cache, never from this file's location.
	for name in ("CMAKE_HOME_DIRECTORY", "CMAKE_TOOLCHAIN_FILE", "CMAKE_GENERATOR"):
		if not entries.get(name):
			print(f"FAIL: {name} not in CMakeCache.txt")
			return 1
	project = Path(entries["CMAKE_HOME_DIRECTORY"]) / "tests" / "cartcode"
	header = project / "cartcode_test.h"
	if not header.is_file():
		print(f"not found: {header}")
		return 1
	try:
		offset, done_marker = read_header(header)
	except ValueError as e:
		print(f"FAIL: {e}")
		return 1

	base = keep if keep else Path(tempfile.mkdtemp(prefix="janus-cart-"))
	base.mkdir(parents=True, exist_ok=True)
	try:
		failure = build_disc(entries, project, base / "build")
		if failure:
			print(failure)
			return 1
		cue = base / "build" / "cart_intback.cue"
		if not cue.is_file():
			print(f"FAIL: {cue} was not built")
			return 1

		native = run.kind == "native"
		cases = CASES if native else []
		if not native:
			print(f"{run.kind}: --cart is the native emulator's (#150, #156); htmlsaturn's slot follows the disc's "
				"serial, so no case runs")

		failed = False
		read_ids = {}
		for name, cart, expect_ctg, expect_id in cases:
			out = base / f"run-{name}"
			out.mkdir(parents=True, exist_ok=True)
			extra = ["--cart", cart] if cart is not None else []
			code, lines, stderr = framecheck.run_emulator(run, cue, FRAMES, out / "frame.png", None, out / "dump",
				extra_args=extra)
			if code not in (0, 1):
				print(f"FAIL: {name}: {run.kind} on {cue.name}, {FRAMES} frames (exit {code})\n" + "\n".join(lines)
					+ f"\n{stderr[-2000:]}")
				failed = True
				continue
			dump_path = out / "dump" / "vdp2-vram.bin"
			dump = dump_path.read_bytes() if dump_path.is_file() else b""
			if len(dump) != VDP2_VRAM_SIZE:
				print(f"FAIL: {name}: no vdp2-vram.bin of {VDP2_VRAM_SIZE} bytes in the dump")
				failed = True
				continue
			record = dump[offset:offset + RECORD_SIZE]
			fails, shown = check_record(name, record, expect_ctg, None, done_marker)
			done = int.from_bytes(record[4:8], "big")
			if done == done_marker:
				read_ids[name] = record[2]
			if isinstance(expect_id, str):
				ref_name = expect_id
				cart_id = record[2]
				if ref_name not in read_ids:
					fails.append(f"FAIL: {name}: the {ref_name} case read no ID to compare with")
				elif cart_id == RAM_1M_ID:
					fails.append(f"FAIL: {name}: the ID register gives 0x{cart_id:02X}, the 1 MB RAM cart's: the "
						"disc's product ID still asks for it")
				elif cart_id != read_ids[ref_name]:
					fails.append(f"FAIL: {name}: the ID register gives 0x{cart_id:02X}, not 0x{read_ids[ref_name]:02X} "
						f"as with the slot empty")
			for line in fails:
				print(line)
			if shown:
				print(shown)
			failed = failed or bool(fails)

		if failed:
			return 1
		if not cases:
			return 0
		print("cart_intback: OREG8 carries only the cartridge code, the ID register the cartridge's byte, and a "
			"Janus disc's own product ID leaves the slot empty (#167)")
		return 0
	finally:
		if not keep:
			shutil.rmtree(base, ignore_errors=True)


if __name__ == "__main__":
	sys.exit(main())
