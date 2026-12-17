#!/usr/bin/env python3
"""
Name:         cd_wait.py
Description:  Builds sdk/tests/cd_wait and runs its disc on the emulator (#834): Get Then Delete Sector Data (0x63) and
              End Data Transfer (0x06) at controlled moments against the drive. Prints, for each case, the sectors
              taken, the WAITs to each command, the most in a row and how long the longest lasted, and the first WAIT's
              registers.
Version:      0.3.1
Created:      16-12-2026
Modified:     16-12-2026 (0.2.0: B2, R1, R2 and BE, stream.c's pace and ranges; END's and PEND's ticks from the
              last CSCT to PEND; 0.1.0's console answers; 0.3.0: 0.2.0's console answers, every case's WAITs and
              END's and PEND's ticks judged by them;
              0.3.1: FRAMES from power on, DRIVE_BOOT_FRAMES gone, #832)
Author:       Sebastian Toyos

What it judges: every case must take its sectors whole and in order, and give the console's own block's answers
(CONSOLE): its WAITs to 0x63 and 0x06, and for END and PEND the FRT ticks from the play's last CSCT to PEND, within
PEND_TOLERANCE_TICKS. END and BE, which take their sectors after the play ended, are the controls: no WAIT (also
cd_reads 0.1.0's Janus pass on a CD-R, 15-12-2026).

    py sdk/tests/cd_wait.py <repository's build of the sdk> [--emulator native|htmlsaturn|PATH] [--config INI]
        [--bios us|eur|jp|PATH] [--bios-dir DIR] [--drive console|ode] [--keep <folder>] [--build-only]

With --keep the disc stays in <folder>/build (cd_wait.cue), to burn on a CD-R.
"""

import argparse
import sys

import cd_probe


# SDK discs start their program about frame 855 with the console's drive (#634); the cases read about 1,200 sectors at
# 150 a second with the drive paused between them.
FRAMES = 2580	# 2400 counted from the program's start, and the console drive's boot (#832) before it

# The console's own block's answers, by case: (0x63 WAITs, the most in a row, 0x06 WAITs). cd_wait 0.1.0's photo
# (16-12-2026, SAROO 5253 CTRL 3000, the period 5595, 5593-5599; EMPTY 8180, HIRQ 0DC5) and 0.2.0's (16-12-2026, the
# same console, the period 5595, 3079-8110; EMPTY 8180, HIRQ 0DC5): no WAIT in any case, stream.c's pace included,
# where #821's music got 103 and 117 on that console. A case not there is printed as open.
CONSOLE = dict({name: (0, 0, 0) for name in ("END", "PEND", "POLL", "B2", "R1", "R2", "BE")},
	**{f"P{i}": (0, 0, 0) for i in range(8)})

# FRT ticks from the play's last CSCT to PEND on the console (cd_wait 0.2.0, 16-12-2026).
CONSOLE_PEND = {"END": 12457, "PEND": 12465}

# How far the native's PEND may stand from the console's: the native steps the CD at the frame loop's cuts, at most a
# line apart (about 53 FRT ticks), and the console's two readings were 8 apart.
PEND_TOLERANCE_TICKS = 64

# The controls: no WAIT once the play had ended.
CONTROLS = ("END", "BE")


def case_names(h):
	names = ["END", "PEND", "POLL"]
	names += [f"P{i}" for i in range(h["CW_PHASES"])]
	return names + ["B2", "R1", "R2", "BE"]


def answer(cp, words):
	if words[0] == cp["CP_NOT_WAITED"]:
		return "none"
	return " ".join("timeout" if v == cp["CP_TIMEOUT"] else f"{v:04X}" for v in words[:4]) + f", HIRQ {words[4]:04X}"


