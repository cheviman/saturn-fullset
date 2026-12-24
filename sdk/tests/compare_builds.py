#!/usr/bin/env python3
"""
Name:         compare_builds.py
Description:  Runs every disc of a list on two SDK builds, build A twice, and says which discs' frame and dump
              differ between the builds (#743): the second run of A is the control, and a disc whose two runs on
              the same build differ is reported as not repeatable instead of judged. With --emulator-b, the same for
              two builds of the emulator: the same discs on both (#766).
Version:      0.2.0
Created:      13-12-2026
Modified:     24-12-2026 (0.2.0: --emulator-b, #766),
              16-12-2026 (0.1.1: frames counted from power on with the console drive's boot, #832),
              13-12-2026
Author:       Sebastian Toyos

    py -3.14t -u sdk/tests/compare_builds.py <build A> <build B> [--discs LIST] [--frames N] [--out DIR]
        [--threads N] [--emulator ...] [--config ...] [--bios ...] [--bios-dir ...] [--cdblock-firmware ...]
    py -3.14t -u sdk/tests/compare_builds.py <build A> --emulator-b <chevoz_headless> [the same options]

<build A> and <build B> are two SDK build folders (build/sdk of two trees, say before and after a change). The
emulator and the BIOS are emulator.ini's, or the options framecheck.py takes: the same for both builds, so what
differs is the builds.

--emulator-b runs B on another emulator, with the same BIOS and options: a path, or native or htmlsaturn as
--emulator takes them. <build B> is then build A unless it is given, so what differs is the emulators. It is the A/B
framecheck's warning about a headless of another tree allows (#748): the warning comes for each one that isn't this
tree's, and an emulator that dumps a memory the other doesn't is a DIFF that names the file. Given <build B> too, a
DIFF may be the discs' or the emulator's: run each change alone to tell.

--discs LIST is a text file, default compare_builds.txt beside this script (the discs round sdk01-r3 compared for
#667: every sample and the tests that set TV modes or commit VDP2 registers from paths of their own). Each line
that is not empty or a '#' comment is "<glob relative to the build folder> [us|eur|jp]": the word is the BIOS those
discs run on, as their own test runs them (the PAL scenes of modes on the European one); without it, the run's.
The discs are each glob's matches in build A, sorted, in the list's order; a disc a line already named keeps its
first line. A glob that matches nothing in A is an error: a list that silently shrinks compares nothing.

--out DIR (default build/compare_builds) holds a/, a2/ and b/, a folder per disc with its frame.png and dump/.
They are deleted first, so no earlier run's files are judged.

Each disc runs three times: on A, on A again (the control) and on B. One line a disc on stdout, in the list's order:
    SAME <disc>                  A, A again and B wrote the same bytes (B: build B, or the emulator --emulator-b names)
    DIFF <disc>: <files>         A twice the same, B different in these files
    UNSTABLE <disc>: <files>     A's two runs differ in these files: the disc says nothing about A against B
    MISSING <disc>: not in build B
    FAILED <disc>: <run> exit N  a run that wrote no frame (1) or could not start (2)
and a summary line. stdout depends only on the discs and what the emulator wrote, so a run on one thread prints the
same bytes as one on sixteen (the global rule for threads); the time goes to stderr. Exit 0 when every disc is
SAME, 1 when any is not, 2 for a usage error.

Reuses round sdk01-r3's throwaway build/s03vdp/dumps.py (s03-janus-vdp, 118 discs, ~100 s on 12 threads):
framecheck's emulator options and run_emulator, the digest of a run's folder.
"""

import argparse
import concurrent.futures
import configparser
import copy
import hashlib
import os
import pathlib
import shutil
import sys
import time

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
import framecheck  # noqa: E402

HERE = pathlib.Path(__file__).resolve().parent
REPO = HERE.parent.parent
DEFAULT_DISCS = HERE / "compare_builds.txt"
DEFAULT_OUT = REPO / "build" / "compare_builds"
# SDK discs are still in the BIOS at 780 frames: the program starts near frame 855.
DEFAULT_FRAMES = 1380
# Half of the machine's 32 logical cores, the project's rule for threads: each thread waits on one emulator process.
MAX_THREADS = 16
# The three runs of a disc: A, A again (the control) and B.
RUNS = ("a", "a2", "b")


