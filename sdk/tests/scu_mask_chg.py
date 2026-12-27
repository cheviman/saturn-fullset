#!/usr/bin/env python3
"""
Name:         scu_mask_chg.py
Description:  The SCU mask change disc (cheviman/saturn-chevoz#288) on the native emulator. Checks the controls whose
              answers are known: page 1's (the console's rows of 0.2.0) and page 2's a0, a2, b0, c0 and d0. The other
              rows of page 2 are what the native gives, printed to set beside the console's photo: not expected values.
Version:      0.1.0
Created:      26-12-2026
Modified:     26-12-2026
Author:       Sebastian Toyos

    py sdk/tests/scu_mask_chg.py <scu_mask_chg.cue> --emulator <chevoz_headless> --bios <file>
"""

import probe_run


def main():
	lines = probe_run.run(__doc__, 9000, "mask_chg done")
	for line in lines:
		if line.startswith("mask_chg "):
			print("native " + line[9:])
	page1 = next((l for l in lines if l.startswith("mask_chg page1 control ")), "")
	done = next(l for l in lines if l.startswith("mask_chg done"))
	probe_run.report([
		(page1.startswith("mask_chg page1 control 0 of "), "page 1's controls"),
		(done == "mask_chg done hold control 0 off", "page 2's controls (a0, a2, b0, c0, d0)"),
	])


if __name__ == "__main__":
	main()
