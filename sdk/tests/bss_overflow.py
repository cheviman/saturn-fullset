#!/usr/bin/env python3
"""
Name:         bss_overflow.py
Description:  A program that runs past high work RAM's end doesn't link (#501): its .bss, or its cache-through
              partition before .bss, which janus.x's ASSERT on ___end stops. One that fits links. The control
              is janus.x as it was before #501: the same two programs link there. A program on the SGL face that
              runs into SGL's system area, 060FB800H, doesn't link either (#533), sgl.x saying so. Nor does one whose
              .bss runs into a stack in high work RAM above it (#1123), janus.x saying which.
Version:      0.6.0
Created:      07-12-2026
Modified:     09-12-2026 (0.3.1: the tree's Janus, buildtree.janus_args, #622)
              14-12-2026 (0.4.0: SGL's system area's start from sgl_layout.h, read back three ways, #552)
              28-12-2026 (0.5.0: the cache-through partition before .bss, #1112)
              28-12-2026 (0.6.0: the stacks in high work RAM, #1123; heap_end by its offset in sys_start, #1129)
Author:       Sebastian Toyos

Why it is built this way (#501): janus.x placed .bss at an explicit address and in no memory region, so ld never
checked it, and sh4zam's memory suite linked with .bss up to 06132840H. The reference is the SCU User's Manual's
memory map: high work RAM is 1 MB at 06000000H (third version, 1.2 "SCU Mapping", figure 1.3, p. 4), so it ends at
06100000H. sdk/tests/bss_overflow builds five programs with saturn_add_program, each one's target alone:

- fits, a 512 KB array in .bss: must link, its ___bss_end and ___end at or below the end;
- past, a 1 MB array in .bss: must not link, janus.x's ASSERT on ___end saying so;
- uncached, a 1 MB array in the cache-through partition (cpu/cache.h's __uncached): must not link, janus.x's
  ASSERT on ___end saying so;
- past_before_501 and uncached_before_501, the control: the same two with janus.x's check taken back (the project
  writes that script from janus.x and stops when the check isn't there once). They must link, and nm must
  show what the checks are for: past_before_501's ___bss_end past the end, and uncached_before_501's array, at its
  cache-through address, and its ___end past it: ld checks neither section against a region, so the ASSERT is the
  only check that sees them.

#533: a program with LIBRARIES sgl has SGL's system area from 060FB800H to 060FFC00H (spec/sgl/system.md, "The
memory map": TransList at its start, the master's stack below its end), which janus.x's limit doesn't see. libsgl's
sgl.x, which sgl-main.specs puts on ld's line, stops it. sgl_probe, an SGL program with a 16-byte array, gives where
such a program's sections end; the script sizes the next arrays from it and configures again:

- sgl_fits, ending 8 KB below the system area: must link;
- sgl_past, ending 8 KB into it: must not link, sgl.x's message and not janus.x's;
- sgl_past_before_533, the control: sgl_past linked with sgl-main.specs' *endfile as it was before #533, without
  sgl.x (the project writes it, and stops when sgl.x isn't there once): must link, nm showing its ___end in the
  system area, below high work RAM's end;
- plain_past, the same end without libsgl: must link, high work RAM's end still its limit.

#552: the system area's start is written once, sgl_layout.h's SGL_SYSTEM_START, which this script reads too. From
sgl_probe's .elf it reads it back three ways, which must all be the header's: sgl.x's symbol, ___janus_sgl_system_start
(nm), the heap's end (sys_start's word before the last, its heap_end) and TransList's value. sgl_symbols, the probe with its
crash symbols, must give its .bin: satsym takes saturn.cmake's limit, that symbol, from its .elf. The control is
sgl_layout_control, with a start description of its own whose heap's end is 060FB000H: the same check must fail there,
on the heap's end alone.

#1123: a stack in high work RAM above the program, its top at 06100000H and 40 KB of it, ends at 060F6000H. From fits'
___end the script sizes two arrays and configures again; for the master's stack and for the slave's:

- stack_<cpu>_fits, ending less than 256 bytes below the stack's end: must link;
- stack_<cpu>_past, 256 bytes longer, so ending in the stack: must not link, janus.x's ASSERT naming that CPU's stack;
- stack_<cpu>_past_before_1123, the control: stack_<cpu>_past with janus.x without #1123's check: must link, nm showing
  its ___end above the stack's end and below high work RAM's, where no other check sees it.

    py sdk/tests/bss_overflow.py <repository's build of the sdk> [--keep <folder>]

The sdk, the toolchain and the generator come from the reference's CMakeCache.txt, as tls.py takes them.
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
from sci_out import read_cache

# High work RAM's end: 1 MB at 06000000H (SCU User's Manual, third version, figure 1.3, p. 4).
HWRAM_END = 0x06000000 + 0x00100000
# The arrays' sizes, as tests/bss_overflow/CMakeLists.txt sets them.
FITS_SIZE = 0x80000
PAST_SIZE = 0x100000
# janus.x's ASSERT message, which both stops give.
ASSERT_MESSAGE = "janus.x: the program runs past high work RAM's end"
# SGL's system area's start (spec/sgl/system.md, "The memory map", SYSTEM_START), which libsgl's sgl.x checks (#533):
# read from sgl_layout.h, where it is written once (#552).
SGL_LAYOUT_H = Path(__file__).resolve().parent.parent / "janus" / "libsgl" / "sgl_layout.h"


def sgl_layout_define(name):
	"""A #define of sgl_layout.h, as a number."""
	m = re.search(rf"^#define\s+{name}\s+(0x[0-9A-Fa-f]+)\s*$", SGL_LAYOUT_H.read_text(), re.M)
	if not m:
		raise SystemExit(f"FAIL: {SGL_LAYOUT_H}: no #define {name} 0x...")
	return int(m.group(1), 16)


