#!/usr/bin/env python3
"""
Name:         cd_first_read.py
Description:  Runs sdk/tests/cd_first_read's two discs on the native emulator with each of its drives: a sector read right
              after cd_block_init(), and an overlay loaded by a program that never called it, must come right the first
              time (#1111).

              The control needs an emulator from before saturn-chevoz#365 (71034ea5), which answered WAIT to a setting
              sent while the block carried out the one before. Measured on 28-12-2026 with cd-block_cmds.c from before
              #1107 (d0b911ac8^), on the console's drive: with chevoz a918bbc6, and with the commit right before #365
              (1bdc272e), sector_read gave 128 (WAIT) and overlay_load -5; the commands on --log-source cdblock end
              ... 6000 4800 0000 4800, and no Play is sent. With main's library both discs pass there. With the SAROO's
              drive the old library passes too. From #365 on (71034ea5, and the emulator of main on that day) the old
              library passes on both drives, so no newer emulator can show this failure.
Version:      0.1.0
Created:      28-12-2026
Modified:     28-12-2026
Author:       Sebastian Toyos

    py sdk/tests/cd_first_read.py <build>/tests/cd_first_read [--drive console|ode|saroo] [emulator options]

Without --drive it runs with the console's drive and with the SAROO's.
"""

import argparse
import pathlib
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor

import framecheck
import sci_project

FRAMES = 1500
LAST_LINE = "cd_first_read done"
# Each disc and what it says, 0 for right.
DISCS = {"cd_first_read": ("init", "sector_read", "sector_is_ip"),
	"cd_first_read_overlay": ("overlay_load", "overlay_runs")}


def lines_of(run, cue, out, extra=()):
	"""What the master wrote on the SCI, by lines, up to the disc's last one."""
	r = subprocess.run([str(run.path), str(cue), str(FRAMES), run.bios, *extra, "--sci-out", str(out), "--sci-until",
		LAST_LINE], capture_output=True, text=True)
	if r.returncode != 0 or not out.is_file():
		sys.exit(f"FAIL: {cue.name}: the emulator exited {r.returncode}\n{r.stderr[-2000:]}")
	text = bytes(b for (_, cpu, _, b) in sci_project.parse_sci_out(out) if cpu == "master")
	return text.decode("ascii", errors="replace").split("\n")


def judge(lines, names):
	"""The faults of one disc's lines."""
	values = {}
	for line in lines:
		words = line.split()
		if len(words) == 3 and words[0] == "cd_first_read":
			values[words[1]] = int(words[2])
	faults = [f"{name} " + ("never came" if values.get(name) is None else f"gave {values[name]}")
		for name in names if values.get(name) != 0]
	if LAST_LINE not in lines:
		faults.append("never done")
	return faults


def main():
	parser = argparse.ArgumentParser(description="The first read after the CD block's start.")
	parser.add_argument("build", type=pathlib.Path)
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()
	run = framecheck.resolve_run(args)
	print(f"emulator: {run.path}")
	cases = [(disc, drive) for disc in DISCS for drive in ([args.drive] if args.drive else ["console", "saroo"])]
	with tempfile.TemporaryDirectory() as tmp, ThreadPoolExecutor(2) as pool:
		runs = [pool.submit(lines_of, run, args.build / f"{disc}.cue", pathlib.Path(tmp) / f"{disc}-{drive}.txt",
			("--drive", drive)) for disc, drive in cases]
		failed = 0
		for (disc, drive), job in zip(cases, runs):
			faults = judge(job.result(), DISCS[disc])
			failed += bool(faults)
			print(f"{'FAIL' if faults else 'ok  '} {disc}, {drive}'s drive" + (": " + ", ".join(faults) if faults else ""))
	print("cd_first_read: " + ("FAIL" if failed else "every first read right"))
	return 1 if failed else 0


if __name__ == "__main__":
	sys.exit(main())
