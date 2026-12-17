#!/usr/bin/env python3
"""
Name:         dbgio_erase.py
Description:  Runs the dbgio erase in line disc on the native emulator and checks the cells each case's row
              must keep after its erase, worked out here from LINE_TEXT, the case's column and ps in
              cases.h. The VDP2 must make dbgio's reads and no other (#344), in the control too.
Version:      0.1.1
Created:      01-12-2026
Modified:     16-12-2026 (0.1.1: frames counted from power on with the console drive's boot, #832),
              01-12-2026
Author:       Sebastian Toyos

Why it is built this way: dbgio prints to the VDP2's NBG3 page (64x32 cells at 0x7E000, font at 0x7C000);
each cell's pattern name holds the character's low 12 bits, and subtracting the font's base gives the
glyph. Erase in line (ECMA-48, 5th edition, 8.3.41, EL) erases, with the cursor in column c:
ps 0 (and none): c to the end of the line, both included; ps 1: the start of the line to c, both included;
ps 2: the whole line. An erased cell holds the font's glyph 0. The control disc writes CONTROL_CHAR in
CONTROL_COLUMN of CONTROL_NAME's row after its erase, a cell the erase must leave empty, so it must fail
on that cell. The expectations are always cases.h's own text, also with --control.

    py sdk/tests/dbgio_erase/dbgio_erase.py <build>/tests/dbgio_erase [--control] [--expect-fail TEXT] [--emulator ...]
"""

import argparse
import pathlib
import re
import sys

# framecheck and chipcheck live in sdk/tests, the parent of this script's folder.
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent.parent))

import chipcheck
import framecheck
from chipcheck import DBGIO_PAGE, DBGIO_COLUMNS, DBGIO_CHAR_MASK, DBGIO_CHAR_BASE

# 512 KB, the size of vdp2-vram.bin in the dump.
VDP2_VRAM_SIZE = 0x80000

# Janus discs reach main() around frame 855 with the US BIOS; 1380 leaves room for the flush.
FRAMES = 1380


def _string_define(text, name):
	"""The text of `#define <name> "..."`: cases.h's strings are plain, with no escapes."""
	m = re.search(r'^#define\s+' + name + r'\s+"([^"]*)"\s*$', text, re.MULTILINE)
	if not m:
		raise ValueError("cases.h: %s not found" % name)
	return m.group(1)


def parse_cases_h(path):
	"""Read cases.h: return a dict with CASE_ROW_FIRST, CASE_PS_NONE, LINE_TEXT, DONE_TEXT,
	CONTROL_NAME, CONTROL_COLUMN, and cases (list of (name, column, ps))."""
	text = pathlib.Path(path).read_text(encoding="utf-8")

	m = re.search(r"^#define\s+CASE_ROW_FIRST\s+(\d+)", text, re.MULTILINE)
	if not m:
		raise ValueError("cases.h: CASE_ROW_FIRST not found")
	case_row_first = int(m.group(1))

	m = re.search(r"^#define\s+CASE_PS_NONE\s+\((-?\d+)\)", text, re.MULTILINE)
	if not m:
		raise ValueError("cases.h: CASE_PS_NONE not found")
	case_ps_none = int(m.group(1))

	line_text = _string_define(text, "LINE_TEXT")
	done_text = _string_define(text, "DONE_TEXT")

	m = re.search(r"^#define\s+CONTROL_NAME\s+(\S+)", text, re.MULTILINE)
	if not m:
		raise ValueError("cases.h: CONTROL_NAME not found")
	control_name = m.group(1)

	m = re.search(r"^#define\s+CONTROL_COLUMN\s+(\d+)", text, re.MULTILINE)
	if not m:
		raise ValueError("cases.h: CONTROL_COLUMN not found")
	control_column = int(m.group(1))

	# Extract the #define CASES(X) block
	block_match = re.search(r"#define\s+CASES\(X\)\s*(\\?\n)(.*?)(?=\n\n|\n#define|\n#endif|\Z)", text, re.DOTALL)
	if not block_match:
		raise ValueError("cases.h: #define CASES(X) block not found")
	block = block_match.group(2)

	# Each case line starts with whitespace and "X("
	cases = []
	for line in block.split("\n"):
		stripped = line.lstrip()
		if not stripped.startswith("X("):
			continue
		# Strip trailing backslash (continuation marker)
		if stripped.endswith("\\"):
			stripped = stripped[:-1].rstrip()
		# Strip trailing ")"
		if stripped.endswith(")"):
			stripped = stripped[:-1].rstrip()

		# X(name, column, ps)
		comma1 = stripped.index(",")
		name = stripped[2:comma1].strip()
		rest = stripped[comma1 + 1:]
		comma2 = rest.index(",")
		column_str = rest[:comma2].strip()
		ps_str = rest[comma2 + 1:].strip()

		try:
			column = int(column_str)
		except ValueError:
			raise ValueError("cases.h: invalid column %r in case %s" % (column_str, name))

		if ps_str == "CASE_PS_NONE":
			ps = case_ps_none
		else:
			try:
				ps = int(ps_str)
			except ValueError:
				raise ValueError("cases.h: invalid ps %r in case %s" % (ps_str, name))

		cases.append((name, column, ps))

	return {
		"CASE_ROW_FIRST": case_row_first,
		"CASE_PS_NONE": case_ps_none,
		"LINE_TEXT": line_text,
		"DONE_TEXT": done_text,
		"CONTROL_NAME": control_name,
		"CONTROL_COLUMN": control_column,
		"cases": cases,
	}


