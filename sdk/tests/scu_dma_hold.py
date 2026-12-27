#!/usr/bin/env python3
"""
Name:         scu_dma_hold.py
Description:  The SCU DMA hold disc (cheviman/saturn-chevoz#216) on the native emulator, run a fixed number of frames,
              past the held table's start. Checks the control: the table with a legal second entry ends with no
              illegal bit. Then what came after it, as the native gives it: the slave's lines and the master's cached
              lines. Not expected values.
Version:      0.1.0
Created:      26-12-2026
Modified:     26-12-2026
Author:       Sebastian Toyos

    py sdk/tests/scu_dma_hold.py <scu_dma_hold.cue> --emulator <chevoz_headless> --bios <file>
"""

import argparse
import pathlib
import subprocess
import sys
import tempfile

import framecheck
import probe_run
import sci_project

FRAMES = 2400


def main():
	p = argparse.ArgumentParser(description=__doc__)
	p.add_argument("cue", type=pathlib.Path)
	framecheck.add_emulator_args(p)
	a = p.parse_args()
	emu = framecheck.resolve_run(a)
	with tempfile.TemporaryDirectory() as tmp:
		out = pathlib.Path(tmp) / "sci.txt"
		r = subprocess.run([str(emu.path), str(a.cue), str(FRAMES), emu.bios, "--sci-out", str(out)],
			capture_output=True, text=True)
		if r.returncode != 0 or not out.is_file():
			sys.exit(f"FAIL: the emulator exited {r.returncode}\n{r.stderr[-2000:]}")
		sci = list(sci_project.parse_sci_out(out))
	text = {cpu: bytes(b for (_, c, _, b) in sci if c == cpu).decode("ascii", errors="replace").split("\n")
		for cpu in ("master", "slave")}
	master, slave = text["master"], text["slave"]
	control = next((i for i, l in enumerate(master) if l.startswith("hold control")), None)
	if control is None:
		sys.exit(f"FAIL: \"hold control\" never came in {FRAMES} frames")
	after = [l for l in master[control + 1:] if l]
	print("native " + master[control][5:])
	print(f"native after the held table starts: master {after}, slave {[l for l in slave[1:] if l]}")
	probe_run.report([(master[control].startswith("hold control OK"), "the legal table ends, with no illegal bit")])


if __name__ == "__main__":
	main()
