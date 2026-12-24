#!/usr/bin/env python3
"""
Name:         examples.py
Description:  A compile test: takes libyaul-examples, rebrands them to Janus, writes a CMakeLists.txt
              for each from its Makefile, and builds each one against an installed Janus, one at a time,
              reporting a table.
Version:      0.8.0
Created:      20-11-2026
Modified:     24-12-2026 (0.8.0: --examples, and a folder that isn't a checkout says so, #88),
              24-12-2026 (0.7.0: libmic3d's work area without z_values, #955; scsp-adpcm known at plain develop, #558),
              16-12-2026 (0.6.1: smpc_smc_wait(0) becomes smpc_smc_wait(), #792)
              03-12-2026
Author:       Sebastian Toyos

The examples are 47 Saturn programs written for libyaul; Janus is libyaul renamed in this repository
(#88). They are built against an installed Janus, as upstream builds them against an installed libyaul
(`$(YAUL_INSTALL_ROOT)/share/build.pre.mk`); `new_project.py` builds against an installed Janus the same way.
Each Makefile maps onto one saturn_add_disc as #88's spike, yex.py, mapped it.
SH_SPECS becomes its SPECS, and the linker script its specs name (`-T ./<file>`) its
LINKER_SCRIPT (#90), and BUILTIN_ASSETS its BUILTIN_ASSETS (#89). An example's own make rules are not
run, except what its link needs: overlay's overlays.x (OWN_RULES).

Where Janus's API differs from libyaul's by decision, the rebrand step changes the examples' sources, specs
and linker scripts as a program ported to Janus would be changed (JANUS_API), and the table names the
difference in its Janus API column:
    #97                 smpc_peripheral_intback_issue() dropped: Janus sends the SMPC's INTBACK itself
                        from VBLANK-IN's handler, so a program only calls smpc_peripheral_process()
    #171                render_start() dropped: it was empty, render_end() resets the frame, and Janus
                        keeps no empty libyaul functions (#113)
    #48                 <malloc.h> included where memalign is called: Janus's C library is picolibc's,
                        which declares memalign there, not in <stdlib.h> as libyaul's did
    #188                a program's own specs and linker script (netlink-template, overlay): the specs
                        link picolibc with libjanus between GCC's start files, as janus-main.specs does,
                        and the script INCLUDEs Janus's thread-local fragments (ldscripts/janus-tls.x
                        before .bss, janus-tls-blocks.x in it), as sdk/README.md says
    #189                gamemath's stdout: its own, a picolibc FILE whose put writes Mednafen's debug
                        port, in place of libyaul's stdout's write function, which picolibc's FILE lacks
    #191                a program's own specs and linker script name Janus's start file janus-crt0, not
                        crt0, which is picolibc's in the toolchain's sh2eb-elf/lib
    #438                a read of a digital pad's held becomes the edge libyaul's held was (pressed now,
                        not before): libyaul computed held as diff & pressed, Janus's held is a level
                        since #36 (pressed now and before), so a menu that moves once a press moved
                        every frame the button stayed down
    #792                smpc_smc_wait(0) becomes smpc_smc_wait(): Janus's only waits for SF to clear, and
                        the take of SF libyaul's argument asked for is no longer in the public API
    #955                vdp1-mic3d's work area loses z_values, its variable and its place in the initializer:
                        nothing in libmic3d wrote or read them

#438's lines are listed after the table, each example's file and upstream line, and so is any read of held
the entries don't match (`held` after `.` or `->`): such a read builds and keeps Janus's level, so the check
fails until an entry adapts it.

What the table says of each example:
    built               it built, down to its disc image
    fails: #NN          it fails, and KNOWN names the issue that explains it
    FAILED: <error>     it fails for a reason no issue explains yet: the check fails
    builds now: #NN     KNOWN expects it to fail and it built: the check fails until KNOWN is updated
    disabled upstream   its Makefile stops make on its first line, so libyaul doesn't build it either

    py sdk/tests/examples.py <installed Janus> <work folder> --examples <libyaul-examples> [--only <name>[,<name>...]]
        [--configure-only]

libyaul-examples isn't in this repository, and isn't a submodule either while it has no LICENSE file (asked upstream,
yaul-org/libyaul-examples#16): --examples takes a checkout, which this never writes, as srl_link.py's --srl does. A
folder that isn't one is refused: with no example to build, the table would have no failure in it. The folder may also be
given between the other two, as before 0.8.0.

<work folder> gets src/ (the rebranded examples and their CMakeLists), out/ (the build), logs/ (one log
per step) and examples.md (the table and the lists). CMAKE in the environment picks the cmake to run (default: the one
on PATH).
"""

