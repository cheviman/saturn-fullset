# Name:         rotation_rules.py
# Description:  The rotation planes test's rules (#124). Reads a scene from scenes.h and works out, from the VDP2
#               manual's rules and rotation_plane.h's placement alone, the registers, VRAM (tiles, pattern names, the
#               rotation parameter tables and the coefficient tables), colour RAM and the frame a program setting that
#               scene's rotation planes must leave. The rotation is worked out in floating point from the manual's
#               formula (section 6.1, pp. 144-147); the table's words from it. It never looks at an emulator's output.
# Version:      0.1.1
# Created:      24-11-2026
# Modified:     29-11-2026
# Author:       Sebastian Toyos

import math
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
from chipcheck import read_scene

# VDP2 User's Manual (ST-058-R2), register map: byte offsets in the 0x200-byte register area.
REG = {
	"RAMCTL": 0x0E, "BGON": 0x20, "CHCTLA": 0x28, "CHCTLB": 0x2A, "PNCN0": 0x30, "PNCR": 0x38, "PLSZ": 0x3A,
	"MPOFR": 0x3E, "MPABRA": 0x50, "MPABRB": 0x60, "RPMD": 0xB0, "RPRCTL": 0xB2, "KTCTL": 0xB4, "KTAOF": 0xB6,
	"OVPNRA": 0xB8, "OVPNRB": 0xBA, "RPTAU": 0xBC, "RPTAL": 0xBE, "WCTLD": 0xD6, "CRAOFA": 0xE4, "CRAOFB": 0xE6,
	"PRINA": 0xF8, "PRIR": 0xFC,
}
# Four banks of 20000H (Figure 3.1, p. 27).
BANK = 0x20000
# rotation_plane.h's ROTATION_LAYER_CONFIG_DEFAULT: RBG0's pattern names in A0, characters in A1, the tables in B0;
# the top 4000H of B1 reserved. With RBG1 on, B0 holds its characters and B1 its pattern names (BGON, p. 49).
RBG0_PN_BANK, RBG0_CG_BANK, TABLE_BANK = 0, 1, 2
RBG1_CG_BANK, RBG1_PN_BANK = 2, 3
# rotation_plane.h: the tables' area and alignment, the coefficient tables' room and alignment.
TABLES_BYTES, COEF_BYTES = 0x100, 0x1000
TABLE_B = 0x80
# A page is 64 x 64 cells, or 32 x 32 16x16 tiles (Figure 4.8, p. 65); a cell 8 x 8 dots; a character number counts
# in 20H bytes (Table 4.2, p. 53).
PAGE_CELLS, PAGE_TILES_BIG, CHAR_UNIT = 64, 32, 0x20
# The display area of a rotation screen in cell format with planes of one page: 2048 x 2048 (Table 4.13, p. 114);
# ROTATION_OVER_CLEAR_512's, 512 x 512 (p. 115). The 512 x 256 bit map (R0BMSZ 0, p. 61).
AREA, AREA_512 = 2048, 512
# The colour RAM address offset counts in 256 entries (p. 217).
CRAM_BLOCK = 256
# #309. Colour RAM entries' bytes by mode (RAMCTL CRMD, p. 45; Figure 3.10, p. 44) and what the check compares of
# each: RGB555's 15 bits, mode 2's 24 colour bits (Figure 3.9; its ignored bits 30-24 are a shading our copy lost).
CRAM_ENTRY_BYTES = {0: 2, 1: 2, 2: 4}
CRAM_ENTRY_MASK = {0: 0x7FFF, 1: 0x7FFF, 2: 0x00FFFFFF}
CRAM_MODE_RGB888 = 2
# A 5-bit channel reaches the output with three 0 bits under it (3.4, p. 43); the frame is worked out at 8 bits.
WIDEN_5 = 3
CHANNEL_MAX = 0xFF
# #309: tile sets 3 and 4 are tile sets 0's and 1's tiles with 32-bit palettes (make_scenes.py).
TILES_OF_SET = {0: 0, 1: 1, 2: 0, 3: 0, 4: 1}
# Rotation parameter modes and screen-over processes (RPMD, p. 162; PLSZ RxOVR, p. 81).
MODE_A, MODE_B, MODE_COEF, MODE_WINDOW = 0, 1, 2, 3
OVER_REPEAT, OVER_PATTERN, OVER_CLEAR, OVER_CLEAR_512 = 0, 1, 2, 3
# scroll_plane.h's plane_cell_t.
FLAG_SPECIAL = 0x0C
# The parameter table (Figure 6.3, p. 156): each 32-bit field's offset, its mask (Figure 6.2, pp. 153-155) and
# the bits of its last step, as 16.16; the view point and centre are 16-bit whole dots.
FIELDS = [("Xst", 0x00, 0x1FFFFFC0), ("Yst", 0x04, 0x1FFFFFC0), ("Zst", 0x08, 0x1FFFFFC0),
	("dXst", 0x0C, 0x0007FFC0), ("dYst", 0x10, 0x0007FFC0), ("dX", 0x14, 0x0007FFC0), ("dY", 0x18, 0x0007FFC0),
	("A", 0x1C, 0x000FFFC0), ("B", 0x20, 0x000FFFC0), ("C", 0x24, 0x000FFFC0), ("D", 0x28, 0x000FFFC0),
	("E", 0x2C, 0x000FFFC0), ("F", 0x30, 0x000FFFC0), ("Mx", 0x44, 0x3FFFFFC0), ("My", 0x48, 0x3FFFFFC0),
	("kx", 0x4C, 0x00FFFFFF), ("ky", 0x50, 0x00FFFFFF), ("KAst", 0x54, 0xFFFFFFC0), ("dKAst", 0x58, 0x03FFFFC0),
	("dKAx", 0x5C, 0x03FFFFC0)]
