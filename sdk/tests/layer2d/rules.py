# Name:         rules.py
# Description:  The 2D layer test's rules (#119). Reads the scene from scene.h and works out, from the
#               VDP1 and VDP2 rules alone, the VDP1 command list, the VDP2 registers, VRAM, colour RAM and
#               the frame a program drawing that scene must leave; sprites.py has the VDP1's part (#120). It
#               never looks at any emulator output.
# Version:      0.2.0
# Created:      21-11-2026
# Modified:     22-11-2026
# Author:       Sebastian Toyos

import os
import sys

sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
from chipcheck import CMD, TABLE_SIZE
import chipcheck
import sprites

# VDP2 User's Manual (ST-058-R2), register map: byte offsets in the 0x200-byte register area.
REG = {
	"TVMD": 0x00, "RAMCTL": 0x0E,
	"CYCA0L": 0x10, "CYCA0U": 0x12, "CYCA1L": 0x14, "CYCA1U": 0x16,
	"CYCB0L": 0x18, "CYCB0U": 0x1A, "CYCB1L": 0x1C, "CYCB1U": 0x1E,
	"BGON": 0x20, "CHCTLA": 0x28, "PNCN0": 0x30, "PNCN1": 0x32,
	"PLSZ": 0x3A, "MPOFN": 0x3C, "MPABN0": 0x40, "MPCDN0": 0x42, "MPABN1": 0x44, "MPCDN1": 0x46,
	"SCXIN0": 0x70, "SCXDN0": 0x72, "SCYIN0": 0x74, "SCYDN0": 0x76,
	"ZMXIN0": 0x78, "ZMXDN0": 0x7A, "ZMYIN0": 0x7C, "ZMYDN0": 0x7E,
	"SCXIN1": 0x80, "SCXDN1": 0x82, "SCYIN1": 0x84, "SCYDN1": 0x86,
	"ZMXIN1": 0x88, "ZMXDN1": 0x8A, "ZMYIN1": 0x8C, "ZMYDN1": 0x8E,
	"BKTAU": 0xAC, "BKTAL": 0xAE, "SPCTL": 0xE0, "CRAOFA": 0xE4, "PRISA": 0xF0, "PRINA": 0xF8,
}

# VDP2 User's Manual (ST-058-R2), VRAM map: the four banks of the 512 KB, split by RAMCTL VRAMD/VRBMD.
BANKS = (("A0", 0x00000, 0x1FFFF), ("A1", 0x20000, 0x3FFFF),
	("B0", 0x40000, 0x5FFFF), ("B1", 0x60000, 0x7FFFF))
VDP2_VRAM_SIZE = 0x80000

# VDP2 User's Manual (ST-058-R2), cycle pattern registers: lower and upper half of each bank's 8 slots.
CYC = {"A0": ("CYCA0L", "CYCA0U"), "A1": ("CYCA1L", "CYCA1U"),
	"B0": ("CYCB0L", "CYCB0U"), "B1": ("CYCB1L", "CYCB1U")}

# VDP2 User's Manual (ST-058-R2), cycle pattern codes: NBGn pattern name read = n, character read = 4 + n.
CODE_NAMES = lambda n: n
CODE_CHARS = lambda n: 4 + n

# VDP2 User's Manual (ST-058-R2), pattern name table: a page is 64x64 cells, so a 1x1-page plane of 8x8-dot
# cells is 512x512 dots.
PAGE_CELLS = 64
PLANE_DOTS = 512
PAGE_SIZE = 0x4000  # two-word pattern names, 1x1 cells: 64x64 cells * 4 bytes
CHAR_SIZE = 0x20   # a character number counts in 0x20 bytes

def parse_scene(path):
	"""The SCENE_ defines and the scene_ tables of scene.h (chipcheck.read_scene), after the scene's own
	consistency checks."""
	scene = chipcheck.read_scene(path)
	_consistency(scene)
	return scene


