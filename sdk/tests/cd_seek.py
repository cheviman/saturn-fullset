#!/usr/bin/env python3
"""
Name:         cd_seek.py
Description:  Builds sdk/tests/cd_seek and runs its disc on the emulator (#833): a Play from a pause polled as a file
              loader polls it, Get Sector Number at each SCDQ the block raises and Get CD Status between them. Prints
              every case's polls (when, the status byte, the sectors held, whether SCDQ and CSCT came before it) and
              each change of Get CD Status's status and FAD, beside the console's.
Version:      0.3.1
Created:      16-12-2026
Modified:     22-12-2026 (0.3.0: the disc hands SAROO's bus to the console's own drive, and whether it did is printed;
              0.3.1: the console's rows of B265 and F2813, and the FAD during the seek judged by them)
Author:       Sebastian Toyos

What it judges: CTL, cd_replay 0.2.0's FAR, by the console's answer to it (16-12-2026, a CD-R, SAROO CTRL 3000): BUSY
0, BUSY 0, then SEEK 0 for the other 14 polls, no sector within them. B265 and F2813, by the console's answer to them
(22-12-2026, cheviman/saturn-chevoz#284): while the status is SEEK, Get CD Status reports the Play's own first FAD (the
next one at the seek's very end), never where the pickup had been. On the native Virtua Cop's loader took its sectors
with the first and not with the second. Their times are printed beside the console's and not judged: one run.

    py sdk/tests/cd_seek.py <repository's build of the sdk> [--emulator native|htmlsaturn|PATH] [--config INI]
        [--bios us|eur|jp|PATH] [--bios-dir DIR] [--drive console|ode] [--keep <folder>] [--build-only]

With --keep the disc stays in <folder>/build (cd_seek.cue), for SAROO's SD (it times the disc in the console's drive) or
a CD-R.
"""

import argparse
import sys

import cd_probe


# SDK discs start their program about frame 855 with the console's drive (#634); three cases of a few hundred fields
# each (CTL's far play, B265's 216 sectors read, F2813's 30-field pause).
FRAMES = 2580	# 2400 counted from the program's start, and the console drive's boot (#832) before it

CASES = ("CTL", "B265", "F2813")

# CTL's polls on the console (cd_replay 0.2.0's FAR): (status byte, count) for each of the 16.
CONSOLE_CTL_POLLS = [(0x00, 0), (0x00, 0)] + [(0x04, 0)] * 14

# Get CD Status's changes on the console: (ms, status byte, FAD), cd_seek 0.3.0's page 2 (22-12-2026, a US Model 2,
# SAROO 5253 CTRL 3000, Daytona USA's pressed disc in the console's drive).
CONSOLE_CHANGES = {
	"B265": [(0, 0x00, 0x0C88), (0, 0x00, 0x0B7F), (15, 0x04, 0x0B7F), (155, 0x04, 0x0B80), (157, 0x03, 0x0B80)],
	"F2813": [(0, 0x00, 0x00AD), (0, 0x00, 0x0BAA), (11, 0x04, 0x0BAA), (185, 0x04, 0x0BAB), (187, 0x03, 0x0BAB),
		(192, 0x03, 0x0BAC), (199, 0x03, 0x0BAD)],
}
STATUS_SEEK = 0x04

# FRT ticks are phi/32: the NTSC console's phi is 26.8741 MHz (cd_wait's figures are in these ticks).
TICKS_PER_MS = 26874.1 / 32


def events(h, cp, c):
	"""A case's events: (ms from the Play's answer, flags, status byte, count), or None for a poll that didn't come
	back."""
	out = []
	for n in range(min(c[h["SK_C_EVENTS"]], h["SK_EVENTS"])):
		t = c[h["SK_C_EVENT"] + n * h["SK_E_WORDS"]]
		a = c[h["SK_C_EVENT"] + n * h["SK_E_WORDS"] + 1]
		if t == cp["CP_TIMEOUT"] or a == cp["CP_TIMEOUT"]:
			out.append(None)
			continue
		out.append(((t & h["SK_E_TICKS_MASK"]) / TICKS_PER_MS, t >> h["SK_E_FLAGS_SHIFT"],
			a >> h["SK_E_STATUS_SHIFT"], a & h["SK_E_COUNT_MASK"]))
	return out


