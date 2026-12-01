# Name:         chipcheck.py
# Description:  What the tests that read the chips through the emulator's --dump share (#119's layer2d, #109's
#               mic3d, and #85 and #86 after them): the scene.h reader, the PNG writer, the frame check's run, the
#               masked memory compare, the walk of a VDP1 command list in VDP1 VRAM and the text Janus's
#               dbgio leaves on the VDP2 (an assert's message, #120), #309's frame check at 8 bits a channel, and
#               #344's check that the VDP2 makes dbgio's reads and no other.
# Version:      0.5.1
# Created:      21-11-2026
# Modified:     01-12-2026
# Author:       Sebastian Toyos

import os
import re
import struct
import sys
import zlib

# VDP1 User's Manual (ST-013-R3), command table: field offsets inside a 0x20-byte table.
CMD = {"CTRL": 0x00, "LINK": 0x02, "PMOD": 0x04, "COLR": 0x06, "SRCA": 0x08, "SIZE": 0x0A,
	"XA": 0x0C, "YA": 0x0E, "XB": 0x10, "YB": 0x12, "XC": 0x14, "YC": 0x16, "XD": 0x18,
	"YD": 0x1A, "GRDA": 0x1C}
# VDP1 User's Manual (ST-013-R3), command table: one table is 0x20 bytes.
TABLE_SIZE = 0x20
# VDP1 User's Manual (ST-013-R3), CMDLINK: the address of the next table divided by 8.
LINK_UNIT = 8
# VDP1 User's Manual (ST-013-R3), CMDCTRL: END bit 15, JP bits 14-12 (bit 14 skips this table's drawing,
# bits 13-12 pick next, assign, call or return), Comm bits 3-0.
CTRL_END = 0x8000
CTRL_JP_SHIFT = 12
CTRL_JP_SKIP = 0x4
CTRL_JP_MODE = 0x3
JP_NEXT, JP_ASSIGN, JP_CALL, JP_RETURN = 0, 1, 2, 3
CTRL_COMM = 0x000F
# The VDP1 VRAM is 512 KB (VDP1 User's Manual): a walk longer than its tables is a loop.
VDP1_VRAM_SIZE = 0x80000

# The dump files both emulators write (--dump), one per memory.
SPACES = ("vdp1-vram", "vdp2-vram", "cram", "vdp2-regs")

_DEFINE = re.compile(r"^\s*#define\s+SCENE_(\w+)\s+(-?(?:0[xX][0-9A-Fa-f]+|\d+))\s*$")
_GUARD = re.compile(r"^\s*#define\s+SCENE_\w+\s*$")
_ANY_DEFINE = re.compile(r"^\s*#define\s+SCENE_")
_TABLE = re.compile(r"static\s+const\s+u?int(?:8|16|32)_t\s+scene_(\w+)\s*\[\s*\]\s*=\s*\{([^}]*)\}\s*;", re.S)
_NUM = re.compile(r"-?(?:0[xX][0-9A-Fa-f]+|\d+)")
_TABLE_NAME = re.compile(r"scene_(\w+)\s*\[")


def _strip_comments(text):
	text = re.sub(r"/\*.*?\*/", "", text, flags=re.S)
	return re.sub(r"//[^\n]*", "", text)


def read_scene(path):
	"""The SCENE_ defines and the scene_ tables of a scene.h, as integers: the form layer2d's scene.h
	describes, one "#define SCENE_<NAME> <integer>" a value and one "static const <type> scene_<name>[] =
	{ ... };" a table. A line that looks like either and can't be read stops the test."""
	with open(path, "r", encoding="utf-8") as f:
		text = _strip_comments(f.read())
	scene = {}
	for no, line in enumerate(text.splitlines(), 1):
		if not _ANY_DEFINE.match(line):
			continue
		m = _DEFINE.match(line)
		if m:
			scene[m.group(1)] = int(m.group(2), 0)
		elif _GUARD.match(line):
			continue  # the include guard: a name and no value, not a scene value
		else:
			raise ValueError("%s line %d: cannot parse define: %s" % (path, no, line.strip()))
	for m in _TABLE.finditer(text):
		scene[m.group(1)] = [int(t, 0) for t in _NUM.findall(m.group(2))]
	for no, line in enumerate(text.splitlines(), 1):
		if "static" in line and "scene_" in line and "[" in line:
			m = _TABLE_NAME.search(line)
			if not m or m.group(1) not in scene:
				raise ValueError("%s line %d: cannot parse table: %s" % (path, no, line.strip()))
	return scene


