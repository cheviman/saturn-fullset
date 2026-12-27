"""
Name:         probe_run.py
Description:  What the console probes' checkers share: runs a probe's disc (a built .cue) on the native emulator
              until the program's last line and returns the master's SCI text as lines. The emulator and the BIOS are
              framecheck's arguments (--emulator, --config, --bios).
Version:      0.1.0
Created:      26-12-2026
Modified:     26-12-2026
Author:       Sebastian Toyos
"""

import argparse
import subprocess
import sys
import tempfile
from pathlib import Path

import framecheck
import sci_project


def run(doc, frames, last_line, argv=None):
	"""Parses <cue> and the emulator's arguments, runs the disc and returns the master's lines. Exits on a failure:
	a run that never sends last_line is one."""
	p = argparse.ArgumentParser(description=doc)
	p.add_argument("cue", type=Path, help="the disc built from this probe")
	framecheck.add_emulator_args(p)
	p.add_argument("--cart", help="the cartridge in the emulator's slot (chevoz_headless's --cart)")
	a = p.parse_args(argv)
	emu = framecheck.resolve_run(a)
	with tempfile.TemporaryDirectory() as tmp:
		out = Path(tmp) / "sci.txt"
		cmd = [str(emu.path), str(a.cue), str(frames), emu.bios, "--sci-out", str(out),
			"--sci-until-prefix", last_line]
		if a.cart:
			cmd += ["--cart", a.cart]
		r = subprocess.run(cmd, capture_output=True, text=True)
		if r.returncode != 0 or not out.is_file():
			sys.exit(f"FAIL: the emulator exited {r.returncode}\n{r.stderr[-2000:]}")
		text = bytes(b for (_, cpu, _, b) in sci_project.parse_sci_out(out) if cpu == "master")
	lines = text.decode("ascii", errors="replace").split("\n")
	lines = [l.rstrip("\r") for l in lines]
	if not any(l.startswith(last_line) for l in lines):
		sys.exit(f"FAIL: \"{last_line}\" never came in {frames} frames")
	return lines


def report(checks):
	"""checks: (ok, what) of the known answers. Prints each and exits 1 if one fails."""
	bad = 0
	for ok, what in checks:
		print(("ok   " if ok else "FAIL ") + what)
		bad += 0 if ok else 1
	sys.exit(1 if bad else 0)
