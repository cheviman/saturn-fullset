# Name:         planes_rules.py
# Description:  The scroll planes test's rules (#122). Reads the scene from scenes.h and works out, from the
#               VDP2 manual's rules alone, the VDP2 registers, VRAM, colour RAM and the frame a program
#               placing that scene's planes must leave; it never looks at any emulator output.
# Version:      0.2.0
# Created:      23-11-2026
# Modified:     28-12-2026 (0.2.0: planes of two pages across, #1143); 29-11-2026
# Author:       Sebastian Toyos

import os
import sys

sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from chipcheck import read_scene
import plane_banks

# VDP2 User's Manual (ST-058-R2), register map: byte offsets in the 0x200-byte register area.
REG = {
	"TVMD": 0x00, "RAMCTL": 0x0E,
	"CYCA0L": 0x10, "CYCA0U": 0x12, "CYCA1L": 0x14, "CYCA1U": 0x16,
	"CYCB0L": 0x18, "CYCB0U": 0x1A, "CYCB1L": 0x1C, "CYCB1U": 0x1E,
	"BGON": 0x20, "CHCTLA": 0x28, "CHCTLB": 0x2A, "BMPNA": 0x2C,
	"PNCN0": 0x30, "PNCN1": 0x32, "PNCN2": 0x34, "PNCN3": 0x36,
	"PLSZ": 0x3A, "MPOFN": 0x3C,
	"MPABN0": 0x40, "MPCDN0": 0x42, "MPABN1": 0x44, "MPCDN1": 0x46,
	"MPABN2": 0x48, "MPCDN2": 0x4A, "MPABN3": 0x4C, "MPCDN3": 0x4E,
	"SCXIN0": 0x70, "SCXDN0": 0x72, "SCYIN0": 0x74, "SCYDN0": 0x76,
	"ZMXIN0": 0x78, "ZMXDN0": 0x7A, "ZMYIN0": 0x7C, "ZMYDN0": 0x7E,
	"SCXIN1": 0x80, "SCXDN1": 0x82, "SCYIN1": 0x84, "SCYDN1": 0x86,
	"ZMXIN1": 0x88, "ZMXDN1": 0x8A, "ZMYIN1": 0x8C, "ZMYDN1": 0x8E,
	"SCXN2": 0x90, "SCYN2": 0x92, "SCXN3": 0x94, "SCYN3": 0x96,
	"CRAOFA": 0xE4, "PRINA": 0xF8, "PRINB": 0xFA,
	# #125: MZCTL, ZMCTL, SCRCTL, VCSTA, LSTA0, LSTA1.
	"MZCTL": 0x22, "ZMCTL": 0x98, "SCRCTL": 0x9A, "VCSTAU": 0x9C, "VCSTAL": 0x9E,
	"LSTA0U": 0xA0, "LSTA0L": 0xA2, "LSTA1U": 0xA4, "LSTA1L": 0xA6,
}

# #125. A line scroll table's fields and a vertical cell scroll value (Figures 5.4 and 5.7, pp. 132-135): a scroll,
# 11 integer bits and 8 of fraction; an increment, 3 and 8; as 16.16 words. A column is 8 dots (p. 134), a table
# line's room in the layer three fields (scroll_plane.h). The bank of the line scroll tables: the test's config.
LINE_SCROLL_MASK = 0x07FFFF00
LINE_ZOOM_MASK = 0x0007FF00
COLUMN_DOTS = 8
LINE_ROOM = 12
LINES_BANK = 3
# ZMCTL (p. 129): NBG0 bits 1-0, NBG1 9-8; 01 up to 1/2, 10 up to 1/4.
ZMCTL_CODE = {1: 0, 2: 1, 4: 2}
# #1143: PLSZ NxPLSZ 01 is 2 H pages x 1 V page (p. 79); VDP2's high resolutions are HRESO 010B and 011B (p. 16).
PLSZ_WIDE = 1
PAGES_WIDE = 2
HRESO_HIRES = 2
# TVMD LSMD (bits 7-6, p. 16) by the scene's interlace (0 none, 1 single-density, 2 double-density).
LSMD = {0: 0, 1: 2, 2: 3}

# VDP2 User's Manual (ST-058-R2), cycle pattern registers: lower and upper half of each bank's 8 slots.
CYC = {"A0": ("CYCA0L", "CYCA0U"), "A1": ("CYCA1L", "CYCA1U"),
	"B0": ("CYCB0L", "CYCB0U"), "B1": ("CYCB1L", "CYCB1U")}

# VDP2 User's Manual (ST-058-R2), Table 4.1 (p. 53): the bits per dot by colour count.
COLOURS_BITS = {16: 4, 256: 8, 2048: 16, 32768: 16, 16770000: 32}
# VDP2 User's Manual (ST-058-R2), Table 4.1 (p. 53): the palette entries per palette by colour count (0 for
# RGB, which has no palette).
COLOURS_PAL_SIZE = {16: 16, 256: 256, 2048: 2048, 32768: 0, 16770000: 0}
# VDP2 User's Manual (ST-058-R2), Figure 4.7 (p. 59): a 16x16 tile is 2 x 2 cells of 8x8 dots.
TILE_DOTS_SMALL = 8
TILE_DOTS_BIG = 16
# VDP2 User's Manual (ST-058-R2), Figure 4.8 (p. 65): a page is 64 x 64 cells.
PAGE_CELLS = 64
# VDP2 User's Manual (ST-058-R2), Figure 4.7 (p. 59): a page of 16x16 tiles is 32 x 32.
PAGE_TILES_BIG = 32
# VDP2 User's Manual (ST-058-R2), Table 4.2 (p. 53): a character number counts in 0x20 bytes.
CHAR_SIZE = 0x20
# VDP2 User's Manual (ST-058-R2), Table 4.9 (p. 93): the bit map sizes, in the order the layer tries them.
BITMAP_SIZES = ((512, 256), (512, 512), (1024, 256), (1024, 512))
# VDP2 User's Manual (ST-058-R2), Table 4.9 (p. 93): the bit map size codes in NxBMSZ.
BITMAP_SIZE_CODES = {(512, 256): 0, (512, 512): 1, (1024, 256): 2, (1024, 512): 3}
# VDP2 User's Manual (ST-058-R2), Table 4.11 (p. 97): a bit map's boundary is 20000H.
BITMAP_BANK_SIZE = 0x20000
# VDP2 User's Manual (ST-058-R2), p. 217: the colour RAM address offset counts in 256 entries (bits 10-8 of the
# colour RAM address, Figure 10.2, p. 214).
CRAM_BLOCK = 256
# #309. VDP2 User's Manual (ST-058-R2), 3.4 (p. 43) and Figure 3.10 (p. 44): the entries of each colour RAM mode
# (RAMCTL CRMD, p. 45) and their bytes; mode 2 holds 32-bit colours, 8 bits a channel (Figure 3.9).
CRAM_ENTRIES = {0: 1024, 1: 2048, 2: 1024}
CRAM_ENTRY_BYTES = {0: 2, 1: 2, 2: 4}
CRAM_MODE_RGB888 = 2
# CRAOFA's bits p. 217 names no field for: 15, 11, 7 and 3.
CRAOFA_UNNAMED = 0x8888
# What the colour RAM check compares: RGB555's 15 bits, mode 2's 24 colour bits. The colour calculation bit (15,
# 31) is left out as before, and mode 2's bits 30-24 are Figure 3.9's ignored bits (its shading our copy lost, //?).
CRAM_ENTRY_MASK = {0: 0x7FFF, 1: 0x7FFF, 2: 0x00FFFFFF}
# VDP2 User's Manual (ST-058-R2), Table 4.6 (p. 70): the colour count codes in NxCHCN.
COLOUR_CODES = {16: 0, 256: 1, 2048: 2, 32768: 3, 16770000: 4}
# scenes.h names the colours by their CHCN code (CHCTLA/CHCTLB, pp. 59-61).
COLOURS_OF_CODE = {v: k for k, v in COLOUR_CODES.items()}

