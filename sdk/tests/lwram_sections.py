#!/usr/bin/env python3
"""
Name:         lwram_sections.py
Description:  A program's code and data placed in low work RAM (#502), in the source and by name
              (LOW_WORK_RAM_SECTIONS, zeroed data too, #532): nm finds them there, the build writes LWRAM.BIN the size
              janus.x gives, without the zeroed data, and on the native emulator libjanus loads it before the
              constructors. The control, the same program with nothing there, fails exactly the checks only the
              loader passes; the as_data control's LWRAM.BIN holds the zeroed array. Two programs must not link.
Version:      0.3.1
Created:      07-12-2026
Modified:     16-12-2026 (0.3.1: frames counted from power on with the console drive's boot, #832),
              09-12-2026 (0.3.0: the runs stop on the program's last line, --sci-until, #621; the tree's Janus, #622)
Author:       Sebastian Toyos

Why it is built this way (#502): low work RAM is 1 MB at 00200000H (SCU User's Manual, third version, 1.2 "SCU
Mapping", figure 1.3, p. 4). The IP.BIN's loader reads one file into high work RAM, so what a program places in low
work RAM is a file of its own, LWRAM.BIN, which libjanus reads back. sdk/tests/lwram_sections builds four discs and
a program:

- lwram_sections: a function, read-only data, data and zeroed data placed in the source (janus.x's .lwram.*
  sections), a function, a table and a 16 KB zeroed array placed by name. nm must find all seven in low work RAM,
  below ___lwram_end, and the zeroed array in .lwram.bss, past ___lwram_image_end (#532); LWRAM.BIN must be
  ___lwram_image_end - 00200000H bytes and in the disc's root. On the native its fifteen checks must pass:
  user_early_init writes a pattern over the data and both zeroed arrays before the loader runs, then a constructor
  of priority 101 and main call the functions and read everything back, and lwram_malloc's block lies between the
  sections' end and the master's stack (512 KB at the top of low work RAM).
- lwram_sections_control: the same program with nothing placed there. nm must find all seven in high work RAM, the
  disc has no LWRAM.BIN, and on the native the seven address checks, the data's and both zeroed arrays' must fail
  (the pattern stays) while the other five pass.
- lwram_sections_as_data (#532's control, a program): the same patterns all in the loaded .lwram.sections, as #502
  placed a .bss pattern. Its zeroed array must be below ___lwram_image_end and its LWRAM.BIN larger than
  lwram_sections' by at least the array's 16 KB: what the test says of LWRAM.BIN's size can tell the two rules apart.
- lwram_sections_no_loader (sections there without LOW_WORK_RAM) and lwram_sections_over_stack (the master's stack
  over all of low work RAM): neither may link, janus.x naming why.
- lwram_sections_ambiguous, only with LWRAM_SECTIONS_AMBIGUOUS: a pattern, *lwram_sections_by_name*, that names the
  zeroed array and the function alike. Its configure must stop, saturn.cmake naming the pattern; the configure without
  it is the control.

    py sdk/tests/lwram_sections.py <repository's build of the sdk> [--keep <folder>] [--emulator native|PATH]
        [--config INI] [--bios us|eur|jp|PATH] [--bios-dir DIR]

The sdk, the toolchain and the generator come from the reference's CMakeCache.txt, as tls.py takes them. The program's
lines go out over the master's SCI (--sci-out, the native's option), read as libgimbal.py reads its discs.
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
from libgimbal import run_disc
from sci_out import read_cache

# Low work RAM: 1 MB at 0x00200000 (SCU User's Manual, third version, figure 1.3, p. 4).
LWRAM_START = 0x00200000
LWRAM_END = 0x00200000 + 0x00100000
# High work RAM's start: the control's sections are there.
HWRAM_START = 0x06000000
# The symbols the test places in low work RAM, as tests/lwram_sections/main.c names them.
SYMBOLS = ("_lwram_sections_add", "_lwram_sections_by_name_mul", "_lwram_sections_by_name_table",
	"_lwram_sections_rodata", "_lwram_sections_data", "_lwram_sections_bss", "_lwram_sections_by_name_zeroed")
# The zeroed array a .bss pattern places (#532), and its size: main.c's LWRAM_SECTIONS_ZEROED_WORDS words of 4 bytes.
ZEROED = "_lwram_sections_by_name_zeroed"
ZEROED_SIZE = 4096 * 4
# The program's own checks, printed as "lwram_sections: <check> PASS <address>" or FAIL.
CHECKS = ("addr_text", "addr_by_name_text", "addr_by_name_rodata", "addr_rodata", "addr_data", "addr_bss",
	"addr_by_name_bss", "call_text", "call_by_name", "ctor", "rodata", "data", "bss_zero", "by_name_bss_zero", "heap")
# The checks that fail in the control, whose sections are in high work RAM: the addresses aren't low work RAM's, and
# no loader writes the data and the zeroed data after user_early_init's pattern.
CONTROL_FAILS = ("addr_text", "addr_by_name_text", "addr_by_name_rodata", "addr_rodata", "addr_data", "addr_bss",
	"addr_by_name_bss", "data", "bss_zero", "by_name_bss_zero")
# The two that must not link, each stopped by its own check.
NO_LINK = (("lwram_sections_no_loader", "janus.x: sections in low work RAM need their loader"),
	("lwram_sections_over_stack", "janus.x: the master's stack is over the program's sections in low work RAM"))
# saturn.cmake's word for a pattern that may name zeroed and loaded sections alike (#532).
AMBIGUOUS_MESSAGE = "'*lwram_sections_by_name*' may name zeroed sections and loaded ones"
# SDK discs reach the program near frame 855 (measure at 1380 and up).
FRAMES = 1680
# main.c's last line: the runs stop at the end of the frame it went out in, FRAMES only the cap (#621).
LAST_LINE = "lwram_sections: end"
LINE = re.compile(r"^lwram_sections: (\w+) (PASS|FAIL) ([0-9A-F]{8})$")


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


def symbol(symbols, name):
	"""(address, size or None) of name, which an LTO pass may have renamed to name.lto_priv.0."""
	if name in symbols:
		return symbols[name]
	for n, v in symbols.items():
		if n.startswith(name + "."):
			return v
	return None


def checks(text):
	"""{check: (status, address)} of the program's own lines, and whether it said it ended."""
	found = {}
	ended = False
	for line in text.splitlines():
		m = LINE.match(line)
		if m:
			found[m.group(1)] = (m.group(2), int(m.group(3), 16))
		elif line.startswith("lwram_sections: end"):
			ended = True
	return found, ended


