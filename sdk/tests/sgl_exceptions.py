#!/usr/bin/env python3
"""
Name:         sgl_exceptions.py
Description:  How much each of libsgl's SGL exceptions in scroll.c answers for (#484, #613): each exception's lines
              are taken out of a copy of scroll.c, and sgl_registers.py replays the function's states of spec/'s
              records against the copy. What it misses is what the exception makes SGL's, and must be the count
              scroll.c's comment gives it.
Version:      0.1.0
Created:      09-12-2026
Modified:     09-12-2026
Author:       Sebastian Toyos

    py sdk/tests/sgl_exceptions.py [--cc gcc] [--jobs 8] [--only slCharNbg0]

An exception is the step libsgl keeps on top of a call of ours where SGL's result is an error (CLAUDE.md, "OUR
LIBRARIES REPLACE SEGA'S"): ours alone must miss some states, or the exception is nothing, and with it every state
must come out as the records give it (sgl_registers.py's own run). The count is the differences sgl_registers.py
prints for the function's runs with the exception's lines taken out ("a copy without it misses N" in scroll.c), each
a register of a recorded state.

The control: the copy with nothing taken out misses nothing in any of the functions named, or the counts would hold
what scroll.c itself misses. A text that isn't in scroll.c exactly once fails as a case (an exception moved or gone).
The exit code is 0 when every count is the one EXCEPTIONS gives and the control passes.
"""

import argparse
import concurrent.futures
import os
import re
import shutil
import subprocess
import sys
import tempfile
import time

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.normpath(os.path.join(HERE, "..", ".."))
SCROLL_C = os.path.join(ROOT, "sdk", "janus", "libsgl", "scroll.c")
REGISTERS = os.path.join(HERE, "sgl_registers.py")