import argparse
import os
import re
import subprocess
import sys
from pathlib import Path

# The linker script a specs file's link spec names: `-T ./yaul-netlink.x` in libyaul-examples' specs.
SPECS_SCRIPT = re.compile(r"-T\s+(?:\./)?(\S+)")
ASSIGN = re.compile(r"^([A-Z_0-9]+)\s*(:=|\+=|\?=|=)\s*(.*)$")
LIBS = {"TGA": "tga", "BCL": "bcl", "MIC3D": "mic3d", "MENU": "menu", "FIBER": "fiber"}
IP_KEYS = ["IP_VERSION", "IP_RELEASE_DATE", "IP_AREAS", "IP_PERIPHERALS", "IP_TITLE",
	"IP_MASTER_STACK_ADDR", "IP_SLAVE_STACK_ADDR", "IP_1ST_READ_ADDR", "IP_1ST_READ_SIZE"]
SRC_EXT = (".c", ".cxx", ".cpp", ".cc", ".C", ".sx", ".S", ".s")
HDR_EXT = (".h", ".hpp", ".hxx")
# A program's own specs and linker scripts, which the port changes too (#188).
LINK_EXT = (".specs", ".x")

# libyaul programs call these functions and Janus does not have them by decision, not by omission; the
# rebrand step adapts the sources the way a program ported to Janus would be changed, and only a line
# that is exactly the call is removed, so any other form of the call still fails to compile and gets seen.
# Each entry is (issue, pattern over the file's bytes, what replaces it, what was changed). #48's adds a line
# instead: <malloc.h> before the <stdlib.h> of a file that calls memalign after it (fibers). #188's change a
# program's own specs and linker scripts, and #189's replaces a whole function, each matched exactly as
# upstream has it, so another form fails to build and gets seen.
JANUS_API = [
	("#97", re.compile(rb"^[ \t]*smpc_peripheral_intback_issue\(\);[ \t]*\r?\n", re.M), b"",
		"smpc_peripheral_intback_issue() dropped: Janus sends the INTBACK itself in VBLANK-IN"),
	("#171", re.compile(rb"^[ \t]*render_start\(\);[ \t]*\r?\n", re.M), b"",
		"render_start() dropped: libmic3d has none since #113, render_end() resets the frame"),
	# #792: only the call with 0 (wait, take nothing) is the same call; any other argument still fails to compile.
	("#792", re.compile(rb"\bsmpc_smc_wait\(0\);"), b"smpc_smc_wait();",
		"smpc_smc_wait() takes no argument: Janus's only waits, SF's take is not in the public API"),
	# #955: the two places vdp1-mic3d names them, each exact, so a program that uses its z_values fails to compile.
	("#955", re.compile(rb"^static workarea_mic3d_z_values_t _pool_z_values;[ \t]*\r?\n", re.M), b"",
		"the work area's z_values dropped: libmic3d neither wrote nor read them"),
	("#955", re.compile(rb"(&_pool_depth_values,[ \t]*)&_pool_z_values,[ \t]*"), rb"\1",
		"the work area's z_values dropped from its initializer"),
	("#48", re.compile(rb"^(#include <stdlib\.h>[ \t]*(\r?\n))(?=[\s\S]*\bmemalign\b)", re.M), rb"#include <malloc.h>\2\1",
		"<malloc.h> included for memalign: picolibc declares it there, libyaul's <stdlib.h> did"),
	# #188: a program's own specs and linker script, as sdk/README.md says a port gives them. The specs link
	# picolibc with libjanus and GCC's start files around init (janus-main.specs' lib, startfile and endfile);
	# netlink-template's startfile names crt0 and init, overlay's names none (its script INPUTs them).
	("#188", re.compile(rb"^\*lib:\r?\n-ljanus -lgcc\r?\n", re.M),
		b"*lib:\n--start-group -ljanus -lc -lm -lgcc --end-group\n",
		"own specs link picolibc with libjanus, as janus-main.specs does"),
	("#188", re.compile(rb"^\*startfile:\r?\ncrt0%O%s init%O%s\r?\n", re.M),
		b"*startfile:\ncrt0%O%s crti%O%s crtbegin%O%s init%O%s\n",
		"own specs start with GCC's crti and crtbegin, as janus-main.specs does: init calls _init"),
	# #191: Janus's start file is janus-crt0.o, since crt0.o in the toolchain's sh2eb-elf/lib is picolibc's.
	# netlink-template's specs name it in the startfile #188's entry above wrote; overlay's scripts INPUT it
	# and place its sections first, by name, so the program starts with it.
	("#191", re.compile(rb"^\*startfile:\r?\ncrt0%O%s ", re.M), b"*startfile:\njanus-crt0%O%s ",
		"own specs start with Janus's janus-crt0, as janus-main.specs does: crt0 is picolibc's"),
	("#191", re.compile(rb"^INPUT \(crt0\.o\)(\r?\n)", re.M), rb"INPUT (janus-crt0.o)\1",
		"own script INPUTs Janus's janus-crt0.o: crt0.o is picolibc's"),
	("#191", re.compile(rb"^      crt0\.o\(", re.M), b"      janus-crt0.o(",
		"own script places Janus's janus-crt0.o first: crt0.o is picolibc's"),
	("#188", re.compile(rb"^\*startfile:\r?\n\r?\n(?=\r?\n\*endfile:\r?\n)", re.M),
		b"*startfile:\ncrti%O%s crtbegin%O%s\n",
		"own specs start with GCC's crti and crtbegin, as janus-main.specs does: init calls _init"),
	("#188", re.compile(rb"^\*endfile:\r?\n\r?\n", re.M), b"*endfile:\ncrtend%O%s crtn%O%s\n",
		"own specs end with GCC's crtend and crtn, as janus-main.specs does"),
	# The scripts INCLUDE Janus's thread-local fragments: the template before .bss, each CPU's block in it.
	# netlink-template's .bss follows the location counter; overlay's sections have explicit addresses and
	# load elsewhere than they run, so its template is given the load address after .shared's and its .bss
	# moves after the template, and .shared takes the GOT crti's _init asks for (janus.x has it in .data),
	# which ld otherwise placed as an orphan at the region's start, under .bss.
	# .bss at an explicit address after the template: with none ld can place it on .tdata (#220).
	("#188", re.compile(rb"^  \.bss :(\r?\n  \{\r?\n)", re.M),
		rb"  INCLUDE ldscripts/janus-tls.x\n\n  .bss ALIGN (ADDR (.tdata) + SIZEOF (.tdata), 16) :\1",
		"own script INCLUDEs janus-tls.x before .bss, and .bss follows the template"),
	("#188", re.compile(rb"^(     \*\(COMMON\)\r?\n)", re.M), rb"\1\n     INCLUDE ldscripts/janus-tls-blocks.x\n",
		"own script INCLUDEs janus-tls-blocks.x in .bss"),
	("#188", re.compile(rb"^   \.bss __shared_end : AT \(LOADADDR \(\.shared\) \+ SIZEOF \(\.shared\)\)\r?\n", re.M),
		b"   ___janus_tdata_load = LOADADDR (.shared) + SIZEOF (.shared);\n   INCLUDE ldscripts/janus-tls.x\n\n"
		b"   .bss ADDR (.tdata) + SIZEOF (.tdata) : AT (LOADADDR (.tdata) + SIZEOF (.tdata))\n",
		"own script INCLUDEs janus-tls.x before .bss, loaded after .shared, and .bss follows it"),
	("#188", re.compile(rb"^(      \*\(\.bss \.bss\.\* \.gnu\.linkonce\.b\.\* \.sbss \.sbss\.\* \.gnu\.linkonce\.sb\.\* "
		rb"\.scommon COMMON\)\r?\n)", re.M), rb"\1\n      INCLUDE ldscripts/janus-tls-blocks.x\n",
		"own script INCLUDEs janus-tls-blocks.x in .bss"),
	("#188", re.compile(rb"^(      libgcc\.a\(\.data \.data\.\* \.gnu\.linkonce\.d\.\* \.sdata \.sdata\.\* "
		rb"\.gnu\.linkonce\.s\.\*\)\r?\n)", re.M), rb"\1      *(.got.plt .got)\n",
		"own script places crti's GOT with its data, as janus.x does"),
	# #189: gamemath sends printf to Mednafen's debug port through libyaul's stdout's write function; picolibc's
	# FILE writes a character at a time (put), and a program gives its own stdout, as Janus's weak one allows
	# (libc/stdio/stdio.c) and as libjanus's mednafen-debug dbgio device writes the port. The function is
	# replaced whole, matched exactly, so any other form of it still fails to compile and gets seen.
	("#189", re.compile(rb"^static size_t _file_write\(FILE\*, const uint8_t\* s, size_t l\) \{\r?\n"
		rb"  for \(uint32_t i = 0; i < l; i\+\+\) \{\r?\n"
		rb"    MEMORY_WRITE\(8, CS0\(0x00100001\), s\[i\]\);\r?\n"
		rb"  \}\r?\n\r?\n"
		rb"  return l;\r?\n"
		rb"\}\r?\n", re.M),
		b"static int _file_put(char ch, FILE*) {\n"
		b"  MEMORY_WRITE(8, CS0(0x00100001), ch);\n"
		b"\n"
		b"  return (unsigned char)ch;\n"
		b"}\n"
		b"\n"
		b"static FILE _file = FDEV_SETUP_STREAM(_file_put, NULL, NULL, _FDEV_SETUP_WRITE);\n"
		b"\n"
		b"extern \"C\" FILE* const stdout = &_file;\n",
		"its own stdout, a picolibc FILE whose put writes Mednafen's debug port"),
	("#189", re.compile(rb"^[ \t]*__stdout_FILE\.write = _file_write;[ \t]*\r?\n", re.M), b"",
		"libyaul's stdout's write function no longer set: picolibc's FILE has none"),
	# #438: libyaul's held was diff & pressed, the press's first frame; Janus's is pressed & previous.pressed
	# (#36), so a program that reads held to act once a press reads Janus's edge, the SDK's own idiom
	# (samples/files/main.c): pressed now and not in the previous read. Only a digital pad's held, read
	# through a variable's field (every upstream read is), is matched; LEFT_HELD lists any other.
	("#438", re.compile(rb"\b([A-Za-z_]\w*)\.held\.button\.([a-z_]+)\b"),
		rb"(\1.pressed.button.\2 && !\1.previous.pressed.button.\2)",
		"a button's held read as the edge libyaul's was: pressed now and not in the previous read"),
	("#438", re.compile(rb"\b([A-Za-z_]\w*)\.held\.raw\b"),
		rb"(\1.pressed.raw & ~\1.previous.pressed.raw)",
		"the buttons' held read as the edge libyaul's was: pressed now and not in the previous read"),
]