def read_discs(path, build_a):
	"""The discs of the list in its order: [(key, BIOS word or None)], key the cue relative to build A with '/'.
	Raises ValueError for a missing list, a bad BIOS word or a glob that matches nothing."""
	if not path.is_file():
		raise ValueError("%s: no such disc list" % path)
	discs, seen = [], set()
	for number, line in enumerate(path.read_text(encoding="utf-8").splitlines(), 1):
		line = line.strip()
		if not line or line.startswith("#"):
			continue
		parts = line.split()
		if len(parts) > 2 or (len(parts) == 2 and parts[1] not in framecheck.BIOS_FILES):
			raise ValueError("%s:%d: '%s' is not '<glob> [%s]'" % (path, number, line, "|".join(framecheck.BIOS_FILES)))
		matches = sorted(p for p in build_a.glob(parts[0]) if p.is_file())
		if not matches:
			raise ValueError("%s:%d: %s matches no disc in %s" % (path, number, parts[0], build_a))
		for cue in matches:
			key = cue.relative_to(build_a).as_posix()
			if key not in seen:
				seen.add(key)
				discs.append((key, parts[1] if len(parts) == 2 else None))
	return discs


def bios_folder(args, run):
	"""Where us, eur and jp are: --bios-dir, else the config's [bios] dir; None when neither says."""
	if args.bios_dir:
		return framecheck._config_path(args.bios_dir)
	ini = configparser.ConfigParser()
	if run.config.is_file():
		ini.read(run.config, encoding="utf-8")
	folder = ini.get("bios", "dir", fallback="").strip()
	return framecheck._config_path(folder) if folder else None


def runs_for(args, run, words):
	"""A Run for each BIOS word of the list: None is the run itself, a region a copy on that region's file."""
	out = {None: run}
	for word in sorted(set(w for w in words if w is not None)):
		folder = bios_folder(args, run)
		if folder is None:
			raise ValueError("the list asks for the %s BIOS: no BIOS folder: give --bios-dir, or [bios] dir in %s"
				% (word, run.config))
		bios = folder / framecheck.BIOS_FILES[word]
		if not bios.is_file():
			raise ValueError("%s: no such BIOS" % bios)
		out[word] = copy.copy(run)
		out[word].bios = str(bios)
	return out


def run_disc(run, cue, folder, frames):
	"""One disc on one build: its frame and dump into folder; the emulator's exit code."""
	dump = folder / "dump"
	dump.mkdir(parents=True, exist_ok=True)
	code, _, _ = framecheck.run_emulator(run, cue, frames, folder / "frame.png", dump_dir=dump)
	return code


def digest(folder):
	"""{path relative to folder with '/': sha256} of every file under it: the run's frame and dump."""
	out = {}
	for f in sorted(folder.rglob("*")):
		if f.is_file():
			out[f.relative_to(folder).as_posix()] = hashlib.sha256(f.read_bytes()).hexdigest()
	return out


def differing(x, y):
	"""The files two digests disagree on, one missing from either included, sorted."""
	return sorted(k for k in set(x) | set(y) if x.get(k) != y.get(k))


def verdict(key, codes, folders):
	"""(kind, line) of one disc from its runs' exit codes and folders."""
	failed = ["%s exit %d" % (r, codes[r]) for r in RUNS if r in codes and codes[r] != 0]
	if failed:
		return "failed", "FAILED %s: %s" % (key, "; ".join(failed))
	if "b" not in codes:
		return "missing", "MISSING %s: not in build B" % key
	a, a2, b = (digest(folders[r]) for r in RUNS)
	files = differing(a, a2)
	if files:
		return "unstable", "UNSTABLE %s: %s" % (key, ", ".join(files))
	files = differing(a, b)
	if files:
		return "differ", "DIFF %s: %s" % (key, ", ".join(files))
	return "same", "SAME %s" % key


