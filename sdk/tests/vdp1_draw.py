#!/usr/bin/env python3
"""
Name:         vdp1_draw.py
Description:  The VDP1 drawing disc (cheviman/saturn-chevoz#168, #175, #234, #227) on the native emulator. Checks the
              controls: the level and 45 degree lines' dots, the twelve polygons run whole, and the list that ends.
              Every other row is what the native gives, printed to set beside the console's photos: not expected values.
Version:      0.1.0
Created:      26-12-2026
Modified:     26-12-2026
Author:       Sebastian Toyos

    py sdk/tests/vdp1_draw.py <vdp1_draw.cue> --emulator <chevoz_headless> --bios <file>
"""

import probe_run


def main():
	lines = probe_run.run(__doc__, 6000, "draw done")
	for line in lines:
		if line.startswith("draw "):
			print("native " + line[5:])
	done = next(l for l in lines if l.startswith("draw done"))
	probe_run.report([(done == "draw done control OK", "the level and 45 degree lines, the whole list, the list that ends")])


if __name__ == "__main__":
	main()
