#!/usr/bin/env python3
"""
Name:         access_place.py
Description:  Janus's placement of the cycle patterns (vdp2/access.h, vdp2_access.c, #484, #616) on every case of
              slScrAutoDisp's records, each pattern checked against access.h's limits, with controls that break one
Version:      0.4.0
Created:      09-12-2026
Modified:     25-12-2026 (0.4.0: #1040 and #1039 joined)
              25-12-2026 (0.2.1: Table 3.4's control by the search's new text, #1040)
              25-12-2026 (0.3.0: no CPU timing where the other half of a split VRAM reads, #1039)
              22-12-2026 (0.2.0: reductions the VDP2 wouldn't show have no pattern, #673)
              09-12-2026 (0.1.1: the base state is Janus's first-state-base.inc, #584's, at the join)
              13-12-2026 (0.1.2: the comment on -mno-ms-bitfields, #742)
Author:       Sebastian Toyos

    py sdk/tests/access_place.py [--cc gcc]

The cases: every line of spec/sgl/records/slScrAutoDisp.txt and slScrAutoDisp_banks.txt, the state slInitSystem
leaves (Janus's first-state-base.inc since #584, as sgl_registers.py replays it) with the line's resolution and
registers over it, and the line's argument as the screens; the same state twice is one case. MANUAL's cases are added: one for each
reduction and color count the VDP2 doesn't show (p. 129; Table 5.2, p. 130), and beside them ones it does. The driver (access_place/
access_place_driver.c) sets TVMD, RAMCTL, CHCTLA, CHCTLB and ZMCTL in Janus's copy of the registers, calls
vdp2_access_place and checks the pattern it writes against access.h's limits: the reads each screen needs (Tables
3.2 and 3.3), the timings a character read may take after its pattern name read (Table 3.4), the timings the
resolution has (Figure 3.3) and the registers the VDP2 reads (p. 33), and the console's rule that a CPU timing in
one half of a split VRAM takes the other half's read (docs/decisions.md, #348); a case the VDP2 wouldn't show as set
must have no pattern. What each case says of its screens is read here
from the registers by ST-058-R2's bits (4.5, Character Control Register; 5, Reduction Enable Register, p. 129; 3.1,
RAM Control Register; 2.4, TV Screen Mode Register), not by Janus's code, which is what is checked. The include
path is sdk/tests/vdp2's host stubs and sdk/tests/mm's sys/cdefs.h, then Janus's VDP folder, as vdp2_test builds.

The controls: copies of vdp2_access.c with Table 3.4 left out, with eight timings at every resolution, with the
reduction bit for 1/2 winning over the one for 1/4, with CYCB0L and CYCB1L swapped, with Table 5.2 left out (a
hidden screen is placed), with p. 129's color counts left out, with the CPU given the other half's timings where the
row reads (Janus before #1039) and with no access in the whole other half must each break a limit;
the copy itself, run as a control would be, must pass. The exit code is 0 when everything passes.
"""

import argparse
import os
import re
import shutil
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import sgl_registers  # noqa: E402  (the records' reader and the base state, as sgl_registers.py replays them)

ROOT = os.path.normpath(os.path.join(HERE, "..", ".."))
JANUS_VDP = os.path.join(ROOT, "sdk", "janus", "libjanus", "scu", "bus", "b", "vdp")
JANUS_GAMEMATH = os.path.join(ROOT, "sdk", "janus", "libjanus", "gamemath")
VDP2_HOST = os.path.join(HERE, "vdp2", "host")
MM_HOST = os.path.join(HERE, "mm", "host")
DRIVER = os.path.join(HERE, "access_place", "access_place_driver.c")
RECORDS = os.path.join(ROOT, "spec", "sgl", "records")
SOURCES = ("vdp2_access.c", "vdp2_regs.c")

# The registers' bits the cases are read with (ST-058-R2).
TVMD_HRESO = 0x0007		# 2.4: HRESO, bits 2 to 0
HRESO_FOUR = 2			# Figure 3.3: HRESO 2 to 7 (hi-res and exclusive monitor) have T0 to T3
RAMCTL_VRAMD = 0x0100		# 3.1: VRAM-A split
RAMCTL_VRBMD = 0x0200		# 3.1: VRAM-B split
N0BMEN, N1BMEN = 0x0002, 0x0200	# 4.5: CHCTLA bits 1 and 9
N0CHCN_SHIFT, N0CHCN_MASK = 4, 0x7	# 4.5: CHCTLA bits 6 to 4
N1CHCN_SHIFT, N1CHCN_MASK = 12, 0x3	# 4.5: CHCTLA bits 13 and 12
N2CHCN, N3CHCN = 0x0002, 0x0020	# 4.5: CHCTLB bits 1 and 5, 16 or 256 colors
CHCN_256 = 1
N0ZMHF, N0ZMQT, N1ZMHF, N1ZMQT = 0x0001, 0x0002, 0x0100, 0x0200	# 5: ZMCTL
REDUCTION_NONE, REDUCTION_HALF, REDUCTION_QUARTER = 0, 1, 2	# p. 129: both bits set is "up to 1/4"
TIMINGS, TIMINGS_FOUR = 8, 4
SCREEN_BITS = 0xF		# NBG0 to NBG3 in the argument's bits 3 to 0