# Words and dots that could be an end code: the manual's figures of them (pp. 86-87) are lost in our copy, so
# no character of the scene may hold one, and the end codes on or off draw the same (sprites._sprite_word).
#? The candidates are the all-ones dot of each width (0xF; 0xFF, and 0x7F for mode 3's 7 bits; 0x7FFF and
#? 0xFFFF in RGB); which of them the VDP1 takes is the manual's, unread here.
END_CODE_CANDIDATES = {4: (0xF,), 8: (0x7F, 0xFF), 16: (0x7FFF, 0xFFFF)}


def _consistency(s):
	for c in range(s["CHAR_COUNT"]):
		w, h, bits = s["CHAR%d_WIDTH" % c], s["CHAR%d_HEIGHT" % c], s["CHAR%d_BITS" % c]
		if w % sprites.SIZE_X_UNIT:
			raise ValueError("CHAR%d_WIDTH %d is not a multiple of 8" % (c, w))
		data = s["char%d" % c]
		want = w * h if bits in (8, 16) else w * h // 2
		if len(data) != want:
			raise ValueError("char%d has %d entries, expected %d" % (c, len(data), want))
		for u in range(w):
			for v in range(h):
				dot = sprites._dot(s, c, u, v)
				if dot in END_CODE_CANDIDATES[bits]:
					raise ValueError("char%d dot (%d, %d) is 0x%X, a possible end code" % (c, u, v, dot))
				if bits == 16 and dot and not dot & sprites.RGB_MSB:
					# a sprite pixel shows as RGB in mixed mode only with bit 15 set (SPCTL SPCLMD 1)
					raise ValueError("char%d dot (%d, %d) is 0x%04X: bit 15 clear" % (c, u, v, dot))
	if len(s["items"]) % s["ITEM_FIELDS"]:
		raise ValueError("scene_items is not whole rows of %d" % s["ITEM_FIELDS"])
	if len(s["lut0"]) != 16 * s["LUT_COUNT"] or len(s["gouraud"]) != 4 * s["GOURAUD_COUNT"]:
		raise ValueError("scene_lut0 or scene_gouraud does not hold LUT_COUNT or GOURAUD_COUNT tables")
	for n in (0, 1):
		cells = s["nbg%d_cells" % n]
		if len(cells) != s["NBG%d_CELL_COUNT" % n] * 8:
			raise ValueError("nbg%d_cells has %d words, expected CELL_COUNT*8 = %d"
				% (n, len(cells), s["NBG%d_CELL_COUNT" % n] * 8))
		mw, mh = s["NBG%d_MAP_WIDTH" % n], s["NBG%d_MAP_HEIGHT" % n]
		mp = s["nbg%d_map" % n]
		if len(mp) != mw * mh:
			raise ValueError("nbg%d_map has %d entries, expected MAP_WIDTH*MAP_HEIGHT = %d" % (n, len(mp), mw * mh))
		for i, e in enumerate(mp):
			if e >= s["NBG%d_CELL_COUNT" % n]:
				raise ValueError("nbg%d_map entry %d is %d, not below CELL_COUNT %d"
					% (n, i, e, s["NBG%d_CELL_COUNT" % n]))
		if len(s["nbg%d_palette" % n]) != 16:
			raise ValueError("nbg%d_palette has %d words, expected 16" % (n, len(s["nbg%d_palette" % n])))


def _chk(name, space, offset, value, mask, size=2):
	return {"name": name, "space": space, "offset": offset,
		"expected": (value & mask).to_bytes(size, "big"), "mask": mask.to_bytes(size, "big")}


def _blk(name, space, offset, data, mask=None):
	return {"name": name, "space": space, "offset": offset, "expected": data,
		"mask": mask if mask is not None else b"\xff" * len(data)}


def _page_fields(page_vram):
	"""A page's map number and the mask of the bits that address a 512 KB VRAM."""
	page = page_vram // PAGE_SIZE
	low, n = 0, 0
	while (PAGE_SIZE << n) < VDP2_VRAM_SIZE:
		low |= 1 << n
		n += 1
	return page & low, low | low << 8  # bits 5-0 and 13-8 of MPABN/MPCDN