# The entries whose every match is listed by file and upstream line after the table (#438 asks for it).
LISTED = ("#438",)
# A read of held that no entry adapted: it builds, with Janus's level where the program meant libyaul's edge.
LEFT_HELD = re.compile(rb"(?:\.|->)held\b")

# Each entry is a failure whose cause is understood and has its own issue: name -> (issue, a piece of text
# its log has). Empty from #98 (a C++ program links with gcc, 21-11-2026) to #48's picolibc (24-11-2026), and
# again since 26-11-2026, when the port gave the programs with their own specs and scripts picolibc and the
# thread-local blocks (#188) and gamemath its own stdout (#189).
KNOWN = {
	# libyaul's own examples pass HWRAM(x), an integer, where adpcm_load_file and memcpy take a pointer: GCC 14 refuses it on
	# libyaul's headers too. The fix is offered upstream (yaul-org/libyaul-examples#15); once it is merged this reads
	# "builds now", and the entry goes.
	"scsp-adpcm": ("#558", "[-Wint-conversion]"),
}

# A Makefile that stops make on its first line, outside any ifeq: upstream turned the example off
# (fileserver and scu-timers, whose APIs libyaul no longer has), and libyaul's own build stops there too.
# Every example also has an $(error) indented inside the ifeq that checks the install root: not this one.
DISABLED = re.compile(r"^\$\(error\s+([^)]*)\)", re.M)