def changes(h, c):
	"""A case's Get CD Status changes: (ms from the Play's answer, status byte, FAD)."""
	out = []
	for n in range(min(c[h["SK_C_CHANGES"]], h["SK_CHANGES"])):
		g = c[h["SK_C_CHANGE"] + n * h["SK_G_WORDS"]:h["SK_C_CHANGE"] + (n + 1) * h["SK_G_WORDS"]]
		out.append(((g[0] & h["SK_E_TICKS_MASK"]) / TICKS_PER_MS, g[0] >> h["SK_E_FLAGS_SHIFT"], g[1] & h["SK_G_FAD_MASK"]))
	return out


def seek_fad_wrong(ch, target):
	"""The SEEK answers among a case's changes whose FAD is neither the play's first nor the one after it; None when
	the case kept no SEEK answer to judge."""
	seeks = [c for c in ch if c[1] == STATUS_SEEK]
	return [c for c in seeks if c[2] not in (target, target + 1)] if seeks else None


def changes_text(ch):
	"""Changes as the disc's second page shows them: ms, status byte and FAD in hex."""
	return " ".join(f"{ms:.1f}:{st:02X}:{fad:06X}" for ms, st, fad in ch)


def event_text(h, e):
	"""One event as the disc's screen shows it: ms, status byte and count in hex, '*' SCDQ came before it ('-' not),
	'c' CSCT did."""
	if e is None:
		return "timeout"
	ms, flags, st, n = e
	return (f"{ms:.1f}:{st:02X}:{n}" + ("*" if flags & h["SK_E_SCDQ"] else "-")
		+ ("c" if flags & h["SK_E_CSCT"] else ""))


def main():
	parser = argparse.ArgumentParser(description="A Play from a pause polled as a file loader polls it (#833).")
	cd_probe.add_args(parser)
	args = parser.parse_args()
	code, h, cp, record = cd_probe.run_probe("cd_seek", args, "SK_SECTORS", FRAMES, "SK_", fill_key="SK_FILL_SECTORS")
	if code or record is None:
		return code

	switch = record[h["SK_W_SWITCH"]]
	print("hand-over to the console's own drive: " + ("not needed" if switch == h["SK_SWITCH_NONE"]
		else str(cd_probe.signed(switch))))
	failed = False
	for k, name in enumerate(CASES):
		base = h["SK_W_CASE"] + k * h["SK_CASE_WORDS"]
		c = record[base:base + h["SK_CASE_WORDS"]]
		play = c[h["SK_C_PLAY"]:h["SK_C_PLAY"] + 5]
		ev = events(h, cp, c)
		print(f"{name}: {c[h['SK_C_WAITS']]} WAITs, {c[h['SK_C_TIMEOUTS']]} waits ran out, "
			f"{cd_probe.ft(cp, c[h['SK_C_PAUSE_SCDQ']])} SCDQs in the pause before the Play; Play: "
			f"{cd_probe.ft(cp, play[0])} fields, CR1-CR4 " + " ".join(f"{v:04X}" for v in play[1:]))
		print("   polls (ms:status:count, * SCDQ before, c CSCT): " + " ".join(event_text(h, e) for e in ev))
		if name != "CTL":
			print("   Get CD Status (ms:status:FAD): " + changes_text(changes(h, c)))
		if name == "CTL" and record[cp["CP_W_FAD"]] == 0:
			print("   not run: the disc in the drive has no PAT.BIN (a game's)")
		elif name == "CTL":
			got = [(e[2], e[3]) if e else None for e in ev]
			print("   console: " + " ".join(f"{st:02X}:{n}" for st, n in CONSOLE_CTL_POLLS))
			if got != CONSOLE_CTL_POLLS:
				print("   FAIL: the console's answer to cd_replay's FAR (the far seek's status, #833)")
				failed = True
			else:
				print("   ok: the console's answer")
		else:
			print("   console: " + changes_text(CONSOLE_CHANGES[name]))
			wrong = seek_fad_wrong(changes(h, c), h[f"SK_{name}_FAD"])
			if wrong is None:
				print("   FAIL: no SEEK answer kept")
				failed = True
			elif wrong:
				print("   FAIL: SEEK with a FAD that isn't the Play's: " + changes_text(wrong))
				failed = True
			else:
				print("   ok: SEEK reports the Play's FAD, as the console")
	if failed:
		print("FAIL")
		return 1
	print("COMPLETE")
	return 0


if __name__ == "__main__":
	sys.exit(main())
