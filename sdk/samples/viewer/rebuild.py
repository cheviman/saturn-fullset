#!/usr/bin/env python3
# Name:         rebuild.py
# Description:  #86's check: changing the model viewer's model (model.obj) or its texture (model.png) and
#               building changes the disc with no manual step, and the viewer then shows the change. It is
#               the viewer's version of sdk/tests/asset_rebuild.py: saturn_add_asset converts a source asset
#               again when it changes, and a no-op build converts nothing. The project is configured and
#               built the way sdk/tests/relink.py does, against the repository's own build of the sdk read
#               from its CMakeCache.txt, so the sample is tested as the repository's sdk builds it.
# Version:      0.2.0
# Created:      21-11-2026
# Modified:     26-11-2026
# Author:       Sebastian Toyos
#
#               The reference is this script's own: the vertex it writes into model.obj and the colour it
#               writes into model.png, never satasset's converted output. What A.BIN must hold is computed
#               from those bytes here, so a change in the conversion or in the packing is caught.
#
# Usage: py sdk/samples/viewer/rebuild.py <repository's build of the sdk> [--keep <folder>] [--control stale]
#        [--frame [--emulator native|htmlsaturn|<path>] [--bios us|eur|jp|path] [--bios-dir <dir>] [--config <ini>]]

import argparse
import os
import shutil
import struct
import subprocess
import sys
import tempfile
from pathlib import Path


# The sample's own files: main.c draws model.obj with libmic3d, view.h holds its camera, and model.obj,
# model.mtl and model.png are what satasset's mesh format converts. Copying exactly these keeps the test to
# the sample's inputs.
SAMPLE_FILES = ("main.c", "view.h", "model.obj", "model.mtl", "model.png")

# model.obj's vertex 7, the top back right corner, moved out along x and down along y. viewer.py's around
# case draws the top and the right side, both on it, so its frame check sees the move; the start and around
# views stay decidable with it (every corner at least 0.16 of a pixel from a whole one, worked out with
# projection.py; moving it up to y 44.5 left the top face edge-on in start, where the back face test can't be
# decided). The values are exact in 16.16 fixed point, so the expected bytes are not a rounding of a float.
VERTEX_OLD = "v 31.5 31.5 -32"
VERTEX_NEW = "v 34.25 25.25 -32"

# model.png's front picture fill, at (FILL_X, FILL_Y). The left half of the picture is the front face's
# picture; the fill is 52 texels wide on most rows, so a run of FILL_RUN texels of one colour is inside the
# character the face samples.
FILL_X = 32
FILL_Y = 32
FILL_NEW_5 = (4, 28, 12)
FILL_RUN = 32

# saturn_add_asset's COMMENT for the sample's mesh (sdk/cmake/saturn.cmake): the line a build prints when it
# converts model.obj or model.png again. A build that does not print it did not convert.
CONVERT_LINE = "Asset model (mesh) of viewer"

# The cache entries relink.py copies into the configure line, so the project is configured as the
# repository's sdk was: its generator's program, its build type, its toolchain and its submodule settings.
CACHE_SETTINGS = ("CMAKE_MAKE_PROGRAM", "CMAKE_BUILD_TYPE", "SATURN_HOST_TOOLS", "SATURN_TOOLCHAIN",
	"LIBJANUS_DEBUG_RELEASE", "LIBYAUL_IP_DIR")


def read_cache(cache):
	"""The entries of a CMakeCache.txt as a dict, skipping comment lines."""
	entries = {}
	for line in cache.read_text(encoding="utf-8", errors="replace").splitlines():
		if line.startswith("#") or line.startswith("//"):
			continue
		if "=" not in line or ":" not in line.split("=", 1)[0]:
			continue
		name, value = line.split("=", 1)
		entries[name.split(":", 1)[0]] = value
	return entries


def run(cmd, cwd):
	"""Runs cmd in cwd and returns its output, or None after printing the failure."""
	r = subprocess.run(cmd, cwd=cwd, capture_output=True, text=True)
	if r.returncode:
		import buildlog  # sdk/tests, which main() puts on sys.path before anything runs
		print(buildlog.command_failure(cmd, r))
		return None
	return r.stdout


def fix16(value):
	"""The value in 16.16 fixed point, as satasset writes it (tools/asset: fix16_vec3_t)."""
	return int(round(value * 65536))


def vertex_bytes(line):
	"""The 12 bytes satasset writes for a vertex: its x, y, z as fix16, big-endian. The vertex appears once
	for each face corner that uses it, so its bytes appear that many times in A.BIN."""
	x, y, z = (float(p) for p in line.split()[1:4])
	return struct.pack(">iii", fix16(x), fix16(y), fix16(z))


def colour_word(r5, g5, b5):
	"""The VDP1 colour word: the priority bit set, then the 5-bit channels (VDP1 User's Manual, CMDCOLR)."""
	return 0x8000 | (b5 << 10) | (g5 << 5) | r5


