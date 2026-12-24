#!/usr/bin/env python3
"""
Name:         cd_ahead.py
Description:  A file read in pieces in one trip of the drive (#1023), on the native emulator with the console's drive:
              writes the files, builds sdk/tests/cd_ahead's three discs, runs them and checks each case's bytes, the
              Plays it sent and its time.
Version:      0.1.0
Created:      24-12-2026
Modified:     24-12-2026
Author:       Sebastian Toyos

The reference for the bytes is the files' pattern, checked by the disc. The times are compared with the file read in one
go and with the same pieces read with a Play each, both in the same run: the emulator's drive takes the console's time
to seek (cheviman/saturn-chevoz#284), 131 ms from a pause with the pickup where it was left, so an emulator without it
doesn't pass. The Plays come from its --events, between the disc's marks.

The controls: cd_ahead_plain reads the pieces a Play each, and every case that must be one trip fails; cd_ahead_stale
doesn't end the trip for the program's own Play, which then must get the trip's sectors.

    py sdk/tests/cd_ahead.py <build> [--keep FOLDER] [emulator options]
"""

import argparse
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import framecheck
import sci_project
from sci_out import parse_sci_out
from sh2_cache import read_header

PROJECT = "cd_ahead"
DISCS = ("cd_ahead", "cd_ahead_plain", "cd_ahead_stale")
# The runs at a time: each is an emulator.
JOBS = 3
# SDK discs reach their program around frame 855. cd_ahead_plain takes the longest, most of its cases 10.6 s of the drive
# and "slow" 13.1: some 155 s. A run ends at the last line.
FRAMES = 11500
LAST_LINE = "done"

# The Plays each case sends. STOPPED, PLAYED, FOPEN, BACKGROUND, INIT and CROSSED end the trip once, so the file takes a
# second Play; READ ends it at each of its 8 reads of another file, a Play each; FOPEN's own file takes one:
# picolibc's fread of 40 sectors is one read() (fast-bufio, #917). BACK's pieces are a Play each.
PLAYS = {
	"CA_WHOLE": 1, "CA_PLAIN": 61, "CA_PIECED": 1, "CA_FREAD": 1, "CA_HANDLER": 1, "CA_SLOW": 1, "CA_STOPPED": 2,
	"CA_BACK": 8, "CA_READ": 17, "CA_PLAYED": 3, "CA_OWN": 1, "CA_FOPEN": 3, "CA_BACKGROUND": 3, "CA_INIT": 2,
	"CA_CROSSED": 2,
}
# How much longer than the file in one go the same file in pieces may take, and in stdio's: in a trip a piece waits for
# nothing but its sectors.
OVER = 1.05
# The least a Play from a pause costs each piece, ms: the console's 131 (CD_SEEK_CONSOLE_US at 0 sectors) less a step.
PLAY_MS = 120


