#!/usr/bin/env python3
"""
Name:         cd_replay.py
Description:  Builds sdk/tests/cd_replay and runs its disc on the emulator (#652): Play FAD S count N, then Play FAD S
              again while the first still reads, as Daytona USA's loader does (#365). Prints, for each case, which of
              the file's sectors came, in what order, and what the block answered to the second Play.
Version:      0.1.0
Created:      16-12-2026
Modified:     16-12-2026
Author:       Sebastian Toyos

What it judges: the control. CTL is cd_reads' pass R, whose answer the console's own block gave on 15-12-2026 (cd_reads
0.1.0 on a CD-R, SAROO CTRL 3000): the sectors held before the second Play, then the file again from its first sector
for the second Play's count. Every case's rows are printed beside the console's, where CONSOLE holds them: a case
the console answered is judged against it, one it hasn't is printed as open.

    py sdk/tests/cd_replay.py <repository's build of the sdk> [--emulator native|htmlsaturn|PATH] [--config INI]
        [--bios us|eur|jp|PATH] [--bios-dir DIR] [--drive console|ode] [--keep <folder>] [--build-only]

With --keep the disc stays in <folder>/build (cd_replay.cue), to burn on a CD-R.
"""

import argparse
import sys

import cd_probe
import framecheck


# SDK discs start their program about frame 855 with the console's drive (#634); six cases of a few dozen sectors,
# the drive paused between them, take a few hundred fields more.
FRAMES = 2400 + framecheck.DRIVE_BOOT_FRAMES

CASES = ("CTL", "D8", "D4", "D1", "D0", "NEXT")

# The console's own block's answers, by case: the sectors in the order taken. None where the console hasn't run the
# case. CTL's is cd_reads 0.1.0's pass R (15-12-2026); the rest come from this disc's photos.
CONSOLE = {
	"CTL": list(range(0, 9)) + list(range(0, 24)),
}


def indices(h, c):
	got = min(c[h["RP_C_GOT"]], h["RP_INDEX_SLOTS"])
	out = []
	for n in range(got):
		word = c[h["RP_C_INDEX"] + n // 4]
		out.append((word >> ((3 - n % 4) * 8)) & 0xFF)
	return out


def runs(h, order):
	"""The indices as the disc's screen shows them: runs of consecutive sectors, hex, FF a sector not whole."""
	out = []
	i = 0
	while i < len(order):
		j = i + 1
		while order[i] != h["RP_INDEX_BAD"] and j < len(order) and order[j] == order[i] + (j - i):
			j += 1
		out.append(f"{order[i]:02X}-{order[j - 1]:02X}" if j - i > 1 else f"{order[i]:02X}")
		i = j
	return " ".join(out) or "(none)"


def control_ok(h, c, order):
	"""CTL as the console gave it: the m sectors from the first held before the second Play (m is what the poll held,
	or one more when a sector landed between the poll and the Play), then the file again from its first sector for the
	second Play's count."""
	held = c[h["RP_C_HELD"]]
	again = h["RP_CTL_COUNT"] - held
	for m in (held, held + 1):
		if order == list(range(m)) + list(range(again)):
			return True
	return False


def main():
	parser = argparse.ArgumentParser(description="A Play with the same start while that play still reads it (#652).")
	cd_probe.add_args(parser)
	args = parser.parse_args()
	code, h, cp, record = cd_probe.run_probe("cd_replay", args, "RP_SECTORS", FRAMES, "RP_")
	if code or record is None:
		return code

	failed = False
	for k, name in enumerate(CASES):
		base = h["RP_W_CASE"] + k * h["RP_CASE_WORDS"]
		c = record[base:base + h["RP_CASE_WORDS"]]
		order = indices(h, c)
		status = c[h["RP_C_STATUS"]]
		play2 = c[h["RP_C_PLAY2"]:h["RP_C_PLAY2"] + 5]
		print(f"{name}: took {c[h['RP_C_GOT']]}, {c[h['RP_C_BAD']]} not whole, {c[h['RP_C_TIMEOUTS']]} waits ran out, "
			f"{c[h['RP_C_WAITS']]} WAITs; held {cd_probe.ft(cp, c[h['RP_C_HELD']])} before the second Play"
			+ ("" if status == cp["CP_NOT_WAITED"] else f", Get CD Status {status:04X}"))
		print(f"   second Play: {cd_probe.ft(cp, play2[0])} fields, CR1-CR4 "
			+ " ".join(f"{v:04X}" for v in play2[1:]) + f"; FRT ticks to the next sector {cd_probe.ft(cp, c[h['RP_C_GAP']])}")
		print(f"   order: {runs(h, order)}")
		console = CONSOLE.get(name)
		if name == "CTL":
			if control_ok(h, c, order):
				print("   control: ok (the console's answer, cd_reads 0.1.0's pass R)")
			else:
				print("   control: FAIL: the console's own block gave the held sectors, then the file again from its "
					"first sector (0-8 then 0-23 with 8 held)")
				failed = True
		elif console is None:
			print("   console: open (this case hasn't run on the console)")
		elif order == console:
			print("   console: same")
		else:
			print(f"   console: FAIL, the console's {runs(h, console)}")
			failed = True
	if failed:
		print("FAIL")
		return 1
	print("COMPLETE")
	return 0


if __name__ == "__main__":
	sys.exit(main())
