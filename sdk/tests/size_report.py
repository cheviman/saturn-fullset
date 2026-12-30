#!/usr/bin/env python3
"""
Name:         size_report.py
Description:  satsym size and saturn_budget (#692), against what others say of the same programs: the linker's map of
              two samples for each memory, the sources for an array and three pictures, and the disc's folder for its files.
Version:      0.1.2
Created:      24-12-2026
Modified:     30-12-2026 (0.1.2: nor has one with no 68000 toolchain, where CMake never looks for ffmpeg),
              30-12-2026 (0.1.1: a build with no ffmpeg has no video sample, and the check says so, as on GitHub)
Author:       Sebastian Toyos

Its parts, each its own control:
    map         hello's and video's bytes in each work RAM, from the output sections of the link map, are the report's
                total and the sum of its entries
    difference  two builds of a program, one with an array more: the difference is that array's size and nothing else
    assets      a linked picture and one in a file, each in its memory with the size its PNG gives, one nothing
                uses said and not counted; the disc's files
    budgets     at each memory's size the disc and the program build; one byte under, each build fails naming the memory,
                the budget and the five biggest things in it

    py sdk/tests/size_report.py <repository's build of the sdk> [--keep <folder>]
"""

import argparse
import os
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

import buildlog
import buildtree
from sci_out import read_cache

SAMPLES = ("hello", "video")
# main.c's KNOWN_ARRAY_BYTES.
ARRAY_BYTES = 4096
# The pictures of size_report/CMakeLists.txt: samples/tiles/sheet.png, 4 bits a dot in frames padded to 16 dots, and
# big.png, 8 bits a dot in 16x16 tiles, whose repeated ones satasset keeps once: its header says how many there are.
BUDGET_LISTED = 5
ADDRESS_MASK = 0x1FFFFFFF		# the cache-through partition is the same memory (SH7604 hardware manual, table 8.2)
RAMS = {"HIGH_WORK_RAM": (0x06000000, 0x06100000), "LOW_WORK_RAM": (0x00200000, 0x00300000)}


class Failure(Exception):
	pass


def run(cmd):
	r = subprocess.run([str(c) for c in cmd], capture_output=True, text=True)
	if r.returncode:
		raise Failure(buildlog.command_failure(cmd, r))
	return r.stdout


def map_ranges(path):
	"""Each work RAM's first byte and the one after its last, from the map's output sections with an address."""
	text = path.read_text(encoding="utf-8", errors="replace").split("Linker script and memory map", 1)[1]
	ends = {}
	bytes_in = dict.fromkeys(RAMS, 0)
	for name, address, size in re.findall(r"(?m)^(\.\S+)\s+0x([0-9a-f]+)\s+0x([0-9a-f]+)", text):
		start, size = int(address, 16) & ADDRESS_MASK, int(size, 16)
		for ram, (low, high) in RAMS.items():
			if size and low <= start < high:
				first, last = ends.get(ram, (start, start))
				ends[ram] = (min(first, start), max(last, start + size))
				bytes_in[ram] += size
	return ends, bytes_in


def entries(satsym, elf, *more):
	"""The report's entries, {(memory, name, file): bytes}."""
	out = {}
	for line in run([satsym, "size", elf, "--tsv", *more]).splitlines():
		memory, size, name, file = line.split("\t")
		out[memory, name, file] = int(size)
	return out


def total(report, memory):
	return sum(size for (m, _, _), size in report.items() if m == memory)


def check_map(satsym, build, cmake, sample):
	run([cmake, "--build", build, "--target", f"{sample}_disc", "--parallel", "4"])
	elf = build / "samples" / sample / f"{sample}.elf"
	report = entries(satsym, elf)
	text = run([satsym, "size", elf])
	ends, bytes_in = map_ranges(elf.with_suffix(".map"))
	if "HIGH_WORK_RAM" not in ends:
		raise Failure(f"map: no section of {sample} in high work RAM")
	for ram in RAMS:
		want = ends[ram][1] - ends[ram][0] if ram in ends else 0
		aligned = sum(size for (m, name, _), size in report.items() if m == ram and name == "(alignment)")
		said = re.search(rf"(?m)^{ram}: (\d+) bytes", text)
		if total(report, ram) != want or (want and int(said[1]) != want):
			raise Failure(f"map: {sample}'s {ram}: {total(report, ram)} bytes by its entries, the map's {want}")
		# What is between two sections is alignment, and is never more than what the entries call so.
		if want and not 0 <= want - bytes_in[ram] <= aligned:
			raise Failure(f"map: {sample}'s {ram}: its sections add {bytes_in[ram]}, and {aligned} of alignment")
	return f"{sample} {total(report, 'HIGH_WORK_RAM')} bytes in {len(report)} entries"