def overlay_ldscript(text):
	"""overlay's tools/generate-ldscript.awk in Python, since the build runs no shell: the overlays.x the
	awk prints from overlays.lst, character for character (checked against the awk's own output in WSL,
	21-11-2026). A line the awk rejects raises ValueError with the awk's message."""
	entry_re = re.compile(r"^\s*.*\s*,\s*[_a-zA-Z][_a-zA-Z0-9]{0,30}\s*$")
	comment_re = re.compile(r"\s*#.*$")
	entries = []
	# The awk's L counts every record, the blank and comment ones it skips included.
	for lineno, raw in enumerate(text.split("\n"), 1):
		line = raw.lstrip()
		if line == "" or line.startswith("#"):
			continue
		line = comment_re.sub("", line)
		if not entry_re.match(line):
			raise ValueError(f'generate-ldscript: Syntax error: L{lineno}: "{line}"')
		fields = line.split(",")
		entries.append((fields[0].strip(), fields[1].strip() if len(fields) > 1 else ""))
	lines = []
	for dir_, sym in entries:
		lines += ["",
			f"   .{sym}.uncached (0x20000000 | __{sym}_end) : AT (__{sym}_load_end)",
			"   {",
			"      . = ALIGN (4);",
			f'      "{dir_}"(.uncached .uncached.*)',
			"      . = ALIGN (4);",
			"   }",
			f"   __{sym}_uncached_start = LOADADDR (.{sym}.uncached);",
			f"   __{sym}_uncached_end = LOADADDR (.{sym}.uncached) + SIZEOF (.{sym}.uncached);",
			f"   __{sym}_uncached_size = SIZEOF (.{sym}.uncached);"]
	lines += ["", "   __overlay_load_offset = __lma_end;"]
	for dir_, sym in entries:
		lines += ["",
			f"   .{sym} ___overlay_start : AT (__overlay_load_offset)",
			"   {",
			"      . = ALIGN (4);",
			"",
			f'      KEEP ("*{dir_}*"(.text.{sym}))',
			f'      "*{dir_}*"(.text .text.* .gnu.linkonce.t.*)',
			f'      "*{dir_}*"(.rdata .rodata .rodata.* .gnu.linkonce.r.*)',
			f'      "*{dir_}*"(.data .data.* .gnu.linkonce.d.* .sdata .sdata.* .gnu.linkonce.s.*)',
			f'      "*{dir_}*"(.bss .bss.* .gnu.linkonce.b.* .sbss .sbss.* .gnu.linkonce.sb.* .scommon COMMON)',
			"",
			f"      *(.{sym}.uncached)",
			"",
			"      . = ALIGN (4);",
			"   }",
			f"   __{sym}_start = ADDR (.{sym});",
			f"   __{sym}_end = ADDR (.{sym}) + SIZEOF (.{sym});",
			f"   __{sym}_size = SIZEOF (.{sym}) + __{sym}_uncached_size;",
			f"   __{sym}_load_end = LOADADDR (.{sym}) + SIZEOF (.{sym});",
			f"   __overlay_load_offset += __{sym}_size;"]
	lines += ["", "   __overlay_load_size = __overlay_load_offset - __lma_end;"]
	return "\n".join(lines) + "\n"


