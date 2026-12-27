#!/usr/bin/env python3
"""
Name:         line_timing.py
Description:  The line timing disc (cheviman/saturn-chevoz#170, #302, #301) on the native emulator. Checks the
              controls: VCNT counts the display from 0 a line a value, and the CPU's latch in the V-Blank-IN's handler
              reads line 224. Every other row is what the native gives, printed to set beside the console's photos: not
              expected values.
Version:      0.1.0
Created:      26-12-2026
Modified:     26-12-2026
Author:       Sebastian Toyos

    py sdk/tests/line_timing.py <line_timing.cue> --emulator <chevoz_headless> --bios <file>
"""

import probe_run


def main():
	lines = probe_run.run(__doc__, 9000, "line done")
	for line in lines:
		if line.startswith("line "):
			print("native " + line[5:])
	done = next(l for l in lines if l.startswith("line done"))
	probe_run.report([(done == "line done control OK", "the display's VCNT run and line 224 at V-Blank-IN")])


if __name__ == "__main__":
	main()
