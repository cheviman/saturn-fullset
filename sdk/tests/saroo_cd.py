#!/usr/bin/env python3
"""
Name:         saroo_cd.py
Description:  Builds sdk/tests/saroo_cd and runs its disc on the emulator (#902): the SAROO's switch to the console's
              own drive and an audio CD's track 1. On the native path it judges the refusals, the file read and the
              CD block's own answers; on the SAROO path it prints every step's words for the run sheet.
Version:      0.1.3
Created:      20-12-2026
Modified:     21-12-2026
Author:       Sebastian Toyos

Why it is built this way (#902): the disc is the one source of the run sheet (saroo_cd_test.h), and the console's
answers are what the console gives, so the native path is judged and the SAROO path is printed. The native path's
controls are the library's own: saroo_detect() and the two blocks refuse with SAROO's and the CD block's error values,
the file read is the pattern the disc wrote, the TOC is the disc's own, cd_block_cdda_play()'s arguments are its own
range and its track 1 is data, cd_block_off() holds every register (FFFF) and cd_block_on() brings the block up with
no CDON (#280). The SAROO path's answers are #902's run sheet's, photographed.

The test runs as the frame checks run (framecheck.py): the emulator and the BIOS come from sdk/tests/emulator.ini,
and --emulator, --config, --bios and --bios-dir override it.

    py sdk/tests/saroo_cd.py <repository's build of the sdk> [--emulator native|htmlsaturn|PATH] [--config INI]
        [--bios us|eur|jp|PATH] [--bios-dir DIR] [--keep <folder> [--build-only]]

With --keep the disc stays in <folder>/build (saroo_cd.cue), to copy to the console's SAROO; --build-only builds it
and stops, for the console's run sheet (sdk/README.md, #902). The sdk, the toolchain
and the other settings come from the reference's CMakeCache.txt, as cd_onoff.py takes them.
"""

import argparse
import os
import re
import shutil
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

import buildlog
import buildtree
import framecheck
from frt_perf import read_cache
from sh2_cache import read_header


# 512 KB, the size of vdp2-vram.bin in the dump.
VDP2_VRAM_SIZE = 0x80000

# The program starts near frame 855 with the console's drive (#634, #832); the native path's waits are bounded by
# SC_PLAY_WAIT_FIELDS (600) and cd_block_on()'s 300 + 900 fields, so 3000 frames leave room for the ordinary run.
FRAMES = 3000

# The audio track: 150 sectors of 588 stereo 16-bit little-endian samples (2352 bytes a sector). Its content is not
# checked, only that it plays (saroo_cd_test.h's step P).
TRACK_SECTORS = 150
TRACK_SAMPLES = 588
TRACK_SECTOR_BYTES = TRACK_SAMPLES * 4



def signed(w):
	"""A record word holding a C int, as that int."""
	return w - (1 << 32) if w & 0x80000000 else w


def ft(h, value):
	"""A wait as text: its fields, 'timeout' or 'not run'."""
	if value == h["SC_TIMEOUT"]:
		return "timeout"
	if value == h["SC_NONE"]:
		return "not run"
	return f"{value} fields"


def ret_text(h, value):
	"""A step's return, as a signed int or 'not run'."""
	if value == h["SC_NONE"]:
		return "not run"
	return f"{signed(value)}"


def status_code(h, word):
	return (word >> h["SC_STATUS_SHIFT"]) & h["SC_STATUS_CODE_MASK"]


def status_text(h, word):
	"""Get Status as text: its code and its FAD, or 'not run'."""
	if word == h["SC_NONE"]:
		return "not run"
	return f"code {status_code(h, word)}, FAD {word & h['SC_FAD_MASK']:06X}"


def file_text(h, base):
	"""A file read as text: the bytes, the words that differ and the first word read."""
	r = h["SC_RECORD"]
	fbytes = r[base + h["SC_F_BYTES"]]
	bad = r[base + h["SC_F_BAD"]]
	first = r[base + h["SC_F_FIRST"]]
	if fbytes == h["SC_NONE"]:
		return "not run (fopen failed)"
	return f"{fbytes} bytes, {bad} differ, first 0x{first:08X}"


def snap_text(h, base):
	"""The held snapshot as text: CR1-CR4 and HIRQ."""
	r = h["SC_RECORD"]
	words = [r[base + n] for n in range(h["SC_SNAP_WORDS"])]
	return " ".join(f"{w:04X}" for w in words)