# libyaul's make names an object after its source's full path with each / turned into @ (build.pre.mk's
# macro-convert-build-path: build/@home@...@overlay1@foo.o), and overlay's scripts pick objects by that
# name ("*@overlay1@*.o"). CMake names it <target>.dir/overlay1/foo.c.obj (or .c.o): each @ becomes ?,
# which matches the folder separator, and .o takes what follows it.
MAKE_OBJECT = re.compile(r'(\*@[^"\s,]*?)\.o\b')


def cmake_object_patterns(text):
	return MAKE_OBJECT.sub(lambda m: m.group(1).replace("@", "?") + ".o*", text)


def overlay_rules(d):
	"""overlay's make rule for $(SH_BUILD_PATH)/overlays.x, which overlay_fixed.x INCLUDEs as
	./build/overlays.x: written to build/ in the example's folder, where ld finds it through the folder
	LINKER_SCRIPT puts in its search. Its other rules (the overlays' OVL1-3.BIN and an A.BIN without them)
	make the disc's files, not the link, and are not run."""
	for f in ("overlays.lst", "overlay_fixed.x", "overlay_variable.x"):
		path = os.path.join(d, f)
		with open(path, encoding="utf-8") as h:
			text = h.read()
		with open(path, "w", encoding="utf-8", newline="\n") as h:
			h.write(cmake_object_patterns(text))
	with open(os.path.join(d, "overlays.lst"), encoding="utf-8") as h:
		lst = h.read()
	os.makedirs(os.path.join(d, "build"), exist_ok=True)
	with open(os.path.join(d, "build", "overlays.x"), "w", encoding="utf-8", newline="\n") as h:
		h.write(overlay_ldscript(lst))
	return "overlays.x written from overlays.lst; OVL1-3.BIN and the A.BIN without overlays not made"


# An example's own make rules that its link needs, by name: each takes the example's folder and returns a note.
OWN_RULES = {"overlay": overlay_rules}


def logical_lines(text):
	buf = ""
	for raw in text.splitlines():
		line = raw.rstrip()
		if line.endswith("\\"):
			buf += line[:-1] + " "
			continue
		yield buf + line
		buf = ""
	if buf:
		yield buf


