#!/usr/bin/env python3
"""
Name:         vdp2_fields.py
Description:  Janus's vdp2/fields.h (#542) on the PC: vdp2_fields/host.c includes the header on its own and checks
              every function in it, and its field macros, against ST-058-R2's tables, each case naming its page;
              each control breaks one function's rule in a copy of the header and must make the run fail there.
Version:      0.2.0
Created:      10-12-2026
Modified:     25-12-2026 (0.2.0: a coefficient from a scale, #947)
Author:       Sebastian Toyos

    py sdk/tests/vdp2_fields.py [--cc gcc] [--keep DIR]
    py sdk/tests/vdp2_fields.py --controls [--cc gcc]

What host.c expects is written from the manual (its own copies of the tables: Figure 3.1's banks, RAMCTL's RDBS
fields, Table 4.8, the map and map offset registers, Figure 4.10's supplement, the character control registers,
BGON, the color RAM modes, the rotation parameter and back screen table addresses, Figure 6.7's coefficient), never
from fields.h's macros or from what a run returned. Where the manual gives no number (the reduction step's and the
perspective coefficient's rounding, KTAOS and KAst together), host.c says whose rule it is; its literals for the two
roundings are the rule worked out with exact fractions, as LITERALS below shows.

--controls breaks one rule in each function in a copy of fields.h (CONTROLS) and checks, for each, that the copy's
program isn't the original's (a control that changed nothing proves nothing) and that its run fails in that
function: the line "<name>: N cases, M failed" must have M above 0. The other functions a control also fails (one
that calls the broken one) are listed beside it.
"""

import argparse
import os
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parent.parent
# host.c includes <vdp2/fields.h> from here: Janus's VDP headers.
JANUS_VDP = ROOT / "sdk" / "janus" / "libjanus" / "scu" / "bus" / "b" / "vdp"
HEADER = Path("vdp2") / "fields.h"
HOST = HERE / "vdp2_fields" / "host.c"
SUMMARY = re.compile(r"^(\S+): (\d+) cases, (\d+) failed$")

# How host.c's literals for the two roundings were worked out (for a reader; the test doesn't run it): fields.h's
# rule, with Python's exact fractions.
LITERALS = """
from fractions import Fraction
import math
# 2^32 / scale cut toward zero, the nearest 32-bit value past it, 0 the largest
def step(scale):
    if scale == 0: return 0x7FFFFFFF
    return max(-2**31, min(2**31 - 1, math.trunc(Fraction(2**32, scale))))
# transparent below 2; line 127 - floor((n + 6) / 8), not below 0; 2^23 / n the nearest
def perspective(n):
    if n < 2: return 0xFF000000
    line = max(0, 127 - (n + 6) // 8)
    return (line << 24) | (math.floor(Fraction(2**23, n) + Fraction(1, 2)) & 0xFFFFFF)
"""

