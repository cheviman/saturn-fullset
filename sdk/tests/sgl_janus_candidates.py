#!/usr/bin/env python3
"""
Name:         sgl_janus_candidates.py
Description:  Which of libsgl's scroll functions call a Janus setter (#571): each candidate, a Janus VDP2 setter
              that could stand for a function's body, goes into a copy of libsgl's scroll.c, and
              sgl_registers.py replays all of spec/'s 25570 states against that copy. A candidate that leaves
              every state as the records give it is the one scroll.c must call; one that misses any stays out,
              with the states it misses.
Version:      0.1.1
Created:      08-12-2026
Modified:     08-12-2026, 09-12-2026 (0.1.1: slScrScaleNbg's candidates take Janus's
              vdp2_fields_reduction_step, scroll.c's step since #615)
Author:       Sebastian Toyos

    py sdk/tests/sgl_janus_candidates.py [--cc gcc] [--jobs 3] [--only slScrPosNbg0]

The reference is spec/'s records, not scroll.c: a candidate is judged by the same replay that judges scroll.c, so
"comes out the same" means the registers of every recorded state, the guards around the shadow and no VDP2 write
during the call (sgl_registers.py's harness). Then the script reads scroll.c: a function whose candidate passed
must call it, and a candidate that failed must not be called (it couldn't be: sgl_registers.py would fail).

The control: CONTROL_CANDIDATE, a setter given the wrong screen, must fail, or the replay sees nothing of what a
candidate changes. The exit code is 0 when scroll.c calls what passed, the control failed and every run ended.
"""

import argparse
import concurrent.futures
import os
import re
import shutil
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.normpath(os.path.join(HERE, "..", ".."))
SCROLL_C = os.path.join(ROOT, "sdk", "janus", "libsgl", "scroll.c")
REGISTERS = os.path.join(HERE, "sgl_registers.py")

# CLOFEN's and CLOFSL's bits 0 to 6, NBG0 to RBG0, the back screen and the sprite (VDP2 User's Manual ST-058-R2,
# CLOFEN), as Janus's vdp2_scrn_t names those screens.
SCREEN_BITS = ("static const vdp2_scrn_t screen[] = { VDP2_SCRN_NBG0, VDP2_SCRN_NBG1, VDP2_SCRN_NBG2,"
	" VDP2_SCRN_NBG3, VDP2_SCRN_RBG0, VDP2_SCRN_BACK, VDP2_SCRN_SPRITE };")
SCREEN_COUNT = 7

