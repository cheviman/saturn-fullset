#!/usr/bin/env python3
"""
Name:         relink.py
Description:  A program is linked again when libjanus.a, one of libjanus's start files, or one of its
              LIBRARIES archives changes, and only then (#139); and when one of Janus's linker scripts or
              specs files changes (#188, #192), which compiles it again too when the compile reads that file,
              and the IP.BIN is made again when ip.specs or ip.x does. An incremental build must see those
              files as inputs, which they are not by default: gcc finds them through -B and -L folders, so
              CMake knows none of them, and the program keeps its old bytes while the archive it was linked
              against has changed. sdk/cmake/saturn.cmake ties the link to them with LINK_DEPENDS, the
              compile with OBJECT_DEPENDS, the IP.BIN with its command's DEPENDS.
Version:      0.4.2
Created:      21-11-2026
Modified:     03-12-2026
Author:       Sebastian Toyos

Why both directions: a test that only checks that a changed libjanus.a links the program again passes when
the fix also links for every other file (a whole-program relink would still show "linked again"). The
no-op and the unrelated-libtga steps are what make the check mean "incremental". Why the sdk is copied:
every file this test changes (libjanus's dbgio.c, libtga's tga.c) is a source of the sdk, and the repository
must not be modified to test it.

    py sdk/tests/relink.py <repository's build of the sdk> [--keep <folder>] [--control <name>]

The sdk, the toolchain and the other settings come from the reference's CMakeCache.txt, so the project is
configured as the reference was. The cmake to run is the one that configured the reference (its
CMAKE_COMMAND): the first cmake on PATH may be another one, such as an MSYS2 cmake that can't read Windows
paths. CMAKE in the environment overrides it. The generator must be Ninja, because the no-op step reads
ninja's own "no work to do." line to know nothing was rebuilt.

--control unlinked removes the LINK_DEPENDS lines from the sdk copy, so the test builds without the fix and
must FAIL at the libjanus step: the run would pass on a tree where something else was linking the programs.
--control startfiles leaves libjanus.a in LINK_DEPENDS but removes the start files (janus-crt0.o, init.o),
so the libjanus steps still pass and only the init.o step must FAIL.
--control libraries removes only the LIBRARIES archive's LINK_DEPENDS line, so the libjanus steps still pass
and the libtga step must FAIL.
--control scripts removes the linker scripts' LINK_DEPENDS line: the janus.x step must FAIL.
--control specs removes the specs' LINK_DEPENDS line: the scripts' steps pass, the janus-main.specs step must
FAIL.
--control compile removes the compile's OBJECT_DEPENDS line: janus.specs still links the programs again, and
its step must FAIL because main.c is not compiled again.
--control ip removes ip.specs and ip.x from the IP.BIN's DEPENDS: the ip.specs step must FAIL.
Each control's first FAIL line names its step; a control that fails elsewhere (an anchor not found) is not
a control.
"""

import os
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

import buildlog


# sdk/cmake/saturn.cmake: the two LINK_DEPENDS lines the fix adds, one for libjanus's stage files
# (janus-crt0.o, init.o, libjanus.a) and one per LIBRARIES archive. Removing both from the sdk copy
# builds the program as CMake saw it before the fix, so the libjanus step must then fail. Since #433 the archives
# are named from _built, the stage's folder of what the configuration builds: with one configuration (this test
# runs under Ninja alone) it is janus/lib, as before.
CONTROL_LINES = (
	"\tset_property(TARGET ${name} APPEND PROPERTY LINK_DEPENDS ${_stage_files})\n",
	"\t\tset_property(TARGET ${name} APPEND PROPERTY LINK_DEPENDS \"${_built}/lib${_lib}.a\")\n",
)

# sdk/cmake/saturn.cmake: the line that lists the stage files LINK_DEPENDS ties the link to, and what
# --control startfiles puts in its place: the start files (janus-crt0.o, init.o) left out and
# libjanus.a kept, so the libjanus steps still pass and the init.o step must FAIL.
CONTROL_START = (
	"\tforeach(_file IN ITEMS janus-crt0.o init.o libjanus.a)\n",
	"\tforeach(_file IN ITEMS libjanus.a)\n",
)