def parse(path):
	vars_ = {}
	rules = 0
	with open(path, encoding="utf-8") as f:
		text = f.read()
	for line in logical_lines(text):
		if line.startswith("\t") or not line.strip() or line.lstrip().startswith("#"):
			continue
		m = ASSIGN.match(line)
		if m:
			name, op, value = m.groups()
			value = value.split("#")[0].strip() if name != "IP_TITLE" else value.strip()
			if op == "+=" and name in vars_:
				vars_[name] = (vars_[name] + " " + value).strip()
			else:
				vars_[name] = value
		elif re.match(r"^[^=\s][^=]*:", line) and not line.startswith(("ifeq", "include", "endif", "else")):
			rules += 1
	return vars_, rules


def cmake_quote(s):
	return '"' + s.replace("\\", "\\\\").replace('"', '\\"') + '"'


def line_of(data, offset):
	return data.count(b"\n", 0, offset) + 1


# Rewrites each example under src in place for the API Janus changed (JANUS_API); returns example -> the
# sorted issues applied in it, for the table's Janus API column, the lines LISTED's entries matched (issue,
# file under src, line in the upstream file, the entry's description) and the reads of held left (file, line
# after adapting, the line's text). Files are read and written as bytes, so no line ending and no byte but
# the lines an entry matches changes. LISTED's lines are counted in the file as upstream has it: no entry
# before #438's adds or removes a line holding a read of held.
def adapt_janus_api(src):
	src = Path(src)
	applied = {}
	listed = []
	left = []
	for example in sorted(p for p in src.iterdir() if p.is_dir()):
		issues = set()
		for path in sorted(example.rglob("*")):
			if not path.is_file() or not path.name.endswith(SRC_EXT + HDR_EXT + LINK_EXT):
				continue
			data = path.read_bytes()
			name = path.relative_to(src).as_posix()
			adapted = data
			for issue, pattern, replacement, description in JANUS_API:
				if issue in LISTED:
					listed += [(issue, name, line_of(data, m.start()), description) for m in pattern.finditer(data)]
				adapted, count = pattern.subn(replacement, adapted)
				if count:
					issues.add(issue)
			if adapted != data:
				path.write_bytes(adapted)
			for m in LEFT_HELD.finditer(adapted):
				line = line_of(adapted, m.start())
				text = adapted.split(b"\n")[line - 1].decode("utf-8", errors="replace").strip()
				left.append((name, line, text))
		if issues:
			applied[example.name] = sorted(issues)
	return applied, sorted(set(listed), key=lambda e: (e[1], e[2], e[0])), left


def convert(root, name):
	d = os.path.join(root, name)
	v, rules = parse(os.path.join(d, "Makefile"))
	notes = []
	srcs = [s for s in v.get("SH_SRCS", "").split() if s]
	odd = [s for s in srcs if not s.endswith(SRC_EXT)]
	if odd:
		notes.append("sources of no known kind: " + " ".join(odd))
	libs = []
	opts = []
	incs = []
	for flags in (v.get("SH_CFLAGS", ""), v.get("SH_LDFLAGS", ""), v.get("SH_CXXFLAGS", "")):
		for tok in flags.split():
			m = re.match(r"^\$\((\w+)_(CFLAGS|LDFLAGS)\)$", tok)
			if m:
				lib = LIBS.get(m.group(1))
				if lib is None:
					notes.append("unknown flag variable " + tok)
				elif lib not in libs:
					libs.append(lib)
				continue
			if tok.startswith("-I"):
				p = tok[2:].replace("$(THIS_ROOT)", ".")
				incs.append("${CMAKE_CURRENT_SOURCE_DIR}/" + p if p != "." else "${CMAKE_CURRENT_SOURCE_DIR}")
				continue
			if tok.startswith("$("):
				notes.append("unknown flag " + tok)
				continue
			if tok not in opts and tok != "-std=c++17":
				opts.append(tok)
	# A Makefile names each asset as <file>;<symbol>, saturn_add_disc as <file> <symbol> (#89).
	assets = [a.replace(";", " ") for a in v.get("BUILTIN_ASSETS", "").split() if a]
	# SH_SPECS names its files from the example's folder ($(THIS_ROOT)), and so does SPECS (#90).
	specs = [s.replace("$(THIS_ROOT)/", "") for s in v.get("SH_SPECS", "").split() if s]
	script = None
	for spec in specs:
		path = os.path.join(d, spec)
		if os.path.isfile(path):
			with open(path, encoding="utf-8") as f:
				m = SPECS_SCRIPT.search(f.read())
			if m and os.path.isfile(os.path.join(d, m.group(1))):
				script = m.group(1)
	if specs and not script:
		notes.append("SH_SPECS " + " ".join(specs) + ": no linker script of its own found in them")
	if name in OWN_RULES:
		notes.append(OWN_RULES[name](d))
	if rules:
		notes.append("%d make rules of its own (asset generation)" % rules)
	files = []
	cd = os.path.join(d, "cd")
	if os.path.isdir(cd):
		files = ["cd/" + f for f in sorted(os.listdir(cd)) if os.path.isfile(os.path.join(cd, f))]

	out = ["# Written by examples.py from %s/Makefile" % name, "saturn_add_disc(%s" % name,
		"\tSOURCES " + " ".join(srcs)]
	if files:
		out.append("\tFILES " + " ".join(files))
	if libs:
		out.append("\tLIBRARIES " + " ".join(libs))
	if assets:
		out.append("\tBUILTIN_ASSETS " + " ".join(assets))
	if specs:
		out.append("\tSPECS " + " ".join(specs))
	if script:
		out.append("\tLINKER_SCRIPT " + script)
	for k in IP_KEYS:
		if k in v and v[k]:
			out.append("\t%s %s" % (k, cmake_quote(v[k])))
	out.append(")")
	if incs:
		out.append("target_include_directories(%s PRIVATE %s)" % (name, " ".join(incs)))
	if opts:
		out.append("target_compile_options(%s PRIVATE %s)" % (name, " ".join(opts)))
	with open(os.path.join(d, "CMakeLists.txt"), "w", encoding="utf-8", newline="\n") as f:
		f.write("\n".join(out) + "\n")
	return {"name": name, "program": v.get("SH_PROGRAM"), "notes": notes, "libs": libs}


