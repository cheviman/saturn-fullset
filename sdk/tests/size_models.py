#!/usr/bin/env python3
"""
Name:         size_models.py
Description:  satsym size's memories for a model (#1200): a mesh of bones and three meshes (flat, lit by a lamp, with a picture of 256 colours), each linked and as a file for the disc, have in VDP1 VRAM and in
              color RAM the bytes satasset's header gives their arrays, and a budget one byte under fails.
Version:      0.1.1
Created:      29-12-2026
Modified:     29-12-2026 (0.1.1: the compiler where doc_examples.py finds it)
Author:       Sebastian Toyos

Why no Janus: what is tested is the tool. A linked asset is an object of the SH-2's compiler with a symbol of each
array's name and size, which is all satsym reads of one; size_report.py measures whole programs.

    py sdk/tests/size_models.py <satasset> <satsym> [--cc sh2eb-elf-gcc] [--keep DIR]

The compiler is the one of SATURN_TOOLCHAIN when it is set, then ~/.local/x-tools/sh2eb-elf's, then PATH's.
A satsym from before #1200 fails it.
"""

import argparse
import os
import re
import subprocess
import sys
import tempfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import satasset_bones

# Where the program puts each array that doesn't stay in work RAM (mic3d/bones.h, and the mesh's header)
MEMORIES = {
	"bones": {"characters": "VDP1_VRAM", "colors": "COLOR_RAM", "palettes": "COLOR_RAM"},
	"mesh": {"characters": "VDP1_VRAM", "gourauds": "VDP1_VRAM", "palette": "COLOR_RAM"},
}

QUAD = "v 0 0 0{0}\nv 1 0 0{1}\nv 1 1 0{2}\nv 0 1 0{3}\n"


def models_write(folder):
	"""The sources, and of each: its name, format, source, satasset's options and the arrays it must have."""
	satasset_bones.gltf_write(satasset_bones.Figure(), folder / "figure.gltf")
	(folder / "flat.obj").write_text(QUAD.format("", "", "", "") + "f 1 2 3 4\n")
	(folder / "lit.obj").write_text(QUAD.format("", "", "", "") + "f 1 2 3 4\n")
	(folder / "lit.lamps").write_text("ambient 0.2 0.2 0.2\nlamp 0.2 0.2 1 1 1 1 4\n")
	(folder / "picture.png").write_bytes(satasset_bones.png(8, 8, lambda x, y: (32 * x, 32 * y, 128)))
	(folder / "bank.mtl").write_text("newmtl wall\nKd 1 1 1\nmap_Kd picture.png\n")
	(folder / "bank.obj").write_text("mtllib bank.mtl\n" + QUAD.format("", "", "", "")
		+ "vt 0 0\nvt 1 0\nvt 1 1\nvt 0 1\nusemtl wall\nf 1/1 2/2 3/3 4/4\n")
	return [("figure", "bones", "figure.gltf", [], {"characters", "colors", "palettes"}),
		("flat", "mesh", "flat.obj", [], set()),
		("lit", "mesh", "lit.obj", ["--lamps", folder / "lit.lamps"], {"gourauds"}),
		("bank", "mesh", "bank.obj", ["--colors", "256"], {"characters", "palette"})]


def run(cmd):
	r = subprocess.run([str(c) for c in cmd], capture_output=True, text=True)
	return r.returncode, r.stdout + r.stderr


def made(cmd):
	code, said = run(cmd)
	if code:
		raise SystemExit("FAIL: %s: %s" % (Path(cmd[0]).name, said[-800:]))
	return said