def main():
	parser = argparse.ArgumentParser(description="When the CD block answers WAIT to 0x63 and 0x06 (#834).")
	cd_probe.add_args(parser)
	args = parser.parse_args()
	code, h, cp, record = cd_probe.run_probe("cd_wait", args, "CW_SECTORS", FRAMES, "CW_")
	if code or record is None:
		return code

	period = [record[h[n]] for n in ("CW_W_PERIOD", "CW_W_PERIOD_MIN", "CW_W_PERIOD_MAX")]
	print("sector period in FRT ticks (phi/32): " + ", ".join(cd_probe.ft(cp, v) for v in period) + " (mean, least, most)")
	empty = record[h["CW_W_EMPTY"]:h["CW_W_EMPTY"] + h["CW_ANSWER_WORDS"]]
	print(f"EMPTY: 0x63 with nothing in the partition answered {answer(cp, empty)}")

	failed = False
	n = h["CW_ANSWER_WORDS"]
	for k, name in enumerate(case_names(h)):
		base = h["CW_W_CASE"] + k * h["CW_CASE_WORDS"]
		c = record[base:base + h["CW_CASE_WORDS"]]
		r = lambda key: c[h[key]]
		delay = r("CW_C_DELAY")
		pend = name in ("END", "PEND")
		print(f"{name}" + ("" if delay == cp["CP_NOT_WAITED"] else f" (PEND {cd_probe.ft(cp, delay)} ticks after the last CSCT)"
			if pend else f" (0x63 {delay} ticks after CSCT)")
			+ f": took {r('CW_C_GOT')}, {r('CW_C_BAD')} not whole, {r('CW_C_SEQ')} out of order, "
			f"{r('CW_C_TIMEOUTS')} waits ran out, {r('CW_C_GAVE_UP')} given up")
		print(f"   0x63: {r('CW_C_W63')} WAITs over {r('CW_C_N63')} sectors, at most {r('CW_C_M63')} in a row, the "
			f"longest {cd_probe.ft(cp, r('CW_C_T63'))} ticks; 0x06: {r('CW_C_W06')} WAITs, at most {r('CW_C_M06')} in a row"
			+ ("" if delay == cp["CP_NOT_WAITED"] or pend else f"; 0x62 emptying the partition: {r('CW_C_W62')} WAITs"))
		print(f"   first WAIT to 0x63: {answer(cp, c[h['CW_C_FIRST63']:h['CW_C_FIRST63'] + n])}; "
			f"to 0x06: {answer(cp, c[h['CW_C_FIRST06']:h['CW_C_FIRST06'] + n])}")
		if r("CW_C_GOT") == 0 or r("CW_C_BAD") or r("CW_C_SEQ") or r("CW_C_TIMEOUTS") or r("CW_C_GAVE_UP"):
			print("   FAIL: every case takes its sectors whole and in order")
			failed = True
		if name in CONTROLS:
			if r("CW_C_W63") or r("CW_C_W06"):
				print("   control: FAIL: the console's own block answered no WAIT once the play had ended")
				failed = True
			else:
				print("   control: ok (no WAIT once the play had ended, as the console's own block)")
		if name in CONSOLE:
			w63, m63, w06 = CONSOLE[name]
			print(f"   console: 0x63 {w63} WAITs, at most {m63} in a row; 0x06 {w06}"
				+ (f"; PEND {CONSOLE_PEND[name]} ticks after the last CSCT" if name in CONSOLE_PEND else ""))
			if (r("CW_C_W63"), r("CW_C_M63"), r("CW_C_W06")) != (w63, m63, w06):
				print("   FAIL: the console's WAITs")
				failed = True
			if name in CONSOLE_PEND and (delay in (cp["CP_NOT_WAITED"], cp["CP_TIMEOUT"])
					or abs(delay - CONSOLE_PEND[name]) > PEND_TOLERANCE_TICKS):
				print(f"   FAIL: PEND within {PEND_TOLERANCE_TICKS} ticks of the console's")
				failed = True
		else:
			print("   console: open (this case hasn't run on the console)")
	if failed:
		print("FAIL")
		return 1
	print("COMPLETE")
	return 0


if __name__ == "__main__":
	sys.exit(main())
