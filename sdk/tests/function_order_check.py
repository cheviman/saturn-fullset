#!/usr/bin/env python3
"""
Name:         function_order_check.py
Description:  Checks in runs that function_order.py's orders serve both SH-2s, in a program and in an overlay (#703):
              sdk/tests/function_order's two discs, as linked, ordered, and, the controls, with the same functions in the
              order reversed and at random.
Version:      0.1.0
Created:      29-12-2026
Modified:     29-12-2026
Author:       Sebastian Toyos

    py sdk/tests/function_order_check.py build/sdk
    py sdk/tests/function_order_check.py --janus <an installed Janus> --keep work

Each disc draws the demo's 120 pictures with its command lists hashed (samples/demo3d), the same in every build. For
each SH-2 it reads what the render took of it, a picture (the program's own FRT), and the emulator's count of its
instruction fetches the cache missed, over a window of frames (--counts), a picture drawn in it.

PASS: every build of a disc gives the 120 lists of its build as linked, the ordered build misses fewer fetches on the
master than the one as linked, and neither control misses fewer than the ordered one. The times are printed beside them:
what they win or don't is the measurement, not a condition.
"""

import argparse
import os
import random
import re
import shutil
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
sys.path.insert(0, str(HERE.parent / "samples" / "demo3d"))

import buildtree                                                                        # noqa: E402
import demo3d                                                                           # noqa: E402
import framecheck                                                                       # noqa: E402

DISCS = ("function_order_sample", "function_order_overlay")
# The order files each disc takes: the CMake variable and the file.
ORDERS = {
	"function_order_sample": (("ORDER_SAMPLE", "sample.order"),),
	"function_order_overlay": (("ORDER_PROGRAM", "program.order"), ("ORDER_OVERLAY", "overlay.order")),
}
# The frames traced, inside the demo's 120 pictures of flight, and the window the misses are counted in.
TRACE_FRAMES = (1380, 1440)
WINDOW = (1360, 1460)
END = 2100
# The seed of the control's random order.
SEED = 703
AT_ONCE = 2


def run_checked(command):
	r = subprocess.run(command, capture_output=True, text=True, errors="replace")
	if r.returncode:
		raise ValueError("failed: " + " ".join(map(str, command)) + "\n" + (r.stdout + r.stderr)[-3000:])
	return r.stdout


def build(cmake, configure, out, disc, orders):
	run_checked(configure + ["-B", str(out)] + [f"-D{name}={file.as_posix()}" for name, file in orders])
	run_checked([cmake, "--build", str(out), "--target", f"{disc}_disc"])


def shuffled(text, how):
	"""An order file with its functions' lines reversed or at random, everything else where it was."""
	lines = text.split("\n")
	at = [i for i, line in enumerate(lines) if re.match(r"  \*\(\.(text\.|overlay\.)", line)]
	functions = [lines[i] for i in at]
	if how == "reversed":
		functions.reverse()
	else:
		random.Random(SEED).shuffle(functions)
	for i, line in zip(at, functions):
		lines[i] = line
	return "\n".join(lines)


def measure(run, folder, cue, H):
	"""(lists, {cpu: render microseconds a picture}, {cpu: fetch misses a picture}) of one disc."""
	pictures = []
	counts = folder / "counts.txt"
	for frame in (WINDOW[0], WINDOW[1], END):
		dump = folder / f"dump{frame}"
		dump.mkdir(parents=True, exist_ok=True)
		command = [str(run.path), str(cue), str(frame), run.bios, "--dump", str(dump)]
		if frame == WINDOW[1]:
			command += ["--counts", str(counts)]
		if run.cdblock_firmware:
			command += ["--cdblock-firmware", str(run.cdblock_firmware)]
		run_checked(command)
		pictures.append(demo3d.read_record(dump, H))
	first, second, last = pictures
	if last["frames"] != H["DEMO_CONTROL_FRAMES"]:
		raise ValueError(f"{cue.stem}: {last['frames']} pictures by frame {END}, not {H['DEMO_CONTROL_FRAMES']}")
	drawn = second["frames"] - first["frames"]
	if drawn <= 0 or second["frames"] >= H["DEMO_CONTROL_FRAMES"]:
		raise ValueError(f"{cue.stem}: the window {WINDOW} holds {first['frames']} to {second['frames']} pictures")
	misses = {"master": 0, "slave": 0}
	for line in counts.read_text(encoding="utf-8").splitlines():
		fields = line.split()
		if fields and not line.startswith("#") and WINDOW[0] < int(fields[0]) <= WINDOW[1]:
			misses[fields[1]] += int(fields[4])
	times = {cpu: last[f"split_{cpu}_us"] / last["split_frames"] for cpu in misses}
	return (demo3d.read_list_hashes(folder / f"dump{END}", H), times,
		{cpu: count / drawn for cpu, count in misses.items()})


