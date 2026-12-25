#!/usr/bin/env python3
"""
Name:         access_banks.py
Description:  Janus's placement of the cycle patterns with each screen's data in any bank (vdp2/access.h's
              vdp2_access_halves_place and vdp2_access_place_data, #1040) on random screens: the search against a plain
              one, the patterns against ST-058-R2's limits, with controls that break one
Version:      0.1.0
Created:      25-12-2026
Modified:     25-12-2026
Author:       Sebastian Toyos

    py sdk/tests/access_banks.py [--cc gcc]

The driver (access_banks/access_banks_driver.c) says what each of its three parts compares; the random layouts start
from a fixed number, the same on every run and every PC. SGL's slScrAutoDisp, which places by the same call, is
compared with its records by sgl_registers.py; access_place.py checks vdp2_access_place, which keeps VRAM-A for NBG2
and NBG3 and VRAM-B for NBG0 and NBG1.

The controls: copies of vdp2_access.c or vdp2/access.h with one thing wrong, each of which must find its own part's
fault; the copy with nothing wrong must pass. The exit code is 0 when everything passes.
"""

import argparse
import concurrent.futures
import os
import re
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.normpath(os.path.join(HERE, "..", ".."))
JANUS_VDP = os.path.join(ROOT, "sdk", "janus", "libjanus", "scu", "bus", "b", "vdp")
JANUS_GAMEMATH = os.path.join(ROOT, "sdk", "janus", "libjanus", "gamemath")
DRIVER = os.path.join(HERE, "access_banks", "access_banks_driver.c")
SOURCES = ("vdp2_access.c", "vdp2_regs.c", "vdp2/access.h")	# copied, so that a control's copy is the one built
JOBS = 8

# (name, file, its text, broken text, the part and the words that must say it).
CONTROLS = [
	("Table 3.4 left out", "vdp2_access.c", "allowed &= read->after[at[read->answers]];",
	 "allowed &= read->after[at[read->answers]] | 0xFFU;", "PLAIN", "a placement"),
	("the search going back past a read that matters", "vdp2_access.c",
	 "keeps[back] |= keeps[i] & ~(1ULL << back);", "keeps[back] |= 0;", "PLAIN", "a placement"),
	("a screen's data in the first half of a VRAM only", "vdp2_access.c",
	 "read->where |= ((uint32_t)(read->halves >> h) & 1) << (h * VDP2_ACCESS_TIMINGS);",
	 "read->where |= ((uint32_t)(read->halves >> h) & 1) << ((h & ~1U) * VDP2_ACCESS_TIMINGS);", "PLAIN",
	 "a placement"),
	("a VRAM that isn't split read by both registers", "vdp2/access.h",
	 "(split[h / VDP2_ACCESS_HALVES_PER_VRAM] ? h : (h & ~1UL))", "h", "LIMITS", "not the reads a screen needs"),
	("pattern names in any two banks", "vdp2_access.c", "((names & (names >> PND_RIVAL)) != 0) ||", "",
	 "LIMITS", "pattern names in two banks"),
	("the CPU's timing beside a read", "vdp2_access.c",
	 "vdp2_access_halves_fill(&pattern, setup.split, VDP2_ACCESS_FILL_CPU);", "", "LIMITS", "a CPU timing"),
	("screens the VDP2 wouldn't show", "vdp2_access.c",
	 "	if (!_shown(&setup)) {\n		return false;\n	}\n	for (uint32_t nbg = 0;", "	for (uint32_t nbg = 0;",
	 "LIMITS", "wouldn't show"),
	("a bit map's height left out of its size", "vdp2/access.h",
	 "(((size & VDP2_ACCESS_BITMAP_SIZE_512V) != 0) ? 1U : 0U)", "0U", "SIZES", "Table 4.11"),
]


