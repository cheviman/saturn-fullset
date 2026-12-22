#!/usr/bin/env python3
"""
Name:         flash_ids.py
Description:  Builds sdk/tests/flash_ids and runs its disc on the native emulator with the Action Replay in the slot
              (--cart ar) and with the slot empty (--cart none) (cheviman/saturn-chevoz#295,
              cheviman/saturn-fullset#892 and #897): the program reads the flash's vendor and device words through
              libjanus's flash_vendor_get and flash_device_get, the control (FLASH(VENDOR_ID) read twice in one
              identification mode), the ID register and the Comms Link's STATUS, and this script checks them against
              the AT29C010A datasheet's codes (Atmel 0394F, p. 5 note 4 and p. 12 note 5: manufacturer 1F, device
              D5; one byte per chip, both chips on the word) and MacDonald's notes (ID 0x5C, STATUS's seven high bits
              at 1 and bit 0 clear with no PC).
Version:      0.1.1
Created:      21-12-2026
Modified:     22-12-2026 (0.1.1: the ID and STATUS printed as read, not as the text of the format)
Author:       Sebastian Toyos

Why it is built this way (cheviman/saturn-chevoz#295): the getters were only tested on a host model (sdk/tests/flash)
until the native had the cartridge. The Action Replay's two AT29C010A each carry one byte of the identification word,
so the vendor's word is 0x1F1F and the device's is 0xD5D5 (Atmel 0394F, p. 5 note 4 and p. 12 note 5). The control
reads FLASH(VENDOR_ID) twice in one identification mode; both reads must give the vendor's word. The ID register
gives 0x5C (MacDonald's notes) and the Comms Link's STATUS has its seven high bits at 1 and bit 0 clear with no PC
connected (MacDonald's notes, 0xFE). One disc, run with the Action Replay in the slot and with none: the program
leaves the record in VDP2 VRAM and a done marker last; the emulator's --dump writes VDP2 VRAM, and the bytes are
checked against the ones worked out here, never against a run's. The marker is checked first: a record without it is
a program that never got there.

The test runs as cart_intback.py does: the emulator and the BIOS come from sdk/tests/emulator.ini, and --emulator,
--config, --bios and --bios-dir override it. htmlsaturn has no --cart (it stays fixed as the reference) and puts in
the slot what the disc's serial asks for, so no case runs there.

    py sdk/tests/flash_ids.py <repository's build of the sdk> [--emulator native|htmlsaturn|PATH] [--config INI]
        [--bios us|eur|jp|PATH] [--bios-dir DIR] [--keep <folder>]

The sdk, the toolchain and the other settings come from the reference's CMakeCache.txt, as cart_intback.py takes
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

# 16 bytes: eight 16-bit words, the record the program writes in VDP2 VRAM (flash_ids_test.h).
RECORD_SIZE = 16

# The getters' four 10 ms pauses and the control's two more are about 4 frames past main(), which Janus discs reach
# near frame 855 with the US BIOS.
FRAMES = 1200

# AT29C010A manufacturer code 1F (Atmel 0394F, p. 5 note 4), one byte per chip, both on the word.
AR_VENDOR = 0x1F1F

# AT29C010A device code D5 (Atmel 0394F, p. 12 note 5), one byte per chip, both on the word.
AR_DEVICE = 0xD5D5

# Action Replay cartridge ID register byte (MacDonald's notes).
AR_ID = 0x5C

# Comms Link STATUS byte with seven high bits at 1 and bit 0 clear, no PC connected (MacDonald's notes).
LINK_STATUS_IDLE = 0xFE

# Each case: its name, the --cart option, the expected vendor word, device word, ID register byte and STATUS byte.
# None means not checked against a value (the empty slot's open bus has no source); instead the script checks that
# the flash did not answer as the Action Replay's.
CASES = [
	("ar", "ar", AR_VENDOR, AR_DEVICE, AR_ID, LINK_STATUS_IDLE),
	("empty-slot", "none", None, None, None, None),
]


def read_header(header):
	"""The record's offset and its done marker, from flash_ids_test.h: the one source the program and this script
	share. Raises ValueError naming what is missing."""
	text = header.read_text(encoding="utf-8", errors="replace")

	def define(name):
		match = re.search(r"#define\s+%s\s+(0x[0-9A-Fa-f]+)" % name, text)
		if not match:
			raise ValueError(f"{name} not in {header}")
		return int(match.group(1), 16)

	return define("FLASH_IDS_TEST_RECORD_OFFSET"), define("FLASH_IDS_TEST_DONE")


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


def check_record(name, record, case, done_marker):
	"""The record against what the run was given: (the FAIL lines, the line that shows what was read or None)."""
	cart = case[1]
	expect_vendor = case[2]
	expect_device = case[3]
	expect_id = case[4]
	expect_status = case[5]

	vendor = int.from_bytes(record[0:2], "big")
	device = int.from_bytes(record[2:4], "big")
	first = int.from_bytes(record[4:6], "big")
	second = int.from_bytes(record[6:8], "big")
	id_byte = record[8]
	status = record[10]
	done = int.from_bytes(record[12:16], "big")

	if done != done_marker:
		return [f"FAIL: {name}: the program never wrote its record (marker 0x{done:08X})"], None

	fails = []

	# The control's two reads must agree.
	if first != second:
		fails.append(f"FAIL: {name}: the control's two reads differ: 0x{first:04X} and 0x{second:04X}")

	if expect_vendor is not None:
		# The Action Replay in the slot: every word its own value.
		if vendor != expect_vendor:
			fails.append(f"FAIL: {name}: vendor is 0x{vendor:04X}, not 0x{expect_vendor:04X}")
		if device != expect_device:
			fails.append(f"FAIL: {name}: device is 0x{device:04X}, not 0x{expect_device:04X}")
		if first != expect_vendor:
			fails.append(f"FAIL: {name}: the control's first read is 0x{first:04X}, not 0x{expect_vendor:04X}")
		if id_byte != expect_id:
			fails.append(f"FAIL: {name}: the ID register gives 0x{id_byte:02X}, not 0x{expect_id:02X}")
		if status != expect_status:
			fails.append(f"FAIL: {name}: STATUS is 0x{status:02X}, not 0x{expect_status:02X}")
	else:
		# No flash in the slot: nothing may answer as the Action Replay's.
		if vendor == AR_VENDOR:
			fails.append(f"FAIL: {name}: vendor is 0x{vendor:04X}: the flash answered as the Action Replay's with "
				"the slot empty")
		if device == AR_DEVICE:
			fails.append(f"FAIL: {name}: device is 0x{device:04X}: the flash answered as the Action Replay's with "
				"the slot empty")

	shown = (f"{name}: vendor=0x{vendor:04X} device=0x{device:04X} control=0x{first:04X}/0x{second:04X} "
		f"id=0x{id_byte:02X} status=0x{status:02X}")
	return fails, shown


def main():
	parser = argparse.ArgumentParser(description="The Action Replay flash ID test (cheviman/saturn-chevoz#295): "
		"the getters, the control, the ID register and the Comms Link's STATUS.")
	parser.add_argument("build", help="the repository's build of the sdk (its CMakeCache.txt)")
	parser.add_argument("--keep", metavar="FOLDER", help="build and run in this folder and keep it")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()
	keep = Path(args.keep).resolve() if args.keep else None
	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(f"flash_ids: {e}")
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
	project = Path(entries["CMAKE_HOME_DIRECTORY"]) / "tests" / "flash_ids"
	header = project / "flash_ids_test.h"
	if not header.is_file():
		print(f"not found: {header}")
		return 1
	try:
		offset, done_marker = read_header(header)
	except ValueError as e:
		print(f"FAIL: {e}")
		return 1

	base = keep if keep else Path(tempfile.mkdtemp(prefix="janus-flash-ids-"))
	base.mkdir(parents=True, exist_ok=True)
	try:
		failure = build_disc(entries, project, base / "build")
		if failure:
			print(failure)
			return 1
		cue = base / "build" / "flash_ids.cue"
		if not cue.is_file():
			print(f"FAIL: {cue} was not built")
			return 1

		native = run.kind == "native"
		cases = CASES if native else []
		if not native:
			print(f"{run.kind}: --cart ar is the native emulator's (cheviman/saturn-chevoz#295); htmlsaturn's slot "
				"follows the disc's serial, so no case runs")

		failed = False
		for name, cart, expect_vendor, expect_device, expect_id, expect_status in cases:
			out = base / f"run-{name}"
			out.mkdir(parents=True, exist_ok=True)
			extra = ["--cart", cart]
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
			fails, shown = check_record(name, record, (name, cart, expect_vendor, expect_device, expect_id,
				expect_status), done_marker)
			for line in fails:
				print(line)
			if shown:
				print(shown)
			failed = failed or bool(fails)

		if failed:
			return 1
		if not cases:
			return 0
		print("flash_ids: the Action Replay's two AT29C010A give 0x1F1F and 0xD5D5 through libjanus's getters, the "
			"control the vendor's word twice (cheviman/saturn-chevoz#295)")
		return 0
	finally:
		if not keep:
			shutil.rmtree(base, ignore_errors=True)


if __name__ == "__main__":
	sys.exit(main())
