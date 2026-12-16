#!/usr/bin/env python3
"""
Name:         regs_controls.py
Description:  The controls of vdp2_test's register-level and VRAM table checks (#581), its field checks
              (#613, #614) and its colour RAM mode checks (#760): each one is a copy of Janus's VDP2 folder with one
              rule of vdp2_regs.c, vdp2_vram_tables.c, vdp2_scrn_fields.c, vdp2/fields.h or vdp2_cram.c broken, built
              as vdp2_test's VDP_DIR, which must fail the checks that rule answers for, and only those.
Version:      0.10.0
Created:      08-12-2026
Modified:     09-12-2026 (0.2.0: the field checks' controls, #613)
              09-12-2026 (0.3.0: the controls of the maps, pattern name control, bit maps and banks, #614)
              09-12-2026 (0.4.0: the controls of the reduction step, the rotation tables, RPTA, the coefficient table
              and the perspective table, #615)
              13-12-2026 (0.5.0: vdp2_scrn_rotation_rp_table_set's RPTA, #672; the pattern name supplement's one rule,
              #671; --only)
              13-12-2026 (0.6.0: vdp2_scrn_rotation_rp_mode_set's RPMD, #728)
              13-12-2026 (0.7.0: vdp2_scrn_rotation_coeff_params_set's KTCTL, #729)
              13-12-2026 (0.8.0: vdp2_vram_cycp_bank_clear's bank, #731)
              14-12-2026 (0.9.0: vdp2_cram_mode_set's assert and its mask, #760)
              15-12-2026 (0.10.0: the controls of the two centers a rotation table's translation counts from, #825)
Author:       Sebastian Toyos

    py sdk/tests/vdp2/regs_controls.py [--cmake cmake] [--generator Ninja] [--cc gcc] [--only TEXT ...]

Each control first checks that its text is in the source once and that the copy differs from it, so a control that
changes nothing fails as a control (a rule broken where the code no longer has it). Then vdp2_test is configured,
built and run on the copy: it must end with code 1 and print FAIL for every check named, and ok for the others of
REGS, RPT, KTABLE, BACK and FIELDS. With no arguments CMake picks its own generator and compiler (on Windows, Visual
Studio's: MinGW's gcc doesn't build vdp2_test, whose -pedantic stops at sys/cdefs.h's #include_next).
"""

import argparse
import os
import re
import shutil
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
VDP_DIR = os.path.normpath(os.path.join(HERE, "..", "..", "janus", "libjanus", "scu", "bus", "b", "vdp"))
GROUPS = ("REGS", "RPT", "KTABLE", "BACK", "FIELDS", "RPMD", "KTCTL", "CYCP", "CRAM")