# (exception, the lines taken out of scroll.c, {function: the differences without them}), as scroll.c's comments
# give them.
EXCEPTIONS = [
	# #613: the character, plane and byte-wide settings.
	("slCharNbg0, CHCTLA's low byte whole",
	 ["\t_sgl_past_field(CHCTLA, VDP2_FIELDS_CHCTL_NBG0, SGL_CHAR_NBG0, (type | size) & SGL_CHAR_NBG0);\n"],
	 {"slCharNbg0": 2}),
	("slCharNbg1, CHCTLA's high byte whole",
	 ["\t_sgl_past_field(CHCTLA, VDP2_FIELDS_CHCTL_NBG1, SGL_CHAR_NBG1,\n"
	  "\t    ((uint32_t)(type | size) << SGL_CHAR_NBG1_SHIFT) & SGL_CHAR_NBG1);\n"],
	 {"slCharNbg1": 4}),
	("slCharNbg2, CHCTLB's bits 3 to 0 SGL's whole",
	 ["\t_sgl_past_field(CHCTLB, 0, SGL_CHAR_NBG2, ((type >> SGL_CHAR_NBG2_TYPE_SHIFT) | size) & SGL_BYTE_MASK);\n"],
	 {"slCharNbg2": 35}),
	("slCharNbg3, CHCTLB's bits 7 to 4 SGL's whole",
	 ["\t_sgl_past_field(CHCTLB, 0, SGL_CHAR_NBG3, (((uint32_t)type << SGL_CHAR_NBG3_TYPE_SHIFT) |\n"
	  "\t    ((uint32_t)size << SGL_CHAR_NBG3_SIZE_SHIFT)) & SGL_BYTE_MASK);\n"],
	 {"slCharNbg3": 33}),
	("slCharRbg0, CHCTLB's high byte whole",
	 ["\t_sgl_past_field(CHCTLB, VDP2_FIELDS_CHCTL_RBG0, SGL_CHAR_RBG0,\n"
	  "\t    ((uint32_t)(type | size) << SGL_CHAR_RBG0_SHIFT) & SGL_CHAR_RBG0);\n"],
	 {"slCharRbg0": 4}),
	("slPlane*, the argument ORed into the field's byte",
	 ["\t_sgl_past_field(PLSZ, field, field, ((uint32_t)size << shift) & byte);\n"],
	 {"slPlaneNbg0": 14, "slPlaneNbg1": 15, "slPlaneNbg2": 14, "slPlaneNbg3": 0, "slPlaneRA": 15, "slPlaneRB": 14}),
	("slBMPalette past its group",
	 ["\t\t_sgl_byte_past((int32_t)BMPNA + number, SGL_BMP_KEEP, palette);\n"],
	 {"slBMPalette": 247}),
	("slBMPalette's bits 5 and 4 kept",
	 ["\t\tvdp2_regs_number_byte_bits_set(BMPNA, VDP2_FIELDS_BMPN_FIRST, VDP2_FIELDS_BMPN_LAST, number,\n"
	  "\t\t    (uint8_t)(palette & SGL_BMP_KEEP), (uint8_t)palette);\n"],
	 {"slBMPalette": 68}),
	("slZoomMode past its group", ["\t\t_sgl_byte_past((int32_t)ZMCTL + number, 0, mode);\n"], {"slZoomMode": 279}),
	("slPriority past its group", ["\t\t_sgl_byte_past((int32_t)PRINA + number, 0, priority);\n"], {"slPriority": 108}),
	("slColRate past its group", ["\t\t_sgl_byte_past((int32_t)CCRNA + number, 0, rate);\n"], {"slColRate": 108}),
	("slScrTransparent, BGON's high byte whole",
	 ["\t_sgl_past_field(BGON, (uint16_t)(VDP2_FIELDS_BGON_TPON << VDP2_FIELDS_BGON_TPON_SHIFT), SGL_BGON_TRANSPARENT,\n"
	  "\t    ((uint32_t)screens << SGL_BGON_TRANSPARENT_SHIFT) & SGL_BGON_TRANSPARENT);\n"],
	 {"slScrTransparent": 3}),
	("slSpriteCCalcNum, the argument's bytes swapped",
	 ["\t_sgl_past_field(SPCTL, SGL_SPCTL_CC_NUMBER, SGL_SPCTL_CC_NUMBER, _sgl_swap_bytes(number));\n"],
	 {"slSpriteCCalcNum": 13}),
	("slSpriteCCalcCond, the argument's bytes swapped",
	 ["\t_sgl_past_field(SPCTL, SGL_SPCTL_CC_CONDITION, SGL_SPCTL_CC_CONDITION,\n"
	  "\t    _sgl_swap_bytes((uint16_t)((uint32_t)condition << SGL_SPCTL_CONDITION_SHIFT)));\n"],
	 {"slSpriteCCalcCond": 14}),
	("slColorCalc, CCCTL's bits 11 to 0 whole",
	 ["\t_sgl_past_field(CCCTL, VDP2_FIELDS_CCCTL_ENABLES_MODES, SGL_CCCTL_REPLACED, mode);\n"],
	 {"slColorCalc": 6}),
	("slColorCalcOn, CCCTL's low byte whole",
	 ["\t_sgl_past_field(CCCTL, VDP2_FIELDS_CCCTL_ENABLES, SGL_CCCTL_ENABLES, screens & SGL_CCCTL_ENABLES);\n"],
	 {"slColorCalcOn": 1}),
	("slColRAMMode, the argument's bits 2 and 3",
	 ["\t_sgl_past_field(RAMCTL, SGL_RAMCTL_COLOR_MODE, SGL_RAMCTL_COLOR_MODE,\n"
	  "\t    (uint32_t)(uint16_t)((uint32_t)mode << SGL_RAMCTL_COLOR_MODE_SHIFT));\n"],
	 {"slColRAMMode": 14}),
	("slColOffsetA, each color 16 bits",
	 ["\t_sgl_past_field(COAR, VDP2_FIELDS_COLOR_OFFSET, SGL_WORD_MASK, (uint16_t)red);\n"
	  "\t_sgl_past_field(COAG, VDP2_FIELDS_COLOR_OFFSET, SGL_WORD_MASK, (uint16_t)green);\n"
	  "\t_sgl_past_field(COAB, VDP2_FIELDS_COLOR_OFFSET, SGL_WORD_MASK, (uint16_t)blue);\n"],
	 {"slColOffsetA": 29}),
	("slColOffsetB, each color 16 bits",
	 ["\t_sgl_past_field(COBR, VDP2_FIELDS_COLOR_OFFSET, SGL_WORD_MASK, (uint16_t)red);\n"
	  "\t_sgl_past_field(COBG, VDP2_FIELDS_COLOR_OFFSET, SGL_WORD_MASK, (uint16_t)green);\n"
	  "\t_sgl_past_field(COBB, VDP2_FIELDS_COLOR_OFFSET, SGL_WORD_MASK, (uint16_t)blue);\n"],
	 {"slColOffsetB": 26}),
	("slColOffsetOn, CLOFEN whole",
	 ["\t_sgl_past_field(CLOFEN, VDP2_FIELDS_CLOF_SCREENS, SGL_WORD_MASK, screens);\n"],
	 {"slColOffsetOn": 9}),
	("slColOffsetAUse, the argument past the screens",
	 ["\t_sgl_past_field(CLOFEN, VDP2_FIELDS_CLOF_SCREENS, 0, screens);\n"
	  "\t_sgl_past_field(CLOFSL, VDP2_FIELDS_CLOF_SCREENS, screens, 0);\n"],
	 {"slColOffsetAUse": 90}),
	("slColOffsetBUse, the argument past the screens",
	 ["\t_sgl_past_field(CLOFEN, VDP2_FIELDS_CLOF_SCREENS, 0, screens);\n"
	  "\t_sgl_past_field(CLOFSL, VDP2_FIELDS_CLOF_SCREENS, 0, screens);\n"],
	 {"slColOffsetBUse": 84}),
	("slRparaMode, RPMD whole", ["\t_sgl_past_field(RPMD, VDP2_FIELDS_RPMD, SGL_WORD_MASK, mode);\n"],
	 {"slRparaMode": 15}),
]