# (function, its body with the Janus setter, what the setter is): the setters whose arguments are the function's,
# or its arguments after SGL's own arithmetic (the scale's step, BGON's other byte).
CANDIDATES = [
	("slScrPosNbg0", "vdp2_scrn_scroll_x_set(VDP2_SCRN_NBG0, x);\n\tvdp2_scrn_scroll_y_set(VDP2_SCRN_NBG0, y);",
	 "vdp2_scrn_scroll_x_set/y_set"),
	("slScrPosNbg1", "vdp2_scrn_scroll_x_set(VDP2_SCRN_NBG1, x);\n\tvdp2_scrn_scroll_y_set(VDP2_SCRN_NBG1, y);",
	 "vdp2_scrn_scroll_x_set/y_set"),
	("slScrPosNbg2", "vdp2_scrn_scroll_x_set(VDP2_SCRN_NBG2, x);\n\tvdp2_scrn_scroll_y_set(VDP2_SCRN_NBG2, y);",
	 "vdp2_scrn_scroll_x_set/y_set"),
	("slScrPosNbg3", "vdp2_scrn_scroll_x_set(VDP2_SCRN_NBG3, x);\n\tvdp2_scrn_scroll_y_set(VDP2_SCRN_NBG3, y);",
	 "vdp2_scrn_scroll_x_set/y_set"),
	("slScrScaleNbg0", "vdp2_scrn_reduction_x_set(VDP2_SCRN_NBG0, vdp2_fields_reduction_step(x));\n"
	 "\tvdp2_scrn_reduction_y_set(VDP2_SCRN_NBG0, vdp2_fields_reduction_step(y));", "vdp2_scrn_reduction_x_set/y_set"),
	("slScrScaleNbg1", "vdp2_scrn_reduction_x_set(VDP2_SCRN_NBG1, vdp2_fields_reduction_step(x));\n"
	 "\tvdp2_scrn_reduction_y_set(VDP2_SCRN_NBG1, vdp2_fields_reduction_step(y));", "vdp2_scrn_reduction_x_set/y_set"),
	("slColOffsetA", "const vdp2_scrn_coff_rgb_t rgb = { .r = red, .g = green, .b = blue };\n\n"
	 "\tvdp2_scrn_coff_rgb_set(VDP2_SCRN_COFF_A, &rgb);", "vdp2_scrn_coff_rgb_set"),
	("slColOffsetB", "const vdp2_scrn_coff_rgb_t rgb = { .r = red, .g = green, .b = blue };\n\n"
	 "\tvdp2_scrn_coff_rgb_set(VDP2_SCRN_COFF_B, &rgb);", "vdp2_scrn_coff_rgb_set"),
	("slColOffsetOn", SCREEN_BITS + "\n\n"
	 f"\tfor (uint32_t k = 0; k < {SCREEN_COUNT}; k++) {{\n"
	 "\t\tif ((screens & (1U << k)) != 0) {\n"
	 "\t\t\tvdp2_scrn_coff_set(screen[k], (vdp2_scrn_coff_t)((*_sgl_vdp2_reg(CLOFSL) >> k) & 1));\n"
	 "\t\t} else {\n\t\t\tvdp2_scrn_coff_unset(screen[k]);\n\t\t}\n\t}", "vdp2_scrn_coff_set/unset"),
	("slColOffsetAUse", SCREEN_BITS + "\n\n"
	 f"\tfor (uint32_t k = 0; k < {SCREEN_COUNT}; k++) {{\n"
	 "\t\tif ((screens & (1U << k)) != 0) {\n\t\t\tvdp2_scrn_coff_set(screen[k], VDP2_SCRN_COFF_A);\n\t\t}\n\t}",
	 "vdp2_scrn_coff_set"),
	("slColOffsetBUse", SCREEN_BITS + "\n\n"
	 f"\tfor (uint32_t k = 0; k < {SCREEN_COUNT}; k++) {{\n"
	 "\t\tif ((screens & (1U << k)) != 0) {\n\t\t\tvdp2_scrn_coff_set(screen[k], VDP2_SCRN_COFF_B);\n\t\t}\n\t}",
	 "vdp2_scrn_coff_set"),
	("slScrTransparent", "vdp2_scrn_display_set((vdp2_scrn_disp_t)((vdp2_scrn_display_get() & ~SGL_BGON_TRANSPARENT) |\n"
	 "\t    (((uint32_t)screens << SGL_BGON_TRANSPARENT_SHIFT) & SGL_BGON_TRANSPARENT)));",
	 "vdp2_scrn_display_get/set"),
	("slRparaMode", "const vdp2_scrn_rotation_params_t params = { .rp_mode = (vdp2_scrn_rp_mode_t)mode };\n\n"
	 "\tvdp2_scrn_rotation_rp_mode_set(&params);", "vdp2_scrn_rotation_rp_mode_set"),
	("slOverRA", "const vdp2_scrn_rotation_params_t params = { .rp_mode = VDP2_SCRN_RP_MODE_0,\n"
	 "\t    .rsop_type = (vdp2_scrn_rsop_type_t)mode };\n\n\tvdp2_scrn_rotation_sop_set(&params);",
	 "vdp2_scrn_rotation_sop_set"),
	("slOverRB", "const vdp2_scrn_rotation_params_t params = { .rp_mode = VDP2_SCRN_RP_MODE_1,\n"
	 "\t    .rsop_type = (vdp2_scrn_rsop_type_t)mode };\n\n\tvdp2_scrn_rotation_sop_set(&params);",
	 "vdp2_scrn_rotation_sop_set"),
	("slOverPatRA", "vdp2_scrn_rotation_over_pattern_set(VDP2_SCRN_RBG0_PA, pattern);",
	 "vdp2_scrn_rotation_over_pattern_set"),
	("slOverPatRB", "vdp2_scrn_rotation_over_pattern_set(VDP2_SCRN_RBG0_PB, pattern);",
	 "vdp2_scrn_rotation_over_pattern_set"),
	("slColRAMMode", "vdp2_cram_mode_set((vdp2_cram_mode_t)mode);", "vdp2_cram_mode_set"),
]

# The control: NBG2's position given to NBG3, which every record of slScrPosNbg2 sees.
CONTROL_CANDIDATE = ("slScrPosNbg2", "vdp2_scrn_scroll_x_set(VDP2_SCRN_NBG3, x);\n"
	"\tvdp2_scrn_scroll_y_set(VDP2_SCRN_NBG3, y);", "the control: NBG3's setter")

# The headers a candidate's setter is declared in, added to the copy if scroll.c lacks them.
HEADERS = ["#include <vdp2/scrn.h>", "#include <vdp2/cram.h>"]