def macro(header, name):
	return int(re.search(rf"(?m)^#define {name} (\d+)$", header.read_text(encoding="utf-8"))[1])


def check_assets(satsym, out):
	report = entries(satsym, out / "size_disc.elf", "--assets", out / "size_disc.size.txt")
	sheet, big = out / "size_disc.assets" / "sheet.h", out / "asset_files" / "big.h"
	want = {
		("VDP1_VRAM", "sheet", "sprite4"): macro(sheet, "SHEET_FRAMES") * macro(sheet, "SHEET_FRAME_SIZE"),
		("COLOR_RAM", "sheet_palette", "sprite4"): 16 * 2,
		("VDP2_VRAM", "big", "tile8"): macro(big, "BIG_TILES") * macro(big, "BIG_TILE_SIZE"),
		("VDP2_VRAM", "big_map", "tile8"): macro(big, "BIG_MAP_WIDTH") * macro(big, "BIG_MAP_HEIGHT") * 4,
		("COLOR_RAM", "big_palette", "tile8"): macro(big, "BIG_PALETTES") * 256 * 2,
	}
	for path in (out / "size_disc.cd").iterdir():
		if path.name != "IP.BIN":		# the system area's, not a file (#70)
			want["DISC", path.name, ""] = path.stat().st_size
	got = {key: size for key, size in report.items() if key[0] not in RAMS}
	if got != want:
		raise Failure(f"assets: the report has {got}, not {want}")
	text = run([satsym, "size", out / "size_disc.elf", "--assets", out / "size_disc.size.txt"])
	if "Not counted: cells16, cells16_palette: no symbol" not in text:
		raise Failure("assets: the picture nothing uses isn't said:\n" + text)
	return report


def check_difference(satsym, configure, cmake, base, out):
	array, plain_elf = base / "with_array", out / "size_disc.elf"
	run(configure + ["-DKNOWN_ARRAY=ON"])
	run([cmake, "--build", out, "--target", "size_disc_disc"])
	array.mkdir(exist_ok=True)
	for name in ("size_disc.elf", "size_disc.map"):
		shutil.copy(out / name, array / name)
	array = array / "size_disc.elf"
	run(configure + ["-DKNOWN_ARRAY=OFF"])
	run([cmake, "--build", out, "--target", "size_disc_disc", "size_program_bin"])

	text = run([satsym, "size", array, "--diff", plain_elf])
	plain = total(entries(satsym, plain_elf), "HIGH_WORK_RAM")
	want = [f"HIGH_WORK_RAM: +{ARRAY_BYTES} bytes, from {plain} to {plain + ARRAY_BYTES}",
		f"+{ARRAY_BYTES} known_array size_report/main.c"]
	got = [" ".join(line.split()) for line in text.splitlines()[1:]]
	if got != want:
		raise Failure("difference: not the array alone:\n" + text)
	back = run([satsym, "size", plain_elf, "--diff", array])
	if f"-{ARRAY_BYTES}" not in back:
		raise Failure("difference: the array taken away isn't there:\n" + back)
	same = run([satsym, "size", plain_elf, "--diff", plain_elf])
	if "the same sizes" not in same:
		raise Failure("difference: a program differs from itself:\n" + same)


def budget_build(configure, cmake, out, option, sizes, target):
	words = ";".join(f"{memory};{size}" for memory, size in sizes.items())
	other = "PROGRAM_BUDGET" if option == "DISC_BUDGET" else "DISC_BUDGET"
	run(configure + [f"-D{option}={words}", f"-D{other}="])
	return subprocess.run([cmake, "--build", str(out), "--target", target], capture_output=True, text=True)


def check_budgets(configure, cmake, out, option, target, sizes):
	r = budget_build(configure, cmake, out, option, sizes, target)
	if r.returncode:
		raise Failure(f"budgets: {target} fails at its own sizes:\n{r.stdout}{r.stderr}")
	for memory, size in sizes.items():
		r = budget_build(configure, cmake, out, option, {**sizes, memory: size - 1}, target)
		# Ninja passes a program's lines on with a second line end on Windows when they come in one write.
		said = re.sub(r"\n+", "\n", r.stdout + r.stderr)
		found = re.search(rf"{memory} holds {size} bytes, 1 over its budget of {size - 1}\. The biggest:\n((?: +\d+  .*\n)+)", said)
		if r.returncode == 0 or not found or said.count("over its budget") != 1:
			raise Failure(f"budgets: {target} with {memory} one byte under exits {r.returncode}:\n{said}")
		listed = [int(line.split()[0]) for line in found[1].splitlines()]
		if len(listed) > BUDGET_LISTED or listed != sorted(listed, reverse=True) or (
				memory == "HIGH_WORK_RAM" and len(listed) != BUDGET_LISTED):
			raise Failure(f"budgets: {memory} lists {listed}")


