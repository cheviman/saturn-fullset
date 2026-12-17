#!/usr/bin/env python3
"""
Name:         cd_replay.py
Description:  Builds sdk/tests/cd_replay and runs its disc on the emulator (#652): Play FAD S count N, then Play FAD S
              again while the first still reads, as Daytona USA's loader does (#365). Prints, for each case, which of
              the file's sectors came, in what order, and what the block answered to the second Play.
Version:      0.2.1
Created:      16-12-2026
Modified:     16-12-2026 (0.2.0: every case judged by the console's rule; FAR, Daytona's race load after a far pause;
              0.2.1: FRAMES from power on, DRIVE_BOOT_FRAMES gone, #832)
Author:       Sebastian Toyos

What it judges: every case by the rule the console's own block showed (this disc on a CD-R, SAROO CTRL 3000,
16-12-2026; CTL also by cd_reads 0.1.0's pass R, 15-12-2026). A Play with the same start seeks back to it: the m
sectors that came before it (at least the ones the poll held) stay in the buffer, then the file comes again from its
first sector for the second Play's count (NEXT's from the sector after the held ones). The second Play answers BUSY
(status byte 00) with the FAD of the sector the pickup reads next, the file's sector m. The console's rows are printed
beside each case. How many sectors land between the poll and the second Play, the FRT ticks to the next sector, CR1's
low byte and Get CD Status's byte are the drive's timing, printed and not judged: a seek's length is #833's.
FAR is judged by what 0.2.0 showed on the console: the far seek holds every poll (16, one a field) with no sector, so
the loader's second Play never goes out and the 19 sectors come once; its polls are printed beside the console's
(BUSY, BUSY, then SEEK). The native passes it once #833's seek takes that long.

    py sdk/tests/cd_replay.py <repository's build of the sdk> [--emulator native|htmlsaturn|PATH] [--config INI]
        [--bios us|eur|jp|PATH] [--bios-dir DIR] [--drive console|ode] [--keep <folder>] [--build-only]

With --keep the disc stays in <folder>/build (cd_replay.cue), to burn on a CD-R.
"""

import argparse
import sys

import cd_probe


# SDK discs start their program about frame 855 with the console's drive (#634); six cases of a few dozen sectors,
# the drive paused between them, take a few hundred fields more.
FRAMES = 2580	# 2400 counted from the program's start, and the console drive's boot (#832) before it

CASES = ("CTL", "D8", "D4", "D1", "D0", "NEXT", "FAR")

# The console's own block's rows, by case, from 0.2.0's photo (16-12-2026, SAROO 5253 CTRL 3000): the sectors in the
# order taken, the second Play's CR1-CR4, the FRT ticks from its answer to the next sector and Get CD Status's byte
# (None: not sent). 0.1.0's photo of the same day had the same rule with other counts before the second Play: CTL
# 00-07 00-17 (F4, 126164), D8 00-09 00-0A (113335), D4 00-03 00-0E (89923), D1 00 00-11 (ED, 109362), D0 00-12
# (87762), NEXT 00-12 (115504).
CONSOLE = {
	"CTL": ("00-09 00-17", "0080 4101 0100 00F6", 113610, None),
	"D8": ("00-09 00-0A", "0080 4101 0100 00F6", 114633, 0x03),
	"D4": ("00-03 00-0E", "0080 4101 0100 00F0", 91280, 0x03),
	"D1": ("00-02 00-11", "0080 4101 0100 00EF", 96573, 0x04),
	"D0": ("00-12", "0000 4101 0100 00EC", 116237, 0x00),
	"NEXT": ("00-12", "0080 4101 0100 00F0", 115782, 0x03),
}

# FAR's polls on the console (0.2.0): (status byte, count) for each of the 16; no sector came within them.
CONSOLE_FAR_POLLS = [(0x00, 0), (0x00, 0)] + [(0x04, 0)] * 14

# Status byte BUSY in CR1's high byte, as the console answered every second Play.
STATUS_BUSY = 0x00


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


def case_ok(h, c, order, name, fad):
	"""The console's rule: the m sectors that came before the second Play (m at least what the poll held; how many more
	land before it is the drive's timing: CTL took 9 on 15-12 and 8 on 16-12), then the file from the second Play's
	start for its count: the file's first sector again, NEXT's sector held. The second Play answers BUSY with the FAD
	of the file's sector m. Returns the problems, empty when it holds."""
	held = c[h["RP_C_HELD"]]
	count = h["RP_CTL_COUNT"] if name == "CTL" else h["RP_D_COUNT"]
	start = held if name == "NEXT" else 0
	again = count - held
	m = len(order) - again
	problems = []
	if m < held or order != list(range(m)) + list(range(start, start + again)):
		problems.append(f"the sectors before the second Play, then {start:02X}-{start + again - 1:02X}")
	play2 = c[h["RP_C_PLAY2"]:h["RP_C_PLAY2"] + 5]
	if (play2[1] >> 8) != STATUS_BUSY:
		problems.append(f"status {STATUS_BUSY:02X} (BUSY) in the second Play's answer")
	reached = ((play2[3] & 0xFF) << 16) | play2[4]
	if reached != fad + m:
		problems.append(f"FAD {fad + m:06X} (the file's sector {m}) in the second Play's answer")
	return problems


def main():
	parser = argparse.ArgumentParser(description="A Play with the same start while that play still reads it (#652).")
	cd_probe.add_args(parser)
	args = parser.parse_args()
	code, h, cp, record = cd_probe.run_probe("cd_replay", args, "RP_SECTORS", FRAMES, "RP_", fill_key="RP_FILL_SECTORS")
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
		if name == "FAR":
			polls = record[h["RP_W_TIMELINE"]:h["RP_W_TIMELINE"] + h["RP_TIMELINE_POLLS"]]
			at = record[h["RP_W_REPLAY_AT"]]
			print("   polls (status, count): " + " ".join("timeout" if t == cp["CP_TIMEOUT"]
				else f"{t >> h['RP_TIMELINE_SHIFT']:02X}:{t & 0xFFFF}" for t in polls)
				+ f"; second Play after poll {cd_probe.ft(cp, at)}")
			print("   console: " + " ".join(f"{st:02X}:{n}" for st, n in CONSOLE_FAR_POLLS)
				+ "; no second Play; order 00-12")
			if at != cp["CP_NOT_WAITED"]:
				print(f"   FAIL: the console's FAR: no sector within the {h['RP_TIMELINE_POLLS']} polls (the far seek, #833)")
				failed = True
			elif order != list(range(h["RP_D_COUNT"])):
				print(f"   FAIL: the first Play's {h['RP_D_COUNT']} sectors in order")
				failed = True
			else:
				print("   ok: the console's FAR")
			continue
		if name in CONSOLE:
			rows, answer, gap, cstatus = CONSOLE[name]
			print(f"   console: {rows}; second Play {answer}; {gap} ticks"
				+ ("" if cstatus is None else f"; Get CD Status {cstatus:02X}"))
		else:
			print("   console: open (this case hasn't run on the console)")
		problems = case_ok(h, c, order, name, record[cp["CP_W_FAD"]])
		if problems:
			print("   FAIL: the console's own block gives " + "; ".join(problems))
			failed = True
		else:
			print("   ok: the console's rule")
	if failed:
		print("FAIL")
		return 1
	print("COMPLETE")
	return 0


if __name__ == "__main__":
	sys.exit(main())