def main():
	parser = argparse.ArgumentParser(description="function_order.py's orders measured in runs (#703).")
	parser.add_argument("build", nargs="?", help="the repository's build of the sdk (its CMakeCache.txt)")
	parser.add_argument("--janus", metavar="PREFIX", help="an installed Janus in place of a build")
	parser.add_argument("--keep", metavar="FOLDER", help="build in this folder and keep it")
	parser.add_argument("--steps", type=int, help="function_order.py's instructions a trace")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()
	if bool(args.build) == bool(args.janus):
		parser.error("a build or --janus, one of the two")

	try:
		run = framecheck.resolve_run(args)
		if run.kind != "native":
			raise ValueError("the measurement needs the native emulator (--counts)")
		project = HERE / "function_order"
		keep = Path(args.keep).resolve() if args.keep else None
		base = keep if keep else Path(tempfile.mkdtemp(prefix="janus-function-order-"))
		base.mkdir(parents=True, exist_ok=True)
		if args.janus:
			prefix = Path(args.janus).resolve()
			cmake = os.environ.get("CMAKE") or "cmake"
			configure = [cmake, "-S", str(project), "-G", "Ninja", "-DCMAKE_BUILD_TYPE=Release",
				f"-DCMAKE_PREFIX_PATH={prefix.as_posix()}",
				f"--toolchain={(prefix / 'share/janus/cmake/sh2eb-elf.cmake').as_posix()}",
				f"-DSATURN_HOST_TOOLS={(prefix / 'bin').as_posix()}"]
		else:
			entries = buildtree._read_cache(Path(args.build).resolve())
			sdk = Path(entries["CMAKE_HOME_DIRECTORY"])
			cmake = os.environ.get("CMAKE") or entries.get("CMAKE_COMMAND") or "cmake"
			configure = [cmake, "-S", str(project), "-G", entries["CMAKE_GENERATOR"],
				"--toolchain", entries["CMAKE_TOOLCHAIN_FILE"], f"-DSATURN_SDK={sdk.as_posix()}",
				"-DSATURN_BUILD_SAMPLES=OFF", "-DSATURN_BUILD_TESTS=OFF"]
			for name in ("CMAKE_MAKE_PROGRAM", "CMAKE_BUILD_TYPE", "SATURN_HOST_TOOLS", "SATURN_TOOLCHAIN",
					"LIBYAUL_IP_DIR"):
				if entries.get(name):
					configure.append(f"-D{name}={entries[name]}")
			configure += buildtree.janus_args(entries["CMAKE_CACHEFILE_DIR"], configure)
		H = demo3d.read_header(HERE.parent / "samples" / "demo3d" / "demo3d.h")

		linked = base / "linked"
		for disc in DISCS:
			build(cmake, configure, linked, disc, ())
		order_script = [sys.executable, str(HERE / "function_order.py"), str(linked)]
		for frame in TRACE_FRAMES:
			order_script += ["--frame", str(frame)]
		for name in ("config", "emulator", "native", "bios", "bios_dir"):
			value = getattr(args, name, None)
			if value:
				order_script += [f"--{name.replace('_', '-')}", str(value)]
		if args.steps:
			order_script += ["--steps", str(args.steps)]
		print(run_checked(order_script + ["function_order_sample", "--out", str(base / "sample.order")]), flush=True)
		print(run_checked(order_script + ["function_order_overlay", "--out", str(base / "program.order"),
			"--overlay", "DRAW", str(base / "overlay.order")]), flush=True)

		variants = ("linked", "ordered", "reversed", "random")
		for how in ("reversed", "random"):
			for orders in ORDERS.values():
				for _, name in orders:
					text = (base / name).read_text(encoding="utf-8")
					(base / f"{how}.{name}").write_text(shuffled(text, how), encoding="utf-8", newline="\n")
		jobs = [(disc, variant) for disc in DISCS for variant in variants]
		for disc, variant in jobs:
			if variant != "linked":
				prefix = "" if variant == "ordered" else f"{variant}."
				build(cmake, configure, base / f"{variant}-{disc}", disc,
					[(var, base / f"{prefix}{name}") for var, name in ORDERS[disc]])
		with ThreadPoolExecutor(AT_ONCE) as pool:
			results = dict(zip(jobs, pool.map(lambda job: measure(run, base / "runs" / f"{job[1]}-{job[0]}",
				(linked if job[1] == "linked" else base / f"{job[1]}-{job[0]}") / f"{job[0]}.cue", H), jobs)))
	except (ValueError, OSError) as e:
		print(f"FAIL {e}")
		return 1

	failed = 0
	for disc in DISCS:
		print(f"{disc}: a picture, master and slave: render microseconds, fetch misses")
		for variant in variants:
			lists, times, misses = results[(disc, variant)]
			print(f"  {variant:<9} {times['master']:9.1f} {times['slave']:9.1f} us"
				f"   {misses['master']:8.1f} {misses['slave']:8.1f} misses")
		lists = {variant: results[(disc, variant)][0] for variant in variants}
		master = {variant: results[(disc, variant)][2]["master"] for variant in variants}
		for what, ok in (
				("the 120 command lists are the same in every build",
					all(lists[v] == lists["linked"] for v in variants) and len(set(lists["linked"])) > 1),
				("ordered misses fewer of the master's fetches than as linked", master["ordered"] < master["linked"]),
				("reversed and random miss no fewer than ordered",
					master["reversed"] >= master["ordered"] and master["random"] >= master["ordered"])):
			failed += not ok
			print(f"  {'ok  ' if ok else 'FAIL'} {what}")
	if not keep:
		shutil.rmtree(base, ignore_errors=True)
	print("FAIL" if failed else "PASS")
	return 1 if failed else 0


if __name__ == "__main__":
	sys.exit(main())
