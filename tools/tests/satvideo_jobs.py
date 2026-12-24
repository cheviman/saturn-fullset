#!/usr/bin/env python3
"""
Name:         satvideo_jobs.py
Description:  satvideo writes the same file with one thread and with any number (#987): clips made here, with cuts, a
              moving picture and noise, in 256 colours and in RGB555, encoded with --jobs 1 and with others.
Version:      0.1.0
Created:      24-12-2026
Author:       Sebastian Toyos

    python3 tools/tests/satvideo_jobs.py <satvideo> [--against <another satvideo>]

--against: an encoder from before a change, whose files must be the same too; it is run without --jobs. The control: the
same clip at a rate a little lower must give another file, and not the same as any of the clip's. No ffmpeg is needed.
"""

import argparse
import hashlib
import os
import subprocess
import sys
import tempfile
import time
from pathlib import Path

WIDTH, HEIGHT, FRAMES, CUT = 160, 112, 24, 13
# One thread; two and three, where lambda's search goes one and two steps ahead; more than its parts ever are; and the
# default, one a core.
JOBS = ("1", "2", "3", "7", "16", "61", None)
# The LCG of make_song.py, taken by its high bits: the noise is the same on every system.
LCG_MULTIPLIER, LCG_INCREMENT, LCG_MASK = 1103515245, 12345, 0x7FFFFFFF


def clip():
	"""RGB24 frames: rings that move over a gradient, another picture from CUT on, and some noise in both."""
	state, out = 1, bytearray()
	for n in range(FRAMES):
		for y in range(HEIGHT):
			for x in range(WIDTH):
				state = (state * LCG_MULTIPLIER + LCG_INCREMENT) & LCG_MASK
				noise = (state >> 20) % 12
				dx, dy = x - 40 - 3 * n, y - 50 - n
				ring = (dx * dx + dy * dy) // 90 % 2 * 70
				if n < CUT:
					out += bytes((x + ring, 2 * y + noise, 90 + ring))
				else:
					out += bytes((200 - y + noise, (x * y) // 90 % 256, 30 + ((x + 4 * n) // 16 % 2) * 120))
	return bytes(out)


def encode(satvideo, raw, out, *options):
	start = time.monotonic()
	run = subprocess.run([satvideo, "encode", str(raw), str(out), "--raw", "--size", f"{WIDTH}x{HEIGHT}", *options],
		capture_output=True, text=True)
	if run.returncode:
		sys.exit(f"FAIL satvideo {' '.join(options)}: exit {run.returncode}: {run.stderr.strip()}")
	return hashlib.sha256(out.read_bytes()).hexdigest()[:16], time.monotonic() - start


def main():
	parser = argparse.ArgumentParser(description="satvideo's file doesn't depend on its threads (#987).")
	parser.add_argument("satvideo")
	parser.add_argument("--against", metavar="SATVIDEO", help="another satvideo, whose files must be the same")
	args = parser.parse_args()
	args.satvideo = str(Path(args.satvideo).resolve())
	failures = 0
	with tempfile.TemporaryDirectory() as tmp:
		raw, out = Path(tmp) / "clip.rgb", Path(tmp) / "clip.svd"
		raw.write_bytes(clip())
		# At 60 KB/s lambda has to be searched; at 20 its search ends elsewhere; 0 for adapt trains on whole scenes.
		for options in (("--format", "p8", "--rate", "60"), ("--format", "rgb555", "--rate", "60"),
				("--format", "p8", "--rate", "20", "--adapt", "0")):
			what = " ".join(options)
			files = {}
			for jobs in JOBS:
				digest, seconds = encode(args.satvideo, raw, out, *options, *(("--jobs", jobs) if jobs else ()))
				files.setdefault(digest, []).append(jobs or f"default ({os.cpu_count()})")
				if jobs in ("1", None):
					print(f"     {what}: {seconds:.2f} s with {jobs or 'the default'}")
			if args.against:
				files.setdefault(encode(args.against, raw, out, *options)[0], []).append("--against")
			if len(files) != 1:
				failures += 1
				print(f"FAIL {what}: {files}")
			else:
				print(f"ok   {what}: {len(JOBS)} thread counts, one file, {next(iter(files))}")
			lower = [*options]
			lower[3] = str(int(options[3]) - 5)
			if encode(args.satvideo, raw, out, *lower)[0] in files:
				failures += 1
				print(f"FAIL {what}: the control, at a lower rate, gives the same file")
	print("satvideo_jobs: failed" if failures else "satvideo_jobs: passed")
	return 1 if failures else 0


if __name__ == "__main__":
	sys.exit(main())