def function_body(text, name):
	"""The span of name's body in scroll.c: from after its opening brace to before its closing one."""
	m = re.search(rf"^{name}\([^)]*\)\n\{{\n(.*?)\n\}}\n", text, re.M | re.S)
	if not m:
		raise ValueError(f"scroll.c has no function {name} as 'name(...)' then a brace on its own line")
	return m.start(1), m.end(1)


def with_candidate(text, name, body):
	start, end = function_body(text, name)
	text = text[:start] + "\t" + body + text[end:]
	for header in HEADERS:
		if header not in text:
			text = text.replace('#include "sgl_internal.h"', header + '\n\n#include "sgl_internal.h"', 1)
	return text


def run(args, candidate, folder):
	name, body, what = candidate
	source = os.path.join(folder, "scroll.c")
	with open(SCROLL_C, encoding="utf-8") as f:
		text = f.read()
	with open(source, "w", encoding="utf-8", newline="\n") as f:
		f.write(with_candidate(text, name, body))
	r = subprocess.run([sys.executable, REGISTERS, "--cc", args.cc, "--source", source, "--errors", "3"],
		capture_output=True, text=True)
	lines = r.stdout.splitlines()
	misses = []
	for k, line in enumerate(lines):
		if line.startswith("FAIL ") and not re.match(r"FAIL \d+$", line):
			misses.append(line)
			misses += [x for x in lines[k + 1:k + 3] if x.startswith("     ")]
	return candidate, r.returncode, misses[:args.lines], r.stdout[-2000:] + r.stderr[-2000:]


def calls(text, name, what):
	"""Whether scroll.c's name calls the candidate's setter, the first name of what."""
	start, end = function_body(text, name)
	setter = re.match(r"vdp2_\w+", what).group(0)
	return re.search(rf"\b{setter}\(", text[start:end]) is not None


def main():
	parser = argparse.ArgumentParser(description="Janus's setters as libsgl's scroll functions, against spec/")
	parser.add_argument("--cc", default=os.environ.get("CC", "cc"))
	parser.add_argument("--jobs", type=int, default=3)
	parser.add_argument("--only", action="append", help="this function's candidate alone (no verdict on scroll.c)")
	parser.add_argument("--lines", type=int, default=6, help="lines of a failed candidate to print")
	args = parser.parse_args()

	candidates = [c for c in CANDIDATES if not args.only or c[0] in args.only]
	todo = candidates + ([CONTROL_CANDIDATE] if not args.only else [])
	root = tempfile.mkdtemp(prefix="sgl-candidates-")
	results = {}
	try:
		with concurrent.futures.ThreadPoolExecutor(max_workers=args.jobs) as pool:
			futures = []
			for index, candidate in enumerate(todo):
				folder = os.path.join(root, str(index))
				os.makedirs(folder)
				futures.append(pool.submit(run, args, candidate, folder))
			for future in futures:
				candidate, code, misses, tail = future.result()
				results[candidate] = (code, misses, tail)
	finally:
		shutil.rmtree(root, ignore_errors=True)

	bad = 0
	with open(SCROLL_C, encoding="utf-8") as f:
		text = f.read()
	for candidate in candidates:
		name, _body, what = candidate
		code, misses, tail = results[candidate]
		called = calls(text, name, what)
		if code == 0:
			verdict = "same states: scroll.c calls it" if called else "same states, and scroll.c doesn't call it"
			fail = not called and not args.only
		elif code == 1:
			verdict = "misses states: scroll.c keeps SGL's own" + (", and calls it" if called else "")
			fail = called
		else:
			verdict = f"the run ended with code {code}"
			fail = True
		print(f"{'FAIL' if fail else 'ok  '} {name} <- {what}: {verdict}")
		for line in misses if code == 1 else (tail.strip().splitlines()[-6:] if code != 0 else []):
			print("     " + line.strip())
		bad += fail
	if not args.only:
		code, misses, tail = results[CONTROL_CANDIDATE]
		fail = code != 1
		print(f"{'FAIL' if fail else 'ok  '} control {CONTROL_CANDIDATE[0]} <- {CONTROL_CANDIDATE[2]}: "
			+ ("missed states, as it must" if code == 1 else f"ended with code {code}, where it must miss states"))
		for line in misses[:3]:
			print("     " + line.strip())
		bad += fail
	print("ok" if bad == 0 else f"FAIL {bad}")
	return 1 if bad else 0


if __name__ == "__main__":
	sys.exit(main())