def expected_cells(line_text, column, ps):
	"""Work out the expected glyphs for the case's row:
	ord(char) where the cell is kept, 0 where erased."""
	n = len(line_text)
	cells = [ord(ch) for ch in line_text]

	if ps == 0 or ps == -1:
		# Erase c to the end of the line, both included
		for c in range(column, n):
			cells[c] = 0
	elif ps == 1:
		# Erase the start of the line to c, both included
		for c in range(0, column + 1):
			cells[c] = 0
	elif ps == 2:
		# Erase the whole line
		for c in range(n):
			cells[c] = 0
	else:
		raise ValueError("expected_cells: unknown ps %d" % ps)

	return cells


def main(argv=None):
	parser = argparse.ArgumentParser(description="The dbgio erase in line test (#383).")
	parser.add_argument("build", nargs="?", default=None, help="the folder with the discs")
	parser.add_argument("--cases-h", default=None, help="cases.h path (default: beside the script)")
	parser.add_argument("--control", action="store_true", help="run the control disc")
	parser.add_argument("--expect-fail", action="append", default=[], metavar="TEXT",
		help="the run must fail and each TEXT must be in some FAIL line")
	parser.add_argument("--out", default=None, help="output directory (default: <build>/dbgio_erase_out)")
	parser.add_argument("--list", action="store_true", help="list the cases and exit")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args(argv)

	here = pathlib.Path(__file__).resolve().parent
	cases_path = pathlib.Path(args.cases_h) if args.cases_h else here / "cases.h"

	data = parse_cases_h(str(cases_path))
	case_row_first = data["CASE_ROW_FIRST"]
	line_text = data["LINE_TEXT"]
	done_text = data["DONE_TEXT"]
	control_name = data["CONTROL_NAME"]
	control_column = data["CONTROL_COLUMN"]
	cases = data["cases"]

	if args.list:
		for name, column, ps in cases:
			cells = expected_cells(line_text, column, ps)
			glyphs_hex = " ".join("%02X" % g for g in cells)
			print("%s col %d ps %d -> %s" % (name, column, ps, glyphs_hex))
		return 0

	if args.build is None:
		parser.error("build is required unless --list")

	build = pathlib.Path(args.build)
	out_dir = pathlib.Path(args.out) if args.out else build / "dbgio_erase_out"
	out_dir.mkdir(parents=True, exist_ok=True)

	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(str(e), file=sys.stderr)
		return 2

	if args.control:
		cue = build / "dbgio_erase_control.cue"
		png = out_dir / "dbgio_erase_control.png"
		dump = out_dir / "dump_control"
	else:
		cue = build / "dbgio_erase.cue"
		png = out_dir / "dbgio_erase.png"
		dump = out_dir / "dump"

	code, stdout_lines, stderr = framecheck.run_emulator(run, str(cue), FRAMES, str(png), dump_dir=str(dump))
	if code != 0:
		print(stderr, file=sys.stderr)
		return 2

	# Read the dump
	vram_path = dump / "vdp2-vram.bin"
	if not vram_path.exists():
		print("dbgio_erase: FAIL: %s not found" % vram_path)
		return 1
	vram = vram_path.read_bytes()
	if len(vram) != VDP2_VRAM_SIZE:
		print("dbgio_erase: FAIL: vdp2-vram.bin is %d bytes, expected %d" % (len(vram), VDP2_VRAM_SIZE))
		return 1

	failed = 0
	# The cases and the done row.
	total = len(cases) + 1
	fail_lines = []

	# Check the done row: if it doesn't start with DONE_TEXT, the program stopped before its end.
	done_row = case_row_first + len(cases)
	done_failed = False
	for c in range(len(done_text)):
		off = DBGIO_PAGE + 2 * (done_row * DBGIO_COLUMNS + c)
		word = int.from_bytes(vram[off:off + 2], "big")
		got = (word & DBGIO_CHAR_MASK) - DBGIO_CHAR_BASE
		want = ord(done_text[c])
		if got != want:
			done_failed = True
			break

	if done_failed:
		joined = " | ".join(line.strip() for line in chipcheck.dbgio_text(vram) if line.strip())
		line = "FAIL the program stopped before its end: %s" % joined
		print(line)
		fail_lines.append(line)
		failed += 1

	# Check each case's row
	for i, (name, column, ps) in enumerate(cases):
		row = case_row_first + i
		expected = expected_cells(line_text, column, ps)

		case_failed = False
		for c, want in enumerate(expected):
			off = DBGIO_PAGE + 2 * (row * DBGIO_COLUMNS + c)
			word = int.from_bytes(vram[off:off + 2], "big")
			got = (word & DBGIO_CHAR_MASK) - DBGIO_CHAR_BASE
			if got != want:
				line = "FAIL %s: column %d: glyph 0x%02X, expected 0x%02X" % (name, c, got, want)
				print(line)
				fail_lines.append(line)
				case_failed = True

		# The cell right after the text must hold glyph 0 (empty cell).
		col_end = len(line_text)
		off_end = DBGIO_PAGE + 2 * (row * DBGIO_COLUMNS + col_end)
		word_end = int.from_bytes(vram[off_end:off_end + 2], "big")
		got_end = (word_end & DBGIO_CHAR_MASK) - DBGIO_CHAR_BASE
		if got_end != 0:
			line = "FAIL %s: column %d: glyph 0x%02X, expected 0x00" % (name, col_end, got_end)
			print(line)
			fail_lines.append(line)
			case_failed = True

		if case_failed:
			failed += 1
		else:
			print("ok   %s" % name)

	# #344: dbgio is the only screen here, with no planes before it, so this is the check's own control: it
	# passes with the assert's reset or without it. No text case is meant to change it, so a control that
	# fails it is no control.
	regs_path = dump / "vdp2-regs.bin"
	if not regs_path.exists():
		print("dbgio_erase: FAIL: %s not found" % regs_path)
		return 1
	if chipcheck.check_dbgio_reads(regs_path.read_bytes()):
		print("dbgio_erase: the VDP2 makes reads that are not dbgio's")
		return 1

	if args.expect_fail:
		if failed == 0:
			print("dbgio_erase: CONTROL: no failures, expected failures")
			return 1
		missing = [t for t in args.expect_fail if not any(t in line for line in fail_lines)]
		if missing:
			print("dbgio_erase: CONTROL: no FAIL line names %s" % ", ".join(missing))
			return 1
		print("dbgio_erase: failed as expected")
		return 0

	if failed:
		print("dbgio_erase: %d of %d failed" % (failed, total))
		return 1
	print("dbgio_erase: passed")
	return 0


if __name__ == "__main__":
	sys.exit(main())