def first_error_line(text):
	lines = [l for l in text.splitlines() if l.strip()]
	for l in lines:
		# collect2's "ld returned 1 exit status" comes after the line that says what ld missed.
		if "ld returned" in l:
			continue
		if "error:" in l or "undefined reference" in l or "cannot find" in l:
			return l.strip()[:160]
	return lines[-1].strip() if lines else ""


def example_names(root):
	"""The examples of a checkout, or of its rebranded copy: its folders with a Makefile, but _template."""
	if not root.is_dir():
		return []
	return sorted(n for n in os.listdir(root) if not n.startswith(("_", ".")) and (root / n / "Makefile").is_file())


def main():
	parser = argparse.ArgumentParser(description="libyaul-examples built against an installed Janus (#88).")
	parser.add_argument("paths", nargs="+", metavar="PATH", help="the toolchain folder Janus was installed into, and the work folder")
	parser.add_argument("--examples", type=Path, metavar="DIR", help="a libyaul-examples checkout")
	parser.add_argument("--only", metavar="NAME[,NAME...]", help="build only these examples")
	parser.add_argument("--configure-only", action="store_true", help="write the CMakeLists and configure, and build nothing")
	args = parser.parse_args()
	paths = args.paths
	if args.examples is None and len(paths) == 3:
		args.examples = Path(paths.pop(1))
	if args.examples is None:
		parser.error("--examples is needed: a libyaul-examples checkout, which isn't in this repository (#88)")
	if len(paths) != 2:
		parser.error("two folders are needed: the installed Janus and the work folder")
	only = [n for n in args.only.split(",") if n] if args.only else None
	configure_only = args.configure_only

	prefix = Path(paths[0]).resolve()
	examples = args.examples.resolve()
	work = Path(paths[1]).resolve()
	cmake = os.environ.get("CMAKE", "cmake")
	rebrand = Path(__file__).resolve().parents[1] / "rebrand.py"
	toolchain = prefix / "share" / "janus" / "cmake" / "sh2eb-elf.cmake"
	if not toolchain.is_file():
		print(f"not found: {toolchain}")
		return 1
	found = example_names(examples)
	if not found:
		print(f"{examples} isn't a libyaul-examples checkout: no folder in it has a Makefile (#88)")
		return 1
	missing = [n for n in only or [] if n not in found]
	if missing:
		print(f"not in {examples}: {' '.join(missing)}")
		return 1

	src = work / "src"
	out = work / "out"
	logs = work / "logs"
	logs.mkdir(parents=True, exist_ok=True)

	# 1. Rebrand
	r = subprocess.run([sys.executable, "-I", str(rebrand), str(examples), str(src), "--force"],
		capture_output=True, text=True)
	(logs / "rebrand.log").write_text(r.stdout + r.stderr, encoding="utf-8")
	if r.returncode:
		print("FAIL: rebrand.py\n" + (r.stdout + r.stderr)[-4000:])
		return 1
	api, listed, left = adapt_janus_api(src)

	# 2. Parse and classify
	names = example_names(src)
	ready = []
	disabled = {}
	for n in names:
		m = DISABLED.search((src / n / "Makefile").read_text(encoding="utf-8"))
		if m:
			disabled[n] = m.group(1).strip()
			continue
		ready.append(n)
		res = convert(str(src), n)
		if res["notes"]:
			print(f"{n}: " + "; ".join(res["notes"]))

	# 3. Top CMakeLists.txt
	top = ["cmake_minimum_required(VERSION 3.21)",
		"project(janus_examples LANGUAGES C CXX ASM)",
		"find_package(Janus 0.1 REQUIRED)"]
	top += ["add_subdirectory(%s)" % n for n in ready]
	(src / "CMakeLists.txt").write_text("\n".join(top) + "\n", encoding="utf-8", newline="\n")

	# 4. Configure
	cmd = [cmake, "-S", str(src), "-B", str(out), "-G", "Ninja", "--toolchain", str(toolchain)]
	r = subprocess.run(cmd, capture_output=True, text=True)
	(logs / "configure.log").write_text(r.stdout + r.stderr, encoding="utf-8")
	if r.returncode:
		print("FAIL: configure\n" + "\n".join((r.stdout + r.stderr).splitlines()[-40:]))
		return 1

	if configure_only:
		print_table(names, disabled, {}, api, listed, left, work)
		return 1 if left else 0

	# 5. Build each ready example
	targets = [n for n in ready if only is None or n in only]
	results = {}
	for n in targets:
		r = subprocess.run([cmake, "--build", str(out), "--target", n + "_disc"], capture_output=True, text=True)
		log_text = r.stdout + r.stderr
		(logs / (n + ".log")).write_text(log_text, encoding="utf-8")
		if r.returncode == 0 and (out / n / (n + ".iso")).is_file():
			results[n] = "built"
			print(f"{n}: built")
		else:
			results[n] = "failed"
			print(f"{n}: FAILED (logs/{n}.log)")

	# 6. Known failures
	for n in list(results):
		if results[n] == "built" and n in KNOWN:
			results[n] = "builds now: " + KNOWN[n][0]
		elif results[n] == "failed":
			if n in KNOWN and KNOWN[n][1] in (logs / (n + ".log")).read_text(encoding="utf-8"):
				results[n] = "fails: " + KNOWN[n][0]
			else:
				# Paths relative to src/, so the table says which file without the work folder's prefix.
				log_text = (logs / (n + ".log")).read_text(encoding="utf-8").replace(src.as_posix() + "/", "")
				results[n] = "FAILED: " + first_error_line(log_text)

	# 7. Table
	print_table(names, disabled, results, api, listed, left, work)
	# 8. Exit code
	bad = any(v.startswith("FAILED") or v.startswith("builds now") for v in results.values()) or bool(left)
	return 1 if bad else 0


