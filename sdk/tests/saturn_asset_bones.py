#!/usr/bin/env python3
"""
Name:         saturn_asset_bones.py
Description:  saturn_add_asset's and saturn_asset_file's FORMAT bones (#1196): a small CMake project makes a mesh of
              bones from a glTF with every option, linked into a program and as a disc's file, and each is byte for byte
              what satasset makes by hand with its flags; an edit of the glTF, or of the buffer the glTF names, makes
              both again, and nothing else does; a word that isn't the format's stops the configure, by name.
Version:      0.1.0
Created:      29-12-2026
Modified:     29-12-2026
Author:       Sebastian Toyos

Why no Saturn toolchain: what is tested is the CMake that calls satasset. The program is marked as one of the PC
(SATURN_HOST_PROGRAM) and only the conversion's outputs are built, never compiled; satasset_bones.py compiles and draws
what satasset writes.

    py sdk/tests/saturn_asset_bones.py <satasset> [--cc gcc] [--module <saturn_asset.cmake>] [--keep DIR]

--module runs the same over another saturn_asset.cmake, for the control: the one before #1196 fails at the configure.
It needs cmake and ninja on PATH.
"""

import argparse
import base64
import json
import os
import struct
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import satasset_bones

SDK = Path(__file__).resolve().parent.parent

# Every option of the format as CMake's words and as satasset's flags. No value is satasset's default, and the two
# animations go in the other order from the glTF's, so a word that didn't arrive changes the output or the command line.
WORDS = 'SCALE 80 RATE 20 STEP 2 ANIMATION "{1}" ANIMATION "{0}" DARKEST 6 LOST 0.5 SHAPE_MATERIAL face3 5 face4 7 WARP 1'
FLAGS = ["--scale", "80", "--rate", "20", "--step", "2", "--animation", "{1}", "--animation", "{0}", "--darkest", "6",
	"--lost", "0.5", "--shape", "face3", "5", "--shape", "face4", "7", "--warp", "1"]

# Words of other formats with FORMAT bones, and bones' with another: what each must say
REFUSED = [("bones", "NO_FLIP", "NO_FLIP is not"), ("bones", "CELL 8", "CELL is not"), ("bones", "FRAME 8x8", "FRAME is not"),
	("bones", "SORT SORT_TYPE_MIN", "SORT is not"), ("bones", "OPTIMIZE none", "OPTIMIZE is not"),
	("bones", "LOSS -30", "LOSS is not"), ("bones", "VIEW a.view", "VIEW is not"), ("bones", "FRAMES a.obj", "FRAMES is not"),
	("bones", "ANIMATION_FRAMES 4", "ANIMATION_FRAMES is not"), ("bones", "MAX_FACES 4", "MAX_FACES is not"),
	("bones", "SORT_MATERIAL face0 SORT_TYPE_MIN", "SORT_MATERIAL is not"), ("bones", "SCALE", "SCALE takes a value"),
	("bones", "SHAPE_MATERIAL face0", "SHAPE_MATERIAL takes pairs"), ("mesh", "SCALE 2", "SCALE is for FORMAT bones"),
	("mesh", "STEP 2", "STEP is for FORMAT bones"), ("mesh", "DARKEST 6", "DARKEST is for FORMAT bones"),
	("mesh", "LOST 0.5", "LOST is for FORMAT bones"), ("mesh", "SHAPE_MATERIAL face0 1", "SHAPE_MATERIAL is for FORMAT bones"),
	("mesh", "ANIMATION a ANIMATION b", "ANIMATION goes once")]


def project_write(folder, module, add, disc_words):
	lines = ["cmake_minimum_required(VERSION 3.21)", "project(bones C)", 'include("%s")' % module.as_posix(),
		"file(WRITE \"${CMAKE_BINARY_DIR}/empty.c\" \"\")", "add_library(game STATIC \"${CMAKE_BINARY_DIR}/empty.c\")",
		"set_target_properties(game PROPERTIES SATURN_HOST_PROGRAM ON)", add]
	if disc_words is not None:
		lines += ["saturn_asset_file(file figure.gltf NAME FIGURE.BON FORMAT bones SYMBOL figure_disc %s)" % disc_words,
			"add_custom_target(files DEPENDS \"${file}\")"]
	(folder / "CMakeLists.txt").write_text("\n".join(lines) + "\n")


def run(cmd, cwd=None):
	r = subprocess.run(cmd, cwd=cwd, capture_output=True, text=True)
	return r.returncode, r.stdout + r.stderr