# (name, text in vdp2_access.c, broken text): each must make the check find a limit broken.
CONTROLS = [
	("Table 3.4 left out", "allowed &= read->after[at[read->answers]];",
	 "allowed &= read->after[at[read->answers]] | 0xFFU;"),
	("eight timings at every resolution", "setup->timings = vdp2_access_timings(vdp2_regs_word_get(TVMD));",
	 "setup->timings = VDP2_ACCESS_TIMINGS;"),
	("the reduction bit for 1/2 winning over the one for 1/4",
	 "screen->reduction = quarter ? VDP2_ACCESS_REDUCTION_QUARTER : (half ? VDP2_ACCESS_REDUCTION_HALF :",
	 "screen->reduction = half ? VDP2_ACCESS_REDUCTION_HALF : (quarter ? VDP2_ACCESS_REDUCTION_QUARTER :"),
	("CYCB0L and CYCB1L swapped", "{ CYCA0L, CYCA1L, CYCB0L, CYCB1L }", "{ CYCA0L, CYCA1L, CYCB1L, CYCB0L }"),
	("Table 5.2 left out: a hidden screen is placed",
	 "hidden |= vdp2_access_hidden_nbgs(nbg, screen->chcn, screen->reduction);", "hidden |= 0;"),
	("p. 129's color counts left out",
	 "if (!vdp2_access_reduction_allows(screen->chcn, screen->reduction)) {",
	 "if (!vdp2_access_reduction_allows(VDP2_ACCESS_CHCN_16, screen->reduction)) {"),
	("the CPU given the other half's timings where the row reads",
	 "other[t] = (split && _reads(row[t])) ? VDP2_VRAM_CYCP_NO_ACCESS : VDP2_VRAM_CYCP_CPU_RW;",
	 "other[t] = (split && _reads(row[t]) && false) ? VDP2_VRAM_CYCP_NO_ACCESS : VDP2_VRAM_CYCP_CPU_RW;"),
	("no access in the whole other half",
	 "other[t] = (split && _reads(row[t])) ? VDP2_VRAM_CYCP_NO_ACCESS : VDP2_VRAM_CYCP_CPU_RW;",
	 "other[t] = (split || _reads(row[t])) ? VDP2_VRAM_CYCP_NO_ACCESS : VDP2_VRAM_CYCP_CPU_RW;"),
]

# MANUAL's cases, NBG0's and NBG1's settings and the screens asked, at 320 dots with no split VRAM: (what, CHCTLA,
# ZMCTL, screens). NBG0's color count is CHCTLA bits 6 to 4, NBG1's bits 13 and 12; ZMCTL's bit 0 is NBG0 up to 1/2,
# bit 1 up to 1/4, bits 8 and 9 NBG1's.
MANUAL = [
	("NBG0 16 colors 1/4, NBG2 hidden", 0x0000, 0x0002, 0x5),
	("NBG0 256 colors 1/2, NBG2 hidden", 0x0010, 0x0001, 0x5),
	("NBG0 16 colors 1/2 beside NBG2", 0x0000, 0x0001, 0x5),
	("NBG0 16 colors 1/4 beside NBG1", 0x0000, 0x0002, 0x3),
	("NBG1 16 colors 1/4, NBG3 hidden", 0x0000, 0x0200, 0xA),
	("NBG1 256 colors 1/2, NBG3 hidden", 0x1000, 0x0100, 0xA),
	("NBG1 16 colors 1/2 beside NBG3", 0x0000, 0x0100, 0xA),
	("NBG0 256 colors 1/4", 0x0010, 0x0002, 0x1),
	("NBG0 2048 colors 1/2", 0x0020, 0x0001, 0x1),
	("NBG1 256 colors 1/4", 0x1000, 0x0200, 0x2),
	("NBG0 256 colors 1/2 alone", 0x0010, 0x0001, 0x1),
]


