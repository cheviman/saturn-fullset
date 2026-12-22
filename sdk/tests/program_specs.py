#!/usr/bin/env python3
"""
Name:         program_specs.py
Description:  saturn_add_program builds a program to its .elf, .map and .bin alone, with no IP.BIN and
              no disc (#90); a program's own SPECS and LINKER_SCRIPT are what it links with, and with
              LINKER_SCRIPT alone Janus's specs link with that script. The reference is the linker
              scripts: each map must put the sections where its script says.
Version:      0.5.0
Created:      21-11-2026
Modified:     21-12-2026 (0.5.0: libyaul-gdbstub's janus branch, which builds and links, #321)
Author:       Sebastian Toyos

Why the maps and not a golden binary: the scripts say where the sections go, and a golden binary would
pin the toolchain's version instead. The fixture beside this file, program_specs/, holds own.c,
own.specs, main.c, and "ld dir"/own.x with own-marker.x. Three programs, one thing each: own takes SPECS
and LINKER_SCRIPT, so its compile line carries own.specs and not Janus's, and its link uses own.x, which
INCLUDEs own-marker.x (ld finds an included file only in the folders searched before own.x's -T, so own's
.marker says the script's folder was put there; "ld dir" has a space in its name, which the build has to
keep as one argument). moved takes LINKER_SCRIPT alone, so Janus's specs link with moved.x (janus.x with
one ORIGIN moved) and their Release flags then show in its compile line; its link also needs the four
stack symbols an IP.BIN would define (each stack's top and end, #235), which a program with no disc has no
IP.BIN to give it. ctl, a disc
built with saturn_add_disc, is the control: its .text at janus.x's ORIGIN is the answer known before the
two under test, so a map read wrongly fails on ctl instead of passing on own and moved.

lwsec takes LOW_WORK_RAM_SECTIONS (#534), which links it with its own copy of the installed janus.x, its patterns
written in: lwram.c's function, named by a .text pattern, must be in low work RAM's loaded part and its zeroed array,
named by a .bss pattern, in .lwram.bss (#532), as nm reads them, with LWRAM.BIN beside its .bin the size of the loaded
part. lwctl, the same program without the patterns, is its control: nm must find both in high work RAM.

moved.x, janus.x's text, INCLUDEs Janus's thread-local fragments (ldscripts/janus-tls.x and
janus-tls-blocks.x) as a program's own script does (#188): both CPUs' blocks must lie in its .bss. notls, in
a project of its own, is that check's control: janus.x's text without the two INCLUDEs must fail to link, ld
naming the symbols they give.

With --gdbstub, a checkout of libyaul-gdbstub's janus branch (github.com/cheviman/libyaul-gdbstub, #91's stub; not in
this repository) is built too, with its own CMakeLists.txt, to gdbstub.bin alone (#321). Its .header must be at its
script's ORIGIN, the binary must start with the script's first LONG (the stub's version), and the binary with its .bss
must fit in the script's LENGTH. It has no stack of its own, and links with none of the four stack symbols: nothing of
libjanus that reads them is in it, since it has its own __assert_func. --gdbstub-control is the control: the stub
without that function (its assert.c out of its sources) must fail, ld naming the four.

    py sdk/tests/program_specs.py <installed Janus> [--gdbstub <libyaul-gdbstub> [--gdbstub-control]]
        [--keep <folder>]

CMAKE in the environment picks the cmake to run (default: the one on PATH). SATURN_HOST_TOOLS in the
environment, when set, is passed to the configure as -DSATURN_HOST_TOOLS.
"""

import json
import os
import re
import shlex
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

import buildlog

