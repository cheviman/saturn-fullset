#!/usr/bin/env python3
"""
Name:         sci_until.py
Description:  The native headless's --sci-until (#621) on a disc: the SCI test's disc (sdk/tests/sci, #149) run with
              its fixed frames and --sci-out, then with --sci-until for a line each CPU sends. Each cut run must stop
              at the end of the frame in which the line came, its file the fixed run's lines up to that frame and
              no others; its control, a line the program never sends, runs to the frame cap, says so, and its file
              is the fixed run's whole.
Version:      0.1.0
Created:      09-12-2026
Modified:     09-12-2026
Author:       Sebastian Toyos

The frame the line came in is worked out here from the fixed run's file with the rule the issue states (a line ended
by "\\n", a "\\r" before it part of the end), not read from the cut run: the fixed run is the same run, and the cut one
must be its beginning. The program and its lines are sci_out.py's: the master sends TEXT twice, at 9600 and at 600
bit/s, the slave SLAVE_TEXT once; the first line equal to the watched one stops the run.

    py sdk/tests/sci_until.py <reference build> [--keep <folder>] [emulator options]
"""

import argparse
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

import framecheck
import sci_project
from sci_out import FRAMES, SLAVE_TEXT, TEXT, parse_sci_out

# The lines watched: the master's TEXT and the slave's SLAVE_TEXT without their "\r\n", and the control's, a line
# the program never sends (sci/main.c sends those two texts and nothing else).
CASES = (("the master's line", TEXT.decode().rstrip("\r\n"), True),
	("the slave's line", SLAVE_TEXT.decode().rstrip("\r\n"), True),
	("control, a line never sent", "SCI #621 never", False))


def line_frame(lines, text):
	"""The frame in which either CPU first sends a line equal to text, by the issue's rule, or None."""
	current = {"master": b"", "slave": b""}
	for frame, cpu, _cycle, byte in lines:
		if byte == 0x0A:
			line = current[cpu]
			current[cpu] = b""
			if line == text.encode() or line == text.encode() + b"\r":
				return frame
		else:
			current[cpu] += bytes((byte,))
	return None


def run(run_args, cue, out_file, extra=()):
	cmd = [str(run_args.path), str(cue), str(FRAMES), run_args.bios, "--sci-out", str(out_file), *extra]
	r = subprocess.run(cmd, capture_output=True, text=True)
	if r.returncode != 0:
		raise sci_project.ProjectError(f"FAIL {cue.name}: exit {r.returncode}\n{r.stderr[-2000:]}")
	return r.stderr


def main():
	parser = argparse.ArgumentParser(description="The native headless's --sci-until (#621).")
	parser.add_argument("reference", help="the reference build of the sdk (its CMakeCache.txt)")
	parser.add_argument("--keep", metavar="FOLDER", help="run in this folder and keep it")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()
	try:
		run_args = framecheck.resolve_run(args)
	except ValueError as e:
		print(f"sci_until.py: {e}")
		return 2
	if run_args.kind != "native":
		print("sci_until.py: --sci-until is the native emulator's (chevoz_headless, #621)", file=sys.stderr)
		return 2

	keep = Path(args.keep).resolve() if args.keep else None
	base = keep if keep else Path(tempfile.mkdtemp(prefix="janus-sci-until-"))
	base.mkdir(parents=True, exist_ok=True)
	failed = 0
	try:
		_sdk, entries = sci_project.sdk_folder(args.reference)
		sci_project.build(entries, Path(__file__).resolve().parent / "sci", base)
		cue = base / "build" / "sci_out.cue"
		fixed_file = base / "fixed.txt"
		run(run_args, cue, fixed_file)
		fixed_text = fixed_file.read_bytes()
		fixed = parse_sci_out(fixed_file)
		print(f"the fixed run: {FRAMES} frames, {len(fixed)} characters, the last in frame {fixed[-1][0]}")
		for number, (name, text, sent) in enumerate(CASES):
			expected = line_frame(fixed, text)
			if (expected is not None) != sent:
				print(f"FAIL {name}: the fixed run {'never sends' if sent else 'sends'} {text!r}")
				failed += 1
				continue
			cut_file = base / f"cut-{number}.txt"
			log = run(run_args, cue, cut_file, ("--sci-until", text))
			cut_text = cut_file.read_bytes()
			cut_count = cut_text.count(b"\n")
			if sent:
				# The fixed run's lines of the frames up to the line's, and nothing after: the same run, cut sooner.
				want = b"".join(l + b"\n" for l in fixed_text.split(b"\n") if l and int(l.split(b" ", 1)[0]) <= expected)
				said = f"the line came in frame {expected}; the run stopped at its end"
				want_count = want.count(b"\n")
				good = cut_text == want and said in log
				print(f"{'ok  ' if good else 'FAIL'} {name} {text!r}: " + (
					f"stopped at the end of frame {expected}, its file the fixed run's first {want_count} "
					f"characters, of {len(fixed)}" if good else
					f"the log says {log.strip().splitlines()[-1:]!r}, the file has {cut_count} characters "
					f"where the fixed run has {want_count} up to frame {expected}"
					+ ("" if cut_text == want else ", and they differ")))
			else:
				said = f"the line never came; the run went to the frame cap, {FRAMES} frames"
				good = cut_text == fixed_text and said in log
				print(f"{'ok  ' if good else 'FAIL'} {name} {text!r}: " + (
					"ran to the frame cap and failed, saying the line never came; its file is the fixed run's whole"
					if good else f"the log says {log.strip().splitlines()[-1:]!r}"
					+ ("" if cut_text == fixed_text else ", and its file isn't the fixed run's")))
			failed += not good
	except sci_project.ProjectError as e:
		print(e)
		return 1
	finally:
		if not keep:
			shutil.rmtree(base, ignore_errors=True)
	if failed:
		print(f"sci_until: {failed} failed")
		return 1
	print("sci_until: --sci-until stops at the end of the line's frame, and goes to the cap without it")
	return 0


if __name__ == "__main__":
	sys.exit(main())
