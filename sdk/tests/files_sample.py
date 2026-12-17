#!/usr/bin/env python3
"""
Name:         files_sample.py
Description:  The test of sdk/samples/files (#80): builds the sample's discs against a reference build of the SDK,
              runs them on the native emulator and checks the root folder listing on screen against the ISO 9660
              root directory, and the sample's bounds check against a filled entry pool.
Version:      0.1.2
Created:      03-12-2026
Modified:     16-12-2026 (0.1.2: frames counted from power on with the console drive's boot, #832),
              09-12-2026 (0.1.1: the tree's Janus, buildtree.janus_args, #622)
Author:       Sebastian Toyos

The reference for the listing is the disc's own ISO 9660 root directory (its record order and names); the reference
for the screen is the sample's own font (sdk/janus/libjanus/kernel/dbgio/font/default_font.c).
"""

import argparse
import json
import os
import re
import shutil
import struct
import subprocess
import sys
import tempfile
from collections import Counter
from pathlib import Path

import buildlog
import buildtree
import framecheck
from sci_out import read_cache

DISCS = {
	"files_few": 1380,
	"files_unchecked": 1380,
	"files_many": 1380,
}

VIEW_ROWS = 16
GLYPHS = 256
CELL = 8
# libmenu draws its cursor with the font's glyph 10H (menu.c).
CURSOR = 0x10


