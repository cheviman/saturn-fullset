#!/usr/bin/env python3
"""
Name:         dbgio_reads.py
Description:  Where dbgio's VDP2 device puts its two reads beside a program's cycle patterns (#1039), on the PC: the
              device's own functions, taken out of libjanus/kernel/dbgio/devices/vdp2.c, on every combination of
              VRAM-B1's and VRAM-B0's timings, with controls that break one rule each
Version:      0.1.0
Created:      25-12-2026
Modified:     25-12-2026
Author:       Sebastian Toyos

    py sdk/tests/dbgio_reads.py [--cc gcc]

dbgio_reads/dbgio_reads_driver.c says what each case is and what must come out of it. The device's file needs the whole
library to build, so this takes two pieces of it as they are: the defines and the faults of the reads, and the functions
from _cycp_cmd_get to _reads_check. They are built with Janus's own vdp2_vram.c, vdp2_cram.c, vdp2_regs.c and
vdp2_scrn_display.c and sdk/tests/vdp2's host stubs. dbgio beside a program's planes on a disc, with its frame, is
tests/dbgio_planes.

The controls: B0's CPU timings not looked at when the reads are placed (Janus before #1039, with the next one), nor at
a flush; the rule held with VRAM-B in one piece, and with B0 RBG0's; and hi-res's timings taken for eight. Each must
break a case, and the pieces as they are, run as a control would be, must pass. The exit code is 0 when everything passes.
"""

import argparse
import os
import re
import shutil
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.normpath(os.path.join(HERE, "..", ".."))
LIBJANUS = os.path.join(ROOT, "sdk", "janus", "libjanus")
JANUS_VDP = os.path.join(LIBJANUS, "scu", "bus", "b", "vdp")
DEVICE = os.path.join(LIBJANUS, "kernel", "dbgio", "devices", "vdp2.c")
DRIVER = os.path.join(HERE, "dbgio_reads", "dbgio_reads_driver.c")
VDP2_HOST = os.path.join(HERE, "vdp2", "host")
MM_HOST = os.path.join(HERE, "mm", "host")
SOURCES = ("vdp2_vram.c", "vdp2_cram.c", "vdp2_regs.c", "vdp2_scrn_display.c")

# The device's two pieces: (from this text, up to this one, the second left out).
PIECES = [
	("#define DEFAULT_NBGX_CYCP_PN_T ", "/* What a turn of _cells_fill's loop fills"),
	("static inline uint32_t __always_inline\n_cycp_cmd_get(",
	 "/* Whether the screen is wider than the default parameters' page"),
]
# What the pieces use of the rest of the file: dbgio's bank (dbgio.h's DBGIO_VDP2_DEFAULT_BANK) and whether the reads
# are dbgio's.
BEFORE = """/* Written by dbgio_reads.py: the reads of kernel/dbgio/devices/vdp2.c. */
#include <string.h>
#include <assert.h>
#include <vdp2/access.h>
#define DEFAULT_NBGX_PND_BANK VDP2_VRAM_BANK_B1
static bool _reads_owned;
"""
BANK_LINE = "#define DBGIO_VDP2_DEFAULT_BANK"

# (name, text in the pieces, broken text): each must make a case fail.
CONTROLS = [
	("B0's CPU timings not looked at when the reads are placed",
	 "return (_cycp_cmd_get(raw, t) == VDP2_VRAM_CYCP_NO_ACCESS) &&\n"
	 "           (_cycp_cmd_get(beside, t) != VDP2_VRAM_CYCP_CPU_RW);",
	 "(void)beside;\n    return _cycp_cmd_get(raw, t) == VDP2_VRAM_CYCP_NO_ACCESS;"),
	("B0's CPU timings not looked at in a flush",
	 "(t >= timings) || (_cycp_cmd_get(beside, t) == VDP2_VRAM_CYCP_CPU_RW);",
	 "(t >= timings) || (beside == 0);"),
	("the rule held with VRAM-B in one piece",
	 "((vdp2_regs_get()->ramctl & RAMCTL_VRBMD) == 0)", "false"),
	("the rule held with B0 RBG0's",
	 "(((_rdbs_get() >> (DEFAULT_NBGX_BESIDE * RAMCTL_RDBS_BITS)) & RAMCTL_RDBS_MASK) != 0)", "false"),
	("hi-res's timings taken for eight",
	 "(hreso >= TVMD_HRESO_HIRES) ? CYCP_TIMINGS_HIRES : CYCP_TIMINGS_NORMAL",
	 "(hreso > TVMD_HRESO_HIRES) ? CYCP_TIMINGS_HIRES : CYCP_TIMINGS_NORMAL"),
]


