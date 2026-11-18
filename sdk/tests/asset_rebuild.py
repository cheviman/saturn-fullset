#!/usr/bin/env python3
"""
Name:         asset_rebuild.py
Description:  Changing a source asset and building converts it again with no manual step (#33): a project made
              by an installed Janus's janus new gets a PNG through saturn_add_asset, and its A.BIN follows the
              PNG.
Version:      0.1.0
Created:      18-11-2026
Modified:     18-11-2026
Author:       Sebastian Toyos

Why the pixels are written by this script: the expected bytes are computed from the RGBA values here, not from
satasset's output, so a change in the conversion or in the packing is caught by the byte comparison against A.BIN.

    py sdk/tests/asset_rebuild.py <installed Janus> [--keep <folder>]

The toolchain is found as a project finds it: beside Janus, or from SATURN_TOOLCHAIN in the environment.
CMAKE in the environment picks the cmake to run (default: the one on PATH).
"""

import os
import shutil
import struct
import subprocess
import sys
import tempfile
import zlib
from pathlib import Path


INCLUDE_ANCHOR = "#include <janus.h>"
MAIN_ANCHOR = "void\nmain(void)\n{\n"


def run(cmd, cwd):
	"""Runs cmd in cwd and returns its output, or None after printing the failure."""
	r = subprocess.run(cmd, cwd=cwd, capture_output=True, text=True)
	if r.returncode:
		print(f"FAIL: {' '.join(cmd)} (exit {r.returncode})\n{r.stdout[-4000:]}\n{r.stderr[-4000:]}")
		return None
	return r.stdout


def main():
	args = sys.argv[1:]
	keep = None
	if "--keep" in args:
		i = args.index("--keep")
		if i + 1 >= len(args):
			print("--keep needs a folder")
			return 2
		keep = Path(args[i + 1]).resolve()
		del args[i:i + 2]
	if len(args) != 1:
		print(f"usage: {sys.argv[0]} <installed Janus> [--keep <folder>]")
		return 2

	prefix = Path(args[0]).resolve()
	janus = prefix / "bin" / ("janus.exe" if os.name == "nt" else "janus")
	cmake = os.environ.get("CMAKE", "cmake")
	if not janus.is_file():
		print(f"not found: {janus}")
		return 1

	base = keep if keep else Path(tempfile.mkdtemp(prefix="janus-asset-"))
	base.mkdir(parents=True, exist_ok=True)
	project = base / "newgame"
	if project.exists():
		print(f"{project} already exists")
		return 1
	try:
		if run([str(janus), "new", str(project)], base) is None:
			return 1

		cmake_lists = project / "CMakeLists.txt"
		cmake_lists.write_text(cmake_lists.read_text(encoding="utf-8") + "\nsaturn_add_asset(newgame art.png FORMAT rgb555)\n",
			encoding="utf-8")

		# The template's program is hello's main.c. A volatile store of the array's address keeps it whole:
		# neither LTO nor --gc-sections can drop what the program may read.
		main_c = project / "main.c"
		main_text = main_c.read_text(encoding="utf-8")
		for anchor, replacement in ((INCLUDE_ANCHOR, INCLUDE_ANCHOR + '\n#include "art.h"'),
				(MAIN_ANCHOR, "static const uint16_t *volatile asset_keep;\n\n" + MAIN_ANCHOR + "\tasset_keep = art;\n\n")):
			if anchor not in main_text:
				print(f"FAIL: {anchor!r} not found in the template's main.c")
				return 1
			main_text = main_text.replace(anchor, replacement, 1)
		main_c.write_text(main_text, encoding="utf-8")

		PIXELS_A = [
			[(255, 0, 0, 255), (0, 255, 0, 255), (0, 0, 255, 255), (255, 255, 255, 255)],
			[(15, 31, 47, 255), (200, 100, 7, 255), (0, 0, 0, 0), (128, 64, 32, 255)]
		]
		PIXELS_B = [
			[(0, 255, 255, 255), (255, 0, 255, 255), (255, 255, 0, 255), (64, 64, 64, 255)],
			[(7, 7, 7, 255), (33, 66, 99, 255), (250, 5, 125, 255), (90, 180, 45, 255)]
		]

		def word(r, g, b, a):
			if a < 128:
				return 0x0000
			return 0x8000 | ((b >> 3) << 10) | ((g >> 3) << 5) | (r >> 3)

		def expected_bytes(pixels):
			words = [word(r, g, b, a) for row in pixels for (r, g, b, a) in row]
			return struct.pack(">%dH" % len(words), *words)

		def write_png(path, pixels):
			height = len(pixels)
			width = len(pixels[0])
			raw = b""
			for row in pixels:
				raw += b"\x00"
				for (r, g, b, a) in row:
					raw += struct.pack("BBBB", r, g, b, a)
			compressed = zlib.compress(raw)
			def chunk(ctype, data):
				c = ctype + data
				crc = zlib.crc32(c) & 0xffffffff
				return struct.pack(">I", len(data)) + c + struct.pack(">I", crc)
			png = b"\x89PNG\r\n\x1a\n"
			png += chunk(b"IHDR", struct.pack(">IIBBBBB", width, height, 8, 6, 0, 0, 0))
			png += chunk(b"IDAT", compressed)
			png += chunk(b"IEND", b"")
			path.write_bytes(png)

		art_png = project / "art.png"
		write_png(art_png, PIXELS_A)

		if run([cmake, "--preset", "saturn"], project) is None:
			return 1
		print("asset_rebuild: configured")

		out = run([cmake, "--build", "--preset", "saturn"], project)
		if out is None:
			return 1

		out_bin = project / "build" / "saturn" / "newgame.cd" / "A.BIN"
		if not out_bin.is_file():
			print(f"FAIL: {out_bin} was not built")
			return 1
		got = out_bin.read_bytes()
		want_a = expected_bytes(PIXELS_A)
		if want_a not in got:
			print("FAIL: expected_bytes(A) not found in A.BIN")
			return 1
		print("asset_rebuild: A.BIN contains the converted art A")

		write_png(art_png, PIXELS_B)
		out = run([cmake, "--build", "--preset", "saturn"], project)
		if out is None:
			return 1
		if "Asset art (rgb555) of newgame" not in out:
			print("FAIL: the second build did not convert art.png")
			return 1
		got2 = out_bin.read_bytes()
		if got2 == got:
			print("FAIL: A.BIN did not change after updating art.png")
			return 1
		want_b = expected_bytes(PIXELS_B)
		if want_b not in got2:
			print("FAIL: expected_bytes(B) not found in A.BIN after rebuild")
			return 1
		if want_a in got2:
			print("FAIL: expected_bytes(A) is still in A.BIN after rebuild")
			return 1
		print("asset_rebuild: A.BIN follows the changed art B")

		out = run([cmake, "--build", "--preset", "saturn"], project)
		if out is None:
			return 1
		if "Asset art" in out:
			print("FAIL: the third build converted art.png again for nothing")
			return 1
		print("asset_rebuild: no-op build does not re-convert")

		if keep:
			print(f"the project: {project}")
		return 0
	finally:
		if not keep:
			shutil.rmtree(base, ignore_errors=True)


if __name__ == "__main__":
	sys.exit(main())