POINTS = [("Px", 0x34), ("Py", 0x36), ("Pz", 0x38), ("Cx", 0x3C), ("Cy", 0x3E), ("Cz", 0x40)]
POINT_MASK = 0x3FFF
# A 2-word coefficient (Figure 6.7, p. 165): MSB, line colour bits 30-24, sign and 7 integer bits and 16 fraction.
COEF_MSB, COEF_K_MASK = 0x80000000, 0x00FFFFFF
ONE = 0x10000
TURN = 65536
# gamemath's sine table: 1024 steps a turn (fix16_trig.c), the angle_t's top 10 bits.
SINE_STEPS = 1024
# The tile sets (make_scenes.py): tile t of sets 0 and 2 is all code t, of set 1 all code 16 + 9 t.
DOT_BITS = {0: 4, 1: 8, 2: 4, 3: 4, 4: 8}
# The rows around a table change between lines that are left undecided: where in the line the chip reads the
# table, and which line the SCU's timer 0 counts first, are not in the manuals (rotation_plane.h, #131).
CHANGE_ROWS = 2
# RPRCTL RAXSTRE (p. 157); KTCTL RAKLCE (p. 168).
RPRCTL_XSTRE, KTCTL_KLCE = 0x1, 0x10
# The line colour screen's colour RAM address: bits 10-7 from its table, 6-0 from a 2-word coefficient (Figure 6.7,
# p. 165; Figure 7.3, p. 173). //? p. 164 is missing from our copy: the split is Mednafen's (docs/decisions.md).
LC_HIGH_MASK, LC_LOW_MASK = 0x780, 0x7F


def parse_scenes(path):
	return read_scene(path)


def _signed(value, mask):
	"""A field's bits as a two's complement number, its sign the mask's top bit."""
	v = value & mask
	top = 1 << (mask.bit_length() - 1)
	return v - (top << 1) if v & top else v


def _field(value, mask):
	"""A real number as a field: cut down to the field's last bit, two's complement (Figure 6.2)."""
	return int(math.floor(value * ONE)) & mask


def _sincos(a):
	step = (a & 0xFFFF) * SINE_STEPS // TURN
	r = 2 * math.pi * step / SINE_STEPS
	return math.sin(r), math.cos(r)


def matrix(ax, ay, az):
	"""Rows A B C and D E F of Rz(az) Ry(ay) Rx(ax) (rotation_plane.h), each angle in gamemath's sine table's steps."""
	sa, ca = _sincos(ax)
	sb, cb = _sincos(ay)
	sz, cz = _sincos(az)
	return [cz * cb, cz * sb * sa - sz * ca, cz * sb * ca + sz * sa,
		sz * cb, sz * sb * sa + cz * ca, sz * sb * ca - cz * sa]


def _s16(v):
	return v - 0x10000 if v & 0x8000 else v


def _get(scene, n, key):
	return scene["S%d_%s" % (n, key)]


