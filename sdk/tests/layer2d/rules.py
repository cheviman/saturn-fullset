# Name:         rules.py
# Description:  The 2D layer test's rules (#119). Reads the scene from scene.h and works out, from the
#               VDP1 and VDP2 rules alone, the VDP1 command list, the VDP2 registers, VRAM, colour RAM and
#               the frame a program drawing that scene must leave. It never looks at any emulator output.
# Version:      0.1.0
# Created:      21-11-2026
# Modified:     21-11-2026
# Author:       Sebastian Toyos

import re

# VDP1 User's Manual (ST-013-R3), command table: field offsets inside a 0x20-byte table.
CMD = {"CTRL": 0x00, "LINK": 0x02, "PMOD": 0x04, "COLR": 0x06, "SRCA": 0x08, "SIZE": 0x0A,
	"XA": 0x0C, "YA": 0x0E, "XB": 0x10, "YB": 0x12, "XC": 0x14, "YC": 0x16, "XD": 0x18,
	"YD": 0x1A, "GRDA": 0x1C}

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

# VDP1 User's Manual (ST-013-R3), command table: one table is 0x20 bytes.
TABLE_SIZE = 0x20
# VDP2 User's Manual (ST-058-R2), pattern name table: a page is 64x64 cells, so a 1x1-page plane of 8x8-dot
# cells is 512x512 dots.
PAGE_CELLS = 64
PLANE_DOTS = 512
PAGE_SIZE = 0x4000  # two-word pattern names, 1x1 cells: 64x64 cells * 4 bytes
CHAR_SIZE = 0x20   # a character number counts in 0x20 bytes

_DEFINE = re.compile(r"^\s*#define\s+SCENE_(\w+)\s+(0[xX][0-9A-Fa-f]+|\d+)\s*$")
_GUARD = re.compile(r"^\s*#define\s+SCENE_\w+\s*$")
_ANY_DEFINE = re.compile(r"^\s*#define\s+SCENE_")
_TABLE = re.compile(r"static\s+const\s+uint(?:16|32)_t\s+scene_(\w+)\s*\[\s*\]\s*=\s*\{([^}]*)\}\s*;", re.S)
_NUM = re.compile(r"0[xX][0-9A-Fa-f]+|\d+")
_TABLE_NAME = re.compile(r"scene_(\w+)\s*\[")


def _strip_comments(text):
	text = re.sub(r"/\*.*?\*/", "", text, flags=re.S)
	return re.sub(r"//[^\n]*", "", text)


def parse_scene(path):
	"""The SCENE_ defines and the scene_ tables of scene.h, after the scene's own consistency checks."""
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
	_consistency(scene)
	return scene


def _consistency(s):
	w, h = s["SPRITE0_WIDTH"], s["SPRITE0_HEIGHT"]
	if w % 8:
		raise ValueError("SPRITE0_WIDTH %d is not a multiple of 8" % w)
	if len(s["sprite0_char"]) != w * h:
		raise ValueError("sprite0_char has %d words, expected WIDTH*HEIGHT = %d" % (len(s["sprite0_char"]), w * h))
	for i, word in enumerate(s["sprite0_char"]):
		if word and not word & 0x8000:
			# a sprite pixel shows as RGB in mixed mode only with bit 15 set (SPCTL SPCLMD 1)
			raise ValueError("sprite0_char word %d is 0x%04X: bit 15 clear" % (i, word))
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


def memory_checks(scene):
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
	w, h = scene["SPRITE0_WIDTH"], scene["SPRITE0_HEIGHT"]
	v1(3, "sprite 0", "CTRL", scene["SPRITE0_HFLIP"] << 4 | scene["SPRITE0_VFLIP"] << 5, 0xF03F)  # Dir bits 5-4, Comm = 0
	v1(3, "sprite 0", "PMOD", 0x0080 | 5 << 3, 0x9FFF)  # ECD bit 7 = 1, SPD bit 6 = 0, colour mode bits 5-3 = 5, CC bits 2-0 = 0
	v1(3, "sprite 0", "SRCA", scene["SPRITE0_CHAR_VRAM"] // 8)  # CMDSRCA counts in 8 bytes
	v1(3, "sprite 0", "SIZE", (w // 8) << 8 | h, 0x3FFF)  # horizontal bits 13-8, vertical bits 7-0, in dots
	v1(3, "sprite 0", "XA", scene["SPRITE0_X"])  # 16-bit two's complement
	v1(3, "sprite 0", "YA", scene["SPRITE0_Y"])
	# CMDCOLR is not read in colour mode 5, CMDGRDA not without Gouraud
	v1(4, "end", "CTRL", 0x8000, 0x8000)  # END bit 15 = 1
	out.append(_blk("VDP1 VRAM sprite 0 character", "vdp1-vram", scene["SPRITE0_CHAR_VRAM"],
		b"".join(word.to_bytes(2, "big") for word in scene["sprite0_char"])))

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


def _sprite_pixel(scene, x, y):
	w, h = scene["SPRITE0_WIDTH"], scene["SPRITE0_HEIGHT"]
	sx = x - (scene["LOCAL_X"] + scene["SPRITE0_X"])
	sy = y - (scene["LOCAL_Y"] + scene["SPRITE0_Y"])
	if not (0 <= sx < w and 0 <= sy < h):
		return None
	if x > scene["SYSTEM_CLIP_X"] or y > scene["SYSTEM_CLIP_Y"]:
		return None  # user clipping is off (CLIP 0)
	if scene["SPRITE0_HFLIP"]:
		sx = w - 1 - sx
	if scene["SPRITE0_VFLIP"]:
		sy = h - 1 - sy
	word = scene["sprite0_char"][sy * w + sx]
	if word == 0x0000:
		return None  # SPD 0: 0x0000 is the transparent code
	return (word & 0x1F, (word >> 5) & 0x1F, (word >> 10) & 0x1F)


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


def frame(scene):
	"""TV_WIDTH x TV_HEIGHT pixels of 5-bit RGB: the highest priority opaque layer, else the back colour."""
	back = (scene["BACK_R"], scene["BACK_G"], scene["BACK_B"])
	#? The order for equal priorities (sprite, then NBG0, then NBG1, from the VDP2 manual's priority
	#? section) is unchecked by this scene, which has no ties.
	layers = ((0, scene["SPRITE_PRIORITY"]), (1, scene["NBG0_PRIORITY"]), (2, scene["NBG1_PRIORITY"]))
	rows = []
	for y in range(scene["TV_HEIGHT"]):
		row = []
		for x in range(scene["TV_WIDTH"]):
			best, best_prio = back, -1
			for order, prio in layers:
				if prio == 0:
					continue  # a layer at priority 0 is not shown
				if prio <= best_prio:
					continue
				p = _sprite_pixel(scene, x, y) if order == 0 else _nbg_pixel(scene, order - 1, x, y)
				if p is not None:
					best, best_prio = p, prio
			row.append(best)
		rows.append(row)
	return rows