SGL_SYSTEM_START = sgl_layout_define("SGL_SYSTEM_START")
# sgl_layout_control's heap end, tests/bss_overflow/CMakeLists.txt's BSS_OVERFLOW_HEAP_END.
CONTROL_HEAP_END = 0x060FB000
# How far below and past it the SGL programs end: 8 KB each side, inside the 18 KB up to HWRAM_END.
SGL_MARGIN = 0x2000
# The probe's array, tests/bss_overflow/CMakeLists.txt's BSS_OVERFLOW_PROBE.
PROBE_SIZE = 16
# sgl.x's ASSERT message.
SGL_MESSAGE = "sgl.x: the program runs into SGL's system area"
# #1123's high stack's end: tests/bss_overflow/CMakeLists.txt's BSS_OVERFLOW_HIGH_STACK_TOP less its size.
HIGH_STACK_END = HWRAM_END - 0xA000
# The arrays change in multiples of this, which moves ___end by the same bytes: what follows the array in .bss keeps
# its place modulo 256 (arrays 64 bytes below and above the stack's end left ___end 204 bytes short, 28-12-2026).
STACK_STEP = 0x100
# janus.x's #1123 ASSERT messages, one per CPU.
STACK_MESSAGE = "janus.x: the {}'s stack is over the program in high work RAM"


def nm_symbols(nm, elf):
	"""{name: (address, size or None)} of the .elf's symbols (nm -S)."""
	r = subprocess.run([nm, "-S", str(elf)], capture_output=True, text=True)
	symbols = {}
	for line in r.stdout.splitlines():
		f = line.split()
		if len(f) == 4:
			symbols[f[3]] = (int(f[0], 16), int(f[1], 16))
		elif len(f) == 3:
			symbols[f[2]] = (int(f[0], 16), None)
	return symbols


def elf_word(elf, address):
	"""The 32-bit big-endian word at that address in the .elf's loaded sections (the SH-2's)."""
	data = Path(elf).read_bytes()
	u = lambda size, at: int.from_bytes(data[at:at + size], "big")
	shoff, shentsize, shnum = u(4, 0x20), u(2, 0x2E), u(2, 0x30)
	for i in range(shnum):
		at = shoff + i * shentsize
		kind, addr, offset, size = u(4, at + 4), u(4, at + 12), u(4, at + 16), u(4, at + 20)
		if kind == 1 and addr <= address and address + 4 <= addr + size:	# SHT_PROGBITS
			return u(4, offset + address - addr)
	raise ValueError(f"{elf}: no loaded section holds {address:#010x}")