def pattern(h, tag, size):
	"""A file's bytes: word i of sector k is tag | k << CA_TAG_SECTOR_SHIFT | i, big-endian."""
	per_sector = h["CA_SECTOR_BYTES"] // 4
	return b"".join((tag | ((w // per_sector) << h["CA_TAG_SECTOR_SHIFT"]) | (w % per_sector)).to_bytes(4, "big")
		for w in range(size // 4))


def run_disc(run, base, disc, h):
	"""The disc's lines and the Plays of each case, by its number."""
	out = base / f"{disc}-sci-out.txt"
	cmd = [str(run.path), str(base / "build" / f"{disc}.cue"), str(FRAMES), run.bios, "--sci-out", str(out),
		f"--events=0-{FRAMES}", *sci_project.until_args(run, LAST_LINE)]
	plays = {}
	mark = None
	with open(base / f"{disc}-stderr.txt", "w", encoding="utf-8") as errors, \
			subprocess.Popen(cmd, stdout=subprocess.PIPE, stderr=errors, text=True) as p:
		for line in p.stdout:
			if not line.startswith("ev cmd cr="):
				continue
			cr = [int(w, 16) for w in line[len("ev cmd cr="):].split()[:4]]
			if cr[0] == h["CA_GET_MODE"]:
				mark = cr[2] >> 8
			elif mark is not None and cr[0] >> 8 == h["CA_PLAY"]:
				plays[mark] = plays.get(mark, 0) + 1
	if p.returncode:
		raise sci_project.ProjectError(f"FAIL {disc}: exit {p.returncode}")
	text = bytes(b for (_, cpu, _, b) in parse_sci_out(out) if cpu == "master")
	return text.decode("ascii", errors="replace").split("\n"), plays


def check(h, lines, plays):
	"""(what, problem or None) for each case, and its (ok, ms)."""
	got = {int(f[1]): (int(f[2]), int(f[3]) / 1000) for f in (line.split() for line in lines)
		if len(f) == 4 and f[0] == "case"}
	results = {}
	for name, want in PLAYS.items():
		n = h[name]
		if n not in got:
			results[name] = (f"{name}: no line", "missing")
			continue
		ok, ms = got[n]
		problems = []
		if not ok:
			problems.append("wrong bytes, or a call that failed")
		if plays.get(n, 0) != want:
			problems.append(f"not {want} Plays")
		whole = got.get(h["CA_WHOLE"], (0, 0))[1]
		plain = got.get(h["CA_PLAIN"], (0, 0))[1]
		if name in ("CA_PIECED", "CA_FREAD", "CA_HANDLER") and ms > whole * OVER:
			problems.append(f"over {OVER} times the {whole:.0f} ms of the file in one go")
		if name == "CA_PIECED" and plain - ms < (h["CA_PIECES"] - 1) * PLAY_MS:
			problems.append(f"the pieces with a Play each, {plain:.0f} ms, aren't {PLAY_MS} ms a piece longer")
		results[name] = (f"{name}: {ms:.1f} ms, {plays.get(n, 0)} Plays", "; ".join(problems) or None)
	return results


def main():
	parser = argparse.ArgumentParser(description="A file read in pieces in one trip of the drive (#1023).")
	parser.add_argument("reference", help="the reference build of the sdk (its CMakeCache.txt)")
	parser.add_argument("--keep", metavar="FOLDER", help="run in this folder and keep it")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()

	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(f"cd_ahead.py: {e}")
		return 2
	print(f"emulator: {run}")
	if run.kind != "native":
		print("cd_ahead.py: --events and --sci-out are the native emulator's (chevoz_headless)", file=sys.stderr)
		return 2

	project = Path(__file__).resolve().parent / PROJECT
	h = read_header(project / "cd_ahead_test.h", prefix="CA_")
	base = sci_project.folder(args.keep, "janus-cd_ahead-")
	try:
		files = base / "files"
		files.mkdir(exist_ok=True)
		(files / "FILE.BIN").write_bytes(pattern(h, h["CA_FILE_TAG"], h["CA_FILE_SIZE"]))
		(files / "OTHER.BIN").write_bytes(pattern(h, h["CA_OTHER_TAG"], h["CA_OTHER_SIZE"]))
		_sdk, entries = sci_project.sdk_folder(args.reference)
		sci_project.build(entries, project, base, [f"-DCD_AHEAD_FILES={files.as_posix()}"])

		with ThreadPoolExecutor(JOBS) as pool:
			runs = dict(zip(DISCS, pool.map(lambda disc: run_disc(run, base, disc, h), DISCS)))

		failed = 0
		for disc, (lines, plays) in runs.items():
			if LAST_LINE not in lines:
				failed += 1
				print(f"FAIL {disc}: it did not reach its end\n" + "\n".join(lines[-10:]))
			for line in lines:
				if line.startswith("the whole file"):
					failed += 1
					print(f"FAIL {disc}: {line}")
			results = check(h, lines, plays)
			if disc == "cd_ahead":
				must_fail = ()
			elif disc == "cd_ahead_plain":
				must_fail = ("CA_PIECED", "CA_HANDLER", "CA_SLOW", "CA_OWN")
			else:
				must_fail = ("CA_PLAYED",)
			for name, (what, problem) in results.items():
				if disc == "cd_ahead" or name in must_fail:
					wrong = (problem is None) == (name in must_fail)
					failed += wrong
					print(("FAIL " if wrong else "ok   ") + f"{disc}: {what}" + (f" ({problem})" if problem else ""))
		if failed:
			print(f"FAIL {failed} checks")
			return 1
		print("ok")
		return 0
	except sci_project.ProjectError as e:
		print(e)
		return 1
	finally:
		sci_project.remove(args.keep, base)


if __name__ == "__main__":
	sys.exit(main())
