#!/usr/bin/env python3
"""
Name:         clock_change_nmi.py
Description:  The SMPC NMI disc (cheviman/saturn-chevoz#169) on the native emulator. Checks the control: NMIREQ with
              no clock change gives one NMI. Every row is printed as the native gives it (ticks to the NMI, to SF
              clear, NMIs; -1 none), to set beside the console's photo: not expected values.
Version:      0.1.0
Created:      26-12-2026
Modified:     26-12-2026
Author:       Sebastian Toyos

    py sdk/tests/clock_change_nmi.py <clock_change_nmi.cue> --emulator <chevoz_headless> --bios <file>
"""

import probe_run


def main():
	lines = probe_run.run(__doc__, 4000, "nmi done")
	for line in lines:
		if line.startswith("nmi "):
			print("native " + line[4:])
	probe_run.report([("nmi done control OK" in lines, "NMIREQ before any clock change gives its NMI")])


if __name__ == "__main__":
	main()