# The map line that names an output section: the name at column 0, then its address and size in hex.
SECTION_LINE = re.compile(r"^(\.[\w.]+)\s+0x([0-9a-fA-F]+)\s+0x([0-9a-fA-F]+)")
# The fixture, beside this file.
FIXTURE = Path(__file__).resolve().parent / "program_specs"
# The architecture prefix of an installed Janus's tools.
ARCH_SH_PREFIX = "sh2eb-elf"
# gdbstub.x's MEMORY origin and length, its .header's first LONG: read from the script, the reference.
SCRIPT_ORIGIN = re.compile(r"ORIGIN\s*=\s*(0x[0-9A-Fa-f]+)")
SCRIPT_LENGTH = re.compile(r"LENGTH\s*=\s*(0x[0-9A-Fa-f]+)")
SCRIPT_LONG = re.compile(r"LONG\s*\(\s*(0x[0-9A-Fa-f]+)\s*\)")

# janus.x's ORIGIN (the toolchain's ldscripts/janus.x), where a default program's .text starts.
JANUS_ORIGIN = 0x06004000
# moved.x's ORIGIN: janus.x's, moved by this test, so .text there can only come from moved.x.
MOVED_ORIGIN = 0x06008000
# own.x's ORIGIN, in the fixture's "ld dir", which is not Janus's.
OWN_TEXT = 0x06010000
# own-marker.x's address, which own.x INCLUDEs; its distance from OWN_TEXT is own.bin's size.
OWN_MARKER = 0x06018000
# own.c's PROGRAM_SPECS_MARKER, the last bytes of own.bin.
MARKER = 0x5A7A0090
# One uint32_t, what own.c's .marker holds, so the marker is own.bin's last MARKER_SIZE bytes.
MARKER_SIZE = 4
# The two stacks janus's IP.BIN defines (___master_stack and ___slave_stack, each one's top, and since #194
# ___master_stack_end and ___slave_stack_end, its lowest address, which the stack guard in cpu_ubc.c watches):
# moved links Janus's crt0, which a disc's IP.BIN would give them to, and a program has no disc, so the test
# passes them itself (#235). The values are saturn_add_disc's defaults (saturn.cmake's SATURN_*_STACK_SIZE).
MASTER_STACK = 0x06004000
SLAVE_STACK = 0x06001E00
MASTER_STACK_SIZE = 0x2200
SLAVE_STACK_SIZE = 0x1000


def stack_defsyms(master, slave, master_size, slave_size):
	"""The four --defsym of a program with no IP.BIN: each stack's top, and its end, the top less its size (#235)."""
	return (f"-Wl,--defsym=___master_stack={master:#010x} -Wl,--defsym=___slave_stack={slave:#010x} "
		f"-Wl,--defsym=___master_stack_end={master - master_size:#010x} "
		f"-Wl,--defsym=___slave_stack_end={slave - slave_size:#010x}")


STACK_DEFSYMS = stack_defsyms(MASTER_STACK, SLAVE_STACK, MASTER_STACK_SIZE, SLAVE_STACK_SIZE)

# What libjanus's assert brings into a link: __assert_func reports to the screen, so it brings VDP2, and that
# cpu_dual.c, whose slave start and stack guard read the four (#321). libyaul-gdbstub runs on the stack of the program
# that loads it and defines none, so its own __assert_func (assert.c) is what lets it link, and fit.
GDBSTUB_STACK_SYMBOLS = ("___master_stack", "___slave_stack", "___master_stack_end", "___slave_stack_end")
# The stub's own __assert_func, as its CMakeLists.txt names it: what the control takes out.
GDBSTUB_ASSERT = " assert.c"


# The fixture's own.specs, which saturn_add_program passes as -specs=<...>/own.specs.
OWN_SPECS = "own.specs"
# Janus's specs and one of libjanus's Release flags (janus_flags.cmake's LIBJANUS_FLAGS_RELEASE): a
# program with Janus's specs gets them, one with its own specs doesn't.
JANUS_SPECS = "-specs=janus.specs"
JANUS_FLAG = "-fomit-frame-pointer"