def main():
	parser = argparse.ArgumentParser(description="satsym size and saturn_budget (#692).")
	parser.add_argument("build", help="the repository's build of the sdk (its CMakeCache.txt)")
	parser.add_argument("--keep", metavar="FOLDER", help="build in this folder and keep it")
	args = parser.parse_args()
	build = Path(args.build).resolve()
	cache = read_cache(build / "CMakeCache.txt")
	sdk = Path(cache["CMAKE_HOME_DIRECTORY"])
	cmake = os.environ.get("CMAKE") or cache.get("CMAKE_COMMAND") or "cmake"
	satsym = shutil.which("satsym", path=cache["SATURN_HOST_TOOLS"])
	if satsym is None:
		print(f"size_report.py: no satsym in {cache['SATURN_HOST_TOOLS']}: build the host tools (tools/README.md)")
		return 2

	base = Path(args.keep).resolve() if args.keep else Path(tempfile.mkdtemp(prefix="janus-size-report-"))
	base.mkdir(parents=True, exist_ok=True)
	out = base / "build"
	try:
		with buildtree.lock(build):
			# samples/video isn't built where CMake found no ffmpeg (its CMakeLists.txt), nor without the 68000 toolchain, when
			# sdk/CMakeLists.txt doesn't take its folder: GitHub's machines have neither.
			no_video = cache.get("SATURN_FFMPEG", "NOTFOUND").endswith("NOTFOUND") or not (build / "samples/video/cmake_install.cmake").exists()
			measured = [check_map(satsym, build, cmake, sample) for sample in SAMPLES if not (no_video and sample == "video")]
		print("PASS map: " + ", ".join(measured) + ", the same as the link map's"
			+ ("; video NOT MEASURED: it isn't built without ffmpeg and the 68000 toolchain" if no_video else ""))

		configure = [cmake, "-S", str(sdk / "tests" / "size_report"), "-B", str(out), "-G", cache["CMAKE_GENERATOR"],
			"--toolchain", cache["CMAKE_TOOLCHAIN_FILE"], f"-DSATURN_SDK={sdk.as_posix()}",
			"-DSATURN_BUILD_SAMPLES=OFF", "-DSATURN_BUILD_TESTS=OFF"]
		for name in ("CMAKE_MAKE_PROGRAM", "CMAKE_BUILD_TYPE", "SATURN_HOST_TOOLS", "SATURN_TOOLCHAIN",
				"SATURN_M68K_TOOLCHAIN", "LIBYAUL_IP_DIR"):
			if cache.get(name):
				configure.append(f"-D{name}={cache[name]}")
		configure += buildtree.janus_args(cache["CMAKE_CACHEFILE_DIR"], configure)
		configure += ["-DDISC_BUDGET=", "-DPROGRAM_BUDGET="]
		check_difference(satsym, configure, cmake, base, out)
		print(f"PASS difference: known_array's {ARRAY_BYTES} bytes and nothing else")
		report = check_assets(satsym, out)
		print("PASS assets: the linked picture, the file's and the disc's files, each in its memory")

		disc = {m: total(report, m) for m in ("HIGH_WORK_RAM", "VDP1_VRAM", "VDP2_VRAM", "COLOR_RAM", "DISC")}
		check_budgets(configure, cmake, out, "DISC_BUDGET", "size_disc_disc", disc)
		program = entries(satsym, out / "size_program.elf", "--assets", out / "size_program.size.txt")
		sizes = {m: total(program, m) for m in ("HIGH_WORK_RAM", "VDP1_VRAM", "COLOR_RAM")}
		check_budgets(configure, cmake, out, "PROGRAM_BUDGET", "size_program_bin", sizes)
		print(f"PASS budgets: {len(disc)} of a disc and {len(sizes)} of a program, each passes at its size and fails "
			"one byte under")
		return 0
	except Failure as e:
		print(e if str(e).startswith("FAIL") else f"FAIL {e}")
		return 1
	finally:
		if not args.keep:
			shutil.rmtree(base, ignore_errors=True)


if __name__ == "__main__":
	sys.exit(main())