def memory_checks(scene, fill=0):
	"""fill: the filler tables the FILL control adds before the end (main.c)."""
	out = []

	def v1(n, what, field, value, mask=0xFFFF):
		out.append(_chk("VDP1 table %d (%s) CMD%s" % (n, what, field), "vdp1-vram",
			n * TABLE_SIZE + CMD[field], value, mask))

	def reg(name, value, mask=0xFFFF):
		out.append(_chk("VDP2 " + name, "vdp2-regs", REG[name], value, mask))

	# A. VDP1 command list: tables of 0x20 bytes from offset 0, only the fields each command reads.
	v1(0, "system clip", "CTRL", 0x0009, 0xF00F)  # END bit 15 = 0, JP bits 14-12 = 0, Comm bits 3-0 = 0x9
	v1(0, "system clip", "XC", scene["SYSTEM_CLIP_X"])
	v1(0, "system clip", "YC", scene["SYSTEM_CLIP_Y"])
	# CMDLINK, CMDPMOD, CMDCOLR, CMDSRCA, CMDSIZE, CMDXA, CMDYA, CMDXB, CMDYB, CMDXD, CMDYD, CMDGRDA not read
	v1(1, "user clip", "CTRL", 0x0008, 0xF00F)  # Comm bits 3-0 = 0x8
	v1(1, "user clip", "XA", scene["USER_CLIP_X0"])
	v1(1, "user clip", "YA", scene["USER_CLIP_Y0"])
	v1(1, "user clip", "XC", scene["USER_CLIP_X1"])
	v1(1, "user clip", "YC", scene["USER_CLIP_Y1"])
	# CMDLINK, CMDPMOD, CMDCOLR, CMDSRCA, CMDSIZE, CMDXB, CMDYB, CMDXD, CMDYD, CMDGRDA not read
	v1(2, "local coordinates", "CTRL", 0x000A, 0xF00F)  # Comm bits 3-0 = 0xA
	v1(2, "local coordinates", "XA", scene["LOCAL_X"])
	v1(2, "local coordinates", "YA", scene["LOCAL_Y"])
	# the remaining fields are not read
	# The tables the layer writes after the preamble, in depth order, and the end (sprites.py).
	sprites.table_checks(scene, v1, fill)
	lay = sprites.layout(scene)
	for c in range(scene["CHAR_COUNT"]):
		bits = scene["CHAR%d_BITS" % c]
		size = 2 if bits == 16 else 1
		out.append(_blk("VDP1 VRAM character %d" % c, "vdp1-vram", lay["chars"][c],
			b"".join(x.to_bytes(size, "big") for x in scene["char%d" % c])))
	for i in range(scene["LUT_COUNT"]):
		out.append(_blk("VDP1 VRAM lookup table %d" % i, "vdp1-vram", lay["luts"][i],
			b"".join(x.to_bytes(2, "big") for x in scene["lut0"][16 * i:16 * i + 16])))
	for i in range(scene["GOURAUD_COUNT"]):
		out.append(_blk("VDP1 VRAM Gouraud table %d" % i, "vdp1-vram", lay["gouraud"][i],
			b"".join(x.to_bytes(2, "big") for x in scene["gouraud"][4 * i:4 * i + 4])))

	# B. VDP2 registers, each under the mask of the bits the scene decides.
	vreso = {224: 0, 240: 1, 256: 2}[scene["TV_HEIGHT"]]
	hreso = {320: 0, 352: 1}[scene["TV_WIDTH"]]
	reg("TVMD", 0x8000 | vreso << 4 | hreso, 0x80F7)  # DISP bit 15, VRESO bits 5-4, HRESO bits 2-0, LSMD bits 7-6 = 0
	reg("RAMCTL", 0x0300, 0x3300)  # VRAMD bit 8, VRBMD bit 9 = 1, CRMD bits 13-12 = 0
	reg("BGON", 0x0003, 0x033F)  # N0ON bit 0, N1ON bit 1 = 1, N2ON-R1ON bits 5-2 = 0, N0TPON/N1TPON bits 9-8 = 0
	reg("CHCTLA", 0x0000, 0x3373)  # N0CHCN bits 6-4, N0BMEN bit 1, N0CHSZ bit 0, N1CHCN bits 13-12, N1BMEN bit 9, N1CHSZ bit 8
	reg("PNCN0", 0x0000, 0x8000)  # N0PNB bit 15 = 0: two-word pattern name data
	reg("PNCN1", 0x0000, 0x8000)  # N1PNB bit 15 = 0: two-word pattern name data
	reg("PLSZ", 0x0000, 0x000F)  # N0PLSZ bits 1-0, N1PLSZ bits 3-2 = 0: 1x1-page planes
	for n in (0, 1):
		page, mask = _page_fields(scene["NBG%d_PAGE_VRAM" % n])
		for name in ("MPABN%d", "MPCDN%d"):
			reg(name % n, page | page << 8, mask)  # planes A/B (C/D) bits 5-0 and 13-8, the same page for all four
	# MPOFN 0x3C is not checked: with 0x4000-byte pages only the map number's bits 0-4 address the 512 KB and
	# MPOFN holds bits 8-6, so its mask is 0 and no bit of it is read here.
	#? That the VDP2 ignores map address bits above its 512 KB is inferred from the VRAM size, not seen on the
	#? console; Janus writes N0MP = N1MP = 6 for this scene.
	for n in (0, 1):
		reg("SCXIN%d" % n, scene["NBG%d_SCROLL_X" % n], 0x07FF)  # integer part bits 10-0
		reg("SCXDN%d" % n, 0, 0xFF00)  # fraction bits 15-8
		reg("SCYIN%d" % n, scene["NBG%d_SCROLL_Y" % n], 0x07FF)
		reg("SCYDN%d" % n, 0, 0xFF00)
		reg("ZMXIN%d" % n, 1, 0x0007)  # no reduction: increment 1.0, integer bits 2-0
		reg("ZMXDN%d" % n, 0, 0xFF00)
		reg("ZMYIN%d" % n, 1, 0x0007)
		reg("ZMYDN%d" % n, 0, 0xFF00)
	bkta = scene["BACK_VRAM"] // 2  # the back screen table address counts in words
	reg("BKTAU", (bkta >> 16) & 0x07, 0x8007)  # BKCLMD bit 15 = 0: one colour, BKTA bits 2-0
	reg("BKTAL", bkta & 0xFFFF)
	reg("SPCTL", 0x0020, 0x0020)  # SPCLMD bit 5 = 1: palette and RGB mixed
	reg("CRAOFA", 0x0000, 0x0077)  # N0CAOS bits 2-0, N1CAOS bits 6-4 = 0: colour RAM offset 0
	reg("PRISA", scene["SPRITE_PRIORITY"], 0x0007)  # S0PRIN bits 2-0
	reg("PRINA", scene["NBG1_PRIORITY"] << 8 | scene["NBG0_PRIORITY"], 0x0707)  # N1PRIN bits 10-8, N0PRIN bits 2-0

	# C. VDP2 VRAM: characters, page and back colour.
	for n in (0, 1):
		cells = scene["nbg%d_cells" % n]
		out.append(_blk("VDP2 VRAM NBG%d characters" % n, "vdp2-vram", scene["NBG%d_CHAR_VRAM" % n],
			b"".join(word.to_bytes(4, "big") for word in cells)))
		mw, mh = scene["NBG%d_MAP_WIDTH" % n], scene["NBG%d_MAP_HEIGHT" % n]
		mp = scene["nbg%d_map" % n]
		page = bytearray()
		for cy in range(PAGE_CELLS):
			for cx in range(PAGE_CELLS):
				e = mp[(cy % mh) * mw + cx % mw]
				page += scene["NBG%d_PALETTE" % n].to_bytes(2, "big")  # palette number bits 6-0, flips and special bits 0
				page += (scene["NBG%d_CHAR_VRAM" % n] // CHAR_SIZE + e).to_bytes(2, "big")  # character number bits 14-0
		out.append(_blk("VDP2 VRAM NBG%d page" % n, "vdp2-vram", scene["NBG%d_PAGE_VRAM" % n], bytes(page)))
	back = (scene["BACK_B"] << 10 | scene["BACK_G"] << 5 | scene["BACK_R"]) & 0x7FFF
	out.append(_blk("VDP2 VRAM back colour", "vdp2-vram", scene["BACK_VRAM"], back.to_bytes(2, "big"), b"\x7f\xff"))

	# D. Colour RAM, mode 0: two bytes an entry, entry PALETTE * 16.
	for n in (0, 1):
		data = b"".join((word & 0x7FFF).to_bytes(2, "big") for word in scene["nbg%d_palette" % n])
		out.append(_blk("colour RAM NBG%d palette" % n, "cram", scene["NBG%d_PALETTE" % n] * 16 * 2,
			data, b"\x7f\xff" * 16))
	# The sprites' palette colours, each at its entry.
	pal = scene["sprite_palette"]
	for i in range(0, len(pal), 2):
		out.append(_blk("colour RAM sprite entry 0x%03X" % pal[i], "cram", pal[i] * 2,
			(pal[i + 1] & 0x7FFF).to_bytes(2, "big"), b"\x7f\xff"))
	return out


def _bank_of(offset):
	for name, lo, hi in BANKS:
		if lo <= offset <= hi:
			return name
	raise ValueError("offset 0x%05X is outside the VDP2 VRAM" % offset)


def _bank_slots(regs, bank):
	lo, hi = (REG[k] for k in CYC[bank])
	wlo = int.from_bytes(regs[lo:lo + 2], "big")
	whi = int.from_bytes(regs[hi:hi + 2], "big")
	return [(wlo >> (4 * i)) & 0xF for i in range(4)] + [(whi >> (4 * i)) & 0xF for i in range(4)]


def cycle_pattern_checks(scene, regs):
	"""For each NBGn, a slot of code n in its page's bank and a slot of code 4+n in its characters' bank."""
	#? The timing limits between a pattern name read and its character read are not checked (htmlsaturn does
	#? not emulate access timing).
	out = []
	for n in (0, 1):
		for what, key, code in (("pattern names", "PAGE_VRAM", CODE_NAMES(n)),
				("characters", "CHAR_VRAM", CODE_CHARS(n))):
			name = "VDP2 cycle patterns NBG%d %s" % (n, what)
			bank = _bank_of(scene["NBG%d_%s" % (n, key)])
			err = None
			if code not in _bank_slots(regs, bank):
				lo, hi = (REG[k] for k in CYC[bank])
				err = ("bank %s has no access slot with code %d (%s 0x%02X = 0x%04X, %s 0x%02X = 0x%04X)"
					% (bank, code, CYC[bank][0], lo, int.from_bytes(regs[lo:lo + 2], "big"),
						CYC[bank][1], hi, int.from_bytes(regs[hi:hi + 2], "big")))
			out.append((name, err))
	return out


# VDP2 User's Manual (ST-058-R2), sprite type 0 (Figure 9.1, p. 201): DC bits 10-0; in colour RAM mode 0 the
# colour RAM address's MSB is ignored (Figure 10.2, p. 215), so a 1024-entry colour RAM takes bits 9-0. The
# sprite's colour RAM offset (CRAOFB SPCAOS) is 0.
SPRITE_DC_MASK = 0x3FF


def sprite_colour(scene, word):
	"""A sprite pixel's 5-bit RGB as the VDP2 shows it (SPCLMD 1: MSB 1 an RGB word, MSB 0 a palette code;
	Figure 9.2, p. 203), None for a transparent one. Raises for a palette code the scene puts in no entry.
	//? That the word 0x0000 is transparent is #119's measurement, not a sentence read in the manual."""
	if word == 0:
		return None
	if word & sprites.RGB_MSB:
		return (word & 0x1F, (word >> 5) & 0x1F, (word >> 10) & 0x1F)
	pal = scene["sprite_palette"]
	dc = word & SPRITE_DC_MASK
	for i in range(0, len(pal), 2):
		if pal[i] == dc:
			c = pal[i + 1]
			return (c & 0x1F, (c >> 5) & 0x1F, (c >> 10) & 0x1F)
	raise ValueError("palette code 0x%03X has no colour in scene_sprite_palette" % dc)


def _nbg_pixel(scene, n, x, y):
	px = (x + scene["NBG%d_SCROLL_X" % n]) % PLANE_DOTS  # the four planes show the same page
	py = (y + scene["NBG%d_SCROLL_Y" % n]) % PLANE_DOTS
	mw, mh = scene["NBG%d_MAP_WIDTH" % n], scene["NBG%d_MAP_HEIGHT" % n]
	cx, cy = px // 8, py // 8
	e = scene["nbg%d_map" % n][(cy % mh) * mw + cx % mw]
	word = scene["nbg%d_cells" % n][e * 8 + py % 8]
	dot = (word >> (28 - 4 * (px % 8))) & 0xF  # leftmost dot in the top nibble
	if dot == 0:
		return None
	c = scene["nbg%d_palette" % n][dot]
	return (c & 0x1F, (c >> 5) & 0x1F, (c >> 10) & 0x1F)


def _under(scene, x, y):
	"""The highest-priority opaque plane pixel at (x, y), else the back colour, and its priority."""
	back = (scene["BACK_R"], scene["BACK_G"], scene["BACK_B"])
	best, best_prio = back, -1
	#? The order for equal priorities (sprite, then NBG0, then NBG1, VDP2 User's Manual, Table 11.1, p. 225)
	#? is unchecked by this scene, which has no ties.
	for n in (0, 1):
		prio = scene["NBG%d_PRIORITY" % n]
		if prio == 0 or prio <= best_prio:
			continue  # a layer at priority 0 is not shown
		p = _nbg_pixel(scene, n, x, y)
		if p is not None:
			best, best_prio = p, prio
	return best, best_prio


def frame(scene, fill=0):
	"""(rows, regions): TV_WIDTH x TV_HEIGHT pixels of 5-bit RGB, None where sprites.py leaves the frame
	buffer undecided; the regions in framecheck.py's form (rgb555, or allowed with atLeast)."""
	fb, fb_regions = sprites.framebuffer(scene, fill)
	sprite_prio = scene["SPRITE_PRIORITY"]
	rows = []
	for y in range(scene["TV_HEIGHT"]):
		row = []
		for x in range(scene["TV_WIDTH"]):
			under, under_prio = _under(scene, x, y)
			word = fb[y][x] if y < len(fb) and x < len(fb[y]) else 0
			if word is None:
				row.append(None)
				continue
			p = sprite_colour(scene, word) if sprite_prio else None
			row.append(p if p is not None and sprite_prio > under_prio else under)
		rows.append(row)
	regions = []
	for r in fb_regions:
		out = {"name": r["name"], "x": r["x"], "y": r["y"], "w": r["w"], "h": r["h"]}
		if "word" in r:
			out["rgb555"] = list(sprite_colour(scene, r["word"]))
		else:
			allowed = {sprite_colour(scene, w) for w in r["words"]}
			if r.get("under"):
				for yy in range(r["y"], r["y"] + r["h"]):
					for xx in range(r["x"], r["x"] + r["w"]):
						allowed.add(_under(scene, xx, yy)[0])
			allowed.discard(None)
			out["allowed"] = [list(c) for c in sorted(allowed)]
			if "at_least" in r:
				out["atLeast"] = {"rgb555": list(sprite_colour(scene, r["at_least"][0])), "count": r["at_least"][1]}
		regions.append(out)
	return rows, regions