# #534: lwram.c's function and zeroed array, the patterns that name them (#532: the .bss one goes to .lwram.bss), and
# low work RAM, 1 MB at 00200000H, and high work RAM's start (SCU User's Manual, third version, figure 1.3, p. 4).
LWRAM_FUNCTION = "_program_specs_lwram_sum"
LWRAM_BUFFER = "_program_specs_lwram_buffer"
LWRAM_PATTERNS = (".text.*program_specs_lwram*", ".bss.*program_specs_lwram*")
LWRAM_START = 0x00200000
LWRAM_END = 0x00200000 + 0x00100000
HWRAM_START = 0x06000000


def nm_symbols(nm, elf):
	"""{name: (address, size or None)} of the .elf's symbols (nm -S), and an LTO pass's name.lto_priv.0 as name."""
	r = subprocess.run([nm, "-S", str(elf)], capture_output=True, text=True)
	symbols = {}
	for line in r.stdout.splitlines():
		f = line.split()
		if len(f) in (3, 4):
			name = f[-1].split(".lto_priv.")[0]
			symbols.setdefault(name, (int(f[0], 16), int(f[1], 16) if len(f) == 4 else None))
	return symbols


# The project: own with its own specs and script, moved with Janus's specs and a moved script, ctl the
# disc control. moved links Janus's crt0, whose stacks the IP.BIN's defsyms give on a disc; a program
# with no disc gives them itself, as saturn.cmake says, so the test passes them to the link.
CMAKELISTS = f"""\
cmake_minimum_required(VERSION 3.21)
project(program_specs LANGUAGES C CXX ASM)
find_package(Janus REQUIRED)
saturn_add_program(own SOURCES own.c SPECS own.specs LINKER_SCRIPT "ld dir/own.x")
saturn_add_program(moved SOURCES main.c LINKER_SCRIPT moved.x)
target_link_options(moved PRIVATE {STACK_DEFSYMS})
saturn_add_disc(ctl SOURCES main.c)
saturn_add_program(lwsec SOURCES lwram.c LOW_WORK_RAM_SECTIONS {' '.join(LWRAM_PATTERNS)})
target_link_options(lwsec PRIVATE {STACK_DEFSYMS})
saturn_add_program(lwctl SOURCES lwram.c)
target_link_options(lwctl PRIVATE {STACK_DEFSYMS})
"""

# #188: the lines of janus.x that give a script the thread-local template and each CPU's block. notls.x is
# janus.x without them, linked in a project of its own because its link must fail.
TLS_INCLUDES = ("INCLUDE ldscripts/janus-tls.x", "INCLUDE ldscripts/janus-tls-blocks.x")
NOTLS_CMAKELISTS = f"""\
cmake_minimum_required(VERSION 3.21)
project(program_specs_notls LANGUAGES C CXX ASM)
find_package(Janus REQUIRED)
saturn_add_program(notls SOURCES main.c LINKER_SCRIPT notls.x)
target_link_options(notls PRIVATE {STACK_DEFSYMS})
"""
# What ld must name when they are missing: the CPUs' blocks (init.c's and cpu_dual.c's), set by
# janus-tls-blocks.x, and where the template is, set by janus-tls.x, which picolibc's _init_tls reads (measured
# 26-11-2026: it names these and ___tdata_size, ___tbss_offset, ___tbss_size and ___sh32_tls_tcb_offset).
NOTLS_UNDEFINED = ("___master_tls", "___slave_tls", "___tdata_source")
# janus.x's .bss follows the template at an explicit address (#220), which a script without janus-tls.x has no
# .tdata for: ld stops at the script ("non constant or forward reference address expression for section .bss",
# measured 27-11-2026) before it names a symbol. notls.x puts its .bss at the next 16 bytes instead, as a script
# of its own with no template would.
NOTLS_BSS = ("ALIGN (ADDR (.tdata) + SIZEOF (.tdata), 16)", "ALIGN (16)")
# A symbol the map gives with its value: `                0x0600f5c0                ___master_tls = .`.
MAP_SYMBOL = re.compile(r"^\s+0x([0-9a-fA-F]+)\s+(\w+) = ")