def sgl_layout_reads(nm, elf):
	"""#552: SGL's system area's start read back from an SGL program three ways: {what: value}, or a string saying
	what is missing. Where heap_end is in sys_start (kernel/sys/init.h) comes from the program, its
	bss_overflow_heap_end_offset (#1129)."""
	symbols = nm_symbols(nm, elf)
	names = ("___janus_sgl_system_start", "_sys_start", "_TransList", "_bss_overflow_heap_end_offset")
	missing = [n for n in names if n not in symbols]
	if missing:
		return f"no {', '.join(missing)} in {Path(elf).name} (nm)"
	start = symbols["_sys_start"][0]
	offset = elf_word(elf, symbols["_bss_overflow_heap_end_offset"][0])
	return {
		"sgl.x's ___janus_sgl_system_start": symbols["___janus_sgl_system_start"][0],
		"sys_start's heap_end": elf_word(elf, start + offset),
		"TransList": elf_word(elf, symbols["_TransList"][0]),
	}


def sgl_layout_phase(cmake, out, nm):
	"""#552: the three reads of sgl_probe equal to sgl_layout.h's, sgl_symbols' .bin made with satsym's limit by the
	symbol, and the control's heap end the only read that differs. True when something failed."""
	failed = False
	cmd = [cmake, "--build", str(out), "--target", "bss_overflow_sgl_symbols_bin", "bss_overflow_sgl_layout_control_bin"]
	r = subprocess.run(cmd, capture_output=True, text=True)
	if r.returncode:
		print(buildlog.command_failure(cmd, r))
		return True
	print(f"PASS sgl_symbols: its .bin has its crash symbols, satsym's limit ___janus_sgl_system_start read from its .elf")
	for name, want in (("sgl_probe", None), ("sgl_layout_control", "sys_start's heap_end")):
		reads = sgl_layout_reads(nm, out / f"bss_overflow_{name}.elf")
		if isinstance(reads, str):
			print(f"FAIL {name}: {reads}")
			failed = True
			continue
		said = ", ".join(f"{k} {v:#010x}" for k, v in reads.items())
		differ = sorted(k for k, v in reads.items() if v != SGL_SYSTEM_START)
		if want is None:
			if differ:
				failed = True
				print(f"FAIL {name}: sgl_layout.h's SGL_SYSTEM_START is {SGL_SYSTEM_START:#010x}; {said}")
			else:
				print(f"PASS {name}: all three are sgl_layout.h's {SGL_SYSTEM_START:#010x}: {said}")
		elif differ == [want] and reads[want] == CONTROL_HEAP_END:
			print(f"PASS control {name}: the check fails, on {want} alone: {said}")
		else:
			failed = True
			print(f"FAIL control {name}: expected {want} alone at {CONTROL_HEAP_END:#010x}; {said}")
	return failed