# One rule broken in each function: (the function, the text in fields.h, what it becomes).
CONTROLS = (
	("vdp2_fields_vram_bank", "return (address >> VDP2_FIELDS_BANK_SHIFT) & VDP2_FIELDS_BANK_MASK;",
		"return (address >> (VDP2_FIELDS_BANK_SHIFT + 1)) & VDP2_FIELDS_BANK_MASK;"),
	("vdp2_fields_rdbs_get", "* VDP2_FIELDS_RDBS_BITS)) & VDP2_FIELDS_RDBS_MASK;", "* VDP2_FIELDS_RDBS_BITS)) & 1;"),
	("vdp2_fields_rdbs_set", "(ramctl & ~(VDP2_FIELDS_RDBS_MASK << shift))", "(ramctl & ~(1U << shift))"),
	("vdp2_fields_page_shift", "(two_by_two ? VDP2_FIELDS_PAGE_2X2_SHIFT : 0)", "(two_by_two ? 1 : 0)"),
	("vdp2_fields_page_number", "return address >> page_shift;", "return address >> (page_shift + 1);"),
	("vdp2_fields_plane", "return page_number & VDP2_FIELDS_PLANE_MASK;", "return page_number & 0x1F;"),
	("vdp2_fields_map_offset", "return (page_number >> VDP2_FIELDS_PLANE_BITS) & VDP2_FIELDS_MAP_OFFSET_MASK;",
		"return (page_number >> VDP2_FIELDS_PLANE_BITS) & 0x3;"),
	("vdp2_fields_vram_place", "return address & VDP2_FIELDS_VRAM_MASK;", "return address & 0x3FFFFUL;"),
	("vdp2_fields_map_unit_place", "return unit << VDP2_FIELDS_MAP_UNIT_SHIFT;", "return unit << 13;"),
	("vdp2_fields_plane_pair", "(vdp2_fields_plane(second_page) << VDP2_FIELDS_PLANE_PAIR_SHIFT)",
		"(second_page << VDP2_FIELDS_PLANE_PAIR_SHIFT)"),
	("vdp2_fields_bitmap_map_offset",
		"return (place >> VDP2_FIELDS_BITMAP_OFFSET_SHIFT) & VDP2_FIELDS_MAP_OFFSET_MASK;",
		"return (place >> 18) & VDP2_FIELDS_MAP_OFFSET_MASK;"),
	("vdp2_fields_character_number", "return place >> VDP2_FIELDS_CHAR_UNIT_SHIFT;", "return place >> 4;"),
	("vdp2_fields_palette_number", "(four_bytes ? VDP2_FIELDS_PALETTE_4BYTE_SHIFT : VDP2_FIELDS_PALETTE_SHIFT)",
		"(four_bytes ? VDP2_FIELDS_PALETTE_SHIFT : VDP2_FIELDS_PALETTE_SHIFT)"),
	("vdp2_fields_pnc_supplement", "| (character & VDP2_FIELDS_SCN_2X2_LOW);",
		"| ((character >> 2) & VDP2_FIELDS_SCN_2X2_LOW);"),
	("vdp2_fields_char_control", "((chcn * VDP2_FIELDS_CHCTL_NBG23_CHCN) | chsz) << VDP2_FIELDS_CHCTL_NBG3_SHIFT)",
		"((chcn * VDP2_FIELDS_CHCTL_NBG23_CHCN) | chsz) << 5)"),
	("vdp2_fields_char_control_in_b", "return screen >= 2;", "return screen >= 3;"),
	("vdp2_fields_char_control_get", "? (1U << VDP2_FIELDS_CHCTL_CHCN_SHIFT) : 0)", "? (1U << 5) : 0)"),
	("vdp2_fields_bgon_tpon", "((screens << VDP2_FIELDS_BGON_TPON_SHIFT) & field)", "((screens << 7) & field)"),
	("vdp2_fields_crmd_four_bytes", "& VDP2_FIELDS_RAMCTL_CRMD1) != 0;", "& 1) != 0;"),
	("vdp2_fields_word_address", "return address >> 1;", "return address >> 2;"),
	("vdp2_fields_coefficient_number", "(one_word ? VDP2_FIELDS_COEFF_1WORD_SHIFT : VDP2_FIELDS_COEFF_2WORD_SHIFT)",
		"(one_word ? VDP2_FIELDS_COEFF_2WORD_SHIFT : VDP2_FIELDS_COEFF_1WORD_SHIFT)"),
	("vdp2_fields_ktaos", "return (number >> VDP2_FIELDS_KTAOS_SHIFT) & VDP2_FIELDS_KTAOS_MASK;",
		"return (number >> VDP2_FIELDS_KTAOS_SHIFT) & 0x3;"),
	("vdp2_fields_kast", "return (number & VDP2_FIELDS_KAST_INDEX_MASK) << VDP2_FIELDS_RPT_HIGH_SHIFT;",
		"return (number & 0x7FFF) << VDP2_FIELDS_RPT_HIGH_SHIFT;"),
	("vdp2_fields_reduction_step", "const int64_t step = VDP2_FIELDS_REDUCTION_ONE / scale;",
		"const int64_t step = (VDP2_FIELDS_REDUCTION_ONE + scale / 2) / scale;"),
	("vdp2_fields_rpt_pair", "| (low & VDP2_FIELDS_RPT_WORD_MASK);", "| low;"),
	("vdp2_fields_coeff_perspective", "((VDP2_FIELDS_COEFF_PERSPECTIVE_ONE + n / 2) / n)",
		"(VDP2_FIELDS_COEFF_PERSPECTIVE_ONE / n)"),
	("vdp2_fields_coeff_scale", "(scale > VDP2_FIELDS_COEFF_SCALE_MAX)", "(scale > 0xFFFFFF)"),
	("vdp2_fields_coeff_scale_word", "return (uint16_t)(scale >> VDP2_FIELDS_COEFF_WORD_SHIFT);",
		"return (uint16_t)(scale >> 5);"),
	("fields", "#define VDP2_FIELDS_PLSZ_RB_SHIFT\t12", "#define VDP2_FIELDS_PLSZ_RB_SHIFT\t13"),
)