# (name, file, text, broken text, the checks that must fail, by the start of their text)
CONTROLS = [
	("the value's bits outside the mask written too", "vdp2_regs.c",
	 "(*word & ~mask) | (value & mask)", "(*word & ~mask) | value",
	 # All three give a value with bits outside the mask (1234 under 0FF0, FFFF under 00F0,
	 # 3C under 0F), so all three rest on this rule.
	 ["vdp2_regs_bits_set writes the bits under the mask", "vdp2_regs_bits_set leaves the value's bits outside the mask",
	  "vdp2_regs_byte_bits_set writes",
	  # #613's: a field given FFH, the field's bits set from FFFF and a byte given FF under CF.
	  "vdp2_regs_field_set leaves", "vdp2_regs_field_bits_set sets", "vdp2_regs_number_byte_bits_set writes the byte's",
	  # #614's: RBG0's bit map from FFH, bit 8 outside the field's mask.
	  "vdp2_scrn_bitmap_control_set, RBG0",
	  # #615's: RPTAL from word 3FF81H, bit 0 outside RPTA's mask.
	  "vdp2_scrn_rotation_table_address_set"]),
	("an even offset taken as the word's low byte", "vdp2_regs.c",
	 "((offset & 1) == 0) ? VDP2_REGS_BYTE_BITS : 0", "((offset & 1) != 0) ? VDP2_REGS_BYTE_BITS : 0",
	 ["vdp2_regs_byte_set at an even offset", "vdp2_regs_byte_set at an odd offset",
	  "vdp2_regs_byte_bits_set writes", "vdp2_regs_byte_set at 11FH", "vdp2_regs_number_byte_bits_set writes"]),
	("write_now writing the register after the one named", "vdp2_regs.c",
	 "vdp2_regs[offset >> 1] = ", "vdp2_regs[(offset >> 1) + 1] = ",
	 ["vdp2_regs_write_now writes the register"]),
	("the low word first", "vdp2_vram_tables.c",
	 "        __vdp2_bus_write16(address, (uint16_t)(value >> VDP2_VRAM_TABLES_HIGH_SHIFT));\n"
	 "        __vdp2_bus_write16(address + VDP2_VRAM_TABLES_WORD_BYTES, (uint16_t)(value & VDP2_VRAM_TABLES_WORD_MASK));\n",
	 "        __vdp2_bus_write16(address + VDP2_VRAM_TABLES_WORD_BYTES, (uint16_t)(value & VDP2_VRAM_TABLES_WORD_MASK));\n"
	 "        __vdp2_bus_write16(address, (uint16_t)(value >> VDP2_VRAM_TABLES_HIGH_SHIFT));\n",
	 ["the rotation parameter tables go", "the coefficients go at the address"]),
	("table B right after A's 60H", "vdp2_vram_tables.c",
	 "t * VDP2_FIELDS_RPT_B_OFFSET", "t * VDP2_FIELDS_RPT_LONGS * VDP2_VRAM_TABLES_LONG_BYTES",
	 ["the rotation parameter tables go"]),
	("BKTAU cut to its bank's bits", "vdp2_vram_tables.c",
	 "(uint16_t)(words >> VDP2_VRAM_TABLES_HIGH_SHIFT));", "(uint16_t)((words >> VDP2_VRAM_TABLES_HIGH_SHIFT) & 0x0007));",
	 ["the back colour at its address"]),
	# #613's calls by field and by byte number, and a screen's fields.
	("a field written at bit 0, not at its place", "vdp2_regs.c",
	 "(uint16_t)((uint32_t)field << shift), (uint16_t)(value << shift));", "field, (uint16_t)value);",
	 ["vdp2_regs_field_set writes", "vdp2_regs_field_set leaves",
	  # #614's map offsets, written with it: NBG1's and rotation parameter B's fields aren't at bit 0.
	  "vdp2_scrn_map_planes_set, NBG1", "vdp2_scrn_map_planes_set, rotation", "vdp2_scrn_map_units_set, rotation parameter B",
	  "vdp2_scrn_bitmap_map_offset_set"]),
	("the field's bits all written, not the ones named", "vdp2_regs.c",
	 "vdp2_regs_bits_set(offset, (uint16_t)(field & bits), value);", "vdp2_regs_bits_set(offset, field, value);",
	 ["vdp2_regs_field_bits_set sets", "vdp2_regs_field_bits_set clears"]),
	("the bits named written past the field", "vdp2_regs.c",
	 "vdp2_regs_bits_set(offset, (uint16_t)(field & bits), value);", "vdp2_regs_bits_set(offset, bits, value);",
	 ["vdp2_regs_field_bits_set sets", "vdp2_regs_field_bits_set clears"]),
	("the group's last byte left out", "vdp2_regs.c",
	 "(number > last)", "(number >= last)", ["vdp2_regs_number_byte_bits_set writes the byte at"]),
	("the group's first byte left out", "vdp2_regs.c",
	 "(number < first)", "(number <= first)", ["vdp2_regs_number_byte_bits_set writes the byte at"]),
	("NBG2 and NBG3 in CHCTLA", "vdp2_scrn_fields.c",
	 "vdp2_fields_char_control_in_b(screen) ? CHCTLB : CHCTLA", "(screen == VDP2_FIELDS_SCREEN_RBG0) ? CHCTLB : CHCTLA",
	 ["vdp2_scrn_char_control_set, NBG2", "vdp2_scrn_char_control_set, NBG3"]),
	("NBG3's bits at NBG2's place", "vdp2/fields.h",
	 "((chcn * VDP2_FIELDS_CHCTL_NBG23_CHCN) | chsz) << VDP2_FIELDS_CHCTL_NBG3_SHIFT)",
	 "((chcn * VDP2_FIELDS_CHCTL_NBG23_CHCN) | chsz))",
	 ["vdp2_scrn_char_control_set, NBG3", "vdp2_fields_char_control_get reads back"]),
	("RBG0's field taking bit 11", "vdp2/fields.h",
	 "#define VDP2_FIELDS_CHCTL_RBG0\t\t0x7700", "#define VDP2_FIELDS_CHCTL_RBG0\t\t0x7F00",
	 ["vdp2_scrn_char_control_set, RBG0"]),
	("TPON one bit low", "vdp2/fields.h",
	 "#define VDP2_FIELDS_BGON_TPON_SHIFT\t8", "#define VDP2_FIELDS_BGON_TPON_SHIFT\t7", ["vdp2_fields_bgon_tpon"]),
	("SPCCCS one bit low", "vdp2/fields.h",
	 "#define VDP2_FIELDS_SPCTL_SPCCCS_SHIFT\t12", "#define VDP2_FIELDS_SPCTL_SPCCCS_SHIFT\t11",
	 ["vdp2/fields.h's fields of #613"]),
	("the priority group a byte short", "vdp2/fields.h",
	 "#define VDP2_FIELDS_PRI_LAST\t\t5", "#define VDP2_FIELDS_PRI_LAST\t\t4", ["vdp2/fields.h's byte groups"]),
	# #614's maps, pattern name control, bit maps and rotation banks from addresses.
	("the CPU's address taken as the place in VRAM", "vdp2_scrn_fields.c",
	 "vdp2_fields_page_number(vdp2_fields_vram_place((uint32_t)planes[k]), page_shift)",
	 "vdp2_fields_page_number((uint32_t)planes[k], page_shift)",
	 # 25E00000H over 2000H and 4000H has map offset bits; over 800H its are plane A's 70000H's.
	 ["vdp2_scrn_map_planes_set, NBG0", "vdp2_scrn_map_planes_set, rotation"]),
	("the map offset from plane B", "vdp2_scrn_fields.c",
	 "vdp2_fields_map_offset(pages[0])", "vdp2_fields_map_offset(pages[1])",
	 ["vdp2_scrn_map_planes_set, NBG1"]),
	("the pattern name size read backwards", "vdp2_scrn_fields.c",
	 "(vdp2_regs_word_get(regs->pnc) & VDP2_FIELDS_PNC_1WORD) == 0,",
	 "(vdp2_regs_word_get(regs->pnc) & VDP2_FIELDS_PNC_1WORD) != 0,",
	 ["vdp2_scrn_map_planes_set", "vdp2_scrn_map_units_set"]),
	("the planes in the pair swapped", "vdp2/fields.h",
	 "(vdp2_fields_plane(second_page) << VDP2_FIELDS_PLANE_PAIR_SHIFT) |\n\t    vdp2_fields_plane(first_page));",
	 "(vdp2_fields_plane(first_page) << VDP2_FIELDS_PLANE_PAIR_SHIFT) |\n\t    vdp2_fields_plane(second_page));",
	 ["vdp2_scrn_map_planes_set", "vdp2_scrn_map_units_set"]),
	("rotation parameter B's planes in A's registers", "vdp2_scrn_fields.c",
	 "regs.map = (scroll_screen == VDP2_SCRN_RBG0_PB) ? MPABRB : MPABRA;", "regs.map = MPABRA;",
	 ["vdp2_scrn_map_planes_set, rotation", "vdp2_scrn_map_units_set, rotation parameter B"]),
	("the map offsets of A and B swapped", "vdp2_scrn_fields.c",
	 "regs.offset_shift = (scroll_screen == VDP2_SCRN_RBG0_PB) ? VDP2_FIELDS_MPOFR_RB_SHIFT :",
	 "regs.offset_shift = (scroll_screen != VDP2_SCRN_RBG0_PB) ? VDP2_FIELDS_MPOFR_RB_SHIFT :",
	 ["vdp2_scrn_map_planes_set, rotation", "vdp2_scrn_map_units_set", "vdp2_scrn_bitmap_map_offset_set"]),
	("the units taken as pages", "vdp2_scrn_fields.c",
	 "vdp2_fields_page_number(vdp2_fields_map_unit_place(units[k]), page_shift)", "units[k]",
	 # Units are pages in 800H-byte pages: rotation parameter A's case can't tell.
	 ["vdp2_scrn_map_units_set, rotation parameter B"]),
	("the map unit twice its size", "vdp2/fields.h",
	 "#define VDP2_FIELDS_MAP_UNIT_SHIFT\t11", "#define VDP2_FIELDS_MAP_UNIT_SHIFT\t12",
	 ["vdp2_scrn_map_units_set", "vdp2/fields.h's sizes and fields of #614"]),
	("the control's bits past CNSM, SPR and SCC kept", "vdp2_scrn_fields.c",
	 "(uint16_t)(control & VDP2_FIELDS_PNC_CONTROL)", "(uint16_t)(control & 0xFF00)",
	 ["vdp2_scrn_pnc_set, NBG0", "vdp2_scrn_pnc_set, NBG2"]),
	("the supplement written with two-word names", "vdp2_scrn_fields.c",
	 "if ((control & VDP2_FIELDS_PNC_1WORD) != 0) {", "if (control != 0) {",
	 ["vdp2_scrn_pnc_set, NBG2"]),
	("supplement mode 1 taken as mode 0", "vdp2_scrn_fields.c",
	 "(control & VDP2_FIELDS_PNC_CNSM) != 0, (chctl", "false, (chctl",
	 ["vdp2_scrn_pnc_set, NBG1"]),
	("the palette bits at 256 colors too", "vdp2_scrn_fields.c",
	 "(chctl & VDP2_FIELDS_CHCTL_CHCN) == 0);", "true);",
	 ["vdp2_scrn_pnc_set, RBG0"]),
	("colors of 4 bytes taken as 2", "vdp2_scrn_fields.c",
	 "vdp2_fields_crmd_four_bytes(vdp2_regs_word_get(RAMCTL))", "false",
	 ["vdp2_scrn_pnc_set, NBG3"]),
	# Bits 1 and 0 are the ones Figure 4.10 (2) leaves unread: vdp2_scrn_pnd_set's check against the figure can't see
	# them, pnc_set's exact word does (#671).
	("mode 1's 1 by 1 supplement from bits 14 to 10", "vdp2/fields.h",
	 "#define VDP2_FIELDS_SCN_1X1_MODE1\t0x7000", "#define VDP2_FIELDS_SCN_1X1_MODE1\t0x7C00",
	 ["vdp2_scrn_pnc_set, NBG1"]),
	("the 2 by 2 supplement without the character's bits 1 and 0", "vdp2/fields.h",
	 "#define VDP2_FIELDS_SCN_2X2_LOW\t\t0x3", "#define VDP2_FIELDS_SCN_2X2_LOW\t\t0x0",
	 ["vdp2_scrn_pnc_set, NBG3", "vdp2_scrn_pnc_set, RBG0", "vdp2_scrn_pnd_set's supplement is Figure 4.10's"]),
	("the bit map's field taking the character size", "vdp2/fields.h",
	 "#define VDP2_FIELDS_CHCTL_BITMAP\t0x7E", "#define VDP2_FIELDS_CHCTL_BITMAP\t0x7F",
	 ["vdp2_scrn_bitmap_control_set, NBG1", "vdp2_scrn_bitmap_control_set, RBG0"]),
	("the bit map written over the whole register", "vdp2_scrn_fields.c",
	 "_chctl(regs.screen), bits, value);", "_chctl(regs.screen), 0xFFFF, value);",
	 ["vdp2_scrn_bitmap_control_set, NBG1", "vdp2_scrn_bitmap_control_set, RBG0"]),
	("NBG2 given bit maps", "vdp2_scrn_fields.c",
	 "assert(((scroll_screen & (VDP2_SCRN_NBG2 | VDP2_SCRN_NBG3)) == 0) &&",
	 "assert(((scroll_screen & VDP2_SCRN_NBG3) == 0) &&",
	 ["vdp2_scrn_bitmap_control_set asserts"]),
	("NBG2's and NBG3's color count read from bit 1 as is", "vdp2/fields.h",
	 "(((pair & VDP2_FIELDS_CHCTL_NBG23_CHCN) != 0) ? (1U << VDP2_FIELDS_CHCTL_CHCN_SHIFT) : 0)",
	 "(pair & VDP2_FIELDS_CHCTL_NBG23_CHCN)",
	 ["vdp2_fields_char_control_get reads back"]),
	("the use moved when it is kept", "vdp2_scrn_fields.c",
	 "if (policy == VDP2_SCRN_BANK_MOVE) {", "if (policy != VDP2_SCRN_BANK_MOVE) {",
	 ["vdp2_scrn_rotation_bank_set, kept", "vdp2_scrn_rotation_bank_set, moved"]),
	("the use left in the other banks when it moves", "vdp2_scrn_fields.c",
	 "ramctl = vdp2_fields_rdbs_set(ramctl, bank, VDP2_FIELDS_RDBS_UNUSED);", ";",
	 ["vdp2_scrn_rotation_bank_set, moved"]),
	# #615: the reduction step, the rotation parameter tables, RPTA, the coefficient table and the perspective table.
	("the reduction's one at 2^31", "vdp2/fields.h",
	 "((int64_t)1 << 32)	/* 1.0 over", "((int64_t)1 << 31)	/* 1.0 over",
	 ["vdp2_fields_reduction_step"]),
	("the reduction's step past 32 bits wrapped", "vdp2/fields.h",
	 "\treturn (step < INT32_MIN) ? INT32_MIN : (int32_t)step;", "\treturn (int32_t)step;",
	 ["vdp2_fields_reduction_step"]),
	("a table's longwords low byte first", "vdp2_scrn_fields.c",
	 "bytes[(k * _LONG_BYTES) + b]", "bytes[(k * _LONG_BYTES) + (_LONG_BYTES - 1 - b)]",
	 ["vdp2_scrn_rotation_table_read"]),
	("the pair's words swapped", "vdp2/fields.h",
	 "return ((high & VDP2_FIELDS_RPT_WORD_MASK) << VDP2_FIELDS_RPT_HIGH_SHIFT) | (low & VDP2_FIELDS_RPT_WORD_MASK);",
	 "return ((low & VDP2_FIELDS_RPT_WORD_MASK) << VDP2_FIELDS_RPT_HIGH_SHIFT) | (high & VDP2_FIELDS_RPT_WORD_MASK);",
	 ["vdp2_scrn_rotation_table_init"]),
	("the init writing KAst, dKAst and dKAx", "vdp2_scrn_fields.c",
	 "for (uint32_t k = 0; k < VDP2_FIELDS_RPT_KAST; k++) {", "for (uint32_t k = 0; k < VDP2_FIELDS_RPT_LONGS; k++) {",
	 ["vdp2_scrn_rotation_table_init"]),
	("the distance's fraction rounded", "vdp2_scrn_fields.c",
	 "vdp2_fields_rpt_pair((uint32_t)distance >> VDP2_FIELDS_RPT_HIGH_SHIFT, 0);",
	 "vdp2_fields_rpt_pair(((uint32_t)distance + 0x8000) >> VDP2_FIELDS_RPT_HIGH_SHIFT, 0);",
	 ["vdp2_scrn_rotation_table_init"]),
	("RPTA in bytes, not words", "vdp2_scrn_fields.c",
	 "vdp2_fields_word_address(vdp2_fields_vram_place((uint32_t)address));",
	 "vdp2_fields_vram_place((uint32_t)address);",
	 # #672: vdp2_scrn_rotation_rp_table_set takes the same rule.
	 ["vdp2_scrn_rotation_table_address_set", "vdp2_scrn_rotation_rp_table_set"]),
	("RPTAL's bit 0 written", "vdp2/fields.h",
	 "#define VDP2_FIELDS_RPTAL_MASK		0xFFFE", "#define VDP2_FIELDS_RPTAL_MASK		0xFFFF",
	 ["vdp2_scrn_rotation_table_address_set"]),
	# #672: vdp2_scrn_rotation_rp_table_set's RPTA from the byte address, as libyaul wrote it, at the registers' places.
	("rp_table_set's RPTA from the byte address", "vdp2_scrn_rotation.c",
	 "    vdp2_scrn_rotation_table_address_set(rotation_params->rp_table_base);\n",
	 "    vdp2_regs_bits_set(RPTAU, VDP2_FIELDS_RPTAU_MASK, (uint16_t)VDP2_VRAM_BANK(rotation_params->rp_table_base));\n"
	 "    vdp2_regs_bits_set(RPTAL, VDP2_FIELDS_RPTAL_MASK, (uint16_t)rotation_params->rp_table_base);\n",
	 ["vdp2_scrn_rotation_rp_table_set"]),
	("Mx less the center's y", "vdp2_scrn_fields.c",
	 "table[VDP2_FIELDS_RPT_MX] = (uint32_t)x - ((uint32_t)cx", "table[VDP2_FIELDS_RPT_MX] = (uint32_t)x - ((uint32_t)cy",
	 ["vdp2_scrn_rotation_matrix_set", "vdp2_scrn_rotation_matrix_center_set"]),
	("the matrix's columns for its rows", "vdp2_scrn_fields.c",
	 "table[VDP2_FIELDS_RPT_B] = (uint32_t)rows[0][1];", "table[VDP2_FIELDS_RPT_B] = (uint32_t)rows[1][0];",
	 ["vdp2_scrn_rotation_matrix_set", "vdp2_scrn_rotation_matrix_center_set"]),
	# #825: the table's center not the table's, and the kept center read from the table.
	("vdp2_scrn_rotation_matrix_set from a center not the table's", "vdp2_scrn_fields.c",
	 "vdp2_scrn_rotation_matrix_center_set(table, rows, x, y, table[VDP2_FIELDS_RPT_CX_CY]);",
	 "vdp2_scrn_rotation_matrix_center_set(table, rows, x, y, 0);",
	 ["vdp2_scrn_rotation_matrix_set"]),
	("the kept center read from the table", "vdp2_scrn_fields.c",
	 "const int32_t cx = (int16_t)(center >> VDP2_FIELDS_RPT_HIGH_SHIFT);",
	 "const int32_t cx = (int16_t)(table[VDP2_FIELDS_RPT_CX_CY] >> VDP2_FIELDS_RPT_HIGH_SHIFT);",
	 ["vdp2_scrn_rotation_matrix_center_set"]),
	("KTCTL's bits 7 to 5 written", "vdp2/fields.h",
	 "#define VDP2_FIELDS_KTCTL_FIELDS	0x001F", "#define VDP2_FIELDS_KTCTL_FIELDS	0x00FF",
	 # #729: vdp2_scrn_rotation_coeff_params_set clears a parameter's fields by the same mask, so 5A5AH's bit 6 (A) or
	 # 14 (B) goes with them in every step.
	 ["vdp2_scrn_rotation_coeff_set", "vdp2_scrn_rotation_coeff_params_set"]),
	("B's offset in A's bits", "vdp2_scrn_fields.c",
	 "const uint32_t ktaof_shift = b ? VDP2_FIELDS_KTAOF_RB_SHIFT : 0;", "const uint32_t ktaof_shift = 0;",
	 ["vdp2_scrn_rotation_coeff_set"]),
	("the coefficient's word size turned over", "vdp2_scrn_fields.c",
	 "(control & VDP2_FIELDS_KTCTL_KDBS) != 0);", "(control & VDP2_FIELDS_KTCTL_KDBS) == 0);",
	 ["vdp2_scrn_rotation_coeff_set"]),
	("the perspective rounded down", "vdp2/fields.h",
	 "((uint32_t)((VDP2_FIELDS_COEFF_PERSPECTIVE_ONE + n / 2) / n)", "((uint32_t)((VDP2_FIELDS_COEFF_PERSPECTIVE_ONE) / n)",
	 ["vdp2_fields_coeff_perspective: transparent", "vdp2_fields_coeff_perspective: within"]),
	("the perspective from n = 1", "vdp2/fields.h",
	 "#define VDP2_FIELDS_COEFF_PERSPECTIVE_FIRST	2", "#define VDP2_FIELDS_COEFF_PERSPECTIVE_FIRST	1",
	 ["vdp2_fields_coeff_perspective: transparent"]),
	("the line color one number off", "vdp2/fields.h",
	 "#define VDP2_FIELDS_COEFF_LINE_ROUND	6", "#define VDP2_FIELDS_COEFF_LINE_ROUND	7",
	 ["vdp2_fields_coeff_perspective: transparent"]),
	# #728: RPMD cleared of bit 0 alone, as before: from mode 3 (5A5BH), mode 0 reads 2 and mode 1 reads 3; mode 2 reads
	# 2, right by chance.
	("RPMD's bit 1 never cleared", "vdp2_scrn_rotation.c",
	 "rpmd &= (uint16_t)~VDP2_FIELDS_RPMD;", "rpmd &= 0xFFFE;",
	 ["vdp2_scrn_rotation_rp_mode_set: mode 0 after mode 3", "vdp2_scrn_rotation_rp_mode_set: mode 1 after mode 3"]),
	# #729: KTCTL &= 0xFFFF, as before, for each parameter: the first call's bits stay, so the table enabled from
	# 5A5AH passes (1BH over 1AH) and its mode changed and turned off fail.
	("KTCTL's A fields never cleared", "vdp2_scrn_rotation.c",
	 "ktctl &= (uint16_t)~VDP2_FIELDS_KTCTL_FIELDS;", "ktctl &= 0xFFFF;",
	 ["vdp2_scrn_rotation_coeff_params_set, parameter A: its mode",
	  "vdp2_scrn_rotation_coeff_params_set, parameter A: turned"]),
	("KTCTL's B fields never cleared", "vdp2_scrn_rotation.c",
	 "ktctl &= (uint16_t)~(VDP2_FIELDS_KTCTL_FIELDS << VDP2_FIELDS_KTCTL_RB_SHIFT);", "ktctl &= 0xFFFF;",
	 ["vdp2_scrn_rotation_coeff_params_set, parameter B: its mode",
	  "vdp2_scrn_rotation_coeff_params_set, parameter B: turned"]),
	# #731: the clear's bank unmasked, as before: numbers 4 to 7 write past the four words (BGON to BMPNB, 180020H to
	# 18002EH) and leave their bank's word.
	("the clear's bank unmasked", "vdp2_vram.c",
	 "shadow_regs.cyc[bank & CYCP_BANK_MASK] = CYCP_NO_ACCESS;", "shadow_regs.cyc[bank] = CYCP_NO_ACCESS;",
	 ["vdp2_vram_cycp_bank_clear"]),
	# #760: the setter took any number, as before: no assert on a mode past 2, which the manual doesn't give.
	("the colour RAM mode's assert left out", "vdp2_cram.c",
	 "assert((mode <= VDP2_CRAM_MODE_2) || !\"vdp2_cram_mode_set: a colour RAM mode the manual gives, 0 to 2\");",
	 "(void)0;",
	 ["vdp2_cram_mode_set: a mode past 2 asserts"]),
	# #760: the mode shifted in unmasked, as before: 4 sets bit 14, 8 CRKTE (bit 15), FFFFFFFFH both.
	("the colour RAM mode unmasked", "vdp2_cram.c",
	 "(uint16_t)((mode & VDP2_FIELDS_RAMCTL_CRMD) << VDP2_FIELDS_RAMCTL_CRMD_SHIFT);",
	 "(uint16_t)(mode << VDP2_FIELDS_RAMCTL_CRMD_SHIFT);",
	 ["vdp2_cram_mode_set: past its assert, a mode past 2 changes CRMD alone"]),
]