def main():
	ap = argparse.ArgumentParser(description="Runs a list of discs on two SDK builds and says which discs' frame or "
		"dump differ, with a second run of build A as the control (#743).")
	ap.add_argument("build_a", help="the first SDK build folder")
	ap.add_argument("build_b", nargs="?", help="the second SDK build folder; build A with --emulator-b")
	ap.add_argument("--emulator-b", metavar="native|htmlsaturn|PATH", help="the emulator B runs on, as --emulator takes "
		"it (#766): the same discs on two emulators (default: the one A runs on)")
	ap.add_argument("--discs", metavar="LIST", help="the disc list (default: %s beside this script)" % DEFAULT_DISCS.name)
	ap.add_argument("--frames", type=int, default=DEFAULT_FRAMES, help="frames each disc runs (default: %(default)s)")
	ap.add_argument("--out", metavar="DIR", help="where the runs go (default: build/compare_builds)")
	ap.add_argument("--threads", type=int, default=min(MAX_THREADS, (os.cpu_count() or 2) // 2 or 1),
		help="emulators at once (default: %(default)s)")
	framecheck.add_emulator_args(ap)
	args = ap.parse_args()
	if args.build_b is None and args.emulator_b is None:
		ap.error("nothing to compare: give build B, or --emulator-b")

	build_a = pathlib.Path(args.build_a)
	build_b = pathlib.Path(args.build_b) if args.build_b else build_a
	try:
		for build in (build_a, build_b):
			if not build.is_dir():
				raise ValueError("%s: no such build folder" % build)
		if args.threads < 1:
			raise ValueError("--threads %d: at least 1" % args.threads)
		discs = read_discs(pathlib.Path(args.discs) if args.discs else DEFAULT_DISCS, build_a)
		run = framecheck.resolve_run(args)
		words = [word for _, word in discs]
		run_of = {"a": runs_for(args, run, words)}
		run_of["a2"] = run_of["b"] = run_of["a"]
		if args.emulator_b is not None:
			args_b = copy.copy(args)
			args_b.emulator = args.emulator_b
			run_b = framecheck.resolve_run(args_b)
			if pathlib.Path(run_b.path).resolve() == pathlib.Path(run.path).resolve() and build_b == build_a:
				raise ValueError("--emulator-b %s: A's own emulator, on A's own discs" % args.emulator_b)
			run_of["b"] = runs_for(args_b, run_b, words)
			print("compare_builds: A on %s\ncompare_builds: B on %s" % (run, run_b), file=sys.stderr, flush=True)
	except ValueError as e:
		print("compare_builds: %s" % e, file=sys.stderr)
		return 2

	out = pathlib.Path(args.out) if args.out else DEFAULT_OUT
	for r in RUNS:
		shutil.rmtree(out / r, ignore_errors=True)

	# Every run of every disc in one pool; the results are read back in the order the runs were submitted, never in
	# the order they finish, so the report doesn't depend on the threads.
	jobs = []
	for key, word in discs:
		stem = key[:-len(".cue")] if key.endswith(".cue") else key
		for r in RUNS:
			cue = (build_b if r == "b" else build_a) / key
			if r == "b" and not cue.is_file():
				continue
			jobs.append((key, r, run_of[r][word], cue, out / r / stem))
	start = time.monotonic()
	with concurrent.futures.ThreadPoolExecutor(max_workers=args.threads) as pool:
		futures = [pool.submit(run_disc, job_run, cue, folder, args.frames) for _, _, job_run, cue, folder in jobs]
		codes = [f.result() for f in futures]
	print("compare_builds: %d runs on %d threads in %.1f s" % (len(jobs), args.threads, time.monotonic() - start),
		file=sys.stderr, flush=True)

	by_disc = {}
	for (key, r, _, _, folder), code in zip(jobs, codes):
		by_disc.setdefault(key, ({}, {}))
		by_disc[key][0][r] = code
		by_disc[key][1][r] = folder
	counts = dict.fromkeys(("same", "differ", "unstable", "missing", "failed"), 0)
	for key, _ in discs:
		kind, line = verdict(key, *by_disc[key])
		counts[kind] += 1
		print(line)
	print("%d discs: %d same, %d differ, %d unstable, %d missing, %d failed" % (len(discs), counts["same"],
		counts["differ"], counts["unstable"], counts["missing"], counts["failed"]))
	return 0 if counts["same"] == len(discs) else 1


if __name__ == "__main__":
	sys.exit(main())