def build(cc, folder, include, name):
	"""host.c against include's vdp2/fields.h: the program, and its object's bytes."""
	exe = os.path.join(folder, name + (".exe" if os.name == "nt" else ""))
	obj = os.path.join(folder, name + ".o")
	flags = ["-std=c11", "-Wall", "-Wextra", "-Werror", "-O1", "-I", str(include)]
	r = subprocess.run([cc] + flags + ["-c", "-o", obj, str(HOST)], capture_output=True, text=True)
	if r.returncode:
		return None, None, (r.stdout + r.stderr)[-3000:]
	r = subprocess.run([cc, "-o", exe, obj], capture_output=True, text=True)
	if r.returncode:
		return None, None, (r.stdout + r.stderr)[-3000:]
	return exe, Path(obj).read_bytes(), ""


def run(exe):
	"""The run's exit code, its lines, and {function: failed cases} from its summary."""
	r = subprocess.run([exe], capture_output=True, text=True)
	lines = r.stdout.splitlines()
	failed = {m.group(1): int(m.group(3)) for m in map(SUMMARY.match, lines) if m}
	return r.returncode, lines, failed


def main():
	parser = argparse.ArgumentParser(description=__doc__.split("\n")[3].strip(),
		formatter_class=argparse.RawDescriptionHelpFormatter)
	parser.add_argument("--cc", default=os.environ.get("CC", "cc"))
	parser.add_argument("--vdp", default=str(JANUS_VDP), help="this copy of Janus's vdp folder (holding vdp2/fields.h)")
	parser.add_argument("--keep", help="work in this folder and keep it")
	parser.add_argument("--controls", action="store_true", help="break each function in a copy: each must fail")
	args = parser.parse_args()

	folder = os.path.abspath(args.keep or tempfile.mkdtemp(prefix="vdp2_fields_"))
	os.makedirs(folder, exist_ok=True)
	try:
		exe, obj, log = build(args.cc, folder, args.vdp, "t")
		if exe is None:
			print(log)
			print("FAIL vdp2_fields: doesn't build")
			return 2
		code, lines, failed = run(exe)
		header = (Path(args.vdp) / HEADER).read_text(encoding="utf-8")
		named = set(failed)
		# Every function the header defines must be one host.c checks: a new one fails here until it has cases.
		unchecked = sorted(set(re.findall(r"^(vdp2_fields_\w+)\(", header, re.M)) - named)
		if not args.controls:
			print("\n".join(lines))
			for function in unchecked:
				print(f"FAIL vdp2_fields: {function} is in fields.h and host.c has no cases for it")
			return 1 if code or unchecked or not lines or not lines[-1].startswith("ok ") else 0
		if code or any(failed.values()) or unchecked:
			print("\n".join(lines))
			print("FAIL vdp2_fields controls: the original fails" + (f" ({', '.join(unchecked)} unchecked)"
				if unchecked else ""))
			return 1

		bad = 0
		for i, (function, old, new) in enumerate(CONTROLS):
			if function not in named:
				print(f"FAIL control {function}: host.c has no such function")
				bad += 1
				continue
			if header.count(old) != 1:
				print(f"FAIL control {function}: its text is in fields.h {header.count(old)} times")
				bad += 1
				continue
			copy = Path(folder) / f"control{i}"
			(copy / HEADER).parent.mkdir(parents=True, exist_ok=True)
			(copy / HEADER).write_text(header.replace(old, new), encoding="utf-8", newline="\n")
			exe_c, obj_c, log = build(args.cc, str(copy), copy, "c")
			if exe_c is None:
				print(log)
				print(f"FAIL control {function}: doesn't build")
				bad += 1
				continue
			if obj_c == obj:
				print(f"FAIL control {function}: its object is the original's, it changed nothing")
				bad += 1
				continue
			code_c, _lines, failed_c = run(exe_c)
			others = sorted(f for f, n in failed_c.items() if n and f != function)
			if code_c and failed_c.get(function, 0):
				also = f", also {', '.join(others)}" if others else ""
				print(f"ok control {function}: {failed_c[function]} cases failed{also}")
			else:
				print(f"FAIL control {function}: its own cases didn't fail"
					+ (f" (only {', '.join(others)})" if others else ""))
				bad += 1
		missing = sorted(named - {c[0] for c in CONTROLS})
		for function in missing:
			print(f"FAIL control {function}: no control breaks it")
			bad += 1
		print("FAIL vdp2_fields controls" if bad else f"ok vdp2_fields controls: {len(CONTROLS)}")
		return 1 if bad else 0
	finally:
		if not args.keep:
			shutil.rmtree(folder, ignore_errors=True)


if __name__ == "__main__":
	sys.exit(main())