# Each control: the lines of the copy of saturn.cmake it changes (each found exactly once), and what goes in
# their place. scripts, specs, compile and ip take out the line that names those files to CMake (#188, #192).
CONTROLS = {
	"unlinked": ((CONTROL_LINES[0], ""), (CONTROL_LINES[1], "")),
	"libraries": ((CONTROL_LINES[1], ""),),
	"startfiles": (CONTROL_START,),
	"scripts": (("\tset_property(TARGET ${name} APPEND PROPERTY LINK_DEPENDS ${_stage_scripts})\n", ""),),
	"specs": (("\tset_property(TARGET ${name} APPEND PROPERTY LINK_DEPENDS ${_stage_specs})\n", ""),),
	"compile": (("\tset_property(SOURCE ${arg_SOURCES} APPEND PROPERTY OBJECT_DEPENDS ${_compile_specs})\n", ""),),
	"ip": (("\t\t\t${_ip_link_files}\n", ""),),
}

# The files gcc and ld find by name, which saturn.cmake names to CMake (#188, #192), relative to the sdk, and
# what reads them. Each step puts a comment at a file's top, so the file changes and what it says doesn't, and
# the build must redo what reads it and nothing else, with the same A.BIN. "link": both programs link again
# and nothing compiles. "compile": both programs' main.c compile again and both link again; libjanus doesn't
# (its flags are janus_flags.cmake's, not janus.specs'). "ip": both IP.BINs are made again and no program links.
# The scripts and specs under janus/ reach the stage when ninja runs cmake again (CMAKE_CONFIGURE_DEPENDS,
# libjanus.cmake); the two under cmake/ are read where they are. The order is the controls': scripts, specs,
# compile and ip each fail at their first file.
STAGE_STEPS = (
	("janus/libjanus/common/ldscripts/janus.x", "link"),
	("janus/libjanus/common/ldscripts/janus-c++.x", "link"),
	("janus/libjanus/common/ldscripts/janus-tls.x", "link"),
	("janus/libjanus/common/ldscripts/janus-tls-blocks.x", "link"),
	("janus/libjanus/common/ldscripts/janus-exit.x", "link"),
	("janus/libjanus/common/ldscripts/janus-eh.x", "link"),
	("janus/libjanus/common/ldscripts/janus-got.x", "link"),
	("janus/libjanus/common/specs/janus-main.specs", "link"),
	("janus/libjanus/common/specs/janus-main-c++.specs", "link"),
	("cmake/janus-stage.specs", "link"),
	("janus/libjanus/common/specs/janus.specs", "compile"),
	("cmake/janus-assert.specs", "compile"),
	("janus/libjanus/common/specs/ip.specs", "ip"),
	("janus/libjanus/common/ldscripts/ip.x", "ip"),
)

# The comment each kind of file gets: a linker script's, and a specs file's (gcc skips a line that starts
# with #, as the specs' own headers are).
STAGE_COMMENT = {
	".x": "/* relink.py: a comment, so the file changes and what it says doesn't. */\n",
	".specs": "# relink.py: a comment, so the file changes and what it says doesn't.\n",
}

# janus/libjanus/kernel/dbgio/dbgio.c: dbgio_puts' definition, the function hello's main.c calls. Inserting
# after its opening brace puts a real change inside the function the program uses, so the archive's bytes
# and hello's A.BIN both change, without touching hello's own main.c.
PUTS_ANCHOR = "dbgio_puts(const char *buffer)\n{\n"

# A single instruction: changes dbgio_puts' machine code (so libjanus.a and hello's A.BIN change) without
# changing the source's structure, so dbgio.c is the only file that has to be compiled again.
REAL_CHANGE = "\t__asm__ volatile (\"nop\");\n"

# The sdk's sources this test touches, relative to the sdk's own folder (CMAKE_HOME_DIRECTORY).
# janus/libjanus/kernel/dbgio/dbgio.c is compiled into libjanus.a; hello calls dbgio_puts, so a change to it
# is what a program linked against libjanus.a must follow. janus/libtga/tga.c is compiled into libtga.a;
# only tgauser links -ltga, so hello must not relink when it changes.
DBGIO_SOURCE = "janus/libjanus/kernel/dbgio/dbgio.c"
TGA_SOURCE = "janus/libtga/tga.c"

# janus/libjanus/build-files.mk lists init.c in SUPPORT_SRCS, so its object is staged as lib/init.o, which
# janus-main.specs names as a start file (`init%O`); it is not in libjanus.a.
INIT_SOURCE = "janus/libjanus/kernel/sys/init.c"

