#!/usr/bin/env python3
"""
Name:         sgl_math_records.py
Description:  libsgl's math against spec/sgl/records/ (#18, #256): every case of slInversMatrix.txt (the matrix
              loaded, inverted, read back) and slLookAt.txt (a unit matrix, then slLookAt(camera, target, angle),
              read back), run on the PC with libsgl's math.c, each matrix compared word for word.
Version:      0.1.2
Created:      28-11-2026
Modified:     08-12-2026 (0.1.2: math.c's sine is gamemath's, fix16_trig_trunc.c built on the PC, #576)
              08-12-2026 (0.1.1: math.c over gamemath's stack, built over gamemath_host on the PC, #569)
Author:       Sebastian Toyos

The cases and their words are read from spec/ at run time (the clean room, docs/cleanroom.md). math.md says
which of them its rules don't reach yet (#256): the counts printed are this side's against all of them.

    py sdk/tests/sgl_math_records.py [--cc gcc] [--keep DIR] [--show N]
"""

import argparse
import os
import shutil
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.normpath(os.path.join(HERE, "..", ".."))
RECORDS = os.path.join(ROOT, "spec", "sgl", "records")
LIBSGL = os.path.join(ROOT, "sdk", "janus", "libsgl")
# math.c's stack is gamemath's (#569): on the PC its source builds over gamemath_host's stand-ins of the SH-2 code.
GAMEMATH_HOST = os.path.join(HERE, "gamemath_host")
GAMEMATH = os.path.join(ROOT, "sdk", "janus", "libjanus", "gamemath")

# A record line: the inputs, "->", the 12 words read back. slInversMatrix's inputs are the 12 words loaded;
# slLookAt's are the camera's 3, the target's 3 and the angle.
CASES = {
	"slInversMatrix": (12, "slLoadMatrix((FIXED (*)[3])in); slInversMatrix();"),
	"slLookAt": (7, "slUnitMatrix(CURRENT); slLookAt((FIXED *)&in[0], (FIXED *)&in[3], (ANGLE)in[6]);"),
}


def read(name):
	out = []
	for line in open(os.path.join(RECORDS, f"{name}.txt"), encoding="utf-8"):
		if line.startswith("#") or "->" not in line:
			continue
		a, b = line.split("->")
		out.append(([int(w, 16) for w in a.split()], [int(w, 16) for w in b.split()]))
	return out


def program(name, cases):
	count, call = CASES[name]
	rows = []
	for ins, outs in cases:
		rows.append("\t{ { " + ", ".join(f"0x{v:08X}u" for v in ins) + " }, { "
			+ ", ".join(f"0x{v:08X}u" for v in outs) + " } },")
	return "\n".join([
		"#include <stdint.h>", "#include <stdio.h>", '#include "sgl.h"',
		"static const struct { uint32_t in[%d]; uint32_t out[12]; } cases[] = {" % count] + rows + [
		"};",
		"int main(int argc, char **argv) {",
		"\tint show = argc > 1 ? atoi(argv[1]) : 0, exact = 0, words = 0, n = sizeof(cases) / sizeof(cases[0]);",
		"\tfor (int k = 0; k < n; k++) {",
		"\t\tint32_t in[%d]; FIXED m[4][3];" % count,
		"\t\tfor (int i = 0; i < %d; i++) in[i] = (int32_t)cases[k].in[i];" % count,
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
		for name in CASES:
			src = os.path.join(folder, f"{name}.c")
			open(src, "w", encoding="utf-8").write("#include <stdlib.h>\n" + program(name, read(name)))
			exe = os.path.join(folder, name + (".exe" if os.name == "nt" else ""))
			cmd = [args.cc, "-std=c11", "-O1", "-o", exe, "-I", os.path.join(LIBSGL, "include"), "-I", LIBSGL,
				"-I", GAMEMATH_HOST, "-I", GAMEMATH, src, os.path.join(LIBSGL, "math.c"),
				os.path.join(GAMEMATH_HOST, "gamemath_host.c"), os.path.join(GAMEMATH, "fix16", "fix16_mat43_stack.c"),
				os.path.join(GAMEMATH, "fix16", "fix16_trig_trunc.c"),
				os.path.join(GAMEMATH, "fix16", "fix16_mat43_affine.c"), os.path.join(GAMEMATH, "uint64.c")]
			r = subprocess.run(cmd, capture_output=True, text=True)
			if r.returncode:
				print(f"BUILD {name}\n{r.stderr[-2000:]}")
				bad += 1
				continue
			r = subprocess.run([exe, str(args.show)], capture_output=True, text=True)
			print(r.stdout.strip())
			bad += r.returncode != 0
	finally:
		if not args.keep:
			shutil.rmtree(folder, ignore_errors=True)
	return 1 if bad else 0


if __name__ == "__main__":
	sys.exit(main())