def run(args, folder, cmd):
	return subprocess.run(cmd, cwd=folder, capture_output=True, text=True)


def control(args, name, file, old, new, must_fail):
	problems = []
	root = tempfile.mkdtemp(prefix="vdp2-regs-control-")
	try:
		copy = os.path.join(root, "vdp")
		shutil.copytree(VDP_DIR, copy)
		path = os.path.join(copy, file)
		text = open(path, encoding="utf-8").read()
		if text.count(old) != 1:
			return [f"{file} has {text.count(old)} of the text it changes"]
		changed = text.replace(old, new)
		if changed == text:
			return ["the copy is the same as the source"]
		open(path, "w", encoding="utf-8", newline="\n").write(changed)
		build = os.path.join(root, "build")
		configure = [args.cmake, "-S", HERE, "-B", build, f"-DVDP_DIR={copy}"]
		if args.generator:
			configure += ["-G", args.generator]
		if args.cc:
			configure += [f"-DCMAKE_C_COMPILER={args.cc}"]
		for cmd in (configure, [args.cmake, "--build", build, "--config", "Release"]):
			r = run(args, root, cmd)
			if r.returncode:
				return [f"{' '.join(cmd[:2])} failed: {(r.stdout + r.stderr)[-1500:]}"]
		exe = None
		for candidate in ("vdp2_test.exe", "vdp2_test", os.path.join("Release", "vdp2_test.exe")):
			if os.path.exists(os.path.join(build, candidate)):
				exe = os.path.join(build, candidate)
		if exe is None:
			return ["no vdp2_test was built"]
		r = run(args, root, [exe])
		lines = r.stdout.splitlines()
		if r.returncode != 1:
			problems.append(f"vdp2_test ended with code {r.returncode}, not 1")
		ours = [l for l in lines if re.match(rf"^(ok  |FAIL) ({'|'.join(GROUPS)}): ", l)]
		if not ours:
			problems.append("vdp2_test ran none of the register-level checks")
		for line in ours:
			what = line.split(": ", 1)[1]
			failing = any(what.startswith(m) for m in must_fail)
			if failing and not line.startswith("FAIL"):
				problems.append(f"passes: {what}")
			if not failing and line.startswith("FAIL"):
				problems.append(f"fails, and isn't this rule's: {what}")
		others = [l for l in lines if l.startswith("FAIL") and l not in ours]
		if others:
			problems.append(f"{len(others)} other checks fail: {others[0]}")
		return problems
	finally:
		shutil.rmtree(root, ignore_errors=True)


def main():
	parser = argparse.ArgumentParser(description="vdp2_test's register-level checks against broken copies of Janus")
	parser.add_argument("--cmake", default="cmake")
	parser.add_argument("--generator")
	parser.add_argument("--cc")
	parser.add_argument("--only", action="append", metavar="TEXT",
		help="run only the controls whose name holds this text (more than once for several)")
	args = parser.parse_args()
	bad = 0
	ran = 0
	for name, file, old, new, must_fail in CONTROLS:
		if args.only and not any(text in name for text in args.only):
			continue
		ran += 1
		problems = control(args, name, file, old, new, must_fail)
		print(f"{'FAIL' if problems else 'ok  '} control {name}: " + ("; ".join(problems) or
			f"{len(must_fail)} kinds of check fail, as they must"))
		bad += bool(problems)
	if ran == 0:
		print("FAIL no control's name holds --only's text")
		return 1
	print("ok" if bad == 0 else f"FAIL {bad} controls")
	return 1 if bad else 0


if __name__ == "__main__":
	sys.exit(main())