def sgl_phase(cmake, configure, out, nm):
	"""#533: a program on the SGL face that runs into SGL's system area doesn't link, sgl.x and not janus.x saying so;
	one that fits links, and so do the control (sgl.x taken out) and the same end without libsgl. True when something
	failed."""
	failed = False
	cmd = [cmake, "--build", str(out), "--target", "bss_overflow_sgl_probe_bin"]
	r = subprocess.run(cmd, capture_output=True, text=True)
	if r.returncode:
		print(buildlog.command_failure(cmd, r))
		return True

	# Where an SGL program's own sections end: the probe's ___end less its array. The sizes below are built from it,
	# so libsgl growing moves them with it.
	probe = nm_symbols(nm, out / "bss_overflow_sgl_probe.elf")
	for name in ("___end", "_bss_overflow_array"):
		if name not in probe:
			print(f"FAIL sgl_probe: no {name} in its .elf (nm)")
			return True
	base = probe["___end"][0] - PROBE_SIZE

	# The non-SGL base, from fits' ___end minus its array's size.
	plain = nm_symbols(nm, out / "bss_overflow_fits.elf")
	for name in ("___end", "_bss_overflow_array"):
		if name not in plain:
			print(f"FAIL fits: no {name} in its .elf (nm)")
			return True
	plain_base = plain["___end"][0] - FITS_SIZE

	# Each size rounded up to 16 bytes; the 8 KB margins leave room for the rounding and the .bss's alignment.
	sgl_fits = (SGL_SYSTEM_START - SGL_MARGIN - base + 15) & ~15
	sgl_past = (SGL_SYSTEM_START + SGL_MARGIN - base + 15) & ~15
	plain_past = (SGL_SYSTEM_START + SGL_MARGIN - plain_base + 15) & ~15

	# Reconfigure with the computed sizes, then build the three that must link.
	reconfigure = configure + [f"-DBSS_OVERFLOW_SGL_FITS={sgl_fits}", f"-DBSS_OVERFLOW_SGL_PAST={sgl_past}",
		f"-DBSS_OVERFLOW_PLAIN_PAST={plain_past}"]
	build = [cmake, "--build", str(out), "--target", "bss_overflow_sgl_fits_bin",
		"bss_overflow_sgl_past_before_533_bin", "bss_overflow_plain_past_bin"]
	for cmd in (reconfigure, build):
		r = subprocess.run(cmd, capture_output=True, text=True)
		if r.returncode:
			print(buildlog.command_failure(cmd, r))
			return True

	# sgl_past must fail with sgl.x's message, not janus.x's: sgl.x is the one that checks the system area.
	cmd = [cmake, "--build", str(out), "--target", "bss_overflow_sgl_past"]
	r = subprocess.run(cmd, capture_output=True, text=True)
	text = (r.stdout or "") + (r.stderr or "")
	if r.returncode != 0 and SGL_MESSAGE in text and ASSERT_MESSAGE not in text:
		print(f"PASS sgl_past: the link stops: {SGL_MESSAGE!r}")
	else:
		failed = True
		print(f"FAIL sgl_past: exit {r.returncode}, ld said none of ({SGL_MESSAGE!r}, not {ASSERT_MESSAGE!r})")
		print(text[-2000:])

	# Read back the symbols of the three that linked.
	symbols = {n: nm_symbols(nm, out / f"bss_overflow_{n}.elf")
		for n in ("sgl_fits", "sgl_past_before_533", "plain_past")}
	for n in symbols:
		for name in ("_bss_overflow_array", "___end"):
			if name not in symbols[n]:
				print(f"FAIL {n}: no {name} in its .elf (nm)")
				return True

	# sgl_fits: the array ends at or below SGL's system area, so it links.
	sgl_fits_sym = symbols["sgl_fits"]
	if (sgl_fits_sym["_bss_overflow_array"][1] == sgl_fits
			and sgl_fits_sym["___end"][0] <= SGL_SYSTEM_START):
		print(f"PASS sgl_fits: links, ___end {sgl_fits_sym['___end'][0]:#010x} at or below SGL's system area")
	else:
		failed = True
		print(f"FAIL sgl_fits: array {sgl_fits_sym['_bss_overflow_array']}, ___end {sgl_fits_sym['___end'][0]:#010x}")

	# The control: sgl.x taken out, so the program links even though ___end is in SGL's system area.
	sgl_past_ctrl = symbols["sgl_past_before_533"]
	if (sgl_past_ctrl["_bss_overflow_array"][1] == sgl_past
			and SGL_SYSTEM_START < sgl_past_ctrl["___end"][0] <= HWRAM_END):
		print(f"PASS control sgl_past_before_533: links without sgl.x, ___end {sgl_past_ctrl['___end'][0]:#010x} "
			f"in SGL's system area")
	else:
		failed = True
		print(f"FAIL control sgl_past_before_533: array {sgl_past_ctrl['_bss_overflow_array']}, "
			f"___end {sgl_past_ctrl['___end'][0]:#010x}")

	# Without libsgl, high work RAM's end is still the limit: ___end past SGL's start but within HWRAM_END.
	plain_past_sym = symbols["plain_past"]
	if (plain_past_sym["_bss_overflow_array"][1] == plain_past
			and SGL_SYSTEM_START < plain_past_sym["___end"][0] <= HWRAM_END):
		print(f"PASS plain_past: links: without libsgl high work RAM's end is still the limit, "
			f"___end {plain_past_sym['___end'][0]:#010x}")
	else:
		failed = True
		print(f"FAIL plain_past: array {plain_past_sym['_bss_overflow_array']}, "
			f"___end {plain_past_sym['___end'][0]:#010x}")

	return failed


