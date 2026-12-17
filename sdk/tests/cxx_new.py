#!/usr/bin/env python3
"""
Name:         cxx_new.py
Description:  The C++ runtime without exceptions (#193) on the native emulator: runs sdk/tests/cxx_new's discs
              with --sci-out and compares what the master wrote with what new.cxx and own.cxx must write (new
              and delete in every form, a plain new that fails ending in std::terminate's handler, a program's
              own operator new replacing Janus's, a throw caught in a program built with -fexceptions, std::string
              and std::wstring), each with its control; and reads cxx_new's and cxx_new_string's maps, which
              must hold none of libsupc++'s exception runtime nor libgcc's unwinder, where their controls' must.
Version:      0.4.1
Created:      27-11-2026
Modified:     16-12-2026 (0.4.1: frames counted from power on with the console drive's boot, #832),
              09-12-2026 (0.4.0: the runs stop on the program's last line, --sci-until, #621; the tree's Janus, #622)
Author:       Sebastian Toyos

Why it is built this way (issue #193): the expected text comes from the standard, as new.cxx's and own.cxx's
comments say, never from the emulator. Each check has a control where the answer is known: cxx_new_control's
last new fits, so it returns; cxx_new_own_control has no operator new of its own, so nothing counts;
cxx_new_throw_control throws with no handler, so it ends in std::terminate's handler, as cxx_new_throw would
if the unwinder found no frame; and cxx_new_eh is new.cxx linked with -u ___cxa_throw, whose map must show
libsupc++'s eh_throw.o and libgcc's unwinder, so a map check that finds nothing is not a check that can't see.
cxx_new_string (#240) uses std::string and std::wstring, whose members libjanus's c++-string.cxx instantiates
without exceptions; its control, cxx_new_string_libstdcxx, links -lstdc++ before libjanus, so the members come from
libstdc++'s string-inst.o and wstring-inst.o, built with exceptions, and its map must show what they bring. Both
must write what the standard gives for string.cxx's operations.

The map check reads the "Archive member included" part of the map ld writes (-Map, saturn.cmake), which names
each archive member the link took, and the memory map for the symbols and .eh_frame's input sections.

The discs are either built from sdk/tests/cxx_new (the reference build of the sdk gives the toolchain and the
settings, as cxx_runtime.py does) or taken from --discs, with their maps beside them.

    py sdk/tests/cxx_new.py [reference] [--discs DIR] [--emulator native|htmlsaturn|PATH]
        [--config INI] [--bios us|eur|jp|PATH] [--bios-dir DIR] [--keep <folder>]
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
import sci_project
from cxx_runtime import check_cpu
from sci_out import parse_sci_out, read_cache


# SDK discs reach the program near frame 855; the output ends a few frames after.
FRAMES = 1380

# These must match new.cxx.
NEW_CHECKS = (
	b"ok new delete\n"
	b"ok sized array delete\n"
	b"ok aligned new\n"
	b"ok nothrow new\n"
	b"ok pure virtual\n"
	b"new: calling\n"
)
NEW = NEW_CHECKS + b"new handler 1\nterminate\n"
NEW_CONTROL = NEW_CHECKS + b"FAIL new returned\nmain returns\n"

# These must match own.cxx.
OWN = b"own new 4\nown delete 4\nok values\n"
OWN_CONTROL = b"own new 0\nown delete 0\nok values\n"

# These must match throw.cxx.
THROW = b"throw: calling\nok cleanup\nok caught\nmain returns\n"
THROW_CONTROL = b"throw: calling\nterminate\n"

# These must match string.cxx: the control writes the same.
STRING = b"ok string\nok wstring\nmain returns\n"

EXPECTED = {
	"cxx_new.cue": NEW,
	"cxx_new_control.cue": NEW_CONTROL,
	"cxx_new_own.cue": OWN,
	"cxx_new_own_control.cue": OWN_CONTROL,
	"cxx_new_throw.cue": THROW,
	"cxx_new_throw_control.cue": THROW_CONTROL,
	"cxx_new_string.cue": STRING,
	"cxx_new_string_libstdcxx.cue": STRING,
}

# The maps, each with its control: the first must have none of the exception runtime, the control's must.
MAPS = (
	("cxx_new.map", "cxx_new_eh.map"),
	("cxx_new_string.map", "cxx_new_string_libstdcxx.map"),
)

# libsupc++'s objects that throw, catch or unwind, and those Janus's c++-runtime.cxx stands for (were one taken,
# its symbols would be defined twice or Janus's left out); libgcc's unwinder. libsupc++'s eh_term_handler.o and
# eh_unex_handler.o hold only the handlers' variables, which Janus's std::terminate reads, and stay.
EXCEPTION_MEMBER = re.compile(
	r"^(libstdc\+\+|libsupc\+\+)\.a\((eh_(?!term_handler|unex_handler)\w+|new_op\w*|del_op\w*|pure|functexcept)\.o\)$"
	r"|^libgcc\.a\(unwind[\w-]*\.o\)$")

# Symbols that only the exception runtime defines.
EXCEPTION_SYMBOLS = ("___cxa_throw", "___cxa_begin_catch", "___gxx_personality_v0", "__Unwind_RaiseException",
	"__Unwind_Find_FDE", "___cxa_allocate_exception")

# An archive member in the map: the folders before the archive's name go.
ARCHIVE_MEMBER = re.compile(r"(?:\S*[/\\])?(lib[\w+]*\.a\([^)]+\))")


def map_findings(path):
	"""The exception runtime a map shows: (members, symbols, .eh_frame size, .eh_frame's inputs)."""
	text = path.read_text(encoding="utf-8", errors="replace")
	included, _, rest = text.partition("Discarded input sections")
	members = sorted({m.group(1) for m in ARCHIVE_MEMBER.finditer(included)})
	found = [m for m in members if EXCEPTION_MEMBER.match(m)]

	memory = rest.partition("Linker script and memory map")[2]
	symbols = [s for s in EXCEPTION_SYMBOLS if re.search(r"^\s+0x[0-9a-f]+\s+" + re.escape(s) + r"$", memory, re.M)]

	size = 0
	inputs = []
	m = re.search(r"^\.eh_frame\s+0x[0-9a-f]+\s+0x([0-9a-f]+)\n(.*?)^\S", memory, re.M | re.S)
	if m:
		size = int(m.group(1), 16)
		for line in m.group(2).splitlines():
			member = ARCHIVE_MEMBER.search(line)
			if member:
				inputs.append(member.group(1))
			elif line.strip().endswith(".o"):
				inputs.append(re.split(r"[/\\]", line.strip())[-1])
	return found, symbols, size, inputs


def check_maps(maps):
	"""Each map must show none of the exception runtime, its control's must. True when it failed."""
	failed = False
	for name, control in MAPS:
		found, symbols, size, inputs = map_findings(maps[name])
		eh_inputs = [i for i in inputs if EXCEPTION_MEMBER.match(i)]
		print(f"{name}: .eh_frame {size} bytes from {', '.join(inputs) or 'nothing'}")
		if found or symbols or eh_inputs:
			print(f"FAIL {name}: the exception runtime is linked: members {found}, symbols {symbols}, .eh_frame from {eh_inputs}")
			failed = True
		else:
			print(f"ok {name}: no exception runtime member, symbol or table")

		found, symbols, size, _ = map_findings(maps[control])
		if not found or not symbols:
			print(f"FAIL {control}: the control's map should show the exception runtime: members {found}, symbols {symbols}")
			failed = True
		else:
			print(f"ok {control}: the control's map shows {len(found)} members ({', '.join(found)}), .eh_frame {size} bytes")
	return failed


def main():
	parser = argparse.ArgumentParser(description="The C++ runtime without exceptions (#193) on the native emulator.")
	parser.add_argument("reference", nargs="?", help="the reference build of the sdk (its CMakeCache.txt)")
	parser.add_argument("--discs", metavar="DIR", help="take the discs EXPECTED names and their maps from DIR and build nothing")
	parser.add_argument("--keep", metavar="FOLDER", help="run in this folder and keep it")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()

	if not args.reference and not args.discs:
		parser.print_usage(sys.stderr)
		print("cxx_new.py: error: one of reference or --discs is required", file=sys.stderr)
		return 2

	keep = Path(args.keep).resolve() if args.keep else None
	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(f"cxx_new.py: {e}")
		return 2
	print(f"emulator: {run}")

	if run.kind != "native":
		print("cxx_new.py: --sci-out is the native emulator's (chevoz_headless, #149); htmlsaturn stays as it is", file=sys.stderr)
		return 2

	base = keep if keep else Path(tempfile.mkdtemp(prefix="janus-cxx_new-"))
	base.mkdir(parents=True, exist_ok=True)
	try:
		if args.discs:
			dirs = Path(args.discs).resolve()
		else:
			build = Path(args.reference).resolve()
			cache = build / "CMakeCache.txt"
			if not cache.is_file():
				print(f"not found: {cache}")
				return 1
			entries = read_cache(cache)

			for name in ("CMAKE_HOME_DIRECTORY", "CMAKE_TOOLCHAIN_FILE", "CMAKE_GENERATOR"):
				if not entries.get(name):
					print(f"FAIL: {name} not in CMakeCache.txt")
					return 1
			sdk = Path(entries["CMAKE_HOME_DIRECTORY"])
			project = Path(__file__).resolve().parent / "cxx_new"

			cmake = os.environ.get("CMAKE") or entries.get("CMAKE_COMMAND") or "cmake"

			configure = [cmake, "-S", str(project), "-B", str(base / "build"),
				"-G", entries["CMAKE_GENERATOR"],
				"--toolchain", entries["CMAKE_TOOLCHAIN_FILE"],
				f"-DSATURN_SDK={sdk.as_posix()}",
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
			dirs = base / "build"

		discs = {}
		maps = {}
		for name in list(EXPECTED) + [m for pair in MAPS for m in pair]:
			p = dirs / name
			if not p.is_file():
				print(f"FAIL: {p} not found")
				return 1
			(maps if name.endswith(".map") else discs)[name] = p

		failed = check_maps(maps)

		for name, cue in discs.items():
			out_file = base / f"{Path(name).stem}-sci-out.txt"
			# The run stops at the end of the frame of the disc's last expected line, FRAMES only the cap (#621):
			# terminate and _Exit, or main's return with no destructor that prints, so nothing comes after it.
			last = EXPECTED[name].rstrip(b"\n").rsplit(b"\n", 1)[-1].decode()
			cmd = [str(run.path), str(cue), str(FRAMES), run.bios, "--sci-out", str(out_file),
				*sci_project.until_args(run, last)]
			r = subprocess.run(cmd, capture_output=True, text=True)
			if r.returncode != 0:
				print(f"FAIL: {name}: exit {r.returncode}\n{r.stderr[-2000:]}")
				failed = True
				continue
			if not out_file.is_file():
				print(f"FAIL: {name}: {out_file} was not written")
				failed = True
				continue

			try:
				lines = parse_sci_out(out_file)
			except ValueError as e:
				print(f"FAIL {name}: {e}")
				failed = True
				continue

			if check_cpu(lines, Path(name).stem, "master", EXPECTED[name]):
				failed = True

		if failed:
			return 1
		print("cxx_new: new and delete in every form, a failing new that ends in std::terminate's handler and a program's own operator new behave as the standard says, with no exception runtime in the link, a program built with -fexceptions catches what it throws, and std::string and std::wstring link no exception runtime; each control fails where it must")
		return 0
	finally:
		if not keep:
			shutil.rmtree(base, ignore_errors=True)


if __name__ == "__main__":
	sys.exit(main())