def _chunk(tag, data):
	return struct.pack(">I", len(data)) + tag + data + struct.pack(">I", zlib.crc32(tag + data) & 0xFFFFFFFF)


# #309: a 5-bit channel reaches the output with three 0 bits under it (ST-058-R2 3.4, p. 43).
WIDEN_5 = 3


def rows_five(rows):
	"""#309: 8-bit rows as the 5-bit ones write_png and framecheck.py take."""
	return [[None if p is None else tuple(v >> WIDEN_5 for v in p) for p in row] for row in rows]


def check_frame_8bits(out_dir, rows):
	"""#309: the run's frame.png against 8-bit rows (None undecided), every channel whole, beside framecheck.py's 5
	bits: colour RAM mode 2's colours have 8 bits (Figure 3.9). (failed, FAIL lines)."""
	import framecheck
	png = os.path.join(str(out_dir), "frame.png")
	if not os.path.exists(png):
		line = "FAIL frame at 8 bits a channel: no frame.png"
		print(line)
		return True, [line]
	w, h, rgba = framecheck.read_rgba(png)
	differ, first = 0, None
	for y in range(min(h, len(rows))):
		for x in range(min(w, len(rows[y]))):
			want = rows[y][x]
			if want is None:
				continue
			i = (y * w + x) * 4
			got = (rgba[i], rgba[i + 1], rgba[i + 2])
			if got != tuple(want):
				differ += 1
				if first is None:
					first = (x, y, got, tuple(want))
	if differ:
		line = "FAIL frame at 8 bits a channel: %d dots differ, the first (%d, %d) %s, expected %s" % ((differ,) + first)
		print(line)
		return True, [line]
	print("ok   frame at 8 bits a channel")
	return False, []


def write_png(path, rows):
	"""8-bit RGB (bit depth 8, colour type 2), filter 0 on every row: a 5-bit channel becomes value << 3;
	framecheck.py compares in 5 bits (value >> 3), so the three low bits never decide anything. A pixel None is
	one the rules leave undecided: the PNG is then RGBA (colour type 6) with those pixels at alpha 0, which
	framecheck.py skips (#120)."""
	rgba = any(p is None for row in rows for p in row)
	raw = bytearray()
	for row in rows:
		raw.append(0)  # filter 0: the row is the pixels themselves, no per-row prediction
		for p in row:
			if rgba:
				raw += bytes((0, 0, 0, 0)) if p is None else bytes((p[0] << 3, p[1] << 3, p[2] << 3, 255))
			else:
				raw += bytes((p[0] << 3, p[1] << 3, p[2] << 3))
	header = struct.pack(">IIBBBBB", len(rows[0]), len(rows), 8, 6 if rgba else 2, 0, 0, 0)
	png = (b"\x89PNG\r\n\x1a\n" + _chunk(b"IHDR", header)
		+ _chunk(b"IDAT", zlib.compress(bytes(raw))) + _chunk(b"IEND", b""))
	with open(path, "wb") as f:
		f.write(png)


def add_emulator_args(parser):
	"""The options that choose the emulator and the BIOS (framecheck.py's, over emulator.ini)."""
	import framecheck
	framecheck.add_emulator_args(parser)


def run_frame(who, args, cue, out_dir, input_path=None, extra_args=None):
	"""Runs the disc on the emulator args and emulator.ini choose (#154) and checks its frame against
	out_dir/expected.json (framecheck.py), with --dump out_dir/dump and, when given, the input steps input_path
	(#86's pad presses) and the emulator's extra_args (the native's --smem, #38): the lines go out as they are and
	the FAIL lines come back for a control run."""
	import framecheck
	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		sys.stderr.write("%s: %s\n" % (who, e))
		sys.exit(2)
	print("emulator: %s" % run)
	code, fail_lines, stderr = framecheck.check_disc(run, cue, str(out_dir / "expected.json"),
		str(out_dir / "frame.png"), None, input_path and str(input_path), str(out_dir / "dump"), extra_args)
	if code == 2:
		sys.stderr.write(stderr)
		sys.exit(2)
	# A run that failed says so in a FAIL line, so a caller that reads only the lines (table_limit.py did) fails too
	# (#405). The frame and the dump of an earlier run are gone before it (framecheck.run_emulator).
	if code != 0 and not fail_lines:
		fail_lines = ["FAIL the emulator ended with %d: %s" % (code, stderr.strip()[-500:])]
		print(fail_lines[0])
	return code, fail_lines, stderr


