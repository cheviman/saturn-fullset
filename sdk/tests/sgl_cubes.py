"""
Name:         sgl_cubes.py
Description:  libsgl's options in a model, the discs for the judge (#508, #259): builds sdk/tests/sgl_cubes from a
              reference build of the sdk, runs each disc on the native with --dump, and checks that each option's
              disc and its control differ in VDP1 VRAM, so the option reaches the chips.
Version:      0.2.0
Created:      07-12-2026
Modified:     24-12-2026 (0.2.0: the mixed cubes, #508),
              16-12-2026 (0.1.2: frames counted from power on with the console drive's boot, #832),
              09-12-2026 (0.1.1: the tree's Janus, buildtree.janus_args, #622)
Author:       Sebastian Toyos

    py sdk/tests/sgl_cubes.py [reference] [--discs DIR] [--keep FOLDER] [--frames N] [emulator options]

What this script checks is only that the discs run and that each option changes VDP1 VRAM: what SGL draws is the
spec side's verdict, which compares these discs with sgl_cubes/main.c built with SGL (spec/README.md, "Asking for a
verdict"). A disc that differs from its control is one the judge can tell from the plain cube. The script prints
the SHA-256 of the four memories the judge compares, so a later build can be told from the one judged.
"""

import argparse
import hashlib
import os
import subprocess
import sys
import tempfile
from pathlib import Path

import buildlog
import buildtree
import framecheck
from sci_out import read_cache

# The judge's frames (spec/README.md: 1680 unless asked otherwise); the SDK's discs start their program near frame
# 855, so 1680 is past it.
FRAMES = 1680
OPTIONS = ("light", "depth", "texture", "mixed")
JUDGED = ("vdp1-vram.bin", "vdp2-vram.bin", "cram.bin", "sound-ram.bin")


def build(args, base):
	"""The discs' folder, built from the reference's CMakeCache.txt as sgl_system.py does."""
	reference = Path(args.reference).resolve()
	cache = reference / "CMakeCache.txt"
	if not cache.is_file():
		print(f"not found: {cache}")
		return None
	entries = read_cache(cache)
	for name in ("CMAKE_HOME_DIRECTORY", "CMAKE_TOOLCHAIN_FILE", "CMAKE_GENERATOR"):
		if not entries.get(name):
			print(f"FAIL: {name} not in CMakeCache.txt")
			return None
	sdk = Path(entries["CMAKE_HOME_DIRECTORY"])
	project = Path(__file__).resolve().parent / "sgl_cubes"
	cmake = os.environ.get("CMAKE") or entries.get("CMAKE_COMMAND") or "cmake"
	configure = [cmake, "-S", str(project), "-B", str(base / "build"), "-G", entries["CMAKE_GENERATOR"],
		"--toolchain", entries["CMAKE_TOOLCHAIN_FILE"], f"-DSATURN_SDK={sdk.as_posix()}",
		"-DSATURN_BUILD_SAMPLES=OFF", "-DSATURN_BUILD_TESTS=OFF"]
	for name in ("CMAKE_MAKE_PROGRAM", "CMAKE_BUILD_TYPE", "SATURN_HOST_TOOLS", "SATURN_TOOLCHAIN", "LIBYAUL_IP_DIR"):
		if entries.get(name):
			configure.append(f"-D{name}={entries[name]}")
	# The reference tree's Janus, built once per tree, unless these options change it (#622).
	configure += buildtree.janus_args(entries["CMAKE_CACHEFILE_DIR"], configure)
	for cmd in (configure, [cmake, "--build", str(base / "build")]):
		r = subprocess.run(cmd, capture_output=True, text=True)
		if r.returncode:
			print(buildlog.command_failure(cmd, r))
			return None
	return base / "build"


def dump(run, dirs, base, name, frames):
	"""The dump folder of disc name at the frame, or None."""
	cue = dirs / f"{name}.cue"
	if not cue.is_file():
		print(f"FAIL: {cue} not found")
		return None
	folder = base / f"dump_{name}"
	folder.mkdir(parents=True, exist_ok=True)
	r = subprocess.run([str(run.path), str(cue), str(frames), run.bios, "--dump", str(folder)], capture_output=True,
		text=True)
	if r.returncode != 0:
		print(f"FAIL: {cue.name}: exit {r.returncode}\n{r.stderr[-2000:]}")
		return None
	return folder


def main():
	parser = argparse.ArgumentParser(description="libsgl's options in a model: the discs for the judge (#508).")
	parser.add_argument("reference", nargs="?", help="the reference build of the sdk (its CMakeCache.txt)")
	parser.add_argument("--discs", metavar="DIR", help="take the discs from DIR and build nothing")
	parser.add_argument("--keep", metavar="FOLDER", help="run in this folder and keep it")
	parser.add_argument("--frames", type=int, default=FRAMES, help=f"frames to run (default {FRAMES}, the judge's)")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()
	if not args.reference and not args.discs:
		parser.print_usage(sys.stderr)
		print("sgl_cubes.py: error: one of reference or --discs is required", file=sys.stderr)
		return 2
	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(f"sgl_cubes.py: {e}")
		return 2
	print(f"emulator: {run}")
	if run.kind != "native":
		print("sgl_cubes.py: --dump is the native emulator's (chevoz_headless, #149)", file=sys.stderr)
		return 2

	base = Path(args.keep).resolve() if args.keep else Path(tempfile.mkdtemp(prefix="janus-sgl_cubes-"))
	base.mkdir(parents=True, exist_ok=True)
	dirs = Path(args.discs).resolve() if args.discs else build(args, base)
	if dirs is None:
		return 1

	failed = 0
	for option in OPTIONS:
		folders = {kind: dump(run, dirs, base, f"sgl_cubes_{option}{kind}", args.frames) for kind in ("", "_control")}
		if None in folders.values():
			failed += 1
			continue
		for kind, folder in folders.items():
			hashes = " ".join(f"{name[:-4]} {hashlib.sha256((folder / name).read_bytes()).hexdigest()[:16]}"
				for name in JUDGED)
			print(f"     sgl_cubes_{option}{kind} at frame {args.frames}: {hashes}")
		with_option = (folders[""] / "vdp1-vram.bin").read_bytes()
		without = (folders["_control"] / "vdp1-vram.bin").read_bytes()
		differ = sum(1 for a, b in zip(with_option, without) if a != b)
		if differ:
			print(f"ok   {option}: VDP1 VRAM differs from its control in {differ} bytes")
		else:
			print(f"FAIL {option}: VDP1 VRAM is its control's: the option doesn't reach the chips")
			failed += 1
	print("ok" if not failed else f"FAIL {failed}")
	return 1 if failed else 0


if __name__ == "__main__":
	sys.exit(main())
