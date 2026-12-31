#!/usr/bin/env python3
"""
Name:         sgl_math_records.py
Description:  libsgl's math against spec/sgl/records/ (#18, #1254): every case of slInversMatrix.txt and
              slInversMatrix_general.txt (the matrix loaded, inverted, read back), of slLookAt.txt (a unit matrix, then
              slLookAt(camera, target, angle), read back), of slLookAt_general.txt (the same after the matrix loaded)
              and the "conv" cases of slScrMatSet.txt (slScrMatConv's matrix: the inverse with its third row's signs
              changed), run on the PC with libsgl's math.c, each matrix compared word for word. Then the controls,
              each a changed copy of math.c that must miss some cases.
Version:      0.3.0
Created:      28-11-2026
Modified:     31-12-2026 (0.3.0: the _general records, slScrMatConv's and the controls, #1254)
              24-12-2026 (0.2.0: gamemath's own sources over sdk/host, #960)
              08-12-2026 (0.1.2: math.c's sine is gamemath's, fix16_trig_trunc.c built on the PC, #576)
              08-12-2026 (0.1.1: math.c over gamemath's stack, built over gamemath_host on the PC, #569)
Author:       Sebastian Toyos

The cases and their words are read from spec/ at run time (the clean room, docs/cleanroom.md).

    py sdk/tests/sgl_math_records.py [--cc gcc] [--keep DIR] [--show N]
"""

import argparse
import os
import shutil
import subprocess
import sys
import tempfile

import host_gamemath

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.normpath(os.path.join(HERE, "..", ".."))
RECORDS = os.path.join(ROOT, "spec", "sgl", "records")
LIBSGL = os.path.join(ROOT, "sdk", "janus", "libsgl")

# A record line: the inputs, "->", the 12 words read back. The sets: the number of input words and the calls.
# slInversMatrix's inputs are the 12 words loaded; slLookAt's are the camera's 3, the target's 3 and the angle, after
# the matrix's 12 in the _general file; slScrMatSet's are the 12 loaded before slScrMatConv.
INVERSE = "slLoadMatrix((FIXED (*)[3])in); slInversMatrix();"
CASES = {
	"slInversMatrix": (12, INVERSE),
	"slInversMatrix_general": (12, INVERSE),
	"slLookAt": (7, "slUnitMatrix(CURRENT); slLookAt((FIXED *)&in[0], (FIXED *)&in[3], (ANGLE)in[6]);"),
	"slLookAt_general": (19, "slLoadMatrix((FIXED (*)[3])in); slLookAt((FIXED *)&in[12], (FIXED *)&in[15], (ANGLE)in[18]);"),
	"slScrMatSet": (12, INVERSE),
}

# The controls: math.c with one piece changed, which must miss some case of the set named.
CONTROLS = (
	("SGL's translation left out", "slInversMatrix",
		"\tm->translation.x = (fix16_t)word[steps.axis[0]];\n\tm->translation.y = (fix16_t)word[steps.axis[1]];\n"
		"\tm->translation.z = (fix16_t)word[steps.axis[2]];\n", "\t(void)word;\n"),
	("the true root", "slLookAt",
		"\treturn (fix16_t)(half << 1);\n", "\treturn (fix16_t)uint64_sqrt(sum);\n"),
	("a large root left odd", "slLookAt_general", "\t\thalf--;\n", ""),
)


def read(name):
	out = []
	for line in open(os.path.join(RECORDS, f"{name}.txt"), encoding="utf-8"):
		if line.startswith("#") or "->" not in line:
			continue
		a, b = line.split("->")
		if name == "slScrMatSet":
			kind, *a = a.replace("|", " ").split()
			if kind != "conv":
				continue
			before, after = a[:12], [int(w, 16) for w in a[12:]]
			# slScrMatConv changes the signs of the inverse's third row (scroll.md).
			after[6:9] = [-w & 0xFFFFFFFF for w in after[6:9]]
			out.append(([int(w, 16) for w in before], after))
		else:
			out.append(([int(w, 16) for w in a.split()], [int(w, 16) for w in b.split()]))
	if not out:
		raise SystemExit(f"sgl_math_records.py: no cases read from {name}.txt")
	return out