# The flags that force two-word pattern names (Figure 4.9, p. 69): special priority and special colour.
FLAGS_TWO_WORDS = 0x0C


def parse_scenes(path):
	"""The SCENE_ defines and the scene_ tables of scenes.h (chipcheck.read_scene), after the scene's own
	consistency checks."""
	scene = read_scene(path)
	_consistency(scene)
	return scene


def lines_users(pls):
	"""The screens with a line scroll table (#125): NBG0 and NBG1 alone take one."""
	return [k for k in (0, 1) if pls[k] is not None and pls[k]["lines"] is not None]


def kept(scene, n, pls):
	"""The bytes the plan of scene n leaves at each bank's end (#179): the ones main.c gives the layer as
	kept, B1's alone, and under them, in the lines bank, the line scroll tables (#125)."""
	out = [0] * plane_banks.BANKS
	out[plane_banks.BANKS - 1] = scene.get("S%d_RESERVED_B1" % n, 0)
	out[LINES_BANK] += len(lines_users(pls)) * tv_height(scene, n) * LINE_ROOM
	return tuple(out)


def _scene_count(scene):
	"""The number of scenes: SCENE_COUNT if present, else the highest S<n> with a KIND plus one."""
	if "COUNT" in scene:
		return scene["COUNT"]
	best = 0
	for key in scene:
		if key.startswith("S") and key.endswith("_KIND"):
			try:
				n = int(key[len("S"):-len("_KIND")])
				if n + 1 > best:
					best = n + 1
			except ValueError:
				pass
	return best


