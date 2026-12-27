#!/usr/bin/env python3
"""
Name:         scu_dsp_timing.py
Description:  The SCU DSP disc (cheviman/saturn-chevoz#224, #225, #277) on the native emulator. Checks the controls:
              the SH-2 loop of 4,000 cycles reads about 500 counts. PPAF after END, ENDI, a PC load and a step, and DSTA beside the levels and the DSP, are
              printed as the native gives them, to set beside the console's photo: not expected values.
Version:      0.1.0
Created:      26-12-2026
Modified:     26-12-2026
Author:       Sebastian Toyos

    py sdk/tests/scu_dsp_timing.py <scu_dsp_timing.cue> --emulator <chevoz_headless> --bios <file>
"""

import probe_run


def main():
	lines = probe_run.run(__doc__, 9000, "dsp done")
	for line in lines:
		if line.startswith(("dsp ppaf ", "dsp dsta ", "dsp wait ", "dsp time ")):
			print("native " + line[4:])
	control = next((l for l in lines if l.startswith("dsp time SH2 4000 cyc ")), "")
	ticks = int(control.split()[-1]) if control else 0
	probe_run.report([(495 <= ticks <= 515, f"the SH-2 loop of 4000 cycles: {ticks} counts of phi/8")])


if __name__ == "__main__":
	main()