def program(name, cases):
	count, call = CASES[name]
	rows = []
	for ins, outs in cases:
		assert len(ins) == count and len(outs) == 12, name
		rows.append("\t{ { " + ", ".join(f"0x{v:08X}u" for v in ins) + " }, { "
			+ ", ".join(f"0x{v:08X}u" for v in outs) + " } },")
	return "\n".join([
		"#include <stdint.h>", "#include <stdio.h>", '#include "sgl.h"',
		"static const struct { uint32_t in[%d]; uint32_t out[12]; } cases[] = {" % count] + rows + [
		"};",
		"int main(int argc, char **argv) {",
		"\tint show = argc > 1 ? atoi(argv[1]) : 0, exact = 0, words = 0, n = sizeof(cases) / sizeof(cases[0]);",
		"\tfor (int k = 0; k < n; k++) {",
		"\t\tFIXED in[%d]; FIXED m[4][3];" % count,
		"\t\tfor (int i = 0; i < %d; i++) in[i] = (FIXED)cases[k].in[i];" % count,
		f"\t\t{call}",
		"\t\tslGetMatrix(m);",
		"\t\tint miss = 0;",
		"\t\tfor (int i = 0; i < 12; i++) miss += (uint32_t)(&m[0][0])[i] != cases[k].out[i];",
		"\t\twords += 12 - miss; exact += miss == 0;",
		"\t\tif (miss && show-- > 0) {",
		'\t\t\tprintf("case %d:", k + 1);',
		'\t\t\tfor (int i = 0; i < 12; i++) printf(" %08X/%08X", (unsigned)(&m[0][0])[i], (unsigned)cases[k].out[i]);',
		'\t\t\tprintf("\\n");',
		"\t\t}",
		"\t}",
		f'\tprintf("{name}: %d of %d cases exact, %d of %d words\\n", exact, n, words, 12 * n);',
		"\treturn exact == n ? 0 : 1;",
		"}"]) + "\n"


def build(args, folder, objects, name, math_c, exe_name):
	src = os.path.join(folder, f"{name}.c")
	open(src, "w", encoding="utf-8").write("#include <stdlib.h>\n" + program(name, read(name)))
	exe = os.path.join(folder, exe_name + (".exe" if os.name == "nt" else ""))
	cmd = [args.cc, "-std=gnu11", "-O1", "-o", exe, *host_gamemath.flags(), "-I", os.path.join(LIBSGL, "include"),
		"-I", LIBSGL, src, math_c, *objects, *host_gamemath.libraries()]
	r = subprocess.run(cmd, capture_output=True, text=True)
	if r.returncode:
		print(f"BUILD {exe_name}\n{r.stderr[-2000:]}")
		return None
	return exe


def main():
	parser = argparse.ArgumentParser()
	parser.add_argument("--cc", default=os.environ.get("CC", "cc"))
	parser.add_argument("--keep")
	parser.add_argument("--show", type=int, default=0, help="print this many differing cases per function")
	args = parser.parse_args()
	folder = args.keep or tempfile.mkdtemp(prefix="sgl-math-records-")
	os.makedirs(folder, exist_ok=True)
	bad = 0
	try:
		objects, log = host_gamemath.objects(args.cc, folder)
		if objects is None:
			print(f"BUILD gamemath\n{log}")
			return 1
		math_c = os.path.join(LIBSGL, "math.c")
		for name in CASES:
			exe = build(args, folder, objects, name, math_c, name)
			if exe is None:
				bad += 1
				continue
			r = subprocess.run([exe, str(args.show)], capture_output=True, text=True)
			print(r.stdout.strip())
			bad += r.returncode != 0
		source = open(math_c, encoding="utf-8").read()
		for number, (what, name, old, new) in enumerate(CONTROLS):
			if source.count(old) != 1:
				print(f"FAIL control {what}: its text isn't in math.c once")
				bad += 1
				continue
			changed = os.path.join(folder, f"control{number}.c")
			open(changed, "w", encoding="utf-8").write(source.replace(old, new))
			exe = build(args, folder, objects, name, changed, f"control{number}")
			if exe is None:
				bad += 1
				continue
			r = subprocess.run([exe, "0"], capture_output=True, text=True)
			print(f"control, {what} (must miss): {r.stdout.strip()}")
			bad += r.returncode != 1
		print("ok" if not bad else "FAIL")
	finally:
		if not args.keep:
			shutil.rmtree(folder, ignore_errors=True)
	return 1 if bad else 0


if __name__ == "__main__":
	sys.exit(main())