def _consistency(scene):
	count = _scene_count(scene)
	for n in range(count):
		for k in range(4):
			prefix = "S%d_NBG%d_" % (n, k)
			kind = scene.get(prefix + "KIND")
			if kind is None:
				continue
			if kind == 0:
				continue
			colours = COLOURS_OF_CODE[scene[prefix + "COLOURS"]]
			if colours not in COLOURS_BITS:
				raise ValueError("scene S%d NBG%d: COLOURS %d is not a colour count" % (n, k, colours))
			bits = COLOURS_BITS[colours]
			if kind == 1:
				big = scene[prefix + "BIG"]
				tile_count = scene[prefix + "TILE_COUNT"]
				map_w = scene[prefix + "MAP_WIDTH"]
				map_h = scene[prefix + "MAP_HEIGHT"]
				tile_dots = TILE_DOTS_BIG if big else TILE_DOTS_SMALL
				cells_per_tile = (tile_dots // 8) * (tile_dots // 8)
				words_per_tile = cells_per_tile * 64 * bits // 32
				tiles = scene.get("s%d_nbg%d_tiles" % (n, k))
				if tiles is None:
					raise ValueError("scene S%d NBG%d: missing tiles table" % (n, k))
				in_table = scene.get(prefix + "TILE_REPEAT", 0) or tile_count
				if len(tiles) != in_table * words_per_tile:
					raise ValueError("scene S%d NBG%d: tiles has %d words, expected %d"
						% (n, k, len(tiles), in_table * words_per_tile))
				cells = scene.get("s%d_nbg%d_cells" % (n, k))
				if cells is None:
					raise ValueError("scene S%d NBG%d: missing cells table" % (n, k))
				if not cells:
					raise ValueError("scene S%d NBG%d: cells is empty" % (n, k))
				for i, c in enumerate(cells):
					tile = c & 0xFFFF
					if tile >= tile_count:
						raise ValueError("scene S%d NBG%d: cells entry %d has tile %d, not below %d"
							% (n, k, i, tile, tile_count))
					pal = (c >> 16) & 0xFF
					pal_count = scene[prefix + "PALETTE_COUNT"]
					if colours in (16, 256, 2048) and pal_count and pal >= pal_count:
						raise ValueError("scene S%d NBG%d: cells entry %d has palette %d, not below %d"
							% (n, k, i, pal, pal_count))
			elif kind == 2:
				if k >= 2:
					raise ValueError("scene S%d NBG%d: a bit map on NBG%d (CHCTLA NxBMEN, p. 59)" % (n, k, k))
				pic_w = scene[prefix + "PICTURE_WIDTH"]
				pic_h = scene[prefix + "PICTURE_HEIGHT"]
				if pic_w % 8:
					raise ValueError("scene S%d NBG%d: PICTURE_WIDTH %d is not a multiple of 8" % (n, k, pic_w))
				pic = scene.get("s%d_nbg%d_picture" % (n, k))
				if pic is None:
					raise ValueError("scene S%d NBG%d: missing picture table" % (n, k))
				words_per_row = pic_w * bits // 32
				if len(pic) != pic_h * words_per_row:
					raise ValueError("scene S%d NBG%d: picture has %d words, expected %d"
						% (n, k, len(pic), pic_h * words_per_row))
			else:
				raise ValueError("scene S%d NBG%d: KIND %d is not 0, 1 or 2" % (n, k, kind))
			pal_count = scene[prefix + "PALETTE_COUNT"]
			mode = scene.get("S%d_CRAM_MODE" % n)
			if mode not in CRAM_ENTRIES:
				raise ValueError("scene S%d: CRAM_MODE %r is not 0, 1 or 2" % (n, mode))
			# #309: in modes 0 and 2, 2048 colours are 1024 (Table 4.1's note, p. 53), which the layer refuses.
			if colours == 2048 and mode != 1:
				raise ValueError("scene S%d NBG%d: 2048 colours in colour RAM mode %d" % (n, k, mode))
			if colours in (16, 256, 2048) and pal_count:
				pal_size = COLOURS_PAL_SIZE[colours]
				pals = scene.get("s%d_nbg%d_palettes" % (n, k))
				if pals is None:
					raise ValueError("scene S%d NBG%d: missing palettes table" % (n, k))
				if len(pals) != pal_count * pal_size:
					raise ValueError("scene S%d NBG%d: palettes has %d words, expected %d"
						% (n, k, len(pals), pal_count * pal_size))
				if any(w >> (8 * CRAM_ENTRY_BYTES[mode]) for w in pals):
					raise ValueError("scene S%d NBG%d: a palette word wider than colour RAM mode %d's entries"
						% (n, k, mode))
			if k >= 2:
				if scene[prefix + "SCROLL_X"] & 0xFFFF:
					raise ValueError("scene S%d NBG%d: SCROLL_X has a fraction on NBG%d" % (n, k, k))
				if scene[prefix + "SCROLL_Y"] & 0xFFFF:
					raise ValueError("scene S%d NBG%d: SCROLL_Y has a fraction on NBG%d" % (n, k, k))


def planes(scene, n):
	"""The scene's planes for screen n: a list of 4, None for a screen whose KIND is 0."""
	out = []
	for k in range(4):
		prefix = "S%d_NBG%d_" % (n, k)
		kind = scene.get(prefix + "KIND")
		if kind is None or kind == 0:
			out.append(None)
			continue
		colours = COLOURS_OF_CODE[scene[prefix + "COLOURS"]]
		bits = COLOURS_BITS[colours]
		p = {
			"kind": "cells" if kind == 1 else "bitmap",
			"colours": colours,
			"bits": bits,
			"priority": scene[prefix + "PRIORITY"],
			"opaque": bool(scene[prefix + "OPAQUE"]),
			"pn_bank": None if scene[prefix + "PN_BANK"] == 255 else scene[prefix + "PN_BANK"],
			"cg_bank": None if scene[prefix + "CG_BANK"] == 255 else scene[prefix + "CG_BANK"],
			"scroll_x": scene[prefix + "SCROLL_X"],
			"scroll_y": scene[prefix + "SCROLL_Y"],
			"palette_count": scene[prefix + "PALETTE_COUNT"],
			"palette_size": COLOURS_PAL_SIZE[colours],
			"palettes": list(scene.get("s%d_nbg%d_palettes" % (n, k), [])),
			# #309: the colour RAM mode the palettes are in.
			"cram_mode": scene["S%d_CRAM_MODE" % n],
		}
		# #125: the reduction, the fixed increments, the line scroll table and the vertical cell scroll values.
		p["reduction"] = max(1, scene.get(prefix + "REDUCTION", 0))
		p["zoom_x"] = scene.get(prefix + "ZOOM_X", 65536)
		p["zoom_y"] = scene.get(prefix + "ZOOM_Y", 65536)
		p["lines"] = None
		if scene.get(prefix + "LINES", 0):
			t = "s%d_nbg%d_lines_" % (n, k)
			p["lines"] = {"interval": scene[prefix + "LINES_INTERVAL"], "count": scene[prefix + "LINES_COUNT"],
				"x": scene.get(t + "x"), "y": scene.get(t + "y"), "zoom": scene.get(t + "zoom")}
		p["columns"] = scene.get("s%d_nbg%d_columns" % (n, k)) if scene.get(prefix + "COLUMNS", 0) else None
		if kind == 1:
			p["big"] = bool(scene[prefix + "BIG"])
			p["tile_dots"] = TILE_DOTS_BIG if p["big"] else TILE_DOTS_SMALL
			p["tile_count"] = scene[prefix + "TILE_COUNT"]
			p["map_w"] = scene[prefix + "MAP_WIDTH"]
			p["map_h"] = scene[prefix + "MAP_HEIGHT"]
			p["step_x"] = scene[prefix + "MAP_STEP_X"]
			p["step_y"] = scene[prefix + "MAP_STEP_Y"]
			p["tiles"] = list(scene["s%d_nbg%d_tiles" % (n, k)])
			p["cells"] = list(scene["s%d_nbg%d_cells" % (n, k)])
			# #1143: the tiles the program writes are the table's repeated; a tile a place of the map; the boxes of
			# the map changed after the path (column, row, width, height).
			p["tile_repeat"] = scene.get(prefix + "TILE_REPEAT", 0)
			p["by_place"] = bool(scene.get(prefix + "TILE_BY_PLACE", 0))
			count = scene.get(prefix + "UPDATE_COUNT", 0)
			boxes = scene.get("s%d_nbg%d_updates" % (n, k), [])
			p["updates"] = [tuple(boxes[4 * i:4 * i + 4]) for i in range(count)]
			p["picture"] = None
			p["picture_w"] = 0
			p["picture_h"] = 0
		else:
			p["big"] = False
			p["tile_dots"] = 0
			p["tile_count"] = 0
			p["map_w"] = 0
			p["map_h"] = 0
			p["step_x"] = 0
			p["step_y"] = 0
			p["tiles"] = []
			p["cells"] = []
			p["picture"] = list(scene["s%d_nbg%d_picture" % (n, k)])
			p["picture_w"] = scene[prefix + "PICTURE_WIDTH"]
			p["picture_h"] = scene[prefix + "PICTURE_HEIGHT"]
		out.append(p)
	return out


def map_entry(p, x, y):
	"""The plane_cell_t of map tile (x, y), any integers (the map repeats past its edges)."""
	x, y = x % p["map_w"], y % p["map_h"]
	cell = p["cells"][(x * p["step_x"] + y * p["step_y"]) % len(p["cells"])]
	if p.get("by_place"):
		cell = (cell & ~0xFFFF) | (y * p["map_w"] + x)
	for column, row, width, height in p.get("updates", []):
		# #1143: main.c's change of a box's entries: the next palette and the horizontal flip toggled.
		if column <= x < column + width and row <= y < row + height:
			palette = (((cell >> 16) & 0xFF) + 1) % p["palette_count"]
			cell = (cell & 0xFF00FFFF) | (palette << 16)
			cell ^= 0x01 << 24
	return cell


def plane_tiles(p):
	"""The plane's tile set's words as VRAM holds them: the table, repeated to the plane's tile_count (#1143)."""
	if not p.get("tile_repeat"):
		return p["tiles"]
	words = len(p["tiles"]) // p["tile_repeat"]
	return [w for t in range(p["tile_count"]) for w in p["tiles"][(t % p["tile_repeat"]) * words:][:words]]


def pages_across(scene, n, p):
	"""#1143: the pages across the plane: two where the screen is wider than one page's window and the map doesn't
	fill its page (a side dividing it), so the plane streams it."""
	td = p["tile_dots"]
	page = PAGE_TILES_BIG if p["big"] else PAGE_CELLS
	whole = page % p["map_w"] == 0 and page % p["map_h"] == 0
	return PAGES_WIDE if not whole and tv_width(scene, n) // td + 1 > page else 1


def names_bytes(scene, n, p, two_words):
	"""The bytes of a cell plane's pattern names: its pages."""
	page = PAGE_TILES_BIG if p["big"] else PAGE_CELLS
	return page * page * (4 if two_words else 2) * pages_across(scene, n, p)


def cg_bytes(p, align):
	"""The bytes the plan counts for a tile set (#1067): one larger than a bank rounded up to `align`, the largest
	page's boundary (4000H) or the largest plane of names' (#1143)."""
	size = p["tile_count"] * ((p["tile_dots"] // 8) ** 2) * 64 * p["bits"] // 8
	return size if size <= plane_banks.BANK_SIZE else (size + align - 1) // align * align


def names_align(scene, n, pls, two_words):
	return max([0x4000] + [names_bytes(scene, n, p, two_words[k]) for k, p in enumerate(pls)
		if p is not None and p["kind"] == "cells"])


def bitmap_size(p):
	"""The smallest bit map (Table 4.9, p. 93) that holds the picture: (width, height)."""
	for w, h in BITMAP_SIZES:
		if p["picture_w"] <= w and p["picture_h"] <= h:
			return (w, h)
	raise ValueError("picture %dx%d does not fit in any bit map" % (p["picture_w"], p["picture_h"]))


def one_word_allowed(p):
	"""The map part of the one-word condition (Figure 4.10, pp. 71-73): no entry asks for the special
	priority or colour calculation bit, and at 16 colours every entry's palette number shares bits 6-4."""
	if p["kind"] != "cells":
		return False
	if any((c >> 24) & FLAGS_TWO_WORDS for c in p["cells"]):
		return False
	if p["colours"] == 16:
		top = None
		for c in p["cells"]:
			bits = ((c >> 16) & 0xFF) >> 4
			if top is None:
				top = bits
			elif bits != top:
				return False
	return True


def chars_share(p, first_char, tile_bytes):
	"""The character part of the one-word condition (Figure 4.10, pp. 71-73): every tile's character number
	shares the bits the supplement holds (14-10 for 8x8, 14-12 and 1-0 for 16x16)."""
	if p["kind"] != "cells":
		return False
	if p["big"]:
		mask = 0x7003
		top = first_char & mask
		for t in range(1, p["tile_count"]):
			c = first_char + t * tile_bytes // CHAR_SIZE
			if (c & mask) != top:
				return False
	else:
		mask = 0x7C00
		top = first_char & mask
		for t in range(1, p["tile_count"]):
			c = first_char + t * tile_bytes // CHAR_SIZE
			if (c & mask) != top:
				return False
	return True


def layout(scene, n):
	"""The planes' placement: the plane_banks plan and, per screen, the VRAM addresses, the word count and
	the window. The word size is decided in rounds (the layer's rule): round 0 takes one word for every cell
	plane whose map allows it without the character condition, two words for the others; each round makes the
	plane_banks plan, places everything, and looks for the first one-word plane whose characters don't share
	the supplement bits; that plane goes to two words and the next round runs; when none, that is the layout."""
	pls = planes(scene, n)

	# The word count per cell screen, round 0.
	two_words = [False] * 4
	for k in range(4):
		p = pls[k]
		if p is not None and p["kind"] == "cells" and not one_word_allowed(p):
			two_words[k] = True

	while True:
		# Build the plane_banks screens at the current word count.
		sc_screens = []
		for k in range(4):
			p = pls[k]
			if p is None:
				sc_screens.append(plane_banks.OFF)
				continue
			if p["kind"] == "cells":
				tile_dots = p["tile_dots"]
				cells_per_tile = (tile_dots // 8) ** 2
				page_size = names_bytes(scene, n, p, two_words[k])
				cg_size = cg_bytes(p, names_align(scene, n, pls, two_words))
				sc_screens.append(plane_banks.screen(
					on=True, colours=p["colours"], reduction=p["reduction"], vcs=p["columns"] is not None,
					pn_size=page_size, cg_size=cg_size,
					pn_bank=p["pn_bank"], cg_bank=p["cg_bank"]))
			else:
				bw, bh = bitmap_size(p)
				# Its own bytes: plane_banks starts a bit map at its bank's start, one a bank (#214).
				cg_size = bw * bh * p["bits"] // 8
				sc_screens.append(plane_banks.screen(
					on=True, bitmap=True, colours=p["colours"], reduction=p["reduction"],
					pn_size=0, cg_size=cg_size,
					pn_bank=p["pn_bank"], cg_bank=p["cg_bank"]))
		sc = plane_banks.screens(sc_screens, hires=scene.get("S%d_HRESO" % n, 0) >= HRESO_HIRES,
			vcs_size=columns_bytes(scene, n, pls), cpu_banks=cpu_banks(scene, n), reserved=kept(scene, n, pls))
		plan = plane_banks.plan_for(sc)
		if plan is None:
			raise ValueError("scene S%d: no bank plan for the planes" % n)

		# Place the data in each bank from its start (spec.md): a bit map alone; else pattern name tables
		# by page bytes larger first then screen, then tile sets by screen. Record each item's offset before
		# advancing the bank's running offset.
		bank_off = [0] * plane_banks.BANKS
		pn_addr = [None] * 4
		cg_addr = [None] * 4

		# Bit maps and tile sets larger than a bank (#1067) first, each from its bank's start (Table 4.11, p. 97); the
		# rest of its last bank follows it, and one larger than a bank takes each bank after it from that bank's start.
		align = names_align(scene, n, pls, two_words)
		for k in range(4):
			p = pls[k]
			if p is None:
				continue
			if p["kind"] == "bitmap":
				bw, bh = bitmap_size(p)
				bm_bytes = bw * bh * p["bits"] // 8
			elif cg_bytes(p, align) > plane_banks.BANK_SIZE:
				bm_bytes = cg_bytes(p, align)
			else:
				continue
			b = plan["bank"][("cg", k)]
			cg_addr[k] = b * plane_banks.BANK_SIZE + bank_off[b]
			left = bm_bytes
			while left > 0:
				part = min(left, plane_banks.BANK_SIZE)
				bank_off[b] += part
				left -= part
				b += 1

		# Pattern name tables: by page bytes, larger first, then by screen.
		pn_items = []
		for k in range(4):
			p = pls[k]
			if p is None or p["kind"] != "cells":
				continue
			pn_items.append((names_bytes(scene, n, p, two_words[k]), k))
		pn_items.sort(key=lambda x: (-x[0], x[1]))
		for page_size, k in pn_items:
			b = plan["bank"][("pn", k)]
			pn_addr[k] = b * plane_banks.BANK_SIZE + bank_off[b]
			bank_off[b] += page_size

		# Tile sets: by screen.
		for k in range(4):
			p = pls[k]
			if p is None or p["kind"] != "cells" or cg_addr[k] is not None:
				continue
			cg_size = cg_bytes(p, align)
			b = plan["bank"][("cg", k)]
			cg_addr[k] = b * plane_banks.BANK_SIZE + bank_off[b]
			bank_off[b] += cg_size

		# The per-screen layout dict; check the character condition for one-word planes.
		nbg = []
		changed = False
		for k in range(4):
			p = pls[k]
			if p is None:
				nbg.append(None)
				continue
			if p["kind"] == "cells":
				tile_dots = p["tile_dots"]
				cells_per_tile = (tile_dots // 8) ** 2
				tile_bytes = cells_per_tile * 64 * p["bits"] // 8
				page_tiles = PAGE_TILES_BIG if p["big"] else PAGE_CELLS
				word_bytes = 4 if two_words[k] else 2
				pages = pages_across(scene, n, p)
				page_size = page_tiles * page_tiles * word_bytes
				first_char = cg_addr[k] // CHAR_SIZE
				screen_tiles_x = tv_width(scene, n) // tile_dots + 1
				screen_tiles_y = tv_height(scene, n) // tile_dots + 1
				margin_x = max(0, (page_tiles * pages - screen_tiles_x) // 2)
				margin_y = max(0, (page_tiles - screen_tiles_y) // 2)
				cram_region = _cram_region(pls, k)
				d = {
					"pn_vram": pn_addr[k], "cg_vram": cg_addr[k], "cram_region": cram_region,
					"two_words": two_words[k], "page_tiles": page_tiles, "page_size": page_size, "pages": pages,
					"tile_bytes": tile_bytes, "first_char": first_char,
					"margin_x": margin_x, "margin_y": margin_y,
					"bitmap_w": None, "bitmap_h": None,
				}
				# The character condition: if one-word and characters don't share, go to two words.
				if not two_words[k] and not chars_share(p, first_char, tile_bytes):
					two_words[k] = True
					changed = True
				nbg.append(d)
			else:
				bw, bh = bitmap_size(p)
				cram_region = _cram_region(pls, k)
				nbg.append({
					"pn_vram": None, "cg_vram": cg_addr[k], "cram_region": cram_region,
					"two_words": False, "page_tiles": None, "page_size": 0,
					"tile_bytes": 0, "first_char": 0,
					"margin_x": 0, "margin_y": 0,
					"bitmap_w": bw, "bitmap_h": bh,
				})
		if not changed:
			# #125: the vertical cell scroll table after the tile sets in its bank; the line scroll tables at the
			# end of the lines bank, under its reserved bytes, NBG0's then NBG1's (scroll_plane.h).
			columns_vram = None
			if columns_bytes(scene, n, pls):
				b = plan["bank"][("vcs", None)]
				columns_vram = b * plane_banks.BANK_SIZE + bank_off[b]
			lines_vram = [None, None]
			users = lines_users(pls)
			at = (LINES_BANK + 1) * plane_banks.BANK_SIZE - scene.get("S%d_RESERVED_B1" % n, 0) - \
				len(users) * tv_height(scene, n) * LINE_ROOM
			for k in users:
				lines_vram[k] = at
				at += tv_height(scene, n) * LINE_ROOM
			return {"plan": plan, "nbg": nbg, "columns_vram": columns_vram, "lines_vram": lines_vram}


def tv_height(scene, n):
	"""The scene's display lines: 448 in double-density interlace (#125), else the file's TV_HEIGHT."""
	return scene.get("S%d_TV_HEIGHT" % n, scene["TV_HEIGHT"])


def interlace(scene, n):
	return scene.get("S%d_INTERLACE" % n, 0)


def tv_width(scene, n):
	"""The scene's screen dots across: 640 or 704 in the high resolutions (#1143), else the file's TV_WIDTH."""
	return scene.get("S%d_TV_WIDTH" % n, scene["TV_WIDTH"])


def cpu_banks(scene, n):
	mask = scene.get("S%d_CPU_BANKS" % n, 0)
	return tuple(b for b in range(plane_banks.BANKS) if mask & (1 << b))


def columns(scene, n):
	"""Vertical cell scroll columns: a cell of 8 dots each, width / 8 + 1 (scroll_plane.h)."""
	return tv_width(scene, n) // COLUMN_DOTS + 1


def columns_bytes(scene, n, pls):
	users = [k for k in (0, 1) if pls[k] is not None and pls[k]["columns"] is not None]
	return len(users) * columns(scene, n) * 4


def line_period(scene, n, p):
	"""Display lines a line scroll table line covers (NxLSS, p. 137): 1 << interval, twice that in single-density
	interlace."""
	return (2 if interlace(scene, n) == 1 else 1) << p["lines"]["interval"]


def lines_words(p):
	"""The line scroll table's 32-bit words, its fields in the order of Figure 5.5 (p. 133)."""
	ls = p["lines"]
	out = []
	for i in range(ls["count"]):
		if ls["x"] is not None:
			out.append(ls["x"][i] & LINE_SCROLL_MASK)
		if ls["y"] is not None:
			out.append(ls["y"][i] & LINE_SCROLL_MASK)
		if ls["zoom"] is not None:
			out.append(ls["zoom"][i] & LINE_ZOOM_MASK)
	return out


def columns_words(scene, n, pls):
	"""The vertical cell scroll table's words: a column's NBG0 value then NBG1's when both take it."""
	users = [k for k in (0, 1) if pls[k] is not None and pls[k]["columns"] is not None]
	return [pls[k]["columns"][c] & LINE_SCROLL_MASK for c in range(columns(scene, n)) for k in users]


def _cram_region(pls, k):
	"""The colour RAM region's first entry for screen k, by screen order from 0, each at the next multiple
	of CRAM_BLOCK (p. 217); None for a plane without palettes (RGB)."""
	if not pls[k]["palette_count"]:
		return None
	off = 0
	for kk in range(k):
		p = pls[kk]
		if p is None or not p["palette_count"]:
			continue
		off = (off + p["palette_count"] * p["palette_size"] + CRAM_BLOCK - 1) // CRAM_BLOCK * CRAM_BLOCK
	return off


# VDP2 VRAM is 4 Mbit, 512 KB (p. 28): of the map number's bits Table 4.8 (p. 84) uses, its note leaves out the
# most significant one then, so a page's map number has the bits below 80000H / the page's bytes.
VRAM_BYTES = 0x80000


def _map_bits(page_size):
	"""The mask of the map number bits that address the 512 KB VRAM, for pages of page_size bytes."""
	return VRAM_BYTES // page_size - 1


def pattern_name(p, lay, cell):
	"""The pattern name word (16 bits for one word, 32 for two) of the map entry (Figure 4.9, p. 69;
	Figure 4.10, pp. 71-73)."""
	if p["kind"] != "cells":
		raise ValueError("no pattern name for a bit map")
	tile = cell & 0xFFFF
	pal = (cell >> 16) & 0xFF
	flags = (cell >> 24) & 0xFF
	flip_h = bool(flags & 0x01)
	flip_v = bool(flags & 0x02)
	char = lay["first_char"] + tile * lay["tile_bytes"] // CHAR_SIZE
	if lay["two_words"]:
		# Two words (Figure 4.9, p. 69): 32-bit value = V<<31 | H<<30 | PR<<29 | CC<<28 | palette<<16 | char.
		if p["colours"] == 16:
			pal7 = pal & 0x7F
		elif p["colours"] == 256:
			pal7 = (pal << 4) & 0x7F
		else:
			pal7 = 0
		return (int(flip_v) << 31 | int(flip_h) << 30 | int(bool(flags & 0x04)) << 29 | int(bool(flags & 0x08)) << 28 |
			pal7 << 16 | (char & 0x7FFF))
	# One word (mode 0, Figure 4.10, pp. 71-73).
	if p["colours"] == 16:
		pal_part = (pal & 0x0F) << 12
	else:
		# 256: palette bits 6-4 (the index); 2048/RGB: 0.
		if p["colours"] == 256:
			pal_part = ((pal << 4) & 0x70) >> 4 << 12
		else:
			pal_part = 0
	flip_v_bit = int(flip_v) << 11
	flip_h_bit = int(flip_h) << 10
	if p["big"]:
		# character bits 11-2 in bits 9-0; bits 14-12 and 1-0 are the supplement's
		char_part = (char >> 2) & 0x03FF
	else:
		char_part = char & 0x03FF
	return (pal_part | flip_v_bit | flip_h_bit | char_part) & 0xFFFF


def pncn(p, lay):
	"""The PNCN register's (value, mask) for the screen (p. 77)."""
	if p["kind"] != "cells":
		return (0, 0)
	if lay["two_words"]:
		# PNB bit 15 = 0, the rest not checked.
		return (0, 0x8000)
	# One word: PNB bit 15 = 1, CNSM bit 14 = 0, PR/CC bits 9-8 = 0.
	val = 0x8000
	mask = 0xC3FF
	if p["colours"] == 16:
		# Bits 7-5: the palette bits 6-4 shared by all entries.
		top = ((p["cells"][0] >> 16) & 0xFF) >> 4
		val |= (top & 0x7) << 5
		mask |= 0x00E0
	if p["big"]:
		# Bits 4-0: character bits 14-12 in 4-2, 1-0 in 1-0.
		top = (lay["first_char"] >> 12) & 0x7
		val |= (top & 0x7) << 2 | (lay["first_char"] & 0x3)
	else:
		# Bits 4-0: character bits 14-10.
		top = (lay["first_char"] >> 10) & 0x1F
		val |= top & 0x1F
	return (val, mask)


def page_bytes(scene, n, k):
	"""The bytes of screen k's page at the final scroll (spec.md: window, margins), big-endian words, page
	tile (px, py) at (py * page_tiles + px) * word bytes."""
	pls = planes(scene, n)
	p = pls[k]
	if p is None or p["kind"] != "cells":
		return None
	lay = layout(scene, n)["nbg"][k]
	page_tiles = lay["page_tiles"]
	word_bytes = 4 if lay["two_words"] else 2
	tile_dots = p["tile_dots"]
	sx = p["scroll_x"] // 65536
	sy = p["scroll_y"] // 65536
	# The window's top-left map tile.
	wx = sx // tile_dots - lay["margin_x"]
	wy = sy // tile_dots - lay["margin_y"]
	out = bytearray()
	# #1143: a plane's pages one after the other, left first (Figure 4.13, p. 79).
	across = page_tiles * lay["pages"]
	for page in range(lay["pages"]):
		for py in range(page_tiles):
			for px in range(page_tiles):
				# the window's tile that falls on plane tile (page * page_tiles + px, py)
				mx = wx + (page * page_tiles + px - wx) % across
				my = wy + (py - wy) % page_tiles
				cell = map_entry(p, mx, my)
				word = pattern_name(p, lay, cell)
				if word_bytes == 2:
					out += word.to_bytes(2, "big")
				else:
					out += word.to_bytes(4, "big")
	return bytes(out)


def bitmap_bytes(scene, n, k):
	"""The bit map's bytes: the picture at the top left, rows of bit map width, the rest 0."""
	pls = planes(scene, n)
	p = pls[k]
	if p is None or p["kind"] != "bitmap":
		return None
	bw, bh = bitmap_size(p)
	bits = p["bits"]
	words_per_row = bw * bits // 32
	pic_words = p["picture"]
	pic_words_per_row = p["picture_w"] * bits // 32
	out = bytearray()
	for y in range(bh):
		for w in range(words_per_row):
			if y < p["picture_h"] and w < pic_words_per_row:
				out += pic_words[y * pic_words_per_row + w].to_bytes(4, "big")
			else:
				out += b"\x00\x00\x00\x00"
	return bytes(out)


def register_checks(scene, n):
	"""A list of (name, offset, value, mask) for every register spec.md lists, at the offsets of its
	register map."""
	pls = planes(scene, n)
	lay = layout(scene, n)
	nbg = lay["nbg"]
	out = []

	# TVMD: DISP bit 15, HRESO (bits 2-0, p. 16) for the scene's width and VRESO 224 (0) under 0x00F7.
	out.append(("TVMD", REG["TVMD"], 0x8000, 0x8000))
	out.append(("TVMD", REG["TVMD"], LSMD[interlace(scene, n)] << 6 | scene.get("S%d_HRESO" % n, 0), 0x00F7))
	# RAMCTL: CRMD bits 13-12 = the scene's colour RAM mode (p. 43), VRAMD bit 8 = 1, VRBMD bit 9 = 1 (p. 45).
	out.append(("RAMCTL", REG["RAMCTL"], scene["S%d_CRAM_MODE" % n] << 12 | 0x0300, 0x3300))
	# BGON: NxON bit n for the planes, 0 for the others; NxTPON bit 8+n = OPAQUE.
	on = 0
	tp = 0
	for k in range(4):
		p = pls[k]
		if p is not None:
			on |= 1 << k
			if p["opaque"]:
				tp |= 1 << (8 + k)
	out.append(("BGON", REG["BGON"], on | tp, 0x033F))
	# CHCTLA: N0CHCN bits 6-4, N0BMSZ 3-2, N0BMEN 1, N0CHSZ 0; N1CHCN 13-12, N1BMSZ 11-10, N1BMEN 9, N1CHSZ 8.
	# CHCTLB: N2CHCN 1, N2CHSZ 0, N3CHCN 5, N3CHSZ 4.
	chctla = 0
	chctlb = 0
	for k in range(4):
		p = pls[k]
		if p is None:
			continue
		code = COLOUR_CODES[p["colours"]]
		bmsz = 0
		bmen = 0
		chsz = 0
		if p["kind"] == "bitmap":
			bw, bh = bitmap_size(p)
			bmsz = BITMAP_SIZE_CODES[(bw, bh)]
			bmen = 1
		elif p["big"]:
			chsz = 1
		if k == 0:
			chctla |= code << 4 | bmsz << 2 | bmen << 1 | chsz
		elif k == 1:
			chctla |= code << 12 | bmsz << 10 | bmen << 9 | chsz << 8
		elif k == 2:
			chctlb |= code << 1 | chsz
		else:
			chctlb |= code << 5 | chsz << 4
	out.append(("CHCTLA", REG["CHCTLA"], chctla, 0x3373))
	out.append(("CHCTLB", REG["CHCTLB"], chctlb, 0x0065))
	# BMPNA: N0BMP bits 2-0, N1BMP 10-8 (0 for cells).
	bmpna = 0
	for k in (0, 1):
		p = pls[k]
		if p is not None and p["kind"] == "bitmap":
			bmpna |= k << (3 * k)
	out.append(("BMPNA", REG["BMPNA"], bmpna, 0x0770))
	# PNCN0-3.
	for k in range(4):
		p = pls[k]
		if p is None:
			out.append(("PNCN%d" % k, REG["PNCN%d" % k], 0, 0))
			continue
		val, mask = pncn(p, nbg[k])
		out.append(("PNCN%d" % k, REG["PNCN%d" % k], val, mask))
	# PLSZ: bits 2n+1-2n = 0 for a cell plane of one page, 01 for one of two across (#1143).
	plsz = 0
	for k in range(4):
		if pls[k] is not None and pls[k]["kind"] == "cells" and nbg[k]["pages"] == PAGES_WIDE:
			plsz |= PLSZ_WIDE << (2 * k)
	out.append(("PLSZ", REG["PLSZ"], plsz, 0x00FF if plsz else 0x000F))
	# MPOFN: bits 4n+2-4n: map number bits 8-6 (cells) or bit map address / 0x20000 (bit map).
	mpofn = 0
	mpofn_mask = 0
	for k in range(4):
		p = pls[k]
		if p is None:
			continue
		if p["kind"] == "cells":
			map_num = nbg[k]["pn_vram"] // nbg[k]["page_size"]
			mpofn |= ((map_num >> 6) & 0x7) << (4 * k)
			mpofn_mask |= ((_map_bits(nbg[k]["page_size"]) >> 6) & 0x7) << (4 * k)
		else:
			mpofn |= ((nbg[k]["cg_vram"] // BITMAP_BANK_SIZE) & 0x7) << (4 * k)
			# a bit map's 20000H boundary in a 512 KB VRAM: bits 1-0 of the three (Table 4.11, p. 97)
			mpofn_mask |= 0x3 << (4 * k)
	out.append(("MPOFN", REG["MPOFN"], mpofn, mpofn_mask))
	# MPABNk/MPCDNk: the four planes A-D = the page's map number bits 5-0 (Table 4.8, p. 84).
	for k in range(4):
		p = pls[k]
		if p is None or p["kind"] != "cells":
			continue
		map_num = nbg[k]["pn_vram"] // nbg[k]["page_size"]
		val = (map_num & 0x3F) | ((map_num & 0x3F) << 8)
		low = _map_bits(nbg[k]["page_size"]) & 0x3F
		out.append(("MPABN%d" % k, REG["MPABN%d" % k], val, low | low << 8))
		out.append(("MPCDN%d" % k, REG["MPCDN%d" % k], val, low | low << 8))
	# Scroll: NBG0 and NBG1 have fractions, NBG2 and NBG3 don't (p. 123).
	for k in range(2):
		p = pls[k]
		if p is None:
			continue
		sx = p["scroll_x"]
		sy = p["scroll_y"]
		sxi = (sx // 65536) & 0x7FF
		syi = (sy // 65536) & 0x7FF
		sxd = ((sx & 0xFFFF) >> 8) << 8
		syd = ((sy & 0xFFFF) >> 8) << 8
		out.append(("SCXIN%d" % k, REG["SCXIN%d" % k], sxi, 0x07FF))
		out.append(("SCXDN%d" % k, REG["SCXDN%d" % k], sxd, 0xFF00))
		out.append(("SCYIN%d" % k, REG["SCYIN%d" % k], syi, 0x07FF))
		out.append(("SCYDN%d" % k, REG["SCYDN%d" % k], syd, 0xFF00))
		zx, zy = p["zoom_x"], p["zoom_y"]
		out.append(("ZMXIN%d" % k, REG["ZMXIN%d" % k], (zx >> 16) & 0x7, 0x0007))
		out.append(("ZMXDN%d" % k, REG["ZMXDN%d" % k], zx & 0xFF00, 0xFF00))
		out.append(("ZMYIN%d" % k, REG["ZMYIN%d" % k], (zy >> 16) & 0x7, 0x0007))
		out.append(("ZMYDN%d" % k, REG["ZMYDN%d" % k], zy & 0xFF00, 0xFF00))
	for k in (2, 3):
		p = pls[k]
		if p is None:
			continue
		sxi = (p["scroll_x"] // 65536) & 0x7FF
		syi = (p["scroll_y"] // 65536) & 0x7FF
		out.append(("SCXN%d" % k, REG["SCXN%d" % k], sxi, 0x07FF))
		out.append(("SCYN%d" % k, REG["SCYN%d" % k], syi, 0x07FF))
	# CRAOFA: NxCAOS bits 4n+2-4n (p. 217).
	craofa = 0
	craofa_mask = 0
	for k in range(4):
		p = pls[k]
		if p is None or nbg[k]["cram_region"] is None:
			continue
		craofa |= ((nbg[k]["cram_region"] // CRAM_BLOCK) & 0x7) << (4 * k)
		craofa_mask |= 0x7 << (4 * k)
	out.append(("CRAOFA", REG["CRAOFA"], craofa, craofa_mask))
	# #309: the bits p. 217 leaves unnamed (15, 11, 7, 3) stay 0 (Janus's mode 2 offset wrote 25F00000H's bits there).
	out.append(("CRAOFA", REG["CRAOFA"], 0, CRAOFA_UNNAMED))
	# PRINA: N0 bits 2-0, N1 10-8. PRINB: N2 bits 2-0, N3 10-8.
	prina = 0
	prinb = 0
	prina_mask = 0
	prinb_mask = 0
	for k in range(4):
		p = pls[k]
		if p is None:
			continue
		prio = p["priority"]
		# a screen that is off keeps whatever priority it had: only the planes' fields are checked
		shift = 0 if k % 2 == 0 else 8
		if k < 2:
			prina |= (prio & 0x7) << shift
			prina_mask |= 0x7 << shift
		else:
			prinb |= (prio & 0x7) << shift
			prinb_mask |= 0x7 << shift
	out.append(("PRINA", REG["PRINA"], prina, prina_mask))
	out.append(("PRINB", REG["PRINB"], prinb, prinb_mask))
	# #125: ZMCTL (p. 129), SCRCTL (p. 137), LSTA (p. 140), VCSTA (p. 141, the address halved), MZCTL (p. 118).
	zmctl, zmctl_mask, scrctl, scrctl_mask = 0, 0, 0, 0
	for k in (0, 1):
		p = pls[k]
		if p is None:
			continue
		zmctl |= ZMCTL_CODE[p["reduction"]] << (8 * k)
		zmctl_mask |= 0x3 << (8 * k)
		bits = 1 if p["columns"] is not None else 0
		ls = p["lines"]
		if ls is not None:
			bits |= (2 if ls["x"] is not None else 0) | (4 if ls["y"] is not None else 0) | \
				(8 if ls["zoom"] is not None else 0) | (ls["interval"] << 4)
			addr = lay["lines_vram"][k]
			out.append(("LSTA%dU" % k, REG["LSTA%dU" % k], (addr >> 17) & 0x7, 0x0007))
			out.append(("LSTA%dL" % k, REG["LSTA%dL" % k], (addr >> 1) & 0xFFFE, 0xFFFE))
		scrctl |= bits << (8 * k)
		scrctl_mask |= 0x3F << (8 * k)
	out.append(("ZMCTL", REG["ZMCTL"], zmctl, zmctl_mask))
	out.append(("SCRCTL", REG["SCRCTL"], scrctl, scrctl_mask))
	if lay["columns_vram"] is not None:
		out.append(("VCSTAU", REG["VCSTAU"], (lay["columns_vram"] >> 17) & 0x7, 0x0007))
		out.append(("VCSTAL", REG["VCSTAL"], (lay["columns_vram"] >> 1) & 0xFFFE, 0xFFFE))
	mask = scene.get("S%d_MOSAIC_MASK" % n, 0)
	if mask:
		mz = mask | ((scene["S%d_MOSAIC_H" % n] - 1) << 8) | ((scene["S%d_MOSAIC_V" % n] - 1) << 12)
		out.append(("MZCTL", REG["MZCTL"], mz, 0xFF1F))
	return out


def memory_checks(scene, n):
	"""register_checks turned into chipcheck.compare_memory's dicts, plus the VRAM and colour RAM blocks."""
	out = []
	for name, offset, value, mask in register_checks(scene, n):
		out.append({"name": "VDP2 " + name, "space": "vdp2-regs", "offset": offset,
			"expected": (value & mask).to_bytes(2, "big"), "mask": mask.to_bytes(2, "big")})
	pls = planes(scene, n)
	lay = layout(scene, n)
	nbg = lay["nbg"]
	for k in range(4):
		p = pls[k]
		if p is None:
			continue
		if p["kind"] == "cells":
			tiles = plane_tiles(p)
			data = b"".join(w.to_bytes(4, "big") for w in tiles)
			out.append({"name": "VDP2 VRAM NBG%d tiles" % k, "space": "vdp2-vram",
				"offset": nbg[k]["cg_vram"], "expected": data, "mask": b"\xff" * len(data)})
			pb = page_bytes(scene, n, k)
			out.append({"name": "VDP2 VRAM NBG%d page" % k, "space": "vdp2-vram",
				"offset": nbg[k]["pn_vram"], "expected": pb, "mask": b"\xff" * len(pb)})
		else:
			bb = bitmap_bytes(scene, n, k)
			out.append({"name": "VDP2 VRAM NBG%d bit map" % k, "space": "vdp2-vram",
				"offset": nbg[k]["cg_vram"], "expected": bb, "mask": b"\xff" * len(bb)})
		if p["palette_count"] and nbg[k]["cram_region"] is not None:
			pals = p["palettes"]
			size, mask = CRAM_ENTRY_BYTES[p["cram_mode"]], CRAM_ENTRY_MASK[p["cram_mode"]]
			data = b"".join((w & mask).to_bytes(size, "big") for w in pals)
			out.append({"name": "colour RAM NBG%d palettes" % k, "space": "cram",
				"offset": nbg[k]["cram_region"] * size, "expected": data, "mask": mask.to_bytes(size, "big") * len(pals)})
	# #125: the line scroll tables and the vertical cell scroll table.
	for k in (0, 1):
		p = pls[k]
		if p is not None and p["lines"] is not None:
			data = b"".join(w.to_bytes(4, "big") for w in lines_words(p))
			out.append({"name": "VDP2 VRAM NBG%d line scroll table" % k, "space": "vdp2-vram",
				"offset": lay["lines_vram"][k], "expected": data, "mask": b"\xff" * len(data)})
	if lay["columns_vram"] is not None:
		data = b"".join(w.to_bytes(4, "big") for w in columns_words(scene, n, pls))
		out.append({"name": "VDP2 VRAM vertical cell scroll table", "space": "vdp2-vram",
			"offset": lay["columns_vram"], "expected": data, "mask": b"\xff" * len(data)})
	# Back colour, unless a bit map covers its table (scene 4's 16,770,000 colours take all of VRAM): then the bit
	# map's check holds that word.
	covered = any(pls[k] is not None and pls[k]["kind"] == "bitmap" and
		nbg[k]["cg_vram"] <= scene["BACK_VRAM"] < nbg[k]["cg_vram"] + len(bitmap_bytes(scene, n, k)) for k in range(4))
	back = (scene["BACK_B"] << 10 | scene["BACK_G"] << 5 | scene["BACK_R"]) & 0x7FFF
	if not covered:
		out.append({"name": "VDP2 VRAM back colour", "space": "vdp2-vram",
		"offset": scene["BACK_VRAM"], "expected": back.to_bytes(2, "big"), "mask": b"\x7f\xff"})
	return out


def cycle_check(scene, n, regs):
	"""The cycle pattern words against plane_banks.py's rules: the eight CYC words read big-endian from
	regs at 0x10..0x1F, checked by plane_banks.check against the screens."""
	pls = planes(scene, n)
	lay = layout(scene, n)
	sc_screens = []
	for k in range(4):
		p = pls[k]
		if p is None:
			sc_screens.append(plane_banks.OFF)
			continue
		if p["kind"] == "cells":
			two_words = [d is not None and d["two_words"] for d in lay["nbg"]]
			page_size = names_bytes(scene, n, p, two_words[k])
			cg_size = cg_bytes(p, names_align(scene, n, pls, two_words))
			sc_screens.append(plane_banks.screen(
				on=True, colours=p["colours"], reduction=p["reduction"], vcs=p["columns"] is not None,
				pn_size=page_size, cg_size=cg_size,
				pn_bank=p["pn_bank"], cg_bank=p["cg_bank"]))
		else:
			bw, bh = bitmap_size(p)
			# Its own bytes, as layout() gives plane_banks (#214).
			cg_size = bw * bh * p["bits"] // 8
			sc_screens.append(plane_banks.screen(
				on=True, bitmap=True, colours=p["colours"], reduction=p["reduction"],
				pn_size=0, cg_size=cg_size,
				pn_bank=p["pn_bank"], cg_bank=p["cg_bank"]))
	sc = plane_banks.screens(sc_screens, hires=scene.get("S%d_HRESO" % n, 0) >= HRESO_HIRES,
		vcs_size=columns_bytes(scene, n, pls), cpu_banks=cpu_banks(scene, n), reserved=kept(scene, n, pls))
	words = [int.from_bytes(regs[REG[CYC[b][0]]:REG[CYC[b][0]] + 4], "big") for b in plane_banks.BANK_NAMES]
	faults = plane_banks.check(sc, {"bank": lay["plan"]["bank"], "slots": plane_banks.slots_of(words)})
	return ("VDP2 cycle patterns (%s)" % " ".join("%08X" % w for w in words),
		"; ".join(faults) if faults else None)