def main():
	parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
	parser.add_argument("satasset")
	parser.add_argument("--cc", default="gcc")
	parser.add_argument("--module", default=str(SDK / "cmake" / "saturn_asset.cmake"))
	parser.add_argument("--keep", help="leave what is made in this folder")
	args = parser.parse_args()
	satasset = Path(args.satasset).resolve()
	module = Path(args.module).resolve()
	cmake = os.environ.get("CMAKE") or "cmake"
	failed = []

	with tempfile.TemporaryDirectory() as temporary:
		base = Path(args.keep or temporary).resolve()
		project, build, hand = base / "project", base / "build", base / "hand"
		for folder in (project, hand):
			folder.mkdir(parents=True, exist_ok=True)

		# The figure's buffer in a file of its own, which only the depfile tells the build of
		gltf = project / "figure.gltf"
		satasset_bones.gltf_write(satasset_bones.Figure(), gltf)
		model = json.loads(gltf.read_text())
		binary = project / "figure.bin"
		binary.write_bytes(base64.b64decode(model["buffers"][0]["uri"].split(",", 1)[1]))
		model["buffers"][0]["uri"] = binary.name
		gltf.write_text(json.dumps(model))
		names = [a["name"] for a in model["animations"]]
		words = WORDS.format(*names)
		flags = [f.format(*names) for f in FLAGS]

		configure = [cmake, "-S", str(project), "-B", str(build), "-G", "Ninja", "-DCMAKE_C_COMPILER=" + args.cc,
			"-DSATURN_SATASSET=" + satasset.as_posix()]
		project_write(project, module, "saturn_add_asset(game figure.gltf FORMAT bones %s)" % words, words)
		code, said = run(configure)
		if code:
			print("FAIL: configure: " + said[-1500:])
			return 1
		targets = ["game.assets/figure.c", "game.assets/figure.h", "files"]
		made = [build / "game.assets" / "figure.c", build / "game.assets" / "figure.h",
			build / "asset_files" / "FIGURE.BON", build / "asset_files" / "figure_disc.h"]

		def built(when):
			code, said = run([cmake, "--build", str(build), "--target", *targets])
			if code:
				raise SystemExit("FAIL: build %s: %s" % (when, said[-1500:]))
			return said

		def by_hand():
			"""The four files as satasset makes them with the flags written out."""
			for disc, out, header, symbol in ((False, "figure.c", "figure.h", "figure"),
					(True, "FIGURE.BON", "figure_disc.h", "figure_disc")):
				code, said = run([str(satasset), *(["--disc"] if disc else []), "bones", str(gltf), str(hand / out),
					str(hand / header), symbol, *flags])
				if code:
					raise SystemExit("FAIL: satasset by hand: " + said)
			return [(hand / path.name).read_bytes() for path in made]

		def same(when):
			expected = by_hand()
			got = [path.read_bytes() for path in made]
			for path, a, b in zip(made, got, expected):
				if a != b:
					failed.append("%s: %s is not satasset's (%d bytes, %d by hand)" % (when, path.name, len(a), len(b)))
			return got

		built("first")
		first = same("first")

		# Every option is on both command lines: LOST and WARP change nothing of this figure's bytes
		code, said = run([cmake, "--build", str(build), "--target", *targets, "--", "-t", "commands"])
		commands = [line for line in said.splitlines() if " bones " in line and "figure.gltf" in line]
		if len(commands) != 2:
			failed.append("%d conversion commands, not 2: %s" % (len(commands), said[-600:]))
		for line in commands:
			plain = " ".join(line.replace('"', "").split())
			for option in (" " + " ".join(flags)).split(" --")[1:]:
				if "--%s " % option not in plain + " ":
					failed.append("--%s isn't on the command: %s" % (option, plain[-600:]))

		if "no work to do" not in built("with nothing changed"):
			failed.append("built again with nothing changed")

		# The glTF: a face's colour
		model["materials"][2]["pbrMetallicRoughness"]["baseColorFactor"] = [1.0, 0.0, 1.0, 1.0]
		gltf.write_text(json.dumps(model))
		built("after the glTF")
		second = same("after the glTF")
		for path, a, b in zip(made, first, second):
			if path.suffix in (".c", ".BON") and a == b:
				failed.append("%s: the glTF's change didn't reach it" % path.name)

		# The buffer the glTF names: the first point of its first face
		data = bytearray(binary.read_bytes())
		struct.pack_into("<f", data, 0, struct.unpack_from("<f", data, 0)[0] - 0.05)
		binary.write_bytes(bytes(data))
		built("after the buffer")
		third = same("after the buffer")
		for path, a, b in zip(made, second, third):
			if path.suffix in (".c", ".BON") and a == b:
				failed.append("%s: the buffer's change didn't reach it" % path.name)
		print("linked and as a disc's file: %d options, the glTF's change and its buffer's" % (len(flags) // 2))

		def refused(number_case):
			number, (kind, extra, expected) = number_case
			folder = base / ("refused%d" % number)
			folder.mkdir(exist_ok=True)
			satasset_bones.gltf_write(satasset_bones.Figure(), folder / "figure.gltf")
			project_write(folder, module, "saturn_add_asset(game figure.gltf FORMAT %s %s)" % (kind, extra), None)
			code, said = run([cmake, "-S", str(folder), "-B", str(folder / "build"), "-G", "Ninja",
				"-DCMAKE_C_COMPILER=" + args.cc, "-DSATURN_SATASSET=" + satasset.as_posix()])
			if code == 0 or expected not in " ".join(said.split()):
				return "FORMAT %s %s: exit %d, and no '%s': %s" % (kind, extra, code, expected, said[-400:])
			return None

		with ThreadPoolExecutor(8) as pool:
			answers = [a for a in pool.map(refused, enumerate(REFUSED)) if a]
		print("refused by name: %d of %d" % (len(REFUSED) - len(answers), len(REFUSED)))
		failed += answers

	for f in failed:
		print("FAIL: " + f)
	if not failed:
		print("ok saturn_asset_bones")
	return 1 if failed else 0


if __name__ == "__main__":
	sys.exit(main())