def view_of(scene, n, p):
	"""The view of parameter p ("A" or "B") as rotation_plane.h's fields (a floor made a view), or None."""
	kind = _get(scene, n, "V%s_KIND" % p)
	if kind == 0:
		return None
	g = lambda k: _get(scene, n, "V%s_%s" % (p, k))
	if kind == 1:
		return {"floor": None, "ax": g("AX"), "ay": g("AY"), "az": g("AZ"), "kx": g("KX") / ONE, "ky": g("KY") / ONE,
			"C": (g("CX"), g("CY"), g("CZ")), "P": (g("PX"), g("PY"), g("PZ")), "M": (g("MX") / ONE, g("MY") / ONE)}
	cx, hor, focal = g("FCENTRE"), g("HORIZON"), g("FOCAL")
	return {"floor": {"height": g("HEIGHT") / ONE, "horizon": hor}, "ax": (-TURN // 4) & 0xFFFF, "ay": 0,
		"az": g("YAW"), "kx": 1.0, "ky": 1.0, "C": (cx, hor, -focal), "P": (cx, hor, -focal),
		"M": (g("FX") / ONE - cx, g("FY") / ONE - hor)}


def screens(scene, n):
	"""RBG0 and RBG1 of the scene as dicts (None when off): their tile set, maps, overs, mode, priority."""
	out = [None, None]
	cells = [scene["cells%d" % i] for i in range(scene["CELLS_COUNT"])]

	def image(p):
		if not _get(scene, n, "%s_ON" % p):
			return None
		g = lambda k: _get(scene, n, "%s_%s" % (p, k))
		w, h, sx, sy = g("MAP_W"), g("MAP_H"), g("STEP_X"), g("STEP_Y")
		table = cells[g("CELLS")] if w else []
		m = [table[(x * sx + y * sy) % len(table)] for y in range(h) for x in range(w)] if w else []
		return {"map": m, "w": w, "h": h, "over": g("OVER"), "over_cell": g("OVER_CELL")}

	def tileset(t):
		big = TILES_OF_SET[t] == 1
		return {"tileset": t, "colours": 256 if big else 16, "big": big,
			"tiles": scene["tiles%d" % TILES_OF_SET[t]], "tile_count": scene["TILES%d_COUNT" % t],
			"palettes": scene["pal%d" % t], "palette_count": scene["PAL%d_COUNT" % t],
			"cram_mode": _get(scene, n, "CRAM_MODE")}

	r0 = tileset(_get(scene, n, "R0_TILESET"))
	r0.update({"screen": 0, "mode": _get(scene, n, "R0_MODE"), "priority": _get(scene, n, "R0_PRIORITY"),
		"bitmap": bool(_get(scene, n, "R0_BITMAP")), "image": [image("A"), None]})
	if _get(scene, n, "R1_ON"):
		r1 = tileset(_get(scene, n, "R1_TILESET"))
		r1.update({"screen": 1, "mode": MODE_B, "priority": _get(scene, n, "R1_PRIORITY"), "bitmap": False,
			"image": [None, image("B")]})
		out[1] = r1
	else:
		r0["image"][1] = image("B")
	out[0] = r0
	return out


def params(s):
	if s["screen"] == 1:
		return [1]
	return {MODE_A: [0], MODE_B: [1]}.get(s["mode"], [0, 1])


def _tile_bytes(s):
	return (4 if s["big"] else 1) * 64 * DOT_BITS[s["tileset"]] // 8


def _page_tiles(s):
	return PAGE_TILES_BIG if s["big"] else PAGE_CELLS


def _palette_number(s, palette):
	"""Table 4.6 (p. 70) and Figure 4.18 (p. 111): i at 16 colours, i << 4 at 256."""
	return palette if s["colours"] == 16 else palette << 4


def _one_word(s):
	"""One-word names (Table 4.6, p. 70; Figure 4.10): no special bit; at 16 colours one value of palette bits 6-4
	over the maps and the screen-over cells."""
	highs = set()
	for p in params(s):
		im = s["image"][p]
		for c in im["map"]:
			if (c >> 24) & FLAG_SPECIAL:
				return False
			highs.add(_palette_number(s, (c >> 16) & 0xFF) & 0x70)
		if im["over"] == OVER_PATTERN:
			highs.add(_palette_number(s, (im["over_cell"] >> 16) & 0xFF) & 0x70)
	return s["colours"] != 16 or len(highs) <= 1


def _chars_share(s, first_char, tile_chars):
	"""Figure 4.10: the characters' bits the supplement holds (14-10 for 8x8, 14-12 and 1-0 for 16x16) alike."""
	bits = 0x7003 if s["big"] else 0x7C00
	return all(((first_char + t * tile_chars) & bits) == (first_char & bits) for t in range(s["tile_count"]))


def layout(scene, n):
	"""rotation_plane.h's placement: each screen's VRAM addresses and name size, the tables, the colour RAM."""
	ss = screens(scene, n)
	used = [0, 0, 0, 0]
	lay = [None, None]
	rdbs = 0
	banks = {0: (RBG0_PN_BANK, RBG0_CG_BANK), 1: (RBG1_PN_BANK, RBG1_CG_BANK)}
	for k, s in enumerate(ss):
		if s is None:
			continue
		pn_bank, cg_bank = banks[k]
		L = {"pn_vram": [None, None]}
		if s["bitmap"]:
			L["cg_vram"] = cg_bank * BANK
			L["two_words"] = False
			used[cg_bank] = BANK
			rdbs |= 0x3 << (2 * cg_bank)
			lay[k] = L
			continue
		two = not _one_word(s)
		tile_chars = _tile_bytes(s) // CHAR_UNIT
		first_char = ((cg_bank * BANK + used[cg_bank]) // CHAR_UNIT) & 0x7FFF
		if not two and not _chars_share(s, first_char, tile_chars):
			two = True
		L.update({"two_words": two, "tile_chars": tile_chars, "first_char": first_char,
			"cg_vram": cg_bank * BANK + used[cg_bank]})
		used[cg_bank] += s["tile_count"] * _tile_bytes(s)
		pt = _page_tiles(s)
		page_bytes = pt * pt * (4 if two else 2)
		L["page_bytes"] = page_bytes
		for p in params(s):
			im = s["image"][p]
			L["pn_vram"][p] = pn_bank * BANK + used[pn_bank]
			used[pn_bank] += (im["w"] // pt) * (im["h"] // pt) * page_bytes
		if k == 0:
			rdbs |= (0x2 << (2 * pn_bank)) | (0x3 << (2 * cg_bank))
		lay[k] = L
	base = TABLE_BANK * BANK
	table = -(-(base + used[TABLE_BANK]) // TABLES_BYTES) * TABLES_BYTES
	coef_a = -(-(table + TABLES_BYTES) // COEF_BYTES) * COEF_BYTES
	nxt = 0
	for k, s in enumerate(ss):
		if s is None:
			continue
		region = -(-nxt // CRAM_BLOCK) * CRAM_BLOCK
		lay[k]["cram_region"] = region
		nxt = region + s["palette_count"] * (16 if s["colours"] == 16 else 256)
	return {"screens": lay, "rdbs": rdbs, "table": table, "coef": [coef_a, coef_a + COEF_BYTES]}


def pattern_name(s, L, c):
	"""Figure 4.9 (p. 69, two words) or Table 4.6 and Figure 4.10 (pp. 70-73, one word, supplement mode 0)."""
	flags, palette, tile = (c >> 24) & 0xFF, (c >> 16) & 0xFF, c & 0xFFFF
	pal = _palette_number(s, palette)
	chr_ = (L["first_char"] + tile * L["tile_chars"]) & 0x7FFF
	fh, fv = flags & 1, (flags >> 1) & 1
	if L["two_words"]:
		return (fv << 31) | (fh << 30) | (((flags >> 2) & 1) << 29) | (((flags >> 3) & 1) << 28) | \
			((pal & 0x7F) << 16) | chr_
	pf = (pal & 0x0F) if s["colours"] == 16 else ((pal >> 4) & 0x7)
	cf = ((chr_ >> 2) & 0x3FF) if s["big"] else (chr_ & 0x3FF)
	return (pf << 12) | (fv << 11) | (fh << 10) | cf


def _one_word_name(s, L, c):
	return pattern_name(s, dict(L, two_words=False), c)


def supplement(s, chr_, pal):
	"""PNCN0/PNCR's bits 7-0 (p. 77): SPLT = palette bits 6-4 (16 colours only), SCN = the character's bits."""
	splt = ((pal & 0x70) >> 4) & 0x7 if s["colours"] == 16 else 0
	scn = ((((chr_ >> 12) & 0x7) << 2) | (chr_ & 0x3)) if s["big"] else ((chr_ >> 10) & 0x1F)
	return (splt << 5) | scn


def pages_bytes(s, L, p):
	"""The pattern name pages of parameter p's map, as they sit in VRAM."""
	im = s["image"][p]
	pt = _page_tiles(s)
	px = im["w"] // pt
	pages = (im["h"] // pt) * px
	size = 4 if L["two_words"] else 2
	out = bytearray(pages * L["page_bytes"])
	for y in range(im["h"]):
		for x in range(im["w"]):
			page = (y // pt) * px + x // pt
			at = page * L["page_bytes"] + ((y % pt) * pt + x % pt) * size
			out[at:at + size] = pattern_name(s, L, im["map"][y * im["w"] + x]).to_bytes(size, "big")
	return bytes(out)


def table_fields(scene, n, p, lay):
	"""Parameter p's table as real numbers cut to each field's bits (Figure 6.2): the script's words, decoded."""
	v = view_of(scene, n, "AB"[p])
	m = matrix(v["ax"], v["ay"], v["az"])
	f = {"Xst": 0.0, "Yst": 0.0, "Zst": 0.0, "dXst": 0.0, "dYst": 1.0, "dX": 1.0, "dY": 0.0,
		"A": m[0], "B": m[1], "C": m[2], "D": m[3], "E": m[4], "F": m[5], "Mx": v["M"][0], "My": v["M"][1],
		"kx": v["kx"], "ky": v["ky"], "KAst": 0.0, "dKAst": 0.0, "dKAx": 0.0}
	if v["floor"]:
		f["KAst"] = float((lay["coef"][p] // 4) & 0xFFFF)
		f["dKAst"] = 1.0
	words = {}
	for name, off, mask in FIELDS:
		words[name] = _field(f[name], mask)
		f[name] = _signed(words[name], mask) / ONE if name != "KAst" else (words[name] & mask) / ONE
	pts = {"Px": v["P"][0], "Py": v["P"][1], "Pz": v["P"][2], "Cx": v["C"][0], "Cy": v["C"][1], "Cz": v["C"][2]}
	f.update(pts)
	return f, words, pts, v


def line_colour_data(scene, n, line):
	"""The 7-bit line colour screen data main.c gives line V's coefficient: (V x STEP) mod 128 (make_scenes.py)."""
	if not _get(scene, n, "LINES_ON"):
		return 0
	return (line * _get(scene, n, "LINES_STEP")) % scene["LINE_COLOURS"]


def coefficients(scene, n, p, height):
	"""A floor's coefficients a line (rotation_plane.h): MSB on and above the horizon, k = h / (V - horizon) below,
	the line colour data in bits 30-24, as 2-word coefficient words and their values."""
	v = view_of(scene, n, "AB"[p])
	out = []
	for line in range(height):
		lc = line_colour_data(scene, n, line) << 24
		if line <= v["floor"]["horizon"]:
			out.append((COEF_MSB | lc, None))
		else:
			k = v["floor"]["height"] / (line - v["floor"]["horizon"])
			w = _field(k, COEF_K_MASK)
			out.append((w | lc, _signed(w, COEF_K_MASK) / ONE))
	return out


def start_x(scene, n, p, line):
	"""Xst as line V reads it (#131): CHANGE_XST from CHANGE_LINE down when parameter A reads it again a line
	(RPRCTL RAXSTRE, p. 157), else the frame's first read, 0."""
	if p == 0 and _get(scene, n, "REREAD_X") and line >= _get(scene, n, "CHANGE_LINE"):
		return _get(scene, n, "CHANGE_XST") / ONE
	return 0.0


def register_checks(scene, n):
	"""(name, offset, value, mask) for each register the layer writes."""
	ss = screens(scene, n)
	lay = layout(scene, n)
	out = [("RAMCTL", REG["RAMCTL"], lay["rdbs"], 0x00FF)]
	# #309: CRMD, bits 13-12, the scene's colour RAM mode (p. 45).
	out.append(("RAMCTL", REG["RAMCTL"], _get(scene, n, "CRAM_MODE") << 12, 0x3000))
	r0, r1 = ss
	bgon = 0x10 | (0x20 if r1 else 0)
	out.append(("BGON", REG["BGON"], bgon, 0x1030 | (0x010F if r1 else 0)))
	plsz, mpofr, mpofr_mask = 0, 0, 0
	ktctl, ktaof = 0, 0
	for k, s in enumerate(ss):
		if s is None:
			continue
		L = lay["screens"][k]
		caos = L["cram_region"] // CRAM_BLOCK
		if k == 0:
			out.append(("CRAOFB", REG["CRAOFB"], caos, 0x7))
			out.append(("PRIR", REG["PRIR"], s["priority"], 0x7))
			out.append(("RPMD", REG["RPMD"], s["mode"], 0x3))
		else:
			out.append(("CRAOFA", REG["CRAOFA"], caos, 0x7))
			out.append(("PRINA", REG["PRINA"], s["priority"], 0x7))
		code = 0 if s["colours"] == 16 else 1
		for p in params(s):
			plsz |= s["image"][p]["over"] << (10 if p == 0 else 14)
		if s["bitmap"]:
			out.append(("CHCTLB", REG["CHCTLB"], (code << 12) | 0x0200, 0x7700))
			b = L["cg_vram"] // BANK
			mpofr, mpofr_mask = b | (b << 4), 0x77
			continue
		chsz = 1 if s["big"] else 0
		if k == 0:
			out.append(("CHCTLB", REG["CHCTLB"], (code << 12) | (chsz << 8), 0x7700))
		else:
			out.append(("CHCTLA", REG["CHCTLA"], (code << 4) | chsz, 0x007F))
		over_chr, over_pal, seen = L["first_char"], None, False
		for p in params(s):
			im = s["image"][p]
			if over_pal is None:
				over_pal = _palette_number(s, (im["map"][0] >> 16) & 0xFF)
			if im["over"] == OVER_PATTERN and L["two_words"] and not seen:
				over_chr = L["first_char"] + (im["over_cell"] & 0xFFFF) * L["tile_chars"]
				over_pal = _palette_number(s, (im["over_cell"] >> 16) & 0xFF)
				seen = True
			if im["over"] == OVER_PATTERN:
				out.append(("OVPNR%s" % "AB"[p], REG["OVPNR%s" % "AB"[p]], _one_word_name(s, L, im["over_cell"]), 0xFFFF))
			# The map registers (Table 4.8, p. 83): plane (i, j) shows map page (i mod across, j mod down).
			pt = _page_tiles(s)
			px, py = im["w"] // pt, im["h"] // pt
			base = REG["MPABRA"] if p == 0 else REG["MPABRB"]
			for r in range(8):
				val = 0
				for half in range(2):
					pl = 2 * r + half
					page = ((pl // 4) % py) * px + (pl % 4) % px
					v = (L["pn_vram"][p] + page * L["page_bytes"]) // L["page_bytes"]
					val |= (v & 0x3F) << (8 * half)
					off = (v >> 6) & 0x7
				out.append(("MP%sR%s %d" % ("ABCDEFGHIJKLMNOP"[2 * r:2 * r + 2], "AB"[p], r), base + 2 * r, val, 0x3F3F))
			mpofr |= off << (0 if p == 0 else 4)
			mpofr_mask |= 0x7 << (0 if p == 0 else 4)
		pnc = (0 if L["two_words"] else 0x8000) | supplement(s, over_chr, over_pal)
		out.append(("PNCR" if k == 0 else "PNCN0", REG["PNCR" if k == 0 else "PNCN0"], pnc, 0xC3FF))
	for k, s in enumerate(ss):
		if s is None:
			continue
		for p in params(s):
			v = view_of(scene, n, "AB"[p])
			if v is not None and v["floor"]:
				ktctl |= (0x01 | (KTCTL_KLCE if _get(scene, n, "LINES_ON") else 0)) << (8 * p)
				ktaof |= (((lay["coef"][p] // 4) >> 16) & 0x7) << (8 * p)
	out.append(("PLSZ", REG["PLSZ"], plsz, 0xFF00))
	out.append(("MPOFR", REG["MPOFR"], mpofr, mpofr_mask))
	out.append(("RPRCTL", REG["RPRCTL"], RPRCTL_XSTRE if _get(scene, n, "REREAD_X") else 0, 0x0707))
	out.append(("KTCTL", REG["KTCTL"], ktctl, 0x1F1F))
	out.append(("KTAOF", REG["KTAOF"], ktaof, 0x0707))
	out.append(("RPTAU", REG["RPTAU"], (lay["table"] >> 17) & 0x7, 0x7))
	out.append(("RPTAL", REG["RPTAL"], (lay["table"] >> 1) & 0xFFFE, 0xFFFE))
	if _get(scene, n, "WIN_ON"):
		# W0 on, its inside (p. 193): RPW0E bit 1, RPW0A bit 0 at 0.
		out.append(("WCTLD", REG["WCTLD"], 0x02, 0x00FF))
	return out


def memory_checks(scene, n):
	"""The exact checks (chipcheck.compare_memory's dicts): registers, tiles, pattern names, palettes."""
	out = []
	for name, offset, value, mask in register_checks(scene, n):
		out.append({"name": "VDP2 " + name, "space": "vdp2-regs", "offset": offset,
			"expected": (value & mask).to_bytes(2, "big"), "mask": mask.to_bytes(2, "big")})
	ss = screens(scene, n)
	lay = layout(scene, n)
	for k, s in enumerate(ss):
		if s is None:
			continue
		L = lay["screens"][k]
		who = "RBG%d" % k
		if s["bitmap"]:
			data = bitmap_bytes(scene)
			out.append({"name": "VDP2 VRAM %s bit map" % who, "space": "vdp2-vram", "offset": L["cg_vram"],
				"expected": data, "mask": b"\xff" * len(data)})
		else:
			data = b"".join(w.to_bytes(4, "big") for w in s["tiles"])
			out.append({"name": "VDP2 VRAM %s tiles" % who, "space": "vdp2-vram", "offset": L["cg_vram"],
				"expected": data, "mask": b"\xff" * len(data)})
			for p in params(s):
				pb = pages_bytes(s, L, p)
				out.append({"name": "VDP2 VRAM %s parameter %s pages" % (who, "AB"[p]), "space": "vdp2-vram",
					"offset": L["pn_vram"][p], "expected": pb, "mask": b"\xff" * len(pb)})
		pals = s["palettes"]
		size, mask = CRAM_ENTRY_BYTES[s["cram_mode"]], CRAM_ENTRY_MASK[s["cram_mode"]]
		data = b"".join((w & mask).to_bytes(size, "big") for w in pals)
		out.append({"name": "colour RAM %s palettes" % who, "space": "cram", "offset": L["cram_region"] * size,
			"expected": data, "mask": mask.to_bytes(size, "big") * len(pals)})
	if _get(scene, n, "LINES_ON"):
		data = b"".join((w & 0x7FFF).to_bytes(2, "big") for w in scene["pal_lines"])
		out.append({"name": "colour RAM line colours", "space": "cram", "offset": scene["LINE_CRAM"] * 2,
			"expected": data, "mask": b"\x7f\xff" * len(scene["pal_lines"])})
	return out


def bitmap_bytes(scene):
	"""The 512 x 256 bit map of 256 colours (make_scenes.py's pattern), a byte a dot."""
	b, sx, sy, mod = scene["BITMAP_BLOCK"], scene["BITMAP_STEP_X"], scene["BITMAP_STEP_Y"], scene["BITMAP_MOD"]
	return bytes(1 + ((x // b) * sx + (y // b) * sy) % mod for y in range(scene["BITMAP_H"])
		for x in range(scene["BITMAP_W"]))


def table_checks(scene, n, vram, height):
	"""The parameter tables and coefficient tables within one step of each field's last bit: FAIL lines."""
	lay = layout(scene, n)
	fails = []
	for p in (0, 1):
		if view_of(scene, n, "AB"[p]) is None:
			continue
		f, words, pts, v = table_fields(scene, n, p, lay)
		t = lay["table"] + (TABLE_B if p else 0)
		for name, off, mask in FIELDS:
			got = int.from_bytes(vram[t + off:t + off + 4], "big") & mask
			g = _signed(got, mask) if name != "KAst" else got
			e = _signed(words[name], mask) if name != "KAst" else words[name]
			step = (mask & -mask)
			if name == "Xst" and p == 0 and _get(scene, n, "REREAD_X"):
				# Moved between lines (#131): the dump has whichever start the frame left.
				e = g if g in (0, _field(_get(scene, n, "CHANGE_XST") / ONE, mask)) else e
			if abs(g - e) > step:
				fails.append("FAIL rotation table %s %s: got %.6f, expected %.6f (one step %.6f)"
					% ("AB"[p], name, g / ONE, e / ONE, step / ONE))
		for name, off in POINTS:
			got = int.from_bytes(vram[t + off:t + off + 2], "big") & POINT_MASK
			if got != pts[name] & POINT_MASK:
				fails.append("FAIL rotation table %s %s: got 0x%04X, expected 0x%04X" % ("AB"[p], name, got,
					pts[name] & POINT_MASK))
		if v["floor"]:
			bad = []
			for line, (w, k) in enumerate(coefficients(scene, n, p, height)):
				a = lay["coef"][p] + 4 * line
				got = int.from_bytes(vram[a:a + 4], "big")
				if (got & 0xFF000000) != (w & 0xFF000000) or (k is not None and
					abs(_signed(got, COEF_K_MASK) - _signed(w, COEF_K_MASK)) > 1):
					bad.append(line)
			if bad:
				fails.append("FAIL coefficient table %s: %d of %d lines differ, first line %d" % ("AB"[p], len(bad),
					height, bad[0]))
	return fails


def _rgb555(word):
	"""An RGB555 word at the 8 bits a channel it reaches the output with (3.4, p. 43)."""
	return ((word & 0x1F) << WIDEN_5, ((word >> 5) & 0x1F) << WIDEN_5, ((word >> 10) & 0x1F) << WIDEN_5)


def _palette_colour(s, word):
	"""#309: a palette entry's colour: RGB555 in colour RAM modes 0 and 1, red bits 7-0, green 15-8 and blue 23-16
	in mode 2 (Figure 3.9, p. 44)."""
	if s["cram_mode"] == CRAM_MODE_RGB888:
		return (word & 0xFF, (word >> 8) & 0xFF, (word >> 16) & 0xFF)
	return _rgb555(word)


def _cell_colour(s, L, c):
	"""A tile's colour (every tile is one code), or None for the transparent code (p. 57)."""
	tile, palette = c & 0xFFFF, (c >> 16) & 0xFF
	code = 16 + 9 * tile if s["big"] else tile
	if code == 0:
		return None
	size = 16 if s["colours"] == 16 else 256
	return _palette_colour(s, s["palettes"][palette * size + code])


def _edge_distance(value, period):
	r = value % period
	return min(r, period - r)


def _plane_point(f, kx, ky, H, V, xst=None):
	"""Section 6.1 (pp. 145-147): X = kx (Xsp + dX H) + Xp, Y = ky (Ysp + dY H) + Yp; xst, the line's Xst when it
	isn't the table's."""
	sx = (f["Xst"] if xst is None else xst) + f["dXst"] * V
	sy = f["Yst"] + f["dYst"] * V
	sz = f["Zst"]
	xsp = f["A"] * (sx - f["Px"]) + f["B"] * (sy - f["Py"]) + f["C"] * (sz - f["Pz"])
	ysp = f["D"] * (sx - f["Px"]) + f["E"] * (sy - f["Py"]) + f["F"] * (sz - f["Pz"])
	xp = f["A"] * (f["Px"] - f["Cx"]) + f["B"] * (f["Py"] - f["Cy"]) + f["C"] * (f["Pz"] - f["Cz"]) + f["Cx"] + f["Mx"]
	yp = f["D"] * (f["Px"] - f["Cx"]) + f["E"] * (f["Py"] - f["Cy"]) + f["F"] * (f["Pz"] - f["Cz"]) + f["Cy"] + f["My"]
	dx = f["A"] * f["dX"] + f["B"] * f["dY"]
	dy = f["D"] * f["dX"] + f["E"] * f["dY"]
	X = kx * (xsp + dx * H) + xp
	Y = ky * (ysp + dy * H) + yp
	# How far the C build's words, each within a step of these, and the chip's own arithmetic may put the point:
	# one step of the matrix (2^-10) over each term, of the scale (2^-16), and half a dot.
	reach = abs(H - f["Px"]) + abs(V - f["Py"]) + abs(sz - f["Pz"])
	err = 0.5 + 2 ** -10 * (max(abs(kx), abs(ky)) * reach + abs(f["Px"] - f["Cx"]) + abs(f["Py"] - f["Cy"]) +
		abs(f["Pz"] - f["Cz"])) + 2 ** -16 * (abs(xsp + dx * H) + abs(ysp + dy * H))
	return X, Y, err


def _dot(scene, s, L, p, X, Y, err):
	"""The colour the parameter's image has at plane point (X, Y): (decided, colour or None)."""
	im = s["image"][p]
	if s["bitmap"]:
		w, h, b = scene["BITMAP_W"], scene["BITMAP_H"], scene["BITMAP_BLOCK"]
		if im["over"] != OVER_REPEAT:
			raise ValueError("the test draws its bit map repeated")
		if min(_edge_distance(X, b), _edge_distance(Y, b)) < err:
			return False, None
		x, y = int(math.floor(X)) % w, int(math.floor(Y)) % h
		code = 1 + ((x // b) * scene["BITMAP_STEP_X"] + (y // b) * scene["BITMAP_STEP_Y"]) % scene["BITMAP_MOD"]
		return True, _palette_colour(s, s["palettes"][code])
	td = 16 if s["big"] else 8
	if min(_edge_distance(X, td), _edge_distance(Y, td)) < err:
		return False, None
	x, y = int(math.floor(X)), int(math.floor(Y))
	area = AREA_512 if im["over"] == OVER_CLEAR_512 else AREA
	outside = not (0 <= x < area and 0 <= y < area)
	if outside:
		if im["over"] == OVER_REPEAT:
			x, y = x % area, y % area
		elif im["over"] == OVER_PATTERN:
			return True, _cell_colour(s, L, im["over_cell"])
		else:
			return True, None
	c = im["map"][((y // td) % im["h"]) * im["w"] + (x // td) % im["w"]]
	return True, _cell_colour(s, L, c)


def _screen_dot(scene, n, s, L, fields, coefs, H, V):
	"""A rotation screen's dot: (decided, colour or None)."""
	ps = params(s)
	p = ps[0]
	if s["screen"] == 0 and s["mode"] == MODE_COEF:
		# Table 6.4 (p. 167): A's coefficient MSB at 1 shows parameter B's image.
		p = 1 if coefs[0] is not None and coefs[0][V][1] is None else 0
	elif s["screen"] == 0 and s["mode"] == MODE_WINDOW:
		x0, y0, x1, y1 = (_get(scene, n, "WIN_" + k) for k in ("X0", "Y0", "X1", "Y1"))
		p = 1 if (x0 <= H <= x1 and y0 <= V <= y1) else 0
	f = fields[p]
	kx, ky = f["kx"], f["ky"]
	if coefs[p] is not None:
		k = coefs[p][V][1]
		if k is None:
			# MSB at 1 and no switch to B: transparent (Table 6.4).
			return True, None
		kx = ky = k
	X, Y, err = _plane_point(f, kx, ky, H, V, start_x(scene, n, p, V))
	return _dot(scene, s, L, p, X, Y, err)


def frame(scene, n):
	"""The frame, 8-bit RGB, None where the rotation's last bits leave the dot undecided (by regions: inside a tile
	or a bit map block, away from its edges)."""
	ss = screens(scene, n)
	lay = layout(scene, n)
	width, height = 320, 224
	fields = [None, None]
	coefs = [None, None]
	for p in (0, 1):
		if view_of(scene, n, "AB"[p]) is not None:
			f, _, _, v = table_fields(scene, n, p, lay)
			fields[p] = f
			if v["floor"]:
				coefs[p] = coefficients(scene, n, p, height)
	back = tuple(v << WIDEN_5 for v in (scene["BACK_R"], scene["BACK_G"], scene["BACK_B"]))
	order = sorted((s for s in ss if s is not None), key=lambda s: -s["priority"])
	change = _get(scene, n, "CHANGE_LINE") if _get(scene, n, "REREAD_X") else None
	rows = []
	for V in range(height):
		row = []
		# The line colour (#131): the line colour screen under RBG0, its entry's bits 10-7 and the coefficient's
		# 6-0 (KTCTL RAKLCE), added as it is (CCCTL CCMD 1, R0CCEN), saturated (p. 235: any sum above FFH is
		# clamped to FFH).
		line = None
		if _get(scene, n, "LINES_ON"):
			address = (scene["LINE_CRAM"] & LC_HIGH_MASK) | (line_colour_data(scene, n, V) & LC_LOW_MASK)
			line = _rgb555(scene["pal_lines"][address - scene["LINE_CRAM"]])
		for H in range(width):
			colour, decided = back, True
			if change is not None and abs(V - change) <= CHANGE_ROWS:
				decided = False
			for s in order:
				ok, c = _screen_dot(scene, n, s, lay["screens"][s["screen"]], fields, coefs, H, V)
				if not ok:
					decided = False
					break
				if c is not None:
					if line is not None and s["screen"] == 0:
						c = tuple(min(CHANNEL_MAX, a + b) for a, b in zip(c, line))
					colour = c
					break
			row.append(colour if decided else None)
		rows.append(row)
	return rows