def main():
	parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
	parser.add_argument("satasset")
	parser.add_argument("satsym")
	toolchain = Path(os.environ.get("SATURN_TOOLCHAIN") or Path.home() / ".local" / "x-tools" / "sh2eb-elf")
	parser.add_argument("--cc", default=str(toolchain / "bin" / "sh2eb-elf-gcc") if toolchain.is_dir() else "sh2eb-elf-gcc")
	parser.add_argument("--keep", help="leave what is made in this folder")
	args = parser.parse_args()
	satasset, satsym = Path(args.satasset).resolve(), Path(args.satsym).resolve()
	failed = []

	with tempfile.TemporaryDirectory() as temporary:
		folder = Path(args.keep or temporary).resolve()
		folder.mkdir(parents=True, exist_ok=True)

		def elf(name, symbols):
			source = folder / (name + ".c")
			source.write_text("".join("unsigned char %s[%d] = { 1 };\n" % s for s in symbols.items()) or "int none;\n")
			made([args.cc, "-c", source, "-o", folder / (name + ".elf")])
			return folder / (name + ".elf")

		for symbol, kind, source, options, arrays in models_write(folder):
			out = folder / symbol
			out.mkdir(exist_ok=True)
			header = out / "file.h"
			made([satasset, "--disc", kind, folder / source, out / "file.bin", header, symbol, *options])
			made([satasset, kind, folder / source, out / "linked.c", out / "linked.h", symbol, *options])
			sizes = {m.lower(): int(n) for m, n in re.findall(r"(?m)^#define %s_(\w+)_SIZE (\d+)\b" % symbol.upper(),
				header.read_text())}
			defined = set(re.findall(r"(?m)^(?:const )?\w+ %s_(\w+)\[" % symbol, (out / "linked.c").read_text()))
			placed = set(MEMORIES[kind]) & defined
			if placed != arrays or not arrays <= set(sizes):
				failed.append("%s: satasset writes %s for its memories, not %s: the test is of nothing" % (symbol, placed, arrays))
				continue

			# Linked: every array the C defines, and the struct that names them
			symbols = {"%s_%s" % (symbol, a): sizes.get(a, 4) for a in defined}
			symbols[symbol] = 4
			cases = [("linked", elf(symbol, symbols), "asset\t%s\t%s" % (kind, symbol)),
				("file", elf("empty", {}), "file\t%s\t%s\t%s" % (kind, symbol, header.as_posix()))]
			for how, program, line in cases:
				manifest = out / (how + ".txt")
				manifest.write_text(line + "\n")
				want = {(MEMORIES[kind][a], "%s_%s" % (symbol, a)): sizes[a] for a in arrays}
				code, said = run([satsym, "size", program, "--assets", manifest, "--tsv"])
				if code:
					failed.append("%s, %s: satsym: %s" % (symbol, how, said.strip()))
					continue
				got = {(m, n): int(size) for m, size, n, _ in (l.split("\t") for l in said.splitlines())
					if m in ("VDP1_VRAM", "VDP2_VRAM", "COLOR_RAM", "SOUND_RAM")}
				if got != want:
					failed.append("%s, %s: the report has %s, not %s" % (symbol, how, got, want))
				_, text = run([satsym, "size", program, "--assets", manifest])
				if "Not counted" in text:
					failed.append("%s, %s: %s" % (symbol, how, text[text.index("Not counted"):].splitlines()[0]))
				# What saturn_budget() asks: each memory at its size passes, one byte under fails
				for memory in sorted({m for m, _ in want}):
					total = sum(size for (m, _), size in want.items() if m == memory)
					for budget, fails in ((total, False), (total - 1, True)):
						code, said = run([satsym, "size", program, "--assets", manifest, "--budget", "%s=%d" % (memory, budget)])
						if (code != 0) != fails or ("over its budget" in said) != fails:
							failed.append("%s, %s: a budget of %d for %d bytes of %s exits %d" % (symbol, how, budget, total,
								memory, code))
				print("%s, %s: %s" % (symbol, how, ", ".join("%s %d in %s" % (n, size, m)
					for (m, n), size in sorted(want.items())) or "nothing out of work RAM"))

		# A model the program holds nothing of is still said
		manifest = folder / "unused.txt"
		manifest.write_text("asset\tbones\tfigure\n")
		code, text = run([satsym, "size", elf("empty", {}), "--assets", manifest])
		if code or "figure_characters" not in text or "Not counted" not in text:
			failed.append("a model nothing holds isn't said: " + text[-400:])

	for f in failed:
		print("FAIL: " + f)
	if not failed:
		print("ok size_models")
	return 1 if failed else 0


if __name__ == "__main__":
	sys.exit(main())