def run(cc, folder, name="", old="", new=""):
	"""Builds the driver over copies of Janus's sources, name's with old changed to new, and runs it: (exit code,
	output)."""
	copies = {}
	for source in SOURCES:
		text = open(os.path.join(JANUS_VDP, source), encoding="utf-8").read()
		if source == name:
			if text.count(old) != 1:
				return 2, f"{source} has {text.count(old)} of the text the control changes"
			text = text.replace(old, new)
		copies[source] = os.path.join(folder, source)
		os.makedirs(os.path.dirname(copies[source]), exist_ok=True)
		open(copies[source], "w", encoding="utf-8", newline="\n").write(text)
	exe = os.path.join(folder, "access_banks.exe" if os.name == "nt" else "access_banks")
	# As access_place.py builds it: the copies find sdk/tests/vdp2's "vdp-internal.h", and MinGW lays vdp2_ioregs_t out
	# as the other compilers do.
	layout = ["-mno-ms-bitfields"] if os.name == "nt" else []
	build = subprocess.run([cc, "-std=c11", "-O2", "-Wall", "-Wextra", "-U_FORTIFY_SOURCE"] + layout + ([] if old else
		["-Werror"]) + ["-I", os.path.join(HERE, "vdp2", "host"), "-I", os.path.join(HERE, "mm", "host"), "-I", folder,
		"-I", JANUS_VDP, "-I", JANUS_GAMEMATH, "-o", exe, DRIVER, copies["vdp2_access.c"], copies["vdp2_regs.c"]],
		capture_output=True, text=True)
	if build.returncode:
		return 2, (build.stdout + build.stderr)[-3000:]
	try:
		r = subprocess.run([exe], capture_output=True, text=True, timeout=300)
	except subprocess.TimeoutExpired:
		return 2, "it doesn't end in 300 s"
	return r.returncode, r.stdout + r.stderr


def main():
	parser = argparse.ArgumentParser(description="Janus's placement of the cycle patterns by bank")
	parser.add_argument("--cc", default=os.environ.get("CC", "cc"))
	args = parser.parse_args()
	bad = 0
	with tempfile.TemporaryDirectory(prefix="access-banks-") as folder:
		with concurrent.futures.ThreadPoolExecutor(max_workers=JOBS) as pool:
			runs = [pool.submit(run, args.cc, os.path.join(folder, "0"))]
			runs += [pool.submit(run, args.cc, os.path.join(folder, str(k)), name, old, new)
				for k, (_what, name, old, new, _part, _words) in enumerate(CONTROLS, 1)]
			code, out = runs[0].result()
			results = [r.result() for r in runs[1:]]
	plain = re.search(r"^PLAIN (\d+) (\d+) (\d+) (\d+)$", out, re.M)
	limits = re.search(r"^LIMITS (\d+) (\d+) (\d+) (\d+)$", out, re.M)
	sizes = re.search(r"^SIZES (\d+)$", out, re.M)
	if code != 0 or not (plain and limits and sizes):
		print(out[-3000:].rstrip())
		print(f"FAIL the placement by bank: exit {code}")
		bad += 1
	else:
		print(f"ok   the search: {plain.group(1)} layouts as the plain search has them, {plain.group(2)} with a pattern; "
			f"{plain.group(3)} of the layouts in one row; {plain.group(4)} more the plain search gave up on")
		print(f"ok   vdp2_access_place_data: {limits.group(1)} patterns within ST-058-R2's limits; none, and nothing "
			f"written, for {limits.group(2)} the VDP2 wouldn't show, {limits.group(3)} with pattern names in two banks "
			f"a cycle can't read together and {limits.group(4)} without timings")
		print(f"ok   bit maps: the banks of {sizes.group(1)} sizes and places, Table 4.11's")
	for (what, _name, _old, _new, part, words), (code, out) in zip(CONTROLS, results):
		found = re.search(rf"^BAD {part} \d+: .*{re.escape(words)}.*$", out, re.M)
		ok = code == 1 and found
		print(f"{'ok  ' if ok else 'FAIL'} control {what}: " + (f"{re.search(r'^BADS (.*)$', out, re.M).group(1)} faults, "
			f"the first: {found.group(0)[4:]}" if ok else f"exit {code}: {out[-600:]}"))
		bad += not ok
	print("ok" if bad == 0 else f"FAIL {bad}")
	return 1 if bad else 0


if __name__ == "__main__":
	sys.exit(main())
