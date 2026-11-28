#!/usr/bin/env python3
"""
Name:         sgl_registers.py
Description:  libsgl's register functions against spec/'s records (#18): for each function whose records are
              VDP2 registers only, a program makes the record's calls in order from slInitSystem's base state
              (spec/sgl/system.md, m224) and compares SGL's copy of the registers after each with what the
              record says differs from the base, every one of the 144 words. Built and run on the PC.
Version:      0.1.0
Created:      28-11-2026
Modified:     28-11-2026
Author:       Sebastian Toyos

The expected values are read from spec/sgl/<module>.md at run time, never copied into this script (the clean
room, docs/cleanroom.md). Round 1's records (the calls in order, then "VDP2 REG: A to B") and round 2's (one
call after the other in one program, each line what differs from the base at that point) are both sequences
from the base state. A call whose arguments name something the headers don't have (a probe's buffer) is left
out and counted. The functions run on the PC with libsgl's copy of the registers in an array
(SGL_HOST_TEST, sgl_internal.h).

    py sdk/tests/sgl_registers.py [--module scroll] [--function NAME] [--source FILE] [--cc gcc] [--keep DIR]

--source compiles that file instead of libsgl's module (a draft of one function, for the local worker's
check); --cc is the PC's C compiler (cc, gcc or clang; cl is not taken: the test needs C11).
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
SPEC = os.path.join(ROOT, "spec", "sgl")
LIBSGL = os.path.join(ROOT, "sdk", "janus", "libsgl")
VDP2_MAP = os.path.join(ROOT, "sdk", "janus", "libjanus", "scu", "bus", "b", "vdp", "vdp2", "map.h")

# Counters and status, read at the dump's moment, not part of SGL's copy (system.md).
SKIP_REGS = {"HCNT", "VCNT", "TVSTAT"}
REG_COUNT = 144

# What a record's call may name besides the headers' constants: the probe's own conversions. toFIXED as the
# records use it cuts towards zero (math.md, slCalcPoint's toFIXED(-0.2) = FFFFCCCD); DEGtoANG likewise.
# //? DEGtoANG's value is not in spec/ (#256).
PRELUDE = """
#define toFIXED(a) ((FIXED)((a) * 65536.0))
#define DEGtoANG(d) ((ANGLE)((d) * 65536.0 / 360.0))
"""


def offsets():
	return {m.group(1): int(m.group(2), 16)
		for m in re.finditer(r"#define\s+([A-Z0-9]+)\s+0x([0-9A-F]+)UL", open(VDP2_MAP, encoding="utf-8").read())}


def sections(module):
	text = open(os.path.join(SPEC, f"{module}.md"), encoding="utf-8").read()
	out = {}
	for part in re.split(r"^## `", text, flags=re.M)[1:]:
		out[part.split("`")[0]] = part
	return out


def known_names():
	"""Every name the headers give a program at file scope, from interface.json: functions, constants, macros,
	variables, types and enumerators (a structure's member, buf say, is not one)."""
	import json
	data = json.load(open(os.path.join(SPEC, "interface.json"), encoding="utf-8"))
	names = set()
	for section in ("functions", "constants", "macros", "variables"):
		names |= set(data[section])
	for name, t in data["types"].items():
		names |= set(name.split())
		body = t.get("is", t)
		if isinstance(body, dict) and body.get("kind") == "enum":
			names |= {v for v, _ in body["values"]}
	return names | {"toFIXED", "DEGtoANG", "void", "int", "uint8_t", "uint16_t", "uint32_t", "int8_t",
		"int16_t", "int32_t", "nullptr", "NULL"}


def sequences(name, section, regs):
	"""[(label, [(call, expected {offset: value} or None)])]: round 1's calls then its final state, and round
	2's calls each with its state. None: the record printed only (no register line)."""
	seqs = []
	r1 = section.split("Measured: round 2")[0]
	m = re.search(r"the calls: (.*)\.\n((?:- [^\n]*\n)*)", r1)
	if m:
		calls = re.findall(r"`([^`]+)`", m.group(1))
		changes = {}
		ok = True
		for reg, _old, new in re.findall(r"^- VDP2 ([A-Z0-9]+): ([0-9A-F]{4}) to ([0-9A-F]{4})", m.group(2), re.M):
			if reg not in regs:
				ok = False
			changes[regs.get(reg)] = int(new, 16)
		other = [l for l in m.group(2).splitlines() if l.startswith("- ") and not l.startswith("- VDP2 ") or
			l.startswith("- VDP2 VRAM")]
		if calls and ok and not other:
			seqs.append(("round 1", [(c, None) for c in calls[:-1]] + [(calls[-1], changes)]))
	if "Measured: round 2" in section:
		r2 = section.split("Measured: round 2")[1].split("\nMeasured")[0]
		steps = []
		for line in r2.splitlines():
			m = re.match(r"- `([^`]+)`: (.*)$", line)
			if not m:
				continue
			call, what = m.group(1), m.group(2)
			if what.startswith("no VDP2 register differs"):
				steps.append((call, {}))
				continue
			pairs = re.findall(r"\b([A-Z][A-Z0-9]+) ([0-9A-F]{4})\b", what)
			if what.startswith("printed") or not pairs or any(r not in regs for r, _ in pairs):
				steps.append((call, None))
				continue
			steps.append((call, {regs[r]: int(v, 16) for r, v in pairs}))
		if steps:
			seqs.append(("round 2", steps))
	return seqs


def base_regs():
	text = open(os.path.join(LIBSGL, "base_state.inc"), encoding="utf-8").read()
	body = re.search(r"_sgl_base_vdp2_regs\[\d+\] = \{(.*?)\};", text, re.S).group(1)
	return [int(v, 16) for v in re.findall(r"0x([0-9A-F]{4})", body)]


def harness(name, seqs, regs, known):
	inv = {v: k for k, v in regs.items()}
	skip = {regs[r] for r in SKIP_REGS}
	lines = ["#include <stdint.h>", "#include <stdio.h>", "#include <string.h>", '#include "sgl.h"', PRELUDE,
		"uint16_t _sgl_vdp2_copy[%d];" % REG_COUNT,
		"static const uint16_t base[%d] = { %s };" % (REG_COUNT, ", ".join(f"0x{v:04X}" for v in base_regs())),
		"static int fails, checked, skipped;",
		"static void expect(const char *label, const uint16_t *want) {",
		"\tchecked++;",
		"\tfor (int k = 0; k < %d; k++) {" % REG_COUNT,
		"\t\tif (%s) continue;" % " || ".join(f"k == {o >> 1}" for o in sorted(skip)),
		"\t\tif (_sgl_vdp2_copy[k] != want[k]) {",
		"\t\t\tfails++;",
		'\t\t\tprintf("DIFF %s: register 0x%03X is %04X where the record has %04X\\n", label, k * 2,'
		" _sgl_vdp2_copy[k], want[k]);",
		"\t\t}", "\t}", "}",
		"int main(void) {",
		"\tuint16_t want[%d];" % REG_COUNT]
	for label, steps in seqs:
		lines.append(f"\tmemcpy(_sgl_vdp2_copy, base, sizeof(base)); /* {label} */")
		for call, expected in steps:
			idents = set(re.findall(r"\b[A-Za-z_]\w*\b", call))
			if idents - known:
				lines.append(f'\tskipped++; /* {call}: names {", ".join(sorted(idents - known))} */')
				break
			lines.append(f"\t{call};")
			if expected is None:
				continue
			lines.append("\tmemcpy(want, base, sizeof(base));")
			for off, val in sorted(expected.items()):
				lines.append(f"\twant[{off >> 1}] = 0x{val:04X}; /* {inv[off]} */")
			text = f"{name} {label}: {call}".replace("\\", "\\\\").replace('"', '\\"')
			lines.append(f'\texpect("{text}", want);')
	lines += ['\tprintf("%s: %d states checked, %d differences, %d sequences cut at a call the headers can\'t make\\n", "'
		+ name + '", checked, fails, skipped);', "\treturn fails ? 1 : (checked ? 0 : 3);", "}"]
	return "\n".join(lines) + "\n"


def write_host_map(folder, regs):
	"""The register offsets alone: vdp2/map.h itself includes the rest of Janus, which the PC doesn't build."""
	lines = [f"#define {name} 0x{off:04X}UL" for name, off in sorted(regs.items(), key=lambda kv: kv[1])]
	open(os.path.join(folder, "sgl_host_map.h"), "w", encoding="utf-8").write("\n".join(lines) + "\n")


def compile_and_run(cc, folder, sources):
	exe = os.path.join(folder, "t.exe" if os.name == "nt" else "t")
	inc = ["-I", os.path.join(LIBSGL, "include"), "-I", LIBSGL, "-I", folder]
	cmd = [cc, "-std=c11", "-DSGL_HOST_TEST", "-Wall", "-o", exe] + inc + sources + ["-lm"]
	r = subprocess.run(cmd, capture_output=True, text=True)
	if r.returncode:
		return 2, (r.stdout + r.stderr)[-3000:]
	r = subprocess.run([exe], capture_output=True, text=True)
	return r.returncode, r.stdout + r.stderr


def main():
	parser = argparse.ArgumentParser(description=__doc__.split("\n")[2])
	parser.add_argument("--module", default="scroll")
	parser.add_argument("--function", action="append")
	parser.add_argument("--source", help="compile this file instead of libsgl's <module>.c")
	parser.add_argument("--cc", default=os.environ.get("CC", "cc"))
	parser.add_argument("--keep")
	parser.add_argument("--errors", type=int, default=12)
	args = parser.parse_args()
	regs = offsets()
	known = known_names()
	secs = sections(args.module)
	names = args.function or sorted(secs)
	source = args.source or os.path.join(LIBSGL, f"{args.module}.c")
	folder = args.keep or tempfile.mkdtemp(prefix="sgl-registers-")
	os.makedirs(folder, exist_ok=True)
	write_host_map(folder, regs)
	bad = 0
	try:
		for name in names:
			seqs = sequences(name, secs[name], regs)
			if not seqs:
				print(f"none {name}: no record of registers alone")
				continue
			h = os.path.join(folder, f"h_{name}.c")
			open(h, "w", encoding="utf-8").write(harness(name, seqs, regs, known))
			code, out = compile_and_run(args.cc, folder, [h, source])
			lines = out.strip().splitlines()
			# 3: no state could be checked (every sequence cut at a call the headers can't make): not a pass.
			verdict = {0: "ok  ", 2: "BUILD", 3: "none"}.get(code, "FAIL")
			print(f"{verdict} {name}: {lines[-1] if lines and code != 2 else ''}")
			if code:
				print("\n".join("     " + l for l in lines[:args.errors]))
			bad += code not in (0, 3)
	finally:
		if not args.keep:
			shutil.rmtree(folder, ignore_errors=True)
	print("ok" if bad == 0 else f"FAIL {bad}")
	return 1 if bad else 0


if __name__ == "__main__":
	sys.exit(main())
