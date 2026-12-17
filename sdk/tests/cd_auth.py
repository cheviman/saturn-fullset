#!/usr/bin/env python3
"""
Name:         cd_auth.py
Description:  Builds sdk/tests/cd_auth and runs its disc on the emulator (#651): a data read with no Auth Device, as
              the boot ROM 1.003 makes it, asked of the console's own CD block after CDOFF and CDON (through SAROO's
              switch on a console), then the same read after Auth Device, the control. Prints each step and judges
              only the controls.
Version:      0.1.3
Created:      10-12-2026
Modified:     16-12-2026 (0.1.3: frames counted from power on with the console drive's boot, #832),
              16-12-2026 (0.1.2: run with the console's drive, the one it measures, and its later boot in FRAMES, #634),
              10-12-2026 (0.1.1: the second read with no Auth Device, HIRQ before each transfer)
Author:       Sebastian Toyos

Why it judges only the controls (#651): the reference is the console's CD block, whose answer to a read with no Auth
Device is what #651 asks. The controls are ST-169-R1's SMPC answers (OREG31, OREG10, as cd_onoff's) and the control
pass: after Auth Device the same read must leave CA_PLAY_SECTORS sectors in partition 0 whose first bytes are "SEGA
SEGASATURN ".

The test runs as the frame checks run (framecheck.py): the emulator and the BIOS come from sdk/tests/emulator.ini,
and --emulator, --config, --bios and --bios-dir override it.

    py sdk/tests/cd_auth.py <repository's build of the sdk> [--emulator native|htmlsaturn|PATH] [--config INI]
        [--bios us|eur|jp|PATH] [--bios-dir DIR] [--keep <folder>]

With --keep the disc stays in <folder>/build (cd_auth.cue), to copy to the console's SAROO. The sdk, the toolchain
and the other settings come from the reference's CMakeCache.txt, as cr_latches.py takes them.
"""

import argparse
import os
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

import buildlog
import framecheck
from frt_perf import read_cache
from sh2_cache import read_header


# 512 KB, the size of vdp2-vram.bin in the dump.
VDP2_VRAM_SIZE = 0x80000

# SDK discs start their program near frame 855 with the console's drive, the one this test runs (#634, #832);
# the ordinary run (a CDOFF held a second, the block's ~27 fields to its signature, the drive's spin-up, two reads and
# an Auth Device) takes a few hundred fields more.
FRAMES = 3180

BYTE_MASK = 0xFF


def ft(h, value):
	"""A record's wait as text: its fields, 'timeout' or 'not run'."""
	if value == h["CA_TIMEOUT"]:
		return "timeout"
	if value == h["CA_NOT_WAITED"]:
		return "not run"
	return f"{value} fields"


def crs(record, base):
	return " ".join(f"{record[base + n]:04X}" for n in range(4))


def cmd_text(h, record, w):
	return f"{ft(h, record[w + h['CA_C_FIELDS']])}, CR1-CR4 {crs(record, w + h['CA_C_CR'])}"


def smpc_text(h, record, w):
	sf = record[w + h["CA_S_SF"]]
	head = "" if sf == h["CA_NOT_WAITED"] else f"SF {ft(h, sf)}, OREG31 {record[w + h['CA_S_OREG31']] & BYTE_MASK:02X}; "
	return (head + f"INTBACK SF {ft(h, record[w + h['CA_S_INTBACK_SF']])}, OREG10 "
		f"{record[w + h['CA_S_OREG10']] & BYTE_MASK:02X}, OREG11 {record[w + h['CA_S_OREG11']] & BYTE_MASK:02X} "
		f"(CDRES {1 if record[w + h['CA_S_OREG11']] & h['CA_OREG11_CDRES'] else 0})")


def status_text(h, record, w):
	cr = w + h["CA_C_CR"]
	status = (record[cr] >> 8) & 0xFF
	if status == h["CA_STATUS_REJECT"]:
		return "rejected"
	drive = status & h["CA_STATUS_MASK"]
	names = {0: "busy", 1: "pause", 2: "standby", 3: "play", 4: "seek", 5: "scan", 6: "open", 7: "no disc",
		8: "retry", 9: "error", 10: "fatal"}
	name = names.get(drive, f"status {drive:02X}")
	fad = ((record[cr + 2] & 0xFF) << 16) | record[cr + 3]
	return f"{name} (status {status:02X}), FAD {fad:06X}"


AUTH_TYPES = {0: "none or not authenticated", 1: "audio CD", 2: "data CD", 3: "a copy", 4: "a Saturn disc"}