def read_map(path):
	"""An ld map's output sections: name -> (address, size), keeping the first occurrence of a name."""
	sections = {}
	for line in path.read_text(encoding="utf-8", errors="replace").splitlines():
		match = SECTION_LINE.match(line)
		if match and match.group(1) not in sections:
			sections[match.group(1)] = (int(match.group(2), 16), int(match.group(3), 16))
	return sections


def build_gdbstub(checkout, control, toolchain, work, cmake, host_tools):
	"""libyaul-gdbstub to its gdbstub.bin, and its map and binary against gdbstub.x. 0 when it holds. The control
	links it without its own __assert_func, and holds when ld names all four stack symbols."""
	src = checkout
	if control:
		src = work / "gdbstub-control"
		shutil.copytree(checkout, src, ignore=shutil.ignore_patterns(".git", "build"))
		project = src / "CMakeLists.txt"
		text = project.read_text(encoding="utf-8")
		if text.count(GDBSTUB_ASSERT) != 1:
			print(f"FAIL: {checkout / 'CMakeLists.txt'} doesn't name{GDBSTUB_ASSERT} once: no control to make")
			return 1
		project.write_text(text.replace(GDBSTUB_ASSERT, ""), encoding="utf-8")
	out = work / ("gdbstub-control-build" if control else "gdbstub-build")
	configure = [cmake, "-S", str(src), "-B", str(out), "-G", "Ninja", "--toolchain", str(toolchain)]
	if host_tools:
		configure.append(f"-DSATURN_HOST_TOOLS={host_tools}")
	r = subprocess.run(configure, capture_output=True, text=True)
	if r.returncode:
		print(buildlog.command_failure(configure, r))
		return 1
	build = [cmake, "--build", str(out)]
	r = subprocess.run(build, capture_output=True, text=True)
	if control:
		log = r.stdout + r.stderr
		named = [s for s in GDBSTUB_STACK_SYMBOLS if f"undefined reference to `{s}'" in log]
		if r.returncode and len(named) == len(GDBSTUB_STACK_SYMBOLS):
			print(f"ok: control, the stub on libjanus's assert: ld names {', '.join(named)}")
			return 0
		print(f"FAIL: control, the stub on libjanus's assert: {'ld names ' if r.returncode else 'it linked'}"
			f"{', '.join(named) if r.returncode else ''}, not all of {', '.join(GDBSTUB_STACK_SYMBOLS)}")
		print(buildlog.command_failure(build, r))
		return 1
	if r.returncode:
		print(buildlog.command_failure(build, r))
		return 1
	for name in ("gdbstub.iso", "gdbstub.cue", "gdbstub.ip"):
		if (out / name).exists():
			print(f"FAIL: {name} was built; saturn_add_program stops at the binary")
			return 1
	script = (src / "gdbstub.x").read_text(encoding="utf-8")
	values = [rx.search(script) for rx in (SCRIPT_ORIGIN, SCRIPT_LENGTH, SCRIPT_LONG)]
	if not all(values):
		print("FAIL: gdbstub.x has no ORIGIN, LENGTH or LONG to check against")
		return 1
	origin, length, version = (int(m.group(1), 16) for m in values)
	sections = read_map(out / "gdbstub.map")
	header = sections.get(".header")
	if header is None or header[0] != origin:
		print(f"FAIL: gdbstub's .header is at {header and hex(header[0])}, gdbstub.x's ORIGIN {origin:#010x}")
		return 1
	print(f"ok: gdbstub's .header at {origin:#010x}")
	binary = (out / "gdbstub.bin").read_bytes()
	bss = sections.get(".bss")
	if bss is None:
		print("FAIL: gdbstub.map has no .bss, where the stub's packet buffer is")
		return 1
	used = max(len(binary), bss[0] + bss[1] - origin)
	if binary[:4] != version.to_bytes(4, "big") or used > length:
		print(f"FAIL: gdbstub.bin starts {binary[:4].hex()} and takes {used} bytes with its .bss; gdbstub.x's first "
			f"LONG is {version:#010x} and its LENGTH {length:#x}")
		return 1
	print(f"ok: gdbstub.bin starts {version:#010x} and is {len(binary)} bytes, {used} with its .bss, within {length:#x}")
	return 0