def screens_of(chctla, chctlb, zmctl, arg):
	"""(on, bit map, color count, reduction) of NBG0 to NBG3, by the manual's bits."""
	def reduction(half, quarter):
		return REDUCTION_QUARTER if quarter else (REDUCTION_HALF if half else REDUCTION_NONE)

	return [
		(bool(arg & 1), bool(chctla & N0BMEN), (chctla >> N0CHCN_SHIFT) & N0CHCN_MASK,
		 reduction(zmctl & N0ZMHF, zmctl & N0ZMQT)),
		(bool(arg & 2), bool(chctla & N1BMEN), (chctla >> N1CHCN_SHIFT) & N1CHCN_MASK,
		 reduction(zmctl & N1ZMHF, zmctl & N1ZMQT)),
		(bool(arg & 4), False, CHCN_256 if chctlb & N2CHCN else 0, REDUCTION_NONE),
		(bool(arg & 8), False, CHCN_256 if chctlb & N3CHCN else 0, REDUCTION_NONE),
	]


def cases():
	"""Every distinct state of the records' lines: [(where, tvmd, ramctl, chctla, chctlb, zmctl, arg)], lines."""
	regs = sgl_registers.offsets()
	base = sgl_registers.base_regs()
	seen = {}
	lines = 0
	for name in sgl_registers.AUTO_FILES:
		path = os.path.join(RECORDS, name + ".txt")
		for number, line in enumerate(open(path, encoding="utf-8").read().splitlines(), 1):
			if not line.strip() or line.startswith("#"):
				continue
			m = re.fullmatch(r"(?:\[(\w+)\] )?(.*) -> (.*)", line)
			if not m:
				raise SystemExit(f"{name}.txt:{number}: can't be read")
			lines += 1
			words = list(base)
			if m.group(1):
				hreso, lsmd = sgl_registers.RESOLUTIONS[m.group(1)]
				tvmd = words[regs["TVMD"] >> 1]
				words[regs["TVMD"] >> 1] = ((tvmd & ~(sgl_registers.TVMD_HRESO_MASK | sgl_registers.TVMD_LSMD_MASK))
					| hreso | (lsmd << sgl_registers.TVMD_LSMD_SHIFT))
			parts = sgl_registers.statements(m.group(2))
			call = re.fullmatch(r"slScrAutoDisp\(0x([0-9A-F]+)\)", parts[-1])
			if not call:
				raise SystemExit(f"{name}.txt:{number}: its last statement isn't slScrAutoDisp's call")
			for s in parts[:-1]:
				w = re.fullmatch(r"VDP2_([A-Z0-9]+) = 0x([0-9A-F]+)", s)
				if not w:
					raise SystemExit(f"{name}.txt:{number}: a statement this test can't follow: {s[:60]}")
				words[regs[w.group(1)] >> 1] = int(w.group(2), 16)
			state = tuple(words[regs[r] >> 1] for r in ("TVMD", "RAMCTL", "CHCTLA", "CHCTLB", "ZMCTL"))
			state += (int(call.group(1), 16),)
			seen.setdefault(state, f"records/{name}.txt:{number}")
	for what, chctla, zmctl, arg in MANUAL:
		seen.setdefault((base[regs["TVMD"] >> 1] & ~TVMD_HRESO, 0, chctla, 0, zmctl, arg), f"manual: {what}")
	return [(where,) + state for state, where in seen.items()], lines


def cases_header(rows):
	out = ["/* Written by access_place.py: every distinct state of slScrAutoDisp's records. */",
		"static const access_case_t cases[] = {"]
	for where, tvmd, ramctl, chctla, chctlb, zmctl, arg in rows:
		timings = TIMINGS_FOUR if (tvmd & TVMD_HRESO) >= HRESO_FOUR else TIMINGS
		split = f"{{ {int(bool(ramctl & RAMCTL_VRAMD))}, {int(bool(ramctl & RAMCTL_VRBMD))} }}"
		screens = ", ".join(f"{{ {int(on)}, {int(bm)}, {chcn}, {red} }}"
			for on, bm, chcn, red in screens_of(chctla, chctlb, zmctl, arg))
		out.append(f'\t{{ "{where}", 0x{tvmd:04X}, 0x{ramctl:04X}, 0x{chctla:04X}, 0x{chctlb:04X}, 0x{zmctl:04X},'
			f" 0x{arg & SCREEN_BITS:02X}, {timings}, {split}, {{ {screens} }} }},")
	out.append("};")
	return "\n".join(out) + "\n"