def read_dump(who, out_dir, stderr):
	"""The four memories the emulator's --dump wrote, by space name; a missing one stops the test."""
	dump = {}
	for space in SPACES:
		path = out_dir / "dump" / (space + ".bin")
		if not path.is_file():
			sys.stderr.write(stderr)
			sys.stderr.write("%s: %s is missing\n" % (who, path))
			sys.exit(2)
		dump[space] = path.read_bytes()
	return dump


def compare_memory(dump, checks):
	"""Each check is {name, space, offset, expected, mask}: the bytes at offset in that space, under the
	mask, word by word. Returns (failed, FAIL lines); prints an ok or FAIL line for each check."""
	failed, fail_lines = False, []
	for chk in checks:
		exp, mask = chk["expected"], chk["mask"]
		off = chk["offset"]
		got = dump[chk["space"]][off:off + len(exp)].ljust(len(exp), b"\x00")
		if len(exp) == 2:
			wm = int.from_bytes(mask, "big")
			g, e = int.from_bytes(got, "big") & wm, int.from_bytes(exp, "big") & wm
			if g == e:
				print("ok   %s" % chk["name"])
				continue
			line = "FAIL %s: got 0x%04X, expected 0x%04X" % (chk["name"], g, e)
		else:
			diffs = []
			for i in range(0, len(exp), 2):
				wm = int.from_bytes(mask[i:i + 2], "big")
				wg = int.from_bytes(got[i:i + 2], "big") & wm
				we = int.from_bytes(exp[i:i + 2], "big") & wm
				if wg != we:
					diffs.append((off + i, wg, we))
			if not diffs:
				print("ok   %s" % chk["name"])
				continue
			line = ("FAIL %s: %d of %d words differ; first at offset 0x%05X: got 0x%04X, expected 0x%04X"
				% (chk["name"], len(diffs), len(exp) // 2, diffs[0][0], diffs[0][1], diffs[0][2]))
		print(line)
		fail_lines.append(line)
		failed = True
	return failed, fail_lines


def table_word(vram, index, field):
	"""A command table's field, an unsigned 16-bit word."""
	off = index * TABLE_SIZE + CMD[field]
	return int.from_bytes(vram[off:off + 2], "big")


def table_sword(vram, index, field):
	"""A command table's field as a 16-bit two's complement number (the vertex coordinates)."""
	w = table_word(vram, index, field)
	return w - 0x10000 if w & 0x8000 else w


def walk_list(vram, start=0):
	"""Follows the command list the VDP1 reads from table `start`, by each CMDCTRL's END and JP bits and
	CMDLINK, as the VDP1 User's Manual (ST-013-R3) describes the jumps: next, assign, call (one return
	address, no nesting) and return; the skip forms (JP bit 14) jump the same way and draw nothing.
	Returns ([(table index, drawn), ...] in the order the VDP1 reads them, the end table included, None)
	or (that list so far, the reason it stopped when the list is broken)."""
	order = []
	index, ret = start, None
	for _ in range(VDP1_VRAM_SIZE // TABLE_SIZE):
		if (index + 1) * TABLE_SIZE > len(vram):
			return order, "table %d is past VDP1 VRAM" % index
		ctrl = table_word(vram, index, "CTRL")
		if ctrl & CTRL_END:
			order.append((index, False))
			return order, None
		jp = (ctrl >> CTRL_JP_SHIFT) & (CTRL_JP_SKIP | CTRL_JP_MODE)
		order.append((index, not jp & CTRL_JP_SKIP))
		mode = jp & CTRL_JP_MODE
		link = table_word(vram, index, "LINK") * LINK_UNIT // TABLE_SIZE
		if mode == JP_NEXT:
			index += 1
		elif mode == JP_ASSIGN:
			index = link
		elif mode == JP_CALL:
			if ret is not None:
				return order, "table %d calls inside a call" % index
			ret, index = index + 1, link
		else:
			if ret is None:
				return order, "table %d returns outside a call" % index
			index, ret = ret, None
	return order, "the list does not end within VDP1 VRAM's tables: a loop"


# Janus's dbgio on the VDP2 (kernel/dbgio/devices/vdp2.c:40-50, 260-264): NBG3, one-word pattern names in a
# page at VDP2 VRAM 0x7E000 kept to 64x32 cells, the font's characters from 0x7C000, one 32-byte character a
# code. A one-word pattern name holds the character number's low 12 bits (VDP2_SCRN_PND_CONFIG_1), so a
# cell's 12 bits less those of 0x7C000 / 32 are the character's code. _assert (libc/exit/assert.c) writes
# its message there before it stops the program.
DBGIO_PAGE = 0x7E000
DBGIO_COLUMNS = 64
DBGIO_ROWS = 32
DBGIO_CHAR_MASK = 0x0FFF
DBGIO_CHAR_BASE = (0x7C000 // 32) & DBGIO_CHAR_MASK


def dbgio_text(vdp2_vram):
	"""The lines dbgio's page holds, trailing blanks dropped; a cell outside printable ASCII reads as a
	space."""
	lines = []
	for row in range(DBGIO_ROWS):
		chars = []
		for col in range(DBGIO_COLUMNS):
			off = DBGIO_PAGE + 2 * (row * DBGIO_COLUMNS + col)
			code = (int.from_bytes(vdp2_vram[off:off + 2], "big") & DBGIO_CHAR_MASK) - DBGIO_CHAR_BASE
			chars.append(chr(code) if 0x20 <= code < 0x7F else " ")
		lines.append("".join(chars).rstrip())
	return lines


# VDP2 User's Manual (ST-058-R2): the cycle pattern registers, CYCA0L at 180010H and on, two words a bank (p. 39),
# and BGON (pp. 48-49), where N0ON to N3ON are bits 0-3, R0ON bit 4 and R1ON bit 5.
VDP2_CYC = 0x10
VDP2_CYC_BANK_BYTES = 4
VDP2_BGON = 0x20
BGON_SCREENS = 0x003F
BGON_N3ON = 0x0008
# dbgio's default parameters (kernel/dbgio/devices/vdp2.c): NBG3 in 16 colours, with its characters (256 of 32
# bytes) and its page of 64x64 one-word pattern names (Table 4.4, p. 64) in VRAM-B1.
DBGIO_NBG = 3
DBGIO_BANK = 3
DBGIO_CHARS_SIZE = 0x2000
DBGIO_PAGE_SIZE = 0x2000
# The start of check_dbgio_reads' line, which dbgio_reads_failed looks for.
DBGIO_READS = "dbgio's VDP2 reads"


def check_dbgio_reads(regs):
	"""#344: with dbgio alone on the screen, as an assert leaves it, the VDP2 displays NBG3 only and its cycle
	patterns hold that screen's reads and no other: plane_banks.py's rules on that one screen. A read the program's
	planes left is a fault, so NBG3's pattern names come from VRAM-B1 and no other bank (ST-058-R2 p. 33 allows one
	of A1 and B1). The VDP2 ignores the reads of a screen that is off (p. 49's note), so the ones that reach the
	display are NBG3's; the others are a fault here too, as they are in plane_banks.py. Prints an ok or FAIL line
	and returns the FAIL lines."""
	layer2d = os.path.join(os.path.dirname(os.path.abspath(__file__)), "layer2d")
	if layer2d not in sys.path:
		sys.path.append(layer2d)
	import plane_banks
	nbg = [plane_banks.OFF] * plane_banks.SCREENS
	nbg[DBGIO_NBG] = plane_banks.screen(colours=16, pn_size=DBGIO_PAGE_SIZE, cg_size=DBGIO_CHARS_SIZE,
		pn_bank=DBGIO_BANK, cg_bank=DBGIO_BANK)
	words = []
	for b in range(plane_banks.BANKS):
		off = VDP2_CYC + VDP2_CYC_BANK_BYTES * b
		words.append(int.from_bytes(regs[off:off + VDP2_CYC_BANK_BYTES], "big"))
	faults = plane_banks.check(plane_banks.screens(nbg), {"slots": plane_banks.slots_of(words),
		"bank": {("pn", DBGIO_NBG): DBGIO_BANK, ("cg", DBGIO_NBG): DBGIO_BANK}})
	shown = int.from_bytes(regs[VDP2_BGON:VDP2_BGON + 2], "big") & BGON_SCREENS
	if shown != BGON_N3ON:
		faults.append("BGON displays 0x%02X, expected NBG3 only, 0x%02X" % (shown, BGON_N3ON))
	name = "%s (cycle patterns %s)" % (DBGIO_READS, " ".join("%08X" % w for w in words))
	if not faults:
		print("ok   %s" % name)
		return []
	line = "FAIL %s: %s" % (name, "; ".join(faults))
	print(line)
	return [line]


def dbgio_reads_failed(lines):
	"""Whether check_dbgio_reads' FAIL line is in lines. An assert's control expects FAIL lines, and this one is
	never one of them (#344), so the control's verdict asks for it apart."""
	if not any(DBGIO_READS in line for line in lines):
		return False
	print("control: the VDP2 makes reads that are not dbgio's on the assert's screen")
	return True