def entry_arguments(entry):
	"""One compile_commands.json entry's arguments: its list, or its command line split."""
	if "arguments" in entry:
		return [str(argument) for argument in entry["arguments"]]
	return shlex.split(entry["command"])


def entry_line(entry):
	"""One compile_commands.json entry's command line, as the one string the checks look in."""
	if "command" in entry:
		return entry["command"]
	return " ".join(str(argument) for argument in entry["arguments"])


def entry_output(entry):
	"""Where one entry's object goes: its output key, or the argument after -o."""
	if "output" in entry:
		return entry["output"]
	arguments = entry_arguments(entry)
	for i, argument in enumerate(arguments):
		if argument == "-o" and i + 1 < len(arguments):
			return arguments[i + 1]
	return ""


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
	gdbstub = None
	if "--gdbstub" in args:
		i = args.index("--gdbstub")
		if i + 1 >= len(args):
			print("--gdbstub needs a folder")
			return 2
		gdbstub = Path(args[i + 1]).resolve()
		del args[i:i + 2]
	gdbstub_control = "--gdbstub-control" in args
	if gdbstub_control:
		args.remove("--gdbstub-control")
	if len(args) != 1 or (gdbstub_control and not gdbstub):
		print(f"usage: {sys.argv[0]} <installed Janus> [--gdbstub <libyaul-gdbstub> [--gdbstub-control]] "
			"[--keep <folder>]")
		return 2

	prefix = Path(args[0]).resolve()
	toolchain = prefix / "share" / "janus" / "cmake" / "sh2eb-elf.cmake"
	janus_x = prefix / "sh2eb-elf" / "lib" / "ldscripts" / "janus.x"
	cmake = os.environ.get("CMAKE", "cmake")
	host_tools = os.environ.get("SATURN_HOST_TOOLS")
	for path in (toolchain, janus_x):
		if not path.is_file():
			print(f"not found: {path}")
			return 1
	fixture = FIXTURE
	if not (fixture / "own.c").is_file():
		print(f"not found: {fixture}")
		return 1
	if gdbstub and not (gdbstub / "CMakeLists.txt").is_file():
		print(f"not found: {gdbstub / 'CMakeLists.txt'} (libyaul-gdbstub's janus branch has it)")
		return 1

	work = keep if keep else Path(tempfile.mkdtemp(prefix="janus-program-specs-"))
	work.mkdir(parents=True, exist_ok=True)
	src = work / "src"
	if src.exists():
		print(f"{src} already exists")
		return 1
	out = work / "build"
	try:
		shutil.copytree(fixture, src)

		# moved.x: janus.x's text with its program's start moved, so .text at MOVED_ORIGIN can only come from it.
		# Since #501 the start is a symbol MEMORY's ORIGIN names, and ram's LENGTH follows it to high work RAM's end.
		janus_text = janus_x.read_text(encoding="utf-8", errors="replace")
		origin = f"___janus_program_start = {JANUS_ORIGIN:#010x};"
		found = janus_text.count(origin)
		if found != 1:
			print(f"FAIL: {janus_x} has {found} occurrences of {origin!r}, expected 1")
			return 1
		(src / "moved.x").write_text(
			janus_text.replace(origin, f"___janus_program_start = {MOVED_ORIGIN:#010x};"), encoding="utf-8")
		(src / "CMakeLists.txt").write_text(CMAKELISTS, encoding="utf-8")

		configure = [cmake, "-S", str(src), "-B", str(out), "-G", "Ninja",
			"--toolchain", str(toolchain), "-DCMAKE_EXPORT_COMPILE_COMMANDS=ON"]
		if host_tools:
			configure.append(f"-DSATURN_HOST_TOOLS={host_tools}")
		for cmd in (configure, [cmake, "--build", str(out)]):
			r = subprocess.run(cmd, capture_output=True, text=True)
			if r.returncode:
				print(buildlog.command_failure(cmd, r))
				return 1

		# a. saturn_add_program stops at the binary: no IP.BIN and no disc, while the disc control has both.
		for name in ("own.elf", "own.map", "own.bin", "moved.elf", "moved.map", "moved.bin",
				"ctl.iso", "ctl.cue", "lwsec.elf", "lwsec.bin", "lwctl.elf", "lwctl.bin"):
			if not (out / name).is_file():
				print(f"FAIL: {name} was not built in {out}")
				return 1
		for name in ("own.iso", "own.cue", "own.ip", "moved.iso", "moved.cue", "moved.ip"):
			if (out / name).exists():
				print(f"FAIL: {name} was built; saturn_add_program stops at the binary")
				return 1
		print("ok: own and moved have .elf, .map and .bin and ctl has .iso and .cue, "
			"while no program has .iso, .cue or .ip")

		# b. The maps: ctl, the control, at janus.x's ORIGIN, then the two under test where their scripts say.
		maps = {}
		for label in ("ctl", "own", "moved"):
			path = out / f"{label}.map"
			if not path.is_file():
				print(f"FAIL: {path} was not built")
				return 1
			maps[label] = read_map(path)
		for label, section, expected in (("ctl", ".text", JANUS_ORIGIN), ("own", ".text", OWN_TEXT),
				("own", ".marker", OWN_MARKER), ("moved", ".text", MOVED_ORIGIN)):
			found = maps[label].get(section)
			if found is None:
				print(f"FAIL: {label}.map has no output section {section}")
				return 1
			address, _ = found
			if address != expected:
				print(f"FAIL: {label}'s {section} is at {address:#010x}, expected {expected:#010x}")
				return 1
			print(f"ok: {label}'s {section} at {address:#010x}")

		# c. own.bin is the image from own.x's .text to the end of own-marker.x's .marker, marker last.
		own_bin = (out / "own.bin").read_bytes()
		size = OWN_MARKER + MARKER_SIZE - OWN_TEXT
		if len(own_bin) != size:
			print(f"FAIL: own.bin is {len(own_bin)} bytes, expected {size} "
				f"({OWN_MARKER:#010x} + {MARKER_SIZE} - {OWN_TEXT:#010x})")
			return 1
		print(f"ok: own.bin is {size} bytes")
		marker = MARKER.to_bytes(MARKER_SIZE, "big")
		if own_bin[-MARKER_SIZE:] != marker:
			print(f"FAIL: own.bin ends {own_bin[-MARKER_SIZE:].hex()}, expected {marker.hex()}")
			return 1
		print(f"ok: own.bin ends {marker.hex()}")

		# d. The compile lines: own.c with its own specs, ctl's main.c with Janus's and their Release flags.
		compile_commands_path = out / "compile_commands.json"
		if not compile_commands_path.is_file():
			print(f"FAIL: {compile_commands_path} was not written")
			return 1
		compile_commands = json.loads(compile_commands_path.read_text(encoding="utf-8"))
		own_entries = [entry for entry in compile_commands if entry.get("file", "").endswith("own.c")]
		if len(own_entries) != 1:
			print(f"FAIL: compile_commands.json has {len(own_entries)} entries for own.c, expected 1")
			return 1
		own_line = entry_line(own_entries[0])
		if OWN_SPECS not in own_line:
			print(f"FAIL: own.c's compile line has no {OWN_SPECS}: {own_line}")
			return 1
		for flag in (JANUS_SPECS, JANUS_FLAG):
			if flag in own_line:
				print(f"FAIL: own.c's compile line has {flag}: {own_line}")
				return 1
		print(f"ok: own.c compiles with {OWN_SPECS} and without {JANUS_SPECS} or {JANUS_FLAG}")
		ctl_entries = [entry for entry in compile_commands
			if entry.get("file", "").endswith("main.c") and "ctl.dir" in entry_output(entry)]
		if len(ctl_entries) != 1:
			print(f"FAIL: compile_commands.json has {len(ctl_entries)} entries for main.c under "
				"ctl.dir, expected 1")
			return 1
		ctl_line = entry_line(ctl_entries[0])
		for flag in (JANUS_SPECS, JANUS_FLAG):
			if flag not in ctl_line:
				print(f"FAIL: ctl's main.c compile line has no {flag}: {ctl_line}")
				return 1
		print(f"ok: ctl's main.c compiles with {JANUS_SPECS} and {JANUS_FLAG}")

		# e. #188: a program's own script takes the thread-local layout by INCLUDE. moved.x, janus.x's text in
		# the program's folder, INCLUDEs janus-tls.x and janus-tls-blocks.x from the stage: both CPUs' blocks
		# must lie in its .bss. The control, notls.x without the two INCLUDEs, must not link, and ld must name
		# the symbols the fragments give.
		symbols = {}
		for line in (out / "moved.map").read_text(encoding="utf-8", errors="replace").splitlines():
			match = MAP_SYMBOL.match(line)
			if match:
				symbols.setdefault(match.group(2), int(match.group(1), 16))
		bss_address, bss_size = maps["moved"].get(".bss", (None, 0))
		# Each block is ___tls_size bytes from its symbol: 0 when nothing in the program is thread-local, as
		# in main.c, and the blocks then sit at .bss's end.
		tls_size = symbols.get("___tls_size")
		for name in ("___master_tls", "___slave_tls"):
			address = symbols.get(name)
			if (address is None or bss_address is None or tls_size is None
					or not bss_address <= address <= address + tls_size <= bss_address + bss_size):
				print(f"FAIL: moved's {name} is {address if address is None else hex(address)}, "
					f"___tls_size {tls_size}, not in its .bss "
					f"({bss_address if bss_address is None else hex(bss_address)}, {bss_size:#x} bytes)")
				return 1
		print(f"ok: moved's ___master_tls and ___slave_tls ({tls_size} bytes each) in its .bss, from the "
			"fragments its script INCLUDEs")
		notls_text = janus_text
		for include in TLS_INCLUDES:
			found = notls_text.count(include)
			if found != 1:
				print(f"FAIL: {janus_x} has {found} occurrences of {include!r}, expected 1")
				return 1
			notls_text = notls_text.replace(include, "")
		if notls_text.count(NOTLS_BSS[0]) != 1:
			print(f"FAIL: {janus_x} has {notls_text.count(NOTLS_BSS[0])} '{NOTLS_BSS[0]}', not one")
			return 1
		notls_text = notls_text.replace(*NOTLS_BSS)
		notls_src = work / "notls-src"
		notls_out = work / "notls-build"
		notls_src.mkdir()
		shutil.copy(fixture / "main.c", notls_src / "main.c")
		(notls_src / "notls.x").write_text(notls_text, encoding="utf-8")
		(notls_src / "CMakeLists.txt").write_text(NOTLS_CMAKELISTS, encoding="utf-8")
		notls_configure = [cmake, "-S", str(notls_src), "-B", str(notls_out), "-G", "Ninja", "--toolchain", str(toolchain)]
		if host_tools:
			notls_configure.append(f"-DSATURN_HOST_TOOLS={host_tools}")
		r = subprocess.run(notls_configure, capture_output=True, text=True)
		if r.returncode:
			print(buildlog.command_failure(notls_configure, r))
			return 1
		notls_build = [cmake, "--build", str(notls_out)]
		r = subprocess.run(notls_build, capture_output=True, text=True)
		if r.returncode == 0:
			print("FAIL: notls linked: a script without janus-tls.x and janus-tls-blocks.x should not")
			return 1
		log = r.stdout + r.stderr
		missing = [name for name in NOTLS_UNDEFINED if f"undefined reference to `{name}'" not in log]
		if missing:
			print(f"FAIL: notls's link failed without naming {', '.join(missing)}:")
			print(buildlog.command_failure(notls_build, r))
			return 1
		print(f"ok: notls, without the two INCLUDEs, doesn't link: ld names {', '.join(NOTLS_UNDEFINED)}")

		# f. #534: LOW_WORK_RAM_SECTIONS from the installed Janus. lwsec's function in low work RAM's loaded part,
		# below ___lwram_image_end, and its zeroed array in .lwram.bss; LWRAM.BIN the loaded part's size. lwctl,
		# without the patterns, has both in high work RAM and no LWRAM.BIN.
		nm = shutil.which(f"{ARCH_SH_PREFIX}-nm", path=str(prefix / "bin"))
		if nm is None:
			print(f"FAIL: no {ARCH_SH_PREFIX}-nm in {prefix / 'bin'}")
			return 1
		lwsec = nm_symbols(nm, out / "lwsec.elf")
		lwctl = nm_symbols(nm, out / "lwctl.elf")
		for label, symbols in (("lwsec", lwsec), ("lwctl", lwctl)):
			for name in (LWRAM_FUNCTION, LWRAM_BUFFER, "___lwram_image_end", "___lwram_bss_start", "___lwram_bss_end"):
				if name not in symbols:
					print(f"FAIL: no {name} in {label}.elf (nm)")
					return 1
		function = lwsec[LWRAM_FUNCTION][0]
		buffer, buffer_size = lwsec[LWRAM_BUFFER]
		image_end = lwsec["___lwram_image_end"][0]
		bss_start = lwsec["___lwram_bss_start"][0]
		bss_end = lwsec["___lwram_bss_end"][0]
		if not LWRAM_START <= function < image_end:
			print(f"FAIL: lwsec's {LWRAM_FUNCTION} at {function:#010x}, not in low work RAM's loaded part "
				f"[{LWRAM_START:#010x}, {image_end:#010x})")
			return 1
		if not image_end <= bss_start <= buffer < buffer + buffer_size <= bss_end <= LWRAM_END:
			print(f"FAIL: lwsec's {LWRAM_BUFFER} at {buffer:#010x} +{buffer_size}, not in .lwram.bss "
				f"[{bss_start:#010x}, {bss_end:#010x})")
			return 1
		lwram_bin = out / "lwsec.lwram" / "LWRAM.BIN"
		size = lwram_bin.stat().st_size if lwram_bin.is_file() else None
		if size != image_end - LWRAM_START:
			print(f"FAIL: {lwram_bin} is {size} bytes, the loaded part {image_end - LWRAM_START}")
			return 1
		print(f"ok: lwsec's {LWRAM_FUNCTION} at {function:#010x} in low work RAM's loaded part and {LWRAM_BUFFER} at "
			f"{buffer:#010x} in .lwram.bss, LWRAM.BIN {size} bytes")
		for name in (LWRAM_FUNCTION, LWRAM_BUFFER):
			if lwctl[name][0] < HWRAM_START:
				print(f"FAIL: lwctl's {name} at {lwctl[name][0]:#010x}, below high work RAM's start {HWRAM_START:#010x}")
				return 1
		if lwctl["___lwram_image_end"][0] != LWRAM_START or (out / "lwctl.lwram").exists():
			print(f"FAIL: lwctl has low work RAM sections (___lwram_image_end {lwctl['___lwram_image_end'][0]:#010x}) "
				"or a LWRAM.BIN")
			return 1
		print(f"ok: lwctl, without the patterns, has {LWRAM_FUNCTION} at {lwctl[LWRAM_FUNCTION][0]:#010x} and "
			f"{LWRAM_BUFFER} at {lwctl[LWRAM_BUFFER][0]:#010x}, in high work RAM")

		if gdbstub and build_gdbstub(gdbstub, False, toolchain, work, cmake, host_tools):
			return 1
		if gdbstub_control and build_gdbstub(gdbstub, True, toolchain, work, cmake, host_tools):
			return 1

		print("program_specs: ok")
		return 0
	finally:
		if not keep:
			shutil.rmtree(work, ignore_errors=True)


if __name__ == "__main__":
	sys.exit(main())