def colour_run(r5, g5, b5):
	"""FILL_RUN words of one colour, packed ">H" each: a run of texels inside the character."""
	return struct.pack(">%dH" % FILL_RUN, *([colour_word(r5, g5, b5)] * FILL_RUN))


def main():
	parser = argparse.ArgumentParser(
		description="Changing the viewer's model or picture and building changes the disc, and the viewer shows it.")
	parser.add_argument("build", help="the repository's build of the sdk (its CMakeCache.txt)")
	parser.add_argument("--keep", type=Path, default=None, help="keep the project in this folder")
	parser.add_argument("--control", choices=("stale",), default=None,
		help="stale: change the sources but skip the builds, so the test must fail at the A.BIN check")
	parser.add_argument("--frame", action="store_true",
		help="also check the frame with viewer.py, on the emulator these options and emulator.ini choose")
	sys.path.insert(0, str(Path(__file__).resolve().parent.parent.parent / "tests"))
	import chipcheck
	chipcheck.add_emulator_args(parser)
	args = parser.parse_args()

	build = Path(args.build).resolve()
	cache = build / "CMakeCache.txt"
	if not cache.is_file():
		print(f"not found: {cache}")
		return 1
	entries = read_cache(cache)

	# The sdk folder comes from the build's own cache, never from this file's location.
	for name in ("CMAKE_HOME_DIRECTORY", "CMAKE_TOOLCHAIN_FILE", "CMAKE_GENERATOR", "LIBYAUL_IP_DIR"):
		if not entries.get(name):
			print(f"FAIL: {name} not in CMakeCache.txt")
			return 1
	# The no-op step reads ninja's own "no work to do." line; another generator's silence is not the same.
	if entries["CMAKE_GENERATOR"] != "Ninja":
		print(f"FAIL: CMAKE_GENERATOR is {entries['CMAKE_GENERATOR']}, not Ninja (the no-op check reads ninja's output)")
		return 1
	sdk = Path(entries["CMAKE_HOME_DIRECTORY"])
	sample = sdk / "samples" / "viewer"
	for name in SAMPLE_FILES:
		if not (sample / name).is_file():
			print(f"not found: {sample / name}")
			return 1
	# The cmake to run is the one that configured the reference (its CMAKE_COMMAND): the first cmake on PATH
	# may be another one, such as an MSYS2 cmake that can't read Windows paths.
	cmake = os.environ.get("CMAKE") or entries.get("CMAKE_COMMAND") or "cmake"

	# The picture reader and the PNG writer come from the sdk, as sdk/tests/model/model.py takes them: the
	# same code the sample's own tests use, so the picture this script writes is one they can read.
	sys.path.insert(0, str(sdk / "samples" / "asset"))
	sys.path.insert(0, str(sdk / "tests"))
	import chipcheck
	import make_expected

	base = args.keep.resolve() if args.keep else Path(tempfile.mkdtemp(prefix="janus-viewer-"))
	base.mkdir(parents=True, exist_ok=True)
	game = base / "game"
	if game.exists():
		print(f"{game} already exists")
		return 1
	try:
		game.mkdir()
		for name in SAMPLE_FILES:
			shutil.copyfile(sample / name, game / name)

		# The sample's own CMakeLists.txt is appended as it is: its saturn_add_disc and saturn_add_asset are
		# what is tested, not a copy of them written here.
		(game / "CMakeLists.txt").write_text(
			"cmake_minimum_required(VERSION 3.21)\n"
			"project(game LANGUAGES C CXX ASM)\n"
			f'add_subdirectory("{sdk.as_posix()}" sdk)\n'
			+ (sample / "CMakeLists.txt").read_text(encoding="utf-8"),
			encoding="utf-8")

		# Configured as the reference was: its generator, toolchain and the settings it carries.
		configure = [cmake, "-S", str(game), "-B", str(game / "build"),
			"-G", entries["CMAKE_GENERATOR"],
			"--toolchain", entries["CMAKE_TOOLCHAIN_FILE"],
			"-DSATURN_BUILD_SAMPLES=OFF",
			"-DSATURN_BUILD_TESTS=OFF"]
		for name in CACHE_SETTINGS:
			if entries.get(name):
				configure.append(f"-D{name}={entries[name]}")
		if run(configure, base) is None:
			return 1
		print("rebuild: configured")

		a_bin = game / "build" / "viewer.cd" / "A.BIN"

		def build():
			# The whole build: the disc and its asset, nothing else is a target of the test.
			return run([cmake, "--build", str(game / "build")], base)

		# First build. What A.BIN holds now is the reference every later step compares against.
		if build() is None:
			return 1
		if not a_bin.is_file():
			print(f"FAIL: {a_bin} was not built")
			return 1

		old_vertex = vertex_bytes(VERTEX_OLD)
		new_vertex = vertex_bytes(VERTEX_NEW)
		width, height, rows = make_expected.read_png(game / "model.png")
		fill_old = rows[FILL_Y][FILL_X]
		fill_old_5 = (fill_old[0] >> 3, fill_old[1] >> 3, fill_old[2] >> 3)
		old_run = colour_run(*fill_old_5)
		new_run = colour_run(*FILL_NEW_5)

		got = a_bin.read_bytes()
		old_count = got.count(old_vertex)
		if old_count < 1:
			print("FAIL: VERTEX_OLD's bytes are not in A.BIN")
			return 1
		if new_vertex in got:
			print("FAIL: VERTEX_NEW's bytes are already in A.BIN")
			return 1
		if old_run not in got:
			print("FAIL: FILL_OLD's run is not in A.BIN")
			return 1
		if new_run in got:
			print("FAIL: FILL_NEW's run is already in A.BIN")
			return 1
		print("rebuild: A.BIN holds the source model and picture")

		# The model: one vertex moved, so the two faces it is on change and nothing else does.
		model_obj = game / "model.obj"
		text = model_obj.read_text(encoding="utf-8")
		count = text.count(VERTEX_OLD)
		if count != 1:
			print(f"FAIL: VERTEX_OLD appears {count} times in model.obj, not once")
			return 1
		model_obj.write_text(text.replace(VERTEX_OLD, VERTEX_NEW, 1), encoding="utf-8")

		if args.control == "stale":
			print("rebuild: control: the builds after the changes are skipped")
		else:
			out = build()
			if out is None:
				return 1
			if CONVERT_LINE not in out:
				print("FAIL: the build did not convert model.obj again")
				return 1
		got = a_bin.read_bytes()
		# The vertex is on the same corners as before, so its bytes appear as many times as the old one's.
		if got.count(new_vertex) != old_count or old_vertex in got:
			print("FAIL: A.BIN does not follow model.obj")
			return 1
		print("rebuild: A.BIN follows the changed model.obj")

		# The picture: the front picture's fill becomes FILL_NEW in the left half, so the character's run of
		# that colour changes and the texels the face samples are the new ones.
		width, height, rows = make_expected.read_png(game / "model.png")
		fill_new_8 = tuple(c << 3 for c in FILL_NEW_5)
		changed = 0
		rows_5 = []
		for row in rows:
			row_5 = []
			for x, (r, g, b, a) in enumerate(row):
				if x < width // 2 and (r, g, b) == fill_old[:3]:
					r, g, b = fill_new_8
					changed += 1
				# chipcheck.write_png takes 5-bit channels: value << 3 in the file, >> 3 when read back.
				row_5.append((r >> 3, g >> 3, b >> 3))
			rows_5.append(row_5)
		if not changed:
			print("FAIL: FILL_OLD was not found in the left half of model.png")
			return 1
		chipcheck.write_png(game / "model.png", rows_5)

		if args.control != "stale":
			out = build()
			if out is None:
				return 1
			if CONVERT_LINE not in out:
				print("FAIL: the build did not convert model.png again")
				return 1
		got = a_bin.read_bytes()
		if new_run not in got or old_run in got:
			print("FAIL: A.BIN does not follow model.png")
			return 1
		print("rebuild: A.BIN follows the changed model.png")

		# Nothing changed since the last build, so the asset's rule must not convert again and A.BIN must be
		# byte for byte the same.
		before = a_bin.read_bytes()
		out = build()
		if out is None:
			return 1
		if "ninja: no work to do." not in out:
			print("FAIL: a no-op build converted again")
			return 1
		if a_bin.read_bytes() != before:
			print("FAIL: a no-op build converted again")
			return 1
		print("rebuild: no-op build does not re-convert")

		if args.frame:
			cmd = [sys.executable, str(sample / "viewer.py"), str(game / "build" / "viewer.cue"),
				"--obj", str(game / "model.obj"),
				"--view", str(game / "view.h"),
				"--case", "start", "--case", "around",
				"--out", str(base / "viewer")]
			for option, value in (("--emulator", args.emulator), ("--config", args.config), ("--bios", args.bios),
					("--bios-dir", args.bios_dir)):
				if value:
					cmd += [option, value]
			# viewer.py checks the start case's front face pixel by pixel against the picture and around
			# draws the moved vertex, so a 0 means the frame shows both changes.
			out = run(cmd, base)
			if out is None:
				print("FAIL: the viewer does not show the changed model and picture")
				return 1
			print(out)
			print("rebuild: the viewer shows the changed model and picture")
		else:
			print("rebuild: the frame check skipped (no --frame)")

		if args.keep:
			print(f"the project: {game}")
		print("rebuild: passed")
		return 0
	finally:
		if not args.keep:
			shutil.rmtree(base, ignore_errors=True)


if __name__ == "__main__":
	sys.exit(main())