# init.c: __sys_init's definition, the function crt0 calls in every program.
INIT_ANCHOR = "__sys_init(void)\n{\n"

# The sdk's git submodules: the copy needs neither, and copying them would double the copy's cost for
# nothing. Only their top-level folders are left out; __pycache__ is left out anywhere.
SUBMODULES = ("libyaul", "toolchain")

# The two programs the game's CMakeLists.txt makes: hello links libjanus only, tgauser also links -ltga.
PROGRAMS = ("hello", "tgauser")


def read_cache(cache):
	"""The entries of a CMakeCache.txt as a dict, skipping comment lines."""
	entries = {}
	for line in cache.read_text(encoding="utf-8", errors="replace").splitlines():
		if line.startswith("#") or line.startswith("//"):
			continue
		if "=" not in line or ":" not in line.split("=", 1)[0]:
			continue
		name, value = line.split("=", 1)
		entries[name.split(":", 1)[0]] = value
	return entries


def run(cmd, cwd):
	"""Runs cmd in cwd and returns its output, or None after printing the failure."""
	r = subprocess.run(cmd, cwd=cwd, capture_output=True, text=True)
	if r.returncode:
		print(buildlog.command_failure(cmd, r))
		return None
	return r.stdout


def ignore_of(sdk):
	"""The copytree ignore for the sdk: __pycache__ anywhere, the submodules at the sdk's top level only."""
	def ignore(directory, names):
		ignored = [n for n in names if n == "__pycache__"]
		if Path(directory).resolve() == sdk.resolve():
			ignored += [n for n in names if n in SUBMODULES]
		return ignored
	return ignore


