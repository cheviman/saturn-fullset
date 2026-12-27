#!/usr/bin/env python3
"""
Name:         scu_dma_off.py
Description:  The SCU DMA off a long word disc (cheviman/saturn-chevoz#278) on the native emulator. Checks the known
              answers: page 1's console rows (scu_dma_off 0.1.0 of 16-12-2026) and the two exact copies with DxWA
              010B. The other rows are what the native gives, printed to set beside the console's photo: they are not
              expected values.
Version:      0.1.0
Created:      26-12-2026
Modified:     26-12-2026
Author:       Sebastian Toyos

    py sdk/tests/scu_dma_off.py <scu_dma_off.cue> --emulator <chevoz_headless> --bios <file>
"""

import probe_run

# The console's (scu_dma_off 0.1.0's photo, 16-12-2026, as emu's system_bus.cpp has it under saturn-chevoz#281).
CONSOLE = {
	"o22": "a5a51213 a5a5a5a5 a5a5a5a5", "o02": "a5a51011 a5a5a5a5 a5a5a5a5",
	"o20": "1213a5a5 a5a5a5a5 a5a5a5a5", "o01": "a510a5a5 a5a5a5a5 a5a5a5a5",
	"o03": "a5a5a510 a5a5a5a5 a5a5a5a5", "o24": "a5a51213 1415a5a5 a5a5a5a5",
	"o04": "a5a51011 1213a5a5 a5a5a5a5", "o26": "a5a51213 14151617 a5a5a5a5",
	"o08": "a5a51011 16171415 a5a5a5a5",
}


def main():
	lines = probe_run.run(__doc__, 6000, "dma_off done")
	rows = {}
	for line in lines:
		f = line.split()
		if len(f) > 2 and f[0] == "dma_off":
			rows[f[1]] = " ".join(f[2:])
	for name, row in rows.items():
		print(f"native {name:4} {row}")
	checks = [(rows.get(n, "").startswith(w + " "), f"{n}: the console's {w}") for n, w in CONSOLE.items()]
	checks.append((rows.get("done", "") == "control OK", "c08 and c16 copied exactly"))
	probe_run.report(checks)


if __name__ == "__main__":
	main()
