#!/usr/bin/env python3
"""
Name:         sgl_exceptions.py
Description:  How much each of libsgl's SGL exceptions in scroll.c answers for (#484, #613 to #616): each exception's
              lines are taken out of a copy of scroll.c, and sgl_registers.py replays the function's states of spec/'s
              records against the copy. What it misses is what the exception makes SGL's, and must be the count
              scroll.c's comment gives it.
Version:      0.8.0
Created:      09-12-2026
Modified:     25-12-2026 (0.8.0: slScrMatSet's with a coefficient table, over records/scroll_ktable.txt, #947)
              25-12-2026 (0.7.0: slScrAutoDisp's by its placement by bank, over records/slScrAutoDisp_places.txt too;
              VRAM-B's T3 after T0 is the manual's own rule, no exception, #1040)
              09-12-2026 (0.2.0: #614's exceptions; a line found by the text after it, #614)
              09-12-2026 (0.3.0: the files of several functions counted too, scroll_mixed, scroll_kept and
              scroll_color_mode, #614)
              09-12-2026 (0.4.0: the rotation parameter tables', coefficient table's and perspective table's
              exceptions, #615), 09-12-2026 (0.5.0: slScrAutoDisp's, #616)
              15-12-2026 (0.5.1: slColOffsetOn's and slColOffsetBUse's counts, 27 and 102, over #540's runs of
              round 2 and records/scroll_col_offset.txt)
              15-12-2026 (0.6.0: slScrMatSet's span over records/slScrMatSet_wrap.txt too, and its center kept beside
              the tables, #541; 0.6.1: the center is Janus's option since #825, no exception)
Author:       Sebastian Toyos

    py sdk/tests/sgl_exceptions.py [--cc gcc] [--jobs 8] [--only slCharNbg0]

An exception is the step libsgl keeps on top of a call of ours where SGL's result is an error (CLAUDE.md, "OUR
LIBRARIES REPLACE SEGA'S"): ours alone must miss some states, or the exception is nothing, and with it every state
must come out as the records give it (sgl_registers.py's own run). The count is the differences sgl_registers.py
prints for the function's runs with the exception's lines taken out ("a copy without it misses N" in scroll.c), each
a register of a recorded state. A file of several functions (sgl_registers.py's SHARED: scroll_mixed, scroll_kept,
scroll_color_mode) is named like a function, and counts what its run misses: there a function's states come after
other functions', and an exception can show only there (the map offset's fourth bit, #614).

The control: the copy with nothing taken out misses nothing in any of the functions named, or the counts would hold
what scroll.c itself misses. A text that isn't in scroll.c exactly once fails as a case (an exception moved or gone). A
line that is in scroll.c more than once is given with the text that follows it, (line, after): the line is taken out
where that text follows it, and the text stays.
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
# give them. A line scroll.c has more than once is (line, the text after it).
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
	 {"slColOffsetOn": 27}),
	("slColOffsetAUse, the argument past the screens",
	 ["\t_sgl_past_field(CLOFEN, VDP2_FIELDS_CLOF_SCREENS, 0, screens);\n"
	  "\t_sgl_past_field(CLOFSL, VDP2_FIELDS_CLOF_SCREENS, screens, 0);\n"],
	 {"slColOffsetAUse": 90}),
	("slColOffsetBUse, the argument past the screens",
	 ["\t_sgl_past_field(CLOFEN, VDP2_FIELDS_CLOF_SCREENS, 0, screens);\n"
	  "\t_sgl_past_field(CLOFSL, VDP2_FIELDS_CLOF_SCREENS, 0, screens);\n"],
	 {"slColOffsetBUse": 102}),
	("slRparaMode, RPMD whole", ["\t_sgl_past_field(RPMD, VDP2_FIELDS_RPMD, SGL_WORD_MASK, mode);\n"],
	 {"slRparaMode": 15}),
	# #614: maps, pages and bit maps from addresses.
	("slMapNbg*, the planes and map offset from the whole address",
	 ["\tconst uint32_t addresses[SGL_NBG_PLANES] = { _sgl_address(a), _sgl_address(b), _sgl_address(c), _sgl_address(d) };\n",
	 "\t_sgl_map_whole(mpab, SGL_NBG_PLANES, addresses, MPOFN, offset_shift, _sgl_page_shift(pnc, chctl, size_bit));\n"],
	 {"slMapNbg0": 224, "slMapNbg1": 224, "slMapNbg2": 14, "slMapNbg3": 224, "scroll_mixed": 174, "scroll_kept": 6}),
	("sl1MapRA and sl1MapRB, the planes and map offset from the whole address",
	 ["\tuint32_t addresses[SGL_ROTATION_PLANES];\n", "\t\taddresses[k] = _sgl_address(map);\n",
	 "\t_sgl_map_whole(mpab, SGL_ROTATION_PLANES, addresses, MPOFR, offset_shift,\n"
	  "\t    _sgl_page_shift(PNCR, CHCTLB, VDP2_FIELDS_CHCTLB_R0CHSZ));\n"],
	 {"sl1MapRA": 200, "sl1MapRB": 200, "scroll_mixed": 31, "scroll_kept": 4}),
	# Only the records that start with the fourth bit set tell it: the files of several functions.
	("slMapNbg*, sl1Map and sl16Map, the map offset's fourth bit cleared",
	 ["\t_sgl_map_offset_bit3(MPOFN, offset_shift);\n",
	  ("\t_sgl_map_offset_bit3(MPOFR, offset_shift);\n", "}\n\nvoid\nsl1MapRA"),
	  ("\t_sgl_map_offset_bit3(MPOFR, offset_shift);\n", "\n\t/* SGL exception, past the field: a plane is the byte")],
	 {"scroll_kept": 14, "scroll_mixed": 152}),
	("sl16MapRA and sl16MapRB, the planes past their six bits",
	 ["\tconst uint32_t shift = _sgl_page_shift(PNCR, CHCTLB, VDP2_FIELDS_CHCTLB_R0CHSZ) - VDP2_FIELDS_MAP_UNIT_SHIFT;\n"
	  "\n"
	  "\tfor (uint32_t k = 0; k < SGL_ROTATION_PLANES; k += 2) {\n"
	  "\t\t_sgl_past_field(mpab + k, SGL_PLANE_PAIR, SGL_WORD_MASK,\n"
	  "\t\t    ((uint32_t)(layout[k + 1] >> shift) << VDP2_FIELDS_PLANE_PAIR_SHIFT) | (uint32_t)(layout[k] >> shift));\n"
	  "\t}\n"],
	 {"sl16MapRA": 120, "sl16MapRB": 120, "scroll_mixed": 1159, "scroll_kept": 416}),
	("sl16MapRB, the first byte signed",
	 ["\tconst uint32_t shift = _sgl_page_shift(PNCR, CHCTLB, VDP2_FIELDS_CHCTLB_R0CHSZ) - VDP2_FIELDS_MAP_UNIT_SHIFT;\n"
	  "\tconst int32_t first = (int8_t)layout[0];\n"
	  "\n"
	  "\t_sgl_past_field(MPOFR, 0, (uint16_t)(VDP2_FIELDS_MAP_OFFSET_MASK << VDP2_FIELDS_MPOFR_RB_SHIFT),\n"
	  "\t    ((uint32_t)(first >> (shift + VDP2_FIELDS_PLANE_BITS)) & VDP2_FIELDS_MAP_OFFSET_MASK) <<\n"
	  "\t    VDP2_FIELDS_MPOFR_RB_SHIFT);\n"],
	 {"sl16MapRB": 28, "scroll_mixed": 37, "scroll_kept": 2}),
	("slPage*, the supplement in one form",
	 ["\tconst bool four_bytes = vdp2_fields_crmd_four_bytes(vdp2_regs_word_get(RAMCTL));\n"
	  "\n"
	  "\t_sgl_past_field(pnc, 0, VDP2_FIELDS_PNC_SUPPLEMENT, vdp2_fields_pnc_supplement(\n"
	  "\t    vdp2_fields_character_number(_sgl_address(cells)), vdp2_fields_palette_number(_sgl_address(colors),\n"
	  "\t    four_bytes), (vdp2_regs_word_get(chctl) & size_bit) != 0, false, true));\n"],
	 {"slPageNbg0": 162, "slPageNbg1": 128, "slPageNbg2": 57, "slPageNbg3": 16, "slPageRbg0": 162,
	  "scroll_mixed": 616, "scroll_color_mode": 120}),
	("slPage*, the third argument ORed in whole", ["\t_sgl_past_field(pnc, VDP2_FIELDS_PNC_CONTROL, 0, data);\n"],
	 {"slPageNbg0": 12, "slPageNbg1": 12, "slPageNbg2": 12, "slPageNbg3": 10, "slPageRbg0": 12}),
	("slBitMapNbg0, the arguments past the bit map's field",
	 ["\t_sgl_past_field(CHCTLA, VDP2_FIELDS_CHCTL_BITMAP, SGL_BITMAP_NBG0, type | size);\n"],
	 {"slBitMapNbg0": 145, "scroll_mixed": 645}),
	("slBitMapNbg0, the map offset from the whole address",
	 ["\t_sgl_bitmap_offset(VDP2_FIELDS_MPOFN_SHIFT(0), bitmap);\n"], {"slBitMapNbg0": 8, "scroll_mixed": 29, "scroll_kept": 2}),
	("slBitMapNbg1, the arguments past the bit map's field",
	 ["\t_sgl_past_field(CHCTLA, (uint16_t)((VDP2_FIELDS_CHCTL_BITMAP << SGL_CHAR_NBG1_SHIFT) & VDP2_FIELDS_CHCTL_NBG1),\n"
	  "\t    SGL_BITMAP_NBG1, (uint32_t)(type | size) << SGL_CHAR_NBG1_SHIFT);\n"],
	 {"slBitMapNbg1": 123, "scroll_mixed": 672}),
	("slBitMapNbg1, the map offset from the whole address",
	 ["\t_sgl_bitmap_offset(VDP2_FIELDS_MPOFN_SHIFT(1), bitmap);\n"], {"slBitMapNbg1": 8, "scroll_mixed": 53, "scroll_kept": 2}),
	("slBitMapRbg0, the arguments past the bit map's fields and bit 11 cleared",
	 ["\t_sgl_past_field(CHCTLB, (uint16_t)((VDP2_FIELDS_CHCTL_BITMAP << SGL_CHAR_RBG0_SHIFT) & VDP2_FIELDS_CHCTL_RBG0),\n"
	  "\t    SGL_BITMAP_RBG0, (uint32_t)(type | size) << SGL_CHAR_RBG0_SHIFT);\n"],
	 {"slBitMapRbg0": 123, "scroll_mixed": 2899, "scroll_kept": 2}),
	("slBitMapRbg0, MPOFR the whole address",
	 ["\t_sgl_past_field(MPOFR, 0, SGL_WORD_MASK, _sgl_address(bitmap) >> VDP2_FIELDS_BITMAP_OFFSET_SHIFT);\n"],
	 {"slBitMapRbg0": 145, "scroll_mixed": 159, "scroll_kept": 4}),
	# #615: the rotation parameter tables, the coefficient table and the perspective table.
	("slRparaInitSet, RPTAU and RPTAL the whole address in words",
	 ["\t_sgl_rpta_whole(a);\n"],
	 {"slRparaInitSet": 4}),
	("slScrMatSet, the span divided first",
	 ["\t_sgl_ramp_q(r, m[0][2], m[1][2], m[SGL_MATRIX_ROW_T][2], width - 1, height - 1);\n"],
	 {"slScrMatSet": 1190}),
	# #947: with a coefficient table, over records/scroll_ktable.txt.
	("slScrMatSet, KAst's base in 2-word coefficients",
	 ["\tnumber = vdp2_fields_coefficient_number(_sgl_address(address), false);\n"],
	 {"slScrMatSet": 178}),
	("slScrMatSet, tz at 80000000H above 0",
	 ["\t_sgl_depth_edge(&depth, plane.translation.z);\n"],
	 {"slScrMatSet": 11}),
	("slScrMatSet, the coefficients' step rounded down",
	 ["\tspan -= span % SGL_KTABLE_SPAN;\n"],
	 {"slScrMatSet": 105}),
	("slScrMatSet, a coefficient past its bits",
	 ["\tif (_sgl_coeff_past(depth, scale, VDP2_FIELDS_COEFF_SCALE_MAX)) {\n"
	  "\t\treturn (uint32_t)scale & VDP2_FIELDS_COEFF_SCALE_MAX;\n\t}\n",
	  "\tif (_sgl_coeff_past(depth, scale, VDP2_FIELDS_COEFF_WORD_SCALE_MAX)) {\n"
	  "\t\treturn ((uint32_t)scale & VDP2_FIELDS_COEFF_WORD_SCALE_MAX) >> VDP2_FIELDS_COEFF_WORD_SHIFT;\n\t}\n"],
	 {"slScrMatSet": 44}),
	("slScrMatSet, a shift of -1 as 0",
	 ["\tif (shift == -1) {\n\t\tshift = 0;\n\t}\n"],
	 {"slScrMatSet": 20}),
	("slScrMatSet, the reciprocal first",
	 ["\t\t_sgl_ktable_ramp(&ramp, &depth, shift);\n"],
	 {"slScrMatSet": 921}),
	# slScrMatSet's half the screen at 640 and 704 dots: scroll.md's #380 run, which spec/ has no record of (55 of 198).
	("slKtableRA and slKtableRB, KTCTL's byte past the fields",
	 ["\t_sgl_past_field(KTCTL, (uint16_t)(VDP2_FIELDS_KTCTL_FIELDS << shift), (uint16_t)byte_mask,\n"
	  "\t    ((uint32_t)mode & mode_mask) << shift);\n"],
	 {"slKtableRA": 1885, "slKtableRB": 1813}),
	("slKtableRA and slKtableRB, KTAOF's byte cleared",
	 ["\t_sgl_past_field(KTAOF, (uint16_t)(VDP2_FIELDS_KTAOS_MASK << shift), (uint16_t)byte_mask, 0);\n"],
	 {"slKtableRA": 538, "slKtableRB": 538}),
	("slKtableRA and slKtableRB, RxKTAOS from the whole address",
	 ["\t_sgl_past_field(KTAOF, 0, (uint16_t)(VDP2_FIELDS_KTAOS_MASK << shift),\n"
	  "\t    vdp2_fields_ktaos(vdp2_fields_coefficient_number(_sgl_address(address),\n"
	  "\t    (mode & VDP2_FIELDS_KTCTL_KDBS) != 0)) << shift);\n"],
	 {"slKtableRA": 17, "slKtableRB": 0}),
	("slMakeKtable, the coefficient rounded down",
	 ["\t\tvalue = _sgl_ktable_floor(value, i);\n"],
	 {"slMakeKtable": 2}),
	("slScrAutoDisp, the codes of the reads tried",
	 ["\t_sgl_auto_tried(&pattern, &tried);\n"],
	 {"slScrAutoDisp": 854}),
	("slScrAutoDisp, the second half's register when a VRAM isn't split",
	 ["\t\t_sgl_auto_unsplit(&read[nbg], &data);\n"],
	 {"slScrAutoDisp": 4491}),
	("slScrAutoDisp, BGON's low byte whole",
	 ["\t_sgl_past_field(BGON, VDP2_FIELDS_BGON_ON, SGL_AUTO_ARG_SCREENS, screens & SGL_AUTO_ARG_SCREENS);\n"],
	 {"slScrAutoDisp": 408}),
]


def measure(args, folder, index, removed, functions):
	"""The differences sgl_registers.py prints for these functions with the texts taken out: ({function: count},
	[problems])."""
	text = open(SCROLL_C, encoding="utf-8").read()
	problems = []
	for line in removed:
		line, after = line if isinstance(line, tuple) else (line, "")
		if text.count(line + after) != 1:
			problems.append(f"scroll.c has {text.count(line + after)} of {(line + after).strip()[:60]!r}")
		text = text.replace(line + after, after)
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