def stack_phase(cmake, configure, out, nm, fits):
	"""#1123: for each CPU, an array ending just below a high stack links, one ending just into it doesn't, and links
	without janus.x's check. fits is nm's reading of the fits program."""
	fits_size = FITS_SIZE + (HIGH_STACK_END - fits["___end"][0]) // STACK_STEP * STACK_STEP
	sizes = {"FITS": fits_size, "PAST": fits_size + STACK_STEP}
	cmd = configure + [f"-DBSS_OVERFLOW_STACK_{n}={v:#x}" for n, v in sizes.items()]
	linked = [f"stack_{cpu}_{case}" for cpu in ("master", "slave") for case in ("fits", "past_before_1123")]
	for c in (cmd, [cmake, "--build", str(out), "--target"] + [f"bss_overflow_{n}_bin" for n in linked]):
		r = subprocess.run(c, capture_output=True, text=True)
		if r.returncode:
			print(buildlog.command_failure(c, r))
			return True

	failed = False
	for cpu in ("master", "slave"):
		c = [cmake, "--build", str(out), "--target", f"bss_overflow_stack_{cpu}_past"]
		r = subprocess.run(c, capture_output=True, text=True)
		text = (r.stdout or "") + (r.stderr or "")
		if r.returncode != 0 and STACK_MESSAGE.format(cpu) in text:
			print(f"PASS stack_{cpu}_past: the link stops: {STACK_MESSAGE.format(cpu)!r}")
		else:
			failed = True
			print(f"FAIL stack_{cpu}_past: exit {r.returncode}, ld didn't say {STACK_MESSAGE.format(cpu)!r}")
			print(text[-2000:])
		for case, low, high in (("fits", HIGH_STACK_END - STACK_STEP + 1, HIGH_STACK_END),
				("past_before_1123", HIGH_STACK_END + 1, HIGH_STACK_END + STACK_STEP)):
			name = f"stack_{cpu}_{case}"
			end = nm_symbols(nm, out / f"bss_overflow_{name}.elf").get("___end", (0, None))[0]
			if low <= end <= high:
				print(f"PASS {name}: links, ___end {end:#010x}, the stack's end {HIGH_STACK_END:#010x}")
			else:
				failed = True
				print(f"FAIL {name}: ___end {end:#010x} not from {low:#010x} to {high:#010x}")
	return failed