def pieces(path):
	"""The device's defines and functions of the reads, as they are."""
	text = open(path, encoding="utf-8").read()
	out = [BEFORE]
	for first, end in PIECES:
		if text.count(first) != 1 or text.count(end) != 1:
			raise SystemExit(f"FAIL {path} has {text.count(first)} of {first!r} and {text.count(end)} of {end!r}")
		out.append(text[text.index(first):text.index(end)])
	return "\n".join(out)


def run(cc, folder, inc):
	"""Builds the driver with these pieces and runs it: (exit code, output)."""
	os.makedirs(folder, exist_ok=True)
	open(os.path.join(folder, "dbgio_reads.inc"), "w", encoding="utf-8", newline="\n").write(inc)
	# Janus's sources include "vdp-internal.h" in quotes, which the compiler looks for beside the source first: their
	# copies here find sdk/tests/vdp2's stand-in on the include path instead (as access_place.py does).
	sources = [DRIVER]
	for name in SOURCES:
		sources.append(shutil.copy(os.path.join(JANUS_VDP, name), folder))
	exe = os.path.join(folder, "dbgio_reads.exe" if os.name == "nt" else "dbgio_reads")
	# vdp2/map.h's flag on MinGW, as in access_place.py.
	layout = ["-mno-ms-bitfields"] if os.name == "nt" else []
	build = subprocess.run([cc, "-std=gnu11", "-O2", "-Wall", "-Wextra", "-Werror", "-U_FORTIFY_SOURCE"] + layout +
		["-I", VDP2_HOST, "-I", MM_HOST, "-I", folder, "-I", JANUS_VDP, "-I", os.path.join(LIBJANUS, "gamemath"),
		"-o", exe] + sources, capture_output=True, text=True)
	if build.returncode:
		return 2, (build.stdout + build.stderr)[-3000:]
	r = subprocess.run([exe], capture_output=True, text=True)
	return r.returncode, r.stdout + r.stderr


def main():
	parser = argparse.ArgumentParser(description="dbgio's two reads beside a program's cycle patterns (#1039)")
	parser.add_argument("--cc", default=os.environ.get("CC", "cc"))
	args = parser.parse_args()
	inc = pieces(DEVICE)
	bank = [line.split()[2] for line in open(os.path.join(LIBJANUS, "kernel", "dbgio", "dbgio.h"), encoding="utf-8")
		if line.startswith(BANK_LINE)]
	bad = 0
	if bank != ["VDP2_VRAM_BANK_B1"]:
		print(f"FAIL dbgio.h's bank is {bank}, and the cases are VRAM-B1's")
		bad += 1
	folder = tempfile.mkdtemp(prefix="dbgio-reads-")
	try:
		code, out = run(args.cc, os.path.join(folder, "device"), inc)
		counts = re.search(r"^PLACED (\d+) REFUSED (\d+) MOVED (\d+) LATE (\d+) BAD 0$", out, re.M)
		if code != 0 or not counts:
			print(out.rstrip())
			print(f"FAIL the reads: exit {code}")
			bad += 1
		else:
			placed, refused, moved, late = counts.groups()
			print(f"ok   the reads: {placed} patterns of the program's with dbgio's two reads beside them, {refused} with "
				f"no two timings for them; at a flush, {moved} moved and {late} stopped")
		for name, old, new in CONTROLS:
			if inc.count(old) != 1:
				print(f"FAIL control {name}: the device has {inc.count(old)} of the text it changes")
				bad += 1
				continue
			code, out = run(args.cc, os.path.join(folder, re.sub(r"\W+", "_", name)), inc.replace(old, new))
			total = re.search(r" BAD (\d+)$", out, re.M)
			ok = code == 1 and total and int(total.group(1)) > 0
			first = re.search(r"^BAD (.*)$", out, re.M)
			print(f"{'ok  ' if ok else 'FAIL'} control {name}: "
				+ (f"breaks {total.group(1)} cases; first: {first.group(1)}" if ok else f"exit {code}: {out[-800:]}"))
			bad += not ok
	finally:
		shutil.rmtree(folder, ignore_errors=True)
	print("ok" if bad == 0 else f"FAIL {bad}")
	return 1 if bad else 0


if __name__ == "__main__":
	sys.exit(main())