def iso_root(iso: Path) -> list:
	"""The root folder's names in the ISO 9660 primary volume's record order: the PVD at sector 16, its root
	directory record at byte 156 (extent LBA at record byte 2, data length at byte 10, both little-endian 32-bit);
	walk every sector of the directory; a record of length 0 ends that sector; skip "." and ".." (name bytes 0x00
	and 0x01); a record's name is at byte 33, its length at byte 32; drop ";1" and then a trailing "."."""
	data = iso.read_bytes()
	pvd = data[16 * 2048: 17 * 2048]
	root_rec = pvd[156: 156 + 34]
	extent = struct.unpack_from("<I", root_rec, 2)[0]
	data_len = struct.unpack_from("<I", root_rec, 10)[0]

	names = []
	for sector in range(extent, extent + (data_len + 2047) // 2048):
		sec = data[sector * 2048: (sector + 1) * 2048]
		off = 0
		while off < len(sec):
			rec_len = sec[off]
			if rec_len == 0:
				break
			if sec[off + 33: off + 33 + sec[off + 32]] not in (bytes([0]), bytes([1])):
				name_len = sec[off + 32]
				name = sec[off + 33: off + 33 + name_len]
				if name.endswith(b";1"):
					name = name[:-2]
				if name.endswith(b"."):
					name = name[:-1]
				names.append(name.decode("ascii"))
			off += rec_len
	return names


def font() -> list:
	"""The default font's 256 glyphs, 8 bytes each (a row a byte, bit 0 the left dot), from default_font.c."""
	source = (Path(__file__).resolve().parent.parent / "janus/libjanus/kernel/dbgio/font/default_font.c").read_text(
		encoding="utf-8")
	body = re.search(r"_default_font_cg\[[^=]*=\s*\{(.*?)\};", source, re.S).group(1)
	data = bytes(int(v, 16) for v in re.findall(r"0x([0-9A-Fa-f]{2})\b", body))
	if len(data) != GLYPHS * CELL:
		raise ValueError("default_font.c: %d bytes of glyphs, expected %d" % (len(data), GLYPHS * CELL))
	return [data[i:i + CELL] for i in range(0, len(data), CELL)]


def screen_rows(png: Path) -> list:
	"""The PNG read with framecheck.read_rgba -> (w, h, rgba). The background is the most common RGB of the whole
	frame. For each 8x8 cell, each row byte has bit x set when the dot x of that row is not the background. A cell
	of eight zero bytes is " "; a cell equal to glyph code 0x10 is ">"; else a glyph code in 32..126 with those
	bytes gives that character; else "?". Returns h//8 strings of w//8 characters, right-stripped."""
	w, h, rgba = framecheck.read_rgba(png)
	pixels = []
	for i in range(0, len(rgba), 4):
		pixels.append((rgba[i], rgba[i + 1], rgba[i + 2]))
	bg = Counter(pixels).most_common(1)[0][0]

	glyphs = font()
	# The printable characters first: another glyph of the font may draw the same dots.
	glyph_map = {}
	for code in range(32, 127):
		glyph_map.setdefault(tuple(glyphs[code]), code)

	rows = []
	for y in range(0, h, 8):
		row_str = ""
		for x in range(0, w, 8):
			cell = []
			for dy in range(8):
				byte_val = 0
				for dx in range(8):
					if x + dx < w and y + dy < h:
						px_i = ((y + dy) * w + (x + dx)) * 4
						r, g, b = rgba[px_i], rgba[px_i + 1], rgba[px_i + 2]
						if (r, g, b) != bg:
							byte_val |= (1 << dx)
				cell.append(byte_val)
			if all(b == 0 for b in cell):
				row_str += " "
			elif tuple(cell) == tuple(glyphs[CURSOR]):
				row_str += ">"
			else:
				code = glyph_map.get(tuple(cell))
				if code is not None and 32 <= code <= 126:
					row_str += chr(code)
				else:
					row_str += "?"
		rows.append(row_str.rstrip())
	return rows


def listing_check(rows: list, names: list, first: int) -> list:
	"""Rows 0..15 are the list view: row i is one cursor column (">" or " ") followed directly by names[first + i],
	or at most that column when first + i is past the list; exactly one row has the cursor. Returns one message per
	wrong row, naming what was seen and what was expected. An empty list means right."""
	fails = []
	cursors = 0
	for i in range(VIEW_ROWS):
		row = rows[i] if i < len(rows) else ""
		cursors += row.startswith(">")
		if first + i < len(names):
			if row[:1] not in (">", " ") or row[1:] != names[first + i]:
				fails.append(f"row {i}: seen '{row}', expected the entry '{names[first + i]}'")
		elif row not in (">", ""):
			fails.append(f"row {i}: seen '{row}', expected no entry")
	if cursors != 1:
		fails.append(f"cursor: {cursors} rows start with '>', expected exactly 1")
	return fails


def command(cmd):
	r = subprocess.run([str(c) for c in cmd], capture_output=True, text=True)
	if r.returncode:
		raise RuntimeError(buildlog.command_failure(cmd, r))


def write_input(path, steps):
	"""The input steps as a JSON list: [{"frame": N, "set": {"peripheral1": "pad", "pad1a": V, "pad1b": 255}}]."""
	data = []
	for frame, value in steps:
		data.append({"frame": frame, "set": {"peripheral1": "pad", "pad1a": value, "pad1b": 255}})
	path.write_text(json.dumps(data))


def shot(run, cue, frames, folder, steps=None):
	"""The text rows of the disc's frame, with the pad's input steps when given."""
	folder.mkdir(parents=True, exist_ok=True)
	input_path = None
	if steps:
		input_path = folder / "input.json"
		write_input(input_path, steps)
	code, lines, _ = framecheck.run_emulator(run, cue, frames, folder / "frame.png", input_path, folder / "dump")
	if code != 0:
		raise RuntimeError(f"emulator exit {code}: {lines[-1] if lines else 'no frame'}")
	return screen_rows(folder / "frame.png")


def check_few(run, base, names_few):
	"""Check 1: files_few at 1380 frames, listing from the top."""
	cue = base / "build" / "files_few.cue"
	folder = base / "run-files_few"
	try:
		rows = shot(run, cue, 1380, folder)
	except RuntimeError as e:
		return [f"files_few: {e}"]

	fails = listing_check(rows, names_few, 0)
	if len(names_few) >= 16:
		fails.append(f"names have {len(names_few)} entries, not fewer than 16")

	found_entries = False
	for r in rows[VIEW_ROWS:]:
		if f"{len(names_few)} entries" in r:
			found_entries = True
			break
	if not found_entries:
		fails.append(f"no row after {VIEW_ROWS} says '{len(names_few)} entries'")

	return fails


def check_few_input(run, base, names_few):
	"""Check 2: files_few with input steps, A reads the file under the cursor."""
	cue = base / "build" / "files_few.cue"
	folder = base / "run-files_few-input"
	steps = [(1080, 223), (1082, 255), (1100, 251), (1102, 255)]
	try:
		rows = shot(run, cue, 1380, folder, steps)
	except RuntimeError as e:
		return [f"files_few-input: {e}"]

	found = False
	for i in range(len(rows)):
		if "ABCDEFGH.TXT: 13 bytes" in rows[i]:
			if i + 1 < len(rows) and rows[i + 1] == "ABCDEFGH.TXT":
				found = True
			break

	if not found:
		return ["files_few-input: 'ABCDEFGH.TXT: 13 bytes' with its line not found"]
	return []


def check_unchecked(run, base, names_uc):
	"""Check 3: files_unchecked, the entry pool filled with '#', the bounds check absent."""
	cue = base / "build" / "files_unchecked.cue"
	folder = base / "run-files_unchecked"
	try:
		rows = shot(run, cue, 1380, folder)
	except RuntimeError as e:
		return [f"files_unchecked: {e}"]

	fails = listing_check(rows, names_uc, 0)
	if not fails:
		return ["files_unchecked: listing_check is empty, expected garbage"]

	found_hash = any("####" in r for r in rows[:VIEW_ROWS])
	if not found_hash:
		return ["files_unchecked: no row of 0..15 contains '####'"]

	return []


def check_many(run, base, names_many):
	"""Check 4: files_many at 1380 frames, listing from the top."""
	cue = base / "build" / "files_many.cue"
	folder = base / "run-files_many"
	try:
		rows = shot(run, cue, 1380, folder)
	except RuntimeError as e:
		return [f"files_many: {e}"]

	fails = listing_check(rows, names_many, 0)
	if len(names_many) <= 128:
		fails.append(f"names have {len(names_many)} entries, not more than 128")

	return fails


def check_many_input(run, base, names_many, control):
	"""Check 5: files_many, Down held from 1080, release at 1780, at 1880 frames."""
	cue = base / "build" / "files_many.cue"
	folder = base / "run-files_many-input"
	steps = [(1080, 223), (1780, 255)]
	try:
		rows = shot(run, cue, 1880, folder, steps)
	except RuntimeError as e:
		return [f"files_many-input: {e}"]

	fails = listing_check(rows, names_many, len(names_many) - VIEW_ROWS)
	if not rows[VIEW_ROWS - 1].startswith(">"):
		fails.append(f"cursor not on row {VIEW_ROWS - 1}: '{rows[VIEW_ROWS - 1]}'")

	if control:
		if fails:
			print("control: scrolled listing wrong, as before the fix")
			return [] # Pass in control mode if it fails as expected
		else:
			return ["files_many-input (control): listing_check empty, expected failure before the fix"]
	else:
		return fails


def main():
	parser = argparse.ArgumentParser(description="The test of sdk/samples/files (#80).")
	parser.add_argument("reference", help="the repository's build of the sdk (its CMakeCache.txt)")
	parser.add_argument("--control", action="store_true", help="the reference is the SDK before #80")
	parser.add_argument("--keep", metavar="FOLDER", help="build and run in this folder and keep it")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()

	run = None
	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(f"files_sample: {e}")
		return 2
	if run.kind != "native":
		print("files_sample: the native emulator is required")
		return 2
	print(f"emulator: {run}")

	cache = Path(args.reference).resolve() / "CMakeCache.txt"
	if not cache.is_file():
		print(f"FAIL: {cache} not found")
		return 1
	entries = read_cache(cache)
	for name in ("CMAKE_HOME_DIRECTORY", "CMAKE_TOOLCHAIN_FILE", "CMAKE_GENERATOR"):
		if not entries.get(name):
			print(f"FAIL: {name} not in CMakeCache.txt")
			return 1
	sdk = Path(entries["CMAKE_HOME_DIRECTORY"])
	project = Path(__file__).resolve().parent / "files_sample"
	cmake = os.environ.get("CMAKE") or entries.get("CMAKE_COMMAND") or "cmake"

	keep = Path(args.keep).resolve() if args.keep else None
	base = keep or Path(tempfile.mkdtemp(prefix="janus-files-sample-"))
	base.mkdir(parents=True, exist_ok=True)
	failures = []

	try:
		configure = [cmake, "-S", project, "-B", base / "build", "-G", entries["CMAKE_GENERATOR"],
			"--toolchain", entries["CMAKE_TOOLCHAIN_FILE"], f"-DSATURN_SDK={sdk.as_posix()}",
			"-DSATURN_BUILD_SAMPLES=OFF", "-DSATURN_BUILD_TESTS=OFF"]
		for name in ("CMAKE_MAKE_PROGRAM", "CMAKE_BUILD_TYPE", "SATURN_HOST_TOOLS", "SATURN_TOOLCHAIN",
				"LIBYAUL_IP_DIR", "SATURN_M68K_TOOLCHAIN"):
			if entries.get(name):
				configure.append(f"-D{name}={entries[name]}")
		# The reference tree's Janus, built once per tree, unless these options change it (#622).
		configure += buildtree.janus_args(entries["CMAKE_CACHEFILE_DIR"], configure)
		command(configure)
		command([cmake, "--build", base / "build"])

		# Prepare ISO names
		iso_few = base / "build" / "files_few.iso"
		names_few = iso_root(iso_few)

		iso_uc = base / "build" / "files_unchecked.iso"
		names_uc = iso_root(iso_uc)

		iso_many = base / "build" / "files_many.iso"
		names_many = iso_root(iso_many)

		# Check 1
		fails = check_few(run, base, names_few)
		if fails:
			failures.append(f"files_few: {fails[0]}")
		else:
			print("PASS files_few")

		# Check 2 (skipped in control)
		if not args.control:
			fails = check_few_input(run, base, names_few)
			if fails:
				failures.append(fails[0])
			else:
				print("PASS files_few-input")

		# Check 3 (skipped in control)
		if not args.control:
			fails = check_unchecked(run, base, names_uc)
			if fails:
				failures.append(fails[0])
			else:
				print("PASS files_unchecked")

		# Check 4
		fails = check_many(run, base, names_many)
		if fails:
			failures.append(f"files_many: {fails[0]}")
		else:
			print("PASS files_many")

		# Check 5
		fails = check_many_input(run, base, names_many, args.control)
		if fails:
			failures.append(fails[0])
		else:
			if args.control:
				print("PASS files_many-input (control)")
			else:
				print("PASS files_many-input")

	except (RuntimeError, OSError, ValueError) as e:
		print(f"FAIL: {e}")
		return 1
	finally:
		if not keep:
			shutil.rmtree(base, ignore_errors=True)

	for f in failures:
		print(f"FAIL: {f}")
	return 1 if failures else 0


if __name__ == "__main__":
	sys.exit(main())