def main():
	parser = argparse.ArgumentParser(description="A program past high work RAM's end doesn't link (#501).")
	parser.add_argument("build", help="the repository's build of the sdk (its CMakeCache.txt)")
	parser.add_argument("--keep", metavar="FOLDER", help="build in this folder and keep it")
	args = parser.parse_args()

	cache = Path(args.build).resolve() / "CMakeCache.txt"
	if not cache.is_file():
		print(f"not found: {cache}")
		return 1
	entries = read_cache(cache)
	for name in ("CMAKE_HOME_DIRECTORY", "CMAKE_TOOLCHAIN_FILE", "CMAKE_GENERATOR", "SATURN_TOOLCHAIN"):
		if not entries.get(name):
			print(f"FAIL: {name} not in CMakeCache.txt")
			return 1
	sdk = Path(entries["CMAKE_HOME_DIRECTORY"])
	project = sdk / "tests" / "bss_overflow"
	nm = shutil.which("sh2eb-elf-nm", path=str(Path(entries["SATURN_TOOLCHAIN"]) / "bin"))
	if nm is None:
		print(f"FAIL: no sh2eb-elf-nm in {entries['SATURN_TOOLCHAIN']}/bin")
		return 1
	cmake = os.environ.get("CMAKE") or entries.get("CMAKE_COMMAND") or "cmake"

	keep = Path(args.keep).resolve() if args.keep else None
	base = keep if keep else Path(tempfile.mkdtemp(prefix="janus-bss-overflow-"))
	base.mkdir(parents=True, exist_ok=True)
	out = base / "build"
	try:
		configure = [cmake, "-S", str(project), "-B", str(out), "-G", entries["CMAKE_GENERATOR"],
			"--toolchain", entries["CMAKE_TOOLCHAIN_FILE"], f"-DSATURN_SDK={sdk.as_posix()}",
			"-DSATURN_BUILD_SAMPLES=OFF", "-DSATURN_BUILD_TESTS=OFF"]
		for name in ("CMAKE_MAKE_PROGRAM", "CMAKE_BUILD_TYPE", "SATURN_HOST_TOOLS", "SATURN_TOOLCHAIN", "LIBYAUL_IP_DIR"):
			if entries.get(name):
				configure.append(f"-D{name}={entries[name]}")
		# The reference tree's Janus, built once per tree, unless these options change it (#622).
		configure += buildtree.janus_args(entries["CMAKE_CACHEFILE_DIR"], configure)
		linked = ["fits", "past_before_501", "uncached_before_501"]
		for cmd in (configure, [cmake, "--build", str(out), "--target"] + [f"bss_overflow_{n}_bin" for n in linked]):
			r = subprocess.run(cmd, capture_output=True, text=True)
			if r.returncode:
				print(buildlog.command_failure(cmd, r))
				return 1

		failed = False
		# 1. The two that must not link, each stopped by its own check. The .elf's target alone, so that nothing
		# else fails in the same build.
		for name, expected in (("past", (ASSERT_MESSAGE,)), ("uncached", (ASSERT_MESSAGE,))):
			cmd = [cmake, "--build", str(out), "--target", f"bss_overflow_{name}"]
			r = subprocess.run(cmd, capture_output=True, text=True)
			text = (r.stdout or "") + (r.stderr or "")
			said = [e for e in expected if e in text]
			if r.returncode != 0 and said:
				print(f"PASS {name}: the link stops: {said[0]!r}")
			else:
				failed = True
				print(f"FAIL {name}: exit {r.returncode}, ld said none of {expected}")
				print(text[-2000:])

		# 2. What linked, read back with nm.
		symbols = {n: nm_symbols(nm, out / f"bss_overflow_{n}.elf") for n in linked}
		for n in linked:
			for name in ("_bss_overflow_array", "___bss_end", "___end"):
				if name not in symbols[n]:
					print(f"FAIL {n}: no {name} in its .elf (nm)")
					return 1
		fits = symbols["fits"]
		if (fits["_bss_overflow_array"][1] == FITS_SIZE and fits["___bss_end"][0] <= HWRAM_END
				and fits["___end"][0] <= HWRAM_END):
			print(f"PASS fits: links, its {FITS_SIZE:#x}-byte array in .bss, ___bss_end {fits['___bss_end'][0]:#010x} "
				f"and ___end {fits['___end'][0]:#010x} at or below {HWRAM_END:#010x}")
		else:
			failed = True
			print(f"FAIL fits: array {fits['_bss_overflow_array']}, ___bss_end {fits['___bss_end'][0]:#010x}, "
				f"___end {fits['___end'][0]:#010x}")

		# 3. The control: the old rule links both, and each is past the end as the check it lacks would have said.
		past = symbols["past_before_501"]
		if past["_bss_overflow_array"][1] == PAST_SIZE and past["___bss_end"][0] > HWRAM_END:
			print(f"PASS control past_before_501: links, ___bss_end {past['___bss_end'][0]:#010x} past {HWRAM_END:#010x}")
		else:
			failed = True
			print(f"FAIL control past_before_501: array {past['_bss_overflow_array']}, ___bss_end {past['___bss_end'][0]:#010x}")
		unc = symbols["uncached_before_501"]
		# The array's address is cache-through: its physical one (A31-A29 off), and its end.
		unc_at, unc_size = unc["_bss_overflow_array"]
		unc_end = (unc_at & 0x1FFFFFFF) + (unc_size or 0)
		if unc_size == PAST_SIZE and unc_end > HWRAM_END and unc["___end"][0] > HWRAM_END:
			print(f"PASS control uncached_before_501: links, its array up to {unc_end:#010x} and ___end "
				f"{unc['___end'][0]:#010x} past {HWRAM_END:#010x}")
		else:
			failed = True
			print(f"FAIL control uncached_before_501: array {unc['_bss_overflow_array']}, up to {unc_end:#010x}, ___end "
				f"{unc['___end'][0]:#010x}")
		# 4. #533: programs on the SGL face, against SGL's system area.
		if sgl_phase(cmake, configure, out, nm):
			failed = True
		# 5. #552: SGL's system area's start, one value read back three ways.
		if sgl_layout_phase(cmake, out, nm):
			failed = True
		# 6. #1123: programs with a stack in high work RAM above them.
		if stack_phase(cmake, configure, out, nm, fits):
			failed = True
		if failed:
			return 1
		print("bss_overflow: a program past high work RAM's end doesn't link, and links with janus.x before #501; "
			"an SGL program in SGL's system area doesn't link, and links without sgl.x; SGL's system area's start is "
			"one value; a program into a high stack doesn't link, and links without janus.x's check")
		return 0
	finally:
		if not keep:
			shutil.rmtree(base, ignore_errors=True)


if __name__ == "__main__":
	sys.exit(main())