def main():
	args = sys.argv[1:]
	keep = None
	if "--keep" in args:
		i = args.index("--keep")
		if i + 1 >= len(args):
			print("--keep needs a folder")
			return 2
		keep = Path(args[i + 1]).resolve()
		del args[i:i + 2]
	control = None
	if "--control" in args:
		i = args.index("--control")
		if i + 1 >= len(args):
			print("--control needs a value")
			return 2
		control = args[i + 1]
		del args[i:i + 2]
	if control is not None and control not in CONTROLS:
		print(f"usage: {sys.argv[0]} <repository's build of the sdk> [--keep <folder>] [--control {'|'.join(CONTROLS)}]")
		return 2
	if len(args) != 1:
		print(f"usage: {sys.argv[0]} <repository's build of the sdk> [--keep <folder>] [--control {'|'.join(CONTROLS)}]")
		return 2

	build = Path(args[0]).resolve()
	cache = build / "CMakeCache.txt"
	if not cache.is_file():
		print(f"not found: {cache}")
		return 1
	entries = read_cache(cache)

	# The sdk folder comes from the build's own cache, never from this file's location.
	for name in ("CMAKE_HOME_DIRECTORY", "CMAKE_TOOLCHAIN_FILE", "CMAKE_GENERATOR"):
		if not entries.get(name):
			print(f"FAIL: {name} not in CMakeCache.txt")
			return 1
	# The no-op step reads ninja's own "no work to do." line; another generator's silence is not the same.
	if entries["CMAKE_GENERATOR"] != "Ninja":
		print(f"FAIL: CMAKE_GENERATOR is {entries['CMAKE_GENERATOR']}, not Ninja (the no-op check reads ninja's output)")
		return 1
	# Each disc's IP.BIN assembles the security and area code blobs the libyaul submodule holds; the copy
	# leaves the submodule out, so the blobs are read from the reference's own IP folder.
	if not entries.get("LIBYAUL_IP_DIR"):
		print("FAIL: LIBYAUL_IP_DIR not in CMakeCache.txt")
		return 1
	sdk = Path(entries["CMAKE_HOME_DIRECTORY"])
	hello_main = sdk / "samples" / "hello" / "main.c"
	if not hello_main.is_file():
		print(f"not found: {hello_main}")
		return 1

	cmake = os.environ.get("CMAKE") or entries.get("CMAKE_COMMAND") or "cmake"

	base = keep if keep else Path(tempfile.mkdtemp(prefix="janus-relink-"))
	base.mkdir(parents=True, exist_ok=True)
	sdk_copy = base / "sdk"
	game = base / "game"
	if sdk_copy.exists() or game.exists():
		print(f"{sdk_copy} or {game} already exists")
		return 1
	try:
		# The sdk copy is where every change goes: the repository's sources stay as they are.
		shutil.copytree(sdk, sdk_copy, ignore=ignore_of(sdk))

		if control is not None:
			saturn = sdk_copy / "cmake" / "saturn.cmake"
			with open(saturn, "r", encoding="utf-8", newline="") as f:
				text = f.read()
			for old, new in CONTROLS[control]:
				count = text.count(old)
				if count != 1:
					print(f"FAIL: control: anchor not found (found {count} times): {old!r}")
					return 1
				text = text.replace(old, new, 1)
			with open(saturn, "w", encoding="utf-8", newline="") as f:
				f.write(text)
			print(f"relink: control {control}: {len(CONTROLS[control])} line(s) of the copy of saturn.cmake changed")

		game.mkdir(parents=True)
		shutil.copyfile(sdk_copy / "samples" / "hello" / "main.c", game / "main.c")
		# tgauser links libtga through LIBRARIES; hello does not, so a change to libtga.a must relink only one.
		(game / "CMakeLists.txt").write_text(
			"cmake_minimum_required(VERSION 3.21)\n"
			"project(game LANGUAGES C CXX ASM)\n"
			f'add_subdirectory("{sdk_copy.as_posix()}" sdk)\n'
			"saturn_add_disc(hello\n"
			"\tSOURCES main.c\n"
			")\n"
			"saturn_add_disc(tgauser\n"
			"\tSOURCES main.c\n"
			"\tLIBRARIES tga\n"
			")\n",
			encoding="utf-8")

		# Configured as the reference was: its generator, toolchain and the settings it carries, so the
		# sdk copy is built the way the repository's sdk is.
		configure = [cmake, "-S", str(game), "-B", str(game / "build"),
			"-G", entries["CMAKE_GENERATOR"],
			"--toolchain", entries["CMAKE_TOOLCHAIN_FILE"],
			"-DSATURN_BUILD_SAMPLES=OFF",
			"-DSATURN_BUILD_TESTS=OFF"]
		for name in ("CMAKE_MAKE_PROGRAM", "CMAKE_BUILD_TYPE", "SATURN_HOST_TOOLS", "SATURN_TOOLCHAIN",
				"LIBJANUS_DEBUG_RELEASE", "LIBYAUL_IP_DIR"):
			if entries.get(name):
				configure.append(f"-D{name}={entries[name]}")
		if run(configure, base) is None:
			return 1
		print("relink: configured")

		def elf(p):
			return game / "build" / f"{p}.elf"

		def a_bin(p):
			return game / "build" / f"{p}.cd" / "A.BIN"

		def build():
			# The discs, so A.BIN is made; nothing else is a target of the test.
			return run([cmake, "--build", str(game / "build"), "--target", "hello_disc", "tgauser_disc"], base)

		def mtimes():
			return {p: elf(p).stat().st_mtime_ns for p in PROGRAMS}

		# First build. Record each A.BIN's bytes and each elf's mtime as the baseline every later
		# step compares against.
		if build() is None:
			return 1
		bin0 = {}
		for p in PROGRAMS:
			if not a_bin(p).is_file():
				print(f"FAIL: {a_bin(p)} was not built")
				return 1
			bin0[p] = a_bin(p).read_bytes()
		first = mtimes()
		print("relink: first build made both programs")

		# No-op. The fix must not link the programs for nothing.
		out = build()
		if out is None:
			return 1
		if "ninja: no work to do." not in out:
			print(f"FAIL: the no-op build did not say 'ninja: no work to do.':\n{out[-2000:]}")
			return 1
		for p in PROGRAMS:
			if elf(p).stat().st_mtime_ns != first[p]:
				print(f"FAIL: {p}.elf was relinked though nothing changed")
				return 1
		print("relink: no-op build links nothing")

		# Touch libjanus's dbgio.c. libjanus.a is rebuilt (same bytes, new mtime); LINK_DEPENDS ties
		# both programs' links to it, so both relink, and both A.BINs stay identical because nothing changed.
		dbgio = sdk_copy / DBGIO_SOURCE
		before = mtimes()
		os.utime(dbgio, None)
		if build() is None:
			return 1
		for p in PROGRAMS:
			if elf(p).stat().st_mtime_ns == before[p]:
				print(f"FAIL: {p}.elf was not linked again after libjanus.a changed")
				return 1
			if a_bin(p).read_bytes() != bin0[p]:
				print(f"FAIL: {p}'s A.BIN changed though no source did")
				return 1
		print("relink: touching libjanus.a's dbgio.c links both programs again, with the same A.BIN")

		# Touch libtga's tga.c. Only tgauser links -ltga, so hello must keep its mtime; a whole-
		# program relink (the failure mode this check rules out) would move both.
		tga = sdk_copy / TGA_SOURCE
		before = mtimes()
		os.utime(tga, None)
		if build() is None:
			return 1
		if elf("tgauser").stat().st_mtime_ns == before["tgauser"]:
			print("FAIL: tgauser.elf was not linked again after libtga.a changed")
			return 1
		if elf("hello").stat().st_mtime_ns != before["hello"]:
			print("FAIL: hello.elf was linked again though libtga.a is not its library")
			return 1
		for p in PROGRAMS:
			if a_bin(p).read_bytes() != bin0[p]:
				print(f"FAIL: {p}'s A.BIN changed though no source did")
				return 1
		print("relink: touching libtga.a's tga.c links only tgauser again")

		# A real change in dbgio_puts. Only dbgio.c is compiled again (hello's main.c and libjanus's
		# cons.c must keep their object files), libjanus.a is rebuilt, and hello relinks to new bytes.
		with open(dbgio, "r", encoding="utf-8", newline="") as f:
			text = f.read()
		count = text.count(PUTS_ANCHOR)
		if count != 1:
			print(f"FAIL: PUTS_ANCHOR found {count} times in {dbgio}, not once")
			return 1
		text = text.replace(PUTS_ANCHOR, PUTS_ANCHOR + REAL_CHANGE, 1)
		with open(dbgio, "w", encoding="utf-8", newline="") as f:
			f.write(text)

		# The objects: exactly one each, or the check on "compiled again" means nothing.
		main_objs = list((game / "build" / "CMakeFiles" / "hello.dir").glob("**/main.c.o*"))
		if len(main_objs) != 1:
			print(f"FAIL: expected one main.c object under hello.dir, found {len(main_objs)}")
			return 1
		cons_objs = list((game / "build" / "sdk" / "CMakeFiles" / "janus.dir").glob("**/cons.c.o*"))
		if len(cons_objs) != 1:
			print(f"FAIL: expected one cons.c object under janus.dir, found {len(cons_objs)}")
			return 1
		main_obj_mtime = main_objs[0].stat().st_mtime_ns
		cons_obj_mtime = cons_objs[0].stat().st_mtime_ns

		before = mtimes()
		if build() is None:
			return 1
		if elf("hello").stat().st_mtime_ns == before["hello"]:
			print("FAIL: hello.elf was not linked again after dbgio_puts changed")
			return 1
		if a_bin("hello").read_bytes() == bin0["hello"]:
			print("FAIL: hello's A.BIN did not follow the change to dbgio_puts")
			return 1
		if main_objs[0].stat().st_mtime_ns != main_obj_mtime:
			print(f"FAIL: {main_objs[0]} was compiled again: not an incremental build")
			return 1
		if cons_objs[0].stat().st_mtime_ns != cons_obj_mtime:
			print(f"FAIL: {cons_objs[0]} was compiled again: not an incremental build")
			return 1
		print("relink: a change to dbgio_puts relinks hello without recompiling its main.c or libjanus's cons.c")

		# A real change in __sys_init, whose object is staged as lib/init.o, one of libjanus's start files.
		# LINK_DEPENDS ties both programs' links to it, so both relink, and both A.BINs follow the change.
		bin_before = {p: a_bin(p).read_bytes() for p in PROGRAMS}
		before = mtimes()
		init = sdk_copy / INIT_SOURCE
		with open(init, "r", encoding="utf-8", newline="") as f:
			text = f.read()
		count = text.count(INIT_ANCHOR)
		if count != 1:
			print(f"FAIL: INIT_ANCHOR found {count} times in {init}, not once")
			return 1
		text = text.replace(INIT_ANCHOR, INIT_ANCHOR + REAL_CHANGE, 1)
		with open(init, "w", encoding="utf-8", newline="") as f:
			f.write(text)

		if build() is None:
			return 1
		for p in PROGRAMS:
			if elf(p).stat().st_mtime_ns == before[p]:
				print(f"FAIL: {p}.elf was not linked again after init.o changed")
				return 1
			if a_bin(p).read_bytes() == bin_before[p]:
				print(f"FAIL: {p}'s A.BIN did not follow the change to init.o")
				return 1
		print("relink: a change to __sys_init (init.o, a start file) links both programs again")

		# Janus's linker scripts and specs files (#188, #192): each file changed by a comment, and the build
		# must redo what reads it (STAGE_STEPS) and nothing else. libjanus's cons.c and libjanus.a stand for
		# what no step reads; the IP.BIN follows its program's .bin, so it is looked at only in the ip steps.
		main_objs = {}
		for p in PROGRAMS:
			found = list((game / "build" / "CMakeFiles" / f"{p}.dir").glob("**/main.c.o*"))
			if len(found) != 1:
				print(f"FAIL: expected one main.c object under {p}.dir, found {len(found)}")
				return 1
			main_objs[p] = found[0]
		libjanus = game / "build" / "janus" / "lib" / "libjanus.a"
		if not libjanus.is_file():
			print(f"FAIL: no {libjanus}")
			return 1

		def ip_bin(p):
			return game / "build" / f"{p}.ip" / "IP.BIN"

		def stamps():
			s = {("elf", p): elf(p).stat().st_mtime_ns for p in PROGRAMS}
			s.update({("main", p): main_objs[p].stat().st_mtime_ns for p in PROGRAMS})
			s.update({("ip", p): ip_bin(p).stat().st_mtime_ns for p in PROGRAMS})
			s[("cons", None)] = cons_objs[0].stat().st_mtime_ns
			s[("libjanus", None)] = libjanus.stat().st_mtime_ns
			return s

		for relative, reads in STAGE_STEPS:
			path = sdk_copy / relative
			name = path.name
			bin_before = {p: a_bin(p).read_bytes() for p in PROGRAMS}
			ip_bytes = {p: ip_bin(p).read_bytes() for p in PROGRAMS}
			before = stamps()
			with open(path, "r", encoding="utf-8", newline="") as f:
				text = f.read()
			with open(path, "w", encoding="utf-8", newline="") as f:
				f.write(STAGE_COMMENT[path.suffix] + text)
			if build() is None:
				return 1
			after = stamps()
			for p in PROGRAMS:
				linked = after[("elf", p)] != before[("elf", p)]
				compiled = after[("main", p)] != before[("main", p)]
				if reads != "ip" and not linked:
					print(f"FAIL: {p}.elf was not linked again after {name} changed")
					return 1
				if reads == "ip" and linked:
					print(f"FAIL: {p}.elf was linked again though only its IP.BIN reads {name}")
					return 1
				if reads == "compile" and not compiled:
					print(f"FAIL: {p}'s main.c was not compiled again after {name} changed")
					return 1
				if reads != "compile" and compiled:
					print(f"FAIL: {p}'s main.c was compiled again though its compile doesn't read {name}")
					return 1
				if reads == "ip":
					if after[("ip", p)] == before[("ip", p)]:
						print(f"FAIL: {p}'s IP.BIN was not made again after {name} changed")
						return 1
					if ip_bin(p).read_bytes() != ip_bytes[p]:
						print(f"FAIL: {p}'s IP.BIN changed though {name} says what it said")
						return 1
				if a_bin(p).read_bytes() != bin_before[p]:
					print(f"FAIL: {p}'s A.BIN changed though {name} says what it said")
					return 1
			if after[("cons", None)] != before[("cons", None)]:
				print(f"FAIL: libjanus's cons.c was compiled again after {name} changed, which libjanus doesn't read")
				return 1
			if after[("libjanus", None)] != before[("libjanus", None)]:
				print(f"FAIL: libjanus.a was made again after {name} changed, which libjanus doesn't read")
				return 1
			done = {
				"link": "links both programs again and compiles nothing",
				"compile": "compiles both programs' main.c and links them again, libjanus untouched",
				"ip": "makes both IP.BINs again, the same bytes, and links no program",
			}[reads]
			print(f"relink: a comment in {name} {done}, with the same A.BIN")

		if keep:
			print(f"the project: {game}")
		return 0
	finally:
		if not keep:
			shutil.rmtree(base, ignore_errors=True)


if __name__ == "__main__":
	sys.exit(main())