def main():
	parser = argparse.ArgumentParser(description="A program's code and data in low work RAM need their loader (#502).")
	parser.add_argument("build", help="the repository's build of the sdk (its CMakeCache.txt)")
	parser.add_argument("--keep", metavar="FOLDER", help="build in this folder and keep it")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()

	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(f"lwram_sections.py: {e}")
		return 2
	print(f"emulator: {run}")
	if run.kind != "native":
		print("lwram_sections.py: --sci-out is the native emulator's (chevoz_headless, #149)", file=sys.stderr)
		return 2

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
	project = sdk / "tests" / "lwram_sections"
	nm = shutil.which("sh2eb-elf-nm", path=str(Path(entries["SATURN_TOOLCHAIN"]) / "bin"))
	if nm is None:
		print(f"FAIL: no sh2eb-elf-nm in {entries['SATURN_TOOLCHAIN']}/bin")
		return 1
	cmake = os.environ.get("CMAKE") or entries.get("CMAKE_COMMAND") or "cmake"

	keep = Path(args.keep).resolve() if args.keep else None
	base = keep if keep else Path(tempfile.mkdtemp(prefix="janus-lwram-"))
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
		linked = ["lwram_sections", "lwram_sections_control"]
		targets = [f"{n}_disc" for n in linked] + ["lwram_sections_as_data_bin"]
		for cmd in (configure, [cmake, "--build", str(out), "--target"] + targets):
			r = subprocess.run(cmd, capture_output=True, text=True)
			if r.returncode:
				print(buildlog.command_failure(cmd, r))
				return 1

		failed = False
		# 0. A pattern that may name both kinds stops the configure (#532); the configure above, without it, passed.
		ambiguous = configure.copy()
		ambiguous[ambiguous.index(str(out))] = str(base / "ambiguous")
		r = subprocess.run(ambiguous + ["-DLWRAM_SECTIONS_AMBIGUOUS=ON"], capture_output=True, text=True)
		text = (r.stdout or "") + (r.stderr or "")
		if r.returncode != 0 and AMBIGUOUS_MESSAGE in " ".join(text.split()):
			print(f"PASS ambiguous: the configure stops: {AMBIGUOUS_MESSAGE!r}")
		else:
			failed = True
			print(f"FAIL ambiguous: exit {r.returncode}, saturn.cmake didn't say {AMBIGUOUS_MESSAGE!r}")
			print(text[-2000:])

		# 1. The two that must not link, each stopped by its own check. The target alone, so that nothing else fails
		# in the same build.
		for name, message in NO_LINK:
			cmd = [cmake, "--build", str(out), "--target", name]
			r = subprocess.run(cmd, capture_output=True, text=True)
			text = (r.stdout or "") + (r.stderr or "")
			if r.returncode != 0 and message in text:
				print(f"PASS {name}: the link stops: {message!r}")
			else:
				failed = True
				print(f"FAIL {name}: exit {r.returncode}, ld said none of ({message!r})")
				print(text[-2000:])

		# 2. What linked, read back with nm.
		symbols = {n: nm_symbols(nm, out / f"{n}.elf") for n in linked + ["lwram_sections_as_data"]}
		for n in symbols:
			for name in SYMBOLS + ("___lwram_end",):
				if symbol(symbols[n], name) is None:
					print(f"FAIL {n}: no {name} in its .elf (nm)")
					return 1
		test = symbols["lwram_sections"]
		end = symbol(test, "___lwram_end")[0]
		bad = [n for n in SYMBOLS if not LWRAM_START <= symbol(test, n)[0] < end]
		if bad:
			failed = True
			print(f"FAIL test: {', '.join(bad)} not in low work RAM [{LWRAM_START:#010x}, {end:#010x})")
		else:
			print(f"PASS test: all of {len(SYMBOLS)} symbols in low work RAM, below ___lwram_end {end:#010x}")
		image_end = symbol(test, "___lwram_image_end")
		test_size = None
		if image_end is None or image_end[0] <= LWRAM_START:
			failed = True
			print(f"FAIL test: ___lwram_image_end {image_end if image_end else 'absent'} not past {LWRAM_START:#010x}")
		else:
			bin_path = out / "lwram_sections.lwram" / "LWRAM.BIN"
			size = bin_path.stat().st_size if bin_path.is_file() else None
			want = image_end[0] - LWRAM_START
			if size == want:
				test_size = size
				print(f"PASS test: LWRAM.BIN {size} bytes, ___lwram_image_end {image_end[0]:#010x} - {LWRAM_START:#010x}")
			else:
				failed = True
				print(f"FAIL test: LWRAM.BIN {size if size is not None else 'absent'}, image is {want} bytes")
		# #532: the zeroed array placed by a .bss pattern is in .lwram.bss, which the loader zeroes, not in the loaded
		# part, so LWRAM.BIN holds none of it.
		zeroed = symbol(test, ZEROED)
		bss_start = symbol(test, "___lwram_bss_start")
		bss_end = symbol(test, "___lwram_bss_end")
		if (image_end is None or bss_start is None or bss_end is None or zeroed[1] != ZEROED_SIZE
				or not image_end[0] <= bss_start[0] <= zeroed[0] < zeroed[0] + zeroed[1] <= bss_end[0]):
			failed = True
			print(f"FAIL test: {ZEROED} {zeroed[0]:#010x} +{zeroed[1]} not in .lwram.bss "
				f"[{bss_start[0] if bss_start else 0:#010x}, {bss_end[0] if bss_end else 0:#010x}) past the image")
		else:
			print(f"PASS test: {ZEROED} at {zeroed[0]:#010x}, {zeroed[1]} bytes, in .lwram.bss "
				f"[{bss_start[0]:#010x}, {bss_end[0]:#010x}), past ___lwram_image_end {image_end[0]:#010x}")
		# The as_data control: the same array in the loaded part, as #502 put a .bss pattern. Its LWRAM.BIN must be
		# larger than the test's by the array at least, or the size check above couldn't tell the rules apart.
		as_data = symbols["lwram_sections_as_data"]
		as_data_end = symbol(as_data, "___lwram_image_end")
		as_data_zeroed = symbol(as_data, ZEROED)
		as_data_path = out / "lwram_sections_as_data.lwram" / "LWRAM.BIN"
		as_data_size = as_data_path.stat().st_size if as_data_path.is_file() else None
		if (as_data_end is None or as_data_size != as_data_end[0] - LWRAM_START
				or not LWRAM_START <= as_data_zeroed[0] < as_data_zeroed[0] + ZEROED_SIZE <= as_data_end[0]):
			failed = True
			print(f"FAIL as_data: {ZEROED} at {as_data_zeroed[0]:#010x} not in its loaded part, or LWRAM.BIN "
				f"{as_data_size} is not ___lwram_image_end {as_data_end[0] if as_data_end else 0:#010x} - {LWRAM_START:#010x}")
		elif test_size is None or as_data_size - test_size < ZEROED_SIZE:
			failed = True
			print(f"FAIL as_data: LWRAM.BIN {as_data_size} bytes, the test's {test_size}: not {ZEROED_SIZE} more")
		else:
			print(f"PASS as_data: {ZEROED} at {as_data_zeroed[0]:#010x} in the loaded part; LWRAM.BIN {as_data_size} "
				f"bytes, {as_data_size - test_size} more than the test's {test_size}")
		disc_bin = out / "lwram_sections.cd" / "LWRAM.BIN"
		if disc_bin.is_file():
			print(f"PASS test: the disc's copy {disc_bin} is there")
		else:
			failed = True
			print(f"FAIL test: no {disc_bin}")
		control = symbols["lwram_sections_control"]
		bad = [n for n in SYMBOLS if symbol(control, n)[0] < HWRAM_START]
		if bad:
			failed = True
			print(f"FAIL control: {', '.join(bad)} below high work RAM's start {HWRAM_START:#010x}")
		else:
			print(f"PASS control: all of {len(SYMBOLS)} symbols at or above {HWRAM_START:#010x}")
		control_bin = out / "lwram_sections_control.cd" / "LWRAM.BIN"
		if control_bin.is_file():
			failed = True
			print(f"FAIL control: {control_bin} is there, the control has no low work RAM image")
		else:
			print(f"PASS control: no {control_bin}")

		# 3. Both discs, each printing what its own sections are.
		for name, want in (("lwram_sections", CHECKS), ("lwram_sections_control", CHECKS)):
			cue = out / f"{name}.cue"
			try:
				failed_run, report, text = run_disc(run, name, cue, FRAMES, base, LAST_LINE)
			except Exception as e:
				failed = True
				print(f"FAIL {name}: {e}")
				continue
			print(report)
			if failed_run:
				failed = True
				print(f"FAIL {name}: the disc didn't reach the program")
				continue
			found, ended = checks(text)
			if not ended:
				failed = True
				print(f"FAIL {name}: the program didn't say 'lwram_sections: end'")
				continue
			missing = [c for c in want if c not in found]
			if missing:
				failed = True
				print(f"FAIL {name}: no line for {', '.join(missing)}")
				continue
			if name == "lwram_sections":
				bad = [c for c in want if found[c][0] != "PASS"]
				if bad:
					failed = True
					print(f"FAIL {name}: {', '.join(f'{c} {found[c][0]} {found[c][1]:#010x}' for c in bad)}")
				else:
					print(f"PASS {name}: all {len(want)} checks pass")
				continue
			bad = [c for c in want if (c in CONTROL_FAILS) != (found[c][0] == "FAIL")]
			if bad:
				failed = True
				print(f"FAIL {name}: {', '.join(f'{c} {found[c][0]} {found[c][1]:#010x}' for c in bad)}")
			else:
				print(f"PASS {name}: the {len(CONTROL_FAILS)} checks of high work RAM's sections fail "
					f"({', '.join(CONTROL_FAILS)}) and the other {len(want) - len(CONTROL_FAILS)} pass")
		if failed:
			return 1
		print("lwram_sections: a program's code and data load into low work RAM, the control fails where it must, "
			"and the two that must not link don't")
		return 0
	finally:
		if not keep:
			shutil.rmtree(base, ignore_errors=True)


if __name__ == "__main__":
	sys.exit(main())