def print_table(names, disabled, results, api, listed, left, work):
	lines = ["| Example | Result | Janus API |", "|---|---|---|"]
	counts = {"built": 0, "known": 0, "builds_now": 0, "FAILED": 0, "disabled": 0, "skipped": 0}
	for n in names:
		if n in disabled:
			res = "disabled upstream: " + disabled[n]
			counts["disabled"] += 1
		elif n in results:
			res = results[n]
			if res == "built":
				counts["built"] += 1
			elif res.startswith("fails:"):
				counts["known"] += 1
			elif res.startswith("builds now"):
				counts["builds_now"] += 1
			else:
				counts["FAILED"] += 1
		else:
			res = "skipped"
			counts["skipped"] += 1
		lines.append(f"| {n} | {res} | {' '.join(api.get(n, []))} |")
	lines.append(f"built {counts['built']}, known failures {counts['known']}, builds now {counts['builds_now']}, FAILED {counts['FAILED']}, disabled {counts['disabled']}, skipped {counts['skipped']}")
	if listed:
		lines += ["", "Lines adapted, by file and upstream line:"]
		lines += [f"    {issue} {name}:{line}: {description}" for issue, name, line, description in listed]
	lines += ["", f"Reads of held no entry adapted (FAIL, Janus's held is a level): {len(left)}"]
	lines += [f"    {name}:{line}: {text}" for name, line, text in left]
	text = "\n".join(lines) + "\n"
	print(text)
	(work / "examples.md").write_text(text, encoding="utf-8", newline="\n")


if __name__ == "__main__":
	sys.exit(main())