def run(cc, folder, access_c, header):
	"""Builds the driver with this vdp2_access.c and runs it: (exit code, output)."""
	open(os.path.join(folder, "access_place_cases.h"), "w", encoding="utf-8", newline="\n").write(header)
	# Janus's sources include "vdp-internal.h" in quotes, which the compiler looks for beside the source first: their
	# copies here find sdk/tests/vdp2's stand-in on the include path instead (as sgl_registers.py does).
	sources = [DRIVER]
	for name, path in (("vdp2_access.c", access_c), ("vdp2_regs.c", os.path.join(JANUS_VDP, "vdp2_regs.c"))):
		copy = os.path.join(folder, name)
		if os.path.abspath(path) != os.path.abspath(copy):
			shutil.copyfile(path, copy)
		sources.append(copy)
	exe = os.path.join(folder, "access_place.exe" if os.name == "nt" else "access_place")
	# vdp2_ioregs_t had an unnamed 16-bit field that MinGW's default bit-field rule laid out apart; since #742 it is a
	# named field and vdp2/map.h checks its layout on any compiler. The flag stays.
	layout = ["-mno-ms-bitfields"] if os.name == "nt" else []
	build = subprocess.run([cc, "-std=c11", "-O2", "-Wall", "-Wextra", "-Werror", "-U_FORTIFY_SOURCE"] + layout +
		["-I", VDP2_HOST, "-I", MM_HOST, "-I", folder, "-I", JANUS_VDP, "-I", JANUS_GAMEMATH, "-o", exe] + sources,
		capture_output=True, text=True)
	if build.returncode:
		return 2, (build.stdout + build.stderr)[-3000:]
	r = subprocess.run([exe], capture_output=True, text=True)
	return r.returncode, r.stdout + r.stderr


def main():
	parser = argparse.ArgumentParser(description="Janus's placement of the cycle patterns against access.h's limits")
	parser.add_argument("--cc", default=os.environ.get("CC", "cc"))
	args = parser.parse_args()
	rows, lines = cases()
	header = cases_header(rows)
	bad = 0
	folder = tempfile.mkdtemp(prefix="access-place-")
	try:
		code, out = run(args.cc, folder, os.path.join(JANUS_VDP, "vdp2_access.c"), header)
		summary = re.search(r"^CASES (\d+) PLACED (\d+) NONE (\d+) (\d+) (\d+) BAD (\d+)$", out, re.M)
		if code != 0 or not summary:
			print(out.rstrip())
			print(f"FAIL the placement: exit {code}")
			bad += 1
		else:
			n, placed, by_count, by_table, by_reduction, _ = summary.groups()
			print(f"ok   the placement: {lines} lines of the records, {n} distinct cases; {placed} patterns within "
				f"access.h's limits; {by_count} without a pattern by their reads' count or a reserved color count, "
				f"{by_table} by Table 3.4, {by_reduction} by a reduction (p. 129, Table 5.2), none written")
		text = open(os.path.join(JANUS_VDP, "vdp2_access.c"), encoding="utf-8").read()
		for name, old, new in [("the copy itself", "", "")] + CONTROLS:
			if old and text.count(old) != 1:
				print(f"FAIL control {name}: vdp2_access.c has {text.count(old)} of the text it changes")
				bad += 1
				continue
			copy_folder = os.path.join(folder, re.sub(r"\W+", "_", name))
			os.makedirs(copy_folder)
			copy = os.path.join(copy_folder, "vdp2_access.c")
			open(copy, "w", encoding="utf-8", newline="\n").write(text.replace(old, new) if old else text)
			code, out = run(args.cc, copy_folder, copy, header)
			broken = len(re.findall(r"^BAD ", out, re.M))
			total = re.search(r" BAD (\d+)$", out, re.M)
			if not old:
				ok = code == 0
				what = "passes, as the placement does" if ok else f"exit {code}: {out[-800:]}"
			else:
				ok = code == 1 and broken > 0
				what = (f"breaks a limit as it must, {total.group(1)} times" if ok else
					f"exit {code}, {broken} limits broken: {out[-800:]}")
				if ok:
					what += "; first: " + re.search(r"^BAD .*$", out, re.M).group(0)[4:]
			print(f"{'ok  ' if ok else 'FAIL'} control {name}: {what}")
			bad += not ok
	finally:
		shutil.rmtree(folder, ignore_errors=True)
	print("ok" if bad == 0 else f"FAIL {bad}")
	return 1 if bad else 0


if __name__ == "__main__":
	sys.exit(main())