def measure(args, folder, index, removed, functions):
	"""The differences sgl_registers.py prints for these functions with the texts taken out: ({function: count},
	[problems])."""
	text = open(SCROLL_C, encoding="utf-8").read()
	problems = []
	for line in removed:
		if text.count(line) != 1:
			problems.append(f"scroll.c has {text.count(line)} of {line.strip()[:60]!r}")
		text = text.replace(line, "")
	if problems:
		return {}, problems
	source = os.path.join(folder, f"scroll_{index}.c")
	open(source, "w", encoding="utf-8", newline="\n").write(text)
	command = [sys.executable, REGISTERS, "--source", source, "--cc", args.cc, "--errors", "1000000"]
	for function in functions:
		command += ["--function", function]
	run = subprocess.run(command, capture_output=True, text=True)
	counts = {f: int(n) for f, n in re.findall(r"^(?:ok|FAIL) +(\w+): .*, (\d+) differences$", run.stdout, re.M)}
	missing = [f for f in functions if f not in counts]
	if missing:
		problems.append(f"sgl_registers.py gave no count for {', '.join(missing)}: {(run.stdout + run.stderr)[-1500:]}")
	return counts, problems


def main():
	parser = argparse.ArgumentParser(description="the states each of scroll.c's SGL exceptions answers for")
	parser.add_argument("--cc", default=os.environ.get("CC", "cc"))
	parser.add_argument("--jobs", type=int, default=8)
	parser.add_argument("--only", action="append", help="only the exceptions of this function")
	args = parser.parse_args()
	cases = [c for c in EXCEPTIONS if not args.only or set(c[2]) & set(args.only)]
	every = sorted({f for _name, _removed, counts in cases for f in counts})
	runs = [("control: nothing taken out", [], {f: 0 for f in every})] + cases
	folder = tempfile.mkdtemp(prefix="sgl-exceptions-")
	start = time.time()
	try:
		with concurrent.futures.ThreadPoolExecutor(max_workers=args.jobs) as pool:
			futures = [pool.submit(measure, args, folder, i, removed, list(counts))
				for i, (_name, removed, counts) in enumerate(runs)]
			# In EXCEPTIONS' order, whichever ends first.
			results = [f.result() for f in futures]
	finally:
		shutil.rmtree(folder, ignore_errors=True)
	bad = 0
	for (name, _removed, expected), (got, problems) in zip(runs, results):
		for function, count in expected.items():
			if function in got and got[function] != count:
				problems.append(f"{function} misses {got[function]}, where scroll.c gives {count}")
		if not name.startswith("control") and got and not any(got.values()):
			problems.append("it misses nothing: the exception changes nothing in the records")
		print(f"{'FAIL' if problems else 'ok  '} {name}: " + ("; ".join(problems) or
			", ".join(f"{f} {got[f]}" for f in expected)))
		bad += bool(problems)
	print(f"{len(runs)} runs in {time.time() - start:.0f} s")
	print("ok" if bad == 0 else f"FAIL {bad}")
	return 1 if bad else 0


if __name__ == "__main__":
	sys.exit(main())