def write_pattern(path, h):
	"""The file the disc reads: each word is its index times SC_FILE_MUL plus SC_FILE_ADD (mod 2^32)."""
	data = bytearray()
	for i in range(h["SC_FILE_BYTES"] // 4):
		data += struct.pack(">I", (i * h["SC_FILE_MUL"] + h["SC_FILE_ADD"]) & 0xFFFFFFFF)
	path.write_bytes(bytes(data))


def write_track(path):
	"""The audio track's sectors, all zero."""
	path.write_bytes(bytes(TRACK_SECTORS * TRACK_SECTOR_BYTES))


def marks_text(h, base):
	"""The trace's marks (saroo_cd_test.h) as text: fields since the call, or 'never'."""
	r = h["SC_RECORD"]
	parts = []
	for name, slot in (("signature", "SC_M_SIG"), ("PAUSE or STANDBY", "SC_M_PAUSE"), ("EFLS's last rise", "SC_M_EFLS")):
		w = r[base + h[slot]]
		parts.append(f"{name} {'never' if w == h['SC_NONE'] else f'at field {w}'}")
	return ", ".join(parts)


def watch_text(h, fields_slot, status_slot):
	"""The watch after a hand-over that timed out (saroo_cd_test.h) as text."""
	r = h["SC_RECORD"]
	fields = r[h[fields_slot]]
	if fields == h["SC_NONE"]:
		return "no watch (no timeout)"
	if fields == h["SC_TIMEOUT"]:
		return (f"the drive still busy {ft(h, h['SC_WATCH_FIELDS'])} past the bound, "
			f"Get Status {status_text(h, r[h[status_slot]])}")
	return f"the drive settled {ft(h, fields)} past the bound, Get Status {status_text(h, r[h[status_slot]])}"


def marks_ordered(h, base, total):
	"""The marks all seen, in their order, inside the call's fields."""
	r = h["SC_RECORD"]
	sig, pause, efls = (r[base + h[slot]] for slot in ("SC_M_SIG", "SC_M_PAUSE", "SC_M_EFLS"))
	return h["SC_NONE"] not in (sig, pause, efls) and sig < pause < efls <= total


def print_native(h):
	"""The native path's checks, as 'ok' and 'FAIL' lines; the failures, as text."""
	r = h["SC_RECORD"]
	failures = []

	def check(ok, what, got, expected):
		if ok:
			print(f"ok   {what}")
		else:
			failures.append(what)
			print(f"FAIL {what}: got {got}, expected {expected}")

	check(r[h["SC_W_PATH"]] == h["SC_PATH_NATIVE"], "the path", f"{r[h['SC_W_PATH']]}", "native")
	check(r[h["SC_W_DETECT"]] == 0, "saroo_detect()", f"{r[h['SC_W_DETECT']]}", "0")
	check(r[h["SC_W_ID"]] != h["SAROO_ID_CODE"], "the ID register", f"0x{r[h['SC_W_ID']]:04X}",
		f"not 0x{h['SAROO_ID_CODE']:04X}")
	check(signed(r[h["SC_W_N_CONSOLE_RET"]]) == h["SAROO_ERROR_ABSENT"], "saroo_cd_block_console()",
		ret_text(h, r[h["SC_W_N_CONSOLE_RET"]]), str(h["SAROO_ERROR_ABSENT"]))
	check(signed(r[h["SC_W_N_SAROO_RET"]]) == h["SAROO_ERROR_ABSENT"], "saroo_cd_block_saroo()",
		ret_text(h, r[h["SC_W_N_SAROO_RET"]]), str(h["SAROO_ERROR_ABSENT"]))
	for step, slot in (("F0", "SC_W_F0"), ("F1", "SC_W_F1")):
		base = h[slot]
		whole = (r[base + h["SC_F_BYTES"]] == h["SC_FILE_BYTES"] and r[base + h["SC_F_BAD"]] == 0
			and r[base + h["SC_F_FIRST"]] == h["SC_FILE_ADD"])
		check(whole, f"{step} the file read", file_text(h, base),
			f"{h['SC_FILE_BYTES']} bytes, 0 differ, first 0x{h['SC_FILE_ADD']:08X}")
	check(r[h["SC_W_T_RET"]] == 0, "the TOC read", ret_text(h, r[h["SC_W_T_RET"]]), "0")
	check(r[h["SC_W_T_TRACK1"]] & h["SC_TOC_DATA"] != 0, "track 1 is data",
		f"0x{r[h['SC_W_T_TRACK1']]:08X}", "SC_TOC_DATA set")
	check(r[h["SC_W_T_TRACK2"]] != h["SC_NONE"] and not r[h["SC_W_T_TRACK2"]] & h["SC_TOC_DATA"], "track 2 is audio",
		f"0x{r[h['SC_W_T_TRACK2']]:08X}", "SC_TOC_DATA clear")
	check(signed(r[h["SC_W_A_PLAY0_RET"]]) == h["CD_BLOCK_CDDA_ERROR_ARGUMENT"], "cd_block_cdda_play(0, 1, 0)",
		ret_text(h, r[h["SC_W_A_PLAY0_RET"]]), str(h["CD_BLOCK_CDDA_ERROR_ARGUMENT"]))
	check(signed(r[h["SC_W_A_PLAY1_RET"]]) == h["CD_BLOCK_CDDA_ERROR_ABSENT"], "cd_block_cdda_play(1, 1, 0)",
		ret_text(h, r[h["SC_W_A_PLAY1_RET"]]), str(h["CD_BLOCK_CDDA_ERROR_ABSENT"]))
	check(r[h["SC_W_A_PLAY2_RET"]] == 0, "cd_block_cdda_play(2, 2, 0)", ret_text(h, r[h["SC_W_A_PLAY2_RET"]]), "0")
	check(r[h["SC_W_A_PLAY2_FIELDS"]] not in (h["SC_TIMEOUT"], h["SC_NONE"]), "the first PLAY after cd_block_cdda_play(2, 2, 0)",
		ft(h, r[h["SC_W_A_PLAY2_FIELDS"]]), "not a timeout")
	check(r[h["SC_W_A_STOP_RET"]] == 0, "cd_block_cdda_stop()", ret_text(h, r[h["SC_W_A_STOP_RET"]]), "0")
	check(all(r[h["SC_W_O_SNAP"] + n] == h["SC_HELD_READ"] for n in range(h["SC_SNAP_WORDS"])),
		"the held block's registers", snap_text(h, h["SC_W_O_SNAP"]), "FFFF FFFF FFFF FFFF FFFF")
	check(r[h["SC_W_E_RET"]] == 0, "cd_block_on()", ret_text(h, r[h["SC_W_E_RET"]]), "0")
	status = r[h["SC_W_E_STATUS"]]
	ready = (h["CD_STATUS_PAUSE"], h["CD_STATUS_STANDBY"])
	check(status != h["SC_NONE"] and status_code(h, status) in ready, "Get Status after cd_block_on()",
		status_text(h, status), f"code {ready[0]} (PAUSE) or {ready[1]} (STANDBY)")
	check(marks_ordered(h, h["SC_W_E_MARKS"], r[h["SC_W_E_FIELDS"]]), "cd_block_on()'s trace",
		marks_text(h, h["SC_W_E_MARKS"]), "signature, then PAUSE or STANDBY, then EFLS, inside its fields")
	check(r[h["SC_W_E2_RET"]] == 0, "the second cd_block_on()", ret_text(h, r[h["SC_W_E2_RET"]]), "0")
	print(f"     F0 {file_text(h, h['SC_W_F0'])}")
	print(f"     F1 {file_text(h, h['SC_W_F1'])}")
	print(f"     TOC track 1 0x{r[h['SC_W_T_TRACK1']]:08X}, track 2 0x{r[h['SC_W_T_TRACK2']]:08X}, "
		f"first 0x{r[h['SC_W_T_FIRST']]:08X}, last 0x{r[h['SC_W_T_LAST']]:08X}, lead-out 0x{r[h['SC_W_T_LEADOUT']]:08X}")
	print(f"     the first PLAY in {ft(h, r[h['SC_W_A_PLAY2_FIELDS']])}")
	print(f"     cd_block_on() in {ft(h, r[h['SC_W_E_FIELDS']])} (Get Status then {status_text(h, r[h['SC_W_E_STATUS']])}), "
		f"the second in {ft(h, r[h['SC_W_E2_FIELDS']])}")
	print(f"     cd_block_on()'s trace: {marks_text(h, h['SC_W_E_MARKS'])}")
	return failures


def print_console(h):
	"""The console path's every step's words, decoded; it judges nothing."""
	r = h["SC_RECORD"]
	print(f"S: SAROO (ID 0x{r[h['SC_W_ID']]:04X}), detect {r[h['SC_W_DETECT']]}, control "
		f"0x{r[h['SC_W_CTRL_START']]:04X}")
	print(f"F0 {file_text(h, h['SC_W_F0'])}")
	print(f"P0 cd_block_cdda_play(1, 1, 0) on the SAROO's disc image: {ret_text(h, r[h['SC_W_P0_RET']])}")
	print(f"C  saroo_cd_block_console(): {ret_text(h, r[h['SC_W_C_RET']])}, {ft(h, r[h['SC_W_C_FIELDS']])}, control "
		f"0x{r[h['SC_W_C_CTRL']]:04X}, Get Status {status_text(h, r[h['SC_W_C_STATUS']])}")
	print(f"   its trace: {marks_text(h, h['SC_W_C_MARKS'])}")
	print(f"   {watch_text(h, 'SC_W_C_WATCH_FIELDS', 'SC_W_C_WATCH_STATUS')}")
	print(f"T  the console's disc's TOC: {ret_text(h, r[h['SC_W_T_RET']])}, track 1 0x{r[h['SC_W_T_TRACK1']]:08X}, "
		f"track 2 0x{r[h['SC_W_T_TRACK2']]:08X}, first 0x{r[h['SC_W_T_FIRST']]:08X}, "
		f"last 0x{r[h['SC_W_T_LAST']]:08X}, lead-out 0x{r[h['SC_W_T_LEADOUT']]:08X}")
	print(f"P  cd_block_cdda_play(1, 1, 0) in stereo at the loudest level: "
		f"{ret_text(h, r[h['SC_W_P_RET']])}, the first PLAY in {ft(h, r[h['SC_W_P_PLAY_FIELDS']])}, "
		f"Get Status {status_text(h, r[h['SC_W_P_STATUS_FIRST']])}")
	print(f"   at the end of {ft(h, h['SC_PLAY_FIELDS'])}: Get Status {status_text(h, r[h['SC_W_P_STATUS_END']])}, "
		f"track and index 0x{r[h['SC_W_P_TRACK_END']]:04X}")
	print(f"B  saroo_cd_block_saroo() with the drive playing: {ret_text(h, r[h['SC_W_B_RET']])}, "
		f"{ft(h, r[h['SC_W_B_FIELDS']])}, control 0x{r[h['SC_W_B_CTRL']]:04X}, HIRQ 0x{r[h['SC_W_B_HIRQ']]:04X}")
	print(f"F1 {file_text(h, h['SC_W_F1'])}")
	print(f"C2 saroo_cd_block_console() again: {ret_text(h, r[h['SC_W_C2_RET']])}, {ft(h, r[h['SC_W_C2_FIELDS']])}, "
		f"control 0x{r[h['SC_W_C2_CTRL']]:04X}, Get Status {status_text(h, r[h['SC_W_C2_STATUS']])}")
	print(f"   its trace: {marks_text(h, h['SC_W_C2_MARKS'])}")
	print(f"   {watch_text(h, 'SC_W_C2_WATCH_FIELDS', 'SC_W_C2_WATCH_STATUS')}")
	print(f"S  cd_block_cdda_stop(): {ret_text(h, r[h['SC_W_S_RET']])}, Get Status "
		f"{status_text(h, r[h['SC_W_S_STATUS']])}")
	print(f"B2 saroo_cd_block_saroo() after the stop: {ret_text(h, r[h['SC_W_B2_RET']])}, "
		f"{ft(h, r[h['SC_W_B2_FIELDS']])}, control 0x{r[h['SC_W_B2_CTRL']]:04X}, HIRQ 0x{r[h['SC_W_B2_HIRQ']]:04X}")
	print(f"F2 {file_text(h, h['SC_W_F2'])}")


def main():
	parser = argparse.ArgumentParser(description="The SAROO's switch and an audio CD's track 1 (#902): the disc's steps.")
	parser.add_argument("build", help="the repository's build of the sdk (its CMakeCache.txt)")
	parser.add_argument("--keep", metavar="FOLDER", help="build and run in this folder and keep it")
	parser.add_argument("--build-only", action="store_true", help="build the disc and stop (with --keep)")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()
	keep = Path(args.keep).resolve() if args.keep else None
	if args.build_only and not keep:
		print("saroo_cd: --build-only needs --keep")
		return 2
	run = None
	if not args.build_only:
		try:
			run = framecheck.resolve_run(args)
			# The drive is what this test measures: the console's own (#634), unless --drive asks for another.
			if run.kind == "native" and not args.drive:
				framecheck.use_drive(run, "console")
		except ValueError as e:
			print(f"saroo_cd: {e}")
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
	project = sdk / "tests" / "saroo_cd"
	header = project / "saroo_cd_test.h"
	if not header.is_file():
		print(f"not found: {header}")
		return 1
	try:
		h = read_header(header, prefix="SC_")
	except ValueError as e:
		print(f"FAIL: {e}")
		return 1
	# The file's name is not an SC_ number, so read_header does not read it: the regex takes it from the header.
	text = header.read_text()
	match = re.search(r'#define\s+SAROO_CD_FILE_NAME\s+"([^"]+)"', text)
	if not match:
		print(f"FAIL: no SAROO_CD_FILE_NAME in {header}")
		return 1
	file_name = match.group(1)
	# The library's own error values, read from its headers rather than copied.
	try:
		saroo_h = sdk / "janus/libjanus/scu/bus/a/cs2/saroo/saroo.h"
		h.update(read_header(saroo_h, prefix="SAROO_ERROR_"))
		# The ID's value, by its own line: read_header reads names under a prefix, and this one has no others.
		match = re.search(r'#define\s+SAROO_ID_CODE\s+(0x[0-9A-Fa-f]+)U?L?\b', saroo_h.read_text())
		if not match:
			raise ValueError(f"no SAROO_ID_CODE in {saroo_h}")
		h["SAROO_ID_CODE"] = int(match.group(1), 16)
		h.update(read_header(sdk / "janus/libjanus/scu/bus/a/cs2/cd-block/cd-block.h", prefix="CD_BLOCK_CDDA_ERROR_"))
		h.update(read_header(sdk / "janus/libjanus/scu/bus/a/cs2/cd-block/cd-block/cmd.h", prefix="CD_STATUS_"))
	except ValueError as e:
		print(f"FAIL: {e}")
		return 1

	cmake = os.environ.get("CMAKE") or entries.get("CMAKE_COMMAND") or "cmake"

	base = keep if keep else Path(tempfile.mkdtemp(prefix="janus-saroo-cd-"))
	base.mkdir(parents=True, exist_ok=True)
	try:
		data = base / "data"
		data.mkdir(parents=True, exist_ok=True)
		write_pattern(data / file_name, h)
		write_track(data / "track.raw")
		configure = [cmake, "-S", str(project), "-B", str(base / "build"),
			"-G", entries["CMAKE_GENERATOR"],
			"--toolchain", entries["CMAKE_TOOLCHAIN_FILE"],
			f"-DSATURN_SDK={sdk.as_posix()}",
			f"-DSAROO_CD_DATA={data.as_posix()}",
			"-DSATURN_BUILD_SAMPLES=OFF", "-DSATURN_BUILD_TESTS=OFF"]
		for name in ("CMAKE_MAKE_PROGRAM", "CMAKE_BUILD_TYPE", "SATURN_HOST_TOOLS", "SATURN_TOOLCHAIN", "LIBYAUL_IP_DIR"):
			if entries.get(name):
				configure.append(f"-D{name}={entries[name]}")
		# The reference tree's Janus, built once per tree, unless these options change it (#622).
		configure += buildtree.janus_args(entries["CMAKE_CACHEFILE_DIR"], configure)
		for cmd in (configure, [cmake, "--build", str(base / "build")]):
			r = subprocess.run(cmd, capture_output=True, text=True)
			if r.returncode:
				print(buildlog.command_failure(cmd, r))
				return 1

		cue = base / "build" / "saroo_cd.cue"
		if not cue.is_file():
			print(f"FAIL: {cue} was not built")
			return 1
		if args.build_only:
			print(f"built: {cue}")
			return 0

		out = base / "run-saroo_cd"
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
		offset = h["SC_RECORD_OFFSET"]
		words = h["SC_RECORD_WORDS"]
		raw = dump[offset:offset + words * 4]
		h["SC_RECORD"] = [int.from_bytes(raw[i * 4:(i + 1) * 4], "big") for i in range(words)]
		if h["SC_RECORD"][h["SC_W_DONE"]] != h["SC_DONE"]:
			print(f"FAIL: done: got 0x{h['SC_RECORD'][h['SC_W_DONE']]:08X}, expected 0x{h['SC_DONE']:08X}")
			return 1

		if h["SC_RECORD"][h["SC_W_PATH"]] == h["SC_PATH_SAROO"]:
			print_console(h)
			print("console path: the console's answers are #902's run sheet's, photographed")
			return 0
		failures = print_native(h)
		if failures:
			return 1
		print("COMPLETE (#902: no SAROO on the native; the console path is the run sheet's)")
		return 0
	finally:
		if not keep:
			shutil.rmtree(base, ignore_errors=True)


if __name__ == "__main__":
	sys.exit(main())