def auth_text(h, record, w):
	t = record[w + h["CA_C_CR"] + 1]
	name = AUTH_TYPES.get(t, "unknown")
	return f"type {t:04X} ({name}), CR1-CR4 {crs(record, w + h['CA_C_CR'])}, {ft(h, record[w + h['CA_C_FIELDS']])}"


def data_bytes(h, record, p):
	"""The first CA_DATA_WORDS 16-bit words of a pass's first sector (CA_DATA_WORDS * 2 bytes), or None when the data
	was not read. The record keeps them two 16-bit words to a 32-bit word (CA_P_DATA_END - CA_P_DATA)."""
	f = record[p + h["CA_P_DATA_FIELDS"]]
	if f == h["CA_NOT_WAITED"] or f == h["CA_TIMEOUT"]:
		return None
	data = bytearray()
	for i in range(h["CA_DATA_WORDS"] // 2):
		data.extend(record[p + h["CA_P_DATA"] + i].to_bytes(4, "big"))
	return bytes(data[:h["CA_DATA_WORDS"] * 2])


def sectors(h, record, p):
	return record[p + h["CA_P_SECTORS"] + h["CA_C_CR"] + 3]


def print_pass(h, record, p, title):
	print(title)
	print(f"   Reset Selector {cmd_text(h, record, p + h['CA_P_SELECTOR'])}")
	print(f"   Initialize CD System {cmd_text(h, record, p + h['CA_P_INIT'])}")
	print(f"   Set CD Device Connection {cmd_text(h, record, p + h['CA_P_CONNECTION'])}")
	print(f"   Get Session Info 0 {cmd_text(h, record, p + h['CA_P_SESSION_0'])}")
	print(f"   Get Session Info 1 {cmd_text(h, record, p + h['CA_P_SESSION_1'])}")
	print(f"   Play Disc {cmd_text(h, record, p + h['CA_P_PLAY'])}")
	print(f"   PEND in {ft(h, record[p + h['CA_P_PEND_FIELDS']])}, CSCT seen {record[p + h['CA_P_CSCT']]} times")
	print(f"   Get CD Status {status_text(h, record, p + h['CA_P_STATUS'])}")
	n = sectors(h, record, p)
	print(f"   Get Sector Number (partition 0): {n} sectors, {cmd_text(h, record, p + h['CA_P_SECTORS'])}")
	data = data_bytes(h, record, p)
	if data is not None:
		hex_str = " ".join(f"{b:02X}" for b in data)
		ascii_str = "".join(chr(b) if 0x20 <= b <= 0x7E else "." for b in data)
		print(f"   first sector's first bytes: {hex_str} '{ascii_str}'")
	else:
		print("   first sector: not read")
	print(f"   HIRQ before the data command {record[p + h['CA_P_HIRQ_DATA']]:04X}")


def print_steps(h, record):
	if record[h["CA_W_PATH"]] == h["CA_PATH_SAROO"]:
		print(f"S: SAROO (ID {record[h['CA_W_SAROO_ID']]:04X}), SS_CTRL {record[h['CA_W_CTRL_BEFORE']]:04X} -> "
			f"{record[h['CA_W_CTRL_AFTER']]:04X}")
	else:
		print(f"S: no SAROO (ID {record[h['CA_W_SAROO_ID']]:04X}): CDOFF and CDON on the block as it is")
	print(f"   start: {smpc_text(h, record, h['CA_W_SMPC_START'])}")
	print(f"   CDOFF: {smpc_text(h, record, h['CA_W_SMPC_OFF'])}")
	print(f"   CDON: {smpc_text(h, record, h['CA_W_SMPC_ON'])}")
	print(f"   signature in {ft(h, record[h['CA_W_SIG_FIELDS']])}")
	print(f"   drive ready in {ft(h, record[h['CA_W_DRIVE_FIELDS']])}: {status_text(h, record, h['CA_W_DRIVE'])}")
	print(f"   Abort File {cmd_text(h, record, h['CA_W_ABORT'])}")
	print(f"   End Data Transfer {cmd_text(h, record, h['CA_W_END_1'])}")
	print(f"   Get Hardware Info {cmd_text(h, record, h['CA_W_HW'])}")
	print(f"   Get Copy Error {cmd_text(h, record, h['CA_W_COPY_ERROR'])}")
	print(f"   Reset Selector {cmd_text(h, record, h['CA_W_SELECTOR'])}")
	toc_word = record[h["CA_W_TOC_TRACK1"]]
	toc_ctrl = (toc_word >> 24) & 0xFF
	toc_fad = toc_word & 0xFFFFFF
	leadout_word = record[h["CA_W_TOC_LEADOUT"]]
	leadout_fad = leadout_word & 0xFFFFFF
	print(f"   Get TOC {cmd_text(h, record, h['CA_W_TOC'])}, DRDY in {ft(h, record[h['CA_W_TOC_FIELDS']])}, "
		f"track 1 ctrl/adr {toc_ctrl:02X} FAD {toc_fad:06X}, lead-out FAD {leadout_fad:06X}")
	print(f"   End Data Transfer {cmd_text(h, record, h['CA_W_END_2'])}, HIRQ after it "
		f"{record[h['CA_W_TOC_END_HIRQ']]:04X}")
	print(f"   Get Session Info 0 {cmd_text(h, record, h['CA_W_SESSION_0'])}")
	print(f"   Get Session Info 1 {cmd_text(h, record, h['CA_W_SESSION_1'])}")
	print_pass(h, record, h["CA_W_PASS_N"], "N: 1.003's read, no Auth Device")
	print(f"   Get Auth Status after it: {auth_text(h, record, h['CA_W_AUTH_N'])}")
	print_pass(h, record, h["CA_W_PASS_N2"], "N2: the same read again, no Auth Device")
	print(f"   Get Auth Status after it: {auth_text(h, record, h['CA_W_AUTH_N2'])}")
	print("A: the control, Auth Device first")
	print(f"   Reset Selector {cmd_text(h, record, h['CA_W_SELECTOR_A'])}")
	print(f"   Auth Device {cmd_text(h, record, h['CA_W_AUTH_DEVICE'])}, EFLS in {ft(h, record[h['CA_W_EFLS_FIELDS']])}")
	print(f"   Get Auth Status: {auth_text(h, record, h['CA_W_AUTH_A'])}")
	print_pass(h, record, h["CA_W_PASS_A"], "A: the same read after Auth Device")


def controls(h, record):
	"""The controls' failures, as text: OREG31 per command, INTBACK's OREG10, and the control pass."""
	failures = []
	slots = [("start", "CA_W_SMPC_START", None), ("CDOFF", "CA_W_SMPC_OFF", "CA_SMPC_CDOFF"),
		("CDON", "CA_W_SMPC_ON", "CA_SMPC_CDON")]
	for name, slot, command in slots:
		w = h[slot]
		if record[w + h["CA_S_INTBACK_SF"]] == h["CA_TIMEOUT"]:
			failures.append(f"{name}: INTBACK timed out")
		oreg10 = record[w + h["CA_S_OREG10"]]
		if (oreg10 & h["CA_OREG10_FIXED_MASK"]) != h["CA_OREG10_FIXED"] or oreg10 & h["CA_OREG10_DOTSEL"]:
			failures.append(f"{name}: OREG10 {oreg10 & BYTE_MASK:02X}")
		if command and (record[w + h["CA_S_OREG31"]] & BYTE_MASK) != h[command]:
			failures.append(f"{name}: OREG31 {record[w + h['CA_S_OREG31']] & BYTE_MASK:02X}, expected {h[command]:02X}")
	n = sectors(h, record, h["CA_W_PASS_A"])
	if n != h["CA_PLAY_SECTORS"]:
		failures.append(f"control pass: {n} sectors, expected {h['CA_PLAY_SECTORS']}")
	data = data_bytes(h, record, h["CA_W_PASS_A"])
	if data is None or not data.startswith(b"SEGA SEGASATURN "):
		failures.append("control pass: the first sector is not the disc's IP.BIN (SEGA SEGASATURN)")
	return failures


def main():
	parser = argparse.ArgumentParser(description="A data read with no Auth Device (#651): the disc's steps.")
	parser.add_argument("build", help="the repository's build of the sdk (its CMakeCache.txt)")
	parser.add_argument("--keep", metavar="FOLDER", help="build and run in this folder and keep it")
	parser.add_argument("--build-only", action="store_true", help="build the disc and stop (with --keep)")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()
	keep = Path(args.keep).resolve() if args.keep else None
	if args.build_only and not keep:
		print("cd_auth: --build-only needs --keep")
		return 2
	run = None
	if not args.build_only:
		try:
			run = framecheck.resolve_run(args)
			# The drive is what this test measures: the console's own (#634), unless --drive asks for another.
			if run.kind == "native" and not args.drive:
				framecheck.use_drive(run, "console")
		except ValueError as e:
			print(f"cd_auth: {e}")
			return 2
		print(f"emulator: {run}")

	cache = Path(args.build).resolve() / "CMakeCache.txt"
	if not cache.is_file():
		print(f"not found: {cache}")
		return 1
	entries = read_cache(cache)

	for name in ("CMAKE_HOME_DIRECTORY", "CMAKE_TOOLCHAIN_FILE", "CMAKE_GENERATOR"):
		if not entries.get(name):
			print(f"FAIL: {name} not in CMakeCache.txt")
			return 1
	sdk = Path(entries["CMAKE_HOME_DIRECTORY"])
	project = sdk / "tests" / "cd_auth"
	header = project / "cd_auth_test.h"
	if not header.is_file():
		print(f"not found: {header}")
		return 1
	try:
		h = read_header(header, prefix="CA_")
	except ValueError as e:
		print(f"FAIL: {e}")
		return 1

	if h["CA_RECORD_WORDS"] > h["CA_RECORD_WORDS_MAX"]:
		print("FAIL: the record is longer than its room (CA_RECORD_WORDS_MAX)")
		return 1

	cmake = os.environ.get("CMAKE") or entries.get("CMAKE_COMMAND") or "cmake"

	base = keep if keep else Path(tempfile.mkdtemp(prefix="janus-cda-"))
	base.mkdir(parents=True, exist_ok=True)
	try:
		configure = [cmake, "-S", str(project), "-B", str(base / "build"),
			"-G", entries["CMAKE_GENERATOR"],
			"--toolchain", entries["CMAKE_TOOLCHAIN_FILE"],
			f"-DSATURN_SDK={sdk.as_posix()}",
			"-DSATURN_BUILD_SAMPLES=OFF", "-DSATURN_BUILD_TESTS=OFF"]
		for name in ("CMAKE_MAKE_PROGRAM", "CMAKE_BUILD_TYPE", "SATURN_HOST_TOOLS", "SATURN_TOOLCHAIN", "LIBYAUL_IP_DIR"):
			if entries.get(name):
				configure.append(f"-D{name}={entries[name]}")
		for cmd in (configure, [cmake, "--build", str(base / "build")]):
			r = subprocess.run(cmd, capture_output=True, text=True)
			if r.returncode:
				print(buildlog.command_failure(cmd, r))
				return 1

		cue = base / "build" / "cd_auth.cue"
		if not cue.is_file():
			print(f"FAIL: {cue} was not built")
			return 1
		if args.build_only:
			print(f"built: {cue}")
			return 0

		out = base / "run-cd_auth"
		out.mkdir(parents=True, exist_ok=True)
		code, lines, stderr = framecheck.run_emulator(run, cue, FRAMES, out / "frame.png", None, out / "dump")
		if code not in (0, 1):
			print(f"FAIL: {run.kind} on {cue.name}, {FRAMES} frames (exit {code})\n" + "\n".join(lines)
				+ f"\n{stderr[-2000:]}")
			return 1
		dump_path = out / "dump" / "vdp2-vram.bin"
		dump = dump_path.read_bytes() if dump_path.is_file() else b""
		if len(dump) != VDP2_VRAM_SIZE:
			print(f"FAIL: no vdp2-vram.bin of {VDP2_VRAM_SIZE} bytes in the dump")
			return 1
		offset = h["CA_RECORD_OFFSET"]
		words = h["CA_RECORD_WORDS"]
		raw = dump[offset:offset + words * 4]
		record = [int.from_bytes(raw[i * 4:(i + 1) * 4], "big") for i in range(words)]
		if record[h["CA_W_DONE"]] != h["CA_DONE"]:
			print(f"FAIL: done: got 0x{record[h['CA_W_DONE']]:08X}, expected 0x{h['CA_DONE']:08X}")
			return 1

		print_steps(h, record)
		failures = controls(h, record)
		for failure in failures:
			print(f"FAIL control: {failure}")
		if failures:
			return 1
		n_n = sectors(h, record, h["CA_W_PASS_N"])
		n_n2 = sectors(h, record, h["CA_W_PASS_N2"])
		n_a = sectors(h, record, h["CA_W_PASS_A"])
		t_n = record[h["CA_W_AUTH_N"] + h["CA_C_CR"] + 1]
		t_a = record[h["CA_W_AUTH_A"] + h["CA_C_CR"] + 1]
		print(f"without Auth Device: {n_n} sectors, auth type {t_n:04X} after, again {n_n2}; with: {n_a} sectors, "
			f"auth type {t_a:04X}")
		print("COMPLETE (controls hold; the block's answer with no Auth Device is the console's to give, #651)")
		return 0
	finally:
		if not keep:
			shutil.rmtree(base, ignore_errors=True)


if __name__ == "__main__":
	sys.exit(main())
